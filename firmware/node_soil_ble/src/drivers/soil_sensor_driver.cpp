#include "drivers/soil_sensor_driver.h"

void SoilSensorDriver::begin(int pin) {
    pin_ = pin;
    pinMode(pin_, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(pin_, ADC_11db);
}

uint16_t SoilSensorDriver::readRaw(uint8_t samples) {
    if (pin_ < 0) return 0;
    if (samples == 0) samples = 1;

    uint32_t total = 0;
    for (uint8_t i = 0; i < samples; ++i) {
        total += static_cast<uint16_t>(analogRead(pin_));
        delay(3);
    }
    return static_cast<uint16_t>(total / samples);
}

uint8_t SoilSensorDriver::toMoisturePercent(
    uint16_t raw,
    uint16_t dryRaw,
    uint16_t wetRaw
) const {
    if (dryRaw == wetRaw) return 0;

    // Supports both sensor polarities. Store measured endpoint ADC values in
    // app_config.h rather than assuming that wet always means a lower reading.
    float percent =
        (static_cast<float>(raw) - static_cast<float>(dryRaw)) * 100.0f /
        (static_cast<float>(wetRaw) - static_cast<float>(dryRaw));

    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    return static_cast<uint8_t>(percent + 0.5f);
}
