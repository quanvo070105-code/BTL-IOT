#include "drivers/relay_driver.h"
#include "common/app_config.h"

namespace {
void logRelayTransition(
    const char* name,
    bool previous,
    bool enabled,
    int pin
) {
    if (previous == enabled) return;

#if GH_RELAYS_ENABLED
    const uint8_t level = enabled
        ? (GH_RELAY_ACTIVE_LOW ? LOW : HIGH)
        : (GH_RELAY_ACTIVE_LOW ? HIGH : LOW);
    Serial.printf(
        "# PERIPHERAL %s: %s -> %s (gpio=%d level=%s)\n",
        name,
        previous ? "ON" : "OFF",
        enabled ? "ON" : "OFF",
        pin,
        level == HIGH ? "HIGH" : "LOW"
    );
#else
    Serial.printf(
        "# PERIPHERAL %s: %s -> %s (logical_only=true gpio=%d)\n",
        name,
        previous ? "ON" : "OFF",
        enabled ? "ON" : "OFF",
        pin
    );
#endif
}
}

void RelayDriver::begin() {
#if GH_RELAYS_ENABLED
    Serial.println("# GPIO relay outputs: ENABLED");
    const uint8_t offLevel = GH_RELAY_ACTIVE_LOW ? HIGH : LOW;
    digitalWrite(GH_PUMP_RELAY_PIN, offLevel);
    digitalWrite(GH_FAN_RELAY_PIN, offLevel);
    digitalWrite(GH_LED_RELAY_PIN, offLevel);
    pinMode(GH_PUMP_RELAY_PIN, OUTPUT);
    pinMode(GH_FAN_RELAY_PIN, OUTPUT);
    pinMode(GH_LED_RELAY_PIN, OUTPUT);
#else
    Serial.println("# GPIO relay outputs: DISABLED (logical state only)");
#endif
    setPump(false);
    setFan(false);
    setLed(false);
}

void RelayDriver::writeRelay(int pin, bool enabled) {
#if GH_RELAYS_ENABLED
    const uint8_t onLevel = GH_RELAY_ACTIVE_LOW ? LOW : HIGH;
    const uint8_t offLevel = GH_RELAY_ACTIVE_LOW ? HIGH : LOW;
    digitalWrite(pin, enabled ? onLevel : offLevel);
#else
    (void)pin;
    (void)enabled;
#endif
}

void RelayDriver::setPump(bool enabled) {
    const bool previous = pumpOn_;
    pumpOn_ = enabled;
    logRelayTransition("pump", previous, enabled, GH_PUMP_RELAY_PIN);
    writeRelay(GH_PUMP_RELAY_PIN, enabled);
}

void RelayDriver::setFan(bool enabled) {
    const bool previous = fanOn_;
    fanOn_ = enabled;
    logRelayTransition("fan", previous, enabled, GH_FAN_RELAY_PIN);
    writeRelay(GH_FAN_RELAY_PIN, enabled);
}

void RelayDriver::setLed(bool enabled) {
    const bool previous = ledOn_;
    ledOn_ = enabled;
    logRelayTransition("led", previous, enabled, GH_LED_RELAY_PIN);
    writeRelay(GH_LED_RELAY_PIN, enabled);
}
