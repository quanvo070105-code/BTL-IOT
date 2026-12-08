#pragma once

#include <Wire.h>
#include "domain/sensor_data.h"
#include "drivers/dht20_driver.h"
#include "drivers/light_sensor_driver.h"
#include "common/app_config.h"

class SensorService {
public:
    bool begin(bool simulation, SimulationTrend trend);
    bool setSimulation(bool enabled);
    void setSimulationTrend(SimulationTrend trend);
    bool sample(SensorData& output);

    bool isSimulation() const { return simulation_; }
    float simulationSlopePerMinute() const;

private:
    bool beginRealSensors();
    bool sampleSimulation(SensorData& output);

    Dht20Driver dht20_;
    LightSensorDriver light_;
    bool simulation_ = true;
    bool dhtReady_ = false;
    SimulationTrend trend_ = SimulationTrend::STABLE;
    uint32_t simulationStartMs_ = 0;
};
