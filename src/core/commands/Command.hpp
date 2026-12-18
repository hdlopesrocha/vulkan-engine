#pragma once

#include <memory>

// Base class for every command published through CommandManager. A command is
// a typed intent produced by input, UI, app menus or scripts; the registered
// ICommandHandler(s) execute it and publish the resulting events.
class Command {
public:
    virtual ~Command() = default;

    // Stable human-readable command name used by logging and diagnostics.
    virtual const char* name() const = 0;
};

using CommandPtr = std::shared_ptr<Command>;
