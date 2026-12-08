#ifndef SOIL_DECODE_H
#define SOIL_DECODE_H

#include <stdint.h>

// -----------------------------------------------------------------------------
// Decoded Soil Node measurement
// -----------------------------------------------------------------------------

struct SoilDecode {
    uint16_t seq;
    uint8_t soilMoist;
    uint16_t battX100;
    int8_t rssi;
};

#endif