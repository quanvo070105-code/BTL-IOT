#include "drivers/light_sensor_driver.h"

void LightSensorDriver::begin(int pin) {
    pin_ = pin;
    pinMode(pin_, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(pin_, ADC_11db);
}

uint16_t LightSensorDriver::readRaw(uint8_t samples) {
    if (pin_ < 0) return 0;
    if (samples == 0) samples = 1;

    uint32_t sum = 0;
    for (uint8_t i = 0; i < samples; ++i) {
        sum += static_cast<uint16_t>(analogRead(pin_));
        delay(2);
    }
    return static_cast<uint16_t>(sum / samples);
}

uint8_t LightSensorDriver::toPercent(
    uint16_t raw,
    uint16_t darkRaw,
    uint16_t brightRaw
) const {
    if (darkRaw == brightRaw) return 0;

    // This formula supports either sensor polarity. The two calibration values
    // define the raw readings corresponding to 0% (dark) and 100% (bright).
    float percent =
        (static_cast<float>(raw) - static_cast<float>(darkRaw)) * 100.0f /
        (static_cast<float>(brightRaw) - static_cast<float>(darkRaw));

    if (percent < 0.0f) percent = 0.0f;
    if (percent > 100.0f) percent = 100.0f;
    return static_cast<uint8_t>(percent + 0.5f);
}
