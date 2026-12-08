
#ifndef BLE_PARSER_H
#define BLE_PARSER_H

#include <stdint.h>
#include <stddef.h>

#include "common/soil_decode.h"

namespace BleParser {

    bool parseManufacturerData(
        const uint8_t* payload,
        size_t payloadLength,
        int8_t rssi,
        SoilDecode& output
    );

}

#endif
