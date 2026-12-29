#pragma once

#include <cstdint>

// Deterministic simplified behavior states for visible insects and colonies.
enum class InvertebrateBehavior : std::uint8_t {
    Resting = 0,
    Foraging,
    ReturningToNest,
    MovingBetweenPatches,
    Feeding,
    HuntingPrey,
    Scavenging,
    SeekingShelter,
    Swarming,
    ColonyForaging,
    Count
};

inline const char* invertebrateBehaviorName(InvertebrateBehavior b) {
    switch (b) {
        case InvertebrateBehavior::Resting: return "Resting";
        case InvertebrateBehavior::Foraging: return "Foraging";
        case InvertebrateBehavior::ReturningToNest: return "Returning to Nest";
        case InvertebrateBehavior::MovingBetweenPatches:
            return "Moving Between Patches";
        case InvertebrateBehavior::Feeding: return "Feeding";
        case InvertebrateBehavior::HuntingPrey: return "Hunting Prey";
        case InvertebrateBehavior::Scavenging: return "Scavenging";
        case InvertebrateBehavior::SeekingShelter: return "Seeking Shelter";
        case InvertebrateBehavior::Swarming: return "Swarming";
        case InvertebrateBehavior::ColonyForaging: return "Colony Foraging";
        default: return "?";
    }
}
