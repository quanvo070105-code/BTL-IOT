#pragma once

#include <stdint.h>
#include <stddef.h>

// -----------------------------------------------------------------------------
// Protocol / radio
// -----------------------------------------------------------------------------
#define GH_NODE_ID                 0x01
#define GH_FIRMWARE_VERSION        "1.1.0"
#define GH_TELEMETRY_INTERVAL_MS   5000UL
#define GH_SINK_TIMEOUT_MS         60000UL
#define GH_COMMAND_QUEUE_LENGTH    8
#define GH_COMMAND_PACKET_MAX      32

// Sink Node STA MAC from shared/device.md. Verify again after reflashing Sink.
static constexpr uint8_t GH_SINK_MAC[6] = {
    0xE0, 0x72, 0xA1, 0xD5, 0x64, 0xB0
};

// -----------------------------------------------------------------------------
// Yolo UNO peripherals (all external modules are optional)
// -----------------------------------------------------------------------------
static constexpr int GH_I2C_SDA_PIN = 11;
static constexpr int GH_I2C_SCL_PIN = 12;
static constexpr int GH_LIGHT_SENSOR_PIN = 1; // Yolo UNO A0
static constexpr uint16_t GH_LIGHT_ADC_DARK_RAW = 3500;
static constexpr uint16_t GH_LIGHT_ADC_BRIGHT_RAW = 800;
static constexpr uint8_t GH_LIGHT_ADC_SAMPLES = 8;
static constexpr uint8_t GH_DHT20_I2C_ADDRESS = 0x38;
static constexpr uint8_t GH_LCD_I2C_ADDRESS = 0x27;
static constexpr uint8_t GH_LCD_COLUMNS = 16;
static constexpr uint8_t GH_LCD_ROWS = 2;

// Boot without external sensors or LCD. Commands on the USB Serial Monitor can
// switch simulation/sensors/LCD at runtime; no reflash is needed for demo mode.
#define GH_SENSOR_SIMULATION_DEFAULT 1
#define GH_LCD_ENABLED_DEFAULT       0

// Simulation trend selector: stable is the safe default for first boot.
enum class SimulationTrend : uint8_t {
    STABLE = 0,
    WARMING = 1,
    COOLING = 2,
    HOT_DRY = 3,
    DARK = 4
};

// -----------------------------------------------------------------------------
// Relay outputs
// -----------------------------------------------------------------------------
// Keep real power outputs disabled unless the actual relay module/pinout has
// been verified. Commands still update logical state for Sink/Gateway testing.
#define GH_RELAYS_ENABLED          0
static constexpr int GH_PUMP_RELAY_PIN = 6;
static constexpr int GH_FAN_RELAY_PIN  = 7;
static constexpr int GH_LED_RELAY_PIN  = 15;
static constexpr bool GH_RELAY_ACTIVE_LOW = true;

// -----------------------------------------------------------------------------
// TinyML: trained model exported by ml/train.py (15 x 1-minute samples).
// -----------------------------------------------------------------------------
#define GH_ENABLE_TINYML            1
static constexpr uint32_t GH_TINYML_MINUTE_MS = 60000UL;
static constexpr size_t GH_TINYML_TENSOR_ARENA_BYTES = 20U * 1024U;

// -----------------------------------------------------------------------------
// Scheduler
// -----------------------------------------------------------------------------
static constexpr uint32_t GH_LCD_REFRESH_MS = 2000UL;
static constexpr uint16_t GH_ADC_MAX = 4095;
