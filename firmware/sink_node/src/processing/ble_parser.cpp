
#include "processing/ble_parser.h"
#include "common/app_config.h"
#include "protocol.h"

namespace {

    constexpr uint8_t AD_TYPE_MANUFACTURER = 0xFF;

    constexpr uint8_t EXPECTED_COMPANY_ID_LOW  = 0xFF;
    constexpr uint8_t EXPECTED_COMPANY_ID_HIGH = 0xFF;

    constexpr uint8_t EXPECTED_MAGIC_0 = 'G';
    constexpr uint8_t EXPECTED_MAGIC_1 = 'H';

    constexpr uint8_t EXPECTED_BLE_VERSION = PROTO_VER;
    constexpr uint8_t EXPECTED_SOIL_NODE_ID = SOIL_NODE_ID;

    constexpr uint8_t MANUFACTURER_DATA_LENGTH = 11;

    uint16_t readUint16LE(const uint8_t* data) {
        return static_cast<uint16_t>(data[0]) |
               (static_cast<uint16_t>(data[1]) << 8);
    }

    bool parseManufacturerValue(
        const uint8_t* data,
        size_t length,
        int8_t rssi,
        SoilDecode& output
    ) {
        if (length != MANUFACTURER_DATA_LENGTH) {
            return false;
        }

        // Company ID: 0xFFFF.
        if (data[0] != EXPECTED_COMPANY_ID_LOW ||
            data[1] != EXPECTED_COMPANY_ID_HIGH) {
            return false;
        }

        // Magic bytes: 'G', 'H'.
        if (data[2] != EXPECTED_MAGIC_0 ||
            data[3] != EXPECTED_MAGIC_1) {
            return false;
        }

        // BLE protocol version.
        if (data[4] != EXPECTED_BLE_VERSION) {
            return false;
        }

        // Soil node ID.
        if (data[5] != EXPECTED_SOIL_NODE_ID) {
            return false;
        }

        const uint16_t seq =
            readUint16LE(&data[6]);

        const uint8_t soilMoist = data[8];

        const uint16_t battX100 =
            readUint16LE(&data[9]);

        // Validate soil moisture.
        if (soilMoist > 100) {
            return false;
        }

        // Battery voltage: 2.50 V den 4.20 V.
        if (battX100 < 250 || battX100 > 420) {
            return false;
        }

        output.seq = seq;
        output.soilMoist = soilMoist;
        output.battX100 = battX100;
        output.rssi = rssi;

        return true;
    }

}

namespace BleParser {

    bool parseManufacturerData(
        const uint8_t* payload,
        size_t payloadLength,
        int8_t rssi,
        SoilDecode& output
    ) {
        if (payload == nullptr || payloadLength == 0) {
            return false;
        }

        size_t index = 0;

        while (index < payloadLength) {

            // Byte dau tien la length cua AD structure.
            const uint8_t fieldLength = payload[index];

            // 0 danh dau ket thuc advertising data.
            if (fieldLength == 0) {
                break;
            }

            // Phai con du byte de doc AD structure.
            if (index + 1 + fieldLength > payloadLength) {
                return false;
            }

            // AD structure gom:
            // [Length][AD Type][AD Data...]
            const uint8_t adType = payload[index + 1];

            const uint8_t* adData = &payload[index + 2];

            const size_t adDataLength = fieldLength - 1;

            if (adType == AD_TYPE_MANUFACTURER) {

                return parseManufacturerValue(
                    adData,
                    adDataLength,
                    rssi,
                    output
                );
            }

            index += 1 + fieldLength;
        }

        return false;
    }

}
