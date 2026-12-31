#pragma once

#include <cstdint>
#include <limits>

// Deterministic per-frame operation budgets. Every field is an integer limit
// or count; kUnlimited is an explicit sentinel. Zero is a valid disabled
// budget. No wall-clock time, machine speed or global state is involved.
class FrameBudget {
public:
    static constexpr std::uint64_t kUnlimited =
        std::numeric_limits<std::uint64_t>::max();

    constexpr FrameBudget() = default;

    constexpr FrameBudget(std::uint64_t priorityEvaluationLimit,
                          std::uint64_t frontierExpansionLimit,
                          std::uint64_t workSelectionLimit,
                          std::uint64_t dispatchUnitsLimit)
        : priorityEvaluation_(priorityEvaluationLimit),
          frontierExpansion_(frontierExpansionLimit),
          workSelection_(workSelectionLimit),
          dispatchUnits_(dispatchUnitsLimit) {}

    static constexpr FrameBudget unlimited() {
        return FrameBudget(kUnlimited, kUnlimited, kUnlimited, kUnlimited);
    }
    static constexpr FrameBudget zero() { return FrameBudget(0, 0, 0, 0); }

    constexpr std::uint64_t priorityEvaluation() const {
        return priorityEvaluation_;
    }
    constexpr std::uint64_t frontierExpansion() const {
        return frontierExpansion_;
    }
    constexpr std::uint64_t workSelection() const { return workSelection_; }
    constexpr std::uint64_t dispatchUnits() const { return dispatchUnits_; }

    constexpr bool priorityEvaluationUnlimited() const {
        return priorityEvaluation_ == kUnlimited;
    }
    constexpr bool frontierExpansionUnlimited() const {
        return frontierExpansion_ == kUnlimited;
    }
    constexpr bool workSelectionUnlimited() const {
        return workSelection_ == kUnlimited;
    }
    constexpr bool dispatchUnitsUnlimited() const {
        return dispatchUnits_ == kUnlimited;
    }

    constexpr bool operator==(const FrameBudget&) const = default;

private:
    // Policy defaults: bounded finite budgets, explicit unlimited via
    // unlimited(). They are configurable policy defaults, not performance
    // targets.
    std::uint64_t priorityEvaluation_ = 256u;
    std::uint64_t frontierExpansion_ = 32u;
    std::uint64_t workSelection_ = 16u;
    std::uint64_t dispatchUnits_ = 256u;
};
