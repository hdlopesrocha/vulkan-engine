#include "src/core/memory/MemoryBudgetConfig.hpp"

#include <algorithm>
#include <cstdlib>

#include "src/core/memory/HostMemoryInfo.hpp"

namespace {

std::uint64_t envBytes(const char* name) {
    const char* value = std::getenv(name);
    if (!value || value[0] == '\0') return 0;
    const long long mb = std::atoll(value);
    if (mb <= 0) return 0;
    return static_cast<std::uint64_t>(mb) * 1024u * 1024u;
}

double envDouble(const char* name, double fallback) {
    const char* value = std::getenv(name);
    if (!value || value[0] == '\0') return fallback;
    char* end = nullptr;
    const double parsed = std::strtod(value, &end);
    if (end == value) return fallback;
    return parsed;
}

std::uint64_t envInt(const char* name, std::uint64_t fallback) {
    const char* value = std::getenv(name);
    if (!value || value[0] == '\0') return fallback;
    const long long parsed = std::atoll(value);
    if (parsed < 0) return fallback;
    return static_cast<std::uint64_t>(parsed);
}

} // namespace

MemoryBudgetConfig MemoryBudgetConfig::defaultsFromHost() {
    MemoryBudgetConfig config;
    const HostMemoryInfo host = readHostMemoryInfo();
    if (host.availableReliable && host.availableBytes > 0) {
        // Use at most 60% of currently available memory and at most half of
        // physical RAM. This leaves explicit headroom for the OS, driver,
        // other processes and future engine growth even on a 32 GB machine.
        std::uint64_t budget = host.availableBytes / 2ull +
                               host.availableBytes / 10ull;
        if (host.totalReliable && host.totalBytes > 0)
            budget = std::min<std::uint64_t>(budget, host.totalBytes / 2u);
        config.cpuBudgetBytes = budget;
    } else if (host.totalReliable && host.totalBytes > 0) {
        // Without a reliable available figure, keep a conservative quarter of
        // physical memory rather than assuming it is all free.
        config.cpuBudgetBytes = host.totalBytes / 4u;
    } else {
        // Last-resort conservative default when host info is unavailable.
        config.cpuBudgetBytes = std::uint64_t(1024) * 1024u * 1024u;
    }
    config.gpuBudgetBytes = 0; // reported by the Vulkan host when available
    config.totalEngineBudgetBytes = 0;
    return config;
}

MemoryBudgetConfig MemoryBudgetConfig::fromEnvironment() {
    MemoryBudgetConfig config = defaultsFromHost();
    if (std::uint64_t value = envBytes("VULKAN_MEMORY_BUDGET_MB"))
        config.cpuBudgetBytes = value;
    if (std::uint64_t value = envBytes("VULKAN_MEMORY_GPU_BUDGET_MB"))
        config.gpuBudgetBytes = value;
    if (std::uint64_t value = envBytes("VULKAN_MEMORY_TOTAL_MB"))
        config.totalEngineBudgetBytes = value;
    config.safetyMarginFraction =
        envDouble("VULKAN_MEMORY_SAFETY_MARGIN_PCT", config.safetyMarginFraction * 100.0) / 100.0;
    if (std::uint64_t value = envBytes("VULKAN_MEMORY_HEADROOM_MB"))
        config.emergencyHeadroomBytes = value;
    else
        config.emergencyHeadroomFraction =
            envDouble("VULKAN_MEMORY_HEADROOM_PCT",
                      config.emergencyHeadroomFraction * 100.0) / 100.0;
    if (const char* value = std::getenv("VULKAN_MEMORY_ELEVATED_PCT"))
        config.elevatedThreshold = std::atof(value) / 100.0;
    if (const char* value = std::getenv("VULKAN_MEMORY_HIGH_PCT"))
        config.highThreshold = std::atof(value) / 100.0;
    if (const char* value = std::getenv("VULKAN_MEMORY_CRITICAL_PCT"))
        config.criticalThreshold = std::atof(value) / 100.0;
    if (const char* value = std::getenv("VULKAN_MEMORY_HYSTERESIS_PCT"))
        config.hysteresisFraction = std::atof(value) / 100.0;
    config.recoveryHoldSamples = static_cast<std::uint32_t>(
        envInt("VULKAN_MEMORY_RECOVERY_SAMPLES", config.recoveryHoldSamples));
    config.pressureUpdateIntervalMs = static_cast<std::uint32_t>(
        envInt("VULKAN_MEMORY_UPDATE_MS", config.pressureUpdateIntervalMs));
    if (const char* value = std::getenv("VULKAN_MEMORY_HIGH_DETAIL_SCALE"))
        config.highDetailScale = std::atof(value);
    if (const char* value = std::getenv("VULKAN_MEMORY_CRITICAL_DETAIL_SCALE"))
        config.criticalDetailScale = std::atof(value);
    config.sanitize();
    return config;
}

void MemoryBudgetConfig::sanitize() {
    safetyMarginFraction = std::clamp(safetyMarginFraction, 0.0, 0.5);
    emergencyHeadroomFraction = std::clamp(emergencyHeadroomFraction, 0.0, 0.5);
    if (!(elevatedThreshold > 0.0 && elevatedThreshold < 1.0))
        elevatedThreshold = 0.75;
    if (!(highThreshold > elevatedThreshold && highThreshold < 1.0))
        highThreshold = std::max(elevatedThreshold + 0.05, 0.88);
    if (highThreshold >= 1.0) highThreshold = 0.99;
    if (!(criticalThreshold > highThreshold && criticalThreshold <= 1.0))
        criticalThreshold = std::min(0.99, highThreshold + 0.04);
    hysteresisFraction = std::clamp(hysteresisFraction, 0.0, 0.25);
    elevatedBackgroundScale = std::clamp(elevatedBackgroundScale, 0.0, 1.0);
    highDetailScale = std::clamp(highDetailScale, 0.0, 1.0);
    highBackgroundScale = std::clamp(highBackgroundScale, 0.0, 1.0);
    criticalDetailScale = std::clamp(criticalDetailScale, 0.0, 1.0);
    if (cpuBudgetBytes == 0) cpuBudgetBytes = defaultsFromHost().cpuBudgetBytes;
    if (totalEngineBudgetBytes > 0) {
        const std::uint64_t gpu = gpuBudgetBytes > 0 ? gpuBudgetBytes : 0;
        if (cpuBudgetBytes > totalEngineBudgetBytes)
            cpuBudgetBytes = totalEngineBudgetBytes;
        if (gpu > 0 && cpuBudgetBytes > totalEngineBudgetBytes - gpu)
            cpuBudgetBytes = totalEngineBudgetBytes - gpu;
    }
}

std::uint64_t MemoryBudgetConfig::emergencyHeadroomFor(std::uint64_t budget) const {
    if (emergencyHeadroomBytes > 0)
        return std::min<std::uint64_t>(emergencyHeadroomBytes, budget / 2u);
    return static_cast<std::uint64_t>(
        static_cast<double>(budget) * std::clamp(emergencyHeadroomFraction, 0.0, 0.5));
}
