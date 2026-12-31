#include "src/app/controllers/SurfaceWaterController.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>

#include "src/app/controllers/GpuProfiler.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/passes/octree/OctreeRaymarchRenderer.hpp"
#include "src/render/scene/world/World.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/world/weather/PrecipitationSettings.hpp"
#include "src/world/weather/SurfaceWaterSettings.hpp"
#include "src/world/weather/CloudDynamicsSettings.hpp"

namespace app {
namespace {

int32_t floorToInt(float v) {
    return static_cast<int32_t>(std::floor(v));
}

int32_t positiveMod(int32_t a, int32_t m) {
    if (m <= 0) return 0;
    int32_t r = a % m;
    return r < 0 ? r + m : r;
}

} // namespace

SurfaceWaterController::SurfaceWaterController() = default;
SurfaceWaterController::~SurfaceWaterController() = default;

void SurfaceWaterController::shutdown(VulkanApp* app) {
    if (app) (void)app->deviceWaitIdle();
    if (boundRenderer_) boundRenderer_->setSurfaceWaterBuffers(VK_NULL_HANDLE);
    boundRenderer_ = nullptr;
    if (sim_) {
        sim_->destroy(app);
        sim_.reset();
    }
    initialized_ = false;
    shutdownDone_ = true;
    slots_.clear();
    tiles_.clear();
    hasPending_ = false;
    boundLayer_ = nullptr;
    boundOctree_ = nullptr;
    boundBufferRevision_ = 0;
    lastMinTileX_ = INT32_MIN;
    lastMinTileZ_ = INT32_MIN;
    tilesAllocated_ = false;
    regionBuilt_ = false;
}

void SurfaceWaterController::resetSlots(uint32_t flags) {
    for (SlotState& s : slots_) {
        s.generation = ++generationCounter_;
        s.coordX = INT32_MIN;
        s.coordY = INT32_MIN;
    }
    for (SurfaceWaterTile& t : tiles_) {
        t.coordX = INT32_MIN;
        t.coordY = INT32_MIN;
        t.generation = 0;
        t.flags = flags;
    }
    tilesAllocated_ = false;
    groundBakePending_ = true;
    (void)flags;
}

bool SurfaceWaterController::rebuildRegion(World* world, uint32_t poolTilesX,
                                           uint32_t poolTilesZ, uint32_t tileCells,
                                           float cellSize, int32_t minTileX,
                                           int32_t minTileZ) {
    if (world == nullptr || sim_ == nullptr) return false;
    Scene& scene = world->scene();
    Layer* layer = scene.findLayer(LAYER_OPAQUE);
    if (layer == nullptr) {
        regionBuilt_ = false;
        return false;
    }
    boundLayer_ = layer;
    boundOctree_ = layer->octree();
    const float tileWorld = cellSize * static_cast<float>(tileCells);
    const float windowW = tileWorld * static_cast<float>(poolTilesX);
    const float windowD = tileWorld * static_cast<float>(poolTilesZ);
    const float originX = static_cast<float>(minTileX) * tileWorld;
    const float originZ = static_cast<float>(minTileZ) * tileWorld;

    glm::vec3 rootMin = scene.lodRootMin(*layer);
    const float rootSize = scene.lodRootSize(*layer);
    if (!(rootSize > 0.0f)) {
        rootMin = glm::vec3(originX, -100.0f, originZ);
    }
    const float rootYMin = rootMin.y;
    const float rootYMax = rootMin.y + std::max(rootSize, 1.0f);
    const float margin = tileWorld;
    glm::vec3 regionMin(originX - margin, rootYMin - 1.0f, originZ - margin);
    glm::vec3 regionMax(originX + windowW + margin, rootYMax + 1.0f,
                        originZ + windowD + margin);
    regionMinY_ = regionMin.y;
    regionMaxY_ = regionMax.y;

    std::vector<OctreeGpuNode> nodes;
    bool ok = scene.buildSdfRegionTable(*layer, regionMin, regionMax, nodes,
                                        SurfaceWaterSim::kMaxRegionNodes);
    if (!ok || nodes.empty()) {
        // Retry with a tighter horizontal margin before falling back to an
        // empty table (ground pass falls back to y = 0, rain misses SDF).
        regionMin = glm::vec3(originX, rootYMin - 1.0f, originZ);
        regionMax = glm::vec3(originX + windowW, rootYMax + 1.0f,
                              originZ + windowD);
        regionMinY_ = regionMin.y;
        regionMaxY_ = regionMax.y;
        nodes.clear();
        ok = scene.buildSdfRegionTable(*layer, regionMin, regionMax, nodes,
                                       SurfaceWaterSim::kMaxRegionNodes);
    }
    if (ok && !nodes.empty()) {
        sim_->uploadRegion(nodes);
        regionBuilt_ = true;
        std::cout << "[SurfaceWater] region table rebuilt: " << nodes.size()
                  << " nodes, window " << windowW << " x " << windowD
                  << " m, cells " << poolTilesX * poolTilesZ * tileCells * tileCells
                  << std::endl;
    } else {
        std::vector<OctreeGpuNode> empty;
        sim_->uploadRegion(empty);
        regionBuilt_ = false;
        std::cerr << "[SurfaceWater] SDF region table unavailable; ground "
                     "sampling falls back to y=0 for this window" << std::endl;
    }
    return regionBuilt_;
}

void SurfaceWaterController::prepare(
    VulkanApp* app, World* world, OctreeRaymarchRenderer* octree,
    const glm::vec3& cameraPos, float dtSeconds, double sceneTime,
    const weather::SurfaceWaterSettings& settings,
    const weather::PrecipitationSettings& precip, VkBuffer windBuffer,
    bool simulate, GpuProfiler* profiler, uint32_t frameIndex,
                 const CloudDynamicsSettings* dynamics) {
    hasPending_ = false;
    lastEnabled_ = false;
    if (app == nullptr) return;

    const bool enabled = settings.enabled && precip.enabled;
    // Always keep uniform gates consistent even while disabled.
    const float cellSize = std::clamp(settings.cellSize, 0.5f, 4.0f);
    const uint32_t poolX = static_cast<uint32_t>(std::clamp(settings.poolTilesX, 1, 48));
    const uint32_t poolZ = static_cast<uint32_t>(std::clamp(settings.poolTilesZ, 1, 48));
    const uint32_t tileCells = static_cast<uint32_t>(std::clamp(settings.tileCells, 8, 32));
    if (!enabled) {
        // Dry/disabled scene: publish a disabled shade gate without allocating
        // or rebuilding the sparse tile window and SDF region table. This also
        // prevents per-frame sparse-water work in offline renders whose scenes
        // author no precipitation or surface-water effects.
        skyGrid_ = glm::vec4(0.0f, 0.0f, cellSize, 1.0f / cellSize);
        skyLayout_ = glm::vec4(static_cast<float>(poolX),
                               static_cast<float>(poolZ),
                               static_cast<float>(tileCells), 0.0f);
        skyVisual_ = glm::vec4(settings.puddleThreshold,
                               settings.puddleSensitivity,
                               settings.rippleIntensity,
                               settings.wetnessResponse);
        skyWeather_ = glm::vec4(settings.accumulationRate,
                                settings.evaporationRate,
                                settings.retention, settings.runoff);
        pending_ = SurfaceWaterSim::FrameConfig{};
        pending_.enabled = false;
        hasPending_ = false;
        lastEnabled_ = false;
        return;
    }

    if (!initialized_ || !sim_) {
        sim_ = std::make_unique<SurfaceWaterSim>();
        sim_->init(app);
        initialized_ = true;
    }
    const bool shapeChanged =
        poolX != poolTilesX_ || poolZ != poolTilesZ_ || tileCells != tileCells_;
    if (shapeChanged && sim_->ready() && boundRenderer_) {
        // Unbind the octree shading descriptors before the SSBOs are recreated.
        (void)app->deviceWaitIdle();
        boundRenderer_->setSurfaceWaterBuffers(VK_NULL_HANDLE);
    }
    if (octree) boundRenderer_ = octree;
    const bool reconfigured = sim_->configure(poolX, poolZ, tileCells);
    if (reconfigured || shapeChanged) {
        poolTilesX_ = poolX;
        poolTilesZ_ = poolZ;
        tileCells_ = tileCells;
        slots_.assign(static_cast<size_t>(poolX) * poolZ, SlotState{});
        tiles_.assign(static_cast<size_t>(poolX) * poolZ, SurfaceWaterTile{});
        tilesAllocated_ = false;
        tilesDirtyPending_ = true;
        lastCellSize_ = -1.0f;
        lastMinTileX_ = INT32_MIN;
        lastMinTileZ_ = INT32_MIN;
        terrainDirty_ = true;
        bufferRevision_++;
    }

    // Cell-size change moves every column in world space: clear & rebake.
    if (std::abs(cellSize - lastCellSize_) > 1.0e-4f) {
        lastCellSize_ = cellSize;
        cellSize_ = cellSize;
        resetRequested_ = true;
        terrainDirty_ = true;
    }

    const float tileWorld = cellSize * static_cast<float>(tileCells);
    const int32_t camTileX = floorToInt(cameraPos.x / tileWorld);
    const int32_t camTileZ = floorToInt(cameraPos.z / tileWorld);
    const int32_t minTileX = camTileX - static_cast<int32_t>(poolX / 2u);
    const int32_t minTileZ = camTileZ - static_cast<int32_t>(poolZ / 2u);

    // Layer/octree change (scene switch or reload): full reset + rebuild.
    if (world != nullptr) {
        Scene& scene = world->scene();
        Layer* layer = scene.findLayer(LAYER_OPAQUE);
        const void* octreePtr = layer ? static_cast<const void*>(layer->octree()) : nullptr;
        if (layer != boundLayer_ || octreePtr != boundOctree_) {
            terrainDirty_ = true;
            resetRequested_ = true;
            boundLayer_ = layer;
            boundOctree_ = octreePtr;
        }
    }

    if (resetRequested_) {
        resetRequested_ = false;
        for (SlotState& s : slots_) {
            s.coordX = INT32_MIN;
            s.coordY = INT32_MIN;
            s.generation = 0;
        }
        for (SurfaceWaterTile& t : tiles_) {
            t.coordX = INT32_MIN;
            t.coordY = INT32_MIN;
            t.generation = 0;
            t.flags = 0;
        }
        tilesAllocated_ = false;
        groundBakePending_ = true;
        tilesDirtyPending_ = true;
        terrainDirty_ = true;
    }

    const bool windowChanged = (minTileX != lastMinTileX_ || minTileZ != lastMinTileZ_);
    bool tilesDirty = false;
    if (windowChanged || !tilesAllocated_) {
        lastMinTileX_ = minTileX;
        lastMinTileZ_ = minTileZ;
        for (uint32_t s = 0; s < tiles_.size(); ++s) {
            const int32_t sx = static_cast<int32_t>(s % poolX);
            const int32_t sy = static_cast<int32_t>(s / poolX);
            const int32_t dx = positiveMod(sx - minTileX, static_cast<int32_t>(poolX));
            const int32_t dy = positiveMod(sy - minTileZ, static_cast<int32_t>(poolZ));
            const int32_t tcX = minTileX + dx;
            const int32_t tcY = minTileZ + dy;
            SlotState& st = slots_[s];
            // A newly entered world tile gets a fresh generation -> the ground
            // pass initialises it dry. Tiles that stay in the window keep
            // their existing slot, generation and dynamic water fields.
            if (!tilesAllocated_ || st.coordX != tcX || st.coordY != tcY ||
                st.generation == 0u) {
                st.coordX = tcX;
                st.coordY = tcY;
                st.generation = ++generationCounter_;
                tilesDirty = true;
                tilesDirtyPending_ = true;
                groundBakePending_ = true;
            }
            tiles_[s].coordX = st.coordX;
            tiles_[s].coordY = st.coordY;
            tiles_[s].generation = st.generation;
            tiles_[s].flags = 0;
        }
        tilesAllocated_ = true;
        terrainDirty_ = true; // new window needs an SDF table covering it
    }

    if (terrainDirty_) {
        ++terrainVersion_;
        if (tilesAllocated_ && windowChanged == false) {
            // Terrain edit resample: preserve dynamic fields on every tile by
            // bumping generation with the preserve flag. New tiles added in
            // the same window change keep flags = 0 (clear).
            for (uint32_t s = 0; s < tiles_.size(); ++s) {
                SlotState& st = slots_[s];
                st.generation = ++generationCounter_;
                tiles_[s].generation = st.generation;
                tiles_[s].flags = 1u;
            }
            tilesDirty = true;
            tilesDirtyPending_ = true;
        }
        groundBakePending_ = true;
        if (world != nullptr) {
            rebuildRegion(world, poolX, poolZ, tileCells, cellSize,
                          minTileX, minTileZ);
        }
        terrainDirty_ = false;
    }

    // Publish base buffers / descriptors to the octree shading set when they
    // were (re)allocated.
    if (octree != nullptr && boundBufferRevision_ != bufferRevision_) {
        (void)app->deviceWaitIdle();
        octree->setSurfaceWaterBuffers(sim_->mainBuffer());
        boundBufferRevision_ = bufferRevision_;
    }

    const float windowW = tileWorld * static_cast<float>(poolX);
    const float windowD = tileWorld * static_cast<float>(poolZ);
    const float originX = static_cast<float>(minTileX) * tileWorld;
    const float originZ = static_cast<float>(minTileZ) * tileWorld;

    const float dt = enabled ? std::clamp(dtSeconds, 0.0f, 0.1f) : 0.0f;
    simTime_ += static_cast<double>(dt);

    SurfaceWaterParams params{};
    params.grid = glm::vec4(originX, originZ, cellSize, 1.0f / cellSize);
    params.dims = glm::vec4(static_cast<float>(poolX), static_cast<float>(poolZ),
                            static_cast<float>(tileCells),
                            static_cast<float>(poolX * poolZ));
    params.weather = glm::vec4(
        enabled ? std::clamp(precip.rainIntensity, 0.0f, 4.0f) : 0.0f,
        std::clamp(precip.particleDensity, 0.0f, 1.5f),
        std::clamp(precip.rainVelocity, 0.5f, 30.0f),
        std::clamp(precip.windTurbulence, 0.0f, 1.5f));
    params.physics = glm::vec4(settings.retention, settings.runoff,
                               settings.flowResistance, settings.drainageRate);
    params.wetness = glm::vec4(settings.wetnessResponse, settings.wetnessDryingRate,
                               settings.wetnessCapacity, settings.puddleThreshold);
    params.visual = glm::vec4(settings.puddleSensitivity, settings.rippleIntensity,
                              settings.rippleDamping, settings.maxDepth);
    params.simTime = glm::vec4(static_cast<float>(sceneTime),
                               dt,
                               static_cast<float>(terrainVersion_), 0.0f);
    const float windRad = glm::radians(precip.windDirectionDeg);
    params.wind = glm::vec4(std::sin(windRad), std::cos(windRad),
                            std::clamp(precip.windStrength, 0.0f, 4.0f),
                            std::clamp(precip.dropSize, 0.2f, 4.0f));
    params.rates = glm::vec4(settings.accumulationRate, settings.evaporationRate,
                             settings.windExposure, enabled ? 1.0f : 0.0f);
    if (dynamics) {
        const bool evolutionOn = dynamics->enabled;
        params.precipA = glm::vec4(dynamics->time, dynamics->humidity,
                                   dynamics->cloudWater,
                                   evolutionOn ? 1.0f : 0.0f);
        params.precipB = glm::vec4(dynamics->frontDirX, dynamics->frontDirZ,
                                   dynamics->frontPositionKm,
                                   evolutionOn ? dynamics->frontStrength : 0.0f);
        params.precipC = glm::vec4(dynamics->stormIntensity,
                                   dynamics->stormCenterXKm,
                                   dynamics->stormCenterZKm,
                                   dynamics->stormRadiusKm);
    }
    // offsets.x/y are patched to raw uint words inside SurfaceWaterSim.
    params.offsets = glm::vec4(0.0f, 0.0f, regionMinY_, regionMaxY_);

    pending_ = SurfaceWaterSim::FrameConfig{};
    pending_.params = params;
    pending_.tiles = tiles_;
    pending_.tilesDirty = tilesDirtyPending_ || tilesDirty || windowChanged;
    pending_.groundBake = groundBakePending_;
    pending_.enabled = enabled;
    pending_.dt = simulate ? dt : 0.0f;
    pending_.windBuffer = windBuffer;
    if (profiler != nullptr) {
        timestampContext_.profiler = profiler;
        timestampContext_.frameIndex = frameIndex;
        pending_.timestamps.context = &timestampContext_;
        pending_.timestamps.markTop = [](void* ctx, VkCommandBuffer cmd, uint32_t slot) {
            auto* c = static_cast<TimestampContext*>(ctx);
            if (c && c->profiler) c->profiler->markTop(cmd, c->frameIndex, slot);
        };
        pending_.timestamps.markBottom = [](void* ctx, VkCommandBuffer cmd, uint32_t slot) {
            auto* c = static_cast<TimestampContext*>(ctx);
            if (c && c->profiler) c->profiler->markBottom(cmd, c->frameIndex, slot);
        };
    } else {
        pending_.timestamps = SurfaceWaterSim::TimestampRecorder{};
    }
    hasPending_ = true;
    if (enabled) {
        // Deferred until the controller is actually enabled/dispatched.
        tilesDirtyPending_ = false;
        groundBakePending_ = false;
    }
    lastEnabled_ = enabled;

    skyGrid_ = glm::vec4(originX, originZ, cellSize, 1.0f / cellSize);
    skyLayout_ = glm::vec4(static_cast<float>(poolX), static_cast<float>(poolZ),
                           static_cast<float>(tileCells), enabled ? 1.0f : 0.0f);
    skyVisual_ = glm::vec4(settings.puddleThreshold, settings.puddleSensitivity,
                           settings.rippleIntensity, settings.wetnessResponse);
    skyWeather_ = glm::vec4(settings.accumulationRate, settings.evaporationRate,
                            settings.retention, settings.runoff);
    (void)windowW;
    (void)windowD;
}

void SurfaceWaterController::cancelPending() {
    pending_ = SurfaceWaterSim::FrameConfig{};
    hasPending_ = false;
}

void SurfaceWaterController::record(VkCommandBuffer cmd) {
    if (!hasPending_ || !sim_ || !pending_.enabled || cmd == VK_NULL_HANDLE) return;
    if (!sim_->ready()) return;
    sim_->dispatch(cmd, pending_);
}

} // namespace app
