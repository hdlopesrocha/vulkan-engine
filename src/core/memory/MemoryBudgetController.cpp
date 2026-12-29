#include "src/core/memory/MemoryBudgetController.hpp"

#include <algorithm>
#include <limits>
#include <utility>

namespace {

constexpr std::uint64_t kUnlimited = std::numeric_limits<std::uint64_t>::max();

std::uint64_t saturatingAdd(std::uint64_t a, std::uint64_t b) {
    if (a > kUnlimited - b) return kUnlimited;
    return a + b;
}

std::uint64_t saturatingSub(std::uint64_t a, std::uint64_t b) {
    return a > b ? a - b : 0;
}

std::uint64_t percentOfBudget(std::uint64_t budget, double fraction) {
    if (budget == 0) return 0;
    const double value = static_cast<double>(budget) *
                         std::clamp(fraction, 0.0, 1.0);
    if (value <= 0.0) return 0;
    if (value >= static_cast<double>(budget))
        return budget;
    return static_cast<std::uint64_t>(value);
}

std::uint64_t usableCeiling(std::uint64_t budget, double marginFraction,
                            std::uint64_t headroom) {
    if (budget == 0) return kUnlimited;
    const std::uint64_t margin = percentOfBudget(budget, marginFraction);
    return saturatingSub(saturatingSub(budget, margin), headroom);
}

std::uint64_t emergencyCeiling(std::uint64_t budget, double marginFraction) {
    if (budget == 0) return kUnlimited;
    return saturatingSub(budget, percentOfBudget(budget, marginFraction));
}

} // namespace

MemoryBudgetController::MemoryBudgetController()
    : MemoryBudgetController(MemoryBudgetConfig::fromEnvironment()) {}

MemoryBudgetController::MemoryBudgetController(
    const MemoryBudgetConfig& config)
    : config_(config) {
    config_.sanitize();
    host_ = readHostMemoryInfo();
    pressure_.store(MemoryPressureLevel::Normal, std::memory_order_relaxed);
    updatePressure(true);
}

MemoryBudgetController::~MemoryBudgetController() = default;

void MemoryBudgetController::configure(const MemoryBudgetConfig& config) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        config_ = config;
        config_.sanitize();
        pressure_.store(MemoryPressureLevel::Normal, std::memory_order_relaxed);
        pressureRatio_ = 0.0;
        belowHysteresisSamples_ = 0;
        hasPressureUpdate_ = false;
        host_ = readHostMemoryInfo();
    }
    updatePressure(true);
}

void MemoryBudgetController::reconfigureFromEnvironment() {
    configure(MemoryBudgetConfig::fromEnvironment());
}

MemoryBudgetConfig MemoryBudgetController::config() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return config_;
}

void MemoryBudgetController::setCpuBudgetBytes(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.cpuBudgetBytes = bytes;
    config_.sanitize();
    hasPressureUpdate_ = false;
}

void MemoryBudgetController::setGpuBudgetBytes(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.gpuBudgetBytes = bytes;
    config_.sanitize();
    hasPressureUpdate_ = false;
}

void MemoryBudgetController::setTotalEngineBudgetBytes(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.totalEngineBudgetBytes = bytes;
    config_.sanitize();
    hasPressureUpdate_ = false;
}

void MemoryBudgetController::setSubsystemBudget(MemorySubsystem subsystem,
                                                std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.setSubsystemLimit(subsystem, bytes);
}

void MemoryBudgetController::setDefaultRegionBudget(std::uint64_t bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_.defaultRegionBudgetBytes = bytes;
}

void MemoryBudgetController::refreshHostMemory() {
    const HostMemoryInfo host = readHostMemoryInfo();
    std::lock_guard<std::mutex> lock(mutex_);
    host_ = host;
}

void MemoryBudgetController::registerReclaimProvider(
    MemoryReclaimProvider* provider) {
    if (!provider) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (std::find(providers_.begin(), providers_.end(), provider) ==
        providers_.end()) {
        providers_.push_back(provider);
    }
}

void MemoryBudgetController::unregisterReclaimProvider(
    MemoryReclaimProvider* provider) {
    if (!provider) return;
    std::lock_guard<std::mutex> lock(mutex_);
    providers_.erase(std::remove(providers_.begin(), providers_.end(), provider),
                     providers_.end());
}

std::uint64_t MemoryBudgetController::pendingCpuBytesLocked() const {
    std::uint64_t total = 0;
    for (const auto& entry : reservations_) {
        if (!entry.second.gpu) total = saturatingAdd(total, entry.second.bytes);
    }
    return total;
}

std::uint64_t MemoryBudgetController::pendingGpuBytesLocked() const {
    std::uint64_t total = 0;
    for (const auto& entry : reservations_) {
        if (entry.second.gpu) total = saturatingAdd(total, entry.second.bytes);
    }
    return total;
}

std::uint64_t MemoryBudgetController::pendingTotalBytesLocked() const {
    std::uint64_t total = 0;
    for (const auto& entry : reservations_)
        total = saturatingAdd(total, entry.second.bytes);
    return total;
}

std::uint64_t MemoryBudgetController::subsystemCommittedLocked(
    MemorySubsystem subsystem) const {
    return saturatingAdd(accounting_.subsystemAllocated(subsystem),
                         pendingSubsystemBytes_[static_cast<std::size_t>(subsystem)]);
}

std::uint64_t MemoryBudgetController::regionCommittedLocked(
    MemoryRegionId region, MemorySubsystem subsystem) const {
    std::uint64_t pending = 0;
    auto it = pendingRegionBytes_.find(region);
    if (it != pendingRegionBytes_.end()) pending = it->second;
    return saturatingAdd(accounting_.regionAllocated(region, subsystem), pending);
}

std::uint64_t MemoryBudgetController::effectiveCpuUsableBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& cfg = config_;
    const std::uint64_t headroom = cfg.emergencyHeadroomFor(cfg.cpuBudgetBytes);
    return usableCeiling(cfg.cpuBudgetBytes, cfg.safetyMarginFraction, headroom);
}

std::uint64_t MemoryBudgetController::effectiveGpuUsableBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto& cfg = config_;
    if (cfg.gpuBudgetBytes == 0) return 0;
    const std::uint64_t headroom =
        cfg.emergencyHeadroomFor(cfg.gpuBudgetBytes);
    return usableCeiling(cfg.gpuBudgetBytes, cfg.safetyMarginFraction, headroom);
}

std::uint64_t MemoryBudgetController::admissionHeadroom(
    const MemoryAllocationRequest& input) const {
    MemoryAllocationRequest request = input;
    request.sanitize();
    std::lock_guard<std::mutex> lock(mutex_);
    return limitAdditionalBytesLocked(request);
}

std::uint64_t MemoryBudgetController::limitAdditionalBytesLocked(
    const MemoryAllocationRequest& request) const {
    std::uint64_t limit = kUnlimited;
    const bool gpu = request.gpu || request.category == MemoryCategory::GpuResident;
    const bool emergency = request.priority == MemoryRequestPriority::Emergency;
    if (gpu) {
        if (config_.gpuBudgetBytes > 0) {
            const std::uint64_t ceiling =
                emergency ? emergencyCeiling(config_.gpuBudgetBytes,
                                             config_.safetyMarginFraction)
                          : usableCeiling(config_.gpuBudgetBytes,
                                          config_.safetyMarginFraction,
                                          config_.emergencyHeadroomFor(
                                              config_.gpuBudgetBytes));
            const std::uint64_t committed =
                saturatingAdd(accounting_.gpuAllocated(), pendingGpuBytesLocked());
            limit = std::min(limit, saturatingSub(ceiling, committed));
        }
    } else if (config_.cpuBudgetBytes > 0) {
        const std::uint64_t ceiling =
            emergency ? emergencyCeiling(config_.cpuBudgetBytes,
                                         config_.safetyMarginFraction)
                      : usableCeiling(config_.cpuBudgetBytes,
                                      config_.safetyMarginFraction,
                                      config_.emergencyHeadroomFor(
                                          config_.cpuBudgetBytes));
        const std::uint64_t committed =
            saturatingAdd(accounting_.cpuAllocated(), pendingCpuBytesLocked());
        limit = std::min(limit, saturatingSub(ceiling, committed));
    }
    if (config_.totalEngineBudgetBytes > 0) {
        const std::uint64_t ceiling =
            emergency ? emergencyCeiling(config_.totalEngineBudgetBytes,
                                         config_.safetyMarginFraction)
                      : usableCeiling(config_.totalEngineBudgetBytes,
                                      config_.safetyMarginFraction,
                                      config_.emergencyHeadroomFor(
                                          config_.totalEngineBudgetBytes));
        const std::uint64_t committed =
            saturatingAdd(accounting_.totalAllocated(), pendingTotalBytesLocked());
        limit = std::min(limit, saturatingSub(ceiling, committed));
    }
    const std::uint64_t subsystemLimit =
        config_.subsystemLimit(request.subsystem);
    if (subsystemLimit > 0) {
        limit = std::min(
            limit,
            saturatingSub(subsystemLimit,
                          subsystemCommittedLocked(request.subsystem)));
    }
    if (request.region != kMemoryRegionGlobal &&
        config_.defaultRegionBudgetBytes > 0) {
        limit = std::min(
            limit,
            saturatingSub(config_.defaultRegionBudgetBytes,
                          regionCommittedLocked(request.region,
                                                request.subsystem)));
    }
    return limit;
}

bool MemoryBudgetController::fitsLocked(const MemoryAllocationRequest& request,
                                        std::uint64_t bytes) const {
    if (bytes == 0) return true;
    return limitAdditionalBytesLocked(request) >= bytes;
}

MemoryAdmissionResult MemoryBudgetController::reserveLocked(
    MemoryAllocationRequest request, std::uint64_t grantedBytes,
    MemoryAllocationOutcome outcome, double detailScale,
    std::uint64_t evictedBytes, const char* provider, std::string diagnostic) {
    MemoryAdmissionResult result;
    result.outcome = outcome;
    result.grantedBytes = grantedBytes;
    result.requestedBytes = request.bytes;
    result.detailScale = detailScale;
    result.evictedBytes = evictedBytes;
    result.evictedProvider = provider;
    result.diagnostic = std::move(diagnostic);

    const std::uint64_t id = nextReservationId_++;
    Reservation reservation;
    reservation.bytes = grantedBytes;
    reservation.category = request.category;
    reservation.subsystem = request.subsystem;
    reservation.region = request.region;
    reservation.gpu = request.gpu || request.category == MemoryCategory::GpuResident;
    reservation.reconstructible = request.reconstructible;
    reservation.description = request.description;
    reservations_[id] = reservation;
    pendingSubsystemBytes_[static_cast<std::size_t>(request.subsystem)] +=
        grantedBytes;
    pendingCategoryBytes_[static_cast<std::size_t>(request.category)] +=
        grantedBytes;
    if (request.region != kMemoryRegionGlobal)
        pendingRegionBytes_[request.region] += grantedBytes;
    accounting_.recordReservation(grantedBytes, reservation.gpu);

    ++admissionCounts_[static_cast<std::size_t>(outcome)];
    if (!lastDiagnostic_.empty() || outcome == MemoryAllocationOutcome::Failed ||
        outcome == MemoryAllocationOutcome::Deferred) {
        lastDiagnostic_ = result.diagnostic;
    }

    result.reservation.controller_ = this;
    result.reservation.id_ = id;
    result.reservation.reservedBytes_ = grantedBytes;
    return result;
}

MemoryAdmissionResult MemoryBudgetController::admit(
    const MemoryAllocationRequest& input) {
    MemoryAllocationRequest request = input;
    request.sanitize();
    MemoryAdmissionResult result;
    result.requestedBytes = request.bytes;
    if (request.bytes == 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        result.outcome = MemoryAllocationOutcome::Granted;
        result.diagnostic = "zero-byte request admitted";
        ++admissionCounts_[static_cast<std::size_t>(result.outcome)];
        return result;
    }

    updatePressure(false);
    MemoryWorkloadPolicy policy;

    // Pressure gating is evaluated before taking the admission lock so a
    // policy query does not hold the lock during provider eviction.
    {
        std::lock_guard<std::mutex> lock(mutex_);
        policy = workloadPolicyLocked();
    }
    const bool gpu = request.gpu || request.category == MemoryCategory::GpuResident;

    std::unique_lock<std::mutex> lock(mutex_);

    auto deferOrFail = [&](const char* reason, std::uint64_t available) {
        const bool defer =
            request.deferrable ||
            request.priority <= MemoryRequestPriority::Background;
        MemoryAdmissionResult out;
        out.requestedBytes = request.bytes;
        out.outcome = defer ? MemoryAllocationOutcome::Deferred
                            : MemoryAllocationOutcome::Failed;
        out.detailScale = 0.0;
        out.diagnostic = std::string(reason) + " (requested=" +
                         std::to_string(request.bytes) +
                         ", available=" + std::to_string(available) +
                         ", pressure=" + memoryPressureLevelName(policy.level) +
                         ")";
        ++admissionCounts_[static_cast<std::size_t>(out.outcome)];
        lastDiagnostic_ = out.diagnostic;
        return out;
    };

    // Pressure-level work gating: speculative/background work is deferred or
    // failed early; authoritative world edits are never blocked here, they
    // only pass through budget/reduction admission below.
    if (!policy.allowSpeculative &&
        request.priority == MemoryRequestPriority::Speculative) {
        return deferOrFail("speculative work delayed by memory pressure",
                           limitAdditionalBytesLocked(request));
    }
    if (!policy.allowBackgroundRefinement &&
        request.priority == MemoryRequestPriority::Background) {
        return deferOrFail("background work delayed by memory pressure",
                           limitAdditionalBytesLocked(request));
    }
    if (policy.level == MemoryPressureLevel::Critical &&
        !request.authoritative &&
        request.priority <= MemoryRequestPriority::Normal) {
        return deferOrFail(
            "new non-authoritative allocation rejected under critical pressure",
            limitAdditionalBytesLocked(request));
    }

    std::uint64_t targetBytes = request.bytes;
    bool degradedByPressure = false;
    if (request.allowDetailReduction && request.minimumBytes > 0 &&
        policy.detailScale < 1.0 && request.priority != MemoryRequestPriority::Emergency) {
        const std::uint64_t scaled = std::max(
            request.minimumBytes,
            static_cast<std::uint64_t>(
                static_cast<double>(request.bytes) * policy.detailScale));
        if (scaled < targetBytes) {
            targetBytes = scaled;
            degradedByPressure = true;
        }
    }

    auto makeReducedOrGranted = [&](std::uint64_t granted,
                                    std::uint64_t evicted, const char* provider,
                                    bool degraded) {
        const double scale =
            request.bytes > 0
                ? static_cast<double>(granted) /
                      static_cast<double>(request.bytes)
                : 1.0;
        const MemoryAllocationOutcome outcome =
            evicted > 0
                ? MemoryAllocationOutcome::EvictedReconstructible
                : (granted < request.bytes
                       ? MemoryAllocationOutcome::ReducedDetail
                       : MemoryAllocationOutcome::Granted);
        std::string diagnostic;
        if (outcome == MemoryAllocationOutcome::ReducedDetail) {
            diagnostic = degraded
                             ? "detail reduced by memory pressure policy"
                             : "request reduced to fit remaining budget";
        } else if (outcome == MemoryAllocationOutcome::EvictedReconstructible) {
            diagnostic = "admitted after evicting reconstructible caches";
        } else {
            diagnostic = "admitted";
        }
        return reserveLocked(request, granted, outcome, scale, evicted,
                             provider, std::move(diagnostic));
    };

    if (fitsLocked(request, targetBytes)) {
        return makeReducedOrGranted(targetBytes, 0, nullptr, degradedByPressure);
    }

    // Try safe reconstruction-cache eviction (never authoritative data).
    std::uint64_t evictedTotal = 0;
    const char* evictedProvider = nullptr;
    if (request.allowEvictReconstructible &&
        request.category != MemoryCategory::AuthoritativeWorld &&
        request.category != MemoryCategory::GpuResident) {
        std::uint64_t available = limitAdditionalBytesLocked(request);
        const std::uint64_t need =
            targetBytes > available ? targetBytes - available : 0;
        const bool urgent = policy.level >= MemoryPressureLevel::High;
        lock.unlock();
        evictedTotal = reclaimReconstructible(need, urgent,
                                              request.subsystem);
        if (evictedTotal < need) {
            evictedTotal += reclaimReconstructible(need - evictedTotal, urgent,
                                                   MemorySubsystem::Other);
        }
        lock.lock();
        if (evictedTotal > 0) {
            evictedProvider = "reclaim_provider";
        }
        if (fitsLocked(request, targetBytes)) {
            return makeReducedOrGranted(targetBytes, evictedTotal,
                                        evictedProvider, degradedByPressure);
        }
    }

    // If still over budget, allow a reducible request to fit whatever is
    // available down to its declared minimum.
    if (request.allowDetailReduction && request.minimumBytes > 0) {
        const std::uint64_t available = limitAdditionalBytesLocked(request);
        if (available >= request.minimumBytes) {
            const std::uint64_t granted =
                std::min(targetBytes, available);
            if (granted < request.bytes) {
                return makeReducedOrGranted(granted, evictedTotal,
                                            evictedProvider, degradedByPressure);
            }
        }
    }

    const std::uint64_t available = limitAdditionalBytesLocked(request);
    if (gpu && config_.gpuBudgetBytes == 0) {
        return deferOrFail("GPU memory budget unavailable for request",
                           kUnlimited);
    }

    MemoryAdmissionResult out;
    out.requestedBytes = request.bytes;
    const bool defer =
        request.deferrable ||
        request.priority <= MemoryRequestPriority::Background;
    out.outcome = defer ? MemoryAllocationOutcome::Deferred
                        : MemoryAllocationOutcome::Failed;
    out.evictedBytes = evictedTotal;
    out.diagnostic =
        "allocation cannot fit configured budget/limits (requested=" +
        std::to_string(request.bytes) +
        ", available=" + std::to_string(available) +
        ", pressure=" + memoryPressureLevelName(policy.level) +
        ", subsystem=" + memorySubsystemKey(request.subsystem) + ")";
    ++admissionCounts_[static_cast<std::size_t>(out.outcome)];
    lastDiagnostic_ = out.diagnostic;
    return out;
}

void MemoryBudgetController::commitReservation(std::uint64_t id,
                                               std::uint64_t allocatedBytes,
                                               std::uint64_t usedBytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = reservations_.find(id);
    if (it == reservations_.end()) return;
    const Reservation reservation = it->second;
    reservations_.erase(it);
    const std::size_t subIndex =
        static_cast<std::size_t>(reservation.subsystem);
    pendingSubsystemBytes_[subIndex] =
        saturatingSub(pendingSubsystemBytes_[subIndex], reservation.bytes);
    const std::size_t catIndex =
        static_cast<std::size_t>(reservation.category);
    pendingCategoryBytes_[catIndex] =
        saturatingSub(pendingCategoryBytes_[catIndex], reservation.bytes);
    if (reservation.region != kMemoryRegionGlobal) {
        auto regionIt = pendingRegionBytes_.find(reservation.region);
        if (regionIt != pendingRegionBytes_.end()) {
            regionIt->second = saturatingSub(regionIt->second,
                                             reservation.bytes);
            if (regionIt->second == 0) pendingRegionBytes_.erase(regionIt);
        }
    }
    accounting_.releaseReservation(reservation.bytes, reservation.gpu);

    // Never let a caller overrun its admitted reservation; the excess is not
    // silently accounted outside the budget.
    const std::uint64_t allocated =
        std::min(allocatedBytes, reservation.bytes);
    const std::uint64_t used = std::min(usedBytes, allocated);
    if (allocated > 0 || used > 0) {
        accounting_.recordAllocation(allocated, used, allocated,
                                     reservation.category,
                                     reservation.subsystem,
                                     reservation.region);
    }
}

void MemoryBudgetController::cancelReservation(std::uint64_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = reservations_.find(id);
    if (it == reservations_.end()) return;
    const Reservation reservation = it->second;
    reservations_.erase(it);
    const std::size_t subIndex =
        static_cast<std::size_t>(reservation.subsystem);
    pendingSubsystemBytes_[subIndex] =
        saturatingSub(pendingSubsystemBytes_[subIndex], reservation.bytes);
    const std::size_t catIndex =
        static_cast<std::size_t>(reservation.category);
    pendingCategoryBytes_[catIndex] =
        saturatingSub(pendingCategoryBytes_[catIndex], reservation.bytes);
    if (reservation.region != kMemoryRegionGlobal) {
        auto regionIt = pendingRegionBytes_.find(reservation.region);
        if (regionIt != pendingRegionBytes_.end()) {
            regionIt->second = saturatingSub(regionIt->second,
                                             reservation.bytes);
            if (regionIt->second == 0) pendingRegionBytes_.erase(regionIt);
        }
    }
    accounting_.releaseReservation(reservation.bytes, reservation.gpu);
}

std::uint64_t MemoryBudgetController::reclaimReconstructible(
    std::uint64_t targetBytes, bool urgent, MemorySubsystem subsystem) {
    if (targetBytes == 0) return 0;
    struct ProviderInfo {
        MemoryReclaimProvider* provider;
        std::uint64_t reclaimable;
    };
    std::vector<ProviderInfo> providers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        providers.reserve(providers_.size());
        for (MemoryReclaimProvider* provider : providers_) {
            if (!provider) continue;
            if (provider->memoryReclaimCategory() ==
                MemoryCategory::AuthoritativeWorld)
                continue;
            if (subsystem != MemorySubsystem::Other &&
                provider->memoryReclaimSubsystem() != subsystem)
                continue;
            providers.push_back({provider, provider->memoryReclaimableBytes()});
        }
    }
    std::sort(providers.begin(), providers.end(),
              [](const ProviderInfo& a, const ProviderInfo& b) {
                  return a.reclaimable > b.reclaimable;
              });
    std::uint64_t remaining = targetBytes;
    std::uint64_t freedTotal = 0;
    std::uint64_t entriesTotal = 0;
    std::string lastProvider;
    for (ProviderInfo& info : providers) {
        if (remaining == 0) break;
        if (info.reclaimable == 0) continue;
        const MemoryReclaimProvider::Result result =
            info.provider->memoryReclaim(remaining, urgent);
        if (result.bytesFreed == 0) continue;
        freedTotal += result.bytesFreed;
        entriesTotal += result.entriesEvicted;
        remaining = result.bytesFreed >= remaining
                        ? 0
                        : remaining - result.bytesFreed;
        lastProvider = info.provider->memoryReclaimName()
                           ? info.provider->memoryReclaimName()
                           : "cache";
    }
    std::lock_guard<std::mutex> lock(mutex_);
    evictedBytes_ += freedTotal;
    evictionCount_ += entriesTotal;
    if (!lastProvider.empty()) lastEvictionProvider_ = lastProvider;
    return freedTotal;
}

MemoryPressureLevel MemoryBudgetController::computeTargetLevelLocked(
    double ratio) const {
    if (ratio >= config_.criticalThreshold) return MemoryPressureLevel::Critical;
    if (ratio >= config_.highThreshold) return MemoryPressureLevel::High;
    if (ratio >= config_.elevatedThreshold) return MemoryPressureLevel::Elevated;
    return MemoryPressureLevel::Normal;
}

void MemoryBudgetController::updatePressure(bool force) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto now = std::chrono::steady_clock::now();
    if (!force && hasPressureUpdate_ &&
        config_.pressureUpdateIntervalMs > 0) {
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - lastPressureUpdate_);
        if (elapsed.count() <
            static_cast<long long>(config_.pressureUpdateIntervalMs)) {
            return;
        }
    }
    hasPressureUpdate_ = true;
    lastPressureUpdate_ = now;

    const std::uint64_t cpuCommitted =
        saturatingAdd(accounting_.cpuAllocated(), pendingCpuBytesLocked());
    const std::uint64_t gpuCommitted =
        saturatingAdd(accounting_.gpuAllocated(), pendingGpuBytesLocked());
    double ratio = 0.0;
    if (config_.cpuBudgetBytes > 0) {
        const std::uint64_t usable =
            usableCeiling(config_.cpuBudgetBytes, config_.safetyMarginFraction,
                          config_.emergencyHeadroomFor(config_.cpuBudgetBytes));
        if (usable > 0)
            ratio = std::max(ratio,
                             static_cast<double>(cpuCommitted) /
                                 static_cast<double>(usable));
    }
    if (config_.gpuBudgetBytes > 0) {
        const std::uint64_t usable =
            usableCeiling(config_.gpuBudgetBytes, config_.safetyMarginFraction,
                          config_.emergencyHeadroomFor(config_.gpuBudgetBytes));
        if (usable > 0)
            ratio = std::max(ratio,
                             static_cast<double>(gpuCommitted) /
                                 static_cast<double>(usable));
    }
    if (config_.totalEngineBudgetBytes > 0) {
        const std::uint64_t usable =
            usableCeiling(config_.totalEngineBudgetBytes,
                          config_.safetyMarginFraction,
                          config_.emergencyHeadroomFor(
                              config_.totalEngineBudgetBytes));
        if (usable > 0)
            ratio = std::max(ratio,
                             static_cast<double>(cpuCommitted + gpuCommitted) /
                                 static_cast<double>(usable));
    }
    pressureRatio_ = ratio;

    const MemoryPressureLevel current =
        pressure_.load(std::memory_order_relaxed);
    MemoryPressureLevel target = computeTargetLevelLocked(ratio);
    // Downward transitions require the ratio to stay below the lower
    // threshold minus hysteresis for recoveryHoldSamples consecutive samples.
    if (target < current) {
        const double thresholdForCurrent =
            current == MemoryPressureLevel::Elevated
                ? config_.elevatedThreshold
                : (current == MemoryPressureLevel::High
                       ? config_.highThreshold
                       : config_.criticalThreshold);
        if (ratio <= thresholdForCurrent - config_.hysteresisFraction) {
            ++belowHysteresisSamples_;
            if (belowHysteresisSamples_ >=
                std::max<std::uint32_t>(1, config_.recoveryHoldSamples)) {
                pressure_.store(
                    static_cast<MemoryPressureLevel>(
                        static_cast<std::uint8_t>(current) - 1),
                    std::memory_order_relaxed);
                belowHysteresisSamples_ = 0;
            }
        } else {
            belowHysteresisSamples_ = 0;
        }
    } else if (target > current) {
        pressure_.store(target, std::memory_order_relaxed);
        belowHysteresisSamples_ = 0;
    } else {
        belowHysteresisSamples_ = 0;
    }
}

void MemoryBudgetController::performMaintenance() {
    updatePressure(false);
    MemoryWorkloadPolicy policy;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        policy = workloadPolicyLocked();
    }
    if (!policy.evictUnusedCaches) return;
    // Proactively trim reconstructible caches toward the High threshold when
    // pressure is Elevated/High/Critical.
    std::uint64_t target = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (config_.cpuBudgetBytes > 0) {
            const std::uint64_t usable = usableCeiling(
                config_.cpuBudgetBytes, config_.safetyMarginFraction,
                config_.emergencyHeadroomFor(config_.cpuBudgetBytes));
            const std::uint64_t committed = saturatingAdd(
                accounting_.cpuAllocated(), pendingCpuBytesLocked());
            const std::uint64_t comfortable =
                percentOfBudget(usable, config_.elevatedThreshold * 0.9);
            if (committed > comfortable) target = committed - comfortable;
        }
    }
    if (target > 0) reclaimReconstructible(target, policy.level >= MemoryPressureLevel::High);
}

MemoryWorkloadPolicy MemoryBudgetController::workloadPolicyLocked() const {
    MemoryWorkloadPolicy policy;
    policy.level = pressure_.load(std::memory_order_relaxed);
    switch (policy.level) {
        case MemoryPressureLevel::Normal:
            break;
        case MemoryPressureLevel::Elevated:
            policy.backgroundScale = config_.elevatedBackgroundScale;
            policy.allowSpeculative = false;
            policy.evictUnusedCaches = true;
            break;
        case MemoryPressureLevel::High:
            policy.detailScale = config_.highDetailScale;
            policy.backgroundScale = config_.highBackgroundScale;
            policy.allowSpeculative = false;
            policy.allowBackgroundRefinement = false;
            policy.allowNonEssentialStreaming = false;
            policy.allowNewCaches = false;
            policy.evictUnusedCaches = true;
            policy.evictDistantDetail = true;
            break;
        case MemoryPressureLevel::Critical:
            policy.detailScale = config_.criticalDetailScale;
            policy.backgroundScale = 0.0;
            policy.allowSpeculative = false;
            policy.allowBackgroundRefinement = false;
            policy.allowNonEssentialStreaming = false;
            policy.allowNewCaches = false;
            policy.evictUnusedCaches = true;
            policy.evictDistantDetail = true;
            policy.rejectExpensiveNewAllocations = true;
            break;
        default:
            break;
    }
    return policy;
}

MemoryWorkloadPolicy MemoryBudgetController::workloadPolicy() const {
    updatePressure(false);
    std::lock_guard<std::mutex> lock(mutex_);
    return workloadPolicyLocked();
}

MemoryPressureLevel MemoryBudgetController::pressureLevel() const {
    return pressure_.load(std::memory_order_relaxed);
}

double MemoryBudgetController::pressureRatio() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return pressureRatio_;
}

MemoryAccountingSnapshot MemoryBudgetController::snapshot() const {
    updatePressure(false);
    MemoryAccountingSnapshot out;
    accounting_.fillSnapshot(out);
    std::vector<MemoryReclaimProvider*> providers;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        out.cpuBudgetBytes = config_.cpuBudgetBytes;
        out.cpuUsableBytes = usableCeiling(
            config_.cpuBudgetBytes, config_.safetyMarginFraction,
            config_.emergencyHeadroomFor(config_.cpuBudgetBytes));
        out.gpuBudgetBytes = config_.gpuBudgetBytes;
        out.gpuUsableBytes = config_.gpuBudgetBytes > 0
                                 ? usableCeiling(
                                       config_.gpuBudgetBytes,
                                       config_.safetyMarginFraction,
                                       config_.emergencyHeadroomFor(
                                           config_.gpuBudgetBytes))
                                 : 0;
        out.totalEngineBudgetBytes = config_.totalEngineBudgetBytes;
        out.pressure = pressure_.load(std::memory_order_relaxed);
        out.pressureRatio = pressureRatio_;
        out.hostMemoryReliable =
            host_.totalReliable && host_.availableReliable;
        out.hostTotalBytes = host_.totalBytes;
        out.hostAvailableBytes = host_.availableBytes;
        out.processResidentBytes = currentProcessResidentBytes();
        out.admissionGranted =
            admissionCounts_[static_cast<std::size_t>(
                MemoryAllocationOutcome::Granted)];
        out.admissionDeferred =
            admissionCounts_[static_cast<std::size_t>(
                MemoryAllocationOutcome::Deferred)];
        out.admissionReduced =
            admissionCounts_[static_cast<std::size_t>(
                MemoryAllocationOutcome::ReducedDetail)];
        out.admissionEvicted =
            admissionCounts_[static_cast<std::size_t>(
                MemoryAllocationOutcome::EvictedReconstructible)];
        out.admissionFailed =
            admissionCounts_[static_cast<std::size_t>(
                MemoryAllocationOutcome::Failed)];
        out.evictionCount = evictionCount_;
        out.evictedBytes = evictedBytes_;
        out.lastDiagnostic = lastDiagnostic_;
        for (MemoryReclaimProvider* provider : providers_) {
            if (provider) providers.push_back(provider);
        }
        for (auto& regionUsage : out.regions)
            regionUsage.regionLimitBytes = config_.defaultRegionBudgetBytes;
    }
    out.caches.clear();
    for (MemoryReclaimProvider* provider : providers) {
        if (!provider) continue;
        MemoryAccountingSnapshot::CacheUsage usage;
        usage.id = static_cast<std::uint64_t>(
            reinterpret_cast<std::uintptr_t>(provider));
        usage.name = provider->memoryReclaimName();
        usage.subsystem = provider->memoryReclaimSubsystem();
        usage.category = provider->memoryReclaimCategory();
        usage.bytes = provider->memoryCacheBytes();
        usage.reclaimableBytes = provider->memoryReclaimableBytes();
        usage.entries = provider->memoryCacheEntries();
        out.caches.push_back(usage);
    }
    // Include residency records that are not already represented through
    // region accounting so diagnostics show tracked regions once.
    {
        const auto records = regions_.records();
        std::uint64_t regionBudget = 0;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            regionBudget = config_.defaultRegionBudgetBytes;
        }
        for (const auto& record : records) {
            if (record.id == kMemoryRegionGlobal || record.bytes == 0) continue;
            bool present = false;
            for (auto& usage : out.regions) {
                if (usage.region == record.id &&
                    usage.subsystem == record.subsystem) {
                    present = true;
                    break;
                }
            }
            if (present) continue;
            MemoryAccountingSnapshot::RegionUsage usage;
            usage.region = record.id;
            usage.subsystem = record.subsystem;
            usage.usage.allocatedBytes = record.bytes;
            usage.usage.usedBytes = record.bytes;
            usage.usage.reservedBytes = record.bytes;
            usage.regionLimitBytes = regionBudget;
            out.regions.push_back(usage);
        }
    }
    return out;
}

std::uint64_t MemoryBudgetController::admissionCount(
    MemoryAllocationOutcome outcome) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const std::size_t index = std::min<std::size_t>(
        static_cast<std::size_t>(outcome), kMemoryAllocationOutcomeCount - 1u);
    return admissionCounts_[index];
}

std::uint64_t MemoryBudgetController::evictionCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return evictionCount_;
}

std::uint64_t MemoryBudgetController::evictedBytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return evictedBytes_;
}

std::string MemoryBudgetController::lastDiagnostic() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastDiagnostic_;
}
