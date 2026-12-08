
#include "processing/command_manager.h"

#include <cstring>

bool CommandManager::begin(uint8_t queueDepth) {

    if (commandQueue != nullptr) {
        return true;
    }

    if (queueDepth == 0) {
        return false;
    }

    commandQueue = xQueueCreate(
        queueDepth,
        sizeof(CmdMsg)
    );

    if (commandQueue == nullptr) {
        return false;
    }

    clearPending();

    return true;
}

void CommandManager::end() {

    if (commandQueue != nullptr) {
        vQueueDelete(commandQueue);
        commandQueue = nullptr;
    }

    clearPending();
}

void CommandManager::clearPending() {

    pending.active = false;

    std::memset(
        &pending.msg,
        0,
        sizeof(pending.msg)
    );

    pending.retries = 0;
    pending.lastSentMs = 0;
}

bool CommandManager::enqueue(const CmdMsg& command) {

    if (commandQueue == nullptr) {
        return false;
    }

    if (xQueueSend(
            commandQueue,
            &command,
            0) != pdPASS) {
        return false;
    }

    return true;
}

CommandAction CommandManager::nextAction(
    uint32_t nowMs,
    uint32_t retryIntervalMs,
    uint8_t maxRetries
) {

    CommandAction action{};

    action.type = COMMAND_ACTION_NONE;

    // Chua co command dang cho ACK.
    if (!pending.active) {

        CmdMsg nextCommand{};

        if (commandQueue == nullptr) {
            return action;
        }

        if (xQueueReceive(
                commandQueue,
                &nextCommand,
                0) != pdPASS) {
            return action;
        }

        pending.active = true;
        pending.msg = nextCommand;
        pending.retries = 0;
        pending.lastSentMs = nowMs;

        action.type = COMMAND_ACTION_SEND;
        action.command = pending.msg;

        return action;
    }

    // Chua den thoi diem retry.
    if ((uint32_t)(nowMs - pending.lastSentMs)
            < retryIntervalMs) {
        return action;
    }

    // Van con luot retry.
    if (pending.retries < maxRetries) {

        pending.retries++;

        pending.lastSentMs = nowMs;

        action.type = COMMAND_ACTION_SEND;
        action.command = pending.msg;

        return action;
    }

    // Het so lan retry: timeout.
    action.type = COMMAND_ACTION_TIMEOUT;
    action.command = pending.msg;

    clearPending();

    return action;
}

bool CommandManager::handleAck(const AckMsg& ack) {

    if (!pending.active) {
        return false;
    }

    // ACK phai tra loi dung command sequence.
    if (ack.ack_seq != pending.msg.h.seq) {
        return false;
    }

    // ACK phai den tu node dich cua command.
    if (ack.h.node_id != pending.msg.h.node_id) {
        return false;
    }

    clearPending();

    return true;
}

bool CommandManager::hasActiveCommand() const {
    return pending.active;
}

bool CommandManager::getActiveCommand(
    CmdMsg& output
) const {

    if (!pending.active) {
        return false;
    }

    output = pending.msg;

    return true;
}

CommandManager::CommandManager()
    : commandQueue(nullptr) {
    clearPending();
}