#ifndef APP_EVENT_H
#define APP_EVENT_H

#include <stdint.h>

#include "protocol.h"
#include "common/soil_decode.h"

enum AppEventType : uint8_t {
    APP_EVENT_TELEMETRY = 1,
    APP_EVENT_ACK       = 2,
    APP_EVENT_BLE       = 3
};

// Events are transferred from worker tasks to the Arduino loop().
// Only the loop() consumes these events and writes JSON to Serial.
struct AppEvent {
    AppEventType type;
    int8_t rssi;

    union {
        TelemetryMsg telemetry;
        AckMsg ack;
        SoilDecode soil;
    } data;
};

#endif // APP_EVENT_H
