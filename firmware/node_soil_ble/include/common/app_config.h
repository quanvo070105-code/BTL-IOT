#pragma once

#include <stdint.h>

#define SOIL_NODE_ID                 0x02
#define SOIL_FIRMWARE_VERSION        "1.1.0"
#define SOIL_DEVICE_NAME             "SOIL_BLE_01"
#define SOIL_MEASUREMENT_INTERVAL_MS 10000UL
#define SOIL_ADV_INTERVAL_UNITS      1600 // 1 second; BLE units are 0.625 ms.

// Both Node boards are Yolo UNO / ESP32-S3. A0 is GPIO1 in the bundled variant.
static constexpr int SOIL_ADC_PIN = 1;
static constexpr uint8_t SOIL_ADC_SAMPLES = 12;
static constexpr uint16_t SOIL_ADC_DRY_RAW = 3000;
static constexpr uint16_t SOIL_ADC_WET_RAW = 1400;
static constexpr uint16_t SOIL_ADC_MAX = 4095;

// Start in simulation because the soil probe is not available during bench tests.
#define SOIL_SENSOR_SIMULATION_DEFAULT 1
static constexpr uint8_t SOIL_SIMULATION_INITIAL_MOISTURE = 45;
static constexpr uint16_t SOIL_BATTERY_X100_FIXED = 370; // fixed USB-powered placeholder
