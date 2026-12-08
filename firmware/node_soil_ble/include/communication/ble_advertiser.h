#pragma once

#include <Arduino.h>
#include <stdint.h>
#include "domain/soil_reading.h"

class BleAdvertiser {
public:
    bool begin();
    bool publish(const SoilReading& reading, uint16_t sequence);

private:
    bool started_ = false;
};
