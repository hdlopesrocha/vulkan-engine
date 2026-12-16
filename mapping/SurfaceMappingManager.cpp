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
    SurfaceMappingMode publishedMetaMode = SurfaceMappingMode::Triplanar;
    uint64_t currentRevision = 0;
    SurfaceMappingSdf sdfSnapshot;
    bool hasSceneSnapshot = false;
    glm::vec3 lastCamera{0.0f};

    SeedCacheData seedCache;
    ChartCacheData chartCache;
    uint64_t seedSettingsHash = 0;
    uint64_t chartSettingsHash = 0;
    GpuMappingTable meta;

    bool dirtyAccumFull = true;
    bool dirtyAccumHas = false;
    glm::vec3 dirtyAccumMin{0.0f};
    glm::vec3 dirtyAccumMax{0.0f};

    std::future<BuildResult> future;
    uint64_t generation = 0;
    BuildRequest activeRequest;
    bool activeRequestValid = false;

    Stats stats;
    double generationSumMs = 0.0;
    uint64_t generationCount = 0;

    void markDescriptorDirty() { buffersDirty = true; }

    void updateStatsFromCaches() {
        stats.mode = activeMode;
        stats.revision = currentRevision;
        stats.building = future.valid();
        if (activeMode == SurfaceMappingMode::Triplanar) {
            stats.ready = true;
            stats.cacheValid = true;
            stats.activeSeeds = stats.validSeeds = stats.invalidSeeds = 0;
            stats.acceptedSeeds = stats.rejectedSeeds = 0;
            stats.activeCharts = stats.validCharts = stats.invalidCharts = 0;
            stats.acceptedCharts = stats.rejectedCharts = 0;
            stats.seedEdges = 0;
            return;
        }
        if (activeMode == SurfaceMappingMode::SdfSurfaceFollowing) {
            stats.activeSeeds = static_cast<uint32_t>(seedCache.records.size());
            uint32_t valid = 0;
            for (const auto& r : seedCache.records)
                if (r.second.valid) ++valid;
            stats.validSeeds = valid;
            stats.invalidSeeds = stats.activeSeeds - valid;
            stats.seedEdges = static_cast<uint32_t>(seedCache.edges.size());
            stats.acceptedSeeds =
                static_cast<uint32_t>(seedCache.acceptedCandidates);
            stats.rejectedSeeds =
                static_cast<uint32_t>(seedCache.rejectedCandidates);
            stats.activeCharts = stats.validCharts = stats.invalidCharts = 0;
            stats.acceptedCharts = stats.rejectedCharts = 0;
            stats.cacheValid = seedCache.revision == currentRevision &&
                               currentRevision != 0;
        } else {
            stats.activeCharts = static_cast<uint32_t>(chartCache.records.size());
            uint32_t valid = 0;
            for (const auto& r : chartCache.records)
                if (r.second.valid) ++valid;
            stats.validCharts = valid;
            stats.invalidCharts = stats.activeCharts - valid;
            stats.activeSeeds = stats.validSeeds = stats.invalidSeeds = 0;
            stats.acceptedSeeds = stats.rejectedSeeds = 0;
            stats.seedEdges = 0;
            stats.acceptedCharts =
                static_cast<uint32_t>(chartCache.acceptedCandidates);
            stats.rejectedCharts =
                static_cast<uint32_t>(chartCache.rejectedCandidates);
            stats.cacheValid = chartCache.revision == currentRevision &&
                               currentRevision != 0;
        }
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
        const bool seedMode = activeMode == SurfaceMappingMode::SdfSurfaceFollowing;
        const bool chartMode =
            activeMode == SurfaceMappingMode::SmoothedGeodesicSplines;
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
        if (!seedMode && !chartMode) {
            meta.seedCount = 0;
            meta.chartCount = 0;
            meta.maxConnections = 0;
        }
        (void)seedMode;
        (void)chartMode;
        markDescriptorDirty();
        updateStatsFromCaches();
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

    void publishActiveIfCached() {
        if (activeMode == SurfaceMappingMode::Triplanar) {
            GpuMappingTable empty;
            uploadMapping(empty);
            publishedMetaMode = activeMode;
            return;
        }
        if (activeMode == SurfaceMappingMode::SdfSurfaceFollowing) {
            if (seedCache.revision != currentRevision || currentRevision == 0)
                return;
            GpuMappingTable table;
            packSeedMapping(seedCache,
                            snapshotSettings(*settings, lastCamera), table);
            uploadMapping(table);
            publishedMetaMode = activeMode;
            return;
        }
        if (chartCache.revision != currentRevision || currentRevision == 0) return;
        GpuMappingTable table;
        packChartMapping(chartCache, snapshotSettings(*settings, lastCamera),
                         table);
        uploadMapping(table);
        publishedMetaMode = activeMode;
    }

    void mergeDirtyAccum(bool full, bool hasDirty, const glm::vec3& mn,
                         const glm::vec3& mx) {
        if (full) {
            dirtyAccumFull = true;
            dirtyAccumHas = false;
            return;
        }
        if (!hasDirty) return;
        if (!dirtyAccumHas) {
            dirtyAccumHas = true;
            dirtyAccumMin = mn;
            dirtyAccumMax = mx;
        } else {
            dirtyAccumMin = glm::min(dirtyAccumMin, mn);
            dirtyAccumMax = glm::max(dirtyAccumMax, mx);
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
    GpuMappingTable empty;
    impl_->uploadMapping(empty);
    impl_->activeMode = settings->surfaceMappingMode;
    impl_->stats.mode = impl_->activeMode;
    impl_->stats.building = false;
    impl_->stats.ready = impl_->activeMode == SurfaceMappingMode::Triplanar;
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

void SurfaceMappingManager::notifySceneRevision(
    uint64_t revision, bool fullRebuild, bool hasDirty, const glm::vec3& dirtyMin,
    const glm::vec3& dirtyMax,
    const std::vector<std::shared_ptr<Octree>>& solidOctrees) {
    const uint64_t prevRevision = impl_->currentRevision;
    impl_->currentRevision = revision;
    impl_->sdfSnapshot.clear();
    for (const auto& tree : solidOctrees) impl_->sdfSnapshot.addOctree(tree);
    impl_->hasSceneSnapshot = !impl_->sdfSnapshot.empty();
    if (impl_->settings)
        impl_->activeMode = impl_->settings->surfaceMappingMode;
    if (impl_->activeMode == SurfaceMappingMode::Triplanar) {
        impl_->stats.ready = true;
        return;
    }
    uint64_t cacheRev = 0;
    if (impl_->activeMode == SurfaceMappingMode::SdfSurfaceFollowing)
        cacheRev = impl_->seedCache.revision;
    else
        cacheRev = impl_->chartCache.revision;
    const bool cacheMatchesPrev = prevRevision != 0 && cacheRev == prevRevision;
    if (fullRebuild || !hasDirty || !cacheMatchesPrev) {
        impl_->dirtyAccumFull = true;
        impl_->dirtyAccumHas = false;
    } else if (!impl_->dirtyAccumFull) {
        impl_->mergeDirtyAccum(false, true, dirtyMin, dirtyMax);
    }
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

    const auto cacheRevisionFor = [&](SurfaceMappingMode m) -> uint64_t {
        if (m == SurfaceMappingMode::SdfSurfaceFollowing)
            return impl_->seedCache.revision;
        if (m == SurfaceMappingMode::SmoothedGeodesicSplines)
            return impl_->chartCache.revision;
        return 0;
    };

    const SurfaceMappingMode requested = s.surfaceMappingMode;
    if (requested != impl_->activeMode) {
        impl_->activeMode = requested;
        impl_->meta.seedCount = 0;
        impl_->meta.chartCount = 0;
        impl_->publishedMetaMode = SurfaceMappingMode::Triplanar;
        impl_->stats.mode = requested;
        if (requested == SurfaceMappingMode::Triplanar) {
            impl_->stats.ready = true;
        } else if (cacheRevisionFor(requested) != impl_->currentRevision ||
                   impl_->currentRevision == 0 || impl_->dirtyAccumHas ||
                   impl_->dirtyAccumFull) {
            // The target cache is stale or has pending edits: fall back to
            // Triplanar while the background worker rebuilds it.
            impl_->dirtyAccumFull = true;
            impl_->dirtyAccumHas = false;
        } else {
            impl_->publishActiveIfCached();
        }
        impl_->updateStatsFromCaches();
    }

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
            impl_->stats.building = false;
            impl_->stats.ready = true;
            impl_->updateStatsFromCaches();
            return;
        } catch (...) {
            std::cerr << "[SurfaceMapping] build worker failed (unknown)"
                      << std::endl;
            impl_->future = std::future<BuildResult>();
            impl_->stats.building = false;
            impl_->stats.ready = true;
            impl_->updateStatsFromCaches();
            return;
        }
        impl_->future = std::future<BuildResult>();
        const bool accepted =
            result.ok && result.generation == impl_->generation &&
            result.revision == impl_->currentRevision &&
            result.mode == impl_->activeMode &&
            result.mode != SurfaceMappingMode::Triplanar;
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
                GpuMappingTable table;
                packSeedMapping(impl_->seedCache,
                                snapshotSettings(s, cameraPos), table);
                impl_->uploadMapping(table);
            } else {
                impl_->chartCache = std::move(result.charts);
                impl_->chartCache.revision = impl_->currentRevision;
                impl_->chartSettingsHash = result.settingsHash;
                GpuMappingTable table;
                packChartMapping(impl_->chartCache,
                                 snapshotSettings(s, cameraPos), table);
                impl_->uploadMapping(table);
            }
            impl_->publishedMetaMode = result.mode;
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
                impl_->activeRequest.mode == impl_->activeMode) {
                impl_->mergeDirtyAccum(impl_->activeRequest.fullRebuild,
                                       impl_->activeRequest.hasDirty,
                                       impl_->activeRequest.dirtyMin,
                                       impl_->activeRequest.dirtyMax);
            }
            impl_->updateStatsFromCaches();
        }
        impl_->activeRequestValid = false;
    }

    // Launch the pending build for the active mode (incremental when the
    // cached revision is the incremental base and a scoped dirty box exists).
    if (!impl_->future.valid() &&
        impl_->activeMode != SurfaceMappingMode::Triplanar &&
        impl_->hasSceneSnapshot && impl_->currentRevision != 0) {
        const uint64_t cacheRev = cacheRevisionFor(impl_->activeMode);
        const bool hasCache = cacheRev != 0;
        const bool cacheCurrent = cacheRev == impl_->currentRevision;
        const MappingBuildSettings bs = snapshotSettings(s, cameraPos);
        const uint64_t bsHash = hashMappingBuildSettings(bs);
        const uint64_t cachedHash =
            impl_->activeMode == SurfaceMappingMode::SdfSurfaceFollowing
                ? impl_->seedSettingsHash
                : impl_->chartSettingsHash;
        const bool settingsCurrent = cacheCurrent && cachedHash == bsHash;
        const bool settingsChanged = cacheCurrent && cachedHash != bsHash;
        const bool needsFullForSettings = hasCache && cachedHash != bsHash;
        const bool pending = impl_->dirtyAccumFull || impl_->dirtyAccumHas ||
                             settingsChanged;
        if ((!cacheCurrent || pending) && (cacheCurrent || hasCache || pending)) {
            bool full = impl_->dirtyAccumFull || !hasCache ||
                        !impl_->dirtyAccumHas || settingsChanged ||
                        needsFullForSettings;
            if (cacheCurrent && impl_->dirtyAccumHas &&
                !impl_->dirtyAccumFull && !settingsChanged)
                full = false;
            BuildRequest req = impl_->makeRequest(
                impl_->currentRevision, impl_->activeMode, bs, full,
                !full && impl_->dirtyAccumHas, impl_->dirtyAccumMin,
                impl_->dirtyAccumMax);
            impl_->dirtyAccumFull = false;
            impl_->dirtyAccumHas = false;
            impl_->launch(req);
        } else if (cacheCurrent && settingsCurrent &&
                   impl_->publishedMetaMode != impl_->activeMode) {
            impl_->publishActiveIfCached();
        }
    }

    impl_->readGpuStats();
    impl_->updateStatsFromCaches();
}

void SurfaceMappingManager::applyToUniformObject(UniformObject& ubo) const {
    const Settings* s = impl_->settings;
    const SurfaceMappingMode mode = s ? s->surfaceMappingMode
                                      : SurfaceMappingMode::Triplanar;
    const bool publishedMatch = impl_->publishedMetaMode == mode &&
                                mode != SurfaceMappingMode::Triplanar;
    const uint32_t seeds =
        publishedMatch && mode == SurfaceMappingMode::SdfSurfaceFollowing
            ? impl_->meta.seedCount
            : 0u;
    const uint32_t charts =
        publishedMatch && mode == SurfaceMappingMode::SmoothedGeodesicSplines
            ? impl_->meta.chartCount
            : 0u;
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
        ubo.mappingChartMeta = glm::uvec4(impl_->meta.chartDataWordOffset, 0u, 0u,
                                          0u);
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
    if (impl_->activeMode == SurfaceMappingMode::Triplanar) return true;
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
