#pragma once

#include "src/core/events/Event.hpp"
#include "src/core/events/IEventHandler.hpp"
#include <vector>
#include <memory>
#include <mutex>
#include <queue>
#include <functional>

// Simple thread-safe event manager. Handlers can subscribe/unsubscribe and events can be
// published immediately or queued for later processing.
class EventManager {
public:
    using EventPtr = std::shared_ptr<Event>;
    using HandlerPtr = IEventHandler*; // non-owning pointer (caller manages lifetime)

    EventManager() = default;
    ~EventManager();

    // Register a handler to receive events. Duplicate registrations are ignored.
    void subscribe(HandlerPtr handler);

    // Remove a handler registration. Safe when the handler was never (or is no
    // longer) subscribed. The caller must ensure it stops publishing to the
    // handler before destroying it.
    void unsubscribe(HandlerPtr handler);

    // Publish an event immediately to all subscribed handlers.
    void publish(const EventPtr &event);

    // Queue an event for later processing. The event will be processed when processQueued() is called.
    void queue(const EventPtr &event);

    // Process all queued events (in FIFO order) and dispatch them to handlers.
    void processQueued();

private:
    std::mutex handlersMutex;
    std::vector<HandlerPtr> handlers; // guarded by handlersMutex
    // publish() snapshot scratch; reused across events to avoid a per-event
    // allocation. Safe only because every publisher runs on the main thread
    // (publish is effectively single-threaded).
    std::vector<HandlerPtr> dispatchScratch;

    std::mutex queueMutex;
    std::queue<EventPtr> eventQueue; // guarded by queueMutex
};
