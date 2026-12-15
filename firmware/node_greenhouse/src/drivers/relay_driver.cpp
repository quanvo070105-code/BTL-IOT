// Actuator driver for the OhStem modules on Yolo UNO:
//   fan  -> mini DC fan module (digital, active HIGH)
//   pump -> USB power output module driving a USB mini pump (digital, active HIGH)
//   led  -> RGB LED module with 4 x WS2812 (NeoPixel)
// Each output drives both GPIOs of its Grove port (see app_config.h).
#include "drivers/relay_driver.h"
#include "common/app_config.h"

#if GH_RELAYS_ENABLED
#include <Adafruit_NeoPixel.h>
namespace {
Adafruit_NeoPixel gLedA(GH_LED_COUNT, GH_LED_PIN_A, NEO_GRB + NEO_KHZ800);
Adafruit_NeoPixel gLedB(GH_LED_COUNT, GH_LED_PIN_B, NEO_GRB + NEO_KHZ800);

uint8_t levelFor(bool enabled) {
    return (enabled != GH_OUTPUT_ACTIVE_LOW) ? HIGH : LOW;
}

void writePair(int pinA, int pinB, bool enabled) {
    digitalWrite(pinA, levelFor(enabled));
    digitalWrite(pinB, levelFor(enabled));
}

void writeLed(bool enabled) {
    const uint32_t color = enabled
        ? Adafruit_NeoPixel::Color(GH_LED_COLOR_R, GH_LED_COLOR_G, GH_LED_COLOR_B)
        : 0;
    gLedA.fill(color, 0, GH_LED_COUNT);
    gLedB.fill(color, 0, GH_LED_COUNT);
    gLedA.show();
    gLedB.show();
}
}  // namespace
#endif

namespace {
void logTransition(const char* name, bool previous, bool enabled, int pinA, int pinB) {
    if (previous == enabled) return;
    Serial.printf("# PERIPHERAL %s: %s -> %s (gpio=%d/%d%s)\n",
                  name, previous ? "ON" : "OFF", enabled ? "ON" : "OFF",
                  pinA, pinB, GH_RELAYS_ENABLED ? "" : " logical_only=true");
}
}  // namespace

void RelayDriver::begin() {
#if GH_RELAYS_ENABLED
    Serial.println("# Actuator outputs: ENABLED (fan D4-D3, pump D6-D5, RGB LED D8-D7)");
    const int pins[] = {GH_FAN_PIN_A, GH_FAN_PIN_B, GH_PUMP_PIN_A, GH_PUMP_PIN_B};
    for (int pin : pins) {
        digitalWrite(pin, levelFor(false));
        pinMode(pin, OUTPUT);
    }
    gLedA.begin();
    gLedB.begin();
    gLedA.setBrightness(GH_LED_BRIGHTNESS);
    gLedB.setBrightness(GH_LED_BRIGHTNESS);
    writeLed(false);
#else
    Serial.println("# Actuator outputs: DISABLED (logical state only)");
#endif
    pumpOn_ = fanOn_ = ledOn_ = false;
}

void RelayDriver::writeRelay(int pin, bool enabled) {
    (void)pin;
    (void)enabled;  // kept for header compatibility; outputs are written per device below
}

void RelayDriver::setPump(bool enabled) {
    logTransition("pump", pumpOn_, enabled, GH_PUMP_PIN_A, GH_PUMP_PIN_B);
    pumpOn_ = enabled;
#if GH_RELAYS_ENABLED
    writePair(GH_PUMP_PIN_A, GH_PUMP_PIN_B, enabled);
#endif
}

void RelayDriver::setFan(bool enabled) {
    logTransition("fan", fanOn_, enabled, GH_FAN_PIN_A, GH_FAN_PIN_B);
    fanOn_ = enabled;
#if GH_RELAYS_ENABLED
    writePair(GH_FAN_PIN_A, GH_FAN_PIN_B, enabled);
#endif
}

void RelayDriver::setLed(bool enabled) {
    logTransition("led", ledOn_, enabled, GH_LED_PIN_A, GH_LED_PIN_B);
    ledOn_ = enabled;
#if GH_RELAYS_ENABLED
    writeLed(enabled);
#endif
}
