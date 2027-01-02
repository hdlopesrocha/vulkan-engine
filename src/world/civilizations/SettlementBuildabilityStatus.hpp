#pragma once

#include <cstdint>
#include <string>

// Overall terrain/buildability outcome for a plot or building site.
enum class SettlementBuildabilityStatus : std::uint8_t {
    Buildable = 0,
    BuildableWithWarnings,
    Rejected,
    Count
};

inline const char* settlementBuildabilityStatusName(
    SettlementBuildabilityStatus value) {
    switch (value) {
        case SettlementBuildabilityStatus::Buildable: return "buildable";
        case SettlementBuildabilityStatus::BuildableWithWarnings:
            return "buildable-with-warnings";
        case SettlementBuildabilityStatus::Rejected: return "rejected";
        default: return "rejected";
    }
}

inline SettlementBuildabilityStatus settlementBuildabilityStatusFromName(
    const std::string& name) {
    if (name == "buildable") return SettlementBuildabilityStatus::Buildable;
    if (name == "buildable-with-warnings")
        return SettlementBuildabilityStatus::BuildableWithWarnings;
    return SettlementBuildabilityStatus::Rejected;
}
