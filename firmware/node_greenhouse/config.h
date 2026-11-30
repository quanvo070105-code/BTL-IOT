// config.h - Cau hinh phan cung Node nha kinh (YoloUNO / ESP32-S3)
// >>> Nguoi A sua cac gia tri trong file nay theo module Yolo:Bit thuc te <<<
#pragma once

// MAC cua Sink Node (in ra Serial khi Sink khoi dong: "# Sink MAC: ...")
static uint8_t SINK_MAC[6] = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

// ---------- I2C (DHT20 + LCD 16x2) ----------
#define PIN_I2C_SDA   11      // TODO: chan SDA cua YoloUNO
#define PIN_I2C_SCL   12      // TODO: chan SCL cua YoloUNO
#define LCD_I2C_ADDR  0x27    // thu 0x21 hoac 0x3F neu LCD khong hien (dung I2C scanner)

// ---------- cam bien ----------
#define USE_DHT20     1       // 1 = doc DHT20 that, 0 = gia lap so lieu (test khi chua co cam bien)
#define PIN_LIGHT     1       // TODO: chan ADC noi quang tro / module anh sang
#define LIGHT_RAW_DARK    300   // gia tri ADC khi che kin (do thuc te roi sua)
#define LIGHT_RAW_BRIGHT  3800  // gia tri ADC khi chieu den sang
#define LIGHT_INVERT      0     // 1 neu module cho gia tri NHO khi sang

// ---------- co cau chap hanh ----------
#define PIN_PUMP      5       // TODO: relay bom
#define PIN_FAN       6       // TODO: relay / module quat
#define PIN_LED       7       // TODO: LED (hoac 1 kenh cua LED RGB)
#define RELAY_ACTIVE_HIGH 1   // 0 neu relay kich muc LOW

// ---------- thoi gian ----------
#define TELE_PERIOD_MS     5000UL      // chu ky gui telemetry
#define PUMP_MAX_ON_MS     (10UL * 60 * 1000)  // an toan: bom tu tat sau 10 phut
