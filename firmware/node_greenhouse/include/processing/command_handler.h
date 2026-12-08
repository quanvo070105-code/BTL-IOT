#pragma once

#include "communication/espnow_transport.h"

class CommandHandler {
public:
    void begin();
    void processPending();
    bool linkLost(uint32_t nowMs) const;
    bool consumeStateChanged();
    bool autoMode() const { return autoMode_; }
    bool hasSeenSink() const { return hasSeenSink_; }

private:
    bool hasSeenSink_ = false;
    bool hasLastCommand_ = false;
    bool autoMode_ = false;
    bool stateChanged_ = false;
    uint16_t lastCommandSeq_ = 0;
    uint8_t lastCommandTarget_ = 0;
    uint8_t lastCommandValue_ = 0;
    uint16_t ackSequence_ = 0;
    uint32_t lastSinkPacketMs_ = 0;

    void handlePacket(const EspNowRxPacket& packet);
    void sendAck(uint16_t commandSeq, uint8_t status);
};
