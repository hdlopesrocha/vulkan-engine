#pragma once

#include <cstdint>

enum class WildlifeBehavior : std::uint8_t {
    Idle = 0,
    Walking,
    Running,
    Grazing,
    Browsing,
    Hunting,
    Stalking,
    Drinking,
    Resting,
    Sleeping,
    FeedingOffspring,
    SearchingFood,
    SeekingShelter,
    Escaping,
    FollowingGroup,
    DefendingTerritory,
    Courtship,
    Mating,
    Migrating,
    Exploring,
    Investigating,
    Scavenging,
    Count
};

inline const char* wildlifeBehaviorName(WildlifeBehavior b) {
    switch (b) {
        case WildlifeBehavior::Idle: return "Idle";
        case WildlifeBehavior::Walking: return "Walking";
        case WildlifeBehavior::Running: return "Running";
        case WildlifeBehavior::Grazing: return "Grazing";
        case WildlifeBehavior::Browsing: return "Browsing";
        case WildlifeBehavior::Hunting: return "Hunting";
        case WildlifeBehavior::Stalking: return "Stalking";
        case WildlifeBehavior::Drinking: return "Drinking";
        case WildlifeBehavior::Resting: return "Resting";
        case WildlifeBehavior::Sleeping: return "Sleeping";
        case WildlifeBehavior::FeedingOffspring: return "Feeding Offspring";
        case WildlifeBehavior::SearchingFood: return "Searching Food";
        case WildlifeBehavior::SeekingShelter: return "Seeking Shelter";
        case WildlifeBehavior::Escaping: return "Escaping";
        case WildlifeBehavior::FollowingGroup: return "Following Group";
        case WildlifeBehavior::DefendingTerritory: return "Defending Territory";
        case WildlifeBehavior::Courtship: return "Courtship";
        case WildlifeBehavior::Mating: return "Mating";
        case WildlifeBehavior::Migrating: return "Migrating";
        case WildlifeBehavior::Exploring: return "Exploring";
        case WildlifeBehavior::Investigating: return "Investigating";
        case WildlifeBehavior::Scavenging: return "Scavenging";
        default: return "?";
    }
}
