#pragma once

#include <stdint.h>

#define SOIL_NODE_ID                 0x02
#define SOIL_FIRMWARE_VERSION        "1.1.0"
#define SOIL_DEVICE_NAME             "SOIL_BLE_01"
#define SOIL_MEASUREMENT_INTERVAL_MS 10000UL
#define SOIL_ADV_INTERVAL_UNITS      1600 // 1 second; BLE units are 0.625 ms.

// Both Node boards are Yolo UNO / ESP32-S3. A0 is GPIO1 in the bundled variant.
// Moisture Sensor module (OhStem, analog) -> yellow port "A1 - A0" (GPIO2 / GPIO1).
static constexpr int SOIL_ADC_PIN = 1;      // A0
static constexpr int SOIL_ADC_ALT_PIN = 2;  // A1, other GPIO of the same port (see 'probe')
static constexpr uint8_t SOIL_ADC_SAMPLES = 12;
// Initial calibration placeholders only; replace with measured ADC readings
// from this exact probe in dry soil and well-watered soil.
static constexpr uint16_t SOIL_ADC_DRY_RAW = 0;
static constexpr uint16_t SOIL_ADC_WET_RAW = 2600;
static constexpr uint16_t SOIL_ADC_MAX = 4095;

// A real soil-moisture probe is connected to A0 on the Soil Node.
// Set to 1 only when bench-testing without the physical probe.
#define SOIL_SENSOR_SIMULATION_DEFAULT 0
static constexpr uint8_t SOIL_SIMULATION_INITIAL_MOISTURE = 45;
static constexpr uint16_t SOIL_BATTERY_X100_FIXED = 370; // fixed USB-powered placeholder