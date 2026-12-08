#pragma once

#include <Arduino.h>
#include <stdint.h>

class LightSensorDriver {
public:
    void begin(int pin);
    uint16_t readRaw(uint8_t samples);
    uint8_t toPercent(uint16_t raw, uint16_t darkRaw, uint16_t brightRaw) const;

private:
    int pin_ = -1;
};
