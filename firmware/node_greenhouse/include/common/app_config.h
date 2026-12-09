#pragma once

#include <stdint.h>
#include <stddef.h>
#include <sdkconfig.h>   // CONFIG_IDF_TARGET_* for the output guard below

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
static constexpr int GH_LIGHT_SENSOR_PIN = 1;     // A0 (yellow port "A1 - A0")
static constexpr int GH_LIGHT_SENSOR_ALT_PIN = 2; // A1, other GPIO of the same port (see 'probe')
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
// Actuator outputs (OhStem modules on Yolo UNO Grove ports)
// -----------------------------------------------------------------------------
// Each 4-pin Grove port carries TWO GPIOs (label "D4 - D3" = GPIO7 / GPIO6).
// A module wires its SIG to one of them, so every output drives BOTH GPIOs of
// its port; the unused one is NC on the module, so this is harmless.
//
//   Fan   : mini DC fan module (transistor, active HIGH) -> white port "D4 - D3"
//   Pump  : USB power output module + USB mini pump      -> white port "D6 - D5"
//   LED   : RGB LED module, 4 x WS2812 (NeoPixel)        -> white port "D8 - D7"
//   DHT20 : I2C                                          -> any red I2C port
//   Light : light sensor module (analog)                 -> yellow port "A1 - A0"
// Outputs only on ESP32-S3 (Yolo UNO). On a classic ESP32 (env esp32dev) GPIO6..11
// are the SPI flash pins, so driving them would crash the board.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
#define GH_RELAYS_ENABLED          1      // 0 = logical state only (no GPIO output)
#else
#define GH_RELAYS_ENABLED          0
#endif
static constexpr bool GH_OUTPUT_ACTIVE_LOW = false;
static constexpr int GH_FAN_PIN_A  = 6;   // D3
static constexpr int GH_FAN_PIN_B  = 7;   // D4
static constexpr int GH_PUMP_PIN_A = 8;   // D5
static constexpr int GH_PUMP_PIN_B = 9;   // D6
static constexpr int GH_LED_PIN_A  = 10;  // D7
static constexpr int GH_LED_PIN_B  = 17;  // D8
static constexpr uint8_t GH_LED_COUNT = 4;
static constexpr uint8_t GH_LED_BRIGHTNESS = 120;          // 0..255
static constexpr uint8_t GH_LED_COLOR_R = 255;             // grow light: red + blue
static constexpr uint8_t GH_LED_COLOR_G = 40;
static constexpr uint8_t GH_LED_COLOR_B = 200;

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
