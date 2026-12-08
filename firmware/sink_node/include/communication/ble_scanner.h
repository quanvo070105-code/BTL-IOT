#ifndef BLE_SCANNER_H
#define BLE_SCANNER_H

#include <Arduino.h>
#include <stdint.h>

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <NimBLEDevice.h>

#include "common/app_config.h"

struct BleRxItem {
    int8_t rssi;
    uint8_t len;
    uint8_t payload[BLE_ADV_PAYLOAD_MAX];
};

namespace BleScanner {

    // Initializes the queue and NimBLE scanner. A false return can mean that
    // initialization succeeded but the first scan start failed; in that case
    // isInitialized() remains true and restart() can recover the scan.
    bool begin();

    bool receive(BleRxItem& item, TickType_t timeout = 0);

    bool restart();
    bool isScanning();
    bool isInitialized();
    bool isReady();

    uint32_t getQueueDrops();

    void end();
}

#endif // BLE_SCANNER_H
