#include "SurfaceMappingManager.hpp"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <future>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

#include "../types/Settings.hpp"
#include "../space/Octree.hpp"
#include "../vulkan/core/VulkanApp.hpp"
#include "../vulkan/ubo/UniformObject.hpp"
#include "SurfaceMappingSdf.hpp"
#include "detail/SurfaceMappingBuild.hpp"
#include "SurfaceMappingGpuLayout.hpp"

namespace {

using Clock = std::chrono::steady_clock;
using namespace surface_mapping;
using namespace surface_mapping::detail;

MappingBuildSettings snapshotSettings(const Settings& s, const glm::vec3& camera) {
    MappingBuildSettings out;
    out.seedSpacing = std::clamp(s.sdfMappingSeedSpacing, 2.0f, 256.0f);
    out.seedMaxPatchRadius =
        std::clamp(s.sdfMappingMaxPatchRadius, out.seedSpacing, 512.0f);
    out.seedSteps = std::clamp(s.sdfMappingIntegrationSteps, 4, 64);
    out.seedCurvatureAware = s.sdfMappingCurvatureAware;
    out.seedBlendWidth = std::clamp(s.sdfMappingBlendWidth, 0.05f, 64.0f);
    out.seedMaxConnections = std::clamp(s.sdfMappingMaxConnections, 1,
                                        int(kMaxSeedConnections));
    out.chart.radialCurves =
        std::clamp(s.splineMappingRadialCurves & ~1, 4,
                   int(kMaxRadialCurves));
    out.chart.radialStep = std::clamp(s.splineMappingRadialStep, 0.25f, 64.0f);
    out.chart.maxRadius = std::clamp(s.splineMappingMaxRadius, 1.0f, 512.0f);
    out.chart.maxRadialSteps =
        std::clamp(s.splineMappingMaxRadialSteps, 1, int(kMaxRadialSteps));
    out.chart.normalAlignment =
        std::clamp(s.splineMappingNormalAlignment, 0.1f, 0.95f);
    out.chart.holonomyStrength =
        std::clamp(s.splineMappingHolonomyStrength, 0.001f, 1.0f);
    out.chartSampleDensity =
        std::clamp(s.splineMappingSampleDensity, 0.25f, 4.0f);
    out.chartOverlapBlend =
        std::clamp(s.splineMappingOverlapBlend, 0.1f, 64.0f);
    out.chartPlacementSpacing = out.chart.maxRadius;
    out.cameraPos = camera;
    return out;
}

uint64_t hashMappingBuildSettings(const MappingBuildSettings& bs) {
    uint64_t h = 1469598103934665603ull;
    auto mix32 = [&h](uint32_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    auto mixf = [&h](float v) {
        h ^= std::bit_cast<uint32_t>(v);
        h *= 1099511628211ull;
    };
    mixf(bs.seedSpacing);
    mixf(bs.seedMaxPatchRadius);
    mix32(static_cast<uint32_t>(bs.seedSteps));
    mix32(bs.seedCurvatureAware ? 1u : 0u);
    mixf(bs.seedBlendWidth);
    mix32(static_cast<uint32_t>(bs.seedMaxConnections));
    mix32(static_cast<uint32_t>(bs.chart.radialCurves));
    mix32(static_cast<uint32_t>(bs.chart.maxRadialSteps));
    mixf(bs.chart.radialStep);
    mixf(bs.chart.maxRadius);
    mixf(bs.chart.normalAlignment);
    mixf(bs.chart.holonomyStrength);
    mixf(bs.chartSampleDensity);
    mixf(bs.chartOverlapBlend);
    mixf(bs.chartPlacementSpacing);
    return h;
}

BuildRegion workingRegion(const SurfaceMappingSdf& sdf,
                          const MappingBuildSettings& settings,
                          const glm::vec3& camera) {
    BuildRegion region;
    if (sdf.empty()) return region;
    glm::vec3 mn(1.0e30f), mx(-1.0e30f);
    for (const auto& tree : sdf.octrees()) {
        if (!tree) continue;
        mn = glm::min(mn, tree->getMin());
        mx = glm::max(mx, tree->getMax());
    }
    if (!(mn.x <= mx.x && mn.y <= mx.y && mn.z <= mx.z)) return region;
    const glm::vec3 extent = mx - mn;
    const float maxExtent = std::max(std::max(extent.x, extent.y), extent.z);
    const float half = std::clamp(
        std::max({512.0f, settings.seedSpacing * 20.0f,
                  settings.chartPlacementSpacing * 16.0f}),
        256.0f, 1024.0f);
    if (maxExtent > 2048.0f) {
        const glm::vec3 boxMin = camera - glm::vec3(half);
        const glm::vec3 boxMax = camera + glm::vec3(half);
        mn = glm::max(mn, boxMin);
        mx = glm::min(mx, boxMax);
    }
    if (!(mn.x <= mx.x && mn.y <= mx.y && mn.z <= mx.z)) return region;
    region.min = mn;
    region.max = mx;
    region.valid = true;
    return region;
}

SurfaceMappingMode parseModeEnv() {
    const char* env = std::getenv("VULKAN_SURFACE_MAPPING_MODE");
    if (!env) return SurfaceMappingMode::Triplanar;
    std::string v(env);
    std::transform(v.begin(), v.end(), v.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (v == "1" || v == "sdf" || v == "implicit" || v == "implicit-uvs" ||
        v == "sdf-surface-following")
        return SurfaceMappingMode::SdfSurfaceFollowing;
    if (v == "2" || v == "spline" || v == "splines" ||
        v == "smoothed-geodesic-splines")
        return SurfaceMappingMode::SmoothedGeodesicSplines;
    return SurfaceMappingMode::Triplanar;
}

struct BuildRequest {
    uint64_t revision = 0;
    bool fullRebuild = true;
    bool hasDirty = false;
    glm::vec3 dirtyMin{0.0f};
    glm::vec3 dirtyMax{0.0f};
    glm::vec3 cameraPos{0.0f};
    SurfaceMappingMode mode = SurfaceMappingMode::Triplanar;
    MappingBuildSettings settings{};
    SurfaceMappingSdf sdf;
};

struct BuildResult {
    uint64_t generation = 0;
    uint64_t revision = 0;
    SurfaceMappingMode mode = SurfaceMappingMode::Triplanar;
    bool ok = false;
    double buildMs = 0.0;
    SeedCacheData seeds;
    ChartCacheData charts;
    uint64_t cpuSdfEvals = 0;
    uint64_t settingsHash = 0;
};

}  // namespace

struct SurfaceMappingManager::Impl {
    VulkanApp* app = nullptr;
    Settings* settings = nullptr;
    Buffer dataBuffer{};
    Buffer gridBuffer{};
    Buffer statsBuffer{};
    VkDeviceSize dataCapacity = 0;
    VkDeviceSize gridCapacity = 0;
    VkDeviceSize statsCapacity = 0;
    VkDeviceSize dataUploadedSize = 0;
    VkDeviceSize gridUploadedSize = 0;
    bool buffersDirty = true;
    bool statsEnabled = false;

    SurfaceMappingMode activeMode = SurfaceMappingMode::Triplanar;
    uint32_t requestedModeMask = 0u;
    bool publishPending = false;
    uint64_t currentRevision = 0;
    SurfaceMappingSdf sdfSnapshot;
    glm::vec3 lastCamera{0.0f};

    SeedCacheData seedCache;
    ChartCacheData chartCache;
    uint64_t seedSettingsHash = 0;
    uint64_t chartSettingsHash = 0;
    GpuMappingTable meta;

    struct ModePending {
        bool full = true;
        bool hasDirty = false;
        glm::vec3 dirtyMin{0.0f};
        glm::vec3 dirtyMax{0.0f};
    };
    ModePending seedPending;
    ModePending chartPending;

    std::future<BuildResult> future;
    uint64_t generation = 0;
    BuildRequest activeRequest;
    bool activeRequestValid = false;

    Stats stats;
    double generationSumMs = 0.0;
    uint64_t generationCount = 0;

    static constexpr uint32_t kSeedBit =
        surfaceMappingModeBit(SurfaceMappingMode::SdfSurfaceFollowing);
    static constexpr uint32_t kChartBit =
        surfaceMappingModeBit(SurfaceMappingMode::SmoothedGeodesicSplines);

    bool seedRequested() const { return (requestedModeMask & kSeedBit) != 0u; }
    bool chartRequested() const { return (requestedModeMask & kChartBit) != 0u; }
    bool modeRequested(SurfaceMappingMode mode) const {
        return (requestedModeMask & surfaceMappingModeBit(mode)) != 0u;
    }

    void markDescriptorDirty() { buffersDirty = true; }

    void updateStatsFromCaches() {
        stats.mode = activeMode;
        stats.requestedModes = requestedModeMask;
        stats.revision = currentRevision;
        stats.building = future.valid();

        stats.activeSeeds = static_cast<uint32_t>(seedCache.records.size());
        uint32_t validSeeds = 0;
        for (const auto& r : seedCache.records)
            if (r.second.valid) ++validSeeds;
        stats.validSeeds = validSeeds;
        stats.invalidSeeds = stats.activeSeeds - validSeeds;
        stats.seedEdges = static_cast<uint32_t>(seedCache.edges.size());
        stats.acceptedSeeds =
            static_cast<uint32_t>(seedCache.acceptedCandidates);
        stats.rejectedSeeds =
            static_cast<uint32_t>(seedCache.rejectedCandidates);

        stats.activeCharts = static_cast<uint32_t>(chartCache.records.size());
        uint32_t validCharts = 0;
        for (const auto& r : chartCache.records)
            if (r.second.valid) ++validCharts;
        stats.validCharts = validCharts;
        stats.invalidCharts = stats.activeCharts - validCharts;
        stats.acceptedCharts =
            static_cast<uint32_t>(chartCache.acceptedCandidates);
        stats.rejectedCharts =
            static_cast<uint32_t>(chartCache.rejectedCandidates);

        const bool seedOk = !seedRequested() ||
            (currentRevision != 0 && seedCache.revision == currentRevision);
        const bool chartOk = !chartRequested() ||
            (currentRevision != 0 && chartCache.revision == currentRevision);
        stats.cacheValid = seedOk && chartOk;
        stats.ready = stats.cacheValid && !future.valid();
    }

    void readGpuStats() {
        if (!statsBuffer.mappedData) return;
        const uint32_t* c = static_cast<const uint32_t*>(statsBuffer.mappedData);
        stats.gpuSdfEvals = c[0];
        stats.gpuWalkSteps = c[1];
        stats.gpuSeedCandidates = c[2];
        stats.gpuWalkFailures = c[3];
        stats.gpuChartEvals = c[4];
        stats.gpuInverseIterations = c[5];
        stats.gpuInverseValid = c[6];
        stats.gpuValidHits = c[7];
        stats.gpuInvalidHits = c[8];
        stats.gpuFallbackHits = c[9];
        stats.gpuOverlapCandidates = c[10];
        stats.gpuChartRejects = c[11];
        stats.gpuTextureFetches = c[12];
        stats.gpuWalkInitFails = c[13];
        stats.gpuWalkStepSdfFails = c[14];
        stats.gpuWalkNonfiniteFails = c[15];
        stats.gpuWalkSharpFails = c[16];
        stats.gpuWalkMaxWalkFails = c[17];
        stats.gpuWalkConvergeFails = c[18];
        stats.gpuWalkStarted = c[19];
    }

    bool ensureStorageBuffer(VulkanApp* vk, Buffer& buf, VkDeviceSize& capacity,
                             VkDeviceSize required) {
        if (!vk) return false;
        const VkDeviceSize minCapacity = std::max<VkDeviceSize>(required, 32);
        if (buf.buffer != VK_NULL_HANDLE && capacity >= minCapacity) return true;
        VkDeviceSize newCap = std::max<VkDeviceSize>(minCapacity, 4096);
        while (newCap < minCapacity) newCap *= 2;
        Buffer fresh{};
        try {
            fresh = vk->createBuffer(
                newCap,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                    VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                true);
        } catch (const std::exception& e) {
            std::cerr << "[SurfaceMapping] buffer allocation failed: " << e.what()
                      << std::endl;
            return false;
        }
        if (buf.buffer != VK_NULL_HANDLE) {
            // Descriptor rebinding only happens between frames; drain pending
            // GPU work before releasing the old mapping buffer.
            vk->deviceWaitIdle();
            vk->destroyBuffer(buf);
        }
        buf = fresh;
        capacity = newCap;
        markDescriptorDirty();
        return true;
    }

    void uploadMapping(const GpuMappingTable& table) {
        if (!app) return;
        const VkDeviceSize dataBytes = std::max<VkDeviceSize>(
            table.dataWords.size() * sizeof(glm::vec4), sizeof(glm::vec4));
        const VkDeviceSize gridBytes = std::max<VkDeviceSize>(
            table.gridWords.size() * sizeof(uint32_t), sizeof(uint32_t));
        if (!ensureStorageBuffer(app, dataBuffer, dataCapacity, dataBytes) ||
            !ensureStorageBuffer(app, gridBuffer, gridCapacity, gridBytes))
            return;
        std::memset(dataBuffer.mappedData, 0, static_cast<size_t>(dataCapacity));
        std::memset(gridBuffer.mappedData, 0, static_cast<size_t>(gridCapacity));
        if (!table.dataWords.empty()) {
            std::memcpy(dataBuffer.mappedData, table.dataWords.data(),
                        table.dataWords.size() * sizeof(glm::vec4));
        }
        if (!table.gridWords.empty()) {
            std::memcpy(gridBuffer.mappedData, table.gridWords.data(),
                        table.gridWords.size() * sizeof(uint32_t));
        }
        dataUploadedSize = dataBytes;
        gridUploadedSize = gridBytes;
        // Counters describe rendered frames using this exact publication:
        // clear the optional atomic buffer after the old table is retired.
        if (statsBuffer.mappedData && statsCapacity > 0) {
            app->deviceWaitIdle();
            std::memset(statsBuffer.mappedData, 0,
                        static_cast<size_t>(statsCapacity));
        }
        stats.dataBytes = dataBytes;
        stats.gridBytes = gridBytes;
        stats.dataWords = table.dataWords.size();
        stats.gridCells = table.gridWords.size();
        meta = table;
        markDescriptorDirty();
        updateStatsFromCaches();
    }

    // Publish every requested mode whose cache matches the current scene
    // revision; a missing/stale mode simply contributes zero counts so the
    // shader falls back to Triplanar for materials using it.
    void publishCombined() {
        if (!settings) return;
        const MappingBuildSettings bs = snapshotSettings(*settings, lastCamera);
        const bool seedReady = seedRequested() && currentRevision != 0 &&
                               seedCache.revision == currentRevision;
        const bool chartReady = chartRequested() && currentRevision != 0 &&
                                chartCache.revision == currentRevision;
        GpuMappingTable seedTable;
        GpuMappingTable chartTable;
        if (seedReady) packSeedMapping(seedCache, bs, seedTable);
        if (chartReady) packChartMapping(chartCache, bs, chartTable);
        GpuMappingTable combined;
        combineGpuMappingTables(seedTable, chartTable, combined);
        uploadMapping(combined);
    }

    void launch(const BuildRequest& request) {
        if (!request.sdf.empty()) {
            // Request already owns its surface snapshot.
        }
        SeedCacheData seedStart;
        ChartCacheData chartStart;
        if (!request.fullRebuild) {
            if (request.mode == SurfaceMappingMode::SdfSurfaceFollowing)
                seedStart = seedCache;
            else if (request.mode == SurfaceMappingMode::SmoothedGeodesicSplines)
                chartStart = chartCache;
        }
        const uint64_t gen = ++generation;
        activeRequest = request;
        activeRequestValid = true;
        const MappingBuildSettings settingsCopy = request.settings;
        const bool full = request.fullRebuild;
        const bool hasDirty = request.hasDirty;
        const glm::vec3 dmin = request.dirtyMin;
        const glm::vec3 dmax = request.dirtyMax;
        const uint64_t revision = request.revision;
        const SurfaceMappingMode mode = request.mode;
        SurfaceMappingSdf sdfCopy = request.sdf;
        sdfCopy.resetEvaluationCount();
        const BuildRegion region =
            workingRegion(sdfCopy, settingsCopy, request.cameraPos);
        future = std::async(std::launch::async,
                            [gen, revision, mode, settingsCopy, sdfCopy, region,
                             full, hasDirty, dmin, dmax,
                             seedStart = std::move(seedStart),
                             chartStart = std::move(chartStart)]() mutable {
            BuildResult result;
            result.generation = gen;
            result.revision = revision;
            result.mode = mode;
            const auto start = Clock::now();
            result.settingsHash = hashMappingBuildSettings(settingsCopy);
            if (mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                result.seeds = std::move(seedStart);
                if (!region.valid) {
                    result.seeds.records.clear();
                    result.seeds.edges.clear();
                    result.seeds.revision = revision;
                } else {
                    updateSeedCache(sdfCopy, settingsCopy, region, full,
                                    hasDirty ? dmin : glm::vec3(0.0f),
                                    hasDirty ? dmax : glm::vec3(0.0f),
                                    revision, result.seeds);
                }
                result.ok = true;
            } else if (mode ==
                       SurfaceMappingMode::SmoothedGeodesicSplines) {
                result.charts = std::move(chartStart);
                if (!region.valid) {
                    result.charts.records.clear();
                    result.charts.revision = revision;
                } else {
                    updateChartCache(sdfCopy, settingsCopy, region, full,
                                     hasDirty ? dmin : glm::vec3(0.0f),
                                     hasDirty ? dmax : glm::vec3(0.0f),
                                     revision, result.charts);
                }
                result.ok = true;
            } else {
                result.ok = true;
            }
            result.cpuSdfEvals = sdfCopy.evaluationCount();
            result.buildMs = std::chrono::duration<double, std::milli>(
                                 Clock::now() - start)
                                 .count();
            return result;
        });
        stats.building = true;
        stats.ready = false;
        updateStatsFromCaches();
    }

    BuildRequest makeRequest(uint64_t revision, SurfaceMappingMode mode,
                             const MappingBuildSettings& buildSettings,
                             bool full, bool hasDirty, const glm::vec3& dmin,
                             const glm::vec3& dmax) const {
        BuildRequest req;
        req.revision = revision;
        req.mode = mode;
        req.settings = buildSettings;
        req.sdf = sdfSnapshot;
        req.cameraPos = buildSettings.cameraPos;
        req.fullRebuild = full;
        req.hasDirty = hasDirty;
        req.dirtyMin = dmin;
        req.dirtyMax = dmax;
        return req;
    }

    ModePending& pendingFor(SurfaceMappingMode mode) {
        return mode == SurfaceMappingMode::SmoothedGeodesicSplines
                   ? chartPending
                   : seedPending;
    }

    void mergePending(ModePending& pending, bool full, bool hasDirty,
                      const glm::vec3& mn, const glm::vec3& mx) {
        if (full) {
            pending.full = true;
            pending.hasDirty = false;
            return;
        }
        if (!hasDirty) return;
        if (!pending.hasDirty) {
            pending.hasDirty = true;
            pending.dirtyMin = mn;
            pending.dirtyMax = mx;
        } else {
            pending.dirtyMin = glm::min(pending.dirtyMin, mn);
            pending.dirtyMax = glm::max(pending.dirtyMax, mx);
        }
    }
};

SurfaceMappingManager::SurfaceMappingManager() : impl_(std::make_unique<Impl>()) {}
SurfaceMappingManager::~SurfaceMappingManager() = default;

bool SurfaceMappingManager::initialize(VulkanApp* app, Settings* settings) {
    impl_->app = app;
    impl_->settings = settings;
    if (!app || !settings) return false;
    if (const char* statsEnv = std::getenv("VULKAN_SURFACE_MAPPING_STATS")) {
        impl_->statsEnabled = statsEnv[0] != '0';
    }
    const SurfaceMappingMode envMode = parseModeEnv();
    if (std::getenv("VULKAN_SURFACE_MAPPING_MODE"))
        settings->surfaceMappingMode = envMode;

    impl_->statsBuffer = app->createBuffer(
        32 * sizeof(uint32_t),
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
            VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        true);
    impl_->statsCapacity = 32 * sizeof(uint32_t);
    impl_->stats.statsBytes = impl_->statsCapacity;
    impl_->stats.gpuStatsEnabled = impl_->statsEnabled;

    // Valid fallback buffers with zero counts so early descriptor binds are
    // always complete; the shader checks the counts before dereferencing.
    impl_->activeMode = settings->surfaceMappingMode;
    GpuMappingTable empty;
    impl_->uploadMapping(empty);
    impl_->stats.mode = impl_->activeMode;
    impl_->stats.building = false;
    impl_->stats.ready = true;
    std::cout << "[SurfaceMapping] initialized mode="
              << surfaceMappingModeName(impl_->activeMode)
              << " gpuStats=" << (impl_->statsEnabled ? 1 : 0) << std::endl;
    return true;
}

void SurfaceMappingManager::shutdown(VulkanApp* app) {
    if (!app) return;
    if (impl_->future.valid()) {
        try {
            (void)impl_->future.get();
        } catch (...) {
        }
    }
    if (impl_->dataBuffer.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(impl_->dataBuffer);
        impl_->dataBuffer = Buffer{};
    }
    if (impl_->gridBuffer.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(impl_->gridBuffer);
        impl_->gridBuffer = Buffer{};
    }
    if (impl_->statsBuffer.buffer != VK_NULL_HANDLE) {
        app->destroyBuffer(impl_->statsBuffer);
        impl_->statsBuffer = Buffer{};
    }
    impl_->dataCapacity = 0;
    impl_->gridCapacity = 0;
    impl_->statsCapacity = 0;
}

void SurfaceMappingManager::setRequestedModes(uint32_t modeMask) {
    modeMask &= (impl_->kSeedBit | impl_->kChartBit);
    if (modeMask == impl_->requestedModeMask) return;
    impl_->requestedModeMask = modeMask;
    impl_->publishPending = true;
    impl_->updateStatsFromCaches();
}

void SurfaceMappingManager::notifySceneRevision(
    uint64_t revision, bool fullRebuild, bool hasDirty, const glm::vec3& dirtyMin,
    const glm::vec3& dirtyMax,
    const std::vector<std::shared_ptr<Octree>>& solidOctrees) {
    const uint64_t prevRevision = impl_->currentRevision;
    impl_->currentRevision = revision;
    impl_->sdfSnapshot.clear();
    for (const auto& tree : solidOctrees) impl_->sdfSnapshot.addOctree(tree);
    if (impl_->settings)
        impl_->activeMode = impl_->settings->surfaceMappingMode;

    const auto updatePending = [&](uint64_t cacheRev,
                                   Impl::ModePending& pending) {
        if (cacheRev == revision) {
            pending.full = false;
            pending.hasDirty = false;
            return;
        }
        const bool cacheMatchesPrev =
            prevRevision != 0 && cacheRev == prevRevision;
        const bool full = fullRebuild || !hasDirty || !cacheMatchesPrev;
        if (full) {
            pending.full = true;
            pending.hasDirty = false;
        } else if (!pending.full) {
            impl_->mergePending(pending, false, true, dirtyMin, dirtyMax);
        }
    };
    updatePending(impl_->seedCache.revision, impl_->seedPending);
    updatePending(impl_->chartCache.revision, impl_->chartPending);
}

void SurfaceMappingManager::update(VulkanApp* app, const glm::vec3& cameraPos) {
    if (!app || !impl_->settings) return;
    impl_->lastCamera = cameraPos;
    Settings& s = *impl_->settings;
    // Clamp all exposed values so direct Settings edits cannot feed invalid
    // ranges into the GPU layout.
    s.sdfMappingSeedSpacing = std::clamp(s.sdfMappingSeedSpacing, 2.0f, 256.0f);
    s.sdfMappingMaxPatchRadius =
        std::clamp(s.sdfMappingMaxPatchRadius, s.sdfMappingSeedSpacing, 512.0f);
    s.sdfMappingIntegrationSteps =
        std::clamp(s.sdfMappingIntegrationSteps, 4, 64);
    s.sdfMappingBlendWidth = std::clamp(s.sdfMappingBlendWidth, 0.05f, 64.0f);
    s.sdfMappingMaxConnections =
        std::clamp(s.sdfMappingMaxConnections, 1, int(kMaxSeedConnections));
    s.splineMappingRadialCurves =
        std::clamp(s.splineMappingRadialCurves & ~1, 4, int(kMaxRadialCurves));
    s.splineMappingRadialStep =
        std::clamp(s.splineMappingRadialStep, 0.25f, 64.0f);
    s.splineMappingMaxRadius =
        std::clamp(s.splineMappingMaxRadius, 1.0f, 512.0f);
    s.splineMappingMaxRadialSteps =
        std::clamp(s.splineMappingMaxRadialSteps, 1, int(kMaxRadialSteps));
    s.splineMappingNormalAlignment =
        std::clamp(s.splineMappingNormalAlignment, 0.1f, 0.95f);
    s.splineMappingHolonomyStrength =
        std::clamp(s.splineMappingHolonomyStrength, 0.001f, 1.0f);
    s.splineMappingSampleDensity =
        std::clamp(s.splineMappingSampleDensity, 0.25f, 4.0f);
    s.splineMappingOverlapBlend =
        std::clamp(s.splineMappingOverlapBlend, 0.1f, 64.0f);

    impl_->activeMode = s.surfaceMappingMode;
    bool publishNeeded = impl_->publishPending;
    impl_->publishPending = false;

    // Poll the in-flight preprocessing job.
    if (impl_->future.valid() &&
        impl_->future.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        BuildResult result;
        try {
            result = impl_->future.get();
        } catch (const std::exception& e) {
            std::cerr << "[SurfaceMapping] build worker failed: " << e.what()
                      << std::endl;
            impl_->future = std::future<BuildResult>();
            if (impl_->activeRequestValid) {
                const SurfaceMappingMode mode = impl_->activeRequest.mode;
                const uint64_t hash = hashMappingBuildSettings(
                    snapshotSettings(s, cameraPos));
                if (mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                    impl_->seedCache = SeedCacheData{};
                    impl_->seedCache.revision = impl_->currentRevision;
                    impl_->seedSettingsHash = hash;
                } else if (mode ==
                           SurfaceMappingMode::SmoothedGeodesicSplines) {
                    impl_->chartCache = ChartCacheData{};
                    impl_->chartCache.revision = impl_->currentRevision;
                    impl_->chartSettingsHash = hash;
                }
                auto& pending = impl_->pendingFor(mode);
                pending.full = false;
                pending.hasDirty = false;
            }
            impl_->activeRequestValid = false;
            impl_->publishCombined();
            impl_->updateStatsFromCaches();
            return;
        } catch (...) {
            std::cerr << "[SurfaceMapping] build worker failed (unknown)"
                      << std::endl;
            impl_->future = std::future<BuildResult>();
            if (impl_->activeRequestValid) {
                const SurfaceMappingMode mode = impl_->activeRequest.mode;
                const uint64_t hash = hashMappingBuildSettings(
                    snapshotSettings(s, cameraPos));
                if (mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                    impl_->seedCache = SeedCacheData{};
                    impl_->seedCache.revision = impl_->currentRevision;
                    impl_->seedSettingsHash = hash;
                } else if (mode ==
                           SurfaceMappingMode::SmoothedGeodesicSplines) {
                    impl_->chartCache = ChartCacheData{};
                    impl_->chartCache.revision = impl_->currentRevision;
                    impl_->chartSettingsHash = hash;
                }
                auto& pending = impl_->pendingFor(mode);
                pending.full = false;
                pending.hasDirty = false;
            }
            impl_->activeRequestValid = false;
            impl_->publishCombined();
            impl_->updateStatsFromCaches();
            return;
        }
        impl_->future = std::future<BuildResult>();
        const bool accepted =
            result.ok && result.generation == impl_->generation &&
            result.revision == impl_->currentRevision &&
            result.mode != SurfaceMappingMode::Triplanar &&
            impl_->modeRequested(result.mode);
        ++impl_->stats.buildCount;
        impl_->stats.lastGenerationMs = result.buildMs;
        impl_->stats.cpuSdfEvals = result.cpuSdfEvals;
        const bool wasIncremental =
            impl_->activeRequestValid && !impl_->activeRequest.fullRebuild;
        impl_->stats.lastBuildIncremental = wasIncremental;
        ++impl_->generationCount;
        impl_->generationSumMs += result.buildMs;
        impl_->stats.averageGenerationMs =
            impl_->generationSumMs / double(impl_->generationCount);
        if (accepted) {
            if (wasIncremental) ++impl_->stats.incrementalBuilds;
            else ++impl_->stats.fullBuilds;
            if (result.mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                impl_->seedCache = std::move(result.seeds);
                impl_->seedCache.revision = impl_->currentRevision;
                impl_->seedSettingsHash = result.settingsHash;
            } else {
                impl_->chartCache = std::move(result.charts);
                impl_->chartCache.revision = impl_->currentRevision;
                impl_->chartSettingsHash = result.settingsHash;
            }
            publishNeeded = true;
            impl_->publishCombined();
            publishNeeded = false;
            if (std::getenv("VULKAN_SURFACE_MAPPING_DEBUG_SEEDS") &&
                result.mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                for (const auto& entry : impl_->seedCache.records) {
                    const auto& r = entry.second;
                    std::cout << "[SurfaceMapping] seed key=" << entry.first
                              << " pos=(" << r.pos.x << "," << r.pos.y << ","
                              << r.pos.z << ") n=(" << r.normal.x << ","
                              << r.normal.y << "," << r.normal.z << ") e1=("
                              << r.e1.x << "," << r.e1.y << "," << r.e1.z
                              << ") off=(" << r.offset.x << "," << r.offset.y
                              << ") nb=" << r.neighbors.size() << std::endl;
                }
            }
            std::cout << "[SurfaceMapping] built mode="
                      << surfaceMappingModeName(result.mode)
                      << " revision=" << result.revision
                      << " seeds=" << impl_->stats.activeSeeds
                      << " charts=" << impl_->stats.activeCharts
                      << " words=" << impl_->stats.dataWords
                      << " gridCells=" << impl_->stats.gridCells
                      << " time=" << result.buildMs << " ms";
            if (result.mode == SurfaceMappingMode::SdfSurfaceFollowing) {
                std::cout << " seedCell=" << impl_->meta.seedGridCellSize
                          << " seedGrid=" << impl_->meta.seedGridDim.y << "x"
                          << impl_->meta.seedGridDim.z << "x"
                          << impl_->meta.seedGridDim.w
                          << " gridMin=(" << impl_->meta.seedGridMin.x << ","
                          << impl_->meta.seedGridMin.y << ","
                          << impl_->meta.seedGridMin.z << ")";
            } else {
                std::cout << " chartCell=" << impl_->meta.chartGridCellSize
                          << " chartGrid=" << impl_->meta.chartGridDim.y << "x"
                          << impl_->meta.chartGridDim.z << "x"
                          << impl_->meta.chartGridDim.w
                          << " gridMin=(" << impl_->meta.chartGridMin.x << ","
                          << impl_->meta.chartGridMin.y << ","
                          << impl_->meta.chartGridMin.z << ")";
            }
            std::cout << std::endl;
            impl_->updateStatsFromCaches();
        } else {
            ++impl_->stats.discards;
            if (impl_->activeRequestValid &&
                impl_->modeRequested(impl_->activeRequest.mode) &&
                impl_->activeRequest.revision == impl_->currentRevision) {
                impl_->mergePending(
                    impl_->pendingFor(impl_->activeRequest.mode),
                    impl_->activeRequest.fullRebuild,
                    impl_->activeRequest.hasDirty,
                    impl_->activeRequest.dirtyMin,
                    impl_->activeRequest.dirtyMax);
            }
            impl_->updateStatsFromCaches();
        }
        impl_->activeRequestValid = false;
    }

    if (publishNeeded) {
        impl_->publishCombined();
        publishNeeded = false;
    }

    // Launch the next requested-mode build. One worker runs at a time;
    // incremental builds are used only when the cached revision is the
    // incremental base and a scoped dirty box exists.
    if (!impl_->future.valid() && impl_->currentRevision != 0) {
        const MappingBuildSettings bs = snapshotSettings(s, cameraPos);
        const uint64_t bsHash = hashMappingBuildSettings(bs);
        const auto tryLaunch = [&](SurfaceMappingMode mode) -> bool {
            if (!impl_->modeRequested(mode)) return false;
            if (impl_->future.valid()) return false;
            const bool seedMode =
                mode == SurfaceMappingMode::SdfSurfaceFollowing;
            const uint64_t cacheRev =
                seedMode ? impl_->seedCache.revision
                         : impl_->chartCache.revision;
            const uint64_t cachedHash =
                seedMode ? impl_->seedSettingsHash
                         : impl_->chartSettingsHash;
            Impl::ModePending& pending = impl_->pendingFor(mode);
            const bool cacheCurrent = cacheRev == impl_->currentRevision;
            const bool settingsChanged =
                cacheCurrent && cachedHash != bsHash;
            const bool needs = !cacheCurrent || pending.full ||
                               pending.hasDirty || settingsChanged;
            if (!needs) return false;
            const bool incremental = cacheCurrent && pending.hasDirty &&
                                     !pending.full && !settingsChanged;
            const bool full = !incremental;
            const bool hasDirty = incremental;
            const glm::vec3 dmin = pending.dirtyMin;
            const glm::vec3 dmax = pending.dirtyMax;
            BuildRequest req = impl_->makeRequest(
                impl_->currentRevision, mode, bs, full, hasDirty, dmin, dmax);
            pending.full = false;
            pending.hasDirty = false;
            impl_->launch(req);
            return true;
        };
        // Prefer the global default mode when requested, then SDF before the
        // costlier spline chart build.
        bool launched = false;
        if (impl_->activeMode != SurfaceMappingMode::Triplanar)
            launched = tryLaunch(impl_->activeMode);
        if (!launched && impl_->activeMode !=
                             SurfaceMappingMode::SdfSurfaceFollowing)
            launched = tryLaunch(SurfaceMappingMode::SdfSurfaceFollowing);
        if (!launched && impl_->activeMode !=
                             SurfaceMappingMode::SmoothedGeodesicSplines)
            launched = tryLaunch(SurfaceMappingMode::SmoothedGeodesicSplines);
        (void)launched;
    }

    impl_->readGpuStats();
    impl_->updateStatsFromCaches();
}

void SurfaceMappingManager::applyToUniformObject(UniformObject& ubo) const {
    const Settings* s = impl_->settings;
    const SurfaceMappingMode mode = s ? s->surfaceMappingMode
                                      : SurfaceMappingMode::Triplanar;
    const uint32_t seeds = impl_->meta.seedCount;
    const uint32_t charts = impl_->meta.chartCount;
    ubo.mappingFlags = glm::uvec4(static_cast<uint32_t>(mode),
                                  impl_->statsEnabled ? 1u : 0u, seeds, charts);
    if (seeds > 0) {
        ubo.mappingSeedGridMin =
            glm::vec4(impl_->meta.seedGridMin, impl_->meta.seedGridCellSize);
        ubo.mappingSeedGridDim = impl_->meta.seedGridDim;
        const MappingBuildSettings seedBs =
            s ? snapshotSettings(*s, impl_->lastCamera) : MappingBuildSettings{};
        ubo.mappingSeedMeta = glm::uvec4(impl_->meta.seedDataWordOffset,
                                         impl_->meta.maxConnections,
                                         static_cast<uint32_t>(seedBs.seedSteps),
                                         seedBs.seedCurvatureAware ? 1u : 0u);
    } else {
        ubo.mappingSeedGridMin = glm::vec4(0.0f);
        ubo.mappingSeedGridDim = glm::uvec4(0u);
        ubo.mappingSeedMeta = glm::uvec4(0u);
    }
    if (charts > 0) {
        ubo.mappingChartGridMin =
            glm::vec4(impl_->meta.chartGridMin, impl_->meta.chartGridCellSize);
        ubo.mappingChartGridDim = impl_->meta.chartGridDim;
        ubo.mappingChartMeta = glm::uvec4(impl_->meta.chartHeaderWordOffset,
                                          0u, 0u, 0u);
    } else {
        ubo.mappingChartGridMin = glm::vec4(0.0f);
        ubo.mappingChartGridDim = glm::uvec4(0u);
        ubo.mappingChartMeta = glm::uvec4(0u);
    }
    const MappingBuildSettings bs =
        s ? snapshotSettings(*s, impl_->lastCamera) : MappingBuildSettings{};
    const float invTol =
        std::max(0.01f, bs.chart.radialStep * 0.02f);
    ubo.mappingParams = glm::vec4(bs.seedBlendWidth, bs.chartOverlapBlend,
                                  6.0f, invTol);
}

bool SurfaceMappingManager::buffersDirty() const { return impl_->buffersDirty; }
void SurfaceMappingManager::clearBuffersDirty() { impl_->buffersDirty = false; }
const Buffer& SurfaceMappingManager::dataBuffer() const {
    return impl_->dataBuffer;
}
const Buffer& SurfaceMappingManager::gridBuffer() const {
    return impl_->gridBuffer;
}
const Buffer& SurfaceMappingManager::statsBuffer() const {
    return impl_->statsBuffer;
}
VkDeviceSize SurfaceMappingManager::dataBufferSize() const {
    return impl_->dataUploadedSize;
}
VkDeviceSize SurfaceMappingManager::gridBufferSize() const {
    return impl_->gridUploadedSize;
}
VkDeviceSize SurfaceMappingManager::statsBufferSize() const {
    return impl_->statsCapacity;
}
bool SurfaceMappingManager::readyForCapture() const {
    if (impl_->requestedModeMask == 0u) return true;
    return impl_->stats.ready && !impl_->future.valid();
}
const SurfaceMappingManager::Stats& SurfaceMappingManager::stats() const {
    return impl_->stats;
}
SurfaceMappingMode SurfaceMappingManager::mode() const {
    return impl_->activeMode;
}
void SurfaceMappingManager::logStats(const char* tag) const {
    impl_->readGpuStats();
    const Stats& s = impl_->stats;
    std::cout << "[SurfaceMapping] stats tag=" << (tag ? tag : "")
              << " mode=" << surfaceMappingModeName(s.mode)
              << " requestedModes=" << s.requestedModes
              << " revision=" << s.revision
              << " ready=" << (s.ready ? 1 : 0)
              << " building=" << (s.building ? 1 : 0)
              << " seeds=" << s.activeSeeds
              << " validSeeds=" << s.validSeeds
              << " invalidSeeds=" << s.invalidSeeds
              << " edges=" << s.seedEdges
              << " charts=" << s.activeCharts
              << " validCharts=" << s.validCharts
              << " invalidCharts=" << s.invalidCharts
              << " acceptedSeeds=" << s.acceptedSeeds
              << " rejectedSeeds=" << s.rejectedSeeds
              << " acceptedCharts=" << s.acceptedCharts
              << " rejectedCharts=" << s.rejectedCharts
              << " builds=" << s.buildCount
              << " fullBuilds=" << s.fullBuilds
              << " incrementalBuilds=" << s.incrementalBuilds
              << " lastIncremental=" << (s.lastBuildIncremental ? 1 : 0)
              << " discards=" << s.discards
              << " cpuSdfEvals=" << s.cpuSdfEvals
              << " genMs=" << s.lastGenerationMs
              << " avgGenMs=" << s.averageGenerationMs
              << " dataBytes=" << s.dataBytes
              << " gridBytes=" << s.gridBytes
              << " dataWords=" << s.dataWords
              << " gridCells=" << s.gridCells
              << " gpuSdfEvals=" << s.gpuSdfEvals
              << " gpuWalkSteps=" << s.gpuWalkSteps
              << " gpuSeedCandidates=" << s.gpuSeedCandidates
              << " gpuWalkFailures=" << s.gpuWalkFailures
              << " gpuChartEvals=" << s.gpuChartEvals
              << " gpuInverseIters=" << s.gpuInverseIterations
              << " gpuInverseValid=" << s.gpuInverseValid
              << " gpuValidHits=" << s.gpuValidHits
              << " gpuInvalidHits=" << s.gpuInvalidHits
              << " gpuFallbackHits=" << s.gpuFallbackHits
              << " gpuOverlapCandidates=" << s.gpuOverlapCandidates
              << " gpuChartRejects=" << s.gpuChartRejects
              << " gpuTextureFetches=" << s.gpuTextureFetches
              << " gpuWalkStarted=" << s.gpuWalkStarted
              << " gpuWalkInitFails=" << s.gpuWalkInitFails
              << " gpuWalkStepSdfFails=" << s.gpuWalkStepSdfFails
              << " gpuWalkNonfiniteFails=" << s.gpuWalkNonfiniteFails
              << " gpuWalkSharpFails=" << s.gpuWalkSharpFails
              << " gpuWalkMaxWalkFails=" << s.gpuWalkMaxWalkFails
              << " gpuWalkConvergeFails=" << s.gpuWalkConvergeFails
              << std::endl;
}
