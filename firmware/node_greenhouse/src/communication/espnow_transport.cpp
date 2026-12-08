#include "communication/espnow_transport.h"

#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <cstring>

namespace {
QueueHandle_t gRxQueue = nullptr;
bool gReady = false;

void onDataReceived(const esp_now_recv_info_t* info,
                    const uint8_t* data, int length) {
    if (info == nullptr || info->src_addr == nullptr || gRxQueue == nullptr ||
        data == nullptr || length <= 0 || length > 32) return;

    EspNowRxPacket packet = {};
    memcpy(packet.sourceMac, info->src_addr, sizeof(packet.sourceMac));
    packet.length = static_cast<uint8_t>(length);
    memcpy(packet.data, data, static_cast<size_t>(length));
    xQueueSend(gRxQueue, &packet, 0);
}
}

namespace EspNowTransport {

bool begin(const uint8_t peerMac[6], uint8_t channel) {
    if (gReady) return true;
    if (peerMac == nullptr) return false;

    gRxQueue = xQueueCreate(8, sizeof(EspNowRxPacket));
    if (gRxQueue == nullptr) return false;

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    WiFi.setSleep(false);

    const esp_err_t channelResult = esp_wifi_set_channel(
        channel, WIFI_SECOND_CHAN_NONE);
    if (channelResult != ESP_OK) return false;

    if (esp_now_init() != ESP_OK) return false;
    if (esp_now_register_recv_cb(onDataReceived) != ESP_OK) return false;

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, peerMac, 6);
    peer.channel = channel;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;

    if (!esp_now_is_peer_exist(peerMac)) {
        if (esp_now_add_peer(&peer) != ESP_OK) return false;
    }

    gReady = true;
    return true;
}

bool receive(EspNowRxPacket& packet) {
    if (gRxQueue == nullptr) return false;
    return xQueueReceive(gRxQueue, &packet, 0) == pdPASS;
}

bool send(const uint8_t* destinationMac, const uint8_t* data, size_t length) {
    if (!gReady || destinationMac == nullptr || data == nullptr || length == 0) {
        return false;
    }
    return esp_now_send(destinationMac, data, length) == ESP_OK;
}

bool isReady() {
    return gReady;
}

} // namespace EspNowTransport
