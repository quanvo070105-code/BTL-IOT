// node_greenhouse.ino - Node nha kinh (YoloUNO / ESP32-S3)
// Doc nhiet do, do am, anh sang -> hien LCD -> suy luan AI -> gui ESP-NOW toi Sink.
// Nhan lenh CmdMsg tu Sink -> dong/cat relay -> tra AckMsg.
//
// Thu vien (Library Manager): "DHT20" (Rob Tillaart), "LiquidCrystal I2C" (Frank de Brabander)
// Board: "ESP32S3 Dev Module", bat "USB CDC On Boot: Enabled" de thay Serial qua USB.
// Sua chan pin va SINK_MAC trong config.h truoc khi nap.

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "protocol.h"
#include "config.h"
#if USE_DHT20
#include <DHT20.h>
DHT20 dht;
#endif

LiquidCrystal_I2C lcd(LCD_I2C_ADDR, 16, 2);

// ---------- trang thai ----------
static uint8_t  state = 0;          // ST_PUMP | ST_FAN | ST_LED | ST_AUTO
static uint16_t teleSeq = 0;
static uint16_t lastCmdSeq = 0xFFFF;
static uint32_t pumpOnSince = 0;
static float    tempC = 0, humi = 0;
static uint8_t  lightPct = 0, aiLabel = AI_OPTIMAL, aiConf = 0;
static bool     sendNow = false;

// ---------- hang doi lenh nhan tu callback ----------
static CmdMsg   cmdq[4];
static volatile int cmdHead = 0, cmdTail = 0;
static portMUX_TYPE cmdMux = portMUX_INITIALIZER_UNLOCKED;

static void pushCmd(const uint8_t *data, int len) {
  if (len != sizeof(CmdMsg)) return;
  const CmdMsg *c = (const CmdMsg *)data;
  if (c->h.ver != PROTO_VER || c->h.type != MSG_CMD || c->h.node_id != NODE_ID_GREENHOUSE) return;
  portENTER_CRITICAL_ISR(&cmdMux);
  int next = (cmdHead + 1) % 4;
  if (next != cmdTail) { cmdq[cmdHead] = *c; cmdHead = next; }
  portEXIT_CRITICAL_ISR(&cmdMux);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) { pushCmd(data, len); }
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) { pushCmd(data, len); }
#endif

// ---------- dau ra ----------
static void writeOut(int pin, bool on) {
  digitalWrite(pin, (on == (bool)RELAY_ACTIVE_HIGH) ? HIGH : LOW);
}

static void applyOutputs() {
  writeOut(PIN_PUMP, state & ST_PUMP);
  writeOut(PIN_FAN,  state & ST_FAN);
  writeOut(PIN_LED,  state & ST_LED);
}

static void setBit(uint8_t bit, bool on) {
  if (on) state |= bit; else state &= ~bit;
  if (bit == ST_PUMP && on) pumpOnSince = millis();
}

// ---------- cam bien ----------
static void readSensors() {
#if USE_DHT20
  if (dht.read() == DHT20_OK) {
    tempC = dht.getTemperature();
    humi  = dht.getHumidity();
  }
#else
  tempC = 28.0 + random(-10, 10) / 10.0;   // gia lap
  humi  = 68.0 + random(-20, 20) / 10.0;
#endif
  int raw = analogRead(PIN_LIGHT);
  long pct = map(raw, LIGHT_RAW_DARK, LIGHT_RAW_BRIGHT, 0, 100);
  if (LIGHT_INVERT) pct = 100 - pct;
  lightPct = (uint8_t)constrain(pct, 0L, 100L);
}

// ---------- AI ----------
// TODO (T04): thay ham nay bang suy luan TFLite Micro voi model_data.h tu Nguoi B.
// Tam thoi dung luat nguong de he thong chay duoc tu dau den cuoi.
static void classify() {
  if (tempC > 34 && humi < 50)      { aiLabel = AI_HOT_DRY;    aiConf = 90; }
  else if (tempC < 22 && humi > 85) { aiLabel = AI_COLD_HUMID; aiConf = 90; }
  else if (tempC > 40 || tempC < 10){ aiLabel = AI_WARNING;    aiConf = 80; }
  else                              { aiLabel = AI_OPTIMAL;    aiConf = 85; }
}

// ---------- LCD ----------
static const char *shortLabel(uint8_t l) {
  switch (l) { case AI_HOT_DRY: return "HOT_DRY"; case AI_COLD_HUMID: return "COLD_HUM";
               case AI_WARNING: return "WARNING"; default: return "OPTIMAL"; }
}

static void updateLcd() {
  char l1[17], l2[17];
  snprintf(l1, sizeof(l1), "T%4.1f H%2d L%3d", tempC, (int)humi, lightPct);
  snprintf(l2, sizeof(l2), "%-8s %c%c%c %s", shortLabel(aiLabel),
           (state & ST_PUMP) ? 'P' : '-', (state & ST_FAN) ? 'F' : '-',
           (state & ST_LED) ? 'L' : '-', (state & ST_AUTO) ? "A" : "M");
  lcd.setCursor(0, 0); lcd.print(l1); lcd.print("                ");
  lcd.setCursor(0, 1); lcd.print(l2); lcd.print("                ");
}

// ---------- gui ESP-NOW ----------
static void sendTelemetry() {
  TelemetryMsg m = {};
  m.h.ver = PROTO_VER; m.h.type = MSG_TELEMETRY; m.h.node_id = NODE_ID_GREENHOUSE;
  m.h.seq = ++teleSeq;
  m.temp_x10 = (int16_t)lroundf(tempC * 10);
  m.humi_x10 = (uint16_t)lroundf(humi * 10);
  m.light = lightPct; m.ai_label = aiLabel; m.ai_conf = aiConf; m.state = state;
  esp_now_send(SINK_MAC, (const uint8_t *)&m, sizeof(m));
}

static void sendAck(uint16_t ackSeq, uint8_t status) {
  AckMsg a = {};
  a.h.ver = PROTO_VER; a.h.type = MSG_ACK; a.h.node_id = NODE_ID_GREENHOUSE; a.h.seq = ++teleSeq;
  a.ack_seq = ackSeq; a.status = status; a.state = state;
  esp_now_send(SINK_MAC, (const uint8_t *)&a, sizeof(a));
}

// ---------- xu ly lenh ----------
static void handleCmd(const CmdMsg &c) {
  if (c.h.seq == lastCmdSeq) {        // lenh trung (Sink gui lai) -> chi tra ACK lai
    sendAck(c.h.seq, ACK_OK);
    return;
  }
  uint8_t status = ACK_OK;
  bool on = c.value == 1;
  switch (c.target) {
    case TGT_PUMP: setBit(ST_PUMP, on); break;
    case TGT_FAN:  setBit(ST_FAN, on);  break;
    case TGT_LED:  setBit(ST_LED, on);  break;
    case TGT_MODE: setBit(ST_AUTO, on); break;
    default: status = ACK_BAD_PARAM;
  }
  lastCmdSeq = c.h.seq;
  applyOutputs();
  sendAck(c.h.seq, status);
  Serial.printf("# Lenh target=%u value=%u -> state=0x%02X\n", c.target, c.value, state);
  if (status == ACK_OK) sendNow = true;   // trang thai doi -> gui telemetry ngay
}

void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_PUMP, OUTPUT); pinMode(PIN_FAN, OUTPUT); pinMode(PIN_LED, OUTPUT);
  applyOutputs();
  analogReadResolution(12);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
#if USE_DHT20
  dht.begin();
#endif
  lcd.init(); lcd.backlight();
  lcd.setCursor(0, 0); lcd.print("Smart Greenhouse");
  lcd.setCursor(0, 1); lcd.print("Khoi dong...");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);
  Serial.printf("# Node MAC: %s\n", WiFi.macAddress().c_str());

  if (esp_now_init() != ESP_OK) {
    Serial.println("# esp_now_init loi");
    lcd.setCursor(0, 1); lcd.print("ESP-NOW loi     ");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, SINK_MAC, 6);
  peer.channel = ESPNOW_CHANNEL;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) Serial.println("# add_peer loi - kiem tra SINK_MAC");
}

void loop() {
  // 1) xu ly lenh tu Sink
  while (cmdTail != cmdHead) {
    CmdMsg c;
    portENTER_CRITICAL(&cmdMux);
    c = cmdq[cmdTail]; cmdTail = (cmdTail + 1) % 4;
    portEXIT_CRITICAL(&cmdMux);
    handleCmd(c);
  }

  // 2) an toan: bom khong chay qua lau
  if ((state & ST_PUMP) && millis() - pumpOnSince > PUMP_MAX_ON_MS) {
    setBit(ST_PUMP, false);
    applyOutputs();
    Serial.println("# Bom chay qua lau -> tu tat");
    sendNow = true;
  }

  // 3) doc cam bien + gui dinh ky
  static uint32_t lastTele = 0;
  if (sendNow || millis() - lastTele >= TELE_PERIOD_MS) {
    readSensors();
    classify();
    updateLcd();
    sendTelemetry();
    Serial.printf("# T=%.1f H=%.1f L=%u AI=%s state=0x%02X\n", tempC, humi, lightPct, shortLabel(aiLabel), state);
    lastTele = millis();
    sendNow = false;
  }
  delay(5);
}
