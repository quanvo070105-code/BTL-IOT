#include "drivers/lcd_driver.h"
#include "common/app_config.h"

LcdDriver::LcdDriver()
    : lcd_(GH_LCD_I2C_ADDRESS, GH_LCD_COLUMNS, GH_LCD_ROWS) {}

void LcdDriver::begin() {
    lcd_.init();
    lcd_.backlight();
    lcd_.clear();
    ready_ = true;
}

void LcdDriver::showStartup(const char* message) {
    if (!ready_) return;
    lcd_.clear();
    lcd_.setCursor(0, 0);
    lcd_.print("GREENHOUSE NODE");
    lcd_.setCursor(0, 1);
    lcd_.print(message != nullptr ? message : "Starting...");
}

void LcdDriver::showReadings(
    const SensorData& data,
    bool pumpOn,
    bool fanOn,
    bool ledOn,
    bool autoMode,
    bool hasSeenSink,
    bool linkLost,
    bool statePage
) {
    if (!ready_) return;

    char line0[17] = {};
    char line1[17] = {};

    if (!statePage) {
        snprintf(line0, sizeof(line0), "T:%4.1fC H:%2.0f%%",
                 data.temperatureC, data.humidityPercent);
        snprintf(line1, sizeof(line1), "LIGHT: %3u%%",
                 static_cast<unsigned>(data.lightPercent));
    } else {
        snprintf(line0, sizeof(line0), "P%u F%u L%u %s",
                 pumpOn ? 1U : 0U,
                 fanOn ? 1U : 0U,
                 ledOn ? 1U : 0U,
                 autoMode ? "AUTO" : "MAN");

        if (linkLost) {
            snprintf(line1, sizeof(line1), "NO LINK PUMP OFF");
        } else if (hasSeenSink) {
            snprintf(line1, sizeof(line1), "Sink: connected");
        } else {
            snprintf(line1, sizeof(line1), "Waiting for Sink");
        }
    }

    lcd_.setCursor(0, 0);
    lcd_.print("                ");
    lcd_.setCursor(0, 0);
    lcd_.print(line0);

    lcd_.setCursor(0, 1);
    lcd_.print("                ");
    lcd_.setCursor(0, 1);
    lcd_.print(line1);
}

void LcdDriver::showSensorError() {
    if (!ready_) return;
    lcd_.setCursor(0, 0);
    lcd_.print("DHT20 READ ERROR");
    lcd_.setCursor(0, 1);
    lcd_.print("Check I2C wiring ");
}
