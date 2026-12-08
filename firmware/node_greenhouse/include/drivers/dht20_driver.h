#pragma once

#include <Arduino.h>
#include <Wire.h>

class Dht20Driver {
public:
    bool begin(TwoWire& wire, uint8_t address);
    bool read(float& temperatureC, float& humidityPercent);

private:
    TwoWire* wire_ = nullptr;
    uint8_t address_ = 0x38;

    bool writeCommand(const uint8_t* data, size_t length);
};
