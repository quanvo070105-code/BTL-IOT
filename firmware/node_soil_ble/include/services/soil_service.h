#pragma once

#include "domain/soil_reading.h"
#include "drivers/soil_sensor_driver.h"

class SoilService {
public:
    void begin(bool simulation);
    bool setSimulation(bool enabled);
    void setSimulatedMoisture(uint8_t percent);
    SoilReading sample();

    bool isSimulation() const { return simulation_; }
    uint8_t simulatedMoisture() const { return simulatedMoisture_; }

private:
    SoilSensorDriver sensor_;
    bool simulation_ = true;
    uint8_t simulatedMoisture_ = 45;
};
