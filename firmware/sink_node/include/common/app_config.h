#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stdint.h>

// Application-level node identifiers.
// PROTO_VER and ESPNOW_CHANNEL are defined by the shared protocol.h.
#define GH_NODE_ID       0x01
#define SOIL_NODE_ID     0x02
#define FW_VERSION       "2.0.0"

// Replace this with the real Wi-Fi MAC address of GH_NODE_01.
// It must match the address configured on the greenhouse node.
static constexpr uint8_t GH_NODE_MAC[6] = {
    0x94, 0xE6, 0x86, 0x0D, 0xF0, 0x40
};

// FreeRTOS queue capacities.
#define CMD_QUEUE_DEPTH          16
#define ESPNOW_RX_QUEUE_DEPTH    16
#define BLE_RX_QUEUE_DEPTH       24
#define APP_EVENT_QUEUE_DEPTH    32

// BLE legacy advertising constraints and scan parameters.
#define BLE_ADV_PAYLOAD_MAX      31
#define BLE_SCAN_INTERVAL_MS     100
#define BLE_SCAN_WINDOW_MS       40

// Command transaction policy.
#define CMD_RETRY_INTERVAL_MS    300
#define CMD_MAX_RETRIES          3

// Worker-task configuration.
#define ESPNOW_TASK_STACK_SIZE   4096
#define BLE_TASK_STACK_SIZE      4096
#define ESPNOW_TASK_PRIORITY     3
#define BLE_TASK_PRIORITY        2

// Sequence numbers are considered restarted after this much silence.
#define TELEMETRY_SEQUENCE_RESET_MS  15000UL
#define SOIL_SEQUENCE_RESET_MS       30000UL

// Main-loop maintenance intervals.
#define BLE_RESTART_INTERVAL_MS  5000UL
#define STATS_REPORT_INTERVAL_MS 5000UL

// Serial protocol configuration.
#define SERIAL_BAUD              115200
#define SERIAL_LINE_MAX          512

#endif // APP_CONFIG_H
