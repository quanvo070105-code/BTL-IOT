#pragma once

#include <Arduino.h>
#include <LiquidCrystal_I2C.h>
#include "domain/sensor_data.h"

class LcdDriver {
public:
    LcdDriver();
    void begin();
    void showStartup(const char* message);
    void showReadings(const SensorData& data, bool pumpOn, bool fanOn,
                      bool ledOn, bool autoMode, bool hasSeenSink,
                      bool linkLost, bool statePage);
    void showSensorError();

private:
    LiquidCrystal_I2C lcd_;
    bool ready_ = false;
};
