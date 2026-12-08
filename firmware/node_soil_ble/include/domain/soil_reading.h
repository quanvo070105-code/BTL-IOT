#pragma once

#include <stdint.h>

struct SoilReading {
    uint16_t rawAdc;
    uint8_t moisturePercent;
    uint16_t batteryX100;
    uint32_t sampledAtMs;
};
