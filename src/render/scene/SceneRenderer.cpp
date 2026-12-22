#include "src/render/scene/SceneRenderer.hpp"
#include "src/core/types/BrushIndex.hpp"

#include "src/render/passes/foliage/FoliageRenderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/render/gpu/resources/MaterialMixManager.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/core/io/FileReader.hpp"
#include "src/core/math/geometry/Vertex.hpp"
#include "src/core/math/geometry/Geometry.hpp"
#include "src/geometry/octree/ThreadPool.hpp"
#include "src/geometry/octree/topology/OctreeTopologyTypes.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/render/scene/world/World.hpp"
#include "src/render/passes/solid/SolidRenderer.hpp"
#include "src/render/passes/video/VideoRenderer.hpp"
#include "src/render/passes/vegetation/VegetationRenderer.hpp"
#include "src/render/passes/water/WaterRenderer.hpp"
#include "src/render/passes/post/PostProcessRenderer.hpp"
#include "src/render/passes/post/PostProcessSurfaceResources.hpp"
#include "src/render/passes/volumetric/VolumetricSunlightRenderer.hpp"
#include "src/render/passes/matrix/MatrixSphereRenderer.hpp"
#include "src/render/passes/sky/SkyRenderer.hpp"
#include "src/render/passes/debug/DebugCubeRenderer.hpp"
#include "src/render/passes/debug/DebugSDFRenderer.hpp"
#include "src/render/passes/sdf/SdfRenderer.hpp"
#include "src/render/passes/wind/WindRenderer.hpp"
#include "src/render/passes/wind/WindRaymarchRenderer.hpp"
#include "src/render/passes/brush/BrushSdfRenderer.hpp"
#include "src/render/passes/octree/OctreeRaymarchRenderer.hpp"
#include "src/render/passes/tree/TreeImpostorRenderer.hpp"
#include "src/render/passes/indirect/IndirectRenderer.hpp"
#include "src/render/scene/LodMesh.hpp"
#include "src/render/scene/SceneLayerState.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/render/scene/SceneDescriptorLayout.hpp"
#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/world/weather/CloudSettings.hpp"


#include <stdexcept>
#include "src/world/scenes/LocalScene.hpp"
#include "src/render/passes/octree/OctreeTopologyCompute.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/render/gpu/includes/shader/locations.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/core/math/geometry/ContainmentType.hpp"
#include "src/core/types/BrushMode.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstring>
#include <chrono>
#include <cmath>
#include <cfloat>
#include <mutex>
#include <random>
#include <unordered_set>
#include <cstdlib>

namespace {
// Chunk geometry is GPU-only: LocalScene flattens the chunk's SDF
// neighborhood and OctreeTopologyCompute writes the Cartesian vertices +
// index stream straight into the renderer's packed pools. There is no CPU
// walker, no host-side vertex stream and no GPU->CPU vertex readback.

// Stable-slot pool capacities (pre-allocated GPU buffers, never reallocated).
//
// Every mesh-bearing octree node occupies one slot: each chunk (chunkLod 0)
// PLUS each of its ancestors up to the root (chunkLod 1..N). For a balanced
// octree the ancestor overhead over the chunk count is ~1/7 (~14%), but the
// pool must also absorb transient double-slotting: a rebuilt chunk holds its
// old slot until the new upload completes (deferred free), and editing a chunk
// re-dirties it together with all of its ancestors.
//
// Sizing is memory-bounded (target GPU: 4 GB integrated). Measured steady
// demand on the reference scene (full octree, works=658688):
//   solid  ~1084 nodes (1024 pool was too small -> "no free slot" dropped chunks;
//          raised to 1536 to fit the reference scene with headroom),
//   water  ~132 nodes (sparse).
// The budget is therefore REDISTRIBUTED: solid (the dense, dominant layer)
// gets generous headroom for future LoD depth / denser scenes, while water is
// sized to a few times its observed peak. Per-slot cost: the
// slot's budget splits into STATIC per-level rows — the level-0 (finest) row
// keeps the full budget and each coarser level gets 1/4 of the previous
// (IndirectRenderer::initSlots), so a slot costs ~1.33x its level-0 budget:
//   solid slot: 1.332 MB vertex + 341 KB index ≈ 1.67 MB
//   water slot: same ≈ 1.67 MB
//
// Measured post-trim peaks (full scene rebuild, DEBUG logs):
//   solid ~416 slots, water ~160 slots. The pools below hold
//   ~2.5x the observed peak while keeping the pre-allocated reservation under
//   1.6 GB — exceeding ~4 GB device-local caused radv to cancel the CS (device
//   lost) during the bulk chunk-upload burst on the 680M iGPU.
//   solid 1024 -> ~1.71 GB, water 192 -> ~320 MB
//   (down from the 7.6 GB the per-(chunk, level) slot pools
//   reserved — that 5x oversize pool was the device-lost root cause)
//
// NOTE: slotted mode pre-allocates these buffers to capacity and never grows
// them at runtime (that is the point of the design — no global rebuilds). If a
// pool fills, "no free slot" is logged (with active/capacity) — bump the
// relevant constant. DEBUG builds log "slot peak N / capacity" as usage climbs.
// True runtime growth would require reallocating the buffers, which the design
// deliberately avoids.
// Terrain (Solid + Water) is SDF-raymarched and owns no chunk VBO/IBO. The
// embedded solid IndirectRenderer survives only as the src/world/vegetation/debug cull
// stream, so its mesh pool is a one-entry sentinel rather than a terrain
// geometry budget. Video layers keep their own small pool.
constexpr uint32_t kMaxSolidChunkSlots = 1;

// Per-chunk (per-slot) geometry ceilings used to size the TOTAL packed pools
// (total = chunkCount * perChunk). Allocation is packed/variable-size, so a chunk
// only consumes what its mesh needs; this is the worst-case footprint ceiling.
// Smaller = less VRAM, but a chunk whose mesh exceeds the per-chunk ceiling can
// only fit if a large enough free span exists in the shared pool.
constexpr uint32_t kVertexBytesPerChunk = 1u << 19;  // 512 KB per chunk
constexpr uint32_t kIndexBytesPerChunk  = 1u << 17;  // 128 KB per chunk

} // namespace

void SceneRenderer::cleanup(VulkanApp* app) {
    // M7 (report 29): flush the final debug-walk window (no-op unless
    // VULKAN_SETUP_DIAG is set) before the renderers are torn down.
    logDebugWalkStats(true);
    // Tear down the async streaming engine FIRST, while the solid/water
    // IndirectRenderers (and their indirect/bounds buffers) are still alive:
    // UploadManager::destroy waits on in-flight transfers and fires each
    // pending onComplete, which publishes meta into those renderers.
    if (app) {
        streamer.destroy();
    }
    destroySSRSamplers(app);
    // Cleanup all sub-renderers to properly destroy GPU resources (app may be null)
    if (postProcessRenderer && app) {
        postProcessRenderer->cleanup(app);
    }
    if (volumetricSunlightRenderer && app) {
        volumetricSunlightRenderer->cleanup(app);
    }
    if (matrixSphereRenderer) {
        matrixSphereRenderer->cleanup(app);
    }
    if (waterRenderer && app) {
        waterRenderer->cleanup(app);
    }
    if (brushRenderer && app) {
        brushRenderer->cleanup(app);
    }
    if (octreeRaymarchRenderer && app) {
        octreeRaymarchRenderer->cleanup(app);
    }
    if (treeImpostorRenderer && app) {
        treeImpostorRenderer->cleanup(app);
    }
    if (foliageRenderer && app) {
        foliageRenderer->cleanup(app);
    }
    if (solidRenderer && app) {
        solidRenderer->cleanup(app);
    }
    if (videoRenderer && app) {
        videoRenderer->cleanup(app);
    }
    if (skyRenderer) {
        skyRenderer->cleanup(app);
    }
    if (vegetationRenderer) {
        vegetationRenderer->cleanup(app);
    }
    if (debugCubeRenderer) {
        debugCubeRenderer->cleanup(app);
    }
    if (boundingBoxRenderer) {
        boundingBoxRenderer->cleanup(app);
    }
    if (debugSDFRenderer) {
        debugSDFRenderer->cleanup(app);
    }
    if (sdfRenderer) {
        sdfRenderer->cleanup(app);
    }
    // Wind trails own persistent state/trail buffers (released here, while the
    // device is alive); the wind-field UBO itself belongs to VegetationRenderer.
    if (windRenderer) {
        windRenderer->cleanup(app);
    }
    if (windRaymarchRenderer) {
        windRaymarchRenderer->cleanup(app);
    }

    // Clear local CPU-side handles; Vulkan objects are destroyed via VulkanResourceManager
    for (auto &b : mainUniformBuffers) {
        if (b.buffer != VK_NULL_HANDLE) b = {};
    }
    mainUniformBuffers.clear();
    destroyDescriptorBuffers(app);
}

// Propagate the shared per-frame command state tracker to every renderer that
// records on the main thread.
void SceneRenderer::setCmdState(CommandBufferState* state) {
    if (solidRenderer) solidRenderer->setCmdState(state);
    if (skyRenderer) skyRenderer->setCmdState(state);
    if (vegetationRenderer) vegetationRenderer->setCmdState(state);
    if (postProcessRenderer) postProcessRenderer->setCmdState(state);
    if (volumetricSunlightRenderer) volumetricSunlightRenderer->setCmdState(state);
    if (debugCubeRenderer) debugCubeRenderer->setCmdState(state);
    if (boundingBoxRenderer) boundingBoxRenderer->setCmdState(state);
    if (debugSDFRenderer) debugSDFRenderer->setCmdState(state);
    if (sdfRenderer) sdfRenderer->setCmdState(state);
    if (waterRenderer) waterRenderer->setCmdState(state);
    if (videoRenderer) videoRenderer->setCmdState(state);
    if (brushRenderer) brushRenderer->setCmdState(state);
    if (octreeRaymarchRenderer) octreeRaymarchRenderer->setCmdState(state);
    if (treeImpostorRenderer) treeImpostorRenderer->setCmdState(state);
    if (foliageRenderer) foliageRenderer->setCmdState(state);
}

void SceneRenderer::stopGenPools() {
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    for (auto& st : layerStates_) {
        if (st && st->genPool) st->genPool->stop();
    }
}

void SceneRenderer::ensureLayerStates(size_t n) {
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    if (n < 2) n = 2; // keep the historic opaque/transparent slots alive
    while (layerStates_.size() < n)
        layerStates_.push_back(std::make_unique<SceneLayerState>());
}

std::unordered_map<NodeID, Model3DVersion>& SceneRenderer::layerChunks(Layer::Id layer) {
    ensureLayerStates(static_cast<size_t>(std::max<Layer::Id>(layer + 1, 2)));
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    return layerStates_[static_cast<size_t>(layer)]->chunks;
}

std::recursive_mutex& SceneRenderer::layerMutex(Layer::Id layer) {
    ensureLayerStates(static_cast<size_t>(std::max<Layer::Id>(layer + 1, 2)));
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    return *layerStates_[static_cast<size_t>(layer)]->mutex;
}

std::unordered_map<NodeID, PendingDeleteEntry>& SceneRenderer::layerPendingDeletes(Layer::Id layer) {
    ensureLayerStates(static_cast<size_t>(std::max<Layer::Id>(layer + 1, 2)));
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    return layerStates_[static_cast<size_t>(layer)]->pendingDeletes;
}

ThreadPool& SceneRenderer::layerGenPool(Layer::Id layer) {
    ensureLayerStates(static_cast<size_t>(std::max<Layer::Id>(layer + 1, 2)));
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    return *layerStates_[static_cast<size_t>(layer)]->genPool;
}

size_t SceneRenderer::getLayerModelCount(Layer::Id layer) const {
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    if (layer < 0 || static_cast<size_t>(layer) >= layerStates_.size() || !layerStates_[static_cast<size_t>(layer)])
        return 0;
    // Chunk maps are guarded by their own mutex; size() is only called from
    // the main thread / UI, matching the old solidChunks.size() usage.
    return layerStates_[static_cast<size_t>(layer)]->chunks.size();
}

LayerRendererType SceneRenderer::layerRendererType(Layer::Id layer) const {
    if (world_) {
        const Scene& scene = world_->activeScene();
        if (const Layer* l = scene.findLayer(layer)) return l->renderer();
    }
    return (layer == LAYER_TRANSPARENT) ? LayerRendererType::Water : LayerRendererType::Solid;
}

IndirectRenderer* SceneRenderer::indirectForLayer(Layer::Id layer) {
    const LayerRendererType type = layerRendererType(layer);
    // Solid, Water and Video are SDF-raymarched: none owns a mesh indirect
    // stream. Video shapes are analytic displaced SDFs drawn by VideoRenderer.
    if (type == LayerRendererType::Water || type == LayerRendererType::Video) return nullptr;
    return solidRenderer ? &solidRenderer->getIndirectRenderer() : nullptr;
}

StreamStats SceneRenderer::streamStats() const {
    StreamStats out;
    out.topologyReady = streamStats_.topologyReady.load(std::memory_order_relaxed);
    out.topologyUpToDate = streamStats_.topologyUpToDate.load(std::memory_order_relaxed);
    out.topologyUnavailable = streamStats_.topologyUnavailable.load(std::memory_order_relaxed);
    out.residentBuilt = streamStats_.residentBuilt.load(std::memory_order_relaxed);
    out.residentEmpty = streamStats_.residentEmpty.load(std::memory_order_relaxed);
    out.residentFailed = streamStats_.residentFailed.load(std::memory_order_relaxed);
    out.cpuFallback = streamStats_.cpuFallback.load(std::memory_order_relaxed);
    return out;
}

size_t SceneRenderer::getRegisteredModelCount() const {
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    size_t total = 0;
    for (size_t i = 0; i < layerStates_.size(); ++i) {
        if (!layerStates_[i]) continue;
        if (layerRendererType(static_cast<Layer::Id>(i)) != LayerRendererType::Solid) continue;
        total += layerStates_[i]->chunks.size();
    }
    return total;
}

size_t SceneRenderer::getStreamedMeshCount() {
    size_t total = 0;
    if (solidRenderer) total += solidRenderer->getIndirectRenderer().getMeshCount();
    return total;
}

size_t SceneRenderer::getPendingMeshCount() const {
    std::lock_guard<std::mutex> lock(pendingMeshMutex);
    return pendingMeshQueue.size();
}

void SceneRenderer::removeAllLayerMeshes(Layer::Id layer) {
    if (layer >= 0) chunkMeshProfiles_.clearLayer(static_cast<int32_t>(layer));
    // The layer may have been remapped since its slots were published, so
    // free its slots from BOTH renderers (removeMeshSlotted on an unknown
    // slot only frees the draw block — safe when the slot belongs to the
    // other pool's index space because each pool owns its allocator).
    std::unordered_map<NodeID, Model3DVersion> copy;
    {
        std::lock_guard<std::mutex> lock(layerStatesMutex_);
        if (layer < 0 || static_cast<size_t>(layer) >= layerStates_.size()) return;
        auto& st = layerStates_[static_cast<size_t>(layer)];
        if (!st) return;
        std::lock_guard<std::recursive_mutex> guard(*st->mutex);
        copy = st->chunks;
        st->chunks.clear();
        st->pendingDeletes.clear();
    }
    // NOTE: slots from the other pool share the same numeric space; freeing
    // a solid slot index in the water pool would corrupt it. We cannot know
    // which pool owns each slot from the index alone, so only free via the
    // layer's CURRENT renderer — stale slots in the old pool leak until a
    // full removeAllMeshes(). The LayersWidget documents that a renderer
    // switch is cleanest before Generate Map; mid-scene switches still route
    // new publishes correctly.
    if (IndirectRenderer* ir = indirectForLayer(layer)) {
        for (const auto& kv : copy) ir->removeMeshSlotted(kv.second.meshId);
    }
}

void SceneRenderer::removeAllMeshes() {
    if (solidRenderer) solidRenderer->getIndirectRenderer().removeAllMeshes();
    chunkMeshProfiles_.clear();
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    for (auto& st : layerStates_) {
        if (!st) continue;
        std::lock_guard<std::recursive_mutex> guard(*st->mutex);
        st->chunks.clear();
        st->pendingDeletes.clear();
    }
}

void SceneRenderer::recreateVegetationTargets(VulkanApp* app, uint32_t width, uint32_t height) {
    if (!app || !vegetationRenderer) return;
    // Settings::vegetationRenderScale (perf report 22 M12): the vegetation
    // color + depth targets render at a fraction of the swapchain size. The
    // vegetation task's viewport/scissor and render area derive from the
    // renderer's own vegRenderWidth/Height, so they follow automatically; the
    // composite samples at screen UV (color bilinear, depth closest-of-2x2
    // when scaled — see the ubo flag in PostProcessRenderer.frag).
    const float scale = std::min(std::max(vegetationRenderScale_, 0.25f), 1.0f);
    const uint32_t w = std::max(1u, static_cast<uint32_t>(width * scale + 0.5f));
    const uint32_t h = std::max(1u, static_cast<uint32_t>(height * scale + 0.5f));
    vegetationRenderer->createRenderTargets(app, w, h);
}

void SceneRenderer::onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height) {
    // Recreate offscreen targets that depend on swapchain size
    if (solidRenderer) {
        solidRenderer->createRenderTargets(app, width, height);
    }
    // R1 hit-record attachments follow the solid target size (the traversal
    // pass writes them at solid-render resolution). Resize is idle-safe, so
    // the per-frame-in-flight images are replaced before the next frame.
    if (octreeRaymarchRenderer) {
        octreeRaymarchRenderer->onSwapchainResized(app, width, height);
    }
    if (videoRenderer) {
        videoRenderer->onSwapchainResized(app, width, height);
    }
    if (vegetationRenderer) {
        recreateVegetationTargets(app, width, height);
    }
    if (brushRenderer) {
        brushRenderer->onSwapchainResized(app, width, height);
    }
    {
        if (debugSDFRenderer) debugSDFRenderer->createRenderTargets(app, width, height);
        if (sdfRenderer) sdfRenderer->createRenderTargets(app, width, height);
        if (boundingBoxRenderer) boundingBoxRenderer->createRenderTargets(app, width, height);
    }
    if (postProcessRenderer) {
        postProcessRenderer->setRenderSize(width, height);
    }
    if (volumetricSunlightRenderer && solidRenderer) {
        std::array<VkImageView, VolumetricSunlightRenderer::FRAMES> depthViews{};
        for (uint32_t i = 0; i < VolumetricSunlightRenderer::FRAMES; ++i)
            depthViews[i] = solidRenderer->getDepthView(i);
        volumetricSunlightRenderer->onSwapchainResized(app, width, height,
                                                       depthViews);
    }
    if (skyRenderer) {
        skyRenderer->destroyOffscreenTargets(app);
        skyRenderer->createOffscreenTargets(app);
    }
    // Solid SSR sources are new handles after the solid render targets above
    // were recreated; re-point bindings 19/20 (resize is idle-safe).
    writeSSRBindings(app);
}

void SceneRenderer::recreateVolumetricTargets(VulkanApp* app,
                                              float resolutionScale) {
    if (!app || !volumetricSunlightRenderer || !solidRenderer) return;
    std::array<VkImageView, VolumetricSunlightRenderer::FRAMES> depthViews{};
    for (uint32_t i = 0; i < VolumetricSunlightRenderer::FRAMES; ++i)
        depthViews[i] = solidRenderer->getDepthView(i);
    volumetricSunlightRenderer->recreateTargets(
        app, solidRenderer->getRenderWidth(), solidRenderer->getRenderHeight(),
        resolutionScale, depthViews);
}

SceneRenderer::SceneRenderer() :
    skyRenderer(std::make_unique<SkyRenderer>()),
    postProcessRenderer(std::make_unique<PostProcessRenderer>()),
    volumetricSunlightRenderer(std::make_unique<VolumetricSunlightRenderer>()),
    matrixSphereRenderer(std::make_unique<MatrixSphereRenderer>()),
    solidRenderer(std::make_unique<SolidRenderer>()),
    waterRenderer(std::make_unique<WaterRenderer>()),
    videoRenderer(std::make_unique<VideoRenderer>()),
    vegetationRenderer(std::make_unique<VegetationRenderer>()),
    brushRenderer(std::make_unique<BrushSdfRenderer>()),
    octreeRaymarchRenderer(std::make_unique<OctreeRaymarchRenderer>()),
    treeImpostorRenderer(std::make_unique<TreeImpostorRenderer>()),
    foliageRenderer(std::make_unique<FoliageRenderer>()),
    debugCubeRenderer(std::make_unique<DebugCubeRenderer>()),
    boundingBoxRenderer(std::make_unique<DebugCubeRenderer>()),
    debugSDFRenderer(std::make_unique<DebugSDFRenderer>()),
    windRenderer(std::make_unique<WindRenderer>()),
    windRaymarchRenderer(std::make_unique<WindRaymarchRenderer>()),
    skySettings(std::make_unique<SkySettings>()),
    cloudSettings(std::make_unique<CloudSettings>()),
    atmosphereSettings(std::make_unique<AtmosphereSettings>()),
    // M7 (report 29): debug-walk instrumentation, cached once (getenv is not in
    // the hot path). Off => zero overhead in collectDebugForChunk.
    debugWalkDiag_(std::getenv("VULKAN_SETUP_DIAG") != nullptr)
{
    // Vegetation cull is MERGED into the solid IndirectRenderer's single
    // IndirectRenderer.comp dispatch, so the vegetation renderer must share the solid
    // IndirectRenderer (it supplies the per-frame veg output buffers + metadata).
    vegetationRenderer->setSolidIndirectRenderer(&solidRenderer->getIndirectRenderer());
    ensureLayerStates(2);
}

SceneRenderer::~SceneRenderer() {
    // Do not attempt Vulkan cleanup here (app is not available). The owner
    // (MyApp) must call `sceneRenderer->cleanup(app)` before destroying the
    // VulkanApp instance.
}

void SceneRenderer::beginInit(VulkanApp* app, TextureArrayManager* textureArrayManager) {
    if (!app) {
        std::cerr << "[SceneRenderer::init] app is nullptr!" << std::endl;
        return;
    }
    textureArrays_ = textureArrayManager;

    // Initialize the async streaming orchestrator. It is the ONLY transfer
    // engine: solid/water incremental chunk uploads route through it (32
    // concurrent 4 MiB staging slots, no per-frame cap). slotSize =
    // chunkVertexBytes + chunkIndexBytes = 2 MiB + 2 MiB = 4 MiB, covering the
    // largest chunk (512 KB vertex + 128 KB index worst case with headroom);
    // each chunk occupies a single slot.
    streamer.init(app,
                  /*chunkVertexBytes*/ 2u << 20,
                  /*chunkIndexBytes*/  2u << 20,
                  /*stagingSlots*/     32,
                  /*workersPerCategory*/ 2);

    // skySettingsRef was initialized at construction and must be valid
    

    // Bind external texture arrays if provided; allocation/initialization should be done by the application
    if (vegetationRenderer) {
        if (textureArrayManager) {
            vegetationRenderer->setTextureArrayManager(textureArrayManager, app);
            vegetationRenderer->init();
        } else {
            std::cerr << "[SceneRenderer::init] No TextureArrayManager provided — vegetation renderer initialization deferred" << std::endl;
        }
    }
    
    const uint32_t initW = app->getWidth();
    const uint32_t initH = app->getHeight();
    if (!sdfRenderer) sdfRenderer = std::make_unique<SdfRenderer>();

    // Renderer setup is independent per subsystem once the device, the scene
    // descriptor layout and the upload managers exist: target images, samplers
    // and vkCreateGraphicsPipelines are thread-safe, and the shared resource /
    // shader-module / single-time-submit paths are locked. Run the heavy
    // pipeline creation concurrently; the renderers that consume these results
    // (vegetation, water, brush, post) stay sequential.
    initFutureSolid_ = std::async(std::launch::async, [this, app, initW, initH]() {
        solidRenderer->init();
        solidRenderer->destroyRenderTargets(app);
        solidRenderer->createRenderTargets(app, initW, initH);
    });
    initFutureVideo_ = std::async(std::launch::async, [this, app, initW, initH]() {
        if (!videoRenderer) return;
        videoRenderer->init(app);
        videoRenderer->destroyRenderTargets(app);
        videoRenderer->createRenderTargets(app, initW, initH);
        videoRenderer->createPipelines(app);
    });
    initFutureSky_ = std::async(std::launch::async, [this, app]() {
        skyRenderer->init(app);
        skyRenderer->destroyOffscreenTargets(app);
        skyRenderer->createOffscreenTargets(app);
    });
    initFutureDebug_ = std::async(std::launch::async, [this, app, initW, initH]() {
        if (debugCubeRenderer) debugCubeRenderer->init(app);
        if (boundingBoxRenderer) boundingBoxRenderer->init(app);
        if (debugSDFRenderer) debugSDFRenderer->init(app);
        if (sdfRenderer) sdfRenderer->init(app);
        // Own offscreen framebuffers for the debug SDF cubes and mesh bounding
        // boxes so they run on their own async command buffers (composited by
        // PostProcessRenderer.frag against the solid scene depth).
        if (debugSDFRenderer) debugSDFRenderer->createRenderTargets(app, initW, initH);
        if (sdfRenderer) sdfRenderer->createRenderTargets(app, initW, initH);
        if (boundingBoxRenderer) boundingBoxRenderer->createRenderTargets(app, initW, initH);
    });
    // Vegetation is independent of the four groups above once the texture
    // arrays are bound. Its pipeline/target creation used to serialize in
    // finishInit(); overlap it with the other renderer groups instead.
    initFutureVegetation_ = std::async(std::launch::async, [this, app, initW, initH]() {
        if (!vegetationRenderer) return;
        vegetationRenderer->init(app);
        vegetationRenderer->destroyRenderTargets(app);
        recreateVegetationTargets(app, initW, initH);
    });

    initStarted_ = true;
}

// Non-blocking readiness check for the four renderer groups started by
// beginInit(). Safe to call from the main thread between frames; it never
// blocks on a future.
bool SceneRenderer::pollInit() {
    if (!initStarted_) return true;
    auto ready = [](const std::future<void>& f) {
        return f.valid() && f.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
    };
    return ready(initFutureSolid_) && ready(initFutureVideo_) &&
           ready(initFutureSky_) && ready(initFutureDebug_) &&
           ready(initFutureVegetation_);
}

void SceneRenderer::finishInit(VulkanApp* app, TextureArrayManager* textureArrayManager, MaterialManager* materialManager, const std::vector<WaterSettings>& waterParams, MaterialMixManager* materialMixManager) {
    initFutureSolid_.get();
    initFutureVideo_.get();
    initFutureSky_.get();
    initFutureDebug_.get();
    initFutureVegetation_.get();

    // Wind-trail particles: needs the shared wind-field UBO (created by
    // VegetationRenderer::init above) and the swapchain format for its trail
    // pipeline, so it initializes after both. Cheap (two small pipelines).
    if (windRenderer) {
        windRenderer->init(app);
    }
    // Wind raymarch overlay: needs only the swapchain format; its descriptors
    // (scene depth + shared wind field) are (re)written per frame.
    if (windRaymarchRenderer) {
        windRaymarchRenderer->init(app);
    }
    // Instanced tree leaf cards: loads the three leaf atlases and builds the
    // pipeline. Independent of the SDF tree; the caller uploads instances
    // after content load and draws it inside the solid pass.
    if (foliageRenderer) {
        foliageRenderer->init(app);
    }

    // Create per-frame main uniform buffers (TRANSFER_DST for vkCmdCopyBuffer from staging)
    size_t dsCount = app->getMainDescriptorSetCount();
    if (dsCount == 0) dsCount = 1;
    mainUniformBuffers.clear();
    mainUniformBuffers.resize(dsCount);
    // Descriptor-buffer sources need a device address for vkGetDescriptorEXT.
    VkBufferUsageFlags uboUsage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    if (app->useDescriptorBuffer())
        uboUsage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    for (size_t i = 0; i < dsCount; ++i) {
        mainUniformBuffers[i] = app->createBuffer(sizeof(UniformObject), uboUsage,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
    VkDescriptorSet mainDs = app->getMainDescriptorSetForFrame(0);

    // Initialize sky renderer now that descriptor sets are ready. Write the Sky
    // UBO (binding 6) to the static descriptor set FIRST — the per-frame copy
    // loop below propagates it to every per-frame set, and the copy must not
    // run before binding 6 exists.
    if (skyRenderer) {
        skyRenderer->setCloudSettings(cloudSettings.get());
        skyRenderer->setAtmosphereSettings(atmosphereSettings.get());
        VkDescriptorSet staticDs = app->getStaticDescriptorSet();
        if (staticDs != VK_NULL_HANDLE) {
            skyRenderer->init(app, *skySettings, staticDs);
        } else {
            skyRenderer->init(app, *skySettings, mainDs);
            for (uint32_t i = 1; i < static_cast<uint32_t>(app->getMainDescriptorSetCount()); ++i) {
                VkDescriptorSet ds = app->getMainDescriptorSetForFrame(i);
                if (ds != VK_NULL_HANDLE) {
                    skyRenderer->init(app, *skySettings, ds);
                }
            }
        }
    }

    // Bind texture arrays, materials, sky and water params to the static set
    // These static bindings are written once to the static descriptor set and then
    // copied into per-frame descriptor sets. Only binding 0 (per-frame UBO) is
    // written individually per frame.
    std::vector<VkWriteDescriptorSet> writes;
    std::vector<VkDescriptorImageInfo> writesImg;
    std::vector<VkDescriptorBufferInfo> writesBuf;
    writesImg.reserve(24); // 5 texture arrays + 2 RT outputs + star map + 3 moon maps + aurora + mix noise (+7 spare; MUST exceed the emplace count — writes[] stores raw pImageInfo pointers into this vector, so any reallocation dangles them)
    writesBuf.reserve(40);  // materials + brush map + water params + water render UBO + wind-field UBO + 3 mix tables + mapping tables + surface-effect sidecar + RT params (same no-realloc requirement as writesImg)

    // Helper to add image write if valid. dstSet is set to the static descriptor set
    // so the accumulated writes serve as a template for the static set.
    VkDescriptorSet staticDs = app->getStaticDescriptorSet();
    auto addImageWrite = [&](uint32_t binding, VkSampler sampler, VkImageView view, VkImageLayout layout) {
        if (view == VK_NULL_HANDLE || sampler == VK_NULL_HANDLE) {
            std::cerr << "[SceneRenderer::init] Skipping descriptor binding " << binding
                      << ": imageView=" << (void*)view
                      << " sampler=" << (void*)sampler << std::endl;
            return;
        }
        VkDescriptorImageInfo& info = writesImg.emplace_back();
        info.sampler = sampler;
        info.imageView = view;
        info.imageLayout = layout;
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = staticDs;
        w.dstBinding = binding;
        w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w.descriptorCount = 1;
        w.pImageInfo = &info;
        writes.push_back(w);
    };

    if (textureArrayManager) {
        addImageWrite(1, textureArrayManager->albedoSampler, textureArrayManager->albedoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImageWrite(2, textureArrayManager->normalSampler, textureArrayManager->normalArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImageWrite(3, textureArrayManager->bumpSampler, textureArrayManager->bumpArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImageWrite(12, textureArrayManager->roughnessSampler, textureArrayManager->roughnessArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImageWrite(13, textureArrayManager->aoSampler, textureArrayManager->aoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    } else {
        std::cerr << "[SceneRenderer::init] No TextureArrayManager set — skipping texture array descriptor writes" << std::endl;
    }
    // binding 29: equirectangular all-sky photo (Milky Way + real stars). The
    // image is loaded and uploaded by SkyRenderer::init (started above and
    // joined before this point), so it is ready to bind. A missing asset is
    // replaced by SkyRenderer's 1x1 black fallback so this binding is always
    // valid; stars.mapEnabled then selects the procedural star field.
    if (skyRenderer && skyRenderer->getStarMapView() != VK_NULL_HANDLE) {
        addImageWrite(29, skyRenderer->getStarMapSampler(), skyRenderer->getStarMapView(),
                      VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    // Bindings 30/31/32: real lunar albedo/normal/packed-surface maps. If a
    // lunar map failed to allocate, fall back to the always-valid star-map
    // image/sampler so the statically-used bindings are never unset; the
    // moonTexturesEnabled UBO flag then selects the procedural disc.
    if (skyRenderer) {
        VkImageView fallbackView = skyRenderer->getStarMapView();
        VkSampler fallbackSampler = skyRenderer->getStarMapSampler();
        auto moonImage = [&](uint32_t binding, VkSampler sampler, VkImageView view) {
            if (view == VK_NULL_HANDLE) {
                view = fallbackView;
                sampler = fallbackSampler;
            }
            if (view != VK_NULL_HANDLE && sampler != VK_NULL_HANDLE) {
                addImageWrite(binding, sampler, view,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
        };
        moonImage(30, skyRenderer->getMoonAlbedoSampler(), skyRenderer->getMoonAlbedoView());
        moonImage(31, skyRenderer->getMoonNormalSampler(), skyRenderer->getMoonNormalView());
        moonImage(32, skyRenderer->getMoonSurfaceSampler(), skyRenderer->getMoonSurfaceView());
    }
    // Binding 33: 3-layer IFS aurora density texture (256x256 RGBA32F 2D
    // array). The aurora compute resolve pass writes the current frame's
    // layer in place, so the sampled descriptor pins VK_IMAGE_LAYOUT_GENERAL.
    if (skyRenderer) {
        if (skyRenderer->getAuroraView() != VK_NULL_HANDLE) {
            addImageWrite(33, skyRenderer->getAuroraSampler(), skyRenderer->getAuroraView(),
                          VK_IMAGE_LAYOUT_GENERAL);
        } else {
            std::cerr << "[SceneRenderer::init] Missing aurora texture for descriptor binding 33"
                      << std::endl;
        }
    }
    // Create and bind Materials SSBO at binding 5. Require an external MaterialManager.
    materialManagerPtr = materialManager;
    materialMixManagerPtr = materialMixManager;
    if (vegetationRenderer) vegetationRenderer->setMaterialMixManager(materialMixManager);
    if (!materialManager) {
        throw std::runtime_error("SceneRenderer::init requires a valid MaterialManager");
    }
    materialsBuffer = materialManager->getBuffer();
    if (materialsBuffer.buffer == VK_NULL_HANDLE) {
        throw std::runtime_error("MaterialManager provided but materials buffer is not allocated");
    }
    VkDescriptorBufferInfo& materialsInfo = writesBuf.emplace_back(materialsBuffer.buffer, 0, VK_WHOLE_SIZE);
    VkWriteDescriptorSet materialsWrite{};
    materialsWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    materialsWrite.dstSet = staticDs;
    materialsWrite.dstBinding = 5;
    materialsWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    materialsWrite.descriptorCount = 1;
    materialsWrite.pBufferInfo = &materialsInfo;
    writes.push_back(materialsWrite);

    // Per-brush image source table (binding 28). The real brush map is
    // allocated in setupTextures (before init in the normal app flow), but a
    // valid descriptor is mandatory even on paths that reach init first: bind
    // the materials buffer as a placeholder until updateTextureDescriptorSet
    // sees the real map. Without this a shader that reads the brush
    // map) trips VUID-vkCmdDrawIndexedIndirectCount-None-08114.
    brushMapBuffer_ = materialManager->getBrushMapBuffer();
    VkBuffer brushMapBinding = (brushMapBuffer_.buffer != VK_NULL_HANDLE)
                                   ? brushMapBuffer_.buffer : materialsBuffer.buffer;
    VkDescriptorBufferInfo& brushMapInfo = writesBuf.emplace_back(brushMapBinding, 0, VK_WHOLE_SIZE);
    VkWriteDescriptorSet brushMapWrite{};
    brushMapWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    brushMapWrite.dstSet = staticDs;
    brushMapWrite.dstBinding = 28;
    brushMapWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    brushMapWrite.descriptorCount = 1;
    brushMapWrite.pBufferInfo = &brushMapInfo;
    writes.push_back(brushMapWrite);

    // Bindings 42..44: surface texture mapping tables (fallback to materials
    // until SurfaceMappingManager publishes its buffers).
    {
        const VkDeviceSize fallbackSize = materialManager->bufferSize();
        auto addMappingBuffer = [&](uint32_t binding, const Buffer& buf,
                                    VkDeviceSize size) {
            const bool useReal = buf.buffer != VK_NULL_HANDLE && size > 0;
            const VkBuffer handle = useReal ? buf.buffer : materialsBuffer.buffer;
            const VkDeviceSize range = useReal ? size : fallbackSize;
            if (handle == VK_NULL_HANDLE || range == 0) return;
            VkDescriptorBufferInfo& info =
                writesBuf.emplace_back(handle, 0, range);
            VkWriteDescriptorSet w{};
            w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w.dstSet = staticDs;
            w.dstBinding = binding;
            w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            w.descriptorCount = 1;
            w.pBufferInfo = &info;
            writes.push_back(w);
        };
        addMappingBuffer(42, surfaceMappingDataBuffer_, surfaceMappingDataSize_);
        addMappingBuffer(43, surfaceMappingGridBuffer_, surfaceMappingGridSize_);
        addMappingBuffer(44, surfaceMappingStatsBuffer_, surfaceMappingStatsSize_);
        addMappingBuffer(45, proceduralParamsBuffer_, proceduralParamsSize_);
        addMappingBuffer(46, proceduralLabBuffer_, proceduralLabSize_);
        addMappingBuffer(47, materialManager->getSurfaceEffectStackBuffer(),
                         materialManager->surfaceEffectStackBufferSize());
        addMappingBuffer(48, materialManager->getSurfaceEffectLayerBuffer(),
                         materialManager->surfaceEffectLayerBufferSize());
    }

    // Bindings 14-17: precomputed noise + hierarchical material mixing tables.
    // When the mix manager is not ready yet (early init paths), bind valid
    // fallbacks so the layout is always fully written; the texture refresh
    // replaces them once the tables exist.
    {
        VkSampler noiseSampler = VK_NULL_HANDLE;
        VkImageView noiseView = VK_NULL_HANDLE;
        Buffer groupBuffer{};
        Buffer terrainBuffer{};
        Buffer refBuffer{};
        Buffer textureMixerBuffer{};
        VkDeviceSize groupSize = 0;
        VkDeviceSize terrainSize = 0;
        VkDeviceSize refSize = 0;
        VkDeviceSize textureMixerSize = 0;
        if (materialMixManagerPtr && materialMixManagerPtr->ready() &&
            materialMixManagerPtr->noise().valid()) {
            noiseSampler = materialMixManagerPtr->noise().sampler();
            noiseView = materialMixManagerPtr->noise().view();
            groupBuffer = materialMixManagerPtr->groupBuffer();
            terrainBuffer = materialMixManagerPtr->terrainMixerBuffer();
            refBuffer = materialMixManagerPtr->mixRefBuffer();
            textureMixerBuffer = materialMixManagerPtr->textureMixerBuffer();
            groupSize = static_cast<VkDeviceSize>(materialMixManagerPtr->groupBufferSize());
            terrainSize = static_cast<VkDeviceSize>(materialMixManagerPtr->terrainMixerBufferSize());
            refSize = static_cast<VkDeviceSize>(materialMixManagerPtr->mixRefBufferSize());
            textureMixerSize = static_cast<VkDeviceSize>(materialMixManagerPtr->textureMixerBufferSize());
        }
        if (noiseSampler == VK_NULL_HANDLE || noiseView == VK_NULL_HANDLE) {
            if (textureArrayManager) {
                noiseSampler = textureArrayManager->albedoSampler;
                noiseView = textureArrayManager->albedoArray.view;
            }
        }
        if (noiseSampler != VK_NULL_HANDLE && noiseView != VK_NULL_HANDLE)
            addImageWrite(14, noiseSampler, noiseView,
                          VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        const VkDeviceSize fallbackSize =
            materialMixManagerPtr && materialMixManagerPtr->groupBufferSize() > 0
                ? static_cast<VkDeviceSize>(materialMixManagerPtr->groupBufferSize())
                : static_cast<VkDeviceSize>(materialManager->bufferSize());
        auto addMixBuffer = [&](uint32_t binding, const Buffer& buffer,
                                VkDeviceSize size) {
            VkBuffer buf = (buffer.buffer != VK_NULL_HANDLE)
                               ? buffer.buffer : materialsBuffer.buffer;
            if (size == 0) size = fallbackSize;
            VkDescriptorBufferInfo& info = writesBuf.emplace_back(buf, 0, size);
            VkWriteDescriptorSet write{};
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = staticDs;
            write.dstBinding = binding;
            write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            write.descriptorCount = 1;
            write.pBufferInfo = &info;
            writes.push_back(write);
        };
        addMixBuffer(15, groupBuffer, groupSize > 0 ? groupSize : fallbackSize);
        addMixBuffer(16, terrainBuffer, terrainSize > 0 ? terrainSize : fallbackSize);
        addMixBuffer(17, refBuffer, refSize > 0 ? refSize : fallbackSize);
        addMixBuffer(18, textureMixerBuffer,
                     textureMixerSize > 0 ? textureMixerSize : fallbackSize);
    }

    // Initialize WaterRenderer early and allocate a params SSBO sized to texture layers.
    // Use the passed vector of WaterSettings as the source of truth for layer count.
    // Do not fall back to texture-array sizes; require explicit water parameters.
    uint32_t layerCount = waterParams.size();
    if (layerCount == 0) {
        throw std::runtime_error("SceneRenderer::init requires at least one WaterSettings entry (no fallback allowed)");
    }
    
    size_t paramsBufferSize = sizeof(WaterParams) * static_cast<size_t>(layerCount);
    VkBufferUsageFlags waterParamsUsage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    if (app->useDescriptorBuffer())
        waterParamsUsage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    waterParamsBuffer_ = app->createBuffer(paramsBufferSize, waterParamsUsage,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    waterParamsBufferSize_ = static_cast<VkDeviceSize>(paramsBufferSize);
    // WaterRenderer keeps the per-layer parameter SSBO and the aux targets the
    // composite reads. It no longer owns a geometry pass (raymarch handles
    // both solid and water).
    waterRenderer->init(app, waterParamsBuffer_, waterParams, layerCount);

    if (debugSDFRenderer) debugSDFRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());
    if (sdfRenderer) sdfRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());
    if (boundingBoxRenderer) boundingBoxRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());
    // Every surface is SDF-raymarched: no acceleration structures or
    // ray-tracing resources exist.

    // Bind water params SSBO to binding 7 of main descriptor set.
    VkDescriptorBufferInfo& waterParamsInfo = writesBuf.emplace_back(waterParamsBuffer_.buffer, 0, VK_WHOLE_SIZE);
    VkWriteDescriptorSet waterParamsWrite{};
    waterParamsWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    waterParamsWrite.dstSet = staticDs;
    waterParamsWrite.dstBinding = 7;
    waterParamsWrite.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    waterParamsWrite.descriptorCount = 1;
    waterParamsWrite.pBufferInfo = &waterParamsInfo;
    writes.push_back(waterParamsWrite);

    // Bind water render UBO to binding 10 of main descriptor set (the buffer
    // itself is created and updated by WaterRenderer).
    VkDescriptorBufferInfo& waterRenderUBOInfo = writesBuf.emplace_back(waterRenderer->getWaterRenderUBO().buffer, 0, sizeof(WaterRenderUBO));
    VkWriteDescriptorSet waterRenderUBOWrite{};
    waterRenderUBOWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    waterRenderUBOWrite.dstSet = staticDs;
    waterRenderUBOWrite.dstBinding = 10;
    waterRenderUBOWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    waterRenderUBOWrite.descriptorCount = 1;
    waterRenderUBOWrite.pBufferInfo = &waterRenderUBOInfo;
    writes.push_back(waterRenderUBOWrite);

    // Bind shared wind-field UBO to binding 27 of the main descriptor set
    // (binding-10 precedent: the buffer is owned + packed by
    // VegetationRenderer, bound here once into the static set; the per-frame
    // copy loop below propagates it, and contents stream via memcpy with
    // write-on-change — never via descriptor updates).
    if (vegetationRenderer && vegetationRenderer->getWindFieldBuffer().buffer != VK_NULL_HANDLE) {
        VkDescriptorBufferInfo& windFieldInfo = writesBuf.emplace_back(
            vegetationRenderer->getWindFieldBuffer().buffer, 0, sizeof(WindField));
        VkWriteDescriptorSet windFieldWrite{};
        windFieldWrite.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        windFieldWrite.dstSet = staticDs;
        windFieldWrite.dstBinding = kWindFieldBinding;
        windFieldWrite.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        windFieldWrite.descriptorCount = 1;
        windFieldWrite.pBufferInfo = &windFieldInfo;
        writes.push_back(windFieldWrite);
    }

    // ── Static descriptor set ──
    // Write scene-static bindings once. These resources rarely change
    // (texture arrays, materials, sky, water params, RT handles).
    // Per-frame descriptor sets will copy these via VkCopyDescriptorSet.
    {
        VkDescriptorSet staticSet = app->getStaticDescriptorSet();
        if (staticSet != VK_NULL_HANDLE) {
            DescriptorWriter staticWriter(app->getDevice());
            // Replay accumulated image/buffer writes into the static set
            for (auto &w : writes) {
                if (w.dstBinding == 0) continue; // binding 0 is per-frame
                if (w.pImageInfo) {
                    staticWriter.writeImage(staticSet, w.dstBinding, w.descriptorType,
                                            w.pImageInfo[0].sampler, w.pImageInfo[0].imageView,
                                            w.pImageInfo[0].imageLayout, w.descriptorCount);
                } else if (w.pBufferInfo) {
                    staticWriter.writeBuffer(staticSet, w.dstBinding, w.descriptorType,
                                             w.pBufferInfo[0].buffer, w.pBufferInfo[0].offset,
                                             w.pBufferInfo[0].range, w.descriptorCount);
                }
            }
            staticWriter.flush();
        }
    }

    // ── Per-frame descriptor sets ──
    // For each frame, copy bindings 1-13 from the static set and write binding 0
    // (per-frame UBO) separately using DescriptorWriter. Init-time only: after
    // this point the per-frame sets are never touched in the render loop —
    // per-frame UBO contents stream via host memcpy into the already-bound
    // buffers. Batched into one vkUpdateDescriptorSets call for all frames.
    {
        VkDescriptorSet staticSet = app->getStaticDescriptorSet();
        std::vector<VkCopyDescriptorSet> copies;
        copies.reserve(mainUniformBuffers.size() * 14);
        for (size_t fi = 0; fi < mainUniformBuffers.size(); ++fi) {
            VkDescriptorSet dstSet = app->getMainDescriptorSetForFrame(static_cast<uint32_t>(fi));
            if (dstSet == VK_NULL_HANDLE) continue;

            // Collect all static bindings (1-13) for copy from staticDs.
            // The writes template excludes binding 6 (Sky UBO was written by
            // skyRenderer->init), so we enumerate the union explicitly.
            auto addCopy = [&](uint32_t binding, uint32_t count = 1) {
                VkCopyDescriptorSet c{};
                c.sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
                c.srcSet = staticSet; c.srcBinding = binding; c.srcArrayElement = 0;
                c.dstSet = dstSet; c.dstBinding = binding; c.dstArrayElement = 0;
                c.descriptorCount = count;
                copies.push_back(c);
            };
            for (auto &w : writes) {
                if (w.dstBinding == 0) continue;
                addCopy(w.dstBinding, w.descriptorCount);
            }
            addCopy(6); // Sky UBO — written to staticSet by skyRenderer->init
            // Binding 29 (all-sky photo) is part of `writes`, so the loop above
            // already copies it (and skips it when the asset could not load).
        }
        if (!copies.empty()) {
            vkUpdateDescriptorSets(app->getDevice(), 0, nullptr,
                                   static_cast<uint32_t>(copies.size()), copies.data());
        }
        for (size_t fi = 0; fi < mainUniformBuffers.size(); ++fi) {
            VkDescriptorSet dstSet = app->getMainDescriptorSetForFrame(static_cast<uint32_t>(fi));
            if (dstSet == VK_NULL_HANDLE) continue;

            // Write per-frame UBO (binding 0) using DescriptorWriter
            DescriptorWriter writer(app->getDevice());
            writer.writeBuffer(dstSet, 0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                               mainUniformBuffers[fi].buffer, 0, sizeof(UniformObject));

            writer.flush();
        }
    }

    // ── Solid SSR source bindings (19/20) ─────────────────────────────────
    // Per-frame main sets sample the previous slot's solid color/depth for
    // precise screen-space reflections. Written after the static→main copies
    // above so the copies (which don't carry 19/20) cannot clobber them.
    initSSRSamplers(app);
    writeSSRBindings(app);

    // ── Descriptor buffers (Phase 1, step 1–2) ────────────────────────────
    // Allocate 3 host-visible descriptor buffers and populate every static
    // set-0 binding via vkGetDescriptorEXT. No-op when the device lacks
    // VK_EXT_descriptor_buffer (classic sets above stay authoritative).
    // Snapshot the signature so the first allocation-listener callback with
    // unchanged resources is a no-op (0 vkUpdateDescriptorSets in steady state).
    initDescriptorBuffers(app);
    writeStaticDescriptorsToBuffers(app, textureArrayManager);
    if (hasDescriptorBuffers())
        lastStaticSignature_ = currentStaticSignature(textureArrayManager);

    // ── Initialize the brush preview renderer ──
    // SDF-driven: offscreen color + front depth targets, per-frame brush
    // params UBO + set=1 descriptor sets, and the fullscreen raymarch
    // pipeline. No octree, no tessellated brush geometry.
    if (brushRenderer) {
        brushRenderer->init(app, app->getWidth(), app->getHeight());
    }

    // ── Initialize the octree SDF raymarch path ──
    // Optional solid renderer: set-2 node-table descriptors + fullscreen
    // pipeline. It owns no render targets (it draws into the solid color/depth
    // attachments) and stays idle until MyApp uploads a node table.
    if (octreeRaymarchRenderer) {
        octreeRaymarchRenderer->init(app);
    }

    // ── Initialize the shadow-aware volumetric sunlight pass ──
    // Needs the octree set-2 layout/sets and the per-slot solid depth views;
    // initialized after the octree renderer and before the post-process
    // renderer so its output view is available on the first composite.
    if (volumetricSunlightRenderer && solidRenderer && octreeRaymarchRenderer) {
        std::array<VkImageView, VolumetricSunlightRenderer::FRAMES> depthViews{};
        for (uint32_t i = 0; i < VolumetricSunlightRenderer::FRAMES; ++i)
            depthViews[i] = solidRenderer->getDepthView(i);
        volumetricSunlightRenderer->init(
            app, app->getWidth(), app->getHeight(),
            octreeRaymarchRenderer->octreeDescriptorSetLayout(), depthViews);
    }

    if (app) app->noteScenePipelinesReady();

    // Register listener so we update the main descriptor set when texture arrays are allocated later
    if (textureArrayManager) {
        textureArrayManager->addAllocationListener([this, app, textureArrayManager]() {
            this->updateTextureDescriptorSet(app, textureArrayManager);
        });
    }
    if (debugSDFRenderer) debugSDFRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());
    if (sdfRenderer) sdfRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());
    if (boundingBoxRenderer) boundingBoxRenderer->createRenderTargets(app, app->getWidth(), app->getHeight());

    // Initialize post-process renderer (composites scene + water into swapchain).
    // Sky offscreen targets are created above (before this point) and always
    // available from here on, so PostProcessRenderer assumes a valid skyView.
    postProcessRenderer->init(app);
    postProcessRenderer->setRenderSize(app->getWidth(), app->getHeight());
    
    // Activate the stable-slot indirect rendering pipeline (no global rebuilds).
    // One draw entry PER CHUNK: each chunk's vertex/index data is packed into
    // the shared element pools (PackedSpaceAllocator — no fixed per-level
    // rows), and the indirect command list has one entry per chunk. GPU memory
    // is bounded by the element pools' TOTAL byte budgets passed to
    // initSlottedMode (per-chunk budgets x chunk count — the packed model's
    // ceiling, actual usage is data-driven).
    // Must be called after all sub-renderers are initialized, before scene loading.
    initSlottedMode(app,
        kMaxSolidChunkSlots,
        kVertexBytesPerChunk,  // per-chunk vertex ceiling (total = chunks x this)
        kIndexBytesPerChunk    // per-chunk index ceiling (total = chunks x this)
    );


}

PostProcessSurfaceResources SceneRenderer::postProcessSurfaceResources(
    uint32_t frameIdx) const {
    PostProcessSurfaceResources r;
    if (frameIdx < mainUniformBuffers.size()) {
        r.sceneUbo = mainUniformBuffers[frameIdx].buffer;
        r.sceneUboSize = static_cast<VkDeviceSize>(sizeof(UniformObject));
    }
    if (materialManagerPtr) {
        r.materials = materialManagerPtr->getBuffer().buffer;
        r.materialsSize = static_cast<VkDeviceSize>(materialManagerPtr->bufferSize());
        r.brushMap = materialManagerPtr->getBrushMapBuffer().buffer;
        r.brushMapSize =
            static_cast<VkDeviceSize>(materialManagerPtr->brushMapBufferSize());
    }
    if (waterParamsBuffer_.buffer != VK_NULL_HANDLE) {
        r.waterParams = waterParamsBuffer_.buffer;
        r.waterParamsSize = waterParamsBufferSize_;
    }
    if (textureArrays_) {
        r.albedoSampler = textureArrays_->albedoSampler;
        r.albedoView = textureArrays_->albedoArray.view;
        r.normalSampler = textureArrays_->normalSampler;
        r.normalView = textureArrays_->normalArray.view;
        r.roughnessSampler = textureArrays_->roughnessSampler;
        r.roughnessView = textureArrays_->roughnessArray.view;
        r.aoSampler = textureArrays_->aoSampler;
        r.aoView = textureArrays_->aoArray.view;
    }
    return r;
}

// ── Descriptor-buffer migration (Phase 1) ───────────────────────────────────
// Step 1: allocate 3 host-visible descriptor buffers (one per frame). Size =
// the driver's set-0 layout size (vkGetDescriptorSetLayoutSizeEXT on the
// DESCRIPTOR_BUFFER_BIT query layout), aligned to
// descriptorBufferOffsetAlignment. Per-binding offsets come from
// vkGetDescriptorSetLayoutBindingOffsetEXT on the same layout.
void SceneRenderer::initDescriptorBuffers(VulkanApp* app) {
    destroyDescriptorBuffers(app);
    if (!app || !app->useDescriptorBuffer()) return;
    if (!app->fpGetDescriptorSetLayoutSizeEXT || !app->fpGetDescriptorSetLayoutBindingOffsetEXT)
        return;
    if (!app->sceneDescriptorLayout) return;
    VkDescriptorSetLayout query = app->sceneDescriptorLayout->descriptorBufferQueryLayout();
    if (query == VK_NULL_HANDLE) return;

    VkDeviceSize rawSize = 0;
    app->fpGetDescriptorSetLayoutSizeEXT(app->getDevice(), query, &rawSize);
    VkDeviceSize align = static_cast<VkDeviceSize>(app->descriptorBufferProps.descriptorBufferOffsetAlignment);
    if (align == 0) align = 1;
    VkDeviceSize setSize = (rawSize + align - 1) & ~(align - 1);
    if (setSize == 0) return;

    const uint32_t frames = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    descBuffers_.buffers.reserve(frames);
    descBuffers_.addresses.reserve(frames);
    for (uint32_t i = 0; i < frames; ++i) {
        Buffer b = app->createBuffer(setSize,
            VK_BUFFER_USAGE_RESOURCE_DESCRIPTOR_BUFFER_BIT_EXT | VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (b.buffer == VK_NULL_HANDLE || b.mappedData == nullptr) {
            destroyDescriptorBuffers(app);
            return;
        }
        VkBufferDeviceAddressInfo addrInfo{};
        addrInfo.sType = VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO;
        addrInfo.buffer = b.buffer;
        VkDeviceAddress addr = vkGetBufferDeviceAddress(app->getDevice(), &addrInfo);
        if (addr == 0) {
            app->destroyBuffer(b);
            destroyDescriptorBuffers(app);
            return;
        }
        descBuffers_.buffers.push_back(b);
        descBuffers_.addresses.push_back(addr);
    }
    // Query only the bindings that actually exist in the set-0 layout.
    // Bindings 4, 8, 9 and 11 are deliberately absent (retired CSM/legacy
    // cubemap); querying them violates
    // VUID-vkGetDescriptorSetLayoutBindingOffsetEXT-binding-08021.
    static constexpr uint32_t kSet0Bindings[] = {
        0u, 1u, 2u, 3u, 5u, 6u, 7u, 10u, 12u, 13u, 14u, 15u, 16u, 17u, 18u,
        19u, 20u, 27u, 28u, 29u, 30u, 31u, 32u, 33u, 42u, 43u, 44u, 45u, 46u,
        47u, 48u
    };
    for (uint32_t binding : kSet0Bindings) {
        VkDeviceSize off = 0;
        app->fpGetDescriptorSetLayoutBindingOffsetEXT(app->getDevice(), query, binding, &off);
        descBuffers_.bindingOffsets[binding] = off;
    }
    descBuffers_.setSize = setSize;
    descBuffers_.ready = true;
    printf("[SceneRenderer] descriptor buffers: %u frames x %llu bytes (set 0)\n",
           frames, (unsigned long long)setSize);
}

void SceneRenderer::destroyDescriptorBuffers(VulkanApp* app) {
    if (descBuffers_.buffers.empty()) {
        descBuffers_.addresses.clear();
        descBuffers_.setSize = 0;
        descBuffers_.ready = false;
        return;
    }
    if (app) {
        for (auto& b : descBuffers_.buffers) {
            if (b.buffer != VK_NULL_HANDLE) app->destroyBuffer(b);
            else b = {};
        }
    } else {
        for (auto& b : descBuffers_.buffers) b = {};
    }
    descBuffers_.buffers.clear();
    descBuffers_.addresses.clear();
    descBuffers_.setSize = 0;
    descBuffers_.ready = false;
}

// Step 2/4: populate every frame's descriptor buffer with the static set-0
// bindings (1–13) plus the per-frame UBO address (binding 0) via
// DescriptorBuffer::writeBuffer / writeImage (vkGetDescriptorEXT host writes —
// no vkUpdateDescriptorSets, no driver validation work on this path).
// Host-visible + coherent memory makes the writes visible without explicit
// barriers; this runs at init / on resource change (same serialization as the
// classic writes it mirrors), never in the render loop.
void SceneRenderer::writeStaticDescriptorsToBuffers(VulkanApp* app, TextureArrayManager* textureArrayManager) {
    if (!app || !descBuffers_.ready || !app->useDescriptorBuffer()) return;
    if (!app->fpGetDescriptorEXT) return;
    const auto& props = app->descriptorBufferProps;

    Buffer skyUBO{};
    if (skyRenderer) skyUBO = skyRenderer->getSkyUniformBuffer();
    Buffer waterRenderUBO{};
    if (waterRenderer) waterRenderUBO = waterRenderer->getWaterRenderUBO();
    uint32_t failures = 0;
    for (size_t fi = 0; fi < descBuffers_.buffers.size(); ++fi) {
        Buffer& dst = descBuffers_.buffers[fi];
        if (dst.buffer == VK_NULL_HANDLE || dst.mappedData == nullptr) { ++failures; continue; }
        DescriptorBuffer view(app->getDevice(), app->fpGetDescriptorEXT,
                              dst.mappedData, static_cast<size_t>(descBuffers_.setSize));
        auto imgSize = props.combinedImageSamplerDescriptorSize;
        auto uboSize = props.uniformBufferDescriptorSize;
        auto ssboSize = props.storageBufferDescriptorSize;
        auto wImg = [&](uint32_t binding, VkSampler sampler, VkImageView view_, VkImageLayout layout) {
            if (view_ == VK_NULL_HANDLE || sampler == VK_NULL_HANDLE) return;
            if (!view.writeImage(static_cast<size_t>(descBuffers_.bindingOffsets[binding]),
                                 imgSize, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                 sampler, view_, layout))
                ++failures;
        };
        auto wBuf = [&](uint32_t binding, size_t dataSize, VkDescriptorType type,
                        VkBuffer src, VkDeviceSize range) {
            if (src == VK_NULL_HANDLE) return;
            if (!view.writeBuffer(static_cast<size_t>(descBuffers_.bindingOffsets[binding]),
                                  dataSize, type, src, 0, range))
                ++failures;
        };

        // Binding 0: this frame's UBO address (contents stream via memcpy).
        if (fi < mainUniformBuffers.size())
            wBuf(0, uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                 mainUniformBuffers[fi].buffer, sizeof(UniformObject));
        // Bindings 1–3, 12–13: texture arrays.
        if (textureArrayManager) {
            wImg(1, textureArrayManager->albedoSampler, textureArrayManager->albedoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            wImg(2, textureArrayManager->normalSampler, textureArrayManager->normalArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            wImg(3, textureArrayManager->bumpSampler, textureArrayManager->bumpArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            wImg(12, textureArrayManager->roughnessSampler, textureArrayManager->roughnessArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            wImg(13, textureArrayManager->aoSampler, textureArrayManager->aoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        // Binding 29: equirectangular all-sky photo (real stars + Milky Way).
        if (skyRenderer) {
            wImg(29, skyRenderer->getStarMapSampler(), skyRenderer->getStarMapView(),
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            VkImageView fallbackView = skyRenderer->getStarMapView();
            VkSampler fallbackSampler = skyRenderer->getStarMapSampler();
            auto moonImage = [&](uint32_t binding, VkSampler sampler, VkImageView imageView) {
                if (imageView == VK_NULL_HANDLE) {
                    imageView = fallbackView;
                    sampler = fallbackSampler;
                }
                wImg(binding, sampler, imageView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            };
            moonImage(30, skyRenderer->getMoonAlbedoSampler(), skyRenderer->getMoonAlbedoView());
            moonImage(31, skyRenderer->getMoonNormalSampler(), skyRenderer->getMoonNormalView());
            moonImage(32, skyRenderer->getMoonSurfaceSampler(), skyRenderer->getMoonSurfaceView());
            // Binding 33: 3-layer IFS aurora density texture, written in place
            // by the compute resolve pass (GENERAL layout).
            wImg(33, skyRenderer->getAuroraSampler(), skyRenderer->getAuroraView(),
                 VK_IMAGE_LAYOUT_GENERAL);
        }
        // Binding 5: materials SSBO. Binding 7: water params SSBO.
        // NOTE: vkGetDescriptorEXT forbids VK_WHOLE_SIZE ranges
        // (VUID-VkDescriptorAddressInfoEXT-nullDescriptor-08939), so exact
        // byte sizes are passed; a zero/unknown size skips the write.
        VkDeviceSize materialsSize = (materialManagerPtr) ? static_cast<VkDeviceSize>(materialManagerPtr->bufferSize()) : 0;
        if (materialsSize > 0)
            wBuf(5, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, materialsBuffer.buffer, materialsSize);
        if (waterParamsBufferSize_ > 0)
            wBuf(7, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, waterParamsBuffer_.buffer, waterParamsBufferSize_);
        // Binding 6: sky UBO. Binding 10: water render UBO. (Binding 11 removed:
        // legacy cubemap.)
        wBuf(6, uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, skyUBO.buffer, sizeof(SkyUniform));
        wBuf(10, uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, waterRenderUBO.buffer, sizeof(WaterRenderUBO));
        // Binding 27: shared wind-field UBO (packed by VegetationRenderer;
        // contents stream via memcpy — the mirror only carries the address).
        if (vegetationRenderer) {
            Buffer windFieldUBO = vegetationRenderer->getWindFieldBuffer();
            if (windFieldUBO.buffer != VK_NULL_HANDLE)
                wBuf(kWindFieldBinding, uboSize, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
                     windFieldUBO.buffer, sizeof(WindField));
        }
        // Binding 28: per-brush image source table. vkGetDescriptorEXT requires
        // an exact range (no VK_WHOLE_SIZE), so size it from the entry count;
        // fall back to the materials buffer before the map is allocated.
        {
            constexpr VkDeviceSize kBrushMapEntrySize = sizeof(glm::uvec2);
            VkDeviceSize brushMapSize = 0;
            VkBuffer brushMap = VK_NULL_HANDLE;
            if (materialManagerPtr && materialManagerPtr->brushMapEntryCount() > 0) {
                brushMap = materialManagerPtr->getBrushMapBuffer().buffer;
                brushMapSize = static_cast<VkDeviceSize>(materialManagerPtr->brushMapEntryCount()) * kBrushMapEntrySize;
            }
            if (brushMap == VK_NULL_HANDLE) {
                brushMap = materialsBuffer.buffer;
                brushMapSize = static_cast<VkDeviceSize>(materialsSize);
            }
            if (brushMap != VK_NULL_HANDLE && brushMapSize > 0)
                wBuf(28, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, brushMap, brushMapSize);
        }
        // Bindings 42..44: global surface texture mapping tables.
        {
            auto wMapping = [&](uint32_t binding, const Buffer& buf,
                                VkDeviceSize size) {
                if (buf.buffer != VK_NULL_HANDLE && size > 0) {
                    wBuf(binding, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                         buf.buffer, size);
                } else if (materialsBuffer.buffer != VK_NULL_HANDLE &&
                           materialsSize > 0) {
                    wBuf(binding, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                         materialsBuffer.buffer, materialsSize);
                }
            };
            wMapping(42, surfaceMappingDataBuffer_, surfaceMappingDataSize_);
            wMapping(43, surfaceMappingGridBuffer_, surfaceMappingGridSize_);
            wMapping(44, surfaceMappingStatsBuffer_, surfaceMappingStatsSize_);
            wMapping(45, proceduralParamsBuffer_, proceduralParamsSize_);
            wMapping(46, proceduralLabBuffer_, proceduralLabSize_);
            if (materialManagerPtr) {
                wMapping(47, materialManagerPtr->getSurfaceEffectStackBuffer(),
                         materialManagerPtr->surfaceEffectStackBufferSize());
                wMapping(48, materialManagerPtr->getSurfaceEffectLayerBuffer(),
                         materialManagerPtr->surfaceEffectLayerBufferSize());
            }
        }
        // Bindings 14-17: hierarchical mixing noise + tables. Exact ranges are
        // mandatory on this path; fall back to the materials buffer so every
        // binding stays written before the manager is initialized.
        if (materialMixManagerPtr && materialMixManagerPtr->ready() &&
            materialMixManagerPtr->noise().valid()) {
            wImg(14, materialMixManagerPtr->noise().sampler(),
                 materialMixManagerPtr->noise().view(),
                 VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            if (materialMixManagerPtr->groupBufferSize() > 0)
                wBuf(15, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     materialMixManagerPtr->groupBuffer().buffer,
                     static_cast<VkDeviceSize>(materialMixManagerPtr->groupBufferSize()));
            if (materialMixManagerPtr->terrainMixerBufferSize() > 0)
                wBuf(16, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     materialMixManagerPtr->terrainMixerBuffer().buffer,
                     static_cast<VkDeviceSize>(materialMixManagerPtr->terrainMixerBufferSize()));
            if (materialMixManagerPtr->mixRefBufferSize() > 0)
                wBuf(17, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     materialMixManagerPtr->mixRefBuffer().buffer,
                     static_cast<VkDeviceSize>(materialMixManagerPtr->mixRefBufferSize()));
            if (materialMixManagerPtr->textureMixerBufferSize() > 0)
                wBuf(18, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     materialMixManagerPtr->textureMixerBuffer().buffer,
                     static_cast<VkDeviceSize>(materialMixManagerPtr->textureMixerBufferSize()));
        } else if (materialsSize > 0) {
            if (textureArrayManager)
                wImg(14, textureArrayManager->albedoSampler,
                     textureArrayManager->albedoArray.view,
                     VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            wBuf(15, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, materialsBuffer.buffer, materialsSize);
            wBuf(16, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, materialsBuffer.buffer, materialsSize);
            wBuf(17, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, materialsBuffer.buffer, materialsSize);
            wBuf(18, ssboSize, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, materialsBuffer.buffer, materialsSize);
        }
    }
    if (failures > 0)
        std::cerr << "[SceneRenderer] descriptor-buffer static writes: " << failures << " skipped/failed (missing source or address)\n";
}

// Step 5 helper: the bind path is live only with extension + ready buffers +
// a DESCRIPTOR_BUFFER_BIT-capable main layout. False selects the unchanged
// vkUpdateDescriptorSets fallback.
bool SceneRenderer::descriptorBufferBindActive(VulkanApp* app) const {
    if (!app || !app->useDescriptorBuffer() || !descBuffers_.ready) return false;
    if (!app->fpCmdBindDescriptorBuffersEXT || !app->fpCmdSetDescriptorBufferOffsetsEXT) return false;
    if (!app->sceneDescriptorLayout) return false;
    return app->sceneDescriptorLayout->descriptorBufferBindActive();
}

void SceneRenderer::setSurfaceMappingBuffers(const Buffer& data,
                                             VkDeviceSize dataSize,
                                             const Buffer& grid,
                                             VkDeviceSize gridSize,
                                             const Buffer& stats,
                                             VkDeviceSize statsSize) {
    if (surfaceMappingDataBuffer_.buffer != data.buffer ||
        surfaceMappingGridBuffer_.buffer != grid.buffer ||
        surfaceMappingStatsBuffer_.buffer != stats.buffer ||
        surfaceMappingDataSize_ != dataSize ||
        surfaceMappingGridSize_ != gridSize ||
        surfaceMappingStatsSize_ != statsSize) {
        lastStaticSignature_.valid = false;
    }
    surfaceMappingDataBuffer_ = data;
    surfaceMappingGridBuffer_ = grid;
    surfaceMappingStatsBuffer_ = stats;
    surfaceMappingDataSize_ = dataSize;
    surfaceMappingGridSize_ = gridSize;
    surfaceMappingStatsSize_ = statsSize;
}

void SceneRenderer::setProceduralMaterialBuffer(const Buffer& params,
                                                VkDeviceSize size) {
    if (proceduralParamsBuffer_.buffer != params.buffer ||
        proceduralParamsSize_ != size) {
        lastStaticSignature_.valid = false;
    }
    proceduralParamsBuffer_ = params;
    proceduralParamsSize_ = size;
}

void SceneRenderer::setProceduralLabBuffer(const Buffer& table,
                                           VkDeviceSize size) {
    if (proceduralLabBuffer_.buffer != table.buffer ||
        proceduralLabSize_ != size) {
        lastStaticSignature_.valid = false;
    }
    proceduralLabBuffer_ = table;
    proceduralLabSize_ = size;
}

StaticTextureSignature SceneRenderer::currentStaticSignature(TextureArrayManager* textureArrayManager) const {
    // Sky UBO binding 6 and image bindings 29-33 (star photo + lunar maps +
    // aurora density array) are init-only: they are written once during
    // SceneRenderer::init() and never rebound by the texture-array refresh
    // path.
    StaticTextureSignature sig{};
    if (textureArrayManager) {
        sig.textureVersion = textureArrayManager->getVersion();
        sig.samplers[0] = textureArrayManager->albedoSampler;
        sig.views[0] = textureArrayManager->albedoArray.view;
        sig.samplers[1] = textureArrayManager->normalSampler;
        sig.views[1] = textureArrayManager->normalArray.view;
        sig.samplers[2] = textureArrayManager->bumpSampler;
        sig.views[2] = textureArrayManager->bumpArray.view;
        sig.samplers[3] = textureArrayManager->roughnessSampler;
        sig.views[3] = textureArrayManager->roughnessArray.view;
        sig.samplers[4] = textureArrayManager->aoSampler;
        sig.views[4] = textureArrayManager->aoArray.view;
    }
    sig.materials = materialsBuffer.buffer;
    sig.waterParams = waterParamsBuffer_.buffer;
    sig.brushMap = brushMapBuffer_.buffer;
    sig.mappingData = surfaceMappingDataBuffer_.buffer;
    sig.mappingGrid = surfaceMappingGridBuffer_.buffer;
    sig.mappingStats = surfaceMappingStatsBuffer_.buffer;
    sig.proceduralParams = proceduralParamsBuffer_.buffer;
    sig.proceduralLab = proceduralLabBuffer_.buffer;
    if (materialManagerPtr) {
        sig.surfaceEffectStacks =
            materialManagerPtr->getSurfaceEffectStackBuffer().buffer;
        sig.surfaceEffectLayers =
            materialManagerPtr->getSurfaceEffectLayerBuffer().buffer;
    }
    if (materialMixManagerPtr && materialMixManagerPtr->ready() &&
        materialMixManagerPtr->noise().valid()) {
        sig.mixNoiseSampler = materialMixManagerPtr->noise().sampler();
        sig.mixNoiseView = materialMixManagerPtr->noise().view();
        sig.materialGroups = materialMixManagerPtr->groupBuffer().buffer;
        sig.terrainMixers = materialMixManagerPtr->terrainMixerBuffer().buffer;
        sig.materialMixRefs = materialMixManagerPtr->mixRefBuffer().buffer;
        sig.textureMixers = materialMixManagerPtr->textureMixerBuffer().buffer;
    }
    sig.valid = true;
    return sig;
}

// Update only the static bindings (textures, materials, water params) in the
// static descriptor set, then propagate to all per-frame descriptor sets via
// VkCopyDescriptorSet. This avoids re-writing identical descriptors per frame.
//
// Render-loop guarantee: this function is event-driven (texture-array allocation
// listener, swapchain resize) and never runs per frame. The StaticTextureSignature
// change guard below additionally makes repeated calls with unchanged resources
// a no-op, so steady state issues 0 vkUpdateDescriptorSets calls. Per-frame UBO
// contents are streamed via host memcpy into the already-bound UBO buffers
// (src/app/MyApp.cpp preRenderPass) — never via
// descriptor updates — so the GPU timeline overlaps descriptor-buffer-friendly
// uploads with compute. When VulkanApp::useDescriptorBuffer() is true, the
// static writes go to the per-frame descriptor buffers first (direct
// vkGetDescriptorEXT host writes via writeStaticDescriptorsToBuffers, no
// vkUpdateDescriptorSets); while SceneDescriptorLayout::
// descriptorBufferBindActive() is false the classic DescriptorWriter path below
// still runs so the bound sets stay current (buffers kept warm for the
// cutover), otherwise it returns early. Full set-0 descriptor-buffer *binding*
// requires the main layout to carry
// VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT plus the set-1/2
// migration — tracked as follow-up; the buffer update path here is live.
void SceneRenderer::updateTextureDescriptorSet(VulkanApp* app, TextureArrayManager * textureArrayManager) {
    if (!app) return;

    VkDescriptorSet staticDs = app->getStaticDescriptorSet();
    if (staticDs == VK_NULL_HANDLE) return;
    if (!textureArrayManager) return;

    // Refresh the materials buffer first so the signature below sees the latest
    // handle (setupTextures may allocate it after SceneRenderer::init on a
    // background thread).
    if (materialManagerPtr && materialManagerPtr->getBuffer().buffer != VK_NULL_HANDLE) {
        materialsBuffer = materialManagerPtr->getBuffer();
        brushMapBuffer_ = materialManagerPtr->getBrushMapBuffer();
    }

    // Change guard: skip the entire update when every static resource matches
    // the last successful write. Allocation listeners can fire redundantly
    // (e.g. material allocate + texture realloc in the same setup pass).
    {
        StaticTextureSignature sig = currentStaticSignature(textureArrayManager);
        if (lastStaticSignature_.valid && lastStaticSignature_.matches(sig)) {
            return; // nothing changed — 0 vkUpdateDescriptorSets calls
        }
        lastStaticSignature_ = sig;
    }

    // Step 4: on texture-array (re)alloc, refresh the descriptor buffers with
    // plain host writes (vkGetDescriptorEXT) — no vkUpdateDescriptorSets. Once
    // the bind path is live this returns right after (classic sets are never
    // bound then); while binding stays classic the classic writes below still
    // run so the bound sets stay current, and the buffers are kept warm for
    // the cutover. Event-driven only — never in the render loop.
    if (descBuffers_.ready && app->useDescriptorBuffer()) {
        writeStaticDescriptorsToBuffers(app, textureArrayManager);
        if (descriptorBufferBindActive(app)) {
            return;
        }
    }

    // 1. Write updated bindings to the static descriptor set.
    // Fast path (descriptor buffers supported): plain host writes via
    // vkGetDescriptorEXT would target descriptor-buffer memory here; the main
    // layout is not yet DESCRIPTOR_BUFFER_BIT-capable (see note above), so we
    // record the intent and use the classic fallback for the actual bindable
    // set. The branch keeps the GPU-side path compiled and exercised
    // (address queries) without breaking validation on current layouts.
    //
    // skippedImageWrites counts texture bindings the guards below drop
    // because their view or sampler is null; a non-zero count means a set kept
    // a stale binding. Reported once at the end (perf report 23 C1 follow-up).
    uint32_t skippedImageWrites = 0;
    std::array<uint32_t, 16> skippedImageBindings{};
    auto noteSkippedImage = [&](uint32_t binding) {
        if (skippedImageWrites < skippedImageBindings.size())
            skippedImageBindings[skippedImageWrites] = binding;
        ++skippedImageWrites;
    };
    {
        DescriptorWriter writer(app->getDevice());

        auto addImg = [&](uint32_t binding, VkSampler sampler, VkImageView view, VkImageLayout layout) {
            if (view == VK_NULL_HANDLE || sampler == VK_NULL_HANDLE) { noteSkippedImage(binding); return; }
            writer.writeImage(staticDs, binding, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              sampler, view, layout);
        };

        addImg(1, textureArrayManager->albedoSampler, textureArrayManager->albedoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImg(2, textureArrayManager->normalSampler, textureArrayManager->normalArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImg(3, textureArrayManager->bumpSampler, textureArrayManager->bumpArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImg(12, textureArrayManager->roughnessSampler, textureArrayManager->roughnessArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        addImg(13, textureArrayManager->aoSampler, textureArrayManager->aoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

        // Materials SSBO (binding 5) — refreshed above.
        if (materialsBuffer.buffer != VK_NULL_HANDLE)
            writer.writeBuffer(staticDs, 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               materialsBuffer.buffer, 0, VK_WHOLE_SIZE);
        else
            std::cerr << "[SceneRenderer::updateTextureDescriptorSet] materials buffer not available — skipping binding 5\n";

        if (waterParamsBuffer_.buffer != VK_NULL_HANDLE)
            writer.writeBuffer(staticDs, 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               waterParamsBuffer_.buffer, 0, VK_WHOLE_SIZE);

        // Brush map SSBO (binding 28) — per-brush image source table. Keep a
        // valid descriptor even before the map is allocated (fallback:
        // materials) so the main sets never carry an unwritten binding.
        {
            VkBuffer brushMap = (brushMapBuffer_.buffer != VK_NULL_HANDLE)
                                    ? brushMapBuffer_.buffer : materialsBuffer.buffer;
            if (brushMap != VK_NULL_HANDLE)
                writer.writeBuffer(staticDs, 28, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                   brushMap, 0, VK_WHOLE_SIZE);
        }
        // Surface mapping tables (bindings 42..44), fallback to materials.
        {
            const VkDeviceSize fallbackSize =
                materialManagerPtr ? static_cast<VkDeviceSize>(materialManagerPtr->bufferSize()) : 0;
            auto writeMapping = [&](uint32_t binding, const Buffer& buf,
                                    VkDeviceSize size) {
                const bool real = buf.buffer != VK_NULL_HANDLE && size > 0;
                const VkBuffer handle = real ? buf.buffer : materialsBuffer.buffer;
                const VkDeviceSize range = real ? size : fallbackSize;
                if (handle != VK_NULL_HANDLE && range > 0)
                    writer.writeBuffer(staticDs, binding,
                                       VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                       handle, 0, range);
            };
            writeMapping(42, surfaceMappingDataBuffer_, surfaceMappingDataSize_);
            writeMapping(43, surfaceMappingGridBuffer_, surfaceMappingGridSize_);
            writeMapping(44, surfaceMappingStatsBuffer_, surfaceMappingStatsSize_);
            writeMapping(45, proceduralParamsBuffer_, proceduralParamsSize_);
            writeMapping(46, proceduralLabBuffer_, proceduralLabSize_);
            if (materialManagerPtr) {
                writeMapping(47, materialManagerPtr->getSurfaceEffectStackBuffer(),
                             materialManagerPtr->surfaceEffectStackBufferSize());
                writeMapping(48, materialManagerPtr->getSurfaceEffectLayerBuffer(),
                             materialManagerPtr->surfaceEffectLayerBufferSize());
            }
        }

        // Bindings 14-17: hierarchical material mixing (noise + three tables).
        // The fallbacks keep every binding valid on early refresh paths; the
        // real handles are used as soon as MaterialMixManager is ready.
        {
            VkSampler noiseSampler = VK_NULL_HANDLE;
            VkImageView noiseView = VK_NULL_HANDLE;
            if (materialMixManagerPtr && materialMixManagerPtr->ready() &&
                materialMixManagerPtr->noise().valid()) {
                noiseSampler = materialMixManagerPtr->noise().sampler();
                noiseView = materialMixManagerPtr->noise().view();
            } else if (textureArrayManager) {
                noiseSampler = textureArrayManager->albedoSampler;
                noiseView = textureArrayManager->albedoArray.view;
            }
            if (noiseSampler != VK_NULL_HANDLE && noiseView != VK_NULL_HANDLE) {
                writer.writeImage(staticDs, 14,
                                  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                                  noiseSampler, noiseView,
                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            }
            auto mixBuffer = [&](uint32_t binding, const Buffer& buffer,
                                 size_t size) -> VkBuffer {
                VkBuffer buf = (buffer.buffer != VK_NULL_HANDLE)
                                   ? buffer.buffer : materialsBuffer.buffer;
                if (buf == VK_NULL_HANDLE) return VK_NULL_HANDLE;
                VkDeviceSize range = size > 0 ? static_cast<VkDeviceSize>(size)
                                              : VK_WHOLE_SIZE;
                writer.writeBuffer(staticDs, binding,
                                   VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, buf, 0,
                                   range);
                return buf;
            };
            if (materialMixManagerPtr && materialMixManagerPtr->ready()) {
                mixBuffer(15, materialMixManagerPtr->groupBuffer(),
                          materialMixManagerPtr->groupBufferSize());
                mixBuffer(16, materialMixManagerPtr->terrainMixerBuffer(),
                          materialMixManagerPtr->terrainMixerBufferSize());
                mixBuffer(17, materialMixManagerPtr->mixRefBuffer(),
                          materialMixManagerPtr->mixRefBufferSize());
                mixBuffer(18, materialMixManagerPtr->textureMixerBuffer(),
                          materialMixManagerPtr->textureMixerBufferSize());
            } else {
                // Two spare SSBOs do not exist; alias the valid materials
                // buffer until the manager is initialized. Shaders never read
                // these bindings before the mix tables are uploaded.
                mixBuffer(15, Buffer{}, materialManagerPtr ? materialManagerPtr->bufferSize() : 0);
                mixBuffer(16, Buffer{}, materialManagerPtr ? materialManagerPtr->bufferSize() : 0);
                mixBuffer(17, Buffer{}, materialManagerPtr ? materialManagerPtr->bufferSize() : 0);
            }
        }

        writer.flush();
    }

    // 2. Propagate static bindings (1-13) to all per-frame descriptor sets.
    // Batched into ONE vkUpdateDescriptorSets call across all frames (fewer
    // driver round-trips than one call per frame). Event-time only — never in
    // the render loop. With descriptor buffers this copy list becomes a set of
    // host-side vkGetDescriptorEXT writes into each frame's descriptor buffer
    // region (same source data, no driver validation work); the classic copy
    // below is the fallback until the main layout is DESCRIPTOR_BUFFER_BIT.
    {
        std::vector<VkCopyDescriptorSet> copies;
        const size_t setCount = app->getMainDescriptorSetCount();
        copies.reserve(setCount * 17);
        for (size_t s = 0; s < setCount; ++s) {
            VkDescriptorSet mainDs = app->getMainDescriptorSetForFrame(static_cast<uint32_t>(s));
            if (mainDs == VK_NULL_HANDLE) continue;

            // Binding 1..4, 8, 9, 12, 13 (textures). Binding 11 (legacy
            // cubemap) is removed; SSR bindings 19/20 are written separately.
            // Binding 29 (all-sky photo) is written once at init and never
            // changes, so it is not part of this refresh list.
            for (uint32_t b : {1u, 2u, 3u, 12u, 13u, 14u}) {
                VkCopyDescriptorSet c{};
                c.sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
                c.srcSet = staticDs; c.srcBinding = b; c.srcArrayElement = 0;
                c.dstSet = mainDs; c.dstBinding = b; c.dstArrayElement = 0;
                c.descriptorCount = 1;
                copies.push_back(c);
            }
            // Binding 5, 7, 28 (storage buffers), 6 (Sky UBO), 10 (Water render UBO)
            for (uint32_t b : {5u, 6u, 7u, 10u, 28u, 15u, 16u, 17u, 18u, 42u, 43u, 44u, 45u, 46u, 47u, 48u}) {
                VkCopyDescriptorSet c{};
                c.sType = VK_STRUCTURE_TYPE_COPY_DESCRIPTOR_SET;
                c.srcSet = staticDs; c.srcBinding = b; c.srcArrayElement = 0;
                c.dstSet = mainDs; c.dstBinding = b; c.dstArrayElement = 0;
                c.descriptorCount = 1;
                copies.push_back(c);
            }
        }

        if (!copies.empty()) {
            vkUpdateDescriptorSets(app->getDevice(), 0, nullptr,
                                   static_cast<uint32_t>(copies.size()), copies.data());
        }
    }

    // Surface dropped texture-array writes instead of letting a stale binding
    // fail at draw time (perf report 23 C1 follow-up).
    if (skippedImageWrites > 0) {
        std::cerr << "[SceneRenderer::updateTextureDescriptorSet] WARNING: skipped "
                  << skippedImageWrites << " image binding(s) with a null view/sampler (bindings";
        const uint32_t shown = std::min<uint32_t>(skippedImageWrites,
                                                  static_cast<uint32_t>(skippedImageBindings.size()));
        for (uint32_t i = 0; i < shown; ++i) std::cerr << ' ' << skippedImageBindings[i];
        if (skippedImageWrites > shown) std::cerr << " ...";
        std::cerr << ')' << std::endl;
    }
}


// Drain the chunk-publish queue and install each chunk's draw entry. Must be
// called from the main (render) thread each frame.
//
// Every entry was built by the GPU topology pass, which wrote the chunk's
// surface-node vertices and index stream straight into its span of the
// renderer's packed pools (PackedSpaceAllocator — see
// IndirectRenderer::initSlots). The host only publishes the draw entry and
// consumes the pending-delete record; no Cartesian vertex is uploaded or read
// back.
size_t SceneRenderer::publishPendingMeshes(
    VulkanApp* app,
    std::deque<PendingMeshData>& batch)
{
    size_t slotsPublished = 0;
    static std::atomic<int> lvlHist[8] = {};
    static std::atomic<int> pubTotal{0};
    // Grow layer states once so per-entry ensureLayerStates never reallocates
    // mid-batch (PublishTarget-style stability for the whole loop).
    {
        Layer::Id maxLayer = 1;
        for (const auto& item : batch) maxLayer = std::max(maxLayer, item.layer);
        ensureLayerStates(static_cast<size_t>(maxLayer) + 1);
    }
    for (auto& item : batch) {
        const Layer::Id layer = item.layer;
        const NodeID nid = item.nid;
        const LoDMesh& lod = item.lodMesh;

        // Disabled layers never publish (the LayersWidget frees their slots
        // on disable; re-enabling needs Generate Map to repopulate).
        if (world_) {
            const Scene& scene = world_->activeScene();
            const Layer* l = scene.findLayer(layer);
            if (!l || !l->enabled()) continue;
        }

        if (lod.lod >= 0 && lod.lod < 8) lvlHist[lod.lod]++;
        int t = ++pubTotal;
        if (t == 1 || t % 3000 == 0) {
            fprintf(stderr, "[PUBLISH-DIAG] total=%d levels(lod):", t);
            for (int i = 0; i < 8; ++i) fprintf(stderr, " %d:%d", i, lvlHist[i].load());
            fprintf(stderr, "  cubeMin-sample=(%.1f,%.1f,%.1f)\n",
                lod.boundsMin.x, lod.boundsMin.y, lod.boundsMin.z);
        }

        // Per-entry routing via the Scene's per-layer renderer selection
        // (LayersWidget): Solid layers → solid IR, Water layers → water IR.
        IndirectRenderer* ir = indirectForLayer(layer);
        if (!ir) continue;

        const ChunkManager::ChunkId base = static_cast<ChunkManager::ChunkId>(nid);

        // Resolve (and consume) any pending-delete slot for this chunk: the
        // old geometry stays resident until the new upload completes.
        uint32_t oldSlot = UINT32_MAX;
        {
            auto& deleteMap = layerPendingDeletes(layer);
            auto it = deleteMap.find(nid);
            if (it != deleteMap.end()) {
                oldSlot = it->second.slotIndex;
                deleteMap.erase(it);
            }
        }

        // Every published chunk is GPU-resident: the topology pass wrote its
        // Cartesian vertices straight into the packed pools. There is no
        // host-side vertex mirror to upload (and none is ever read back).
        if (lod.gpuSlot == UINT32_MAX) continue;

        const glm::vec3 cubeMin = lod.boundsMin;
        const glm::vec3 cubeMax = lod.boundsMax;

        const bool frontier = (lod.lod == 0);
        uint32_t slotIdx = lod.gpuSlot;
        if (oldSlot != UINT32_MAX && oldSlot != slotIdx) ir->removeMeshSlotted(oldSlot);
        if (world_ && frontier) {
            world_->chunkManager().setSlotIndex(base, slotIdx);
            world_->chunkManager().finishUpload(base);
        }
        {
            auto& chunkMap = layerChunks(layer);
            chunkMap[nid] = Model3DVersion{slotIdx, lod.version};
        }

        // GPU effect consumers. Vegetation placement reads this chunk's span
        // of the solid packed pools directly; the SDF lava anchors were
        // resolved from the chunk's brush-4 surface nodes during the build
        // (the CPU never sees a Cartesian vertex in either case).
        if (layerRendererType(layer) == LayerRendererType::Solid) {
            if (vegetationRenderer) {
                vegetationRenderer->generateForGpuChunk(app, nid,
                    lod.gpuBaseVertex, lod.gpuVertexCount,
                    lod.gpuFirstIndex, lod.gpuIndexCount,
                    cubeMin, cubeMax);
            }
            if (sdfRenderer) {
                if (!lod.lavaAnchors.empty())
                    sdfRenderer->ingestLavaAnchors(static_cast<uintptr_t>(nid), lod.lavaAnchors);
                else
                    sdfRenderer->removeLavaChunk(static_cast<uintptr_t>(nid));
            }
        }

        ++slotsPublished;
    }

    return slotsPublished;
}

void SceneRenderer::drainPendingMeshes(std::deque<PendingMeshData>& out, size_t maxCount) {
    // Drain the shared pending-mesh queue at a CONTROLLED rate.
    // A full drain would burst hundreds of (chunk, level) uploads into one
    // frame when a large map finishes tessellating at once — saturating the
    // shared iGPU's command queue for seconds, tripping the amdgpu watchdog
    // (GPU reset, observed on Radeon 680M with 64-470 chunk batches) and
    // killing every GPU context on the machine. maxCount bounds the burst;
    // leftover entries stay queued. Chunks appear progressively as their CPU
    // tessellation completes. One shared budget spans every stream.
    std::lock_guard<std::mutex> lock(pendingMeshMutex);
    size_t taken = 0;
    for (auto it = pendingMeshQueue.begin();
         it != pendingMeshQueue.end() && taken < maxCount; ) {
        out.push_back(std::move(it->second));
        it = pendingMeshQueue.erase(it);
        ++taken;
    }
}

void SceneRenderer::processPendingMeshes(VulkanApp* app, std::deque<PendingMeshData>& batch) {
    // Keep the GPU LoD gate meta in sync with the tree (self-correcting once
    // the scene is loaded). maxLodLevel is the tree's real ladder depth and
    // lodRootMin the tree root's min corner — the dyadic lattice origin the
    // hierarchical rung gate derives parent cells from. Per-chunk values here
    // would mis-align the parent cells and cull most rungs (holes across the
    // terrain). With dynamic layers, each shared IR uses the max over the
    // layers currently mapped to it (first mapped layer's root lattice).
    if (world_) {
        const float ms = 30.0f;
        Scene& renderScene = world_->activeScene();
        ensureLayerStates(renderScene.layerCount());
        int solidMax = 0;
        glm::vec3 solidRoot(0.0f);
        bool haveSolid = false;
        for (size_t i = 0; i < renderScene.layerCount(); ++i) {
            Layer* l = renderScene.layerAt(i);
            if (!l || !l->enabled()) continue;
            if (l->renderer() == LayerRendererType::Video) continue;
            solidMax = std::max(solidMax, renderScene.maxChunkLod(*l, ms));
            if (!haveSolid) { solidRoot = renderScene.lodRootMin(*l); haveSolid = true; }
        }
        // Fall back to the historic layer so an empty/disabled scene never
        // leaves the gate uninitialized.
        if (!haveSolid) {
            if (Layer* l = renderScene.findLayer(LAYER_OPAQUE)) {
                solidMax = renderScene.maxChunkLod(*l, ms);
                solidRoot = renderScene.lodRootMin(*l);
            }
        }
        solidRenderer->getIndirectRenderer().setMaxLodLevel(solidMax);
        solidRenderer->getIndirectRenderer().setLodRootMin(solidRoot);
    }

    // ── Async visible-count snapshot (stats only) ─────────────────────────
    // The cull counts live in DEVICE_LOCAL buffers; every prepareCull copies
    // them into small host-visible readback slots. Snapshot both layers here
    // once per frame (1-frame latency) so the Stats widget never touches GPU
    // memory on the ImGui path.
    lastOpaqueVisible_ = solidRenderer->getIndirectRenderer().readVisibleCount(app);
    lastTransparentVisible_ = 0;

    // Coalesced SDF scene rebuilds: chunk ingests above only flag dirty; the
    // scene rebuild (bounds + grids) runs at most once per frame here.
    if (sdfRenderer) {
        sdfRenderer->rebuildLavaIfDirty();

    }

    if (batch.empty()) {
        // No new geometry yet (tessellation may still be running). Keep old
        // geometry visible — don't free anything. Still age out the main
        // stream's orphaned pending-delete entries (genuine deletions with no
        // replacement) so a mid-stream erase never leaks a slot.
        uint32_t curFrame = app ? app->getCurrentFrame() : 0;
        ageOutPendingDeletes(curFrame);
        processChunkSwapQueue();
        return;
    }

    // ── UNIFIED publish pass ──────────────────────────────────────────────────
    // Every scene layer flows through the same publish core; each entry's
    // layer routes it to the right IndirectRenderer (via the Scene's
    // LayerRendererType), ChunkManager tracking and deferred-slot source.
    [[maybe_unused]] size_t chunksPublished = publishPendingMeshes(app, batch);

    // Main stream: age out pending-delete entries that have been waiting longer
    // than MAX_FRAMES_IN_FLIGHT. The octree node is reused with
    // the same NodeID, so a matching entry is normally consumed within 1 frame.
    // Entries that age out are genuine deletions (no replacement).
    uint32_t curFrame = app ? app->getCurrentFrame() : 0;
    ageOutPendingDeletes(curFrame);
    
    // Every frame, process the chunk swap queue (slotted mode).
    // This swaps in newly-built RenderProxies and retires old ones.
    processChunkSwapQueue();

}

void SceneRenderer::ageOutPendingDeletes(uint32_t curFrame) {
    // Snapshot the layer list so per-layer ensureLayerStates never mutates
    // while we iterate.
    std::vector<Layer::Id> layers;
    {
        std::lock_guard<std::mutex> lock(layerStatesMutex_);
        for (size_t i = 0; i < layerStates_.size(); ++i)
            layers.push_back(static_cast<Layer::Id>(i));
    }
    size_t totalPending = 0;
    for (Layer::Id layer : layers) {
        IndirectRenderer* ir = indirectForLayer(layer);
        if (!ir) continue;
        auto& deleteMap = layerPendingDeletes(layer);
        for (auto it = deleteMap.begin(); it != deleteMap.end(); ) {
            if (curFrame - it->second.birthFrame > VulkanApp::MAX_FRAMES_IN_FLIGHT) {
                chunkMeshProfiles_.erase(static_cast<int32_t>(layer),
                                         static_cast<uint32_t>(it->first));
                ir->removeMeshSlotted(it->second.slotIndex);
                it = deleteMap.erase(it);
            } else {
                ++it;
                ++totalPending;
            }
        }
        totalPending += deleteMap.size() > 0 ? 0 : 0;
    }
#ifdef DEBUG
    // DIAG: pending-delete backlog growth per second (user-reported draw-cmd
    // accumulation). Entries are consumed by matching publishes or aged out
    // after MAX_FRAMES_IN_FLIGHT; steady growth here means the erase path
    // outpaces publishes (unmatched deletions).
    static std::chrono::steady_clock::time_point lastDiag{};
    auto nowD = std::chrono::steady_clock::now();
    if (nowD - lastDiag >= std::chrono::seconds(1)) {
        lastDiag = nowD;
        std::cout << "[SceneRenderer::diag] pendingDelTotal=" << totalPending
                  << " layers=" << layers.size()
                  << " curFrame=" << curFrame << std::endl;
    }
#else
    (void)totalPending;
#endif
}

// ── Slotted mode chunk processing ──────────────────────────────────────────

// Pool utilization telemetry (perf report 22 C1): used vs committed per
// pool, with <25% warnings gated on non-empty. Called after scene
// load/generation; steady-state cost is zero (console output only).
void SceneRenderer::logMemoryUtilization() {
    std::printf("[memutil] ---- pool utilization (report 22 C1) ----\n");
    if (solidRenderer) solidRenderer->getIndirectRenderer().logUtilization("solid");
    if (vegetationRenderer) vegetationRenderer->logUtilization();
    // Report 23 C1: the texture side of the budget, previously uncounted.
    if (textureArrays_) textureArrays_->logMemoryUtilization("main");
    logChunkMeshProfiles();
}

std::shared_ptr<const ChunkMeshProfileSnapshot> SceneRenderer::chunkMeshProfileSnapshot() const {
    return chunkMeshProfiles_.snapshot();
}

// Per-chunk GPU mesh utilization. One aggregate block is always emitted (the
// call sites are load/generate boundaries, so this is not per-frame logging);
// the full per-chunk table is opt-in through VULKAN_CHUNK_PROFILE.
void SceneRenderer::logChunkMeshProfiles() const {
    const auto snap = chunkMeshProfiles_.snapshot();
    if (!snap || snap->chunks.empty()) return;
    const ChunkMeshProfileAggregate& a = snap->aggregate;

    std::printf("[chunkmesh] chunks=%zu built=%zu empty=%zu failed=%zu overflow=%zu lowUtil(<25%%)=%zu\n",
                a.chunks, a.built, a.empty, a.failed, a.overflowChunks, a.lowUtilizationChunks);
    std::printf("[chunkmesh] totals: crossEdges=%llu v=%llu/%llu (%.1f%%) i=%llu/%llu (%.1f%%) "
                "combined=%.1f%%\n",
                static_cast<unsigned long long>(a.crossEdges),
                static_cast<unsigned long long>(a.vertexCount),
                static_cast<unsigned long long>(a.vertexCapacity), a.vertexUtilization,
                static_cast<unsigned long long>(a.indexCount),
                static_cast<unsigned long long>(a.indexCapacity), a.indexUtilization,
                a.combinedUtilization);
    std::printf("[chunkmesh] per-chunk util min/mean/median/max: "
                "v=%.1f/%.1f/%.1f/%.1f i=%.1f/%.1f/%.1f/%.1f combined=%.1f/%.1f/%.1f/%.1f\n",
                a.vertexStats.min, a.vertexStats.mean, a.vertexStats.median, a.vertexStats.max,
                a.indexStats.min, a.indexStats.mean, a.indexStats.median, a.indexStats.max,
                a.combinedStats.min, a.combinedStats.mean, a.combinedStats.median, a.combinedStats.max);

    if (std::getenv("VULKAN_CHUNK_PROFILE") == nullptr) return;
    for (const ChunkMeshProfile& p : snap->chunks) {
        std::printf("[chunkmesh] layer=%d chunk=%u lod=%u status=%s crossEdges=%u segMax=%u "
                    "v=%u/%u extent=%u (%.1f%%) i=%u/%u (%.1f%%) combined=%.1f%% attempts=%u "
                    "idxOverflow=%u vtxOverflow=%u invalid=%u grew=%d\n",
                    p.layer, p.chunkId, static_cast<unsigned>(p.lod), p.statusName(),
                    p.crossEdgeCount, p.maxSegmentsPerCrossEdge,
                    p.vertexCount, p.vertexCapacity, p.vertexExtent, p.vertexUtilization(),
                    p.indexCount, p.indexCapacity, p.indexUtilization(), p.combinedUtilization(),
                    p.attempts, p.indexOverflow, p.vertexOverflow, p.invalidSlots,
                    p.grew ? 1 : 0);
    }
}

void SceneRenderer::initSlottedMode(VulkanApp* app, uint32_t maxSolidChunks,
                                    uint32_t vertexBytesPerChunk,
                                    uint32_t indexBytesPerChunk)
{
    // Worst-case sizing (startup-only; never reallocated at runtime):
    //   maxChunks  = every mesh-bearing octree node (chunks + ancestors) plus
    //                transient double-slotting during chunk rebuilds/edits.
    //                Upper bound ≈ 8^depth ladder nodes; the kMax* constants
    //                below hold ~2.5x the measured reference-scene peak while
    //                keeping the reservation (~2 GB) under the ~4 GB radv
    //                device-lost threshold. If world_ is set, its octree depth
    //                is logged as a sanity check on the bound.
    //   totalBytes = maxChunks × per-chunk ceiling (packed pools: allocation
    //                is data-driven, so this is the footprint ceiling).
    // Single large buffer + offset management (PackedSpaceAllocator) is used
    // for growth without reallocation; sparse virtual aliasing
    // (VK_BUFFER_CREATE_SPARSE_BINDING_BIT + vkBindBufferMemory2) is queried
    // in VulkanApp::createLogicalDevice but NOT used — VMA has no sparse
    // allocator and most iGPUs lack sparseResidencyBuffer. Buffer device
    // address (VK_EXT/BDA) needs no separate buffer: the merged pools already
    // provide the single-large-buffer + offset model.
    if (world_) {
        int maxLod = 0;
        try {
            const Scene& initScene = world_->activeScene();
            if (const Layer* l = initScene.findLayer(LAYER_OPAQUE))
                maxLod = initScene.maxChunkLod(*l, 1.0f);
        } catch (...) {}
        std::cout << "[SceneRenderer] initSlottedMode: world "
                  << maxLod
                  << " maxChunkLod(layer0) / world set — pools sized to worst case\n";
    }
    std::cout << "[SceneRenderer] memory model: "
              << (app->supportsSparseBinding()
                      ? "sparse binding available (reserved: fixed pre-alloc pools)"
                      : "no sparse binding — fixed pre-allocated pools + offsets")
              << ", BDA " << (app->supportsBufferDeviceAddress() ? "supported" : "unsupported")
              << std::endl;

    // The solid IR is cull-only: its element pool is a one-element sentinel,
    // not a terrain geometry budget. Video keeps the real per-chunk budgets.
    const uint64_t solidVertBytes = static_cast<uint64_t>(maxSolidChunks) * sizeof(Vertex);
    const uint64_t solidIdxBytes  = static_cast<uint64_t>(maxSolidChunks) * sizeof(uint32_t);

    solidRenderer->getIndirectRenderer().initSlots(app, maxSolidChunks,
                                                       static_cast<uint32_t>(solidVertBytes),
                                                       static_cast<uint32_t>(solidIdxBytes));
    // Video shapes are analytic displaced SDFs drawn by VideoRenderer; there
    // is no video mesh pool or indirect stream.
    // Validate the worst-case reservation once at init (slotted-mode
    // ensureCapacity is a pure check — it asserts instead of growing).
    {
        const size_t solidVerts = solidVertBytes / sizeof(Vertex);
        const size_t solidIdx = solidIdxBytes / sizeof(uint32_t);
        const bool okSolid = solidRenderer->getIndirectRenderer().ensureCapacity(
            solidVerts, solidIdx, maxSolidChunks);
        if (!okSolid) {
            std::cerr << "[SceneRenderer] initSlottedMode: worst-case ensureCapacity FAILED\n";
            assert(false && "initSlottedMode worst-case capacity check failed");
        }
    }

    // Pre-allocate ALL vegetation culling buffers to max chunk count (4096)
    // in the same init-time burst — zero vegetation vmaCreateBuffer calls
    // after the first frame.
    if (vegetationRenderer) {
        vegetationRenderer->preallocate(app, VegetationRenderer::kMaxVegChunks,
                                        VegetationRenderer::kMaxVegInstancesPerChunk);
    }

    std::cout << "[SceneRenderer] cull-only solid pool: " << maxSolidChunks
              << " blocks (total " << (solidVertBytes >> 20) << " MB + "
              << (solidIdxBytes >> 20) << " MB index, device-local)" << std::endl;

}

void SceneRenderer::processChunkSwapQueue()
{
    // Drain the swap queue: mark each ready chunk's new mesh version as
    // current. The GPU topology pass already wrote the resident span and the
    // publisher installed the draw entry, so no resource cleanup is needed here.
    if (world_) world_->chunkManager().processSwapQueue();
}

// ── GPU-resident chunk build ────────────────────────────────────────────────
// The app's only chunk path: the octree neighborhood is flattened (LocalScene),
// the compute pass writes the chunk's surface-node vertices and index stream
// straight into the renderer's packed pools, and the publisher receives a
// LoDMesh whose geometry is already resident (gpuSlot/gpuVertexCount/
// gpuIndexCount). No vertex data is ever uploaded or read back. Returns false
// only when the resident pipeline is unavailable; once a GPU build starts, a
// failure means the chunk is skipped with a log — there is no CPU fallback.
namespace {

// Trilinear SDF value inside a node cube (local coordinates 0..1).
float sdfTrilinear(const OctreeGpuNode& n, const glm::vec3& u) {
    auto c = [&n](int i) { return n.sdf[i]; };
    const float x = u.x, y = u.y, z = u.z;
    const float c00 = c(0) * (1.0f - x) + c(4) * x; // z=0, y=0
    const float c01 = c(1) * (1.0f - x) + c(5) * x; // z=1, y=0
    const float c10 = c(2) * (1.0f - x) + c(6) * x; // z=0, y=1
    const float c11 = c(3) * (1.0f - x) + c(7) * x; // z=1, y=1
    const float c0 = c00 * (1.0f - y) + c10 * y;
    const float c1 = c01 * (1.0f - y) + c11 * y;
    return c0 * (1.0f - z) + c1 * z;
}

// Resolve one flame anchor from a brush-4 surface node: one Newton step from
// the cube centre along the SDF gradient lands on the zero crossing. The
// chunk's Cartesian vertices are GPU-only; this is the CPU equivalent used
// only for the (few, capped) lava emitters, not for rendered geometry.
bool lavaAnchorFromNode(const OctreeGpuNode& n, LavaAnchor& out) {
    for (int i = 0; i < 8; ++i) {
        if (!std::isfinite(n.sdf[i])) return false; // no reliable gradient
    }
    if (!(n.cubeSize > 0.0f)) return false;
    const glm::vec3 center = n.cubeMin + glm::vec3(0.5f * n.cubeSize);
    const float f = sdfTrilinear(n, glm::vec3(0.5f));
    const float e = 0.05f; // local unit step
    const float inv = 1.0f / (2.0f * e * n.cubeSize);
    const glm::vec3 g(
        (sdfTrilinear(n, glm::vec3(0.5f + e, 0.5f, 0.5f)) - sdfTrilinear(n, glm::vec3(0.5f - e, 0.5f, 0.5f))) * inv,
        (sdfTrilinear(n, glm::vec3(0.5f, 0.5f + e, 0.5f)) - sdfTrilinear(n, glm::vec3(0.5f, 0.5f - e, 0.5f))) * inv,
        (sdfTrilinear(n, glm::vec3(0.5f, 0.5f, 0.5f + e)) - sdfTrilinear(n, glm::vec3(0.5f, 0.5f, 0.5f - e))) * inv);
    const float g2 = glm::dot(g, g);
    if (!(g2 > 1e-12f)) return false;
    glm::vec3 p = center - g * (f / g2);
    const float margin = 0.02f * n.cubeSize;
    p = glm::clamp(p, n.cubeMin + glm::vec3(margin),
                   n.cubeMin + glm::vec3(n.cubeSize - margin));
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    out.position = p;
    out.normal = g * glm::inversesqrt(g2);
    return true;
}

// Brush-4 surface nodes that belong to this chunk (assigned a vertex slot by
// the host-side compaction) produce one anchor each, capped per chunk.
void collectLavaAnchors(const OctreeTopologyInput& input, NodeID nid,
                        std::vector<LavaAnchor>& out) {
    constexpr int kLavaBrush = 4;
    constexpr size_t kMaxPerChunk = 12;
    out.clear();
    for (size_t i = 0; i < input.nodes.size() && out.size() < kMaxPerChunk; ++i) {
        const OctreeGpuNode& n = input.nodes[i];
        if (brushBaseIndex(n.brushIndex) != kLavaBrush) continue;
        if (n.type != 1) continue;              // Surface only
        if ((n.flags >> 1) == 0) continue;      // no vertex slot -> not this chunk's surface
        LavaAnchor a;
        if (!lavaAnchorFromNode(n, a)) continue;
        uint32_t h = static_cast<uint32_t>(nid ^ (nid >> 32)) ^
                     (static_cast<uint32_t>(i) * 2654435761u);
        a.seed = static_cast<float>(h & 0xFFFFu) * (100.0f / 65536.0f);
        out.push_back(a);
    }
}

} // anonymous namespace

bool SceneRenderer::buildChunkResident(Layer::Id layer, NodeID nid,
                                       OctreeNodeData& nodeData, uint8_t chunkLod,
                                       uint32_t version, OctreeTopologyInput& topoInput,
                                       IndirectRenderer& ir, GeometryHandler onGeometry,
                                       bool& published) {
    published = false;
    OctreeTopologyCompute* topo = OctreeTopologyCompute::getGlobal();
    if (topo == nullptr || topo->app == nullptr) return false;

    {
        static std::atomic<bool> loggedPath{false};
        bool expected = false;
        if (loggedPath.compare_exchange_strong(expected, true))
            std::cerr << "[SceneRenderer] GPU-resident chunk builds active: only node SDF tables are "
                         "sent to the GPU, OctreeTriangles.comp writes the packed pools\n";
    }

    const uint32_t chunkId = static_cast<uint32_t>(nid);
    const BoundingCube& cube = nodeData.cube;
    const glm::vec3 cubeMin = cube.getMin();
    const glm::vec3 cubeMax = cube.getMax();
    const int lod = static_cast<int>(chunkLod) - 1;
    const bool frontier = (lod == 0);

    // A single dispatch writes indices and vertices straight into the packed
    // pools, so the provider callback reserves both spans before submission.
    // The CPU cross-edge accounting sizes both spans before the dispatch, so
    // the provider runs once per chunk (again only if a defensive overflow is
    // reported). The release callback hands a rejected reservation back to the
    // pool before the grown-capacity retry, scoped to this chunk.
    OctreeTopologyResidentResult res = topo->computeResident(
        topoInput,
        [&](const OctreeTopologyDemand& d) -> OctreeTopologyTarget {
            GpuMeshSpan span = ir.reserveGpuMeshSpan(chunkId, d.suggestedVertexCapacity,
                                                     d.suggestedIndexCapacity, &cubeMin, &cubeMax,
                                                     lod, &cubeMin);
            OctreeTopologyTarget t;
            if (span.slotIndex == UINT32_MAX) {
                static std::atomic<int> logged{0};
                if (logged.fetch_add(1) < 8)
                    std::cerr << "[SceneRenderer] resident span empty (chunk=" << chunkId
                              << " layer=" << layer << " verts=" << d.suggestedVertexCapacity
                              << " idx=" << d.suggestedIndexCapacity << " slot=" << span.slotIndex
                              << " vb=" << (void*)span.vertexBuffer
                              << " ib=" << (void*)span.indexBuffer << ")\n";
                return t; // no slot / pool space
            }
            t.vertexBuffer = span.vertexBuffer;
            t.baseVertex = span.baseVertex;
            t.vertexCapacity = span.vertexCapacity;
            t.indexBuffer = span.indexBuffer;
            t.firstIndex = span.firstIndex;
            t.indexCapacity = span.indexCapacity;
            t.slotIndex = span.slotIndex;
            return t;
        },
        [&](uint32_t slotIndex) { ir.releaseGpuMeshSpan(slotIndex); });

    // Record the per-chunk utilization/overflow profile on every outcome. The
    // registry overwrites the chunk's previous entry (latest build wins).
    const auto recordProfile = [&](ChunkMeshProfileStatus status) {
        ChunkMeshProfile p;
        p.chunkId = chunkId;
        p.layer = static_cast<int32_t>(layer);
        p.lod = static_cast<uint8_t>(lod);
        p.status = status;
        p.crossEdgeCount = res.crossEdgeCount;
        p.maxSegmentsPerCrossEdge = res.maxSegmentsPerCrossEdge;
        p.vertexCapacity = res.vertexCapacity;
        p.indexCapacity = res.indexCapacity;
        p.vertexCount = res.writtenVertexCount;
        p.vertexExtent = res.vertexExtent;
        p.indexCount = res.indexCount;
        p.indexOverflow = res.indexOverflow;
        p.vertexOverflow = res.vertexOverflow;
        p.invalidSlots = res.invalidSlots;
        p.attempts = res.attempts;
        p.grew = res.grew;
        if (status == ChunkMeshProfileStatus::Failed) {
            // A failed build has no published geometry; keep the attempted
            // index/vertex counts out of the utilization aggregates.
            p.vertexCount = 0;
            p.vertexExtent = 0;
            p.indexCount = 0;
        }
        chunkMeshProfiles_.record(p);
    };

    const auto skipChunk = [&](const char* what) {
        // The span was reserved but nothing usable was written: hand it back to
        // the pool. The chunk stays unbuilt (logged) — the app never falls back
        // to the CPU walker.
        if (res.slotIndex != UINT32_MAX) ir.releaseGpuMeshSpan(res.slotIndex);
        if (world_ && frontier) world_->chunkManager().cancelRebuild(static_cast<ChunkManager::ChunkId>(chunkId));
        std::cerr << "[SceneRenderer] GPU chunk build " << what << " (chunk=" << chunkId
                  << ", lod=" << lod << "): chunk skipped\n";
    };

    if (!res.ok) {
        streamStats_.residentFailed.fetch_add(1, std::memory_order_relaxed);
        recordProfile(ChunkMeshProfileStatus::Failed);
        skipChunk("failed");
        return true;
    }

    // Empty chunk (no surface at this revision): nothing to draw, but the
    // revision is settled (recorded by the caller's commit).
    if (res.indexCount < 3u || res.vertexExtent == 0u) {
        streamStats_.residentEmpty.fetch_add(1, std::memory_order_relaxed);
        recordProfile(ChunkMeshProfileStatus::Empty);
        if (res.slotIndex != UINT32_MAX) ir.releaseGpuMeshSpan(res.slotIndex);
        if (world_ && frontier) world_->chunkManager().cancelRebuild(static_cast<ChunkManager::ChunkId>(chunkId));
        published = true;
        return true;
    }

    if (!ir.publishGpuMeshSpan(res.slotIndex, res.vertexExtent, res.indexCount)) {
        recordProfile(ChunkMeshProfileStatus::Failed);
        skipChunk("could not publish its span");
        return true;
    }

    recordProfile(ChunkMeshProfileStatus::Built);
    streamStats_.residentBuilt.fetch_add(1, std::memory_order_relaxed);
    LoDMesh lm;
    lm.lod = static_cast<uint8_t>(lod);
    lm.version = version;
    lm.cellSize = cube.getLength().x;
    lm.boundsMin = cubeMin;
    lm.boundsMax = cubeMax;
    lm.boundsBase = cubeMin;
    lm.gpuSlot = res.slotIndex;
    lm.gpuVertexCount = res.vertexExtent;
    lm.gpuIndexCount = res.indexCount;
    lm.gpuBaseVertex = res.baseVertex;
    lm.gpuFirstIndex = res.firstIndex;
    lm.brushIndex = nodeData.node ? nodeData.node->getBrush() : 0;
    lm.textureType = nodeData.node ? nodeData.node->getTextureType() : 0;
    if (sdfRenderer)
        collectLavaAnchors(topoInput, nid, lm.lavaAnchors);
    onGeometry(layer, nid, lm);
    published = true;
    return true;
}

void SceneRenderer::processNodeLayer(Scene& scene, Layer::Id layer, NodeID nid, OctreeNodeData& nodeData, GeometryHandler onGeometry, ThreadPool* poolOverride) {

    // Local Solid/Water terrain is SDF-raymarched from the octree directly.
    // It must not enter the GPU topology/mesh path: doing so would flatten
    // neighbourhoods, reserve packed vertex/index spans and write VBO/IBO data
    // that no terrain draw consumes. Keep only the (gated) debug-overlay
    // collection, which the raymarch debug views still use. RemoteScene and
    // Video layers keep their raster chunk path.
    Layer* earlyLayer = scene.findLayer(layer);
    if (earlyLayer && earlyLayer->renderer() != LayerRendererType::Video) {
        static std::atomic<bool> loggedRaymarchOnly{false};
        bool expected = false;
        if (loggedRaymarchOnly.compare_exchange_strong(expected, true)) {
            std::cerr << "[SceneRenderer] SDF raymarch owns Solid/Water terrain: "
                         "chunk topology and VBO/IBO generation are disabled for "
                         "local terrain layers\n";
        }
        collectDebugForChunk(scene, layer, nid, nodeData, poolOverride);

        return;
    }

    // Every cell with a chunkLod (stored 1..5, the +1-shifted uint8_t space)
    // publishes its mesh — each chunk carries its own level and the GPU cull
    // keeps only the chunk level matching the camera distance band. Coarse
    // ancestor cells that come back empty (no zero crossing at that
    // resolution) simply never reach the publisher (LocalScene's walk and the
    // handler below filter empty geometry).
    const uint8_t chunkLod = nodeData.node ? nodeData.node->getChunkLod() : 0;
    if (chunkLod < 1) return;
    const uint32_t version = nodeData.node->version;

    // A node carrying the discard brush index was never painted. Both walkers
    // drop every triangle whose corners resolve to DISCARD (CPU
    // OctreeTriangleTessellator::emitTriangle, GPU OctreeTriangles.comp
    // emitTriangle), and the brush tally in Octree::shape hands an anchor the
    // dominant painted descendant's brush — so a discard-brush anchor cannot
    // contain a drawable triangle, only an empty mesh plus a node table of
    // unusable ring candidates. Do not propagate it to the GPU. Counted as
    // empty so the stream telemetry stays accurate.
    if (!isValidBrush(nodeData.node->getBrush())) {
        streamStats_.residentEmpty.fetch_add(1, std::memory_order_relaxed);
        return;
    }

    // ── GPU-resident build (the only chunk mesh path) ────────────────────────
    // Only the chunk's flattened SDF neighborhood is sent to the GPU; the
    // compute pass writes Cartesian vertices straight into the packed pools.
    // A scene that cannot flatten its nodes, or a missing compute service, is
    // a hard skip: there is no CPU walker to fall back to.
    Layer* layerObj = scene.findLayer(layer);
    if (!layerObj) return;
    bool handled = false;
    if (IndirectRenderer* ir = indirectForLayer(layer)) {
        OctreeTopologyInput topoInput;
        const Scene::ChunkTopologyStatus status =
            scene.buildChunkTopology(*layerObj, nodeData, chunkLod, version, topoInput);
        if (status == Scene::ChunkTopologyStatus::UpToDate) {
            streamStats_.topologyUpToDate.fetch_add(1, std::memory_order_relaxed);
            handled = true; // this revision is already live on the GPU
        } else if (status == Scene::ChunkTopologyStatus::Ready) {
            streamStats_.topologyReady.fetch_add(1, std::memory_order_relaxed);
            bool published = false;
            handled = buildChunkResident(layer, nid, nodeData, chunkLod, version,
                                         topoInput, *ir, onGeometry, published);
            // Only settle the revision when geometry was actually installed
            // (or the chunk is legitimately empty). A failed build (pool
            // exhausted, walk overflow) must not be recorded as up-to-date:
            // that turned a transient failure into a permanently missing chunk.
            if (handled && published)
                scene.commitChunkTopology(*layerObj, reinterpret_cast<uintptr_t>(nodeData.node), version);
        } else {
            streamStats_.topologyUnavailable.fetch_add(1, std::memory_order_relaxed);
        }
    }

    if (!handled) {
        streamStats_.cpuFallback.fetch_add(1, std::memory_order_relaxed);
        static std::atomic<bool> loggedSkip{false};
        bool expected = false;
        if (loggedSkip.compare_exchange_strong(expected, true)) {
            std::cerr << "[SceneRenderer] chunk skipped: GPU topology unavailable "
                         "(no CPU tessellation fallback exists)\n";
        }
        return;
    }

    // ── Debug overlays (H3, perf report 29) ─────────────────────────────────
    // The SDF-cube and mesh-bounding-box subtree walks are collected by
    // collectDebugForChunk() only when the matching renderer's enabled bit is
    // set (applied from Settings::showSDFDebug / showBoundingBoxes by MyApp, at
    // startup and on toggle). That bit is the ONLY gate: the draw path still
    // checks the settings itself, so gating collection never changes what is
    // drawn. With both overlays off (the default) no walk runs, no per-chunk
    // vector/mutex is built and no per-chunk record is retained.
    collectDebugForChunk(scene, layer, nid, nodeData, poolOverride);
}

// ── H3 (perf report 29): gated debug collection for one chunk ───────────────
// The two blocks are the same walks processNodeLayer has always run; the only
// change is that each is entered only when its renderer's enabled bit is set.
// Shared with MyApp::recollectDebugOverlays (one-shot re-collection when an
// overlay is switched on mid-session) so both paths collect identical cubes.
void SceneRenderer::collectDebugForChunk(Scene& scene, Layer::Id layer, NodeID nid,
                                          OctreeNodeData& nodeData, ThreadPool* poolOverride) {
    const bool collectSdf = debugSDFRenderer && debugSDFRenderer->isEnabled();
    const bool collectBoxes = boundingBoxRenderer && boundingBoxRenderer->isEnabled();
    if (!collectSdf && !collectBoxes) return;

    // M7 (report 29): VULKAN_SETUP_DIAG-only timing. When the env var is off,
    // debugWalkDiag_ is false: no clock reads, no atomics, no output.
    const bool diag = debugWalkDiag_;
    const auto walkStart = diag ? std::chrono::steady_clock::now()
                                : std::chrono::steady_clock::time_point{};
    uint64_t walks = 0;
    uint64_t cubes = 0;
    uint64_t boxes = 0;

    // SDF debug cubes: collected through the SAME node walk as the solid meshes
    // (requestSDFCubes walks the chunk subtree and emits lod==1 nodes that carry a
    // drawable SDF face). Accumulate them for this chunk and publish to the
    // DebugSDFRenderer, which renders them via the terrain IndirectRenderer's
    // folded SDF draw stream.
    Layer* layerObj = scene.findLayer(layer);
    if (!layerObj) return;
    if (collectSdf) {
        std::vector<DebugSDFRenderer::CubeSDF> sdfCubes;
        std::mutex sdfMtx;
        scene.requestSDFCubes(*layerObj, nodeData,
            [&sdfCubes, &sdfMtx, &nodeData](const BoundingCube& cube, const std::array<float, 8>& sdf,
                                 uint8_t /*lod*/, uint /*version*/, uintptr_t /*emittingNodeId*/, uint32_t brushIndex) {
                DebugSDFRenderer::CubeSDF c;
                c.cube = cube;
                c.sdf = sdf;
                c.brushIndex = static_cast<int>(brushIndex);
                // LoD meta for the SDF cull's clipmap band gate (mirrors the solid chunk
                // entry): cellSize = chunk cube side, level = 0-based band rung
                // (chunkLod - 1), base = chunk min corner. The SDF cubes are
                // emitted at the chunk's finest surface rung, but the gate
                // selects the rung by the CHUNK's LoD so parent/child chunk SDF
                // cubes never overlap.
                c.cellSize = nodeData.cube.getLengthX();
                c.level    = static_cast<int>(nodeData.node->getChunkLod()) - 1;
                c.base     = nodeData.cube.getMin();
                std::lock_guard<std::mutex> lk(sdfMtx);
                sdfCubes.push_back(std::move(c));
            }, poolOverride);
        debugSDFRenderer->updateCubesForChunk(nid, sdfCubes);
        ++walks;
        cubes = sdfCubes.size();
    }

    // Mesh bounding boxes: collected through the SAME node walk as the solid
    // meshes (requestBoundingBoxes walks the chunk subtree and emits every
    // surface node whose ladder level equals its chunk LoD, so the debug overlay
    // shows all node boxes at the chunk's current resolution, not one chunk-sized
    // box). Accumulate them per chunk and publish to the bounding-box renderer,
    // which renders them via the terrain IndirectRenderer's folded bbox stream.
    if (collectBoxes) {
        std::vector<DebugCubeRenderer::CubeWithColor> bbCubes;
        std::mutex bbMtx;
        scene.requestBoundingBoxes(*layerObj, nodeData,
            [&bbCubes, &bbMtx, layer, &nodeData, this](const BoundingCube& cube) {
                DebugCubeRenderer::CubeWithColor c;
                c.cube = BoundingBox(cube.getMin(), cube.getMax());
                c.color = (layerRendererType(layer) == LayerRendererType::Water)
                    ? glm::vec3(0.0f, 0.5f, 1.0f)
                    : glm::vec3(0.0f, 1.0f, 0.0f);
                // LoD meta for the bbox cull's clipmap band gate (mirrors the solid
                // chunk entry): cellSize = node cube side, level = 0-based band
                // rung (chunkLod - 1), base = chunk min corner.
                c.cellSize = cube.getLengthX();
                c.level    = static_cast<int>(nodeData.node->getChunkLod()) - 1;
                c.base     = nodeData.cube.getMin();
                std::lock_guard<std::mutex> lk(bbMtx);
                bbCubes.push_back(std::move(c));
            }, poolOverride);
        boundingBoxRenderer->setBoundingBoxesForChunk(nid, bbCubes);
        ++walks;
        boxes = bbCubes.size();
    }

    if (diag) {
        const double us = std::chrono::duration<double, std::micro>(
            std::chrono::steady_clock::now() - walkStart).count();
        dbgWalks_.fetch_add(walks, std::memory_order_relaxed);
        dbgWalkCubes_.fetch_add(cubes, std::memory_order_relaxed);
        dbgWalkBoxes_.fetch_add(boxes, std::memory_order_relaxed);
        dbgWalkTotalUs_.fetch_add(static_cast<uint64_t>(us), std::memory_order_relaxed);
        dbgWalkWindowUs_.fetch_add(static_cast<uint64_t>(us), std::memory_order_relaxed);
        dbgWalkWindowWalks_.fetch_add(walks, std::memory_order_relaxed);
        // One "chunk" per collection; a full table every 256 chunks plus the
        // final flush at shutdown. Off the normal log path by construction.
        const uint32_t chunks = dbgWalkChunks_.fetch_add(1, std::memory_order_relaxed) + 1;
        if ((chunks % 256u) == 0) logDebugWalkStats(false);
    }
}

// M7 (report 29): one [setup-diag] line with the cumulative walk cost and the
// last window's cost. Called from a worker at every 256th chunk and once from
// cleanup() (force) so a partial final window is never lost. No-op when
// VULKAN_SETUP_DIAG is off.
void SceneRenderer::logDebugWalkStats(bool force) {
    if (!debugWalkDiag_) return;
    if (!force && dbgWalkChunks_.load(std::memory_order_relaxed) == 0) return;
    const uint64_t windowUs = dbgWalkWindowUs_.exchange(0, std::memory_order_relaxed);
    const uint64_t windowWalks = dbgWalkWindowWalks_.exchange(0, std::memory_order_relaxed);
    const uint64_t totalUs = dbgWalkTotalUs_.load(std::memory_order_relaxed);
    std::cout << "[setup-diag] debug-walks chunks=" << dbgWalkChunks_.load(std::memory_order_relaxed)
              << " walks=" << dbgWalks_.load(std::memory_order_relaxed)
              << " sdfCubes=" << dbgWalkCubes_.load(std::memory_order_relaxed)
              << " bboxBoxes=" << dbgWalkBoxes_.load(std::memory_order_relaxed)
              << " totalMs=" << (totalUs / 1000.0)
              << " lastWindowMs=" << (windowUs / 1000.0)
              << " lastWindowWalks=" << windowWalks
              << std::endl;
}

size_t SceneRenderer::getTransparentModelCount() {
    std::lock_guard<std::mutex> lock(layerStatesMutex_);
    size_t total = 0;
    for (size_t i = 0; i < layerStates_.size(); ++i) {
        if (!layerStates_[i]) continue;
        if (layerRendererType(static_cast<Layer::Id>(i)) != LayerRendererType::Water) continue;
        total += layerStates_[i]->chunks.size();
    }
    return total;
}

void SceneRenderer::initSSRSamplers(VulkanApp* app) {
    if (!app) return;
    if (ssrColorSampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        ci.magFilter = VK_FILTER_LINEAR;
        ci.minFilter = VK_FILTER_LINEAR;
        ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.maxLod = 0.0f;
        if (vkCreateSampler(app->getDevice(), &ci, nullptr, &ssrColorSampler) != VK_SUCCESS) {
            ssrColorSampler = VK_NULL_HANDLE;
        } else {
            app->resources.addSampler(ssrColorSampler, "SceneRenderer: ssrColorSampler");
        }
    }
    if (ssrDepthSampler == VK_NULL_HANDLE) {
        VkSamplerCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        ci.magFilter = VK_FILTER_NEAREST;
        ci.minFilter = VK_FILTER_NEAREST;
        ci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        ci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ci.maxLod = 0.0f;
        if (vkCreateSampler(app->getDevice(), &ci, nullptr, &ssrDepthSampler) != VK_SUCCESS) {
            ssrDepthSampler = VK_NULL_HANDLE;
        } else {
            app->resources.addSampler(ssrDepthSampler, "SceneRenderer: ssrDepthSampler");
        }
    }
}

void SceneRenderer::destroySSRSamplers(VulkanApp* app) {
    if (!app) return;
    VkDevice device = app->getDevice();
    if (ssrColorSampler != VK_NULL_HANDLE) {
        if (app->resources.removeSampler(ssrColorSampler))
            vkDestroySampler(device, ssrColorSampler, nullptr);
        ssrColorSampler = VK_NULL_HANDLE;
    }
    if (ssrDepthSampler != VK_NULL_HANDLE) {
        if (app->resources.removeSampler(ssrDepthSampler))
            vkDestroySampler(device, ssrDepthSampler, nullptr);
        ssrDepthSampler = VK_NULL_HANDLE;
    }
}

void SceneRenderer::writeSSRBindings(VulkanApp* app) {
    if (!app || !solidRenderer) return;
    if (ssrColorSampler == VK_NULL_HANDLE || ssrDepthSampler == VK_NULL_HANDLE) return;
    const uint32_t nsrc = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    if (nsrc == 0) return;
    DescriptorWriter writer(app->getDevice());
    auto bind = [&](VkDescriptorSet ds, uint32_t slot) {
        if (ds == VK_NULL_HANDLE) return;
        // Set `slot` renders into slot `slot`'s solid images; sample the
        // previous frame's images, which live in (slot - 1) mod nsrc.
        const uint32_t src = (slot + nsrc - 1u) % nsrc;
        VkImageView c = solidRenderer->getColorView(src);
        VkImageView d = solidRenderer->getDepthView(src);
        if (c == VK_NULL_HANDLE || d == VK_NULL_HANDLE) return;
        writer.writeImage(ds, 19, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          ssrColorSampler, c, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writer.writeImage(ds, 20, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                          ssrDepthSampler, d, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    };
    for (size_t fi = 0; fi < app->getMainDescriptorSetCount(); ++fi)
        bind(app->getMainDescriptorSetForFrame(static_cast<uint32_t>(fi)), static_cast<uint32_t>(fi));
    // Keep the static set valid too (it may be bound by passes that don't touch
    // bindings 19/20; slot 0 views are always a legal image).
    bind(app->getStaticDescriptorSet(), 0);
    writer.flush();
}

