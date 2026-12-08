
#ifndef SEQUENCE_MANAGER_H
#define SEQUENCE_MANAGER_H

#include <stdint.h>

class SequenceManager {
public:
    SequenceManager();

    void reset();

    bool accept(
        uint16_t incoming,
        uint32_t resetTimeoutMs,
        uint16_t& missedCount
    );

    uint16_t getLastSequence() const;
    uint32_t getLastSeenMs() const;

private:
    bool hasLastSequence;
    uint16_t lastSequence;
    uint32_t lastSeenMs;
};

#endif
