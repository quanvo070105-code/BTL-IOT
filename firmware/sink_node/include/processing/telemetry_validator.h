
#ifndef TELEMETRY_VALIDATOR_H
#define TELEMETRY_VALIDATOR_H

#include <stdint.h>

#include "protocol.h"

namespace TelemetryValidator {

    bool validateTelemetry(
        const TelemetryMsg& msg,
        uint8_t expectedNodeId
    );

    bool validateAck(
        const AckMsg& msg,
        uint8_t expectedNodeId
    );

}

#endif
