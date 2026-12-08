#include "app/app_controller.h"
#include <WiFi.h>

#include <Arduino.h>
#include <esp_idf_version.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

#include <cstring>

#include "protocol.h"
#include "common/app_config.h"
#include "communication/ble_scanner.h"
#include "communication/espnow_transport.h"
#include "communication/serial_interface.h"
#include "processing/app_event.h"
#include "processing/ble_parser.h"
#include "processing/command_manager.h"
#include "processing/sequence_manager.h"
#include "processing/telemetry_validator.h"

#if ESP_IDF_VERSION < ESP_IDF_VERSION_VAL(5, 1, 0)
#error "This Sink firmware needs ESP-IDF 5.1+ for ESP-NOW RSSI in esp_now_recv_info_t."
#endif

static_assert(sizeof(MsgHeader) == 6, "MsgHeader must be 6 bytes");
static_assert(sizeof(TelemetryMsg) == 14, "TelemetryMsg must be 14 bytes");
static_assert(sizeof(CmdMsg) == 8, "CmdMsg must be 8 bytes");
static_assert(sizeof(AckMsg) == 10, "AckMsg must be 10 bytes");

namespace {

QueueHandle_t gAppEventQueue = nullptr;
TaskHandle_t gEspNowWorkerTask = nullptr;
TaskHandle_t gBleWorkerTask = nullptr;

CommandManager& commandManager() {
    // Construct only when the application is explicitly started, not during
    // C++ static initialization before Arduino setup().
    static CommandManager instance;
    return instance;
}

bool gStarted = false;
bool gEspNowReady = false;
uint8_t gLastKnownState = 0;

uint32_t gAppEventQueueDrops = 0;
uint32_t gTelemetryMissedPackets = 0;
uint32_t gSoilMissedMeasurements = 0;
uint32_t gLastDropReportMs = 0;
uint32_t gLastBleRestartAttemptMs = 0;

bool queueAppEvent(const AppEvent& event) {
    if (gAppEventQueue == nullptr ||
        xQueueSend(gAppEventQueue, &event, pdMS_TO_TICKS(20)) != pdPASS) {
        __atomic_add_fetch(&gAppEventQueueDrops, 1, __ATOMIC_RELAXED);
        return false;
    }

    return true;
}

// -----------------------------------------------------------------------------
// Worker 1: receive and validate ESP-NOW packets on Core 0.
// The communication module owns the radio callback and raw RX queue. This task
// owns protocol validation, sequence filtering, and conversion to AppEvent.
// -----------------------------------------------------------------------------

void espNowWorkerTask(void* parameter) {
    (void)parameter;

    SequenceManager telemetrySequence;
    EspNowRxItem item = {};

    for (;;) {
        if (!EspNowTransport::receive(item, portMAX_DELAY)) continue;
        if (item.len < sizeof(MsgHeader)) continue;

        MsgHeader header = {};
        memcpy(&header, item.data, sizeof(header));

        if (header.ver != PROTO_VER ||
            header.node_id != GH_NODE_ID ||
            header.reserved != 0) {
            continue;
        }

        if (header.type == MSG_TELEMETRY &&
            item.len == sizeof(TelemetryMsg)) {
            TelemetryMsg telemetry = {};
            memcpy(&telemetry, item.data, sizeof(telemetry));

            if (!TelemetryValidator::validateTelemetry(telemetry, GH_NODE_ID)) {
                continue;
            }

            uint16_t missed = 0;
            if (!telemetrySequence.accept(
                    telemetry.h.seq,
                    TELEMETRY_SEQUENCE_RESET_MS,
                    missed)) {
                continue;
            }

            if (missed > 0) {
                __atomic_add_fetch(
                    &gTelemetryMissedPackets,
                    missed,
                    __ATOMIC_RELAXED
                );
            }

            AppEvent event = {};
            event.type = APP_EVENT_TELEMETRY;
            event.rssi = item.rssi;
            event.data.telemetry = telemetry;
            queueAppEvent(event);
        }
        else if (header.type == MSG_ACK && item.len == sizeof(AckMsg)) {
            AckMsg ack = {};
            memcpy(&ack, item.data, sizeof(ack));

            if (!TelemetryValidator::validateAck(ack, GH_NODE_ID)) {
                continue;
            }

            // Do not sequence-filter ACKs. The Gateway may restart and reset its
            // command sequence; CommandManager correlates ACKs with the pending CMD.
            AppEvent event = {};
            event.type = APP_EVENT_ACK;
            event.rssi = item.rssi;
            event.data.ack = ack;
            queueAppEvent(event);
        }
    }
}

// -----------------------------------------------------------------------------
// Worker 2: parse soil-node BLE advertisements on Core 1.
// NimBLE callback only copies raw payloads into the scanner's queue.
// -----------------------------------------------------------------------------

void bleWorkerTask(void* parameter) {
    (void)parameter;

    SequenceManager soilSequence;
    BleRxItem item = {};

    for (;;) {
        if (!BleScanner::receive(item, portMAX_DELAY)) continue;

        SoilDecode sample = {};
        if (!BleParser::parseManufacturerData(
                item.payload,
                item.len,
                item.rssi,
                sample)) {
            continue;
        }

        uint16_t missed = 0;
        if (!soilSequence.accept(
                sample.seq,
                SOIL_SEQUENCE_RESET_MS,
                missed)) {
            continue; // Repeated advertisements of the same measurement are ignored.
        }

        if (missed > 0) {
            __atomic_add_fetch(
                &gSoilMissedMeasurements,
                missed,
                __ATOMIC_RELAXED
            );
        }

        AppEvent event = {};
        event.type = APP_EVENT_BLE;
        event.rssi = sample.rssi;
        event.data.soil = sample;
        queueAppEvent(event);
    }
}

bool startEspNowWorker() {
    if (!gEspNowReady || gEspNowWorkerTask != nullptr) return true;

    const BaseType_t result = xTaskCreatePinnedToCore(
        espNowWorkerTask,
        "espnow_worker",
        ESPNOW_TASK_STACK_SIZE,
        nullptr,
        ESPNOW_TASK_PRIORITY,
        &gEspNowWorkerTask,
        0
    );

    if (result != pdPASS) {
        gEspNowWorkerTask = nullptr;
        SerialInterface::log("Failed to create ESP-NOW worker task on Core 0");
        return false;
    }

    return true;
}

bool startBleWorker() {
    if (!BleScanner::isInitialized() || gBleWorkerTask != nullptr) return true;

    const BaseType_t result = xTaskCreatePinnedToCore(
        bleWorkerTask,
        "ble_worker",
        BLE_TASK_STACK_SIZE,
        nullptr,
        BLE_TASK_PRIORITY,
        &gBleWorkerTask,
        1
    );

    if (result != pdPASS) {
        gBleWorkerTask = nullptr;
        SerialInterface::log("Failed to create BLE worker task on Core 1");
        return false;
    }

    return true;
}

// -----------------------------------------------------------------------------
// Application event consumer. Only this function writes data JSON to Serial.
// -----------------------------------------------------------------------------

void processAppEvents() {
    if (gAppEventQueue == nullptr) return;

    AppEvent event = {};
    uint8_t processed = 0;

    // Bound the work per loop so serial commands and timeout checks remain timely.
    while (processed < 12 && xQueueReceive(gAppEventQueue, &event, 0) == pdPASS) {
        ++processed;

        switch (event.type) {
            case APP_EVENT_TELEMETRY:
                gLastKnownState = event.data.telemetry.state;
                SerialInterface::sendTelemetry(event.data.telemetry, event.rssi);
                break;

            case APP_EVENT_ACK: {
                const AckMsg& ack = event.data.ack;
                gLastKnownState = ack.state;

                if (!commandManager().handleAck(ack)) {
                    SerialInterface::logf(
                        "Received late/unmatched ACK ack_seq=%u",
                        static_cast<unsigned>(ack.ack_seq)
                    );
                }

                // Forward valid ACKs even when late; Gateway owns its own correlation.
                SerialInterface::sendAck(
                    ack.h.node_id,
                    ack.ack_seq,
                    ack.status,
                    ack.state
                );
                break;
            }

            case APP_EVENT_BLE:
                SerialInterface::sendBle(event.data.soil);
                break;

            default:
                break;
        }
    }
}

// -----------------------------------------------------------------------------
// Serial command input and CMD/ACK transaction state machine.
// -----------------------------------------------------------------------------

void processSerialCommands() {
    // A small cap prevents a burst of serial input from starving radio events.
    for (uint8_t processed = 0; processed < 8; ++processed) {
        SerialCommandInput input = {};
        const SerialCommandStatus status = SerialInterface::pollCommand(input);

        if (status == SERIAL_COMMAND_NONE) return;

        if (status == SERIAL_COMMAND_INVALID) {
            SerialInterface::sendAck(
                input.nodeId,
                input.seq,
                1, // Shared protocol: invalid command parameters.
                gLastKnownState
            );
            continue;
        }

        if (!commandManager().enqueue(input.command)) {
            // Queue exhaustion is local to the Sink; status=1 is reserved for
            // invalid command parameters, so report this condition as a log only.
            SerialInterface::logf(
                "CMD queue full; dropped CMD seq=%u",
                static_cast<unsigned>(input.command.h.seq)
            );
        }
    }
}

void processCommandAction() {
    const CommandAction action = commandManager().nextAction(
        millis(),
        CMD_RETRY_INTERVAL_MS,
        CMD_MAX_RETRIES
    );

    if (action.type == COMMAND_ACTION_SEND) {
        SerialInterface::logf(
            "Transmitting CMD seq=%u target=%u value=%u",
            static_cast<unsigned>(action.command.h.seq),
            static_cast<unsigned>(action.command.target),
            static_cast<unsigned>(action.command.value)
        );

        const esp_err_t result = EspNowTransport::send(
            GH_NODE_MAC,
            reinterpret_cast<const uint8_t*>(&action.command),
            sizeof(CmdMsg)
        );

        if (result != ESP_OK) {
            SerialInterface::logf(
                "ESP-NOW CMD send returned error: %d",
                static_cast<int>(result)
            );
        }
    }
    else if (action.type == COMMAND_ACTION_TIMEOUT) {
        const uint8_t nodeId = action.command.h.node_id;
        const uint16_t seq = action.command.h.seq;

        SerialInterface::logf(
            "Timeout CMD seq=%u after %u retries",
            static_cast<unsigned>(seq),
            static_cast<unsigned>(CMD_MAX_RETRIES)
        );

        // Status 3 is a Sink-generated timeout notification for the Gateway.
        // It is not an ACK status emitted by the greenhouse Node.
        SerialInterface::sendAck(nodeId, seq, 3, gLastKnownState);
    }
}

void maintainBleScanner(uint32_t nowMs) {
    if (static_cast<uint32_t>(nowMs - gLastBleRestartAttemptMs) <
        BLE_RESTART_INTERVAL_MS) {
        return;
    }

    gLastBleRestartAttemptMs = nowMs;

    if (!BleScanner::isInitialized()) {
        if (!BleScanner::begin()) {
            SerialInterface::log("BLE scanner initialization/start attempt failed");
        }
    }
    else if (!BleScanner::isScanning()) {
        if (!BleScanner::restart()) {
            SerialInterface::log("BLE scan restart failed");
        } else {
            SerialInterface::log("BLE scan restarted");
        }
    }

    // A scan object/queue may initialize even when the first scan start fails.
    // Start the consumer task as soon as that queue is available.
    startBleWorker();
}

void reportCounters(uint32_t nowMs) {
    if (static_cast<uint32_t>(nowMs - gLastDropReportMs) <
        STATS_REPORT_INTERVAL_MS) {
        return;
    }

    gLastDropReportMs = nowMs;

    const uint32_t espDrops = EspNowTransport::getQueueDrops();
    const uint32_t bleDrops = BleScanner::getQueueDrops();
    const uint32_t appDrops = __atomic_load_n(&gAppEventQueueDrops, __ATOMIC_RELAXED);
    const uint32_t telemetryMissed = __atomic_load_n(
        &gTelemetryMissedPackets,
        __ATOMIC_RELAXED
    );
    const uint32_t soilMissed = __atomic_load_n(
        &gSoilMissedMeasurements,
        __ATOMIC_RELAXED
    );

    if (espDrops || bleDrops || appDrops || telemetryMissed || soilMissed) {
        SerialInterface::logf(
            "Counters: espnow_queue_drops=%lu ble_queue_drops=%lu app_queue_drops=%lu tele_seq_gaps=%lu soil_seq_gaps=%lu",
            static_cast<unsigned long>(espDrops),
            static_cast<unsigned long>(bleDrops),
            static_cast<unsigned long>(appDrops),
            static_cast<unsigned long>(telemetryMissed),
            static_cast<unsigned long>(soilMissed)
        );
    }
}

} // namespace

namespace AppController {

bool begin() {
    if (gStarted) return true;

    SerialInterface::begin(SERIAL_BAUD);
    delay(500);

    Serial.println("# DEBUG 1: Serial initialized");
    Serial.flush();

    gAppEventQueue = xQueueCreate(
        APP_EVENT_QUEUE_DEPTH,
        sizeof(AppEvent)
    );

    Serial.println("# DEBUG 2: Queue initialized");

    if (gAppEventQueue == nullptr) {
        SerialInterface::log(
            "ERROR: failed to allocate application event queue"
        );
        return false;
    }

    if (!commandManager().begin(CMD_QUEUE_DEPTH)) {
        SerialInterface::log(
            "ERROR: failed to allocate command queue"
        );
        shutdown();
        return false;
    }

    Serial.println("# DEBUG 3: Command manager initialized");

    Serial.println("# DEBUG 4: Starting ESP-NOW");

    gEspNowReady = EspNowTransport::begin(
        GH_NODE_MAC,
        ESPNOW_CHANNEL
    );

    Serial.printf(
        "# DEBUG 5: ESP-NOW = %s\n",
        gEspNowReady ? "OK" : "FAILED"
    );

    Serial.println("# DEBUG 6: Starting BLE");

    const bool bleStarted = BleScanner::begin();

    Serial.printf(
        "# DEBUG 7: BLE = %s\n",
        bleStarted ? "OK" : "FAILED"
    );

    if (!bleStarted) {
        SerialInterface::log(
            "BLE scanner did not start; automatic restart will be attempted"
        );
    }

    if (!startEspNowWorker()) {
        shutdown();
        return false;
    }

    Serial.println("# DEBUG 8: ESP-NOW worker started");

    startBleWorker();

    Serial.println("# DEBUG 9: BLE worker started");

    gLastBleRestartAttemptMs = millis();
    gLastDropReportMs = millis();

    SerialInterface::sendHello(FW_VERSION);

    SerialInterface::logf(
        "ESP-NOW ready=%s, BLE scanning=%s",
        gEspNowReady ? "true" : "false",
        BleScanner::isReady() ? "true" : "false"
    );

    gStarted = true;

    return true;
}

void update() {
    if (!gStarted) return;

    processAppEvents();
    processSerialCommands();
    processCommandAction();

    const uint32_t nowMs = millis();
    maintainBleScanner(nowMs);
    reportCounters(nowMs);

    delay(1);
}

void shutdown() {
    if (gEspNowWorkerTask != nullptr) {
        vTaskDelete(gEspNowWorkerTask);
        gEspNowWorkerTask = nullptr;
    }

    if (gBleWorkerTask != nullptr) {
        vTaskDelete(gBleWorkerTask);
        gBleWorkerTask = nullptr;
    }

    commandManager().end();
    EspNowTransport::end();
    BleScanner::end();

    if (gAppEventQueue != nullptr) {
        vQueueDelete(gAppEventQueue);
        gAppEventQueue = nullptr;
    }

    gEspNowReady = false;
    gLastKnownState = 0;
    gStarted = false;
}

} // namespace AppController
