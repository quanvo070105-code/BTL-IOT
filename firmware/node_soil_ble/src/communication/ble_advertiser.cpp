#include "communication/ble_advertiser.h"

#include <NimBLEDevice.h>
#include <string>
#include "common/app_config.h"
#include "protocol.h"

namespace {
NimBLEAdvertising* gAdvertising = nullptr;

// Byte layout must match Sink's src/processing/ble_parser.cpp exactly:
// [Company ID LE 2][Magic 'G','H'][version][node id][seq LE 2]
// [soil moisture %][battery voltage x100 LE 2] = 11 bytes.
void buildManufacturerPayload(const SoilReading& reading, uint16_t sequence,
                              uint8_t payload[11]) {
    payload[0] = 0xFF; // Company ID 0xFFFF, little-endian.
    payload[1] = 0xFF;
    payload[2] = 'G';
    payload[3] = 'H';
    payload[4] = PROTO_VER;
    payload[5] = SOIL_NODE_ID;
    payload[6] = static_cast<uint8_t>(sequence & 0xFFU);
    payload[7] = static_cast<uint8_t>((sequence >> 8U) & 0xFFU);
    payload[8] = reading.moisturePercent;
    payload[9] = static_cast<uint8_t>(reading.batteryX100 & 0xFFU);
    payload[10] = static_cast<uint8_t>((reading.batteryX100 >> 8U) & 0xFFU);
}
}

bool BleAdvertiser::begin() {
    NimBLEDevice::init(SOIL_DEVICE_NAME);
    NimBLEDevice::setPower(ESP_PWR_LVL_P9);

    gAdvertising = NimBLEDevice::getAdvertising();
    if (gAdvertising == nullptr) return false;

    gAdvertising->setMinInterval(SOIL_ADV_INTERVAL_UNITS);
    gAdvertising->setMaxInterval(SOIL_ADV_INTERVAL_UNITS);
    started_ = true;
    return true;
}

bool BleAdvertiser::publish(const SoilReading& reading, uint16_t sequence) {
    if (!started_ || gAdvertising == nullptr) return false;

    uint8_t payload[11] = {};
    buildManufacturerPayload(reading, sequence, payload);

    NimBLEAdvertisementData advertisement;
    advertisement.setName(SOIL_DEVICE_NAME);
    advertisement.setManufacturerData(
        std::string(reinterpret_cast<const char*>(payload), sizeof(payload)));

    // Restart so the new measurement is guaranteed to be included in the
    // next advertising events, instead of relying on controller-side updates.
    gAdvertising->stop();
    if (!gAdvertising->setAdvertisementData(advertisement)) return false;
    return gAdvertising->start();
}
