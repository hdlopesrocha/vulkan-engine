#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

// Plant reproductive pollination strategy. Self-pollinated and wind-pollinated
// species do not require insect visitation; insect-pollinated species require
// pollinator service for seed production; mixed species combine a selfing/
// wind baseline with partial insect dependence.
enum class EcosystemPollinationStrategy : std::uint8_t {
    SelfPollinated = 0,
    WindPollinated,
    InsectPollinated,
    Mixed,
    Count
};

inline constexpr std::size_t kEcosystemPollinationStrategyCount =
    static_cast<std::size_t>(EcosystemPollinationStrategy::Count);

inline const char* ecosystemPollinationStrategyName(
    EcosystemPollinationStrategy strategy) {
    switch (strategy) {
        case EcosystemPollinationStrategy::SelfPollinated:
            return "Self-pollinated";
        case EcosystemPollinationStrategy::WindPollinated:
            return "Wind-pollinated";
        case EcosystemPollinationStrategy::InsectPollinated:
            return "Insect-pollinated";
        case EcosystemPollinationStrategy::Mixed: return "Mixed";
        default: return "?";
    }
}

inline const char* ecosystemPollinationStrategyKey(
    EcosystemPollinationStrategy strategy) {
    switch (strategy) {
        case EcosystemPollinationStrategy::SelfPollinated: return "self";
        case EcosystemPollinationStrategy::WindPollinated: return "wind";
        case EcosystemPollinationStrategy::InsectPollinated: return "insect";
        case EcosystemPollinationStrategy::Mixed: return "mixed";
        default: return "self";
    }
}

inline EcosystemPollinationStrategy ecosystemPollinationStrategyFromKey(
    const char* key) {
    if (key == nullptr) return EcosystemPollinationStrategy::SelfPollinated;
    const std::string_view text(key);
    if (text == "wind") return EcosystemPollinationStrategy::WindPollinated;
    if (text == "insect") return EcosystemPollinationStrategy::InsectPollinated;
    if (text == "mixed") return EcosystemPollinationStrategy::Mixed;
    return EcosystemPollinationStrategy::SelfPollinated;
}
