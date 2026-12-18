#pragma once

#include "src/core/commands/Command.hpp"

// Interface for command handlers registered with CommandManager.
class ICommandHandler {
public:
    virtual ~ICommandHandler() = default;

    // Called for every published command; implementations should be quick and
    // defer heavy work (optionally by publishing events for subscribers).
    virtual void onCommand(const CommandPtr& command) = 0;
};
