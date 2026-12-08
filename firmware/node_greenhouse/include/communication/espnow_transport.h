#pragma once

#include <Arduino.h>
#include <stdint.h>

struct EspNowRxPacket {
    uint8_t sourceMac[6];
    uint8_t data[32];
    uint8_t length;
};

namespace EspNowTransport {
    bool begin(const uint8_t peerMac[6], uint8_t channel);
    bool receive(EspNowRxPacket& packet);
    bool send(const uint8_t* destinationMac, const uint8_t* data, size_t length);
    bool isReady();
}
