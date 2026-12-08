#ifndef ESPNOW_TRANSPORT_H
#define ESPNOW_TRANSPORT_H

#include <Arduino.h>
#include <stdint.h>
#include <stddef.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include <esp_now.h>

#include "protocol.h"
#include "common/app_config.h"

constexpr size_t ESPNOW_MAX_PACKET_SIZE =
    (sizeof(TelemetryMsg) > sizeof(AckMsg))
        ? sizeof(TelemetryMsg)
        : sizeof(AckMsg);

struct EspNowRxItem {
    uint8_t srcMac[6];
    int8_t rssi;
    uint8_t len;
    uint8_t data[ESPNOW_MAX_PACKET_SIZE];
};

namespace EspNowTransport {

    bool begin(const uint8_t* expectedMac, uint8_t channel = ESPNOW_CHANNEL);

    bool receive(EspNowRxItem& item, TickType_t timeout = 0);

    esp_err_t send(
        const uint8_t* destinationMac,
        const uint8_t* data,
        size_t length
    );

    uint32_t getQueueDrops();
    bool isReady();
    void end();
}

#endif // ESPNOW_TRANSPORT_H
