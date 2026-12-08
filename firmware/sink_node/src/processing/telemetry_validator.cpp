#include "processing/telemetry_validator.h"

namespace {

constexpr uint8_t VALID_STATE_MASK =
    ST_PUMP | ST_FAN | ST_LED | ST_AUTO;

bool validateHeader(
    const MsgHeader& header,
    uint8_t expectedNodeId,
    uint8_t expectedType
) {
    return header.ver == PROTO_VER &&
           header.type == expectedType &&
           header.node_id == expectedNodeId &&
           header.reserved == 0;
}

bool validateState(uint8_t state) {
    return (state & static_cast<uint8_t>(~VALID_STATE_MASK)) == 0;
}

} // namespace

namespace TelemetryValidator {

bool validateTelemetry(const TelemetryMsg& msg, uint8_t expectedNodeId) {
    if (!validateHeader(msg.h, expectedNodeId, MSG_TELEMETRY)) return false;

    // Greenhouse sensor range used by the Sink application: -10.0..60.0 C.
    if (msg.temp_x10 < -100 || msg.temp_x10 > 600) return false;
    if (msg.humi_x10 > 1000) return false;
    if (msg.light > 100) return false;
    if (msg.ai_label > AI_NOT_READY) return false;
    if (msg.ai_conf > 100) return false;
    if (!validateState(msg.state)) return false;

    return true;
}

bool validateAck(const AckMsg& msg, uint8_t expectedNodeId) {
    if (!validateHeader(msg.h, expectedNodeId, MSG_ACK)) return false;
    if (msg.status > 2) return false;
    if (!validateState(msg.state)) return false;

    return true;
}

} // namespace TelemetryValidator
