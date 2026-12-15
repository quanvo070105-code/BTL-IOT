#include "app/app_controller.h"

#include <Arduino.h>
#include <esp_mac.h>
#include <esp_err.h>
#include <WiFi.h>
#include <Wire.h>
#include <cmath>
#include <cstring>
#include <cstdlib>

#include "common/app_config.h"
#include "communication/espnow_transport.h"
#include "drivers/lcd_driver.h"
#include "drivers/relay_driver.h"
#include "domain/sensor_data.h"
#include "processing/command_handler.h"
#include "protocol.h"
#include "services/sensor_service.h"
#include "services/tinyml_service.h"

static_assert(sizeof(MsgHeader) == 6, "Protocol MsgHeader must be 6 bytes");
static_assert(sizeof(TelemetryMsg) == 14, "Protocol TelemetryMsg must be 14 bytes");
static_assert(sizeof(CmdMsg) == 8, "Protocol CmdMsg must be 8 bytes");
static_assert(sizeof(AckMsg) == 10, "Protocol AckMsg must be 10 bytes");

RelayDriver gGreenhouseRelays;

namespace {
SensorService gSensors;
LcdDriver gLcd;
TinyMlService gTinyMl;
CommandHandler gCommands;
SensorData gLastData;

bool gStarted = false;
bool gEspNowReady = false;
bool gHasValidSample = false;
bool gSensorSimulation = GH_SENSOR_SIMULATION_DEFAULT != 0;
bool gLcdEnabled = GH_LCD_ENABLED_DEFAULT != 0;
SimulationTrend gSimulationTrend = SimulationTrend::STABLE;
uint16_t gTelemetrySequence = 0;
uint32_t gLastTelemetryMs = 0;
uint32_t gLastLcdMs = 0;
bool gLcdStatePage = false;
uint32_t gLastLinkLogMs = 0;
bool gWasLinkLost = false;
char gConsoleLine[80] = {};
size_t gConsoleLength = 0;
bool gConsoleOverflow = false;

uint8_t staMac[6] = {0};

esp_err_t result = esp_read_mac(staMac, ESP_MAC_WIFI_STA);

void logMacAddress() {
    uint8_t staMac[6] = {0};

    esp_err_t result = esp_read_mac(
        staMac,
        ESP_MAC_WIFI_STA
    );

    if (result == ESP_OK) {
        Serial.printf(
            "# GH_NODE_01 STA MAC: %02X:%02X:%02X:%02X:%02X:%02X\n",
            staMac[0],
            staMac[1],
            staMac[2],
            staMac[3],
            staMac[4],
            staMac[5]
        );
    } else {
        Serial.printf(
            "# Failed to read STA MAC, error: %d\n",
            static_cast<int>(result)
        );
    }
}

uint8_t buildState(bool autoMode) {
    uint8_t state = 0;
    if (gGreenhouseRelays.pumpOn()) state |= ST_PUMP;
    if (gGreenhouseRelays.fanOn()) state |= ST_FAN;
    if (gGreenhouseRelays.ledOn()) state |= ST_LED;
    if (autoMode) state |= ST_AUTO;
    return state;
}

void sendTelemetry(const SensorData& data) {
    if (!gEspNowReady) return;

    const AiResult ai = gTinyMl.currentResult();
    TelemetryMsg message = {};
    message.h.ver = PROTO_VER;
    message.h.type = MSG_TELEMETRY;
    message.h.node_id = GH_NODE_ID;
    message.h.reserved = 0;
    message.h.seq = ++gTelemetrySequence;
    message.temp_x10 = static_cast<int16_t>(lroundf(data.temperatureC * 10.0f));
    message.humi_x10 = static_cast<uint16_t>(lroundf(data.humidityPercent * 10.0f));
    message.light = data.lightPercent;
    message.ai_label = ai.label;
    message.ai_conf = ai.confidencePercent;
    message.state = buildState(gCommands.autoMode());

    if (!EspNowTransport::send(GH_SINK_MAC,
        reinterpret_cast<const uint8_t*>(&message), sizeof(message))) {
        Serial.println("# ESP-NOW telemetry send failed");
    }
}

void updateLcd(bool linkLost) {
    if (!gLcdEnabled || !gHasValidSample) return;
    gLcd.showReadings(
        gLastData,
        gGreenhouseRelays.pumpOn(),
        gGreenhouseRelays.fanOn(),
        gGreenhouseRelays.ledOn(),
        gCommands.autoMode(),
        gCommands.hasSeenSink(),
        linkLost,
        gLcdStatePage
    );
}

void primeTinyMlFromSimulation() {
    SensorData initial = {};
    if (!gSensors.sample(initial)) return;
    gLastData = initial;
    gHasValidSample = true;
    gTinyMl.seedSimulationHistory(initial, gSensors.simulationSlopePerMinute());
}

const char* trendName(SimulationTrend trend) {
    switch (trend) {
        case SimulationTrend::WARMING: return "warming";
        case SimulationTrend::COOLING: return "cooling";
        case SimulationTrend::HOT_DRY: return "hotdry";
        case SimulationTrend::DARK: return "dark";
        default: return "stable";
    }
}

void printHelp() {
    Serial.println("# Greenhouse console commands:");
    Serial.println("#   sim on|off           switch simulated or physical sensor input");
    Serial.println("#   scenario stable|warming|cooling|hotdry|dark  (SIM mode only)");
    Serial.println("#   lcd on|off            enable/disable optional I2C LCD");
    Serial.println("#   status                print current state");
    Serial.println("#   probe                 hardware check: ADC of A0/A1 + I2C scan (DHT20=0x38)");
    Serial.println("#   out pump|fan|led on|off  drive an actuator locally (bench test)");
    Serial.println("#   help                  show this help");
}

void printStatus() {
    Serial.printf("# status: sensor=%s, scenario=%s, lcd=%s, tinyml=%s, espnow=%s\n",
                  gSensorSimulation ? "SIM" : "REAL",
                  trendName(gSimulationTrend),
                  gLcdEnabled ? "ON" : "OFF",
                  gTinyMl.isReady() ? "READY" : "WARMING_UP/ERROR",
                  gEspNowReady ? "READY" : "NOT_READY");
    if (gHasValidSample) {
        const AiResult ai = gTinyMl.currentResult();
        Serial.printf("# sample: T=%.1fC H=%.1f%% light=%u%% ai_label=%u ai_conf=%u%%\n",
                      gLastData.temperatureC, gLastData.humidityPercent,
                      gLastData.lightPercent, ai.label, ai.confidencePercent);
    }
}

void handleConsoleLine(char* line) {
    while (*line == ' ' || *line == '\t') ++line;
    const size_t length = strlen(line);
    while (length > 0 && (line[strlen(line) - 1] == ' ' || line[strlen(line) - 1] == '\t')) {
        line[strlen(line) - 1] = '\0';
    }

    if (strcmp(line, "help") == 0) {
        printHelp();
    } else if (strcmp(line, "status") == 0) {
        printStatus();
    } else if (strcmp(line, "sim on") == 0) {
        if (gSensors.setSimulation(true)) {
            gSensorSimulation = true;
            gTinyMl.resetHistory();
            primeTinyMlFromSimulation();
            Serial.println("# SIM mode ON");
        }
    } else if (strcmp(line, "sim off") == 0) {
        gSensorSimulation = false;
        gTinyMl.resetHistory();
        const bool ready = gSensors.setSimulation(false);
        Serial.printf("# SIM mode OFF; physical sensor initialization: %s\n",
                      ready ? "ready" : "failed - check DHT20/I2C wiring");
    } else if (strncmp(line, "scenario ", 9) == 0) {
        if (!gSensorSimulation) {
            Serial.println("# scenario only works while SIM mode is ON");
        } else {
            const char* name = line + 9;
            if (strcmp(name, "stable") == 0) gSimulationTrend = SimulationTrend::STABLE;
            else if (strcmp(name, "warming") == 0) gSimulationTrend = SimulationTrend::WARMING;
            else if (strcmp(name, "cooling") == 0) gSimulationTrend = SimulationTrend::COOLING;
            else if (strcmp(name, "hotdry") == 0) gSimulationTrend = SimulationTrend::HOT_DRY;
            else if (strcmp(name, "dark") == 0) gSimulationTrend = SimulationTrend::DARK;
            else {
                Serial.println("# Unknown scenario. Use stable, warming, cooling, hotdry or dark");
                return;
            }
            gSensors.setSimulationTrend(gSimulationTrend);
            gTinyMl.resetHistory();
            primeTinyMlFromSimulation();
            Serial.printf("# Simulation scenario -> %s\n", trendName(gSimulationTrend));
        }
    } else if (strcmp(line, "lcd on") == 0) {
        if (!gLcdEnabled) {
            Wire.begin(GH_I2C_SDA_PIN, GH_I2C_SCL_PIN);
            Wire.setClock(100000);
            gLcd.begin();
            gLcdEnabled = true;
            gLcd.showStartup(gSensorSimulation ? "SIM DATA" : "Sensor mode");
        }
        Serial.println("# LCD enabled; connect a compatible 1602 I2C module first");
    } else if (strcmp(line, "probe") == 0) {
        analogReadResolution(12);
        Serial.printf("# probe ADC: A0(GPIO%d)=%d  A1(GPIO%d)=%d  -> cover/uncover the light sensor;\n",
                      GH_LIGHT_SENSOR_PIN, analogRead(GH_LIGHT_SENSOR_PIN),
                      GH_LIGHT_SENSOR_ALT_PIN, analogRead(GH_LIGHT_SENSOR_ALT_PIN));
        Serial.println("#   the pin whose value changes is the right GH_LIGHT_SENSOR_PIN");
        Wire.begin(GH_I2C_SDA_PIN, GH_I2C_SCL_PIN);
        Serial.print("# probe I2C:");
        uint8_t found = 0;
        for (uint8_t addr = 1; addr < 127; ++addr) {
            Wire.beginTransmission(addr);
            if (Wire.endTransmission() == 0) {
                Serial.printf(" 0x%02X", addr);
                ++found;
            }
        }
        Serial.println(found ? "  (0x38 = DHT20, 0x27/0x3F = LCD)" : " none - check the I2C cable");
    } else if (strncmp(line, "out ", 4) == 0) {
        char dev[8] = {0};
        char val[4] = {0};
        if (sscanf(line + 4, "%7s %3s", dev, val) == 2 &&
            (strcmp(val, "on") == 0 || strcmp(val, "off") == 0)) {
            const bool on = strcmp(val, "on") == 0;
            if (strcmp(dev, "pump") == 0) gGreenhouseRelays.setPump(on);
            else if (strcmp(dev, "fan") == 0) gGreenhouseRelays.setFan(on);
            else if (strcmp(dev, "led") == 0) gGreenhouseRelays.setLed(on);
            else Serial.println("# Use: out pump|fan|led on|off");
        } else {
            Serial.println("# Use: out pump|fan|led on|off");
        }
    } else if (strcmp(line, "lcd off") == 0) {
        gLcdEnabled = false;
        Serial.println("# LCD disabled");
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
        if (gConsoleLength < sizeof(gConsoleLine) - 1) {
            gConsoleLine[gConsoleLength++] = ch;
        } else {
            gConsoleOverflow = true;
        }
    }
}
}

namespace AppController {

bool begin() {
    if (gStarted) return true;

    Serial.begin(115200);
    delay(500);
    Serial.println("# Greenhouse Node booting");
    Serial.println("# Type 'help' in Serial Monitor for runtime test controls");

    gSensors.begin(gSensorSimulation, gSimulationTrend);
    if (gLcdEnabled) {
        Wire.begin(GH_I2C_SDA_PIN, GH_I2C_SCL_PIN);
        Wire.setClock(100000);
        gLcd.begin();
        gLcd.showStartup(gSensorSimulation ? "SIM DATA" : "Sensor ready");
    }

    gGreenhouseRelays.begin();
    gTinyMl.begin();
    if (gSensorSimulation) primeTinyMlFromSimulation();

    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, false);
    logMacAddress();

    gEspNowReady = EspNowTransport::begin(GH_SINK_MAC, ESPNOW_CHANNEL);
    Serial.printf("# ESP-NOW: %s, channel=%u\n",
                  gEspNowReady ? "ready" : "not ready",
                  ESPNOW_CHANNEL);

    gCommands.begin();
    gLastTelemetryMs = millis() - GH_TELEMETRY_INTERVAL_MS;
    gLastLcdMs = 0;
    gLcdStatePage = false;
    gStarted = true;
    printStatus();
    return true;
}

void update() {
    if (!gStarted) return;

    processConsole();
    gCommands.processPending();

    const uint32_t now = millis();
    const bool linkLost = gCommands.linkLost(now);
    bool stateChanged = gCommands.consumeStateChanged();

    if (linkLost && gGreenhouseRelays.pumpOn()) {
        gGreenhouseRelays.setPump(false);
        stateChanged = true;
        Serial.println("# Sink timeout: pump forced OFF");
    }

    if (stateChanged && gHasValidSample) {
        sendTelemetry(gLastData);
        gLastTelemetryMs = now;
        Serial.println("# state changed: immediate telemetry sent");
    }

    if (linkLost != gWasLinkLost ||
        static_cast<uint32_t>(now - gLastLinkLogMs) >= 5000UL) {
        if (linkLost) Serial.println("# Sink link state: NO LINK");
        else Serial.println("# Sink link state: command received recently");
        gWasLinkLost = linkLost;
        gLastLinkLogMs = now;
    }

    if (static_cast<uint32_t>(now - gLastTelemetryMs) >= GH_TELEMETRY_INTERVAL_MS) {
        gLastTelemetryMs = now;
        SensorData sample = {};
        if (gSensors.sample(sample)) {
            gLastData = sample;
            gHasValidSample = true;
            gTinyMl.observe(gLastData);
            sendTelemetry(gLastData);
            const AiResult ai = gTinyMl.currentResult();
            Serial.printf("# sample source=%s T=%.1fC H=%.1f%% light=%u%% AI=%u/%u%%\n",
                          gSensorSimulation ? "SIM" : "REAL",
                          sample.temperatureC, sample.humidityPercent,
                          sample.lightPercent, ai.label, ai.confidencePercent);
            updateLcd(linkLost);
        } else {
            Serial.println("# Sensor sample failed; telemetry skipped");
            if (gLcdEnabled) gLcd.showSensorError();
        }
    }

    if (gLcdEnabled && static_cast<uint32_t>(now - gLastLcdMs) >= GH_LCD_REFRESH_MS) {
        gLastLcdMs = now;
        gLcdStatePage = !gLcdStatePage;
        if (gHasValidSample) updateLcd(linkLost);
    }

    delay(1);
}

} // namespace AppController
