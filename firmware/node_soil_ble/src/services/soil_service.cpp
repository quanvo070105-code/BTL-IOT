#include "services/soil_service.h"

#include "common/app_config.h"

void SoilService::begin(bool simulation) {
    simulation_ = simulation;
    simulatedMoisture_ = SOIL_SIMULATION_INITIAL_MOISTURE;
    if (!simulation_) {
        sensor_.begin(SOIL_ADC_PIN);
        Serial.printf("# Soil source: REAL ADC, pin=%d\n", SOIL_ADC_PIN);
    } else {
        Serial.println("# Soil source: SIMULATION (ADC driver not started)");
    }
}

bool SoilService::setSimulation(bool enabled) {
    if (simulation_ == enabled) return true;
    simulation_ = enabled;
    if (!simulation_) {
        sensor_.begin(SOIL_ADC_PIN);
        Serial.printf("# Soil source changed to REAL ADC, pin=%d\n", SOIL_ADC_PIN);
    } else {
        Serial.println("# Soil source changed to SIMULATION; ADC is not read");
    }
    return true;
}

void SoilService::setSimulatedMoisture(uint8_t percent) {
    simulatedMoisture_ = percent > 100 ? 100 : percent;
}

SoilReading SoilService::sample() {
    SoilReading reading = {};
    if (simulation_) {
        reading.moisturePercent = simulatedMoisture_;
        const int32_t raw = static_cast<int32_t>(SOIL_ADC_DRY_RAW) +
            (static_cast<int32_t>(SOIL_ADC_WET_RAW) - SOIL_ADC_DRY_RAW) *
            simulatedMoisture_ / 100;
        reading.rawAdc = static_cast<uint16_t>(raw < 0 ? 0 : (raw > SOIL_ADC_MAX ? SOIL_ADC_MAX : raw));
    } else {
        reading.rawAdc = sensor_.readRaw(SOIL_ADC_SAMPLES);
        reading.moisturePercent = sensor_.toMoisturePercent(
            reading.rawAdc, SOIL_ADC_DRY_RAW, SOIL_ADC_WET_RAW);
    }
    reading.batteryX100 = SOIL_BATTERY_X100_FIXED;
    reading.sampledAtMs = millis();
    return reading;
}
