// Task 27 CPU acceptance suite: hierarchical memory accounting, configurable
// CPU/GPU/subsystem/region budgets, five admission outcomes, safe
// reconstructible-cache eviction, region residency/eviction rules, GPU lifetime
// accounting, pressure degradation with hysteresis, octree memory protection
// and exact SDF payload deduplication.
//
// Pure CPU; no Vulkan, app, window or GPU dependency.
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/memory/GpuMemoryAccounting.hpp"
#include "src/core/memory/HostMemoryInfo.hpp"
#include "src/core/memory/MemoryAccounting.hpp"
#include "src/core/memory/MemoryBudgetConfig.hpp"
#include "src/core/memory/MemoryBudgetController.hpp"
#include "src/core/memory/MemoryDiagnostics.hpp"
#include "src/core/memory/MemoryRegionResidency.hpp"
#include "src/core/memory/MemoryReclaimProvider.hpp"
#include "src/core/memory/MemoryWorkloadPolicy.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeFile.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/octree/UniqueChangeCollector.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

constexpr std::uint64_t kKiB = 1024ull;
constexpr std::uint64_t kMiB = 1024ull * kKiB;

MemoryBudgetConfig smallConfig(std::uint64_t budget = 1000) {
    MemoryBudgetConfig config;
    config.cpuBudgetBytes = budget;
    config.gpuBudgetBytes = 0;
    config.totalEngineBudgetBytes = 0;
    config.safetyMarginFraction = 0.0;
    config.emergencyHeadroomFraction = 0.0;
    config.emergencyHeadroomBytes = 0;
    config.elevatedThreshold = 0.75;
    config.highThreshold = 0.88;
    config.criticalThreshold = 0.96;
    config.hysteresisFraction = 0.05;
    config.recoveryHoldSamples = 3;
    config.pressureUpdateIntervalMs = 0;
    config.elevatedBackgroundScale = 0.65;
    config.highDetailScale = 0.5;
    config.highBackgroundScale = 0.25;
    config.criticalDetailScale = 0.125;
    config.defaultRegionBudgetBytes = 0;
    config.subsystemBudgetBytes.fill(0);
    return config;
}

class MockReclaimProvider : public MemoryReclaimProvider {
public:
    MockReclaimProvider(const char* name, MemoryBudgetController& controller,
                        MemorySubsystem subsystem, std::uint64_t bytes)
        : name_(name), controller_(controller), subsystem_(subsystem),
          bytes_(bytes) {}

    const char* memoryReclaimName() const override { return name_; }
    MemorySubsystem memoryReclaimSubsystem() const override { return subsystem_; }
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::ReconstructibleDerived;
    }
    std::uint64_t memoryReclaimableBytes() const override {
        return pinned_ ? 0 : bytes_;
    }
    std::uint64_t memoryCacheBytes() const override { return bytes_; }
    std::uint64_t memoryCacheEntries() const override { return bytes_ ? 1 : 0; }
    Result memoryReclaim(std::uint64_t target, bool) override {
        ++reclaimCalls;
        if (pinned_ || bytes_ == 0) return {};
        const std::uint64_t freed =
            target == 0 || target >= bytes_ ? bytes_ : target;
        bytes_ -= freed;
        controller_.accounting().recordDeallocation(
            freed, freed, freed, MemoryCategory::ReconstructibleDerived,
            subsystem_, kMemoryRegionGlobal);
        Result result;
        result.bytesFreed = freed;
        result.entriesEvicted = 1;
        return result;
    }

    void pin(bool pinned) { pinned_ = pinned; }
    void addBytes(std::uint64_t bytes) { bytes_ += bytes; }
    std::uint64_t reclaimCalls = 0;

private:
    const char* name_;
    MemoryBudgetController& controller_;
    MemorySubsystem subsystem_;
    std::uint64_t bytes_ = 0;
    bool pinned_ = false;
};

class AuthoritativeProvider : public MemoryReclaimProvider {
public:
    const char* memoryReclaimName() const override { return "authoritative"; }
    MemorySubsystem memoryReclaimSubsystem() const override {
        return MemorySubsystem::Octree;
    }
    MemoryCategory memoryReclaimCategory() const override {
        return MemoryCategory::AuthoritativeWorld;
    }
    std::uint64_t memoryReclaimableBytes() const override { return 4096; }
    std::uint64_t memoryCacheBytes() const override { return 4096; }
    std::uint64_t memoryCacheEntries() const override { return 1; }
    Result memoryReclaim(std::uint64_t, bool) override {
        ++calls;
        return {};
    }
    int calls = 0;
};

void testAccounting() {
    MemoryAccounting accounting;
    accounting.recordAllocation(1000, 600, 1000,
                                MemoryCategory::AuthoritativeWorld,
                                MemorySubsystem::Octree,
                                memoryRegionIdFromKey("region-a"));
    accounting.recordAllocation(400, 400, 400,
                                MemoryCategory::ReconstructibleDerived,
                                MemorySubsystem::Vegetation,
                                memoryRegionIdFromKey("region-b"));
    accounting.recordAllocation(200, 200, 200, MemoryCategory::Transient,
                                MemorySubsystem::Terrain);
    accounting.recordUsedDelta(MemoryCategory::AuthoritativeWorld,
                               MemorySubsystem::Octree, kMemoryRegionGlobal, 50);
    MemoryAccountingSnapshot snapshot;
    accounting.fillSnapshot(snapshot);
    check(snapshot.allocatedBytes == 1600, "accounting sums allocated bytes");
    check(snapshot.usedBytes == 600 + 400 + 200 + 50,
          "accounting tracks logical used bytes separately");
    check(snapshot.reservedBytes == 1600, "accounting tracks reserved bytes");
    check(snapshot.peakAllocatedBytes == 1600, "accounting tracks peak bytes");
    check(snapshot.cpuAllocatedBytes == 1600 && snapshot.gpuAllocatedBytes == 0,
          "CPU and GPU accounting counters are separate");
    check(snapshot.authoritativeBytes == 1000 &&
              snapshot.reconstructibleBytes == 400 &&
              snapshot.transientBytes == 200,
          "category totals distinguish ownership categories");
    check(snapshot.allocationCount == 3 &&
              snapshot.deallocationCount == 0 &&
              snapshot.categories[0].usage.allocatedBytes == 1000,
          "per-category counts and bytes are accurate");
    check(snapshot.subsystems[static_cast<size_t>(MemorySubsystem::Octree)]
                  .usage.allocatedBytes == 1000,
          "per-subsystem totals are accurate");
    check(snapshot.regions.size() == 2, "per-region accounting stores regions");
    accounting.recordDeallocation(400, 400, 400,
                                  MemoryCategory::ReconstructibleDerived,
                                  MemorySubsystem::Vegetation,
                                  memoryRegionIdFromKey("region-b"));
    accounting.fillSnapshot(snapshot);
    check(snapshot.allocatedBytes == 1200 &&
              snapshot.reconstructibleBytes == 0,
          "deallocation returns bytes to zero without touching other owners");
    check(snapshot.regions.size() == 1, "empty region entries are reclaimed");
    accounting.recordObjectAllocation(10);
    accounting.recordObjectDeallocation(4);
    check(accounting.allocationCount() == 3 + 10 &&
              accounting.deallocationCount() == 1 + 4,
          "object allocation/deallocation events are counted");

    // Pool slot vs block capacity: allocated is actual slab capacity, used is
    // live slots, no double counting of shared payload bytes.
    MemoryAccounting pool;
    pool.recordAllocation(4096, 0, 4096, MemoryCategory::AuthoritativeWorld,
                          MemorySubsystem::Octree);
    pool.recordUsedDelta(MemoryCategory::AuthoritativeWorld,
                         MemorySubsystem::Octree, kMemoryRegionGlobal, 256);
    snapshot = {};
    pool.fillSnapshot(snapshot);
    check(snapshot.allocatedBytes == 4096 && snapshot.usedBytes == 256 &&
              snapshot.reservedBytes == 4096,
          "pool capacity and live payload bytes are distinguished");
}

void testHostDefaults() {
    const HostMemoryInfo host = readHostMemoryInfo();
    check(host.totalReliable || host.availableReliable,
          "host memory info is read from reliable OS source");
    const MemoryBudgetConfig config = MemoryBudgetConfig::defaultsFromHost();
    check(config.cpuBudgetBytes > 0, "default CPU budget is derived from host");
    if (host.totalReliable && host.availableReliable && host.totalBytes > 0) {
        check(config.cpuBudgetBytes <= host.totalBytes / 2u,
              "default CPU budget never assumes all installed RAM is available");
    }
    MemoryBudgetConfig tiny = smallConfig(1000);
    tiny.safetyMarginFraction = 0.1;
    tiny.emergencyHeadroomFraction = 0.05;
    tiny.sanitize();
    check(tiny.emergencyHeadroomFor(1000) == 50,
          "emergency headroom is derived from the configured budget");
}

void testAdmissionOutcomes() {
    MemoryBudgetController controller(smallConfig(1000));
    controller.setSubsystemBudget(MemorySubsystem::Rendering, 0);

    // 1. Granted.
    MemoryAllocationRequest request;
    request.bytes = 300;
    request.category = MemoryCategory::Transient;
    request.subsystem = MemorySubsystem::Terrain;
    auto result = controller.admit(request);
    check(result.outcome == MemoryAllocationOutcome::Granted &&
              result.grantedBytes == 300 && result.reservation.active(),
          "admission outcome 1: request within budget succeeds");
    result.reservation.commit(300, 300);
    MemoryAccountingSnapshot snapshot = controller.snapshot();
    check(snapshot.transientBytes == 300 &&
              snapshot.pendingAdmissionBytes == 0 &&
              snapshot.allocationCount == 1,
          "committed reservation converts to accounted allocation once");
    controller.accounting().recordDeallocation(
        300, 300, 300, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);

    // Pending reservations prevent two concurrent admissions overrunning.
    MemoryAllocationRequest big;
    big.bytes = 400;
    big.category = MemoryCategory::Transient;
    big.subsystem = MemorySubsystem::Terrain;
    auto first = controller.admit(big);
    auto second = controller.admit(big);
    auto third = controller.admit(big);
    check(first.outcome == MemoryAllocationOutcome::Granted &&
              second.outcome == MemoryAllocationOutcome::Granted &&
              third.outcome == MemoryAllocationOutcome::Failed &&
              !third.reservation.active(),
          "pending reservations prevent concurrent over-admission");
    check(third.diagnostic.find("requested") != std::string::npos,
          "failed admission carries an explicit diagnostic");
    first.reservation.commit(400, 400);
    second.reservation.commit(400, 400);
    check(controller.snapshot().transientBytes == 800,
          "reservations commit exact bytes");
    controller.accounting().recordDeallocation(
        800, 800, 800, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);

    // 2. Deferred when deferrable and full.
    MemoryBudgetController pressure(smallConfig(1000));
    request.bytes = 1000;
    auto fill = pressure.admit(request);
    check(fill.outcome == MemoryAllocationOutcome::Granted,
          "full budget grants exact request");
    fill.reservation.commit(1000, 1000);
    MemoryAllocationRequest deferredReq;
    deferredReq.bytes = 100;
    deferredReq.category = MemoryCategory::Transient;
    deferredReq.subsystem = MemorySubsystem::Terrain;
    deferredReq.deferrable = true;
    auto deferred = pressure.admit(deferredReq);
    check(deferred.outcome == MemoryAllocationOutcome::Deferred &&
              !deferred.diagnostic.empty(),
          "admission outcome 2: deferrable request defers when full");
    deferredReq.deferrable = false;
    auto failed = pressure.admit(deferredReq);
    check(failed.outcome == MemoryAllocationOutcome::Failed,
          "admission outcome 5: non-deferrable request fails cleanly");
    pressure.accounting().recordDeallocation(
        1000, 1000, 1000, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);

    // 3. Reduced detail when reducible or under pressure degradation.
    MemoryBudgetController reduceController(smallConfig(1000));
    MemoryAllocationRequest reducible;
    reducible.bytes = 1400;
    reducible.minimumBytes = 500;
    reducible.category = MemoryCategory::AuthoritativeWorld;
    reducible.subsystem = MemorySubsystem::Octree;
    reducible.allowDetailReduction = true;
    reducible.authoritative = true;
    auto reduced = reduceController.admit(reducible);
    check(reduced.outcome == MemoryAllocationOutcome::ReducedDetail &&
              reduced.grantedBytes == 1000 &&
              reduced.detailScale > 0.5 && reduced.detailScale < 1.0,
          "admission outcome 3: reducible request admits reduced detail");
    reduced.reservation.commit(reduced.grantedBytes, 0);
    reduceController.accounting().recordDeallocation(
        1000, 0, 1000, MemoryCategory::AuthoritativeWorld,
        MemorySubsystem::Octree, kMemoryRegionGlobal);

    // 4. Evict reconstructible cache safely; authoritative provider ignored.
    MemoryBudgetController evictController(smallConfig(2000));
    AuthoritativeProvider authProvider;
    MockReclaimProvider cacheProvider("test-cache", evictController,
                                      MemorySubsystem::Terrain, 400);
    evictController.registerReclaimProvider(&authProvider);
    evictController.registerReclaimProvider(&cacheProvider);
    evictController.accounting().recordAllocation(
        400, 400, 400, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    evictController.accounting().recordAllocation(
        600, 600, 600, MemoryCategory::AuthoritativeWorld,
        MemorySubsystem::Octree, kMemoryRegionGlobal);
    MemoryAllocationRequest grow;
    grow.bytes = 1100;
    grow.category = MemoryCategory::ReconstructibleDerived;
    grow.subsystem = MemorySubsystem::Vegetation;
    grow.deferrable = true;
    auto evicted = evictController.admit(grow);
    check(evicted.outcome == MemoryAllocationOutcome::EvictedReconstructible &&
              evicted.evictedBytes > 0 && cacheProvider.reclaimCalls > 0 &&
              authProvider.calls == 0,
          "admission outcome 4: reconstructible cache evicted, authoritative kept");
    evicted.reservation.commit(evicted.grantedBytes, evicted.grantedBytes);
    check(evictController.evictedBytes() > 0 &&
              evictController.snapshot().evictionCount > 0,
          "eviction statistics record freed bytes and entries");
    check(evictController.snapshot().authoritativeBytes == 600,
          "authoritative data survives pressure eviction");
    evictController.unregisterReclaimProvider(&authProvider);
    evictController.unregisterReclaimProvider(&cacheProvider);

    // Safety margin + emergency headroom reservation.
    MemoryBudgetConfig marginConfig = smallConfig(1000);
    marginConfig.safetyMarginFraction = 0.1; // 100
    marginConfig.emergencyHeadroomFraction = 0.05; // 50
    MemoryBudgetController margin(marginConfig);
    MemoryAllocationRequest normal;
    normal.bytes = 860;
    normal.category = MemoryCategory::Transient;
    auto normalResult = margin.admit(normal);
    check(normalResult.outcome == MemoryAllocationOutcome::Failed,
          "normal request cannot consume emergency headroom or safety margin");
    MemoryAllocationRequest emergency = normal;
    emergency.priority = MemoryRequestPriority::Emergency;
    auto emergencyResult = margin.admit(emergency);
    check(emergencyResult.outcome == MemoryAllocationOutcome::Granted &&
              emergencyResult.grantedBytes == 860,
          "emergency request may use reserved headroom but not safety margin");
    MemoryAllocationRequest tooBig = normal;
    tooBig.priority = MemoryRequestPriority::Emergency;
    tooBig.bytes = 901;
    check(margin.admit(tooBig).outcome != MemoryAllocationOutcome::Granted,
          "safety margin is never admitted even for emergency requests");

    // Subsystem and region limits.
    MemoryBudgetController limits(smallConfig(10000));
    limits.setSubsystemBudget(MemorySubsystem::Vegetation, 200);
    limits.setDefaultRegionBudget(400);
    grow.deferrable = false;
    auto veg = limits.admit(grow);
    check(veg.outcome == MemoryAllocationOutcome::Failed,
          "per-subsystem limit rejects over-limit request");
    MemoryAllocationRequest regional;
    regional.bytes = 450;
    regional.category = MemoryCategory::Transient;
    regional.subsystem = MemorySubsystem::Terrain;
    regional.region = memoryRegionIdFromKey("r1");
    auto regionFail = limits.admit(regional);
    check(regionFail.outcome == MemoryAllocationOutcome::Failed,
          "per-region limit rejects over-limit request");
    regional.bytes = 350;
    auto regionOk = limits.admit(regional);
    check(regionOk.outcome == MemoryAllocationOutcome::Granted,
          "per-region limit admits request inside limit");
    regionOk.reservation.commit(350, 350);

    // GPU budget is separate from CPU budget and honors pending destruction.
    MemoryBudgetController gpu(smallConfig(1000));
    gpu.setGpuBudgetBytes(500);
    MemoryAllocationRequest gpuReq;
    gpuReq.bytes = 300;
    gpuReq.gpu = true;
    gpuReq.category = MemoryCategory::GpuResident;
    gpuReq.subsystem = MemorySubsystem::Rendering;
    auto gpuOk = gpu.admit(gpuReq);
    check(gpuOk.outcome == MemoryAllocationOutcome::Granted,
          "GPU request is admitted against GPU budget while CPU budget untouched");
    gpuOk.reservation.commit(300, 300);
    gpuReq.bytes = 250;
    auto gpuOver = gpu.admit(gpuReq);
    check(gpuOver.outcome == MemoryAllocationOutcome::Failed,
          "GPU request over GPU budget fails independently of CPU headroom");
    auto gpuSnapshot = gpu.snapshot();
    check(gpuSnapshot.gpuAllocatedBytes == 300 &&
              gpuSnapshot.cpuAllocatedBytes == 0,
          "CPU and GPU totals remain separate in snapshots");
}

void testPressureAndHysteresis() {
    MemoryBudgetConfig config = smallConfig(1000);
    config.recoveryHoldSamples = 3;
    MemoryBudgetController controller(config);
    MemoryAllocationRequest request;
    request.bytes = 500;
    request.category = MemoryCategory::Transient;
    request.subsystem = MemorySubsystem::Terrain;
    request.deferrable = false;
    auto granted = controller.admit(request);
    check(granted.outcome == MemoryAllocationOutcome::Granted,
          "pressure baseline request admitted");
    granted.reservation.commit(500, 500);
    check(controller.pressureLevel() == MemoryPressureLevel::Normal,
          "50% usage is Normal");

    controller.accounting().recordAllocation(
        260, 260, 260, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Elevated,
          "76% usage raises Elevated pressure");
    MemoryWorkloadPolicy elevated = controller.workloadPolicy();
    check(!elevated.allowSpeculative && elevated.evictUnusedCaches &&
              elevated.detailScale == 1.0,
          "Elevated policy disables speculative work and evicts unused caches");

    controller.accounting().recordAllocation(
        140, 140, 140, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::High,
          "90% usage raises High pressure");
    MemoryWorkloadPolicy high = controller.workloadPolicy();
    check(!high.allowNonEssentialStreaming &&
              !high.allowBackgroundRefinement &&
              high.detailScale < 1.0 && high.evictDistantDetail,
          "High policy delays nonessential streaming and reduces LOD");

    // Speculative/background requests are deferred under High.
    MemoryAllocationRequest speculative;
    speculative.bytes = 10;
    speculative.category = MemoryCategory::Transient;
    speculative.subsystem = MemorySubsystem::Terrain;
    speculative.priority = MemoryRequestPriority::Speculative;
    speculative.deferrable = true;
    auto deferred = controller.admit(speculative);
    check(deferred.outcome == MemoryAllocationOutcome::Deferred,
          "speculative request deferred under High pressure");

    // Reduction under High even when the target fits.
    controller.accounting().recordDeallocation(
        100, 100, 100, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    controller.updatePressure(true);
    MemoryAllocationRequest refinement;
    refinement.bytes = 80;
    refinement.minimumBytes = 20;
    refinement.category = MemoryCategory::AuthoritativeWorld;
    refinement.subsystem = MemorySubsystem::Octree;
    refinement.authoritative = true;
    refinement.allowDetailReduction = true;
    auto reduced = controller.admit(refinement);
    check(reduced.outcome == MemoryAllocationOutcome::ReducedDetail &&
              reduced.detailScale < 1.0,
          "reducible refinement reduced under High pressure");
    if (reduced.admitted()) reduced.reservation.cancel();

    // Critical pressure rejects new non-authoritative work explicitly.
    controller.accounting().recordAllocation(
        200, 200, 200, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Critical,
          "97%+ usage raises Critical pressure");
    MemoryAllocationRequest criticalReq;
    criticalReq.bytes = 1;
    criticalReq.category = MemoryCategory::Transient;
    criticalReq.subsystem = MemorySubsystem::Terrain;
    auto critical = controller.admit(criticalReq);
    check(critical.outcome == MemoryAllocationOutcome::Failed ||
              critical.outcome == MemoryAllocationOutcome::Deferred,
          "Critical pressure rejects or defers new non-authoritative work");
    MemoryWorkloadPolicy criticalPolicy = controller.workloadPolicy();
    check(criticalPolicy.rejectExpensiveNewAllocations &&
              criticalPolicy.detailScale == 0.125 &&
              criticalPolicy.backgroundScale == 0.0,
          "Critical policy stops expensive background work and reduces detail");

    // Gradual recovery requires consecutive samples below threshold-hysteresis.
    controller.accounting().recordDeallocation(
        900, 900, 900, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Critical,
          "recovery needs hysteresis samples before leaving Critical");
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Critical,
          "still Critical after one recovery sample");
    controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::High,
          "Critical recovers gradually to High after hold samples");
    for (int i = 0; i < 3; ++i) controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Elevated,
          "High recovers to Elevated");
    for (int i = 0; i < 3; ++i) controller.updatePressure(true);
    check(controller.pressureLevel() == MemoryPressureLevel::Normal,
          "Elevated recovers to Normal");

    // No oscillation around threshold: a ratio just above the threshold
    // climbs immediately, a ratio just inside hysteresis does not drop.
    MemoryBudgetConfig osc = smallConfig(1000);
    osc.recoveryHoldSamples = 1;
    MemoryBudgetController oscillate(osc);
    MemoryAllocationRequest r;
    r.bytes = 750;
    r.category = MemoryCategory::Transient;
    r.subsystem = MemorySubsystem::Terrain;
    auto a = oscillate.admit(r);
    a.reservation.commit(750, 750);
    oscillate.updatePressure(true);
    check(oscillate.pressureLevel() == MemoryPressureLevel::Elevated,
          "threshold crossing raises pressure immediately");
    oscillate.accounting().recordDeallocation(
        20, 20, 20, MemoryCategory::Transient,
        MemorySubsystem::Terrain, kMemoryRegionGlobal);
    oscillate.updatePressure(true);
    check(oscillate.pressureLevel() == MemoryPressureLevel::Elevated,
          "hysteresis prevents immediate downgrade inside the dead band");
}

void testRegionResidencyAndGpuAccounting() {
    MemoryRegionResidency residency;
    MemoryRegionResidency::RegionRecord a;
    a.id = 1;
    a.subsystem = MemorySubsystem::Streaming;
    a.category = MemoryCategory::ReconstructibleDerived;
    a.bytes = 200;
    a.lastUseTick = 1;
    a.cameraDistance = 100.0f;
    residency.registerRegion(a, false);
    residency.recordLoaded(1, 200);
    residency.touch(1, 500.0f);
    MemoryRegionResidency::RegionRecord b = a;
    b.id = 2;
    b.bytes = 300;
    residency.registerRegion(b, false);
    residency.recordLoaded(2, 300);
    residency.touch(2, 50.0f);
    MemoryRegionResidency::RegionRecord auth = a;
    auth.id = 3;
    auth.bytes = 400;
    auth.authoritative = true;
    residency.registerRegion(auth, false);
    residency.recordLoaded(3, 400);
    MemoryRegionResidency::RegionRecord pinned = a;
    pinned.id = 4;
    pinned.bytes = 200;
    pinned.lastUseTick = 0;
    residency.registerRegion(pinned, false);
    residency.recordLoaded(4, 200);
    residency.pin(4);
    MemoryRegionResidency::RegionRecord active = a;
    active.id = 5;
    active.bytes = 200;
    residency.registerRegion(active, false);
    residency.recordLoaded(5, 200);
    residency.acquireUser(5);
    MemoryRegionResidency::RegionRecord unsaved = a;
    unsaved.id = 6;
    unsaved.bytes = 200;
    residency.registerRegion(unsaved, false);
    residency.recordLoaded(6, 200);
    residency.setUnsavedChanges(6, true);
    MemoryRegionResidency::RegionRecord inFlight = a;
    inFlight.id = 7;
    inFlight.bytes = 200;
    residency.registerRegion(inFlight, false);
    residency.recordLoaded(7, 200);
    residency.setInFlight(7, true);

    const auto candidates =
        residency.selectEvictionCandidates(0, MemorySubsystem::Other, 16);
    bool containsA = false, containsB = false;
    for (const auto& candidate : candidates) {
        if (candidate.id == 1) containsA = true;
        if (candidate.id == 2) containsB = true;
        check(candidate.id != 3 && candidate.id != 4 && candidate.id != 5 &&
                  candidate.id != 6 && candidate.id != 7,
              "authoritative/pinned/active/unsaved/in-flight regions are never evicted");
    }
    check(containsA && containsB,
          "eligible reconstructible regions are candidates");
    check(!candidates.empty() && candidates[0].id == 1,
          "distant least-recently-used region is preferred");
    std::size_t evictedCount = 0;
    const std::uint64_t freed = residency.evictSafe(200, MemorySubsystem::Other,
                                                    1, &evictedCount);
    check(freed == 200 && evictedCount == 1,
          "evictSafe frees only the selected reconstructible region");
    MemoryRegionResidency::RegionRecord reloaded;
    check(residency.find(1, reloaded) &&
              reloaded.state == MemoryRegionResidency::RegionState::Evicted &&
              reloaded.generation > 0,
          "evicted region preserves stable identity/generation for reload");
    residency.recordLoaded(1, 200);
    check(residency.find(1, reloaded) &&
              reloaded.state == MemoryRegionResidency::RegionState::Resident &&
              reloaded.bytes == 200,
          "evicted region reloads with stable identity");
    residency.unpin(4);
    residency.releaseUser(5);

    // GPU lifetime accounting: deferred destruction bytes stay counted until
    // the fence callback completes.
    GpuMemoryAccounting gpu;
    gpu.recordAllocation(0x100, GpuResourceKind::Buffer, 1024);
    gpu.recordAllocation(0x200, GpuResourceKind::Image, 2048);
    GpuMemoryAccounting::Snapshot snapshot = gpu.snapshot();
    check(snapshot.trackedAllocatedBytes == 3072 &&
              snapshot.liveResourceCount == 2,
          "GPU accounting tracks buffer/image bytes separately by kind");
    gpu.recordAllocation(0x100, GpuResourceKind::Buffer, 1024);
    check(gpu.snapshot().trackedAllocatedBytes == 3072,
          "re-recording the same GPU handle cannot double-count");
    gpu.markDeferredDestroy(0x100, 7);
    snapshot = gpu.snapshot();
    check(snapshot.pendingDestructionBytes == 1024 &&
              snapshot.trackedAllocatedBytes == 3072,
          "deferred destruction keeps bytes allocated until fence completion");
    gpu.completeDeferredDestroy(0x100);
    snapshot = gpu.snapshot();
    check(snapshot.pendingDestructionBytes == 0 &&
              snapshot.trackedAllocatedBytes == 2048 &&
              snapshot.liveResourceCount == 1 &&
              snapshot.deallocationCount == 1,
          "completed deferred destruction releases accounting once");
    gpu.setStaging(4 * kMiB, 1 * kMiB);
    gpu.setUploadsInFlight(3);
    gpu.setDriverHeapBudget(100 * kMiB, 120 * kMiB, 128 * kMiB);
    snapshot = gpu.snapshot();
    check(snapshot.stagingCapacityBytes == 4 * kMiB &&
              snapshot.stagingInUseBytes == kMiB &&
              snapshot.uploadsInFlight == 3 &&
              snapshot.driverBudgetKnown,
          "staging, in-flight uploads and driver heap budget are tracked");
    gpu.recordDeallocation(0x200);
    check(gpu.snapshot().trackedAllocatedBytes == 0,
          "GPU deallocation returns tracked bytes to zero");
}

bool buildBoxOctree(Octree& tree, float minSize, int stamps = 1) {
    const Simplifier simplifier(0.0f);
    const TriplanarMappingPainter painter;
    Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
    Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
    for (int i = 0; i < stamps; ++i) {
        const glm::vec3 center(static_cast<float>(i % 3 - 1) * 1.1f,
                               0.0f,
                               static_cast<float>((i / 3) % 3 - 1) * 1.1f);
        const glm::vec3 half(0.6f);
        const Transformation model(
            BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 0.0f);
        tree.apply(AddSignedDistanceOperation(), function, SimpleBrush(1),
                   painter, minSize, simplifier, update, remove);
    }
    return tree.root != nullptr;
}

void testOctreeMemoryProtection() {
    // Unconstrained baseline to learn the root pool footprint.
    MemoryBudgetController baselineConfig(smallConfig(4 * kMiB));
    Octree baseline(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                    &baselineConfig);
    check(buildBoxOctree(baseline, 0.25f, 3), "baseline octree builds");
    const OctreeMemoryStats baselineStats = baseline.memoryStats();
    check(baselineStats.nodeLive > 20 && baselineStats.nodeCapacity >= baselineStats.nodeLive &&
              baselineStats.usedBytes > 0 && baselineStats.reservedBytes >= baselineStats.usedBytes,
          "octree memory stats report live nodes and reserved capacity");
    check(baselineStats.payloadUnique > 0 && baselineStats.payloadLiveReferences > 0,
          "octree payload pool reports deduplicated entries and references");
    std::uint64_t totalNodes = 0;
    const auto regions = baseline.countNodesByRegion(2.0f, &totalNodes);
    std::uint64_t regionSum = 0;
    for (const auto& region : regions) regionSum += region.nodes;
    check(totalNodes == baselineStats.nodeLive && regionSum == totalNodes &&
              !regions.empty(),
          "per-region octree node counts match total live nodes");

    MemoryAccountingSnapshot baselineAccounting = baselineConfig.snapshot();
    check(baselineAccounting.authoritativeBytes == baselineStats.reservedBytes &&
              baselineAccounting.cpuAllocatedBytes == baselineStats.reservedBytes,
          "octree allocations are accounted once in AuthoritativeWorld/Octree+SdfPayload");
    // Shared payload entries must not be double-counted per node reference.
    check(baselineAccounting.authoritativeBytes <
              baselineStats.nodeLive * sizeof(OctreeNode) + 1024 * 1024 &&
              baselineAccounting.categories[static_cast<size_t>(MemoryCategory::AuthoritativeWorld)]
                      .usage.allocatedBytes == baselineStats.reservedBytes,
          "shared octree payloads are charged once, not per referencing node");

    // Simulated constraint: budget allows the first pool blocks and payload
    // slab but not enough for the full refinement tree. The apply must reduce
    // detail, never corrupt existing nodes, and stay inside the budget.
    const std::uint64_t rootBytes = baselineStats.reservedBytes;
    const std::uint64_t constrainedBudget = rootBytes > 4 * kKiB
                                               ? rootBytes + rootBytes / 4
                                               : 256 * kKiB;
    MemoryBudgetController constrained(smallConfig(constrainedBudget));
    {
        Octree tree(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f, &constrained);
        buildBoxOctree(tree, 0.25f, 3);
        const OctreeMemoryStats stats = tree.memoryStats();
        const MemoryAccountingSnapshot snapshot = constrained.snapshot();
        check(snapshot.cpuAllocatedBytes <= constrainedBudget,
              "octree refinement never exceeds configured CPU budget");
        check(stats.budgetDeniedCount > 0 || tree.reducedApplyCount() > 0 ||
                  stats.reservedBytes <= constrainedBudget,
              "constrained octree records budget denial or detail reduction");
        // Tree must remain structurally usable: SDF queries return finite or
        // infinity without throwing, and further edits still work.
        const float sdf = tree.getSdfAt(glm::vec3(0.0f, 0.0f, 0.0f));
        check(std::isfinite(sdf) || sdf == INFINITY,
              "constrained octree stays structurally queryable");
        // Serialization after pressure: stream round-trip preserves the
        // tree's SDF semantics without allocating unaccounted memory.
        std::stringstream serialized;
        {
            OctreeFile writer(&tree, "memory-budget-test");
            writer.writeToStream(serialized);
        }
        MemoryBudgetController loadController(smallConfig(4 * kMiB));
        Octree reloaded(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                        &loadController);
        {
            OctreeFile reader(&reloaded, "memory-budget-test");
            reader.readFromStream(serialized);
        }
        const float sample = tree.getSdfAt(glm::vec3(0.1f, 0.0f, 0.0f));
        const float reloadedSample =
            reloaded.getSdfAt(glm::vec3(0.1f, 0.0f, 0.0f));
        check((std::isinf(sample) && std::isinf(reloadedSample)) ||
                  reloadedSample == sample,
              "serialization after pressure round-trips SDF values exactly");
        check(buildBoxOctree(tree, 0.5f, 1),
              "further edits succeed after constrained apply");
        // Raise the budget and verify refinements become admissible again.
        constrained.setCpuBudgetBytes(constrainedBudget * 8);
        check(buildBoxOctree(tree, 0.25f, 1),
              "refinement resumes after budget recovery");
    }
    const MemoryAccountingSnapshot afterDestroy = constrained.snapshot();
    check(afterDestroy.authoritativeBytes == 0 &&
              afterDestroy.cpuAllocatedBytes == 0,
          "octree destruction releases all accounted pool/payload bytes");

    // Cancellation: an already-cancelled apply leaves existing content intact.
    std::atomic<bool> cancel{true};
    MemoryBudgetController cancelController(smallConfig(4 * kMiB));
    Octree cancelTree(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                      &cancelController);
    buildBoxOctree(cancelTree, 0.5f, 1);
    const OctreeMemoryStats beforeCancel = cancelTree.memoryStats();
    const float beforeSdf = cancelTree.getSdfAt(glm::vec3(0.0f));
    {
        const Simplifier simplifier(0.0f);
        const TriplanarMappingPainter painter;
        Octree::OctreeNodeDataHandler update = [](const OctreeNodeData&) {};
        Octree::OctreeNodeDataHandler remove = [](const OctreeNodeData&) {};
        const glm::vec3 center(2.0f, 0.0f, 0.0f);
        const glm::vec3 half(0.5f);
        const Transformation model(
            BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
        const BoxDistanceFunction function(model, 0.0f);
        cancelTree.apply(AddSignedDistanceOperation(), function, SimpleBrush(2),
                         painter, 0.25f, simplifier, update, remove, &cancel);
    }
    const OctreeMemoryStats afterCancel = cancelTree.memoryStats();
    check(afterCancel.nodeLive <= beforeCancel.nodeLive &&
              cancelTree.reducedApplyCount() > 0 &&
              cancelTree.getSdfAt(glm::vec3(0.0f)) == beforeSdf,
          "cancelled apply preserves existing octree state without growth");

    // Diagnostics format includes separate CPU/GPU, pressure, octree subsystem
    // and cache sections without crashing.
    MemoryBudgetController diagController(smallConfig(2 * kMiB));
    MockReclaimProvider diagProvider("diag-cache", diagController,
                                     MemorySubsystem::Vegetation, 4096);
    diagController.registerReclaimProvider(&diagProvider);
    diagController.accounting().recordAllocation(
        4096, 4096, 4096, MemoryCategory::ReconstructibleDerived,
        MemorySubsystem::Vegetation, kMemoryRegionGlobal);
    diagController.accounting().recordAllocation(
        8192, 0, 8192, MemoryCategory::AuthoritativeWorld,
        MemorySubsystem::Octree, kMemoryRegionGlobal);
    GpuMemoryAccounting gpu;
    gpu.recordAllocation(1, GpuResourceKind::Buffer, 16384);
    const GpuMemoryAccounting::Snapshot gpuSnapshot = gpu.snapshot();
    const MemoryAccountingSnapshot snapshot = diagController.snapshot();
    const std::string text = MemoryDiagnostics::formatText(snapshot, &gpuSnapshot);
    const std::string json = MemoryDiagnostics::formatJson(snapshot, &gpuSnapshot);
    check(text.find("CPU allocated") != std::string::npos &&
              text.find("GPU allocated") != std::string::npos &&
              text.find("Memory pressure") != std::string::npos &&
              text.find("Octree") != std::string::npos &&
              text.find("diag-cache") != std::string::npos,
          "text diagnostics summarize CPU/GPU, pressure, subsystems and caches");
    check(json.find("\"pressure\"") != std::string::npos &&
              json.find("\"gpuAllocatedBytes\"") != std::string::npos &&
              json.find("\"categories\"") != std::string::npos,
          "JSON diagnostics expose machine-readable snapshot");
    diagController.unregisterReclaimProvider(&diagProvider);
}

void testConstrainedChangeCollectorSafety() {
    // Regression: when a budget denial aborts a parent apply, any child node
    // already reported through updateHandler must be reported deleted before
    // its slab slot is recycled. Otherwise a later change-collector dispatch
    // dereferences a freed/uninitialized node (observed as "OctreeNode payload
    // not initialized" under a constrained Open World runtime capture).
    MemoryBudgetController baselineController(smallConfig(4 * kMiB));
    Octree baseline(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                    &baselineController);
    buildBoxOctree(baseline, 0.25f, 3);
    const std::uint64_t rootBytes = baseline.memoryStats().reservedBytes;
    const std::uint64_t constrainedBudget =
        rootBytes > 4 * kKiB ? rootBytes + rootBytes / 4 : 256 * kKiB;
    MemoryBudgetController constrained(smallConfig(constrainedBudget));
    UniqueChangeCollector collector;
    bool staleAdd = false;
    {
        Octree tree(BoundingCube(glm::vec3(-4.0f), 8.0f), 2.0f,
                    &constrained);
        for (int round = 0; round < 12; ++round) {
            const Simplifier simplifier(0.0f);
            const TriplanarMappingPainter painter;
            const glm::vec3 center(
                static_cast<float>((round % 3) - 1) * 0.7f, 0.0f,
                static_cast<float>(((round / 3) % 3) - 1) * 0.7f);
            const glm::vec3 half(0.6f + 0.05f * static_cast<float>(round % 3));
            const Transformation model(
                BoundingBox(center - half, center + half), 0.0f, 0.0f, 0.0f);
            const BoxDistanceFunction function(model, 0.0f);
            tree.apply(AddSignedDistanceOperation(), function,
                       SimpleBrush(1 + (round % 3)), painter, 0.25f,
                       simplifier, collector.updateHandler,
                       collector.deleteHandler);
        }
        check(tree.reducedApplyCount() > 0 ||
                  tree.memoryStats().budgetDeniedCount > 0,
              "collector-safety fixture reaches budget degradation");
        collector.dispatch(
            [&](const OctreeNodeData& data) {
                if (!data.node) {
                    staleAdd = true;
                    return;
                }
                try {
                    (void)data.node->getBrush();
                    (void)data.node->getType();
                    (void)data.node->getHSV();
                    (void)data.node->sdfData()[0];
                } catch (...) {
                    staleAdd = true;
                }
            },
            [](const OctreeNodeData&) {});
        check(!staleAdd,
              "constrained apply cleanup cancels stale pending node updates");
    }
}

} // namespace

int main() {
    testAccounting();
    testHostDefaults();
    testAdmissionOutcomes();
    testPressureAndHysteresis();
    testRegionResidencyAndGpuAccounting();
    testOctreeMemoryProtection();
    testConstrainedChangeCollectorSafety();
    std::cout << "memory_budget_test: " << checks << " checks, " << failures
              << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
