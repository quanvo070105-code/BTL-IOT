// Actuator driver for the Yolo UNO greenhouse node:
//   fan  -> OhStem mini fan module, SIG on D5 (GPIO8), active HIGH
//   pump -> OhStem 2-channel USB switching module on D10-D9; the pump is
//           plugged into USB_OUTPUT2 = D10 (GPIO21). USB_OUTPUT1 (D9, GPIO18)
//           is unused and held OFF.
//   led  -> monochrome onboard LED, D13 (GPIO48)
// Pin numbers live in include/common/app_config.h.
#include "drivers/relay_driver.h"
#include "common/app_config.h"

namespace {
#if GH_RELAYS_ENABLED
uint8_t levelFor(bool enabled) {
    return (enabled != GH_RELAY_ACTIVE_LOW) ? HIGH : LOW;
}
#endif

void logTransition(const char* name, bool previous, bool enabled, int pin) {
    if (previous == enabled) return;
    Serial.printf("# PERIPHERAL %s: %s -> %s (gpio=%d%s)\n",
                  name, previous ? "ON" : "OFF", enabled ? "ON" : "OFF",
                  pin, GH_RELAYS_ENABLED ? "" : " logical_only=true");
}
}  // namespace

void RelayDriver::begin() {
#if GH_RELAYS_ENABLED
    Serial.printf("# Actuator outputs: ENABLED (fan D5=GPIO%d, pump USB_OUTPUT2 D10=GPIO%d, "
                  "LED D13=GPIO%d)\n", GH_FAN_RELAY_PIN, GH_PUMP_RELAY_PIN, GH_LED_RELAY_PIN);
    const int pins[] = {GH_FAN_RELAY_PIN, GH_USB_OUTPUT1_PIN, GH_USB_OUTPUT2_PIN, GH_LED_RELAY_PIN};
    for (int pin : pins) {
        digitalWrite(pin, levelFor(false));  // set the OFF level before enabling the output
        pinMode(pin, OUTPUT);
    }
#else
    Serial.println("# Actuator outputs: DISABLED (logical state only)");
#endif
    pumpOn_ = fanOn_ = ledOn_ = false;
}

void RelayDriver::writeRelay(int pin, bool enabled) {
#if GH_RELAYS_ENABLED
    digitalWrite(pin, levelFor(enabled));
#else
    (void)pin;
    (void)enabled;
#endif
}

void RelayDriver::setPump(bool enabled) {
    logTransition("pump", pumpOn_, enabled, GH_PUMP_RELAY_PIN);
    pumpOn_ = enabled;
    writeRelay(GH_PUMP_RELAY_PIN, enabled);
}

void RelayDriver::setFan(bool enabled) {
    logTransition("fan", fanOn_, enabled, GH_FAN_RELAY_PIN);
    fanOn_ = enabled;
    writeRelay(GH_FAN_RELAY_PIN, enabled);
}

void RelayDriver::setLed(bool enabled) {
    logTransition("led", ledOn_, enabled, GH_LED_RELAY_PIN);
    ledOn_ = enabled;
    writeRelay(GH_LED_RELAY_PIN, enabled);
}
