#include "app/app_controller.h"

#include <Arduino.h>
#include <esp_mac.h>
#include <cstdlib>
#include <cstring>

#include "common/app_config.h"
#include "communication/ble_advertiser.h"
#include "services/soil_service.h"

namespace {
SoilService gSoil;
BleAdvertiser gBle;
bool gStarted = false;
bool gSimulation = SOIL_SENSOR_SIMULATION_DEFAULT != 0;
bool gPublishRequested = true;
uint16_t gSequence = 0;
uint32_t gLastMeasurementMs = 0;
char gConsoleLine[64] = {};
size_t gConsoleLength = 0;
bool gConsoleOverflow = false;

void printMacAddress() {
    uint8_t mac[6] = {};
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        Serial.printf("# SOIL_BLE_01 STA MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
                      mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
}

void printHelp() {
    Serial.println("# Soil node console commands:");
    Serial.println("#   sim on|off     switch simulated or real ADC source");
    Serial.println("#   moisture 0..100  set simulated moisture percent (SIM mode only)");
    Serial.println("#   status         print current source/value");
    Serial.println("#   probe          raw ADC of A0/A1 to find the soil sensor pin");
    Serial.println("#   help           show this help");
}

void handleConsoleLine(char* line) {
    while (*line == ' ' || *line == '\t') ++line;
    if (strcmp(line, "help") == 0) {
        printHelp();
    } else if (strcmp(line, "status") == 0) {
        Serial.printf("# status: source=%s, moisture=%u%%, last_seq=%u, adv_interval=1s, measurement_interval=10s\n",
                      gSimulation ? "SIM" : "REAL",
                      static_cast<unsigned>(gSoil.simulatedMoisture()),
                      static_cast<unsigned>(gSequence));
    } else if (strcmp(line, "sim on") == 0) {
        gSoil.setSimulation(true);
        gSimulation = true;
        gPublishRequested = true;
        Serial.println("# SIM mode ON");
    } else if (strcmp(line, "sim off") == 0) {
        gSoil.setSimulation(false);
        gSimulation = false;
        gPublishRequested = true;
        Serial.println("# SIM mode OFF; connect soil sensor to Yolo UNO A0 before expecting a meaningful value");
    } else if (strcmp(line, "probe") == 0) {
        analogReadResolution(12);
        Serial.printf("# probe ADC: A0(GPIO%d)=%d  A1(GPIO%d)=%d  -> dip the probe in water;\n",
                      SOIL_ADC_PIN, analogRead(SOIL_ADC_PIN),
                      SOIL_ADC_ALT_PIN, analogRead(SOIL_ADC_ALT_PIN));
        Serial.println("#   the pin whose value changes is the right SOIL_ADC_PIN; note dry/wet raw for calibration");
    } else if (strncmp(line, "moisture ", 9) == 0) {
        if (!gSimulation) {
            Serial.println("# moisture command is available only in SIM mode");
            return;
        }
        char* end = nullptr;
        const long value = strtol(line + 9, &end, 10);
        if (end == line + 9 || *end != '\0' || value < 0 || value > 100) {
            Serial.println("# Use: moisture 0..100");
            return;
        }
        gSoil.setSimulatedMoisture(static_cast<uint8_t>(value));
        gPublishRequested = true;
        Serial.printf("# Simulated soil moisture -> %ld%%\n", value);
    } else if (line[0] != '\0') {
        Serial.println("# Unknown command. Type help");
    }
}

void processConsole() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r') continue;
        if (ch == '\n') {
            if (!gConsoleOverflow && gConsoleLength > 0) {
                gConsoleLine[gConsoleLength] = '\0';
                handleConsoleLine(gConsoleLine);
            } else if (gConsoleOverflow) {
                Serial.println("# Console line too long; discarded");
            }
            gConsoleLength = 0;
            gConsoleOverflow = false;
            continue;
        }
        if (gConsoleLength < sizeof(gConsoleLine) - 1) gConsoleLine[gConsoleLength++] = ch;
        else gConsoleOverflow = true;
    }
}
}

namespace AppController {

bool begin() {
    if (gStarted) return true;

    Serial.begin(115200);
    delay(400);
    Serial.println("# Soil BLE Node booting (Yolo UNO / ESP32-S3)");
    Serial.println("# Type 'help' in Serial Monitor for runtime test controls");

    gSoil.begin(gSimulation);
    printMacAddress();

    if (!gBle.begin()) {
        Serial.println("# ERROR: NimBLE advertising initialization failed");
        return false;
    }

    gLastMeasurementMs = millis() - SOIL_MEASUREMENT_INTERVAL_MS;
    gStarted = true;
    return true;
}

void update() {
    if (!gStarted) return;
    processConsole();

    const uint32_t now = millis();
    if (gPublishRequested || static_cast<uint32_t>(now - gLastMeasurementMs) >= SOIL_MEASUREMENT_INTERVAL_MS) {
        gPublishRequested = false;
        gLastMeasurementMs = now;

        const SoilReading reading = gSoil.sample();
        ++gSequence;
        if (!gBle.publish(reading, gSequence)) {
            Serial.println("# BLE advertising data update failed");
        }

        Serial.printf("# soil source=%s raw=%u moisture=%u%% batt=%u.%02uV seq=%u\n",
                      gSimulation ? "SIM" : "REAL",
                      reading.rawAdc,
                      reading.moisturePercent,
                      reading.batteryX100 / 100U,
                      reading.batteryX100 % 100U,
                      gSequence);
    }

    delay(1);
}

} // namespace AppController
