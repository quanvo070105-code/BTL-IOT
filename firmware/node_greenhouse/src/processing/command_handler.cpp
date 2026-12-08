#include "processing/command_handler.h"

#include <cstring>
#include "common/app_config.h"
#include "communication/espnow_transport.h"
#include "drivers/relay_driver.h"
#include "protocol.h"

namespace {
RelayDriver* gRelays = nullptr;
AckMsg gLastAck = {};

uint8_t currentState(bool autoMode) {
    uint8_t state = 0;
    if (gRelays != nullptr) {
        if (gRelays->pumpOn()) state |= ST_PUMP;
        if (gRelays->fanOn())  state |= ST_FAN;
        if (gRelays->ledOn())  state |= ST_LED;
    }
    if (autoMode) state |= ST_AUTO;
    return state;
}
}

// RelayDriver is supplied by AppController before command processing starts.
extern RelayDriver gGreenhouseRelays;

void CommandHandler::begin() {
    gRelays = &gGreenhouseRelays;
    lastSinkPacketMs_ = millis();
}

bool CommandHandler::linkLost(uint32_t nowMs) const {
    return static_cast<uint32_t>(nowMs - lastSinkPacketMs_) >= GH_SINK_TIMEOUT_MS;
}

bool CommandHandler::consumeStateChanged() {
    const bool changed = stateChanged_;
    stateChanged_ = false;
    return changed;
}

void CommandHandler::processPending() {
    EspNowRxPacket packet = {};
    uint8_t processed = 0;
    while (processed < 8 && EspNowTransport::receive(packet)) {
        ++processed;
        handlePacket(packet);
    }
}

void CommandHandler::sendAck(uint16_t commandSeq, uint8_t status) {
    AckMsg ack = {};
    ack.h.ver = PROTO_VER;
    ack.h.type = MSG_ACK;
    ack.h.node_id = GH_NODE_ID;
    ack.h.reserved = 0;
    ack.h.seq = ++ackSequence_;
    ack.ack_seq = commandSeq;
    ack.status = status;
    ack.state = currentState(autoMode_);

    gLastAck = ack;
    EspNowTransport::send(GH_SINK_MAC,
        reinterpret_cast<const uint8_t*>(&ack), sizeof(ack));
}

void CommandHandler::handlePacket(const EspNowRxPacket& packet) {
    // Accept control frames only from the configured Sink STA MAC.
    if (memcmp(packet.sourceMac, GH_SINK_MAC, sizeof(GH_SINK_MAC)) != 0) return;
    if (packet.length != sizeof(CmdMsg)) return;

    CmdMsg command = {};
    memcpy(&command, packet.data, sizeof(command));

    if (command.h.ver != PROTO_VER || command.h.type != MSG_CMD ||
        command.h.node_id != GH_NODE_ID || command.h.reserved != 0) {
        return;
    }

    hasSeenSink_ = true;
    lastSinkPacketMs_ = millis();

    // Sink retransmits an identical sequence when waiting for ACK. Re-send the
    // previous ACK without applying the relay action a second time.
    if (hasLastCommand_ && command.h.seq == lastCommandSeq_) {
        if (command.target == lastCommandTarget_ && command.value == lastCommandValue_) {
            EspNowTransport::send(GH_SINK_MAC,
                reinterpret_cast<const uint8_t*>(&gLastAck), sizeof(gLastAck));
        }
        // A reused sequence with a different payload is malformed; never apply it.
        return;
    }

    uint8_t status = 0;
    bool stateChanged = false;
    const bool valueValid = command.value <= 1;

    if (!valueValid) {
        status = 1;
    } else {
        const bool enabled = command.value == 1;
        switch (command.target) {
            case TGT_PUMP:
                stateChanged = (gRelays->pumpOn() != enabled);
                gRelays->setPump(enabled);
                break;
            case TGT_FAN:
                stateChanged = (gRelays->fanOn() != enabled);
                gRelays->setFan(enabled);
                break;
            case TGT_LED:
                stateChanged = (gRelays->ledOn() != enabled);
                gRelays->setLed(enabled);
                break;
            case TGT_MODE:
                stateChanged = (autoMode_ != enabled);
                autoMode_ = enabled;
                break;
            default:
                status = 1;
                break;
        }
    }

    if (status == 0 && stateChanged) stateChanged_ = true;

    hasLastCommand_ = true;
    lastCommandSeq_ = command.h.seq;
    lastCommandTarget_ = command.target;
    lastCommandValue_ = command.value;
    sendAck(command.h.seq, status);
}
