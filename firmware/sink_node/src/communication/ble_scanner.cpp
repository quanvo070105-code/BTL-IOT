#include "communication/ble_scanner.h"

#include <cstring>
#include <vector>

namespace {

QueueHandle_t gRxQueue = nullptr;
NimBLEScan* gBleScan = nullptr;
bool gNimBLEInitialized = false;
bool gInitialized = false;
bool gReady = false;
uint32_t gQueueDrops = 0;

class SoilScanCallbacks : public NimBLEScanCallbacks {
public:
    void onResult(const NimBLEAdvertisedDevice* device) override {
        if (device == nullptr || gRxQueue == nullptr) return;

        const std::vector<uint8_t>& payload = device->getPayload();
        if (payload.empty() || payload.size() > BLE_ADV_PAYLOAD_MAX) return;

        BleRxItem item = {};
        item.rssi = static_cast<int8_t>(device->getRSSI());
        item.len = static_cast<uint8_t>(payload.size());
        memcpy(item.payload, payload.data(), payload.size());

        if (xQueueSend(gRxQueue, &item, 0) != pdPASS) {
            __atomic_add_fetch(&gQueueDrops, 1, __ATOMIC_RELAXED);
        }
    }
};

SoilScanCallbacks& scanCallbacks() {
    // Defer construction until BLE is initialized from application code.
    static SoilScanCallbacks instance;
    return instance;
}

bool configureScanner() {
    if (gBleScan == nullptr) return false;

    gBleScan->setScanCallbacks(&scanCallbacks(), true);
    gBleScan->setActiveScan(false); // Passive scan.
    gBleScan->setInterval(BLE_SCAN_INTERVAL_MS);
    gBleScan->setWindow(BLE_SCAN_WINDOW_MS);
    gBleScan->setDuplicateFilter(0); // Deduplication is performed by sequence number.
    gBleScan->setMaxResults(0);       // Callback-only mode.

    return true;
}

} // namespace

namespace BleScanner {

bool begin() {
    if (gInitialized) {
        return restart();
    }

    if (gRxQueue == nullptr) {
        gRxQueue = xQueueCreate(BLE_RX_QUEUE_DEPTH, sizeof(BleRxItem));
        if (gRxQueue == nullptr) return false;
    }

    if (!gNimBLEInitialized) {
        NimBLEDevice::init("BTL-IOT-SINK");
        gNimBLEInitialized = true;
    }

    gBleScan = NimBLEDevice::getScan();
    if (gBleScan == nullptr) {
        gReady = false;
        return false;
    }

    if (!configureScanner()) {
        gReady = false;
        return false;
    }

    gInitialized = true;
    return restart();
}

bool receive(BleRxItem& item, TickType_t timeout) {
    if (gRxQueue == nullptr) return false;

    return xQueueReceive(gRxQueue, &item, timeout) == pdPASS;
}

bool restart() {
    if (!gInitialized || gBleScan == nullptr) return false;

    if (gBleScan->isScanning()) {
        gReady = true;
        return true;
    }

    if (!gBleScan->start(0, false, false)) {
        gReady = false;
        return false;
    }

    gReady = true;
    return true;
}

bool isScanning() {
    return gBleScan != nullptr && gBleScan->isScanning();
}

bool isInitialized() {
    return gInitialized && gRxQueue != nullptr;
}

bool isReady() {
    return gReady;
}

uint32_t getQueueDrops() {
    return __atomic_load_n(&gQueueDrops, __ATOMIC_RELAXED);
}

void end() {
    if (gBleScan != nullptr && gBleScan->isScanning()) {
        gBleScan->stop();
    }

    if (gRxQueue != nullptr) {
        vQueueDelete(gRxQueue);
        gRxQueue = nullptr;
    }

    gReady = false;
    gInitialized = false;
}

} // namespace BleScanner
