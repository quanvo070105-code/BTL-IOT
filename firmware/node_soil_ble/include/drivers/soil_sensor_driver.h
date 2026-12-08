#pragma once

#include <Arduino.h>
#include <stdint.h>

class SoilSensorDriver {
public:
    void begin(int pin);
    uint16_t readRaw(uint8_t samples);
    uint8_t toMoisturePercent(uint16_t raw, uint16_t dryRaw,
                              uint16_t wetRaw) const;

private:
    int pin_ = -1;
};
