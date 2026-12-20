#pragma once

#include "src/core/animation/AnimationCommand.hpp"
#include "src/core/commands/Command.hpp"

// CommandManager bridge for a serializable animation command. The router
// publishes AnimationCommandSubmittedEvent; MyApp records/executes it at the
// single Animation Lab command boundary without recording it again.
class SubmitAnimationCommand : public Command {
public:
    explicit SubmitAnimationCommand(AnimationCommand submitted)
        : command(std::move(submitted)) {}

    const char* name() const override { return "SubmitAnimationCommand"; }

    AnimationCommand command;
};
