#pragma once

#include <array>
#include <cstdint>

#include "src/core/memory/MemoryPressureLevel.hpp"
#include "src/core/memory/MemorySubsystem.hpp"

// Configurable CPU/GPU/engine budgets, per-subsystem limits, default region
// limit, safety margin, emergency headroom, pressure thresholds/hysteresis and
// degradation scales. Zero budget/limit fields mean "derive from host" for the
// CPU budget or "unlimited/unknown" for the other fields.
struct MemoryBudgetConfig {
    std::uint64_t cpuBudgetBytes = 0;
    std::uint64_t gpuBudgetBytes = 0;
    std::uint64_t totalEngineBudgetBytes = 0;

    // Fractions of the active CPU/GPU/total budget excluded from routine
    // admission. The safety margin is never usable; the emergency headroom is
    // usable only by Emergency-priority requests.
    double safetyMarginFraction = 0.06;
    double emergencyHeadroomFraction = 0.04;
    std::uint64_t emergencyHeadroomBytes = 0; // explicit override when > 0

    // Pressure thresholds (fraction of usable budget).
    double elevatedThreshold = 0.75;
    double highThreshold = 0.88;
    double criticalThreshold = 0.96;
    double hysteresisFraction = 0.05;
    std::uint32_t recoveryHoldSamples = 4;
    std::uint32_t pressureUpdateIntervalMs = 250;

    // Degradation parameters per pressure level.
    double elevatedBackgroundScale = 0.65;
    double highDetailScale = 0.5;
    double highBackgroundScale = 0.25;
    double criticalDetailScale = 0.125;
    bool criticalRejectBackground = true;

    // Per-region default admission limit (0 = unlimited). Useful for
    // streaming/geology region buffers.
    std::uint64_t defaultRegionBudgetBytes = 0;

    // Per-subsystem limits (0 = unlimited). Indexed by MemorySubsystem.
    std::array<std::uint64_t, kMemorySubsystemCount> subsystemBudgetBytes{};

    static MemoryBudgetConfig defaultsFromHost();
    static MemoryBudgetConfig fromEnvironment();

    void sanitize();
    std::uint64_t subsystemLimit(MemorySubsystem subsystem) const {
        const auto index = static_cast<std::size_t>(subsystem);
        return index < subsystemBudgetBytes.size() ? subsystemBudgetBytes[index]
                                                   : 0;
    }
    void setSubsystemLimit(MemorySubsystem subsystem, std::uint64_t bytes) {
        const auto index = static_cast<std::size_t>(subsystem);
        if (index < subsystemBudgetBytes.size())
            subsystemBudgetBytes[index] = bytes;
    }
    std::uint64_t emergencyHeadroomFor(std::uint64_t budget) const;
};
