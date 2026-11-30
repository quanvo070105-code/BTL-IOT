// sink_node.ino - Sink Node (ESP32 thuong hoac ESP32-S3)
// Cau noi: ESP-NOW <-> USB Serial (JSON moi dong) cho gateway.py tren PC.
// Dinh dang: xem shared/serial_samples.jsonl va tai lieu "Dac ta dinh dang du lieu".
//
// Thu vien can cai (Library Manager): ArduinoJson (Benoit Blanchon), ban 7.x
// Board: "ESP32 Dev Module" (ESP32 thuong) hoac "ESP32S3 Dev Module".
// Serial Monitor: 115200. Co the go tay dong lenh de test, vd:
//   {"t":"cmd","node":1,"seq":1,"target":"pump","value":1}

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <ArduinoJson.h>
#include "protocol.h"

// ====== CAU HINH: MAC cua Node nha kinh (in ra khi Node khoi dong) ======
uint8_t NODE_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// =======================================================================

#define FW_VER        "sink-1.0.0"
#define ACK_WAIT_MS   300
#define MAX_RESEND    3

// ---------- hang doi goi nhan tu callback (khong xu ly nang trong callback) ----------
struct RxItem { uint8_t data[32]; uint8_t len; int8_t rssi; };
static const int RXQ_SIZE = 16;
static RxItem rxq[RXQ_SIZE];
static volatile int rxHead = 0, rxTail = 0;
static portMUX_TYPE rxMux = portMUX_INITIALIZER_UNLOCKED;

static void pushRx(const uint8_t *data, int len, int8_t rssi) {
  if (len <= 0 || len > 32) return;
  portENTER_CRITICAL_ISR(&rxMux);
  int next = (rxHead + 1) % RXQ_SIZE;
  if (next != rxTail) {               // day thi bo goi
    memcpy(rxq[rxHead].data, data, len);
    rxq[rxHead].len = len;
    rxq[rxHead].rssi = rssi;
    rxHead = next;
  }
  portEXIT_CRITICAL_ISR(&rxMux);
}

static bool popRx(RxItem &out) {
  bool ok = false;
  portENTER_CRITICAL(&rxMux);
  if (rxTail != rxHead) { out = rxq[rxTail]; rxTail = (rxTail + 1) % RXQ_SIZE; ok = true; }
  portEXIT_CRITICAL(&rxMux);
  return ok;
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
  pushRx(data, len, info->rx_ctrl ? info->rx_ctrl->rssi : 0);
}
#else
void onRecv(const uint8_t *mac, const uint8_t *data, int len) {
  pushRx(data, len, 0);
}
#endif

// ---------- lenh dang cho ACK ----------
struct Pending { bool used; uint16_t seq; uint8_t target; uint8_t value; uint8_t tries; uint32_t lastMs; };
static Pending pend[4];

static const char *labelName(uint8_t l) {
  switch (l) {
    case AI_OPTIMAL: return "optimal";
    case AI_HOT_DRY: return "hot_dry";
    case AI_COLD_HUMID: return "cold_humid";
    case AI_WARNING: return "warning";
    default: return "unknown";
  }
}

static void putState(JsonDocument &doc, uint8_t st) {
  doc["pump"] = (st & ST_PUMP) != 0;
  doc["fan"]  = (st & ST_FAN) != 0;
  doc["led"]  = (st & ST_LED) != 0;
  doc["mode"] = (st & ST_AUTO) ? "auto" : "manual";
}

static void printJson(JsonDocument &doc) {
  serializeJson(doc, Serial);
  Serial.println();
}

static void sendCmd(Pending &p) {
  CmdMsg m = {};
  m.h.ver = PROTO_VER; m.h.type = MSG_CMD; m.h.node_id = NODE_ID_GREENHOUSE; m.h.seq = p.seq;
  m.target = p.target; m.value = p.value;
  esp_err_t err = esp_now_send(NODE_MAC, (const uint8_t *)&m, sizeof(m));
  if (err != ESP_OK) Serial.printf("# esp_now_send loi %d\n", err);
  p.lastMs = millis();
}

// ---------- xu ly goi tu Node ----------
static void handleRx(const RxItem &it) {
  if (it.len < (int)sizeof(MsgHeader)) return;
  const MsgHeader *h = (const MsgHeader *)it.data;
  if (h->ver != PROTO_VER) return;

  if (h->type == MSG_TELEMETRY && it.len == sizeof(TelemetryMsg)) {
    const TelemetryMsg *t = (const TelemetryMsg *)it.data;
    JsonDocument doc;
    doc["t"] = "tele";
    doc["node"] = t->h.node_id;
    doc["seq"] = t->h.seq;
    doc["temp"] = serialized(String(t->temp_x10 / 10.0, 1));
    doc["humi"] = serialized(String(t->humi_x10 / 10.0, 1));
    doc["light"] = t->light;
    doc["ai_label"] = labelName(t->ai_label);
    doc["ai_conf"] = serialized(String(t->ai_conf / 100.0, 2));
    putState(doc, t->state);
    doc["rssi"] = it.rssi;
    printJson(doc);
  } else if (h->type == MSG_ACK && it.len == sizeof(AckMsg)) {
    const AckMsg *a = (const AckMsg *)it.data;
    for (auto &p : pend) {
      if (p.used && p.seq == a->ack_seq) p.used = false;
    }
    JsonDocument doc;
    doc["t"] = "ack";
    doc["node"] = a->h.node_id;
    doc["ack_seq"] = a->ack_seq;
    doc["status"] = a->status;
    putState(doc, a->state);
    printJson(doc);
  }
}

// ---------- xu ly dong lenh tu gateway ----------
static int targetCode(const char *t) {
  if (!t) return -1;
  if (!strcmp(t, "pump")) return TGT_PUMP;
  if (!strcmp(t, "fan")) return TGT_FAN;
  if (!strcmp(t, "led")) return TGT_LED;
  if (!strcmp(t, "mode")) return TGT_MODE;
  return -1;
}

static void handleLine(const String &line) {
  if (line.length() == 0 || line[0] != '{') return;
  JsonDocument doc;
  if (deserializeJson(doc, line.c_str())) { Serial.println("# JSON loi"); return; }
  if (strcmp(doc["t"] | "", "cmd") != 0) return;

  int tgt = targetCode(doc["target"]);
  int value = doc["value"] | -1;
  uint16_t seq = doc["seq"] | 0;
  if (tgt < 0 || (value != 0 && value != 1)) {
    JsonDocument r;
    r["t"] = "ack"; r["node"] = doc["node"] | 1; r["ack_seq"] = seq; r["status"] = ACK_BAD_PARAM;
    printJson(r);
    return;
  }
  for (auto &p : pend) {
    if (!p.used) {
      p = {true, seq, (uint8_t)tgt, (uint8_t)value, 0, 0};
      sendCmd(p);
      return;
    }
  }
  Serial.println("# Hang doi lenh day, bo lenh");
}

static void checkResend() {
  uint32_t now = millis();
  for (auto &p : pend) {
    if (!p.used || now - p.lastMs < ACK_WAIT_MS) continue;
    if (p.tries < MAX_RESEND) {
      p.tries++;
      Serial.printf("# Gui lai lenh seq=%u lan %u\n", p.seq, p.tries);
      sendCmd(p);
    } else {
      p.used = false;
      JsonDocument r;
      r["t"] = "ack"; r["node"] = NODE_ID_GREENHOUSE; r["ack_seq"] = p.seq; r["status"] = ACK_NO_RESPONSE;
      printJson(r);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE);

  if (esp_now_init() != ESP_OK) {
    Serial.println("# esp_now_init loi");
    while (true) delay(1000);
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, NODE_MAC, 6);
  peer.channel = ESPNOW_CHANNEL;
  peer.encrypt = false;
  if (esp_now_add_peer(&peer) != ESP_OK) Serial.println("# add_peer loi - kiem tra NODE_MAC");

  Serial.printf("# Sink MAC: %s\n", WiFi.macAddress().c_str());
  JsonDocument doc;
  doc["t"] = "hello";
  doc["fw_ver"] = FW_VER;
  printJson(doc);
}

void loop() {
  RxItem it;
  while (popRx(it)) handleRx(it);

  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\n') { line.trim(); handleLine(line); line = ""; }
    else if (c != '\r' && line.length() < 200) line += c;
  }

  checkResend();
  delay(2);
}
