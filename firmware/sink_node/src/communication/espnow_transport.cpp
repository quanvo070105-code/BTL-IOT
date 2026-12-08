#include "communication/espnow_transport.h"

#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_idf_version.h>

#include <cstring>

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 1, 0)
#error "ESP-NOW RSSI requires ESP-IDF 5.1+ and esp_now_recv_info_t."
#endif

namespace {

QueueHandle_t gRxQueue = nullptr;
uint8_t gExpectedMac[6] = {};
uint8_t gChannel = ESPNOW_CHANNEL;
bool gReady = false;
bool gEspNowInitialized = false;
bool gReceiveCallbackRegistered = false;
uint32_t gQueueDrops = 0;

bool isExpectedNodeMac(const uint8_t* mac) {
    return mac != nullptr && memcmp(mac, gExpectedMac, sizeof(gExpectedMac)) == 0;
}

void onReceive(
    const esp_now_recv_info_t* info,
    const uint8_t* data,
    int length
) {
    if (info == nullptr || data == nullptr || length <= 0) return;
    if (!isExpectedNodeMac(info->src_addr)) return;

    if (length != static_cast<int>(sizeof(TelemetryMsg)) &&
        length != static_cast<int>(sizeof(AckMsg))) {
        return;
    }

    if (static_cast<size_t>(length) > ESPNOW_MAX_PACKET_SIZE) return;

    EspNowRxItem item = {};
    memcpy(item.srcMac, info->src_addr, sizeof(item.srcMac));
    item.rssi = (info->rx_ctrl != nullptr)
        ? static_cast<int8_t>(info->rx_ctrl->rssi)
        : static_cast<int8_t>(-100);
    item.len = static_cast<uint8_t>(length);
    memcpy(item.data, data, static_cast<size_t>(length));

    // ESP-NOW callbacks must stay short: copy the packet and enqueue it only.
    if (gRxQueue == nullptr || xQueueSend(gRxQueue, &item, 0) != pdPASS) {
        __atomic_add_fetch(&gQueueDrops, 1, __ATOMIC_RELAXED);
    }
}

void cleanupPartialInitialization() {
    if (gReceiveCallbackRegistered) {
        esp_now_unregister_recv_cb();
        gReceiveCallbackRegistered = false;
    }

    if (gEspNowInitialized) {
        if (esp_now_is_peer_exist(gExpectedMac)) {
            esp_now_del_peer(gExpectedMac);
        }
        esp_now_deinit();
        gEspNowInitialized = false;
    }

    if (gRxQueue != nullptr) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
    }

    gReady = false;
}

} // namespace

namespace EspNowTransport {

bool begin(const uint8_t* expectedMac, uint8_t channel) {
    if (expectedMac == nullptr || channel < 1 || channel > 14) return false;
    if (gReady) return true;

    // Clear resources left by an earlier, incomplete initialization attempt.
    cleanupPartialInitialization();

    memcpy(gExpectedMac, expectedMac, sizeof(gExpectedMac));
    gChannel = channel;

    gRxQueue = xQueueCreate(ESPNOW_RX_QUEUE_DEPTH, sizeof(EspNowRxItem));
    if (gRxQueue == nullptr) return false;

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    esp_err_t result = esp_wifi_set_channel(gChannel, WIFI_SECOND_CHAN_NONE);
    if (result != ESP_OK) {
        cleanupPartialInitialization();
        return false;
    }

    result = esp_now_init();
    if (result != ESP_OK) {
        cleanupPartialInitialization();
        return false;
    }
    gEspNowInitialized = true;

    result = esp_now_register_recv_cb(onReceive);
    if (result != ESP_OK) {
        cleanupPartialInitialization();
        return false;
    }
    gReceiveCallbackRegistered = true;

    esp_now_peer_info_t peerInfo = {};
    memcpy(peerInfo.peer_addr, gExpectedMac, sizeof(peerInfo.peer_addr));
    peerInfo.channel = gChannel;
    peerInfo.ifidx = WIFI_IF_STA;
    peerInfo.encrypt = false;

    if (!esp_now_is_peer_exist(gExpectedMac)) {
        result = esp_now_add_peer(&peerInfo);
        if (result != ESP_OK) {
            cleanupPartialInitialization();
            return false;
        }
    }

    gReady = true;
    return true;
}

bool receive(EspNowRxItem& item, TickType_t timeout) {
    if (gRxQueue == nullptr) return false;
    return xQueueReceive(gRxQueue, &item, timeout) == pdPASS;
}

esp_err_t send(
    const uint8_t* destinationMac,
    const uint8_t* data,
    size_t length
) {
    if (!gReady) return ESP_ERR_INVALID_STATE;

    if (destinationMac == nullptr || data == nullptr || length == 0 ||
        length > ESP_NOW_MAX_DATA_LEN) {
        return ESP_ERR_INVALID_ARG;
    }

    return esp_now_send(destinationMac, data, length);
}

uint32_t getQueueDrops() {
    return __atomic_load_n(&gQueueDrops, __ATOMIC_RELAXED);
}

bool isReady() {
    return gReady;
}

void end() {
    cleanupPartialInitialization();
    memset(gExpectedMac, 0, sizeof(gExpectedMac));
}

} // namespace EspNowTransport
