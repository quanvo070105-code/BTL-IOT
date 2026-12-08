// protocol.h - dinh dang goi ESP-NOW/BLE dung chung cho Node va Sink.
// Node/Sink include truc tiep file nay qua PlatformIO build_flags -I.../shared.
// PROTO_VER 2 doi y nghia ai_label sang cooling/stable/warming/not_ready.
#pragma once
#include <stdint.h>

#define PROTO_VER      2  // v2: AI label semantics are cooling/stable/warming/not_ready
#define ESPNOW_CHANNEL 1

#define NODE_ID_SINK       0x00
#define NODE_ID_GREENHOUSE 0x01

enum MsgType : uint8_t {
  MSG_TELEMETRY = 0x01,   // Node -> Sink
  MSG_CMD       = 0x10,   // Sink -> Node
  MSG_ACK       = 0x11,   // Node -> Sink
};

enum AiLabel : uint8_t { AI_COOLING = 0, AI_STABLE = 1, AI_WARMING = 2, AI_NOT_READY = 3 };

enum Target : uint8_t { TGT_PUMP = 1, TGT_FAN = 2, TGT_LED = 3, TGT_MODE = 4 };

// bit trang thai: bit0 pump, bit1 fan, bit2 led, bit3 mode (1 = auto)
#define ST_PUMP (1 << 0)
#define ST_FAN  (1 << 1)
#define ST_LED  (1 << 2)
#define ST_AUTO (1 << 3)

// status trong AckMsg / dong 'ack'
#define ACK_OK          0
#define ACK_BAD_PARAM   1
#define ACK_LOCKED      2
#define ACK_NO_RESPONSE 3   // Sink tu sinh khi Node khong tra loi

typedef struct __attribute__((packed)) {
  uint8_t  ver;       // = PROTO_VER
  uint8_t  type;      // MsgType
  uint8_t  node_id;
  uint8_t  reserved;  // = 0
  uint16_t seq;
} MsgHeader;          // 6 byte

typedef struct __attribute__((packed)) {
  MsgHeader h;        // type = MSG_TELEMETRY
  int16_t  temp_x10;  // 31.2 C -> 312
  uint16_t humi_x10;  // 65.0 % -> 650
  uint8_t  light;     // 0..100 %
  uint8_t  ai_label;  // AiLabel: 0 cooling, 1 stable, 2 warming, 3 not_ready
  uint8_t  ai_conf;   // 0..100 (%)
  uint8_t  state;     // bit ST_*
} TelemetryMsg;       // 14 byte

typedef struct __attribute__((packed)) {
  MsgHeader h;        // type = MSG_CMD, node_id = node dich
  uint8_t  target;    // Target
  uint8_t  value;     // 0/1; TGT_MODE: 1 = auto, 0 = manual
} CmdMsg;             // 8 byte

typedef struct __attribute__((packed)) {
  MsgHeader h;        // type = MSG_ACK
  uint16_t ack_seq;   // seq cua CmdMsg duoc tra loi
  uint8_t  status;    // ACK_*
  uint8_t  state;     // trang thai sau khi thuc hien
} AckMsg;             // 10 byte

static_assert(sizeof(TelemetryMsg) == 14, "TelemetryMsg phai 14 byte");
static_assert(sizeof(CmdMsg) == 8, "CmdMsg phai 8 byte");
static_assert(sizeof(AckMsg) == 10, "AckMsg phai 10 byte");
