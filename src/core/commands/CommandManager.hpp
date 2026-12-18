#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/commands/ICommandHandler.hpp"

#include <memory>
#include <mutex>
#include <queue>
#include <vector>

// Command bus: handlers subscribe/unsubscribe and commands can be dispatched
// immediately or queued for the main-thread drain. Mirrors EventManager's
// thread-safety contract: publish() is main-thread only, queue() may be called
// from other threads (for example the agent transport thread).
class CommandManager {
public:
    using HandlerPtr = ICommandHandler*; // non-owning pointer (caller manages lifetime)

    CommandManager() = default;
    ~CommandManager();

    void subscribe(HandlerPtr handler);
    void unsubscribe(HandlerPtr handler);

    // Dispatch a command immediately to all subscribed handlers.
    void publish(const CommandPtr& command);

    // Queue a command for later processing by processQueued().
    void queue(const CommandPtr& command);

    // Process all queued commands in FIFO order.
    void processQueued();

private:
    std::mutex handlersMutex;
    std::vector<HandlerPtr> handlers; // guarded by handlersMutex
    std::vector<HandlerPtr> dispatchScratch; // main-thread publish scratch

    std::mutex queueMutex;
    std::queue<CommandPtr> commandQueue; // guarded by queueMutex
};
