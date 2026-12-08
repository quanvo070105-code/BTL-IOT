#include "services/sensor_service.h"

#include <Arduino.h>
#include <cmath>

#include "common/app_config.h"

namespace {
float clampFloat(float value, float low, float high) {
    if (value < low) return low;
    if (value > high) return high;
    return value;
}
}

bool SensorService::begin(bool simulation, SimulationTrend trend) {
    simulation_ = simulation;
    trend_ = trend;
    simulationStartMs_ = millis();

    if (simulation_) {
        dhtReady_ = true;
        Serial.println("# Sensor source: SIMULATION (DHT20/LDR drivers not started)");
        return true;
    }

    return beginRealSensors();
}

bool SensorService::beginRealSensors() {
    Wire.begin(GH_I2C_SDA_PIN, GH_I2C_SCL_PIN);
    Wire.setClock(100000);

    light_.begin(GH_LIGHT_SENSOR_PIN);
    dhtReady_ = dht20_.begin(Wire, GH_DHT20_I2C_ADDRESS);
    Serial.printf("# Sensor source: REAL, DHT20=%s, LDR=initialized\n",
                  dhtReady_ ? "ready" : "not found");
    return dhtReady_;
}

bool SensorService::setSimulation(bool enabled) {
    if (simulation_ == enabled) return true;

    simulation_ = enabled;
    if (simulation_) {
        simulationStartMs_ = millis();
        dhtReady_ = true;
        Serial.println("# Sensor source changed to SIMULATION; external sensors are not read");
        return true;
    }

    return beginRealSensors();
}

void SensorService::setSimulationTrend(SimulationTrend trend) {
    trend_ = trend;
    simulationStartMs_ = millis();
}

float SensorService::simulationSlopePerMinute() const {
    switch (trend_) {
        // Deliberately exaggerated demo slopes make the trend visible on the
        // serial monitor and easier for TinyML to classify during a bench test.
        case SimulationTrend::WARMING: return 0.35f;
        case SimulationTrend::COOLING: return -0.35f;
        case SimulationTrend::HOT_DRY: return 0.10f;
        case SimulationTrend::STABLE:
        case SimulationTrend::DARK:
        default: return 0.0f;
    }
}

bool SensorService::sampleSimulation(SensorData& output) {
    const uint32_t now = millis();
    const float elapsedMinutes = static_cast<float>(now - simulationStartMs_) / 60000.0f;
    float baseTemperature = 26.0f;
    float humidityBase = 66.0f;
    float humidityAmplitude = 2.0f;
    float lightBase = 52.0f;
    float lightAmplitude = 8.0f;

    switch (trend_) {
        case SimulationTrend::WARMING:
            // Fan rule: warming trend, but not yet hot-dry.
            baseTemperature = 32.0f;
            humidityBase = 58.0f;
            lightBase = 52.0f;
            break;
        case SimulationTrend::COOLING:
            // AI cooling case; fan should eventually turn off.
            baseTemperature = 22.0f;
            humidityBase = 74.0f;
            lightBase = 52.0f;
            break;
        case SimulationTrend::HOT_DRY:
            // Fan + pump rule: immediately crosses temp/humidity thresholds.
            baseTemperature = 36.0f;
            humidityBase = 40.0f;
            lightBase = 52.0f;
            break;
        case SimulationTrend::DARK:
            // LED rule: stable environment but low light.
            baseTemperature = 26.0f;
            humidityBase = 66.0f;
            lightBase = 8.0f;
            lightAmplitude = 2.0f;
            break;
        case SimulationTrend::STABLE:
        default:
            break;
    }

    const float temperature = baseTemperature + simulationSlopePerMinute() * elapsedMinutes;
    const float phase = static_cast<float>(now % 300000UL) / 300000.0f * 6.2831853f;
    output.temperatureC = clampFloat(temperature + 0.03f * sinf(phase), 16.0f, 42.0f);
    output.humidityPercent = clampFloat(
        humidityBase + humidityAmplitude * sinf(phase * 0.7f), 25.0f, 95.0f);
    output.lightPercent = static_cast<uint8_t>(clampFloat(
        lightBase + lightAmplitude * sinf(phase * 0.45f), 0.0f, 100.0f));

    const float raw = static_cast<float>(GH_LIGHT_ADC_DARK_RAW) +
        (static_cast<float>(GH_LIGHT_ADC_BRIGHT_RAW) - GH_LIGHT_ADC_DARK_RAW) *
        output.lightPercent / 100.0f;
    output.lightRaw = static_cast<uint16_t>(clampFloat(raw, 0.0f, GH_ADC_MAX));
    output.sampledAtMs = now;
    return true;
}

bool SensorService::sample(SensorData& output) {
    if (simulation_) return sampleSimulation(output);
    if (!dhtReady_) return false;

    float temperature = 0.0f;
    float humidity = 0.0f;
    if (!dht20_.read(temperature, humidity)) return false;

    const uint16_t lightRaw = light_.readRaw(GH_LIGHT_ADC_SAMPLES);
    output.temperatureC = temperature;
    output.humidityPercent = humidity;
    output.lightRaw = lightRaw;
    output.lightPercent = light_.toPercent(
        lightRaw, GH_LIGHT_ADC_DARK_RAW, GH_LIGHT_ADC_BRIGHT_RAW);
    output.sampledAtMs = millis();
    return true;
}
