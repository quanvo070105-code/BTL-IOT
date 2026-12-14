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
// Yolo UNO peripherals
// -----------------------------------------------------------------------------
// DHT20: connect to one of the Yolo UNO I2C ports.
static constexpr int GH_I2C_SDA_PIN = 11;       // SDA
static constexpr int GH_I2C_SCL_PIN = 12;       // SCL
static constexpr uint8_t GH_DHT20_I2C_ADDRESS = 0x38;

// Light sensor: SIG -> A0 (GPIO1).
static constexpr int GH_LIGHT_SENSOR_PIN = 1;   // A0
static constexpr uint16_t GH_LIGHT_ADC_DARK_RAW = 0;
static constexpr uint16_t GH_LIGHT_ADC_BRIGHT_RAW = 4095;
static constexpr uint8_t GH_LIGHT_ADC_SAMPLES = 8;

// LCD is not installed in the current hardware setup. Keep its driver and
// configuration available, but do not initialize it by default.
static constexpr uint8_t GH_LCD_I2C_ADDRESS = 0x27;
static constexpr uint8_t GH_LCD_COLUMNS = 16;
static constexpr uint8_t GH_LCD_ROWS = 2;

// Start with the installed physical sensors. Use `sim on` in Serial Monitor
// whenever simulated input is needed for testing.
#define GH_SENSOR_SIMULATION_DEFAULT 0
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
// Yolo UNO actuator / status LED outputs
// -----------------------------------------------------------------------------
// The existing RelayDriver API is retained. In this firmware version these
// outputs are simple ON/OFF GPIO signals (not variable-speed PWM control).
//
// Dual-channel USB switching module:
//   USB_OUTPUT1 -> D9  -> GPIO18 (currently unused)
//   USB_OUTPUT2 -> D10 -> GPIO41 (the pump is plugged into USB_OUTPUT2)
static constexpr int GH_USB_OUTPUT1_PIN = 18;   // D9
static constexpr int GH_USB_OUTPUT2_PIN = 41;   // D10
static constexpr int GH_PUMP_RELAY_PIN = GH_USB_OUTPUT2_PIN;

// Mini fan module: SIG -> D5 -> GPIO8.
static constexpr int GH_FAN_RELAY_PIN = 8;      // D5

// Use only the monochrome onboard LED confirmed by the user's test code.
// Do not configure or initialize the RGB NeoPixel in this firmware setup.
static constexpr int GH_LED_RELAY_PIN = 48;     // Monochrome onboard LED

// Enable the three configured outputs. All are active HIGH in the current
// module examples/tested LED code: HIGH = ON, LOW = OFF.
#define GH_RELAYS_ENABLED            1
static constexpr bool GH_RELAY_ACTIVE_LOW = false;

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
