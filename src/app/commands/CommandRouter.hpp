#pragma once

#include "src/core/commands/ICommandHandler.hpp"

class EventManager;


// Translates every command in src/commands/ into its corresponding event and
// queues it on the EventManager. Subscribed IEventHandler instances (MyApp,
// Camera, terrain listeners, ...) execute/react to the event on the main-thread
// drain; commands are therefore the single intent path for app behaviours.
class CommandRouter : public ICommandHandler {
public:
    explicit CommandRouter(EventManager* eventManager) : eventManager_(eventManager) {}

    void onCommand(const CommandPtr& command) override;

private:
    EventManager* eventManager_ = nullptr;
};

