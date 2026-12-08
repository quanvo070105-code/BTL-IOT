#include "drivers/dht20_driver.h"
#include <math.h>

namespace {
constexpr uint8_t CMD_INITIALIZE[3] = {0xBE, 0x08, 0x00};
constexpr uint8_t CMD_MEASURE[3]   = {0xAC, 0x33, 0x00};
constexpr uint32_t RAW_20BIT_MAX = 1048576UL;
}

bool Dht20Driver::begin(TwoWire& wire, uint8_t address) {
    wire_ = &wire;
    address_ = address;

    wire_->beginTransmission(address_);
    if (wire_->endTransmission() != 0) {
        return false;
    }

    delay(10);

    // Read status. If the calibration bit is clear, request sensor initialization.
    if (wire_->requestFrom(static_cast<int>(address_), 1) == 1) {
        const uint8_t status = static_cast<uint8_t>(wire_->read());
        if ((status & 0x08U) == 0U) {
            if (!writeCommand(CMD_INITIALIZE, sizeof(CMD_INITIALIZE))) {
                return false;
            }
            delay(10);
        }
    }

    return true;
}

bool Dht20Driver::writeCommand(const uint8_t* data, size_t length) {
    if (wire_ == nullptr || data == nullptr || length == 0) return false;

    wire_->beginTransmission(address_);
    const size_t written = wire_->write(data, length);
    const uint8_t result = wire_->endTransmission();
    return written == length && result == 0;
}

bool Dht20Driver::read(float& temperatureC, float& humidityPercent) {
    if (wire_ == nullptr) return false;
    if (!writeCommand(CMD_MEASURE, sizeof(CMD_MEASURE))) return false;

    // DHT20 measurement conversion takes up to about 80 ms.
    delay(85);

    if (wire_->requestFrom(static_cast<int>(address_), 7) != 7) {
        return false;
    }

    uint8_t data[7] = {};
    for (uint8_t i = 0; i < 7; ++i) {
        if (!wire_->available()) return false;
        data[i] = static_cast<uint8_t>(wire_->read());
    }

    // Bit 7 set means the sensor is still busy.
    if ((data[0] & 0x80U) != 0U) return false;

    const uint32_t rawHumidity =
        (static_cast<uint32_t>(data[1]) << 12U) |
        (static_cast<uint32_t>(data[2]) << 4U) |
        (static_cast<uint32_t>(data[3]) >> 4U);

    const uint32_t rawTemperature =
        (static_cast<uint32_t>(data[3] & 0x0FU) << 16U) |
        (static_cast<uint32_t>(data[4]) << 8U) |
        static_cast<uint32_t>(data[5]);

    const float humidity =
        (static_cast<float>(rawHumidity) / static_cast<float>(RAW_20BIT_MAX)) * 100.0f;
    const float temperature =
        (static_cast<float>(rawTemperature) / static_cast<float>(RAW_20BIT_MAX)) * 200.0f - 50.0f;

    if (!isfinite(temperature) || !isfinite(humidity)) return false;
    if (temperature < -40.0f || temperature > 85.0f) return false;
    if (humidity < 0.0f || humidity > 100.0f) return false;

    temperatureC = temperature;
    humidityPercent = humidity;
    return true;
}
