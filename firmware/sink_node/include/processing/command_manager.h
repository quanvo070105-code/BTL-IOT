
#ifndef COMMAND_MANAGER_H
#define COMMAND_MANAGER_H

#include <stdint.h>

#include "protocol.h"

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

enum CommandActionType : uint8_t {
    COMMAND_ACTION_NONE = 0,
    COMMAND_ACTION_SEND,
    COMMAND_ACTION_TIMEOUT
};

struct CommandAction {
    CommandActionType type;
    CmdMsg command;
};

class CommandManager {
public:

    static constexpr uint8_t DEFAULT_QUEUE_DEPTH = 16;
    static constexpr uint32_t DEFAULT_RETRY_INTERVAL_MS = 300;
    static constexpr uint8_t DEFAULT_MAX_RETRIES = 3;

    bool begin(
        uint8_t queueDepth = DEFAULT_QUEUE_DEPTH
    );

    void end();

    bool enqueue(const CmdMsg& command);

    CommandAction nextAction(
        uint32_t nowMs,
        uint32_t retryIntervalMs = DEFAULT_RETRY_INTERVAL_MS,
        uint8_t maxRetries = DEFAULT_MAX_RETRIES
    );

    bool handleAck(const AckMsg& ack);

    bool hasActiveCommand() const;

    bool getActiveCommand(CmdMsg& output) const;
    CommandManager();

private:

    struct PendingCommand {
        bool active;
        CmdMsg msg;
        uint8_t retries;
        uint32_t lastSentMs;
    };

    QueueHandle_t commandQueue;

    PendingCommand pending;

    void clearPending();
};

#endif
