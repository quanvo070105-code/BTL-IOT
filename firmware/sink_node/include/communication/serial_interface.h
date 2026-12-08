#ifndef SERIAL_INTERFACE_H
#define SERIAL_INTERFACE_H

#include <Arduino.h>
#include <stdint.h>

#include "protocol.h"
#include "common/app_config.h"
#include "common/soil_decode.h"

// Result of polling the Serial input stream.
enum SerialCommandStatus : uint8_t {
    SERIAL_COMMAND_NONE = 0,
    SERIAL_COMMAND_VALID,
    SERIAL_COMMAND_INVALID
};

struct SerialCommandInput {
    CmdMsg command;
    uint8_t nodeId;
    uint16_t seq;
};

namespace SerialInterface {

    void begin(uint32_t baudRate = SERIAL_BAUD);

    // Returns one parsed CMD candidate. Invalid CMD parameters are reported
    // separately so AppController can send the protocol's status=1 response.
    SerialCommandStatus pollCommand(SerialCommandInput& input);

    void sendHello(const char* firmwareVersion);
    void sendTelemetry(const TelemetryMsg& telemetry, int8_t rssi);
    void sendBle(const SoilDecode& sample);
    void sendAck(uint8_t nodeId, uint16_t ackSeq, uint8_t status, uint8_t state);

    // Debug output. These functions are called only from the main loop.
    void log(const char* message);
    void logf(const char* format, ...);
}

#endif // SERIAL_INTERFACE_H
