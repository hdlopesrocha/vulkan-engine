#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/HostMemoryInfo.hpp"
#include "src/core/memory/MemoryAccounting.hpp"
#include "src/core/memory/MemoryAdmissionResult.hpp"
#include "src/core/memory/MemoryAllocationRequest.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryPressureLevel.hpp"
#include "src/core/memory/MemoryReclaimProvider.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/core/memory/MemoryWorkloadPolicy.hpp"

// Central CPU/GPU memory budget controller. Owns accounting, configuration,
// pressure/hysteresis, admission reservations and the registered
// reconstructible-cache reclaim providers. Intended to be owned by the app
// (or a test) and passed explicitly to octrees/streaming/geology; no mutable
// global instance is used.
class MemoryBudgetController {
public:
    MemoryBudgetController();
    explicit MemoryBudgetController(const MemoryBudgetConfig& config);
    ~MemoryBudgetController();

    MemoryBudgetController(const MemoryBudgetController&) = delete;
    MemoryBudgetController& operator=(const MemoryBudgetController&) = delete;

    void configure(const MemoryBudgetConfig& config);
    void reconfigureFromEnvironment();
    MemoryBudgetConfig config() const;
    void setCpuBudgetBytes(std::uint64_t bytes);
    void setGpuBudgetBytes(std::uint64_t bytes);
    void setTotalEngineBudgetBytes(std::uint64_t bytes);
    void setSubsystemBudget(MemorySubsystem subsystem, std::uint64_t bytes);
    void setDefaultRegionBudget(std::uint64_t bytes);
    void refreshHostMemory();

    MemoryAccounting& accounting() { return accounting_; }
    const MemoryAccounting& accounting() const { return accounting_; }
    GpuMemoryAccounting& gpuAccounting() { return gpuAccounting_; }
    const GpuMemoryAccounting& gpuAccounting() const { return gpuAccounting_; }
    MemoryRegionResidency& regionResidency() { return regions_; }
    const MemoryRegionResidency& regionResidency() const { return regions_; }

    // Admission control: five explicit outcomes. On success the returned
    // reservation must be committed or cancelled (RAII handles cancel).
    MemoryAdmissionResult admit(const MemoryAllocationRequest& request);

    void commitReservation(std::uint64_t id, std::uint64_t allocatedBytes,
                           std::uint64_t usedBytes);
    void cancelReservation(std::uint64_t id);

    // Reconstructible cache providers. Registration is non-owning; unregister
    // before the provider is destroyed. The controller never evicts providers
    // in the AuthoritativeWorld category.
    void registerReclaimProvider(MemoryReclaimProvider* provider);
    void unregisterReclaimProvider(MemoryReclaimProvider* provider);
    std::uint64_t reclaimReconstructible(
        std::uint64_t targetBytes, bool urgent,
        MemorySubsystem subsystem = MemorySubsystem::Other);

    // Updates pressure with hysteresis (throttled by pressureUpdateIntervalMs
    // unless forced) and on Elevated+ proactively reclaims unused caches.
    void updatePressure(bool force = false) const;
    void performMaintenance();

    MemoryPressureLevel pressureLevel() const;
    double pressureRatio() const;
    MemoryWorkloadPolicy workloadPolicy() const;
    MemoryAccountingSnapshot snapshot() const;

    // Diagnostics counters.
    std::uint64_t admissionCount(MemoryAllocationOutcome outcome) const;
    std::uint64_t evictionCount() const;
    std::uint64_t evictedBytes() const;
    std::string lastDiagnostic() const;

    // Contextual region helper: update admission region bytes from residency
    // records (used by streaming/geology tests); callers remain responsible
    // for accounting actual allocations.
    std::uint64_t effectiveCpuUsableBytes() const;
    std::uint64_t effectiveGpuUsableBytes() const;
    std::uint64_t admissionHeadroom(const MemoryAllocationRequest& request) const;

private:
    struct Reservation {
        std::uint64_t bytes = 0;
        MemoryCategory category = MemoryCategory::Transient;
        MemorySubsystem subsystem = MemorySubsystem::Other;
        MemoryRegionId region = kMemoryRegionGlobal;
        bool gpu = false;
        bool reconstructible = false;
        const char* description = nullptr;
    };

    mutable std::mutex mutex_;
    std::string lastEvictionProvider_;
    MemoryBudgetConfig config_;
    MemoryAccounting accounting_;
    GpuMemoryAccounting gpuAccounting_;
    MemoryRegionResidency regions_;
    HostMemoryInfo host_;
    mutable std::atomic<MemoryPressureLevel> pressure_{MemoryPressureLevel::Normal};
    mutable double pressureRatio_ = 0.0;
    mutable std::uint32_t belowHysteresisSamples_ = 0;
    mutable std::chrono::steady_clock::time_point lastPressureUpdate_{};
    mutable bool hasPressureUpdate_ = false;
    std::vector<MemoryReclaimProvider*> providers_;

    std::unordered_map<std::uint64_t, Reservation> reservations_;
    std::uint64_t nextReservationId_ = 1;
    std::array<std::uint64_t, kMemorySubsystemCount> pendingSubsystemBytes_{};
    std::array<std::uint64_t, kMemoryCategoryCount> pendingCategoryBytes_{};
    std::unordered_map<std::uint64_t, std::uint64_t> pendingRegionBytes_;

    std::array<std::uint64_t, kMemoryAllocationOutcomeCount> admissionCounts_{};
    std::uint64_t evictionCount_ = 0;
    std::uint64_t evictedBytes_ = 0;
    std::string lastDiagnostic_;

    MemoryPressureLevel computeTargetLevelLocked(double ratio) const;
    std::uint64_t pendingCpuBytesLocked() const;
    std::uint64_t pendingGpuBytesLocked() const;
    std::uint64_t pendingTotalBytesLocked() const;
    std::uint64_t subsystemCommittedLocked(MemorySubsystem subsystem) const;
    std::uint64_t regionCommittedLocked(MemoryRegionId region,
                                        MemorySubsystem subsystem) const;
    std::uint64_t limitAdditionalBytesLocked(
        const MemoryAllocationRequest& request) const;
    bool fitsLocked(const MemoryAllocationRequest& request,
                    std::uint64_t bytes) const;
    MemoryAdmissionResult reserveLocked(MemoryAllocationRequest request,
                                        std::uint64_t grantedBytes,
                                        MemoryAllocationOutcome outcome,
                                        double detailScale,
                                        std::uint64_t evictedBytes,
                                        const char* provider,
                                        std::string diagnostic);
    MemoryWorkloadPolicy workloadPolicyLocked() const;
};
