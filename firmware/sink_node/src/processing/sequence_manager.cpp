
#include "processing/sequence_manager.h"

#include <Arduino.h>

SequenceManager::SequenceManager()
    : hasLastSequence(false),
      lastSequence(0),
      lastSeenMs(0) {
}

void SequenceManager::reset() {
    hasLastSequence = false;
    lastSequence = 0;
    lastSeenMs = 0;
}

bool SequenceManager::accept(
    uint16_t incoming,
    uint32_t resetTimeoutMs,
    uint16_t& missedCount
) {
    const uint32_t now = millis();

    missedCount = 0;

    // Chua co sequence truoc do hoac sender im lang qua lau.
    const bool resetSequence =
        !hasLastSequence ||
        (now - lastSeenMs > resetTimeoutMs);

    if (!resetSequence) {
        // Phep tru uint16_t tu dong xu ly wrap-around.
        const uint16_t diff =
            static_cast<uint16_t>(incoming - lastSequence);

        // Packet trung sequence.
        if (diff == 0) {
            lastSeenMs = now;
            return false;
        }

        // Packet cu hoac out-of-order.
        if (diff >= 0x8000U) {

            // Truong hop sender reboot va sequence quay ve gia tri nho.
            const bool possibleReboot =
                (incoming <= 5 && lastSequence > 100);

            if (!possibleReboot) {
                // Keep the sender alive while stale/out-of-order frames continue
                // to arrive, matching the original Sink sequence policy.
                lastSeenMs = now;
                return false;
            }
        }
        else if (diff > 1) {
            missedCount = diff - 1;
        }
    }

    // Chap nhan sequence moi.
    hasLastSequence = true;
    lastSequence = incoming;
    lastSeenMs = now;

    return true;
}

uint16_t SequenceManager::getLastSequence() const {
    return lastSequence;
}

uint32_t SequenceManager::getLastSeenMs() const {
    return lastSeenMs;
}
