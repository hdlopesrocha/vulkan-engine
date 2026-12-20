#pragma once

#include "src/core/animation/AnimationCommand.hpp"
#include "src/core/events/Event.hpp"

// Published by CommandRouter for SubmitAnimationCommand. MyApp hands it to
// AnimationStudioController's authoritative command runtime exactly once.
class AnimationCommandSubmittedEvent : public Event {
public:
    explicit AnimationCommandSubmittedEvent(AnimationCommand submitted)
        : command(std::move(submitted)) {}

    AnimationCommand command;
};
