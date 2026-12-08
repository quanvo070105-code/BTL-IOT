#include "communication/serial_interface.h"

#include <ArduinoJson.h>
#include <cstring>
#include <cstdarg>

namespace {

char gLineBuffer[SERIAL_LINE_MAX + 1] = {};
size_t gLineLength = 0;
bool gLineOverflow = false;

uint8_t stringToTarget(const char* targetString) {
    if (targetString == nullptr) return 0;

    if (strcmp(targetString, "pump") == 0) return TGT_PUMP;
    if (strcmp(targetString, "fan") == 0) return TGT_FAN;
    if (strcmp(targetString, "led") == 0) return TGT_LED;
    if (strcmp(targetString, "mode") == 0) return TGT_MODE;

    return 0;
}

enum class LineParseResult : uint8_t {
    IGNORE = 0,
    VALID,
    INVALID
};

LineParseResult parseCommandLine(
    const char* line,
    size_t length,
    SerialCommandInput& output
) {
    if (line == nullptr || length == 0 || line[0] == '#') {
        return LineParseResult::IGNORE;
    }

    JsonDocument doc;
    const DeserializationError error = deserializeJson(doc, line, length);

    if (error) {
        Serial.printf("# JSON parse error: %s\n", error.c_str());
        return LineParseResult::IGNORE;
    }

    const char* messageType = doc["t"] | "";
    if (strcmp(messageType, "cmd") != 0) {
        return LineParseResult::IGNORE;
    }

    const bool hasNode = doc["node"].is<uint8_t>();
    const bool hasSeq = doc["seq"].is<uint16_t>();
    const bool hasValue = doc["value"].is<uint8_t>();

    const uint8_t nodeId = hasNode ? doc["node"].as<uint8_t>() : 0;
    const uint16_t seq = hasSeq ? doc["seq"].as<uint16_t>() : 0;

    const char* targetString = doc["target"].is<const char*>()
        ? doc["target"].as<const char*>()
        : nullptr;

    const uint8_t target = stringToTarget(targetString);
    const int value = hasValue ? doc["value"].as<int>() : -1;

    output = {};
    output.nodeId = nodeId;
    output.seq = seq;

    if (!hasNode || !hasSeq || !hasValue || nodeId != GH_NODE_ID ||
        target == 0 || (value != 0 && value != 1)) {
        Serial.println("# Rejected invalid CMD JSON/parameters");
        return LineParseResult::INVALID;
    }

    output.command.h.ver = PROTO_VER;
    output.command.h.type = MSG_CMD;
    output.command.h.node_id = nodeId;
    output.command.h.reserved = 0;
    output.command.h.seq = seq;
    output.command.target = target;
    output.command.value = static_cast<uint8_t>(value);

    return LineParseResult::VALID;
}

bool readSerialLine(char* output, size_t outputSize, size_t& outputLength) {
    outputLength = 0;

    while (Serial.available() > 0) {
        const char character = static_cast<char>(Serial.read());

        if (character == '\r') continue;

        if (character == '\n') {
            if (gLineOverflow) {
                Serial.println("# Serial line too long; discarded");
                gLineLength = 0;
                gLineOverflow = false;
                continue;
            }

            if (gLineLength == 0) continue;

            if (gLineLength >= outputSize) {
                gLineLength = 0;
                continue;
            }

            memcpy(output, gLineBuffer, gLineLength);
            output[gLineLength] = '\0';
            outputLength = gLineLength;
            gLineLength = 0;
            return true;
        }

        if (gLineOverflow) continue;

        if (gLineLength < SERIAL_LINE_MAX) {
            gLineBuffer[gLineLength++] = character;
        } else {
            gLineOverflow = true;
        }
    }

    return false;
}

void printJsonLine(JsonDocument& document) {
    serializeJson(document, Serial);
    Serial.println();
}

const char* aiLabelToString(uint8_t label) {
    switch (label) {
        case AI_COOLING:   return "cooling";
        case AI_STABLE:    return "stable";
        case AI_WARMING:   return "warming";
        case AI_NOT_READY: return "not_ready";
        default:           return "not_ready";
    }
}

} // namespace

namespace SerialInterface {

void begin(uint32_t baudRate) {
    Serial.begin(baudRate);
}

SerialCommandStatus pollCommand(SerialCommandInput& input) {
    char line[SERIAL_LINE_MAX + 1];
    size_t length = 0;

    // Ignore non-command lines until one CMD candidate or no complete line remains.
    while (readSerialLine(line, sizeof(line), length)) {
        const LineParseResult result = parseCommandLine(line, length, input);

        if (result == LineParseResult::VALID) return SERIAL_COMMAND_VALID;
        if (result == LineParseResult::INVALID) return SERIAL_COMMAND_INVALID;
    }

    return SERIAL_COMMAND_NONE;
}

void sendHello(const char* firmwareVersion) {
    JsonDocument document;
    document["t"] = "hello";
    document["fw_ver"] = firmwareVersion != nullptr ? firmwareVersion : "unknown";
    printJsonLine(document);
}

void sendTelemetry(const TelemetryMsg& telemetry, int8_t rssi) {
    JsonDocument document;

    document["t"] = "tele";
    document["node"] = telemetry.h.node_id;
    document["seq"] = telemetry.h.seq;
    document["temp"] = serialized(String(telemetry.temp_x10 / 10.0f, 1));
    document["humi"] = serialized(String(telemetry.humi_x10 / 10.0f, 1));
    document["light"] = telemetry.light;
    document["ai_label"] = aiLabelToString(telemetry.ai_label);
    document["ai_conf"] = serialized(String(telemetry.ai_conf / 100.0f, 2));
    document["pump"] = (telemetry.state & ST_PUMP) != 0;
    document["fan"] = (telemetry.state & ST_FAN) != 0;
    document["led"] = (telemetry.state & ST_LED) != 0;
    document["mode"] = (telemetry.state & ST_AUTO) ? "auto" : "manual";
    document["rssi"] = rssi;

    printJsonLine(document);
}

void sendBle(const SoilDecode& sample) {
    JsonDocument document;

    document["t"] = "ble";
    document["node"] = SOIL_NODE_ID;
    document["seq"] = sample.seq;
    document["soil_moist"] = sample.soilMoist;
    document["batt"] = serialized(String(sample.battX100 / 100.0f, 2));
    document["rssi"] = sample.rssi;

    printJsonLine(document);
}

void sendAck(uint8_t nodeId, uint16_t ackSeq, uint8_t status, uint8_t state) {
    JsonDocument document;

    document["t"] = "ack";
    document["node"] = nodeId;
    document["ack_seq"] = ackSeq;
    document["status"] = status;
    document["pump"] = (state & ST_PUMP) != 0;
    document["fan"] = (state & ST_FAN) != 0;
    document["led"] = (state & ST_LED) != 0;
    document["mode"] = (state & ST_AUTO) ? "auto" : "manual";

    printJsonLine(document);
}

void log(const char* message) {
    if (message == nullptr) return;
    Serial.print("# ");
    Serial.println(message);
}

void logf(const char* format, ...) {
    if (format == nullptr) return;

    Serial.print("# ");
    va_list args;
    va_start(args, format);
    Serial.vprintf(format, args);
    va_end(args);
    Serial.println();
}

} // namespace SerialInterface
