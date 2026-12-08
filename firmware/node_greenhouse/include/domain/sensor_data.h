#pragma once

#include <stdint.h>

struct SensorData {
    float temperatureC = 0.0f;
    float humidityPercent = 0.0f;
    uint16_t lightRaw = 0;
    uint8_t lightPercent = 0;
    uint32_t sampledAtMs = 0;
};
