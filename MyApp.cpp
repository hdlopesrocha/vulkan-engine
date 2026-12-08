// Standard library includes first
#include <iostream>
#include <memory>
#include <optional>
#include <vector>
#include <algorithm>
#include <chrono>
#include <string>
#include <stdexcept>
#include <mutex>
#include <cmath>
#include <thread>
#include <filesystem>
#include <cstring>
#include <cstdlib>
#include <atomic>
#include <array>
#include <condition_variable>
#include <deque>
#include <future>
#include <unordered_set>
#include <shared_mutex>
#include <sstream>
#include <cstdint>
#include <cctype>
#include <cstdio>
#include <zlib.h>
#include <sys/resource.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <vulkan/vulkan.h>
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>

#include "vulkan/ubo/UniformObject.hpp"
#include "vulkan/ubo/SkyUniform.hpp"
#include "vulkan/core/VulkanApp.hpp"
#include "vulkan/includes/debug/DebugMode.hpp"
#include "vulkan/streaming/PublishTarget.hpp"
#include "vulkan/renderer/SceneRenderer.hpp"
#include "vulkan/renderer/SceneDescriptorLayout.hpp"
#include "vulkan/renderer/SceneQueues.hpp"
#include "vulkan/renderer/RendererUtils.hpp"
#include "scenes/LocalScene.hpp"
#include "utils/OctreeRaymarchTable.hpp"
#include "utils/GrassPlacement.hpp"
#include "utils/LandBrush.hpp"
#include "sdf/core/SDF.hpp"
#include "math/geometry/BoundingCube.hpp"
#include "painters/brush/SvgBrush.hpp"
#include "sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "sdf/primitives/SvgShape.hpp"
#include "utils/BlenderExport.hpp"
#include "scenes/SceneMaterialTable.hpp"
#include "scenes/SceneMaterialGroups.hpp"
#include "scenes/SceneVegetationRules.hpp"
#include "math/NoiseFieldCpu.hpp"
#include "materials/MaterialMixEvaluator.hpp"
#include "vegetation/MaterialVegetationContext.hpp"
#include "vegetation/VegetationDistribution.hpp"
#include "vulkan/resources/MaterialMixManager.hpp"
#include "utils/LayerFoliage.hpp"
#include "scenes/RemoteScene.hpp"
#include "widgets/SettingsWidget.hpp"
#include "weather/CloudSettings.hpp"
#include "weather/SkySettings.hpp"
#include "weather/WeatherSystem.hpp"
#include "widgets/weather/WeatherWidget.hpp"
#include "widgets/PhysicsWidget.hpp"
#include "widgets/GraphicsQualityWidget.hpp"
#include "widgets/RenderTargetsWidget.hpp"
#include "widgets/ImpostorWidget.hpp"
#include "widgets/FoliageWidget.hpp"
#include "models/tree/TreeParameters.hpp"
#include "models/tree/foliage/FoliageSystem.hpp"
#include "vulkan/renderer/foliage/FoliageRenderer.hpp"
#include "services/ImpostorService.hpp"
#include "widgets/TextureMixerWidget.hpp"
#include "widgets/TextureViewerWidget.hpp"
#include "services/VideoTextureService.hpp"
#include "widgets/VideoTextureWidget.hpp"
#include "widgets/CameraWidget.hpp"
#include "events/ControllerManager.hpp"
#include "widgets/ControllerParametersWidget.hpp"
#include "widgets/GamepadWidget.hpp"
#include "widgets/VulkanResourcesManagerWidget.hpp"
#include "widgets/QueueTimelineWidget.hpp"
#include "widgets/RaymarchWidget.hpp"
#include "widgets/GrassWidget.hpp"
#include "widgets/StatsOverlay.hpp"
#include "widgets/StatsOverlayData.hpp"
#include "widgets/TestSceneWidget.hpp"
#include "widgets/TreeWidget.hpp"
#include "utils/TreeShapeCatalog.hpp"
#include "sdf/types/SdfScene.hpp"
#include "widgets/OctreeExplorerWidget.hpp"
#include "widgets/Brush3dWidget.hpp"
#include "widgets/BrushInterpolationWidget.hpp"
#include "widgets/LayersWidget.hpp"
#include "widgets/MusicWidget.hpp"
#include "widgets/components/FilePicker.hpp"
#include "sdf/operations/AddSignedDistanceOperation.hpp"
#include "sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "sdf/operations/PaintSignedDistanceOperation.hpp"
#include "sdf/operations/SweepSignedDistanceFunction.hpp"
#include "sdf/operations/InterpolatedDistanceFunction.hpp"
#include "sdf/composition/CompositeBrushCompiler.hpp"
#include "sdf/composition/CompositeBrushSdf.hpp"
#include "app/BenchCameraController.hpp"
#include "app/BlenderExportController.hpp"
#include "app/DropletController.hpp"
#include "app/GpuProfiler.hpp"
#include "app/ImGuiTheme.hpp"
#include "app/SingleInstanceLock.hpp"
#include "scenes/SceneDebugOverlayController.hpp"
#include "scenes/LoadContext.hpp"
#include "scenes/LoadOptions.hpp"
#include "scenes/MusicAudioFrame.hpp"
#include "scenes/SceneHost.hpp"
#include "scenes/SceneManager.hpp"
#include "scenes/SceneType.hpp"
#include "scenes/SceneTypeRegistry.hpp"
#include "scenes/SceneWindowLayout.hpp"
#include "scenes/SceneMaterialController.hpp"
#include "scenes/GlobalTrees.hpp"
#include "scenes/BiomeTreeCache.hpp"
#include "vulkan/renderer/sceneview/SceneViewRenderer.hpp"
#include "scenes/MainSceneLoader.hpp"
#include "scenes/LisbonLoader.hpp"
#include "utils/TreeBiomeFamily.hpp"
#include "scenes/TestSceneLoader.hpp"
#include "scenes/MusicSceneLoader.hpp"
#include "scenes/PatternTestLoader.hpp"
#include "scenes/BlendTestLoader.hpp"
#include "scenes/DisplacementTestLoader.hpp"
#include "space/UniqueChangeCollector.hpp"
#include "space/OctreeFile.hpp"
#include "types/BootStage.hpp"
#include "types/SecondarySdfPattern.hpp"
#include "types/Settings.hpp"
#include "types/WaterSettings.hpp"
#include "utils/GraphicsSettingsCommand.hpp"
#include "math/WindFieldCpu.hpp"
#include "math/FbmParams.hpp"
#include "widgets/WidgetManager.hpp"
#include "widgets/RadialMenu.hpp"
#include "math/Camera.hpp"
#include "math/Light.hpp"
#include "events/EventManager.hpp"
#include "events/KeyboardPublisher.hpp"
#include "events/GamepadPublisher.hpp"
#include "events/NunchukPublisher.hpp"
#include "events/MousePublisher.hpp"
#include "events/CameraMovedEvent.hpp"
#include "events/CloseWindowEvent.hpp"
#include "events/ToggleFullscreenEvent.hpp"
#include "events/ApplyBrushToSceneEvent.hpp"
#include "events/SetBrushTextureEvent.hpp"
#include "events/SetBrushControlEvent.hpp"
#include "events/SetBrushPaintModeEvent.hpp"
#include "events/SetBrushDragModeEvent.hpp"
#include "events/SetBrushHSVEvent.hpp"
#include "events/SetBrushSdfTypeEvent.hpp"
#include "events/SetLightEvent.hpp"
#include "events/SetPageEvent.hpp"
#include "events/SetGraphicsQualityEvent.hpp"
#include "events/RadialMenuHandler.hpp"
#include "vulkan/resources/TextureArrayManager.hpp"
#include "vulkan/resources/MaterialManager.hpp"
#include "world/World.hpp"
#include "vulkan/renderer/DescriptorWriter.hpp"
#include "services/TextureMixer.hpp"
#include "services/OctreeTopologyCompute.hpp"
#include "services/ParticlePhysicsSim.hpp"
#include "server/SceneServer.hpp"
#include "server/AgentApi.hpp"
#include "vulkan/renderer/water/DropletRenderer.hpp"
#include "services/OctreeTopologyTypes.hpp"
#include "space/ThreadPool.hpp"
#include "space/Octree.hpp"

// Build the {onAdded, onDeleted} renderer lambdas for one main-scene space
// (solid or water). Returns the pair of renderer-side lambdas; the caller
// wires them behind a UniqueChangeCollector dedup stage and dispatches on the
// main thread.
std::pair<Octree::OctreeNodeDataHandler, Octree::OctreeNodeDataHandler> build(SceneRenderer* renderer, VulkanApp* app, Scene* scene,
              Layer::Id layer, ThreadPool* genPool, const PublishTarget& target) {

    // Solid/Water terrain is consumed directly by the SDF raymarch table: the
    // octree shape only has to materialize its SDF nodes. No chunk topology
    // pass runs, no vertex/index span is reserved and no VBO/IBO is written
    // for these layers. Video layers keep their dedicated textured renderer.
    Layer* layerObj = scene ? scene->findLayer(layer) : nullptr;
    const bool raymarchOnlyLayer =
        layerObj && layerObj->renderer() != LayerRendererType::Video;

    Octree::OctreeNodeDataHandler onAdded = [renderer, app, scene, layer, genPool, target, raymarchOnlyLayer](const OctreeNodeData& nd) {
        NodeID nid = reinterpret_cast<NodeID>(nd.node);

        if (raymarchOnlyLayer) {
            // Terrain never touches the chunk mesh pools. processNodeLayer()
            // takes its raymarch-only branch: debug overlays plus the
            // disposable CPU surface queued for vegetation placement.
            OctreeNodeData nodeCopy = nd;
            renderer->processNodeLayer(
                *scene, layer, nid, nodeCopy,
                [](Layer::Id, NodeID, const LoDMesh&) {},
                genPool);
            return;
        }

        ChunkManager::ChunkId cid = static_cast<ChunkManager::ChunkId>(nid);

        // SDF debug cubes are collected inside SceneRenderer::processNodeLayer
        // via scene.requestSDFCubes (mirrors the solid mesh walk) — no separate
        // marker pass needed here.
        // Phase 1: mark dirty and begin build IMMEDIATELY when the octree
        // change is detected (before tessellation is dispatched to the
        // worker pool). This transitions Clean → Queed → BuildingCPU.
        if (renderer->world()) {
            renderer->world()->chunkManager().markDirty(cid, nd.node->version);
            renderer->world()->chunkManager().beginBuild(cid);
        }

        OctreeNodeData nodeCopy = nd;
        // Single-mesh handler: each chunk emits exactly one LoDMesh and it is
        // queued as its own entry — the consumer publishes it into the chunk's
        // stable slot.
        renderer->processNodeLayer(*scene, layer, nid, nodeCopy,
            [renderer, cid, nodeCopy, target](Layer::Id layer_, NodeID nid_, const LoDMesh& lodMesh) {
                // Every published chunk is GPU-resident. There is no host-side
                // vertex mirror; an invalidation without a live slot is dropped.
                if (lodMesh.gpuSlot == UINT32_MAX) {
                    return;
                }
                // lodMesh.lod is the 0-based band level (chunkLod - 1); the
                // stored chunkLod is 1-based. finishBuild only when the mesh is
                // the added node's own rung.
                if (nodeCopy.node->getChunkLod() == lodMesh.lod + 1) {
                    // Phase 3: tessellation complete on a worker thread. The
                    // chunk mesh is complete; only the octree version is
                    // tracked here — GPU data goes through slots.
                    if (renderer->world()) {
                        renderer->world()->chunkManager().finishBuild(cid, lodMesh.version);
                    }
                }
                // Phase 4: Queue for main-thread GPU upload. The map is keyed
                // by the emitting octree node id (one entry per octree node;
                // pushing again for the same node overwrites in place, so the
                // last tessellation result wins).
                std::lock_guard<std::mutex> lock(target.queueMutex);
                target.meshData[nid_] = {layer_, nid_, lodMesh, nodeCopy};
            },
            genPool);
    };

    Octree::OctreeNodeDataHandler onDeleted = [renderer, app, scene, target, raymarchOnlyLayer](const OctreeNodeData& nd) {
        NodeID nid = reinterpret_cast<NodeID>(nd.node);

        if (raymarchOnlyLayer) {
            // No chunk slot/dedup record exists for an SDF-only terrain node;
            // just drop any retained debug-overlay records for its address.
            if (renderer->debugCubeRenderer) renderer->debugCubeRenderer->removeCubeForNode(nid);
            if (renderer->debugSDFRenderer) renderer->debugSDFRenderer->removeCubesForNode(nid);
            return;
        }

        // Forget the node's tessellation dedupe record: the node memory may be
        // reused, and a stale entry would suppress re-tessellation of the new
        // occupant.
        if (auto* ls = dynamic_cast<LocalScene*>(scene)) {
            ls->noteDeletedNode(static_cast<uintptr_t>(nid));
        }

        if (renderer->world()) {
            // One slot per chunk: defer the chunk's single slot until its
            // matching re-publish completes (or it ages out in
            // processPendingMeshes). Don't free immediately — the octree node
            // is reused on edit (same NodeID), so republishing the chunk
            // updates the slot in place and consumes this entry.
            const ChunkManager::ChunkId base = static_cast<ChunkManager::ChunkId>(nid);
            uint32_t sidx = renderer->world()->chunkManager().getSlotIndex(base);
            if (sidx == UINT32_MAX) {
                // Coarse ancestor cells are not tracked by the ChunkManager
                // (only frontier chunks are); resolve their slot through the
                // scene chunk map recorded at publish time.
                std::lock_guard<std::recursive_mutex> lock(target.chunksMutex);
                auto it = target.chunks.find(nid);
                if (it != target.chunks.end()) {
                    sidx = it->second.meshId;
                    target.chunks.erase(it);
                }
            }
            if (sidx != UINT32_MAX) {
                target.deferredSlots[nid] = {sidx, app->getCurrentFrame()};
            }
            renderer->world()->chunkManager().removeChunk(base);
            if (renderer->debugCubeRenderer) renderer->debugCubeRenderer->removeCubeForNode(nid);
            if (renderer->debugSDFRenderer) renderer->debugSDFRenderer->removeCubesForNode(nid);
            if (renderer->sdfRenderer) {
                renderer->sdfRenderer->removeLavaChunk(static_cast<uintptr_t>(nid));
            }
            return;
        }
    };
    return { onAdded, onDeleted };
}

// ── Setup-phase voice alerts ──────────────────────────────────────────────
// Each setup step below announces itself through the shared alert queue in
// sounds/ once it has completed: enqueue synchronously on sounds/play.sh
// (queue order == call order) and leave playback to a detached drainer. This
// is the same queue and script the Makefile alerts use, so app and build
// voices serialize instead of overlapping. No-op when the sounds folder is
// missing (e.g. a standalone copy of bin/).
static void playSetupAlert(const char* name) {
    namespace fs = std::filesystem;
    static const fs::path script = [] {
        std::error_code ec;
        for (const char* candidate : {"../sounds/play.sh", "sounds/play.sh"})
            if (fs::exists(candidate, ec)) return fs::weakly_canonical(candidate, ec);
        return fs::path{};
    }();
    if (script.empty()) return;

    const fs::path sound = script.parent_path() / (std::string(name) + ".mp3");
    std::string cmd = "sh '" + script.string() + "' --enqueue '" + sound.string() + "'";
    cmd += " </dev/null >/dev/null 2>&1; nohup sh '" + script.string()
         + "' --drain </dev/null >/dev/null 2>&1 &";
    // Best-effort: a failed spawn must not affect startup, but keep the result
    // checked so a broken sounds/ script is at least visible in the log.
    const int spawnResult = std::system(cmd.c_str());
    if (spawnResult != 0) {
        std::cerr << "[Alert] failed to enqueue sound '" << name
                  << "' (system returned " << spawnResult << ")\n";
    }
}

// Linear-interpolation percentile (p in 0..100) over a copy of `values`;
// empty input returns 0. Only the shutdown [Bench] summary calls it (T9), so
// the copy and the O(n log n) sort never touch the per-frame record path.
static double percentile(std::vector<double> values, double p) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    if (values.size() == 1) return values.front();
    const double rank = static_cast<double>(values.size() - 1) * (p / 100.0);
    const size_t low = static_cast<size_t>(std::floor(rank));
    const size_t high = static_cast<size_t>(std::ceil(rank));
    if (low == high) return values[low];
    return values[low] +
           (values[high] - values[low]) * (rank - static_cast<double>(low));
}

class MyApp : public VulkanApp, public IEventHandler, public scene::SceneHost {
public:
    // ── S1 staged bring-up ────────────────────────────────────────────────
    // setupStep() advances exactly one entry per frame. Long steps start
    // asynchronous work (texture decode/upload, the four renderer groups) and
    // return; the matching Poll step is retried until the futures are ready.
    BootStage bootStage = BootStage::Env;
    bool setupDiag_ = false;
    std::chrono::steady_clock::time_point setupDiagLast_{};
    std::chrono::steady_clock::time_point bootStart_{};
    // Async texture load started by setupTexturesBegin(). The future returns
    // the number of loaded layers; it is polled, never waited on, by the boot
    // loop so the window keeps presenting frames while 5*N maps decode/upload.
    std::future<size_t> textureLoadFuture_;
    std::vector<TextureTriple> textureTriplesForLoad_;
    uint32_t textureLayerCount_ = 0;
    // Set by abortSetup() so a Quit during the texture stage stops starting new
    // decode batches/uploads; the worker returns the layers completed so far.
    std::atomic<bool> textureLoadCancel_{false};

    // ── Scene documents/content build ────────────────────────────────────
    // SceneManager owns the tabs, their worlds/cameras and the background
    // content thread. The app keeps only the GPU-side streaming counters and
    // mirrors the active tab into `world`/`camera` for the existing render
    // path.
    std::atomic<bool> contentStreaming_{false};
    std::atomic<bool> sceneDispatchRunning_{false};
    std::atomic<uint32_t> contentChunksExpected_{0};
    Settings settings;
    // Last grass mode applied to the renderers; the mode selector only
    // pushes on change so the Grass/Impostors widget toggles are not
    // overridden every frame.
    Settings::GrassMode appliedGrassMode = Settings::GrassMode::None;
    SceneRenderer * sceneRenderer = nullptr;
    // Octree SDF raymarch table (the ONLY terrain geometry path). Rebuilt on
    // a debounce when the layered scene changes and uploaded into the current
    // frame slot on revision change.
    OctreeRaymarchTable raymarchTable_;
    // Worker-side ping-pong table. The render thread never touches this while
    // a build future is in flight; the completed build is swapped into
    // raymarchTable_ at the frame boundary, so the old table's capacity is
    // reused by the next build.
    OctreeRaymarchTable raymarchBuildTable_;
    uint64_t raymarchTableVersion_ = 0;

    // One immutable bucket payload. Kept behind a shared_ptr so the published
    // set can be captured by a worker and merged without copying the 400k
    // sample vectors; a merge only copies the bucket records (shared_ptr).
    struct VegetationBucketData {
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<int> brushes;
    };
    struct VegetationBucket {
        uint64_t nid = 0;
        // Integer 512 m chunk coordinate. Deterministic replacement/merge key;
        // `nid` is the existing spatial hash derived from it and stays the
        // renderer chunk id.
        std::array<int32_t, 3> chunk{{0, 0, 0}};
        std::shared_ptr<const VegetationBucketData> data;
    };
    struct RaymarchBuildResult {
        bool ok = false;
        uint64_t generation = 0;
        double buildMs = 0.0;
        RaymarchBuildMode mode = RaymarchBuildMode::Full;
        size_t dirtyBuckets = 0;
        // Stage 1 result: the built table plus an immutable copy the stage-2
        // grass worker can read while the render thread publishes the table.
        std::shared_ptr<const OctreeRaymarchTable> sampleTable;
        std::shared_ptr<const std::vector<VegetationBucket>> previousSamples;
        RaymarchDirtyRegion dirty;
        bool scoped = false;
    };
    struct RaymarchSamplesResult {
        uint64_t generation = 0;
        double sampleMs = 0.0;
        size_t totalSamples = 0;
        size_t grassPatches = 0;
        size_t sampledPatches = 0;
        size_t dirtyBuckets = 0;
        size_t replacedBuckets = 0;
        size_t bucketCount = 0;
        bool reusedPrevious = false;
        std::shared_ptr<const std::vector<VegetationBucket>> buckets;
    };
    struct PendingRaymarchSamples {
        std::shared_ptr<const OctreeRaymarchTable> table;
        std::shared_ptr<const std::vector<VegetationBucket>> previous;
        RaymarchDirtyRegion dirty;
        uint64_t generation = 0;
        bool scoped = false;
    };
    std::future<RaymarchBuildResult> raymarchBuildFuture_;
    // Stage 2: grass sampling runs after the table revision is already
    // published/uploaded, so the terrain does not wait ~2 s for 404k samples.
    // At most one sampling job runs; a newer table replaces the pending job.
    std::future<RaymarchSamplesResult> raymarchSamplesFuture_;
    std::unique_ptr<PendingRaymarchSamples> raymarchPendingSamples_;
    uint64_t raymarchBuildGeneration_ = 0;
    // Immutable published sample set: the worker captures this snapshot and
    // returns a merged set; publish only swaps the shared_ptr.
    std::shared_ptr<const std::vector<VegetationBucket>> raymarchSamples_;
    size_t raymarchSampleTotal_ = 0;
    size_t raymarchGrassPatches_ = 0;
    size_t raymarchSampledPatches_ = 0;
    // Dirty layer/AABB recorded at the paint funnel and consumed by the next
    // table build. Multiple layers (or a whole-layer edit such as undo/live
    // terrain expansion) coalesce into an invalid/wholeLayer region.
    RaymarchDirtyRegion raymarchDirtyRegion_;
    // True when the next build must walk every layer (initial build, scene
    // load, layer-list change, or two layers edited before one revision).
    bool raymarchFullRebuild_ = true;
    // Accumulated cloud wind displacement (world metres): integrated on the
    // host from the shared wind field's ambient fBm velocity so the cloud
    // pattern travels with the wind (SkyUniform::cloudWindDrift).
    glm::vec2 cloudWindDrift_{0.0f};
    uint64_t raymarchLayerSignature_ = 0;
    bool raymarchSignaturePrimed_ = false;
    bool raymarchDirty_ = false;
    float raymarchDirtyTime_ = 0.0f;
    // First-build grace: when the app-global forest is still generating or
    // waiting for its main-thread publish, a table built now would be
    // terrain-only and immediately rebuilt when the trees attach. Wait up to
    // 3 s for the publish so the first full revision is the only one.
    float raymarchFirstBuildWait_ = 0.0f;
    // Per-layer real/impostor hand-off state (myApp::updateTreeRealLayer).
    // Keyed by Layer::Id; only layers carrying a baked impostor have an entry.
    std::unordered_map<Layer::Id, bool> impostorRealVisible_;
    uint64_t foliageAssetSignature_ = 0;
    bool foliageSettingsDirty_ = true;
    struct FoliageLayerRange {
        Layer::Id layer = -1;
        uint32_t count = 0;
    };
    // Per-layer card ranges in the flat FoliageRenderer instance buffer, in
    // scene layer order. The forest is appended last, so a hidden tail can be
    // removed with one visible-instance count.
    std::vector<FoliageLayerRange> foliageLayerRanges_;
    // Scene render queues are owned by the generic VulkanApp framework via its
    // SceneQueues member (forward-declared, created and configured below in
    // setup()). MyApp no longer duplicates them; the getXxxQueue() forwarders on
    // VulkanApp delegate to SceneQueues, keeping this class free of scene-staging
    // boilerplate.
    World * world = nullptr;
    // Remote scene (rendering the chunk-streaming server). Set at startup:
    // MyApp tries the WebSocket first and falls back to the local octrees
    // when it is unreachable. Owned here; World::activeScene() decides which
    // scene the renderer consumes.
    std::unique_ptr<RemoteScene> remoteScene;
    bool useRemote = false;
    // "host:port" of the chunk server. Overridable via --remote=HOST:PORT,
    // env VULKAN_REMOTE=HOST:PORT; --local (or VULKAN_REMOTE=off) skips the
    // connection attempt entirely.
    std::string remoteEndpoint = "127.0.0.1:8080";
    bool remoteDisabled = false;
    std::shared_ptr<Brush3dWidget> brush3dWidget;
    std::shared_ptr<BrushInterpolationWidget> brushInterpolationWidget;
    bool brushInterpolationWasEnabled_ = false;
    // Shared brush entries edited by Brush3dWidget (owned by MyApp)
    Brush3dManager brushManager;
    // Cached sweep start position so applyBrushToScene uses the same pair as the preview
    glm::vec3 cachedSweepStart = glm::vec3(0.0f);
    // Same, for the interpolation target's independent sweep trail.
    glm::vec3 cachedTargetSweepStart_ = glm::vec3(0.0f);
    // Compiled recursive composition, cached by the CPU model's revision.
    // Rebuilt and re-uploaded only when the authoritative composition changes.
    CompiledCompositeBrush cachedComposite_;
    uint64_t cachedCompositeRevision_ = 0;

    // ── Brush undo history (per layer) ─────────────────────────────────────
    // The layer's octree is a pure result of its base scene plus the brushes
    // applied to it. We keep one compressed snapshot of that base (taken
    // before the first brush on the layer) and the ordered brush events. Undo
    // restores the base and replays the remaining events, so overlapping
    // add/remove/paint strokes are reproduced exactly instead of trying to
    // invert a non-invertible SDF edit.
    struct BrushHistoryEvent {
        BrushEntry entry;
        glm::vec3 sweepStart = glm::vec3(0.0f);
        double timestamp = 0.0;
        glm::vec3 boundsCenter = glm::vec3(0.0f);
        float boundsRadius = 0.0f;
    };
    struct LayerBrushHistory {
        bool hasBase = false;
        std::vector<uint8_t> baseSnapshot;  // zlib-compressed OctreeFile stream
        uint64_t baseRawBytes = 0;
        std::vector<BrushHistoryEvent> events;
    };
    std::vector<LayerBrushHistory> brushHistories;
    bool undoReplaying = false;
    bool undoKeyWasDown = false;
    // Timestamp slots (12 intervals x 2). Owner CB in brackets; each CB
    // resets only its own slots so cross-queue reset/write races stay
    // impossible:
    //   0/1 .. 4/5 spare (legacy shadow/cull/brush; written by no pass)
    //   6/7 depth prepass [solid]   8/9 sky [solid]   10/11 solid draw [solid]
    //   12/13 vegetation [veg]      14/15 water [water]
    //   16/17 postprocess [main]    18/19 imgui [main]
    //   20/21 RT dispatch [water]   22/23 SDF engine [sdf]
    app::GpuProfiler profiler_;
    bool profilingEnabled = true;
    // SDF march counters (opt-in, set=1 binding 10): fragment atomics gated by
    // SdfRenderer::setProfileCounters; read back with a 3-frame slot latency.
    bool sdfProfilingEnabled_ = false;
#ifdef DEBUG
    uint32_t vramWatchdogCounter_ = 0;
#endif
    UniformObject uboStatic = {};
    // H8 (perf report 22): equirect sky cache. The offscreen sky is
    // view-independent (SkyRendererEquirect.frag reads only SkyUniform + light
    // direction/elevation), so it is re-rendered only when those inputs
    // change; otherwise the previous frame's image stays valid and the task
    // submits nothing, advancing tlSky with a host signal instead. Force the
    // first N frames (the offscreen target is empty until then) and any
    // swapchain-resize recreation.
    static constexpr uint32_t SKY_CACHE_WARMUP = 3; // frames in flight
    // The signature covers every SkySettings / CloudSettings input the
    // equirect probe reads (incl. night colours, the star photo, the moon and
    // the sun colour/intensity) plus the quantised cloud clock. 96 floats with
    // the unused tail zeroed.
    static constexpr size_t SKY_SIG_SIZE = 96;
    uint32_t skyRenderRuns = 0;          // frames actually rendered so far
    float skySig[SKY_SIG_SIZE] = {};     // last rendered input signature (sky + clouds + quantized time)
    bool skySigValid = false;            // skySig holds a rendered frame's values
    // Guards skySig/skySigValid/skyRenderRuns: the render task commits them
    // from a worker thread after its command buffer begins (see below).
    std::mutex skySigMutex;
    std::shared_ptr<SettingsWidget> settingsWidget;
    std::shared_ptr<WeatherWidget> weatherWidget;
    std::shared_ptr<GraphicsQualityWidget> graphicsQualityWidget;
    std::shared_ptr<RenderTargetsWidget> renderTargetsWidget;
    std::shared_ptr<ImpostorService> impostorService;
    std::shared_ptr<ImpostorWidget> impostorWidget;
    std::shared_ptr<FoliageWidget> foliageWidget;
    std::shared_ptr<TextureMixerWidget> textureMixerWidget;
    std::shared_ptr<TextureViewerWidget> textureViewer;
    std::shared_ptr<CameraWidget> cameraWidget;
    ControllerManager controllerManager;
    std::shared_ptr<ControllerParametersWidget> controllerParametersWidget;
    std::shared_ptr<GamepadWidget> gamepadWidget;
    std::shared_ptr<VulkanResourcesManagerWidget> vulkanResourcesManagerWidget;
    std::shared_ptr<QueueTimelineWidget> queueTimelineWidget;
    // Generic SDF volumes UI (SDF fire is always on; anchors stream in
    // from lava chunks, so no CPU scene mirror lives here). The ray
    // marching widget covers the generic traversal plus the fire and
    // smoke shapes, which are just SDF primitives inside the renderer.
    std::shared_ptr<RaymarchWidget> raymarchWidget;
    std::shared_ptr<GrassWidget> grassWidget;
    std::shared_ptr<TestSceneWidget> testSceneWidget;
    // Generated-tree editor: live space-colonization parameters, applied as an
    // in-place TestScene rebuild with the camera kept where the user put it.
    std::shared_ptr<TreeWidget> treeWidget;
    app::StatsOverlay statsOverlay_;
    std::shared_ptr<MusicWidget> mp3Widget;
    std::shared_ptr<OctreeExplorerWidget> octreeExplorerWidget;
    std::shared_ptr<class LayersWidget> layersWidget;
    std::shared_ptr<RadialMenu> radialMenu;
    std::unique_ptr<RadialMenuHandler> radialMenuHandler;
    WidgetManager widgetManager;
    FilePicker scenePicker_{"Scene File Picker", ".scene"};
    FilePicker blenderPicker_{"Blender Export Picker", ".blend"};
    char blenderExportBuf_[512] = "octree.blend";
    // Snapshot shown by the result modal (the controller clears its pending
    // status once transferred).
    blender_export::Stats blenderExportStatsCopy_;
    // Background Blender export (utils/BlenderExport). The worker walks the
    // octree under shared locks; brush edits (unique lock) wait for it.
    app::BlenderExportController blenderExport_;
    uint32_t loadedTextureLayers = 0;
    // The startup texture triple list, retained so a resolution-tier change
    // can re-upload the same content (perf report 23 C1).
    std::vector<SceneTextureTriple> textureTriples_;

    // Global texture arrays and material manager (moved from SceneRenderer)
    TextureArrayManager textureArrayManager = TextureArrayManager();
    MaterialManager materialManager = MaterialManager();
    // Hierarchical material groups + two-level mixers. Built from the scene
    // material table, uploaded once through MaterialMixManager; changing a
    // mixer edits the tiny GPU tables and never rebuilds octree geometry.
    MaterialMixLibrary materialMixLibrary;
    MaterialMixManager materialMixManager;
    // CPU twin of the mixing tables for vegetation distribution and tests.
    // The noise field is generated from the same seed/settings as the GPU
    // array, so placement masks agree with the rendered surface.
    NoiseFieldCpu vegetationNoise_;
    std::unique_ptr<MaterialMixEvaluator> vegetationMixEvaluator_;
    VegetationDistribution vegetationDistribution_;
    std::unique_ptr<MaterialVegetationContext> vegetationContext_;

    // Texture editing / UI helpers
    std::shared_ptr<TextureMixer> textureMixer;
    // Video textures: every loaded clip owns a slot of the dedicated video
    // texture array; materials of kind Video reference that slot through
    // textureIndex and are rendered by the video layer. Decoding is
    // asynchronous (one worker per clip) and the render loop never waits.
    std::shared_ptr<VideoTextureService> videoTextureService;
    std::shared_ptr<VideoTextureWidget> videoTextureWidget;
    int videoCubeMaterialIndex = -1;   // material used by MainSceneLoader's video cube
    int sdfGivenMaterialIndex = -1;    // material used by MainSceneLoader's SdfGiven cube
    // S3: one topology service per scene layer. Each lane owns its input
    // buffers, descriptor set and submission slot; getGlobal() binds each
    // layer worker to one lane, removing the old process-wide mutex convoy.
    std::vector<std::shared_ptr<OctreeTopologyCompute>> octreeTopologyLanes;
    // ── Water droplets: GPU particle simulation + SDF ray-marched rendering ─
    // The simulation owns device-local state buffers and collides against the
    // cropped octree SDF table (same node layout as the topology pass), so the
    // physics never needs a triangle mesh and never depends on the render mode.
    std::shared_ptr<class PhysicsWidget> physicsWidget;
    app::DropletController droplets_;
    float dropletForcedDt = 0.0f; // VULKAN_DROPLET_DT override (0 = frame dt)
    // Serves THIS application's live scene (Settings::serveScene): the bundled
    // web viewer and --remote engine clients get the chunk ladder plus every
    // live octree edit, same protocol as bin/server.
    std::unique_ptr<SceneServer> sceneServer;

    // ── Agent control API ─────────────────────────────────────────────────
    // The WebSocket text handler and GET /render run on transport threads;
    // every scene mutation is marshalled through this queue onto the render
    // thread (drainAgentTasks, called from update/updateBoot). Brush applies
    // are deferred to postSubmit so an octree edit can never split a frame.
    struct AgentResult {
        std::mutex mutex;
        std::condition_variable cv;
        bool done = false;
        std::string response;
    };
    struct AgentTask {
        std::string json;
        std::shared_ptr<AgentResult> result;
    };
    struct AgentBrushTask {
        BrushEntry entry;
        glm::vec3 sweepStart = glm::vec3(0.0f);
        std::shared_ptr<AgentResult> result;
    };
    std::mutex agentMutex_;
    std::deque<AgentTask> agentTasks_;
    std::deque<AgentBrushTask> agentBrushTasks_;
    float agentFovDegrees_ = 60.0f;
    std::vector<MixerParameters> mixerParams;
    std::vector<MaterialProperties> materials;
    // First of the nine secondary-SDF pattern materials (materialCount - 9).
    // MusicScene reconfigures this range; other loads restore the defaults.
    size_t patternMaterialBase_ = 0;
    std::unique_ptr<scene::SceneMaterialController> sceneMaterials_;
    // Per-brush image source table (types/ImageType.hpp): brush i -> source
    // (base image / TextureMixer / video). Edited by the Brush widget's mapper.
    BrushMap brushMap;
    // Application-owned per-layer water parameters (initialized in setup)
    std::vector<WaterSettings> waterParams;
    float mainTime = 0.0f;
    // Last frame delta, forwarded to postSubmit for the per-frame brush rebuild
    float lastFrameDelta = 0.0f;
    // When user clicks "Apply Brush" from ImGui we defer the octree edit until
    // after the current frame is submitted to avoid waiting on fences while
    // the frame is being recorded (causes deadlock). Set by UI, consumed in
    // `postSubmit()`. (The preview itself streams per frame — no rebuild flag.)
    bool brushApplyToScenePending = false;
    bool remoteLoadPending = false;

    // ── Scene documents ──────────────────────────────────────────────────
    // The registry describes every procedural scene type (factory + camera +
    // presentation flags). SceneManager owns the dynamic tabs and the content
    // loader; MyApp implements scene::SceneHost for the GPU/renderer side.
    scene::SceneTypeRegistry sceneTypes_ = scene::SceneTypeRegistry::builtins();
    // Shared baked tree models (TreeHandler + impostor atlas) reused by the
    // Main, Lisbon and Madeira forests. Declared before globalTrees_ so the
    // cache outlives the layers that reference it.
    std::shared_ptr<sceneforest::BiomeTreeCache> biomeTreeCache_;
    // App-global tree layers: generated once during setup, then adopted by
    // every LocalScene. Declared before sceneManager_ so the tabs release their
    // shared references before the layer octrees/pools are destroyed.
    std::unique_ptr<GlobalTrees> globalTrees_;
    bool globalTreesPublishPending_ = true;
    bool globalTreesRefreshPending_ = false;
    std::unique_ptr<scene::SceneManager> sceneManager_;
    scene::SceneDebugOverlayController debugOverlay_;
    size_t uiActiveTab_ = 0;
    // ── Multi-scene window workspace ─────────────────────────────────────
    // The tab bar is the scene switcher; open panes are the tiled scene
    // windows. Each pane owns an independent SceneViewRenderer (its own table,
    // per-view UBO and offscreen targets), so every visible window marches its
    // own scene in the same frame.
    scene::SceneWindowLayout sceneWindowLayout_;
    struct SceneViewState {
        const scene::SceneTab* tab = nullptr;
        std::unique_ptr<SceneViewRenderer> renderer;
        std::array<ImTextureID, SceneViewRenderer::FRAMES> textures{};
        uint32_t targetW = 0;
        uint32_t targetH = 0;
        uint32_t desiredW = 0;
        uint32_t desiredH = 0;
        double desiredSince = 0.0;
        bool tableReady = false;
        uint64_t sourceTableVersion = 0;
    };
    std::vector<std::unique_ptr<SceneViewState>> sceneViewStates_;
    std::vector<std::pair<const scene::SceneTab*, scene::SceneWindowLayout::Rect>>
        sceneWindowLeaves_;
    std::vector<scene::SceneWindowLayout::SplitHandle> sceneWindowHandles_;
    std::vector<SceneViewRenderer*> frameSceneViews_;
    // One immutable view of the active raymarch revision shared by every pane.
    // The main table stays a value; this handle is created once per revision
    // when panes exist, instead of deep-copying the table per pane.
    std::shared_ptr<const OctreeRaymarchTable> raymarchTableView_;
    float sceneWorkspaceTop_ = 0.0f;
    uint64_t sceneViewTableVersion_ = 0;
    uint32_t sceneViewTextureVersion_ = 0;
    // True while the mouse hovers a scene pane's image area (set during UI
    // build, consumed by the next frame's mouse-input gate). Lets camera look
    // work over the pane window without stealing mouse input from real widgets.
    bool scenePaneCameraHover_ = false;
    // Headless tab-switch validation (VULKAN_TAB_TEST): create a second tab
    // after the first scene is ready, load it, switch back and close it.
    int tabTestPhase_ = -1;
    // UI preference for the next generated Test tab. The active tab's own
    // shape is the source of truth once it exists.
    TestShape selectedTestShape_ = TestShape::Octrahedron;
    // UI snapshot for the next test scene load; the active tab keeps its own
    // copy so tabs remember their tree.
    tree::TreeParameters treeParams_;

    // Camera and input
    Camera camera = Camera(glm::vec3(-512.0f, 2048.0f, 0.0f), Math::eulerToQuat(-90.0f, 0.0f, 0.0f));
    // Phase 0 deterministic benchmark path (VULKAN_CAMERA_PATH): the pose is
    // derived from the start pose and a frame counter, so two runs with the
    // same frame count see exactly the same cameras regardless of input/fps.
    app::BenchCameraController benchCamera_;
    // Optional headless A/B capture: close after N ready frames so the exit
    // screenshot is taken at the same post-load frame in each run.
    uint64_t benchReadyFrames_ = 0;
    uint64_t benchExitAfterFrames_ = 0;
    // VULKAN_BENCH_REPORT=1 steady-state accumulation (see the stats overlay
    // block): means are printed once at shutdown next to the exit camera.
    bool benchReport_ = std::getenv("VULKAN_BENCH_REPORT") != nullptr;
    uint64_t benchFrames_ = 0;
    double benchSumGpu_ = 0.0, benchSumPost_ = 0.0, benchSumSky_ = 0.0;
    double benchSumCpuUpdate_ = 0.0, benchSumCpuRecord_ = 0.0;
    // Per-pass attribution means (R7): same ready-frame window as gpu/post/sky.
    // cards/impostors are subsets of solidDraw; traversal is outside it.
    double benchSumCull_ = 0.0, benchSumBrush_ = 0.0, benchSumVideo_ = 0.0;
    double benchSumCards_ = 0.0, benchSumImpostors_ = 0.0;
    double benchSumTraversal_ = 0.0, benchSumSolid_ = 0.0, benchSumVeg_ = 0.0;
    // T6: cpu_record sub-timers (main-thread buckets inside cpu_record).
    // Attribution only: cull + ubo + desc + barrier do not cover the small
    // flag/setter gaps between the buckets, and never exceed cpu_record.
    double benchSumCpuRecordCull_ = 0.0, benchSumCpuRecordUbo_ = 0.0;
    double benchSumCpuRecordDesc_ = 0.0, benchSumCpuRecordBarrier_ = 0.0;
    // T9: per-frame samples for median/p95 next to the means. Reserved once in
    // setupStep() so the record path never reallocates them; pushed in the
    // same block that adds the sums, so the sample count equals benchFrames_.
    std::vector<double> benchGpuSamples_, benchCpuUpdateSamples_,
        benchCpuRecordSamples_;
    // Ready-frame count of the last report sample (T9). The report window is
    // open only when the update-side counter advanced, so the raymarch-publish
    // frame (seen as ready here, never counted there) is skipped instead of
    // making every run report frames=N+1.
    uint64_t benchSampledReadyFrames_ = 0;
    // Reference-scene cloud overrides (headless). The cloud clock freeze makes
    // the field a pure function of the sampled time, so a sequence of runs is a
    // reproducible time series (used by the cloud-shadow consistency test).
    float cloudTimeFreeze_ = -1.0f; // < 0 = live clock
    // Explicit cloud drift (world metres) for the frozen-clock reference runs.
    // With the clock frozen the host integration would stay at 0, so the
    // pattern could not move; this lets a test step the pattern directly.
    bool cloudDriftOverride_ = false;
    glm::vec2 cloudDriftValue_{0.0f};
    // Headless window-workspace validation: open the active scene in a tiled
    // window once its content is ready.
    bool sceneWindowAutoOpen_ = false;
    bool sceneWindowAutoOpened_ = false;
    // Headless two-scene split-screen validation: build a second Test tab and
    // tile both scenes once their content is ready.
    int sceneWindowTestPhase_ = -1;
    int sceneWindowActionFrame_ = 0;
    std::string sceneWindowAction_;
    void applyBenchCameraPath();
    Light light = Light(glm::vec3(-1.0f, -1.0f, -1.0f),
                        glm::vec3(1.0f, 1.0f, 0.9f));
    // Weather/season/time-of-day driver. Configured in createUiWidgets() once
    // the sky/cloud/atmosphere/water targets exist.
    weather::WeatherSystem weatherSystem;
    EventManager eventManager;
    // Loader-owned listener for the active procedural tab (Main's infinite
    // terrain). Subscribed only while that tab is active and its content is
    // ready; the loader itself is kept alive by SceneTab.
    IEventHandler* terrainEventHandler_ = nullptr;
    glm::vec3 lastPublishedCameraPosition_{0.0f};
    bool hasPublishedCameraPosition_ = false;
    KeyboardPublisher keyboardPublisher;
    GamepadPublisher gamepadPublisher;
    NunchukPublisher nunchukPublisher;
    MousePublisher mousePublisher;

    // One unified space-change handler per space: each owns both the
    // {onAdded, onDeleted} renderer lambdas and the dedup collector feeding
    // them (scene solid + scene liquid are the two "main" scene spaces).
    // Kept alive as members so the tessellation background thread can safely
    // dispatch them after setup() returns.
    std::thread sceneProcessThread; // tessellates chunks after octree is built

    // Dynamic per-scene-layer dispatch: index = Layer. collectors[i] is the
    // dedup stage for layer i; layerAdd/RemoveHandlers[i] are the renderer
    // lambdas built by build(). Rebuilt by ensureLayerHandlers() whenever the
    // active scene's layerCount changes (LayersWidget add/remove). Stored as
    // shared_ptr because UniqueChangeCollector's lambdas capture `this` and
    // the object must stay alive while worker threads dispatch it (add/remove
    // only ever appends/truncates the tail on the main thread).
    std::vector<std::shared_ptr<UniqueChangeCollector>> collectors;
    std::vector<Octree::OctreeNodeDataHandler> layerAddHandlers;
    std::vector<Octree::OctreeNodeDataHandler> layerRemoveHandlers;
    // Live layer ids the handlers were built for. Ids are stable and never
    // reused, so a remove+add with the same count must still rebuild.
    std::vector<Layer::Id> knownLayerIds_;
    mutable std::mutex layersSyncMutex_;
    ThreadPool asyncThreadPool{1}; // single worker for per-frame back-face pass

    ~MyApp() {
        // The table worker captures Scene&; it must finish before the scene is
        // destroyed. Cooperative cancel: the exporter checks this between
        // chunks/layers, so closing the app cannot hang on a full-scene export.
        waitForRaymarchBuild();
        blenderExport_.cancelAndJoin();
    }

    // Rebuild the five material arrays at a new resolution: device idle, drop
    // the old views/images, re-upload the triples, re-point the mixer and
    // refresh its generated layers (perf report 23 C1). Layer indices are
    // resolution-independent, so materials, mixer targets and pickers stay
    // valid; only the texel density changes.
    void recreateTextureArrays(uint32_t size);

    // Prime the ImGui descriptor cache for every map channel of one
    // texture-array layer so the texture viewer can display it immediately.
    void primeImTextureLayer(uint32_t layer) {
        for (int map = 0; map < 5; ++map)
            textureArrayManager.getImTexture(layer, map);
    }

    // S1: staged texture bring-up. Begin allocates the arrays and starts the
    // decode/upload worker; Poll is non-blocking; Finish does the main-thread
    // ImGui/material wiring that needs the loaded layer count.
    void setupTexturesBegin() {

        // Perf report 23 C1: size the material arrays from content, not a
        // magic 32. The startup path loads this many triples, configures this
        // many mixers, and keeps one editable/paint placeholder plus one
        // spare. The capacity is fixed at bring-up; triples that fail to load
        // only reduce usage below capacity (loadTriples skips them).
        constexpr uint32_t kMinLayers = 8;
        const uint32_t arraySize = static_cast<uint32_t>(std::clamp(settings.textureArraySize, 256, 4096));

        // Shared table (scenes/SceneMaterialTable): the same source of truth
        // the Blender exporter reads, so layer indices, texture files and
        // material parameters cannot drift between the renderer and exports.
        textureTriples_ = sceneTextureTriples();
        textureTriplesForLoad_.clear();
        textureTriplesForLoad_.reserve(textureTriples_.size());
        for (const SceneTextureTriple& t : textureTriples_) {
            textureTriplesForLoad_.push_back({t.albedo.c_str(), t.normal.c_str(), t.height.c_str(),
                                              t.rough.c_str(), t.ao.c_str()});
        }

        uint32_t layerCount = static_cast<uint32_t>(textureTriplesForLoad_.size()) + kSceneMixerCount + kScenePaintMargin;
        layerCount = std::max(layerCount, kMinLayers);
        std::cout << "[MyApp::setupTextures] texture arrays: " << layerCount
                  << " layers at " << arraySize << "^2 ("
                  << textureTriplesForLoad_.size() << " triples + " << kSceneMixerCount
                  << " mixers + " << kScenePaintMargin << " paint margin)\n";
        textureArrayManager.allocate(layerCount, arraySize, arraySize, this);

        // S1: decode + upload on a worker. loadTriples() already parallelizes
        // the 5*N decodes and submits one batch; the boot loop polls the
        // future instead of blocking the main thread for the whole upload.
        loadedTextureLayers = 0;
        textureLoadCancel_.store(false, std::memory_order_relaxed);
        textureLoadFuture_ = std::async(std::launch::async, [this]() {
            return textureArrayManager.loadTriples(this, textureTriplesForLoad_,
                                                   &textureLoadCancel_);
        });
        // Ensure mixer descriptor sets are updated with newly loaded arrays
        
        textureMixer = std::make_shared<TextureMixer>();
        textureMixer->init(this, &textureArrayManager);
        // Surface Cartesian vertices are extracted only on the GPU (the
        // topology pass writes the packed pools). There is no CPU vertex
        // solver and no readback path to compare against any more.
        // S3: three independent topology lanes (opaque/water/video). Init is
        // cheap now that the pipeline cache is warm; each lane still owns all
        // its GPU state, so workers never share a mutex or descriptor set.
        constexpr uint32_t kTopologyLanes = 3;
        octreeTopologyLanes.clear();
        octreeTopologyLanes.reserve(kTopologyLanes);
        for (uint32_t lane = 0; lane < kTopologyLanes; ++lane) {
            auto service = std::make_shared<OctreeTopologyCompute>();
            service->init(this);
            octreeTopologyLanes.push_back(std::move(service));
        }
        textureMixer->attachTextureArrayManager(&textureArrayManager);
        // Record into member so UI can display counts
        textureLayerCount_ = layerCount;
    }

    bool setupTexturesPoll() {
        if (!textureLoadFuture_.valid()) return true;
        if (textureLoadFuture_.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return false;
        try {
            loadedTextureLayers = textureLoadFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[MyApp::setupTextures] asynchronous load failed: " << e.what() << "\n";
            loadedTextureLayers = 0;
        } catch (...) {
            std::cerr << "[MyApp::setupTextures] asynchronous load failed (unknown)\n";
            loadedTextureLayers = 0;
        }
        return true;
    }

    void setupTexturesFinish() {
        // The mixer slots stay allocated as MATERIAL slots (they are the brush
        // indices LandBrush/scenes already paint), but their textures are no
        // longer pre-generated: MaterialMixLibrary turns each slot into a
        // Terrain Group Mixer definition that the GPU evaluates per fragment.
        // The legacy parameters are retained only for the editor widget.
        mixerParams.clear();
        for (const SceneMixerDesc& d : sceneMixerDescs()) {
            mixerParams.push_back(MixerParameters{
                d.target, d.primary, d.secondary,
                d.perlinScale, d.perlinOctaves, d.perlinPersistence, d.perlinLacunarity,
                d.perlinBrightness, d.perlinContrast, d.perlinSeed, d.perlinTime});
        }

        // layer indices: sources [0, sourceCount), mix-material slots
        // [sourceCount, sourceCount+kSceneMixerCount), then the paint margin.
        const uint32_t sourceCount = static_cast<uint32_t>(textureTriples_.size());
        const uint32_t firstMixerLayer = sourceCount;
        const uint32_t firstPaintLayer = sourceCount + kSceneMixerCount;
        for (uint32_t i = 0; i < sourceCount; ++i) {
            primeImTextureLayer(i);
        }

        // Editable placeholder: the first paint-margin layer after the source
        // triples and the mix-material slots (video clips live in their own
        // array and do not consume texture-array layers).
        uint32_t editableLayer = (firstPaintLayer < textureLayerCount_) ? firstPaintLayer : 0u;

        std::cerr << "[MaterialMix] hierarchical mixing: " << kSceneMixerCount
                  << " terrain-mix brush slots, no combined texture generation\n";
        textureMixerWidget = std::make_shared<TextureMixerWidget>(textureMixer, mixerParams, "Texture Mixer");
        // Shared material editor: define the mix layer's material here.
        textureMixerWidget->setMaterials(&materials);
        textureMixerWidget->setOnMaterialChanged([this](size_t idx) {
            if (idx < materials.size()) materialManager.update(idx, materials[idx], this);
        });
        widgetManager.addWidget(textureMixerWidget);

        // ── Video textures ──────────────────────────────────────────────────
        // Clips live in their own texture array (VideoTextureService) and are
        // loaded at runtime; materials of kind Video reference a slot through
        // textureIndex. MyApp loads the 3 base clips (videos/base/) at setup,
        // the Videos widget can load more from videos/extra/ up to capacity.
        if (std::getenv("VULKAN_NO_VIDEO") == nullptr) {
            videoTextureService = std::make_shared<VideoTextureService>();
            if (videoTextureService->initialize(this, &textureArrayManager)) {
                const std::vector<VideoTextureService::AvailableVideo> available =
                    VideoTextureService::listAvailableVideos();
                size_t loaded = 0;
                for (const auto& clip : available) {
                    if (clip.category != "base") continue;
                    if (videoTextureService->loadVideo(clip.path, clip.name) >= 0) ++loaded;
                    if (loaded >= 3) break;
                }
                if (videoTextureService->empty()) {
                    std::cerr << "[MyApp] no base video could be loaded (see [VideoTexture] log lines)\n";
                    videoTextureService->shutdown();
                    videoTextureService.reset();
                } else {
                    videoTextureWidget = std::make_shared<VideoTextureWidget>(videoTextureService);
                    // Shared material editor: define the selected material's
                    // parameters here, same as the Textures / Texture Mixer panels.
                    videoTextureWidget->setMaterials(&materials);
                    videoTextureWidget->setOnMaterialChanged([this](size_t idx) {
                        if (idx < materials.size()) materialManager.update(idx, materials[idx], this);
                    });
                    widgetManager.addWidget(videoTextureWidget);
                    std::cout << "[MyApp] video textures: " << videoTextureService->count()
                              << " base clip(s) loaded into " << videoTextureService->slotCapacity()
                              << " video slots" << std::endl;
                    if (std::getenv("VULKAN_VIDEO_BENCH") != nullptr) {
                        videoTextureService->runBenchmark(2, 8);
                    }
                }
            } else {
                videoTextureService.reset();
            }
        }

        // Prime the editable placeholder layer (+ its ImGui preview).
        textureArrayManager.setLayerInitialized(editableLayer, true);
        primeImTextureLayer(editableLayer);

        // Reserve material slots for Video-kind materials plus one extra demo
        // material: video materials sample the video array through textureIndex
        // instead of a material texture layer, so they need no layer in the five
        // material arrays. MainSceneLoader's cubes paint with these slots.
        const size_t kVideoMaterialCount = kSceneVideoMaterialCount;
        const size_t kExtraMaterialCount = kSceneExtraMaterialCount;
        // Thirteen dedicated secondary-SDF pattern materials (two scale
        // patterns, Perlin, Voronoi, five Platonic solids and the shared
        // sphere/cone/cylinder/stellated primitives) for the catalogue/test
        // scenes. They are real Texture materials whose brush-map entry points
        // them at a valid base layer.
        const size_t kPatternMaterialCount = secondary_sdf::kCount - 1;
        // Mix-material slots are real materials now (each resolves through the
        // brush map to a terrain-mix definition), so they stay in the range.
        const size_t mixMaterialCount = kSceneMixerCount;
        size_t materialCount = static_cast<size_t>(sourceCount) + mixMaterialCount + 1 +
                               kExtraMaterialCount + kPatternMaterialCount;
        // Pattern slots follow the source/mix materials, the editable paint
        // layer and the app-only extra materials. Deriving the base from the
        // source count keeps the range intact when a texture import adds
        // layers (a literal base would slide into the mix range).
        patternMaterialBase_ = static_cast<size_t>(sourceCount) + mixMaterialCount + 1 +
                               kExtraMaterialCount;
        // Same per-layer overrides the Blender exporter publishes.
        materials = sceneMaterialProperties(materialCount, patternMaterialBase_);
        // Headless pattern A/B (used by the secondary-SDF validation scene):
        // override the two pattern materials' displacement/repeat/intensity
        // without touching the authored defaults.
        if (const char* env = std::getenv("VULKAN_PATTERN_SCALE")) {
            const float v = std::max(0.0f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementPatternDisplacement = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_REPEAT")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementPatternRepeat = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_INTENSITY")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            for (MaterialProperties& m : materials)
                if (m.displacementPattern > 0) m.displacementSegmentIntensity = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_RADIUS")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternRadius = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_HEIGHT")) {
            const float v = std::max(0.01f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternHeight = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_TOP_RADIUS")) {
            const float v = std::max(0.0f, static_cast<float>(std::atof(env)));
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternTopRadius = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_VARIATION")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            for (MaterialProperties& m : materials)
                if (secondary_sdf::isPrimitive(m.displacementPattern))
                    m.displacementPatternVariation = v;
        }
        if (const char* env = std::getenv("VULKAN_PATTERN_AXIS")) {
            float x = 0.0f, y = 1.0f, z = 0.0f;
            if (std::sscanf(env, "%f,%f,%f", &x, &y, &z) == 3 &&
                (x * x + y * y + z * z) > 1.0e-8f) {
                for (MaterialProperties& m : materials) {
                    if (!secondary_sdf::isPrimitive(m.displacementPattern)) continue;
                    m.displacementPatternAxis = glm::normalize(glm::vec3(x, y, z));
                    m.displacementPatternAxisMode = 1;
                }
            }
        }

        for (size_t i = static_cast<size_t>(firstPaintLayer) + 1;
             i < static_cast<size_t>(firstPaintLayer) + 1 + kVideoMaterialCount; ++i) {
            MaterialProperties& m = materials[i];
            m.kind = MaterialKind::Video;
            m.textureIndex = static_cast<int>(i - (static_cast<size_t>(firstPaintLayer) + 1));
            m.blendMode = MaterialBlendMode::Normal;
        }
        // First video material: the demo cube, spherical SDF coordinates around
        // its bounding volume and Screen blending (Solid -> Water -> Video).
        if (videoTextureService) {
            MaterialProperties& videoMat = materials[static_cast<size_t>(firstPaintLayer) + 1];
            videoMat.kind = MaterialKind::Video;
            videoMat.textureIndex = 0;
            videoMat.mappingOrigin = glm::vec4(0.0f, 512.0f, 512.0f * 8.0f, 320.0f);
            videoMat.blendMode = MaterialBlendMode::Screen;
            videoCubeMaterialIndex = static_cast<int>(firstPaintLayer) + 1;
        }
        // Extra demo material: a Texture-kind material using Angular spherical
        // coordinates around the solid demo cube's bounding volume.
        {
            const size_t sdfIndex = static_cast<size_t>(firstPaintLayer) + 1 + kVideoMaterialCount;
            MaterialProperties& m = materials[sdfIndex];
            m.kind = MaterialKind::Texture;
            m.textureIndex = 6;  // existing decorative texture layer
            m.mappingOrigin = glm::vec4(0.0f, 512.0f, 512.0f * 9.0f, 320.0f);
            m.blendMode = MaterialBlendMode::Normal;
            sdfGivenMaterialIndex = static_cast<int>(sdfIndex);
        }

        // Headless blend-mode A/B: force the video cube material's blend mode
        // from the command line (VULKAN_VIDEO_BLEND=<index 0..18>). The normal
        // upload below picks it up with the rest of the materials.
        if (videoCubeMaterialIndex >= 0) {
            if (const char* blendEnv = std::getenv("VULKAN_VIDEO_BLEND")) {
                const int mode = std::atoi(blendEnv);
                if (mode >= 0 && mode <= static_cast<int>(MaterialBlendMode::Luminosity)) {
                    materials[static_cast<size_t>(videoCubeMaterialIndex)].blendMode =
                        static_cast<MaterialBlendMode>(mode);
                }
            }
        }

        // Headless true-displacement bring-up: VULKAN_DISPLACEMENT=1 applies
        // the new material path to every mapping-enabled material with one
        // amplitude/frequency/strength set. Used by the displacement test /
        // benchmark script; the interactive path edits the same fields in the
        // Textures widget.
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT")) {
            if (env[0] != '0') {
                auto envFloat = [](const char* name, float fallback) {
                    if (const char* v = std::getenv(name)) return static_cast<float>(std::atof(v));
                    return fallback;
                };
                const float amp = envFloat("VULKAN_DISPLACEMENT_AMP", 4.0f);
                const float freq = envFloat("VULKAN_DISPLACEMENT_FREQ", 1.0f);
                const float strength = envFloat("VULKAN_DISPLACEMENT_STRENGTH", 1.0f);
                const float offset = envFloat("VULKAN_DISPLACEMENT_OFFSET", 0.0f);
                const float bounds = envFloat("VULKAN_DISPLACEMENT_BOUNDS", 0.0f);
                const char* texEnv = std::getenv("VULKAN_DISPLACEMENT_TEXTURE");
                const int dispTexture = texEnv ? std::atoi(texEnv) : -1;
                size_t applied = 0;
                for (MaterialProperties& m : materials) {
                    if (!m.mappingMode) continue;
                    m.displacementAmplitude = amp;
                    m.displacementFrequency = freq;
                    m.displacementOffset = offset;
                    m.displacementStrength = strength;
                    m.displacementBounds = bounds;
                    m.displacementTexture = dispTexture;
                    ++applied;
                }
                std::cout << "[MyApp] true displacement: " << applied
                          << " mapping materials, amp=" << amp
                          << " freq=" << freq << " strength=" << strength
                          << " offset=" << offset << " bounds=" << bounds
                          << " texture=" << dispTexture << std::endl;
            }
        }

        // Headless A/B switch for the secondary-SDF combination mode:
        // 0 = displace, 1 = union, 2 = intersection, 3 = subtraction.
        if (const char* opEnv = std::getenv("VULKAN_SECONDARY_SDF_OP")) {
            const int op = std::clamp(std::atoi(opEnv), 0, 3);
            size_t applied = 0;
            for (MaterialProperties& m : materials) {
                if (m.displacementPattern <= 0) continue;
                m.displacementPatternOperation =
                    static_cast<SecondarySdfOperation>(op);
                ++applied;
            }
            std::cout << "[MyApp] secondary SDF operation=" << op
                      << " applied to " << applied << " pattern materials"
                      << std::endl;
        }

        // Allocate GPU-side material storage via MaterialManager
        materialManager.allocate(materialCount, this);
        for (size_t i = 0; i < materialCount; ++i) materialManager.update(i, materials[i], this);
        sceneMaterials_ = std::make_unique<scene::SceneMaterialController>(
            materials, [this](size_t index, const MaterialProperties& material) {
                materialManager.update(index, material, this);
            });
        sceneMaterials_->setPatternBase(patternMaterialBase_);

        // Per-brush image map. Default: brush i samples base image layer i. The
        // TextureMixer outputs and the video slots get their own entries so the
        // renderer (and the widgets) can tell the three sources apart. Sized
        // generously (brush indices may exceed the material count, e.g. via the
        // controller's material field) so the shader lookup can never run off
        // the end of the table.
        const size_t brushMapCount = std::max<size_t>(materialCount, 64);
        brushMap.resize(brushMapCount);
        for (size_t i = 0; i < brushMapCount; ++i)
            brushMap[i] = BrushImage{ImageType::Image, static_cast<uint32_t>(i)};
        // Pattern materials use a valid rock layer for albedo/normal quality;
        // their displacement source is the secondary SDF, not that layer.
        for (size_t i = patternMaterialBase_; i < materialCount; ++i)
            brushMap[i] = BrushImage{ImageType::Image, 7u};
        // Mix-material brush entries resolve to a valid base layer for the
        // legacy brushLayer() fallback; the hierarchical path is selected by
        // the MaterialMixRef table (binding 17), not by the brush map type.
        materialMixLibrary = buildSceneMaterialMixLibrary(
            static_cast<uint32_t>(materialCount), firstMixerLayer, kSceneMixerCount);
        // The brush map is deliberately sized beyond the material count, so
        // the mix-reference table must cover every addressable brush too.
        materialMixLibrary.resizeBrushes(brushMapCount);
        const std::vector<std::string> mixProblems =
            materialMixLibrary.validate(kSceneNoiseSliceCount);
        for (const std::string& problem : mixProblems)
            std::cerr << "[MaterialMix] validation: " << problem << std::endl;
        for (uint32_t k = 0; k < kSceneMixerCount; ++k) {
            const uint32_t brush = firstMixerLayer + k;
            const MaterialMixReference ref = materialMixLibrary.resolve(brush);
            brushMap[brush] = BrushImage{ImageType::Image, ref.primary};
        }
        // Headless A/B: VULKAN_MATERIAL_MIX=0 collapses both levels to the
        // assigned material (still a valid mix definition, one contribution),
        // so the cost of the hierarchy can be measured against the legacy path.
        if (const char* mixEnv = std::getenv("VULKAN_MATERIAL_MIX")) {
            if (mixEnv[0] == '0') {
                for (size_t i = 0; i < materialMixLibrary.groupCount(); ++i) {
                    MaterialGroup& g = materialMixLibrary.group(static_cast<uint32_t>(i));
                    g.variationInfluence = 0.0f;
                    g.mixer.blendIntensity = 0.0f;
                }
                for (size_t i = 0; i < materialMixLibrary.terrainMixerCount(); ++i) {
                    TerrainGroupMixer& m =
                        materialMixLibrary.terrainMixer(static_cast<uint32_t>(i));
                    m.mixer.blendIntensity = 0.0f;
                }
                materialMixLibrary.touch();
                std::cout << "[MaterialMix] A/B: hierarchy collapsed to assigned materials\n";
            }
        }
        materialMixManager.initialize(this, materialMixLibrary);

        // Material-driven vegetation: the CPU evaluator mirrors the shader
        // blend, and the rule table maps groups to vegetation types/densities.
        vegetationNoise_ = NoiseFieldCpu(NoiseFieldCpu::kDefaultResolution,
                                           NoiseFieldCpu::kDefaultSliceCount, 1u);
        vegetationMixEvaluator_ = std::make_unique<MaterialMixEvaluator>(
            materialMixLibrary, vegetationNoise_);
        std::vector<MaterialVegetationRules> vegetationRules =
            buildSceneVegetationRules(materialMixLibrary);
        // Headless forest-archetype selection (the same rules are editable at
        // runtime): VULKAN_FOREST_DENSITY=sparse|medium|dense|verydense.
        if (const char* forestEnv = std::getenv("VULKAN_FOREST_DENSITY")) {
            ForestConfiguration preset = mediumForestConfiguration();
            if (std::strcmp(forestEnv, "sparse") == 0)
                preset = sparseForestConfiguration();
            else if (std::strcmp(forestEnv, "dense") == 0)
                preset = denseForestConfiguration();
            else if (std::strcmp(forestEnv, "verydense") == 0)
                preset = veryDenseForestConfiguration();
            size_t applied = 0;
            for (MaterialVegetationRules& rules : vegetationRules) {
                if (rules.forest.species.empty()) continue;
                rules.forest = preset;
                ++applied;
            }
            std::cout << "[Vegetation] forest archetype '" << forestEnv
                      << "' applied to " << applied << " material groups\n";
        }
        vegetationDistribution_.setRules(std::move(vegetationRules));
        uint32_t forestSeed = 1337u;
        if (const char* seedEnv = std::getenv("VULKAN_FOREST_SEED"))
            forestSeed = static_cast<uint32_t>(std::strtoul(seedEnv, nullptr, 10));
        vegetationContext_ = std::make_unique<MaterialVegetationContext>(
            *vegetationMixEvaluator_, vegetationDistribution_, forestSeed);
        std::cout << "[Vegetation] material-driven rules: "
                  << vegetationDistribution_.rules().size() << " groups, "
                  << sceneForestConfigurations().size() << " forest archetypes\n";

        for (size_t k = 0; k < kVideoMaterialCount; ++k) {
            const size_t brush = static_cast<size_t>(firstPaintLayer) + 1 + k;
            brushMap[brush] = BrushImage{ImageType::Video, static_cast<uint32_t>(k)};
        }
        if (sdfGivenMaterialIndex >= 0)
            brushMap[static_cast<size_t>(sdfGivenMaterialIndex)] = BrushImage{ImageType::Image, 6};
        materialManager.allocateBrushMap(brushMapCount, this);
        for (size_t i = 0; i < brushMapCount; ++i) materialManager.updateBrushMap(i, brushMap[i], this);

        // SceneRenderer::init() (called right after setupTextures) writes the
        // complete static/per-frame set-0 bindings with the now-allocated
        // materials and brush-map buffers, and registers the texture-allocation
        // listener for later array reallocations. Calling
        // updateTextureDescriptorSet() here would run before the texture arrays,
        // material handles and water buffers are wired, so it could only log
        // skipped bindings — and init would overwrite the set anyway.

        // Perf report 23 C1: committed vs. initialized texture memory. The
        // scene renderer logs it again after every scene load/generation.
        textureArrayManager.logMemoryUtilization("main");
    }

    // Compatibility entry point: run the whole staged bring-up synchronously.
    // VulkanApp::run() does not call this; it pumps setupStep() between frames.
    void setup() override {
        while (!setupStep()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }

    // S1: one boot stage per call. Returning false means "poll me again next
    // frame" (the stage started async work and is waiting for it); true means
    // the whole setup is complete.
    bool setupStep() override {
        if (bootStage == BootStage::Env) {
            // T9: the [Bench] summary keeps mean/median/p95 over the same
            // ready frames; reserve the percentile sample vectors once here so
            // the steady-state record path never grows them. Long headless
            // matrices fit comfortably in 4096 samples (one per ready frame).
            if (benchReport_) {
                constexpr size_t kBenchSampleReserve = 4096;
                benchGpuSamples_.reserve(kBenchSampleReserve);
                benchCpuUpdateSamples_.reserve(kBenchSampleReserve);
                benchCpuRecordSamples_.reserve(kBenchSampleReserve);
            }
            // VULKAN_SETUP_DIAG=1: wall time per stage. The first stamp is the
            // start of the boot, so the first line includes applySetupEnvOverrides.
            setupDiag_ = std::getenv("VULKAN_SETUP_DIAG") != nullptr;
            setupDiagLast_ = std::chrono::steady_clock::now();
            bootStart_ = setupDiagLast_;
            applySetupEnvOverrides();
            setupDiagStep("environment overrides");
            // ImGui is already initialised by VulkanApp; apply the project
            // default (futuristic) as early as possible so the boot panel uses
            // the same style as the full editor.
            app::applyImGuiTheme(settings.uiTheme);
            advanceBoot();
            return false;
        }

        switch (bootStage) {
        case BootStage::SceneInfrastructure:
            createSceneInfrastructure([this](const char* name) { setupDiagStep(name); });
            advanceBoot();
            break;

        case BootStage::WorldAndBrushes:
            createWorldAndBrushes();
            advanceBoot();
            break;

        case BootStage::VegetationRenderer:
            // Must run before setupVegetationTextures: the impostor service
            // shares the wind UBO + descriptor layout created here.
            if (sceneRenderer && sceneRenderer->vegetationRenderer)
                sceneRenderer->vegetationRenderer->init(this);
            setupDiagStep("vegetation renderer init");
            advanceBoot();
            break;

        case BootStage::VegetationTextures:
            setupVegetationTextures();
            setupDiagStep("vegetation textures");
            advanceBoot();
            break;

        case BootStage::TexturesBegin:
            setupTexturesBegin();
            setupDiagStep("texture decode/upload started");
            advanceBoot();
            break;

        case BootStage::TexturesPoll:
            if (!setupTexturesPoll()) return false; // keep presenting frames
            setupDiagStep("texture decode/upload (wall)");
            advanceBoot();
            break;

        case BootStage::TexturesFinish:
            setupTexturesFinish();
            playSetupAlert("setup-textures");
            setupDiagStep("textures + materials");
            advanceBoot();
            break;

        case BootStage::RenderersBegin:
            // Offscreen target scales must be known before the async groups
            // create those targets.
            if (sceneRenderer) {
                sceneRenderer->setVegetationRenderScale(settings.vegetationRenderScale);
                sceneRenderer->beginInit(this, &textureArrayManager);
            }
            setupDiagStep("renderer init groups started");
            advanceBoot();
            break;

        case BootStage::RenderersPoll:
            if (sceneRenderer && !sceneRenderer->pollInit()) return false;
            setupDiagStep("renderer init groups (wall)");
            advanceBoot();
            break;

        case BootStage::RenderersFinish:
            finishRendererInit();
            playSetupAlert("setup-renderers");
            setupDiagStep("renderer post-init (video bind, impostor rewire)");
            advanceBoot();
            break;

        case BootStage::TextureViewer:
            createTextureViewerPanel();
            setupDiagStep("texture viewer");
            advanceBoot();
            break;

        case BootStage::UiWidgets:
            createUiWidgets();
            setupDiagStep("UI widgets");
            advanceBoot();
            break;

        case BootStage::RegisterWidgets:
            registerUiWidgets();
            // All panels the app UI expects now exist; drawFrame() switches
            // from the minimal boot panel to renderImGui() while the last
            // (short) stages finish.
            uiReady = true;
            setupDiagStep("UI registration");
            advanceBoot();
            break;

        case BootStage::InputAndCamera:
            setupInputAndCamera();
            setupDiagStep("input + camera");
            advanceBoot();
            break;

        case BootStage::BrushAndLayerWidgets:
            createBrushAndLayerWidgets();
            setupDiagStep("brush + layer widgets");
            advanceBoot();
            break;

        case BootStage::ProfilingResources:
            createProfilingResources();
            setupDiagStep("profiling resources");
            advanceBoot();
            break;

        case BootStage::ScheduleLoad:
            scheduleInitialSceneLoad();
            playSetupAlert("setup-ready");
            setupDiagStep("schedule initial scene load");
            bootStage = BootStage::Done;
            return true;

        case BootStage::Done:
            return true;

        case BootStage::Env:
            break; // handled above
        }
        return false;
    }

    const char* setupStepName() const override {
        switch (bootStage) {
        case BootStage::Env:                 return "Applying environment overrides";
        case BootStage::SceneInfrastructure: return "Creating scene infrastructure";
        case BootStage::WorldAndBrushes:     return "Creating world and layer handlers";
        case BootStage::VegetationRenderer:  return "Initializing vegetation renderer";
        case BootStage::VegetationTextures:  return "Preparing vegetation textures";
        case BootStage::TexturesBegin:       return "Starting texture decode";
        case BootStage::TexturesPoll:        return "Decoding and uploading scene textures";
        case BootStage::TexturesFinish:      return "Finalizing textures and materials";
        case BootStage::RenderersBegin:      return "Starting renderer pipelines";
        case BootStage::RenderersPoll:       return "Creating renderer pipelines";
        case BootStage::RenderersFinish:     return "Finalizing renderers and pools";
        case BootStage::TextureViewer:       return "Creating texture viewer";
        case BootStage::UiWidgets:           return "Creating UI widgets";
        case BootStage::RegisterWidgets:     return "Registering UI widgets";
        case BootStage::InputAndCamera:      return "Setting up input and camera";
        case BootStage::BrushAndLayerWidgets:return "Creating brush and layer widgets";
        case BootStage::ProfilingResources:  return "Creating profiling resources";
        case BootStage::ScheduleLoad:        return "Scheduling scene content";
        case BootStage::Done:                return "Ready";
        }
        return "Starting up";
    }

    // Called from drawFrame() once per boot frame (events are polled by the
    // run() loop). Gives the user a way out even before input is initialized.
    void updateBoot(float /*deltaTime*/) override {
        // Agent commands are safe to answer while the app is still bringing
        // renderers up: state/camera/layer queries work, scene mutations are
        // rejected with a "not ready" response until setup completes.
        drainAgentTasks();
        if (!getWindow()) return;
        if (glfwGetKey(getWindow(), GLFW_KEY_ESCAPE) == GLFW_PRESS) requestClose();
    }

    // Minimal ImGui panel shown before the full UI exists.
    void renderBootUi() override {
        drawBootPanel(false);
    }

    // S1: if the window is closed (or a stage throws) while an async boot task
    // is in flight, join it before cleanup() destroys the resources it uses.
    void abortSetup() override {
        waitForRaymarchBuild();
        if (textureLoadFuture_.valid()) {
            textureLoadCancel_.store(true, std::memory_order_relaxed);
            try { (void)textureLoadFuture_.get(); } catch (const std::exception& e) {
                std::cerr << "[MyApp::abortSetup] texture load failed: " << e.what() << "\n";
            } catch (...) {
                std::cerr << "[MyApp::abortSetup] texture load failed (unknown)\n";
            }
        }
        if (sceneRenderer && sceneRenderer->initStarted()) {
            while (!sceneRenderer->pollInit())
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            // Futures are ready, so no renderer worker is still using device
            // resources. A partially finished init is safe to tear down: every
            // created object was registered with the resource manager.
        }
    }

    // ── setup() sections ─────────────────────────────────────────────────────
    void advanceBoot() {
        bootStage = static_cast<BootStage>(static_cast<uint32_t>(bootStage) + 1u);
    }

    // Headless overrides for the atmosphere block (tests / benchmarks).
    // Runs once, right after SceneRenderer creates its AtmosphereSettings, so
    // the authored defaults stay the single source of truth for interactive
    // use while scripts can drive a deterministic A/B.
    //   VULKAN_ATMOSPHERE=0|1          master gate
    //   VULKAN_ATMOSPHERE_RAYS=0|1     cloud-shadowed atmospheric rays
    //                                  (implied on by either atmosphere env
    //                                   override unless explicitly disabled)
    //   VULKAN_FOG_DENSITY=<1/m>       height-fog density at the reference alt
    //   VULKAN_FOG_DISTANCE=<1/m>      homogeneous distance-fog density
    //   VULKAN_FOG_ALTITUDE=<m>        reference altitude
    //   VULKAN_FOG_FALLOFF=<1/m>       height falloff (0 = homogeneous)
    //   VULKAN_FOG_COLOR=r,g,b         fog tint
    //   VULKAN_FOG_NOISE=<0..0.8>      procedural patchiness
    //   VULKAN_SCATTER=<scale>         Rayleigh/Mie multiplier
    //   VULKAN_SCATTER_STRENGTH=<0..1> sky <-> physical blend
    //   VULKAN_MIE_G=<-0.95..0.95>     Henyey-Greenstein anisotropy
    //   VULKAN_CLOUD_SOFTNESS=<m>      cloud penumbra width
    //   VULKAN_ATMOSPHERE_QUALITY=low|medium|high
    void applyAtmosphereEnvOverrides() {
        if (!sceneRenderer) return;
        AtmosphereSettings& a = sceneRenderer->getAtmosphereSettings();
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE"))
            a.enabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_RAYS"))
            a.raysEnabled = env[0] != '0';
        else if (std::getenv("VULKAN_ATMOSPHERE") ||
                 std::getenv("VULKAN_ATMOSPHERE_QUALITY")) {
            // An explicit atmosphere A/B request expects the full reference
            // look; the Minimal preset's no-rays default does not override
            // headless scripts that opted into the atmosphere.
            a.raysEnabled = true;
        }
        if (const char* env = std::getenv("VULKAN_FOG_DENSITY"))
            a.density = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_DISTANCE"))
            a.distanceDensity = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_ALTITUDE"))
            a.referenceAltitude = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_FOG_FALLOFF"))
            a.heightFalloff = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_FOG_COLOR")) {
            float r = 0.0f, g = 0.0f, b = 0.0f;
            if (std::sscanf(env, "%f,%f,%f", &r, &g, &b) == 3) a.color = glm::vec3(r, g, b);
        }
        if (const char* env = std::getenv("VULKAN_FOG_NOISE"))
            a.noiseStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 0.8f);
        if (const char* env = std::getenv("VULKAN_SCATTER"))
            a.scatteringScale = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SCATTER_STRENGTH"))
            a.scatteringStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_MIE_G"))
            a.mieAnisotropy = std::clamp(static_cast<float>(std::atof(env)), -0.95f, 0.95f);
        if (const char* env = std::getenv("VULKAN_CLOUD_SOFTNESS"))
            a.cloudShadowSoftness = std::max(0.0f, static_cast<float>(std::atof(env)));
        // Sky warmth (sunset/sunrise horizon tint). This is the SkySettings
        // knob the atmosphere's in-scatter inherits, so the reference sunrise
        // scene exercises the warm-horizon path with it.
        if (const char* env = std::getenv("VULKAN_SKY_WARMTH"))
            sceneRenderer->getSkySettings().warmth =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_ATMOSPHERE_QUALITY")) {
            const std::string q(env);
            if (q == "low") a.quality = AtmosphereQuality::Low;
            else if (q == "high") a.quality = AtmosphereQuality::High;
            else a.quality = AtmosphereQuality::Medium;
        }
        std::cout << "[MyApp] atmosphere: enabled=" << (a.enabled ? 1 : 0)
                  << " rays=" << (a.raysEnabled ? 1 : 0)
                  << " density=" << a.density
                  << " distance=" << a.distanceDensity
                  << " altitude=" << a.referenceAltitude
                  << " falloff=" << a.heightFalloff
                  << " scatter=" << a.scatteringScale
                  << " strength=" << a.scatteringStrength
                  << " quality=" << static_cast<int>(a.quality) << std::endl;
    }

    // Graphics presets edit the global Settings gates through the command and
    // then the two renderer-owned masters that are deliberately not in
    // Settings: atmospheric rays (AtmosphereSettings) and wind
    // (VegetationRenderer's WindSettings). Both remain editable in their
    // weather widgets, so a checkbox can still override the active preset.
    void applyGraphicsPreset(GraphicsQuality quality) {
        GraphicsSettingsCommand command(quality);
        command.execute(settings);
        if (!sceneRenderer) return;
        const bool maximum = quality == GraphicsQuality::Maximum;
        sceneRenderer->getAtmosphereSettings().raysEnabled = maximum;
        if (sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->getWindSettings().enabled = maximum;
        }
    }

    // Headless cloud overrides for the reference scenes (docs/atmosphere.tex
    // §Reference scenes). Applied once, next to the atmosphere overrides.
    //   VULKAN_CLOUD_COVERAGE=<0..1>  sets all three tier coverages
    //   VULKAN_CLOUD_SHADOW=<0..1>    CloudSettings::shadowStrength
    //   VULKAN_CLOUD_TIME=<seconds>   freeze the cloud clock (stationary clouds;
    //                                 also freezes the wind drift and shear)
    void applyCloudEnvOverrides() {
        if (!sceneRenderer) return;
        CloudSettings& c = sceneRenderer->getCloudSettings();
        if (const char* env = std::getenv("VULKAN_CLOUD_COVERAGE")) {
            const float v = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
            c.lowCoverage = v;
            c.midCoverage = v * 0.80f;
            c.highCoverage = v * 0.70f;
        }
        if (const char* env = std::getenv("VULKAN_CLOUD_SHADOW"))
            c.shadowStrength = std::clamp(static_cast<float>(std::atof(env)), 0.0f, 1.0f);
        if (const char* env = std::getenv("VULKAN_CLOUD_TIME"))
            cloudTimeFreeze_ = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_CLOUD_DRIFT")) {
            float dx = 0.0f, dz = 0.0f;
            if (std::sscanf(env, "%f,%f", &dx, &dz) == 2) {
                cloudDriftOverride_ = true;
                cloudDriftValue_ = glm::vec2(dx, dz);
            }
        }
        std::cout << "[MyApp] clouds: coverage=" << c.lowCoverage << "/"
                  << c.midCoverage << "/" << c.highCoverage
                  << " shadow=" << c.shadowStrength
                  << " freezeTime=" << cloudTimeFreeze_
                  << " driftOverride=" << (cloudDriftOverride_ ? 1 : 0)
                  << " drift=" << cloudDriftValue_.x << "," << cloudDriftValue_.y
                  << std::endl;
    }

    // Headless sun override: VULKAN_SUN="azimuth,elevation" in degrees, using
    // the Light direction-space convention of the test scripts (a sun ABOVE
    // the horizon has a negative elevation). Re-applied after the weather
    // system pushes its default look so an explicit env request wins.
    void applySunEnvOverride() {
        if (const char* sun = std::getenv("VULKAN_SUN")) {
            float azi = 0.0f, elev = 0.0f;
            if (std::sscanf(sun, "%f,%f", &azi, &elev) == 2)
                light.setFromSpherical(azi, elev);
        }
    }

    // Headless overrides for the celestial sphere + moon (night-sky captures).
    //   VULKAN_SKY_MAP=0|1              real all-sky photo on/off (fallback = procedural)
    //   VULKAN_SKY_MAP_INTENSITY=<x>    photo radiance multiplier
    //   VULKAN_SKY_MAP_TILT=<deg>       galactic-plane inclination
    //   VULKAN_SKY_MAP_YAW=<deg>        spin around the zenith
    //   VULKAN_MOON="azimuth,elevation" moon direction in degrees
    //   VULKAN_MOON_DIAMETER=<deg>      apparent diameter (0.52 = real mean)
    //   VULKAN_MOON_BRIGHTNESS=<x>      lit-surface multiplier
    //   VULKAN_MOON_EARTHSHINE=<x>      dark-side glow
    //   VULKAN_MOON_OFF=1               disable the moon
    void applySkyEnvOverrides() {
        if (!sceneRenderer) return;
        SkySettings& s = sceneRenderer->getSkySettings();
        if (const char* env = std::getenv("VULKAN_SKY_MAP"))
            s.stars.mapEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_SKY_MAP_INTENSITY"))
            s.stars.mapIntensity = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SKY_MAP_TILT"))
            s.stars.mapTiltDeg = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_SKY_MAP_YAW"))
            s.stars.mapYawDeg = static_cast<float>(std::atof(env));
        if (const char* env = std::getenv("VULKAN_MOON")) {
            float az = s.moon.azimuthDeg, el = s.moon.elevationDeg;
            if (std::sscanf(env, "%f,%f", &az, &el) == 2) {
                s.moon.azimuthDeg = az;
                s.moon.elevationDeg = el;
            }
        }
        if (const char* env = std::getenv("VULKAN_MOON_DIAMETER")) {
            // Physical size override: distance = R_moon / sin(diameter/2).
            const float diameterDeg =
                std::max(0.02f, static_cast<float>(std::atof(env)));
            s.moon.distanceKm = kMoonRadiusKm /
                std::sin(glm::radians(diameterDeg) * 0.5f);
            s.moon.distanceVariationKm = 0.0f;
        }
        if (const char* env = std::getenv("VULKAN_MOON_DISTANCE"))
            s.moon.distanceKm = std::max(
                kMoonRadiusKm * 1.01f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_BRIGHTNESS"))
            s.moon.brightness = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_EARTHSHINE"))
            s.moon.earthshine = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_MOON_OFF"))
            if (env[0] != '0') s.moon.enabled = false;
        std::cout << "[MyApp] sky: starMap=" << (s.stars.mapEnabled ? 1 : 0)
                  << " intensity=" << s.stars.mapIntensity
                  << " tilt=" << s.stars.mapTiltDeg
                  << " yaw=" << s.stars.mapYawDeg
                  << " moon=" << (s.moon.enabled ? 1 : 0)
                  << " az=" << s.moon.azimuthDeg
                  << " el=" << s.moon.elevationDeg
                  << " distanceKm=" << s.moon.distanceKm
                  << " brightness=" << s.moon.brightness
                  << std::endl;
    }

    void setupDiagStep(const char* name) {
        if (!setupDiag_) return;
        const auto now = std::chrono::steady_clock::now();
        std::cout << "[setup-diag] " << name << ": "
                  << std::chrono::duration<double, std::milli>(now - setupDiagLast_).count()
                  << " ms" << std::endl;
        setupDiagLast_ = now;
    }

    void drawBootPanel(bool compact) {
        const ImGuiIO& io = ImGui::GetIO();
        const double elapsed = bootStart_.time_since_epoch().count() != 0
            ? std::chrono::duration<double>(std::chrono::steady_clock::now() - bootStart_).count()
            : 0.0;
        const float progress = std::min(0.99f,
            static_cast<float>(static_cast<uint32_t>(bootStage)) /
            static_cast<float>(static_cast<uint32_t>(BootStage::Done)));

        ImGuiWindowFlags flags = ImGuiWindowFlags_NoCollapse |
                                 ImGuiWindowFlags_NoResize |
                                 ImGuiWindowFlags_NoSavedSettings;
        if (compact) {
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12.0f, io.DisplaySize.y - 12.0f),
                                    ImGuiCond_Always, ImVec2(1.0f, 1.0f));
            flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
            ImGui::SetNextWindowBgAlpha(0.75f);
            ImGui::Begin("##boot_compact", nullptr, flags);
            ImGui::Text("Starting up: %s", setupStepName());
            ImGui::ProgressBar(progress, ImVec2(220.0f, 0.0f));
        } else {
            ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                                    ImGuiCond_Always, ImVec2(0.5f, 0.5f));
            ImGui::SetNextWindowSize(ImVec2(560.0f, 0.0f), ImGuiCond_Always);
            ImGui::Begin("Starting up", nullptr, flags | ImGuiWindowFlags_AlwaysAutoResize);
            if (ImFont* heading = app::headingFont()) {
                ImGui::PushFont(heading, heading->LegacySize);
                ImGui::TextUnformatted("Vulkan Engine");
                ImGui::PopFont();
            } else {
                ImGui::TextUnformatted("Vulkan Engine");
            }
            ImGui::Separator();
            ImGui::Text("Stage: %s", setupStepName());
            ImGui::ProgressBar(progress, ImVec2(-1.0f, 0.0f));
            ImGui::Text("Elapsed: %.1f s", elapsed);
            ImGui::Spacing();
            ImGui::TextDisabled("The world loads after the renderers are ready.");
            ImGui::Spacing();
            if (ImGui::Button("Quit")) requestClose();
        }
        ImGui::End();
    }

    // S2: non-modal content progress. Drawn while the octree is built on
    // contentThread and while its chunks stream in. The camera and the rest of
    // the UI remain fully interactive.
    void drawContentPanel() {
        const ImGuiIO& io = ImGui::GetIO();
        const bool building = sceneContentLoading();
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                 ImGuiWindowFlags_AlwaysAutoResize |
                                 ImGuiWindowFlags_NoFocusOnAppearing |
                                 ImGuiWindowFlags_NoNav |
                                 ImGuiWindowFlags_NoSavedSettings;
        ImGui::SetNextWindowBgAlpha(0.80f);
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 12.0f, io.DisplaySize.y - 12.0f),
                                ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::Begin("##content_progress", nullptr, flags);

        if (building) {
            const float elapsed = sceneManager_
                ? sceneManager_->contentElapsedSeconds() : 0.0f;
            const bool isFile = sceneManager_ && sceneManager_->contentIsFile();
            ImGui::TextUnformatted(isFile ? "Loading scene..." : "Building world...");
            if (isFile) {
                ImGui::TextDisabled("%.72s",
                                    sceneManager_->contentPath().c_str());
            }
            // Negative fraction: ImGui draws its indeterminate animation.
            ImGui::ProgressBar(-1.0f, ImVec2(260.0f, 0.0f));
            ImGui::Text("Elapsed: %.1f s", elapsed);
            ImGui::TextDisabled("Camera and UI stay interactive.");
        } else {
            const size_t published = sceneRenderer ? sceneRenderer->getStreamedMeshCount() : 0;
            const uint32_t expected = contentChunksExpected_.load(std::memory_order_relaxed);
            ImGui::Text("Streaming chunks: %zu", published);
            if (expected > 0) {
                const float fraction = std::min(1.0f,
                    static_cast<float>(published) / static_cast<float>(expected));
                ImGui::ProgressBar(fraction, ImVec2(260.0f, 0.0f));
                ImGui::TextDisabled("~%u chunk events queued", expected);
            } else {
                ImGui::ProgressBar(-1.0f, ImVec2(260.0f, 0.0f));
            }
        }
        ImGui::End();
    }

    void applySetupEnvOverrides() {
        // Headless droplet bring-up (validation/diagnostics): VULKAN_DROPLETS=1
        // enables the simulation + rendering and the counter readback — the
        // same state the Droplets widget produces.
        if (const char* env = std::getenv("VULKAN_DROPLETS")) {
            if (env[0] != '0') {
                settings.dropletsEnabled = true;
                settings.dropletStats = true;
            }
        }
        if (const char* env = std::getenv("VULKAN_DROPLET_COUNT")) {
            settings.dropletCount = std::max(1, std::min(std::atoi(env), 8192));
        }
        // Headless brush-preview bring-up (composite validation): add one
        // default brush entry so the preview overlay renders without UI input.
        // VULKAN_BRUSH_SCALE optionally overrides its uniform scale (a large
        // value spans the visible water surface for depth-order checks).
        if (std::getenv("VULKAN_BRUSH_PREVIEW") != nullptr) {
            brushManager.addEntry();
        }

        // VULKAN_WIND_RAYMARCH=1 enables the wind-velocity isosurface raymarch
        // (headless validation of WindRaymarchRenderer; the default stays off).
        if (const char* env = std::getenv("VULKAN_WIND_RAYMARCH")) {
            if (env[0] != '0') settings.windRaymarchEnabled = true;
        }

        // VULKAN_CLOUDS=1 starts with volumetric clouds on (headless validation
        // of the cloud raymarch and its wind drift; the default stays off).
        if (const char* env = std::getenv("VULKAN_CLOUDS")) {
            if (env[0] != '0') settings.cloudsEnabled = true;
        }

        // VULKAN_SERVE=1: start the scene server for this app's live scene
        // (same as the Settings widget toggle). VULKAN_SERVE_PORT overrides the
        // port (the Settings/default is 8090).
        if (const char* env = std::getenv("VULKAN_SERVE")) {
            if (env[0] != '0') settings.serveScene = true;
        }
        if (const char* env = std::getenv("VULKAN_SERVE_PORT")) {
            settings.serveScenePort = std::clamp(std::atoi(env), 1024, 65535);
        }

        // VULKAN_CAMERA="x,y,z,yaw,pitch,roll": override the start pose
        // (headless diagnostics, e.g. a top-down view that makes plane-shaped
        // mesh gaps visible). Angles in degrees, same convention as
        // Math::eulerToQuat.
        if (const char* cam = std::getenv("VULKAN_CAMERA")) {
            float x = 0.0f, y = 0.0f, z = 0.0f, yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
            if (std::sscanf(cam, "%f,%f,%f,%f,%f,%f", &x, &y, &z, &yaw, &pitch, &roll) == 6) {
                camera = Camera(glm::vec3(x, y, z), Math::eulerToQuat(yaw, pitch, roll));
            }
        }

        // VULKAN_SUN="azimuth,elevation": override the sun angle in degrees
        // (headless sunrise / sunset / night validation of the atmosphere).
        applySunEnvOverride();

        // Displacement test scene: a deterministic close view of the slab and
        // sphere unless the caller supplied VULKAN_CAMERA.
        const bool patternTest =
            std::getenv("VULKAN_PATTERN_TEST") != nullptr;
        const bool blendTest =
            std::getenv("VULKAN_BLEND_TEST") != nullptr;
        if (std::getenv("VULKAN_DISPLACEMENT_TEST") != nullptr ||
            patternTest || blendTest) {
            // Clean deterministic capture: no particles/droplets/vegetation
            // layered over the displaced test geometry.
            settings.windParticlesEnabled = false;
            settings.dropletsEnabled = false;
            settings.vegetationEnabled = false;
            settings.cloudsEnabled = false;
            // Camera pose comes from the selected loader in
            // applySceneLoaderCamera() (VULKAN_CAMERA still overrides it).
        }
        // Clean TestScene capture: isolate the selected shape on the sky.
        if (std::getenv("VULKAN_TEST_SCENE_CLEAN") != nullptr) {
            settings.windParticlesEnabled = false;
            settings.dropletsEnabled = false;
            settings.vegetationEnabled = false;
            settings.cloudsEnabled = false;
        }
        // Headless debug view: VULKAN_DEBUG_MODE=<DebugMode int>. Used by the
        // displacement test sweep for the original/displaced-normal views.
        if (const char* env = std::getenv("VULKAN_DEBUG_MODE"))
            settings.debugMode = static_cast<int>(debugModeFromInt(std::atoi(env)));
        // Headless A/B switches for layer isolation (diagnostics only):
        // solid layers are toggled through LayersWidget's Render gates, not a
        // global Settings kill switch.
        if (std::getenv("VULKAN_NO_VEG") != nullptr) settings.vegetationEnabled = false;
        // Headless grass enable (the interactive default is the Settings
        // widget's choice; tests need an explicit switch).
        if (std::getenv("VULKAN_GRASS") != nullptr)
            settings.grassMode = Settings::GrassMode::Bladed;
        // Draw-only card gate: keeps the tree SDF/branch and impostor path
        // intact so an A/B can attribute the instanced leaf-card cost alone.
        if (std::getenv("VULKAN_NO_FOLIAGE") != nullptr) settings.foliage.enabled = false;
        if (std::getenv("VULKAN_NO_DROPLETS") != nullptr) settings.dropletsEnabled = false;
        if (std::getenv("VULKAN_NO_SHADOWS") != nullptr) settings.enableShadows = false;
        if (std::getenv("VULKAN_NO_REFLECTIONS") != nullptr) settings.enableReflections = false;
        // Headless tree-family gates (same toggles as the Settings widget).
        if (const char* env = std::getenv("VULKAN_CORK_TREES"))
            settings.corkTreesEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_EUCALYPTUS_TREES"))
            settings.eucalyptusTreesEnabled = env[0] != '0';
        if (const char* env = std::getenv("VULKAN_PINE_TREES"))
            settings.pineTreesEnabled = env[0] != '0';
        if (std::getenv("VULKAN_NO_REFRACTIONS") != nullptr) settings.enableRefractions = false;
        // VULKAN_DIFFUSE_GI=0|1: headless A/B for the bounce-light march.
        if (const char* env = std::getenv("VULKAN_DIFFUSE_GI"))
            settings.diffuseGIEnabled = env[0] != '0';
        // True-displacement A/B switches for headless runs.
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT")) {
            if (env[0] == '0') settings.displacementEnabled = false;
            else settings.displacementEnabled = true;
        }
        if (const char* env = std::getenv("VULKAN_DISPLACEMENT_AO"))
            settings.displacementAOEnabled = env[0] != '0';
        // Headless SDF-shadow controls (octree path). Softness 0 = hard.
        if (const char* env = std::getenv("VULKAN_SHADOW_SOFTNESS"))
            settings.shadowSoftness = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SHADOW_MAX_DISTANCE"))
            settings.shadowMaxDistance = std::max(0.0f, static_cast<float>(std::atof(env)));
        if (const char* env = std::getenv("VULKAN_SHADOW_STEPS"))
            settings.shadowMaxSteps = std::clamp(std::atoi(env), 1, 256);
        // VULKAN_OCTREE_SCREEN_EPS=<px>: A/B capture of the
        // screen-space hit tolerance. 0 keeps the world-space epsilon.
        if (const char* env = std::getenv("VULKAN_OCTREE_SCREEN_EPS")) {
            settings.octreeRaymarchScreenEps =
                std::clamp(static_cast<float>(std::atof(env)), 0.0f, 8.0f);
        }
        // VULKAN_BENCH_EXIT_AFTER=<frames>: request a clean exit (and the
        // normal exit screenshot) after N frames rendered once content is
        // ready. Used by scripts/compare_raymarch_eps.sh; 0 disables.
        if (const char* env = std::getenv("VULKAN_BENCH_EXIT_AFTER")) {
            const long frames = std::atol(env);
            benchExitAfterFrames_ = frames > 0 ? static_cast<uint64_t>(frames) : 0;
        }
        // VULKAN_SCENE_WINDOW=1: open the active scene in a tiled scene window
        // once content is ready (headless window-workspace validation).
        if (std::getenv("VULKAN_SCENE_WINDOW") != nullptr)
            sceneWindowAutoOpen_ = true;
        // VULKAN_SCENE_WINDOW_TEST=1: create a second Test scene and tile both,
        // validating the split-screen workspace headlessly.
        if (std::getenv("VULKAN_SCENE_WINDOW_TEST") != nullptr)
            sceneWindowTestPhase_ = 0;
        if (const char* action = std::getenv("VULKAN_SCENE_WINDOW_ACTION"))
            sceneWindowAction_ = action;
        // VULKAN_CAMERA_PATH=static|pan5|pan60|dolly|strafe: deterministic
        // benchmark camera derived from VULKAN_CAMERA (or the default pose).
        // The path advances once per update; dolly/strafe use 1 m and 0.5 m
        // per frame at the nominal 60 fps benchmark cadence.
        benchCamera_.configureFromEnvironment(camera);

        // VULKAN_DROPLET_DT forces a fixed per-frame simulation delta (headless
        // validation on slow software rasterizers, where the real frame delta
        // is clamped to 0.1 s and the fall would take minutes of wall time).
        if (const char* env = std::getenv("VULKAN_DROPLET_DT")) {
            dropletForcedDt = std::max(0.0f, static_cast<float>(std::atof(env)));
        }
        // VULKAN_DROPLET_RADIUS overrides the particle radius (visibility in
        // low-resolution captures).
        if (const char* env = std::getenv("VULKAN_DROPLET_RADIUS")) {
            settings.dropletRadius = std::max(0.05f, static_cast<float>(std::atof(env)));
        }

    }

    void createSceneInfrastructure(const std::function<void(const char*)>& step) {
        // Build the scene descriptor layouts/sets. Owned by the application (not by
        // the generic VulkanApp framework) so the engine core stays agnostic about
        // scene bindings. Must exist before SceneRenderer::init() writes the static
        // descriptor set below.
        sceneDescriptorLayout = std::make_unique<SceneDescriptorLayout>();
        sceneDescriptorLayout->create(*this);
        playSetupAlert("setup-layout");
        step("scene descriptor layout");

        // Build the scene render queues from the parallel graphics-family queue
        // pool built by VulkanApp::createLogicalDevice. They alias graphicsQueue
        // when the device exposes fewer physical graphics queues. Owned via the
        // generic VulkanApp::sceneQueues member (forward-declared; the framework
        // only forwards), so the engine core stays agnostic about scene staging.
        sceneQueues = std::make_unique<SceneQueues>();
        sceneQueues->configure(getParallelGraphicsQueues(), getGraphicsQueue());
        {
            const VkQueue graphics = getGraphicsQueue();
            auto status = [graphics](VkQueue q) {
                return q == graphics ? "aliased" : "dedicated";
            };
            std::cout << "[SceneQueues] solid=" << status(sceneQueues->solidQueue)
                      << " sky=" << status(sceneQueues->skyQueue)
                      << " sdf=" << status(sceneQueues->sdfQueue)
                      << " vegetation=" << status(sceneQueues->vegetationQueue)
                      << " brush=" << status(sceneQueues->brushQueue)
                      << " bbox=" << status(sceneQueues->bboxQueue)
                      << std::endl;
        }

        sceneRenderer = new SceneRenderer();
        // Settings already default to the Minimal tier; apply it once here so
        // the renderer-owned gates (atmospheric rays, wind) match that tier
        // before any headless env override is parsed.
        applyGraphicsPreset(GraphicsQuality::Minimal);
        applyAtmosphereEnvOverrides();
        applyCloudEnvOverrides();
        applySkyEnvOverrides();
        // Initialize application-owned water params with two default elements
        {
            // First (default) water material: shore waves enabled. All other
            // layers keep the struct default (enableWaves = false), i.e. calm.
            WaterSettings wp0 = WaterSettings();
            wp0.enableWaves = true;
            waterParams.push_back(wp0);
        }
        {
            WaterSettings wp = WaterSettings();
            wp.noiseOctaves = 1;
            wp.causticColor = glm::vec3(1.0f, 0.98f, 0.9f); // sunlight tint
            // One water region: a single green tint for this demo layer.
            wp.waterColor = glm::vec3(0.03f, 0.30f, 0.12f);
            wp.waterTint = 0.6f;
            wp.causticIntensity = 0.2f;
            wp.causticSoftness = 0.5f;
            wp.tessMinLevel = 2.0f;
            wp.tessMaxLevel = 16.0f;
            // Polished mirror like layer 2: a 100% mirror transmits nothing,
            // so refraction is off (it would only be masked out anyway) and
            // the partial-mirror shoreline dissolve never applies.
            wp.enableRefraction = false;
            wp.reflectionStrength = 1.0f;
            wp.fresnelPower = 1.0f;
            waterParams.push_back(wp); // Add a third layer to demonstrate pagination in UI even without texture arrays
        }
        {
            WaterSettings wp = WaterSettings();
            wp.enableRefraction = false;
            wp.noiseOctaves = 0;
            wp.noisePeriod = 0.0f;
            wp.causticColor = glm::vec3(1.0f, 1.0f, 1.0f);
            // White -> black depth-region ramp for this stylized demo layer.
            wp.waterColor = glm::vec3(0.04f, 0.22f, 0.36f); // one water region
            wp.waterTint = 1.0f;
            wp.causticIntensity = 0.0f; // caustics off on this layer
            wp.waveAmplitude = 0.0f;
            wp.blurRadius = 4.0f;
            wp.enableBlur = true;
            wp.reflectionStrength = 1.0f;
            wp.fresnelPower = 1.0f;
            wp.tessMinLevel = 1.0f;
            wp.tessMaxLevel = 1.0f;
            waterParams.push_back(wp); // Add a third layer to demonstrate pagination in UI even without texture arrays
        }
    }

    void createWorldAndBrushes() {
        // Create scene objects and build the octree synchronously in setup().
        // Chunk tessellation is deferred and processed on a background thread.
        // Vulkan GPU uploads happen on the main thread via processPendingMeshes().
        scenePicker_.addBookmark(
            reinterpret_cast<const char*>(u8"\uf07c##scene_bm_scenes"),
            "Go to project scenes folder",
            std::filesystem::path("scenes"));

        // Scene tabs: tab 0 owns its own World (octrees + ChunkManager) and
        // camera. Only the active tab is wired into `world` and the renderer.
        // Scene documents: the manager owns every tab (world + camera) and
        // mirrors the active one into `world`/`camera` through the references
        // captured at construction.
        if (!sceneManager_) {
            sceneManager_ = std::make_unique<scene::SceneManager>(
                sceneTypes_, camera, world);
            sceneManager_->setHost(this);
            sceneManager_->setCameraPoseOverride(
                std::getenv("VULKAN_CAMERA") != nullptr);
            sceneManager_->createInitialTab();
        }
        // Global tree layers are app-owned. The CPU build starts lazily when
        // the first tab that adopts them (Main, Open World or a loaded file)
        // asks for them, so Lisbon/Madeira/Test tabs never pay for the shared
        // forest they do not use. It runs in the background and is published
        // from postSubmit().
        if (!biomeTreeCache_) {
            biomeTreeCache_ = std::make_shared<sceneforest::BiomeTreeCache>();
        }
        if (!globalTrees_) {
            globalTrees_ = std::make_unique<GlobalTrees>(biomeTreeCache_);
        }
        world = &sceneManager_->activeWorld();
        camera = sceneManager_->activeCamera();
        sceneRenderer->setWorld(world);

        // VULKAN_GENERATE_SCENE=main|openworld|lisbon|madeira|test:
        // build the procedural landscape headlessly (the File > Generate Scene
        // menu entry) so
        // atmospheric captures have real terrain, mountains and vegetation
        // instead of the empty initial tab. Asynchronous like the menu path:
        // VULKAN_BENCH_EXIT_AFTER waits for sceneContentReady() before it
        // starts counting, so the capture happens on finished content.
        if (const char* gen = std::getenv("VULKAN_GENERATE_SCENE")) {
            const std::string kind(gen);
            if (kind == "main") {
                sceneManager_->requestGenerate(scene::kMainType, {});
            } else if (kind == "openworld") {
                sceneManager_->requestGenerate(scene::kOpenWorldType, {});
            } else if (kind == "lisbon") {
                sceneManager_->requestGenerate(scene::kLisbonType, {});
            } else if (kind == "madeira") {
                sceneManager_->requestGenerate(scene::kMadeiraType, {});
            } else if (kind == "test") {
                scene::LoadOptions options;
                options.testShape = selectedTestShape_;
                sceneManager_->requestGenerate(scene::kTestType, options);
            }
            std::cout << "[MyApp] headless scene generation requested: "
                      << kind << std::endl;
        }

        // Try the remote chunk server first; on any failure the local octrees
        // stay authoritative (see useRemote guards below). The octree explorer
        // always shows the LOCAL scene (empty in remote mode) — remote chunks
        // live in RemoteScene stub nodes, not in an octree.
        if (!remoteDisabled) {
            RemoteScene::Endpoint ep;
            if (parseRemoteEndpoint(remoteEndpoint, ep)) {
                auto remote = std::make_unique<RemoteScene>();
                if (remote->connect(ep)) {
                    useRemote = true;
                    remoteScene = std::move(remote);
                    world->setActiveScene(remoteScene.get());
                    std::cout << "[MyApp::setup] rendering RemoteScene from "
                              << ep.host << ":" << ep.port << "\n";
                }
            } else {
                std::cout << "[MyApp::setup] bad remote endpoint '" << remoteEndpoint
                          << "'; keeping LocalScene\n";
            }
        }
        if (!useRemote) {
            std::cout << "[MyApp::setup] rendering LocalScene\n";
        }
        playSetupAlert("setup-world");

        octreeExplorerWidget = std::make_shared<OctreeExplorerWidget>(&world->scene(), &camera);
        widgetManager.addWidget(octreeExplorerWidget);
        std::vector<BrushEntry>& entries =  brushManager.getEntries();
        entries.clear();
        entries.resize(3);

        entries[0] = BrushEntry();
        entries[0].sdfType = 1;
        entries[0].materialIndex = 0;
        entries[0].translate = glm::vec3(0.0f, 128.0f, 0.0f);
        entries[0].scale = glm::vec3(64.0f);
        entries[0].hsv = glm::vec3(0.0f, 0.5f, 0.5f);
        entries[1] = BrushEntry();
        entries[1].sdfType = 1;
        entries[1].materialIndex = 1;
        entries[1].translate = glm::vec3(512.0f, 0.0f, 0.0f);
        entries[1].scale = glm::vec3(128.0f);
        entries[1].hsv = glm::vec3(120.0f, 0.8f, 1.0f);
        entries[2] = BrushEntry();
        entries[2].sdfType = 3;
        entries[2].materialIndex = 2;
        entries[2].translate = glm::vec3(-512.0f, 0.0f, 0.0f);
        entries[2].scale = glm::vec3(128.0f);
        entries[2].hsv = glm::vec3(240.0f, 0.7f, 1.0f);
        // minSize = tessellation frontier (MainSceneLoader default 30); the
        // octree walk emits cells at every ladder level (chunkLod 1..5) and
        // the GPU cull keeps the level matching the camera distance.
        // build() creates the {onAdded, onDeleted} renderer lambdas for each
        // scene layer; the dedup collectors in front of them (fed to
        // Scene::loadScene/action and Octree::apply) replay final per-node
        // state into these handlers on the tessellation threads.
        // sceneForChanges is the ACTIVE scene (remote stubs or local octree).
        ensureLayerHandlers();

        // Scene starts empty — use File > Generate Map to populate it.
    }

    // S1: final main-thread wiring after the four async renderer groups have
    // completed. Runs between frames (the boot loop calls it after present),
    // so ImGui descriptor creation during renderer init is safe.
    void finishRendererInit() {
        if (!sceneRenderer) return;
        sceneRenderer->finishInit(this, &textureArrayManager, &materialManager, waterParams,
                                  &materialMixManager);

        // H3 (perf report 29): seed the debug collection gates from the settings
        // before any chunk is built, so the default (both overlays off) never
        // runs the SDF-cube / bounding-box subtree walks or retains their
        // records. Runtime toggles are applied per frame in postSubmit().
        applyDebugOverlaySettings();

        // Bind the video texture array now that both the service (setupTextures)
        // and the video layer renderer exist.
        if (sceneRenderer->videoRenderer) {
            sceneRenderer->videoRenderer->setVideoTexture(this, videoTextureService.get());
        }

        // Re-wire impostors now that VegetationRenderer::init() has stored the render pass.
        if (impostorService) impostorService->rewire();

        printf("[MyApp::setup] Created and initialized SceneRenderer\n");
    }

    void createTextureViewerPanel() {
        textureViewer = std::make_shared<TextureViewerWidget>();
        textureViewer->init(&textureArrayManager, &materials);
        textureViewer->setImageCount(static_cast<uint32_t>(textureTriples_.size()));
        textureViewer->setVideoSlotNamesProvider([this]() {
            std::vector<std::string> names;
            if (!videoTextureService) return names;
            const uint32_t capacity = videoTextureService->slotCapacity();
            names.resize(capacity);
            for (const auto& s : videoTextureService->states()) {
                if (s.slot >= capacity) continue;
                char label[128];
                std::snprintf(label, sizeof(label), "%u: %s", s.slot, s.name.c_str());
                names[s.slot] = label;
            }
            for (uint32_t i = 0; i < capacity; ++i) {
                if (names[i].empty()) names[i] = std::to_string(i) + ": <empty>";
            }
            return names;
        });
        textureViewer->setVideoService(videoTextureService.get());
        textureViewer->setVideoMaterialIndex(videoCubeMaterialIndex);
        textureViewer->setOnFocusVideoCube([this]() {
            // In front of the demo cube at (0,512,4096); yaw 180 faces +Z.
            camera = Camera(glm::vec3(0.0f, 700.0f, 3300.0f), Math::eulerToQuat(180.0f, 0.0f, 0.0f));
        });
        textureViewer->setVideoPreviewProvider([this](uint32_t slot, int map) -> ImTextureID {
            if (!videoTextureService) return 0;
            switch (map) {
                case 0: return videoTextureService->previewTexture(slot);
                case 1: return videoTextureService->derivedPreviewTexture(slot, 0); // normal
                case 2: return videoTextureService->derivedPreviewTexture(slot, 1); // height/bump
                case 3: return videoTextureService->derivedPreviewTexture(slot, 2); // roughness/spec
                default: return 0;
            }
        });
        textureViewer->setOnMaterialChanged([this](size_t idx) {
            materialManager.update(idx, materials[idx], this);
        });
    }

    void createUiWidgets() {
        // ── Weather system: bind every environment target it drives and push
        // the initial look. The default selection (Summer / Partly Cloudy /
        // Afternoon) reproduces the engine's original values, so a fresh scene
        // is unchanged until a different season/weather/time is selected.
        weather::WeatherSystem::Targets weatherTargets;
        weatherTargets.light = &light;
        weatherTargets.sky = &sceneRenderer->getSkySettings();
        weatherTargets.clouds = &sceneRenderer->getCloudSettings();
        weatherTargets.atmosphere = &sceneRenderer->getAtmosphereSettings();
        weatherTargets.water = &waterParams;
        if (sceneRenderer->vegetationRenderer) {
            weatherTargets.wind =
                &sceneRenderer->vegetationRenderer->getWindSettings();
        }
        // Water layer params live on the app; the renderer only mirrors them.
        weatherTargets.onWaterChanged = [this]() {
            if (!sceneRenderer || !sceneRenderer->waterRenderer) return;
            for (uint32_t i = 0; i < waterParams.size(); ++i) {
                sceneRenderer->waterRenderer->updateGPUParamsForLayer(
                    i, waterParams[i]);
            }
        };
        weatherSystem.configure(weatherTargets);
        // The sky UBO owns the snow block; give SkySphere a stable pointer to
        // the weather system's live SnowSettings before the first upload.
        if (sceneRenderer->skyRenderer) {
            sceneRenderer->skyRenderer->setSnowSettings(&weatherSystem.snowSettings());
        }
        weatherSystem.applyImmediately();
        // Headless look selection (VULKAN_SEASON / VULKAN_WEATHER /
        // VULKAN_TIME / VULKAN_SNOW*); must run after the default look so an
        // explicit request wins.
        weatherSystem.applyEnvOverrides();
        // Headless overrides were parsed before this boot stage; re-assert
        // them so the weather defaults never mask an explicit env request.
        applyAtmosphereEnvOverrides();
        applyCloudEnvOverrides();
        applySkyEnvOverrides();
        applySunEnvOverride();

        physicsWidget = std::make_shared<PhysicsWidget>(settings);
        widgetManager.addWidget(physicsWidget);
        // Create settings widget (was missing previously)
        settingsWidget = std::make_shared<SettingsWidget>(
            settings, &sceneRenderer->getAtmosphereSettings(),
            &sceneRenderer->getCloudSettings(), &sceneRenderer->getSkySettings());
        // One weather window with tabs for the light/sky/stars/clouds/
        // atmosphere/water/wind blocks (their standalone windows are gone).
        weatherWidget = std::make_shared<WeatherWidget>(
            weatherSystem, light, sceneRenderer->getSkySettings(),
            sceneRenderer->getCloudSettings(),
            sceneRenderer->getAtmosphereSettings(),
            sceneRenderer->waterRenderer.get(), &waterParams,
            sceneRenderer->vegetationRenderer.get(), &settings);

        // Right-aligned main-UI preset buttons (publishes SetGraphicsQualityEvent).
        graphicsQualityWidget = std::make_shared<GraphicsQualityWidget>(&eventManager);

        renderTargetsWidget = std::make_shared<RenderTargetsWidget>(
            this,
            sceneRenderer, sceneRenderer->solidRenderer.get(), sceneRenderer->skyRenderer.get());
        if (renderTargetsWidget) renderTargetsWidget->setFrameInfo(getCurrentFrame(), getWidth(), getHeight());

        cameraWidget = std::make_shared<CameraWidget>(&camera);
        controllerParametersWidget = std::make_shared<ControllerParametersWidget>(&controllerManager, &brushManager);
        gamepadWidget = std::make_shared<GamepadWidget>(&controllerManager, &nunchukPublisher);
        // Auto-connect to a Wiimote (with or without Nunchuk) on startup.
        nunchukPublisher.connect();
        vulkanResourcesManagerWidget = std::make_shared<VulkanResourcesManagerWidget>(&resources);
        vulkanResourcesManagerWidget->updateWithApp(this);
        queueTimelineWidget = std::make_shared<QueueTimelineWidget>(this);
        queueTimelineWidget->updateWithApp(this);
        raymarchWidget = std::make_shared<RaymarchWidget>(
            sceneRenderer->sdfRenderer.get(), &camera,
            sceneRenderer->vegetationRenderer.get(), &settings);
        // Bladed grass tufts (triangle blades + captured impostors).
        grassWidget = std::make_shared<GrassWidget>(sceneRenderer->vegetationRenderer.get());
        // TestScene shape selector: only drawn while a TestObjects tab is
        // active; the callback defers the rebuild to postSubmit.
        testSceneWidget = std::make_shared<TestSceneWidget>(
            [this](TestShape shape) { selectTestShape(shape); });
        // Live tree editor. The apply callback stores the snapshot on the active
        // tab and asks for a rebuild only while the tree itself is on screen;
        // parameter edits made under another shape are kept for later.
        treeWidget = std::make_shared<TreeWidget>(
            [this](const tree::TreeParameters& params) {
                treeParams_ = params;
                if (!sceneManager_) return;
                sceneManager_->setActiveTreeParams(params);
                if (isTreeShape(selectedTestShape_)) {
                    sceneManager_->requestTestShape(selectedTestShape_,
                                                    params);
                }
            },
            [this](TestShape shape) { selectTestShape(shape); },
            [this](tree::TreePreset preset) {
                if (preset == tree::TreePreset::Count) return;
                selectTestShape(testShapeForTreePreset(preset));
            });
        // Generic SDF fire volume (spec §19) is the fire path; flame
        // anchors stream in from brush-4 lava chunks as they publish (see
        // SceneRenderer::processPendingMeshes ingest hook).
        if (sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->setRenderMode(SdfRenderer::RenderMode::Volume);
        }
        mp3Widget = std::make_shared<MusicWidget>();

        // Radial menu (input-agnostic overlay, not a Widget subclass)
        radialMenu = std::make_shared<RadialMenu>();
        radialMenuHandler = std::make_unique<RadialMenuHandler>(
            getWindow(), &eventManager, radialMenu.get(),
            &nunchukPublisher, &gamepadPublisher, &controllerManager,
            &brushManager, &textureArrayManager, &light);
        radialMenuHandler->setupPages();
  // Create octree explorer widget bound to loaded scene
    }

    void registerUiWidgets() {
        widgetManager.addWidget(textureViewer);
        widgetManager.addWidget(cameraWidget);
        widgetManager.addWidget(controllerParametersWidget);
        widgetManager.addWidget(gamepadWidget);
        widgetManager.addWidget(settingsWidget);
        widgetManager.addWidget(graphicsQualityWidget);
        widgetManager.addWidget(weatherWidget);
        widgetManager.addWidget(renderTargetsWidget);
        widgetManager.addWidget(vulkanResourcesManagerWidget);
        widgetManager.addWidget(queueTimelineWidget);
        widgetManager.addWidget(raymarchWidget);
        widgetManager.addWidget(grassWidget);
        widgetManager.addWidget(testSceneWidget);
        widgetManager.addWidget(treeWidget);
        widgetManager.addWidget(mp3Widget);
        widgetManager.addWidget(impostorWidget);
        widgetManager.addWidget(foliageWidget);
    }

    void setupInputAndCamera() {
        // Subscribe event handlers
        eventManager.subscribe(&camera);  // Camera handles translate/rotate events
        eventManager.subscribe(this);     // MyApp handles close/fullscreen events

        // Mouse input needs the GLFW window to poll cursor / chain scroll.
        mousePublisher.attachWindow(getWindow());
        
        // Set up camera projection matrix
        float aspectRatio = static_cast<float>(getWidth()) / static_cast<float>(getHeight());
        glm::mat4 proj = glm::perspective(glm::radians(60.0f), aspectRatio, settings.nearPlane, settings.farPlane);
        proj[1][1] *= -1; // Vulkan Y-flip
        camera.setProjection(proj);
        
        // Position camera to view the terrain
        printf("[Camera Setup] Final Position: (%.1f, %.1f, %.1f)\n", camera.getPosition().x, camera.getPosition().y, camera.getPosition().z);
        printf("[Camera Setup] Forward: (%.3f, %.3f, %.3f)\n", camera.getForward().x, camera.getForward().y, camera.getForward().z);
    }

    void createBrushAndLayerWidgets() {
        // Create brush3dWidget after setupTextures() so loadedTextureLayers is set.
        brush3dWidget = std::make_shared<Brush3dWidget>(&textureArrayManager, loadedTextureLayers, brushManager, &eventManager);
        brush3dWidget->setScene(&world->activeScene());
        // Brush mapper: per-brush image source (Image / TextureMixer / Video).
        brush3dWidget->setBrushMap(&brushMap, static_cast<uint32_t>(textureTriples_.size()),
                                   static_cast<uint32_t>(mixerParams.size()));
        brush3dWidget->setOnBrushMapChanged([this](size_t idx) {
            if (idx < brushMap.size()) materialManager.updateBrushMap(idx, brushMap[idx], this);
        });
        widgetManager.addWidget(brush3dWidget);

        // Separate target-SDF window for two-SDF interpolation.
        brushInterpolationWidget = std::make_shared<BrushInterpolationWidget>(brushManager);
        widgetManager.addWidget(brushInterpolationWidget);

        // Dynamic scene layers + per-layer renderer selection.
        layersWidget = std::make_shared<LayersWidget>(&world->activeScene(), sceneRenderer,
            [this]() { syncLayers(); },
            [this](Layer::Id layer) { repopulateLayer(layer); });
        // Global tree layers are raymarched, never chunk-meshed: a gate change
        // only marks the node table dirty (real/far hand-off) and re-uploads
        // the billboard assets.
        layersWidget->setOnGlobalLayerChanged([this](Layer::Id layer) {
            (void)layer;
            markRaymarchWorldDirty();
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
            if (sceneRenderer && sceneRenderer->treeImpostorRenderer) {
                refreshTreeImpostorAssets();
            }
        });
        widgetManager.addWidget(layersWidget);
        playSetupAlert("setup-ui");
    }

    void createProfilingResources() {
        profiler_.create(this);
    }

    void scheduleInitialSceneLoad() {
        // The app starts with an EMPTY local scene. Nothing is loaded or
        // generated until the user picks a scene loader from File > Generate
        // Scene, or loads a saved .scene file.
        if (useRemote) {
            remoteLoadPending = true;
            std::cout << "[MyApp::setup] Loading chunks from remote server on first frame\n";
            return;
        }

        // Headless tab-switch validation: start with a populated tab, then
        // create/load a second tab and switch back (see postSubmit).
        if (std::getenv("VULKAN_TAB_TEST") != nullptr) tabTestPhase_ = 0;

        // Headless deterministic tests keep their explicit loaders without
        // changing the interactive default (which stays empty). Requests flow
        // through SceneManager exactly like the File menu.
        if (const char* scenePath = std::getenv("VULKAN_SCENE")) {
            sceneManager_->requestLoadFile(scenePath);
            std::cout << "[MyApp::setup] loading scene file '" << scenePath
                      << "' (VULKAN_SCENE)\n";
        } else if (std::getenv("VULKAN_BLEND_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kBlendTestType, {});
            std::cout << "[MyApp::setup] Blend test scene selected\n";
        } else if (std::getenv("VULKAN_PATTERN_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kPatternTestType, {});
            std::cout << "[MyApp::setup] Pattern test scene selected\n";
        } else if (std::getenv("VULKAN_DISPLACEMENT_TEST") != nullptr) {
            sceneManager_->requestGenerate(scene::kDisplacementTestType, {});
            std::cout << "[MyApp::setup] Displacement test scene selected\n";
        } else if (std::getenv("VULKAN_MUSIC_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kMusicType, {});
            std::cout << "[MyApp::setup] Music scene selected\n";
        } else if (std::getenv("VULKAN_TEST_SCENE") != nullptr) {
            if (const char* shapeEnv = std::getenv("VULKAN_TEST_SHAPE")) {
                const int index = std::atoi(shapeEnv);
                if (index >= 0 && index < static_cast<int>(TestShape::Count)) {
                    selectedTestShape_ = static_cast<TestShape>(index);
                }
            }
            {
                const tree::TreePreset preset =
                    treePresetForShape(selectedTestShape_);
                if (preset != tree::TreePreset::Count) {
                    treeParams_ = tree::treePresetParameters(preset);
                }
            }
            scene::LoadOptions options;
            options.testShape = selectedTestShape_;
            sceneManager_->requestGenerate(scene::kTestType, options);
            std::cout << "[MyApp::setup] Test Objects scene selected: "
                      << kTestShapeNames[static_cast<size_t>(selectedTestShape_)]
                      << "\n";
        } else if (std::getenv("VULKAN_OPEN_WORLD") != nullptr) {
            sceneManager_->requestGenerate(scene::kOpenWorldType, {});
            std::cout << "[MyApp::setup] Open World scene selected\n";
        } else if (std::getenv("VULKAN_LISBON") != nullptr) {
            sceneManager_->requestGenerate(scene::kLisbonType, {});
            std::cout << "[MyApp::setup] Lisbon scene selected\n";
        } else if (std::getenv("VULKAN_MAIN_SCENE") != nullptr) {
            sceneManager_->requestGenerate(scene::kMainType, {});
            std::cout << "[MyApp::setup] Main scene selected\n";
        } else {
            // Empty scene is a valid ready state; the manager's initial tab
            // is already marked ready and the renderer presents an empty world.
            std::cout << "[MyApp::setup] Empty scene: use File > Generate Scene "
                         "or File > Load Scene...\n";
        }
    }


    // Move vegetation texture setup into its own method for clarity
    void setupVegetationTextures();
    // Stream the selected brush entry's SDF description into the per-frame
    // BrushSdfUBO (preview raymarch + solid PAINT/REMOVE intersection).
    void updateBrushPreview(uint32_t frameIndex);
    // Apply the selected brush SDF to the main scene's octree on the selected layer
    void applyBrushToScene();
    // ── Loader event listeners (Main scene infinite terrain) ─────────────
    // Attach/detach the active tab's loader-owned handler. Detaching before a
    // loader is replaced or destroyed keeps EventManager free of dangling
    // pointers; attaching resets the camera baseline so the new tab gets an
    // initial CameraMovedEvent on the next update.
    void attachTerrainListener(scene::SceneTab* tab);
    void detachTerrainListener();
    void publishCameraMovedEvent();
    // Runs deferred listener work after present and dispatches the returned
    // layer change collectors (never inside frame recording).
    void processTerrainListenerWork();
    // Apply one brush event to a layer's octree (shared by live apply and undo
    // replay); does not record history or advance previousTranslate.
    void applyBrushEventToLayer(const BrushEntry& entry, const glm::vec3& sweepStart, Layer::Id layer);
    // Push the brush's secondary-SDF authoring/segment state into its material.
    void syncBrushMaterialDisplacement(const BrushEntry& entry);
    // Serialize/restore the layer base and manage the per-layer brush stack.
    void ensureBrushBase(Layer::Id layer, Octree& tree);
    void recordBrushEvent(Layer::Id layer, const BrushHistoryEvent& event);
    void undoBrushLayer(Layer::Id layer, bool group);
    void clearBrushHistory();
    void pollBrushUndo();
    // ── Multi-scene window workspace ─────────────────────────────────────
    // Opens/focuses/closes tiled scene windows and owns their GPU views. The
    // tab bar remains the scene switcher for minimized scenes.
    void openSceneWindow(const scene::SceneTab* tab);
    void minimizeSceneWindow(const scene::SceneTab* tab);
    void closeAllSceneWindows();
    void tileAllSceneWindows();
    void pruneSceneWindows();
    void layoutSceneWindows();
    void updateSceneViewRenderers();
    void prepareSceneViewFrame(uint32_t frameIdx);
    void renderSceneWindowsUi();
    void recreateSceneViewTextures(SceneViewState& view);
    void destroySceneView(SceneViewState& view);
    void destroyAllSceneViews();
    SceneViewState* findSceneView(const scene::SceneTab* tab);
    SceneViewState* ensureSceneView(const scene::SceneTab* tab);
    int sceneTabIndex(const scene::SceneTab* tab) const;
    scene::SceneTab* activeSceneTab();

    // scene::SceneHost: GPU/renderer half of the scene lifecycle. SceneManager
    // owns tabs, cameras and the content thread; these hooks bind a tab to the
    // single shared render stack.
    void prepareContentLoad(scene::SceneTab& tab) override;
    void prepareLoadOptions(scene::LoadOptions& options) override;
    scene::LoadContext makeLoadContext(scene::SceneTab& tab) override;
    void contentLoadFinished(scene::SceneTab& tab, bool ok) override;
    void prepareTabSwitch(scene::SceneTab& from, scene::SceneTab& to) override;
    void finishTabSwitch(scene::SceneTab& to) override;
    void tabCreated(scene::SceneTab& tab) override;
    // Applies a TestShape selection: records the UI preference and asks the
    // manager for a rebuild using the current tree snapshot.
    void selectTestShape(TestShape shape);
    bool gpuBusy() const override;
    void configureSecondaryPatternMaterials(bool musicScene);
    // Headless-only A/B overrides for the secondary-SDF pattern materials.
    // Applied after configurePatterns so the scripted scene defaults cannot
    // overwrite the environment's geometry/operation choices.
    void applyPatternTestOverrides();
    // Headless visual acceptance preset for the blend test scene. Applied
    // after the catalogue pattern defaults, like applyPatternTestOverrides.
    void applyBlendTestOverrides();
    // MusicScene: push the current analysis frame into the nine secondary-SDF
    // pattern materials (CPU-side; the shader only reads the material fields).
    void applyMusicSceneAudio();
    // Content predicates forwarded to the manager (single source of truth).
    bool sceneContentLoading() const {
        return sceneManager_ && sceneManager_->contentLoading();
    }
    bool sceneContentReady() const {
        return sceneManager_ && sceneManager_->contentReady();
    }
    bool sceneContentBusy() const {
        return sceneManager_ && sceneManager_->contentBusy();
    }
    // Start the scene server if settings.serveScene is set and it is not
    // running. Called before tessellation dispatch so the server sees every
    // chunk event of a fresh content build.
    void startSceneServerIfEnabled();
    // ── Agent control API ─────────────────────────────────────────────────
    // Wire the JSON text handler and /render handler into the SceneServer.
    void installAgentHandlers();
    // Transport-thread entry points. Self-contained JSON responses; never throw.
    std::string agentText(const std::string& payload);
    bool agentRender(const AgentRenderRequest& request, AgentRenderResult& out,
                     std::string& error);
    // Render-thread command pump (update/updateBoot) and deferred brush apply
    // (postSubmit). `deferred` is set when the command parked a continuation
    // (the brush tasks) instead of producing its response immediately.
    void drainAgentTasks();
    std::string executeAgentCommand(const std::string& payload,
                                    const std::shared_ptr<AgentResult>& result,
                                    bool& deferred);
    void processAgentBrushTasks();
    // Shared helpers for the render/WS entry points.
    bool enqueueAgentCommand(const std::string& payload, std::string& response,
                             int timeoutMs = 30000);
    bool parseAgentRenderRequest(const agentjson::Value& command,
                                 AgentRenderRequest& request) const;
    bool captureAgentFrame(const AgentRenderRequest& request, AgentRenderResult& out,
                           std::string& error);
    void applyAgentCameraPose(const glm::vec3& position, const glm::quat& orientation);
    void agentCameraSnapshot(agentjson::Value& out) const;
    // Builds the GPU droplet sim + renderer for the active scene (once).
    void ensureDroplets();
    void action();
    // Shared scene state reset (join thread, wait GPU, clear meshes/octrees/handlers)
    void resetSceneState(bool clearOctreeContent = true);
    // Replay the deduplicated scene change events into the renderer handlers
    // (replaces UniqueOctreeChangeHandler::handleEvents).
    void dispatchLayerEvents(Layer::Id layer);
    void dispatchAllEvents();
    // Rebuild collectors + renderer handlers for the active scene's current
    // layer list. Safe to call any time on the main thread: grows
    // SceneRenderer states + collectors, rebuilds handlers only when the
    // count changed (existing handlers stay valid — SceneRenderer states are
    // heap-allocated).
    void ensureLayerHandlers();
    // Sync after LayersWidget add/remove: ensure handlers + clear GPU for
    // removed layers. Called from update() (poll) and explicitly by the widget.
    void syncLayers();
    // Re-queue one layer's chunks for tessellation (used after re-enable or
    // renderer switch). Re-emits the layer into its collector and dispatches
    // it on a worker thread; GPU upload follows progressively on the main
    // thread. Safe to call from the UI thread.
    void repopulateLayer(Layer::Id layer);

    // App-global tree layers: install the shared Layer objects into a scene and
    // publish the finished assets once the background build joins.
    void installGlobalLayers(Scene& scene);
    // Per-tab wrapper: terrain scenes adopt the shared forest; Lisbon/Madeira
    // use their own scene-local forest instead.
    void installGlobalLayersForTab(scene::SceneTab& tab);
    // Drops the nine scene-local forest layers (Lisbon/Madeira) when a tab is
    // regenerated as a terrain scene, so the shared ids 3..11 stay free.
    void removeSceneForestLayers(LocalScene& scene);
    // Adds the five Lisbon-owned landmark layers (Cristo Rei, Ponte 25 de
    // Abril, Castelo de São Jorge, Aqueduto das Águas Livres, Padrão dos
    // Descobrimentos) when a Lisbon type is about to be generated. Idempotent
    // by name.
    void ensureLisbonLayers(Scene& scene);
    void ensureSceneForestLayers(Scene& scene);
    void pollGlobalTrees();

    // ── H3 (perf report 29): debug overlay collection gate ─────────────────
    // Applies Settings::showSDFDebug / showBoundingBoxes to the debug
    // renderers' collection bits (startup + every frame, so a widget toggle is
    // picked up). The draw path keeps checking the settings itself; this only
    // starts/stops the subtree walks and their retained records. A false->true
    // transition runs one re-collection pass so the overlay is complete
    // immediately. Main thread only.
    void applyDebugOverlaySettings();

    // One-shot re-collection of both debug overlays for every live chunk
    // (no re-tessellation, no upload). See applyDebugOverlaySettings().

    // ── Octree SDF raymarch (only terrain path) ───────────────────────────
    // CPU signature of the solid-layer list (ids/enabled/renderer/octree
    // pointer) so add/remove/replace/re-renderer changes mark the node table
    // dirty without per-frame tree walks.
    uint64_t raymarchLayerSignature() const;
    // Debounced rebuild + publish of the node table. Mutations mark
    // raymarchDirty_ where they happen (brush apply, scene load), never from
    // chunk-upload traffic: tessellation does not change octree SDF data.
    void refreshRaymarchTable(float deltaTime);
    // Join an in-flight table/vegetation worker before destroying or clearing
    // the scene it reads.
    void waitForRaymarchBuild();
    void waitForRaymarchSamples();
    void pollRaymarchSamples();
    void startRaymarchSamples(std::unique_ptr<PendingRaymarchSamples> job);
    // Worker half of the raymarch rebuild: samples grass positions from the
    // table's surface nodes without touching the renderer or GPU state.
    // `previous` is the immutable published set captured by the worker; with
    // `scoped` set only the buckets that intersect `dirty` are re-placed and
    // the rest are carried over unchanged.
    static bool buildVegetationSamples(const OctreeRaymarchTable& table,
                                       const std::shared_ptr<const std::vector<VegetationBucket>>& previous,
                                       const RaymarchDirtyRegion& dirty,
                                       bool scoped,
                                       std::shared_ptr<const std::vector<VegetationBucket>>& buckets,
                                       size_t& totalSamples,
                                       size_t& grassPatches,
                                       size_t& sampledPatches,
                                       size_t& dirtyBuckets,
                                       size_t& replacedBuckets,
                                       bool& reusedPrevious,
                                       const MaterialVegetationContext* vegetation);
    // Main-thread half: clear the old set and enqueue the worker's buckets.
    // Replaces the previous vegetation set after a table rebuild.
    void generateVegetationFromRaymarchTable();
    // Record/merge the dirty layer region at the paint funnel.
    void markRaymarchDirtyRegion(Layer::Id layer, const glm::vec3& min,
                                 const glm::vec3& max);
    void markRaymarchDirtySphere(Layer::Id layer, const glm::vec3& center,
                                 float radius);
    void markRaymarchWholeLayerDirty(Layer::Id layer);
    void markRaymarchWorldDirty();
    // Copies every live Layer::impostor() into the GPU impostor renderer and
    // reveals/hides the hidden tree layer from the nearest instance distance.
    void refreshTreeImpostorAssets();
    void updateTreeRealLayer();
    // Rebuild and upload the instanced leaf cards when the layer assets or
    // FoliageSettings change. Cheap no-op in the steady state.
    void refreshTreeFoliageAssets();
    bool treeFamilyEnabled(treebiome::Family family) const;

    // Start the background tessellation thread for the current scene. Every
    // layer dispatches on its own thread so all layers tessellate truly in
    // parallel. `completionLog` is printed verbatim once all threads join.
    void startTessellationThreads(const char* completionLog) {
        ensureLayerHandlers();
        std::vector<Layer::Id> ids;
        if (world) {
            Scene& scene = world->activeScene();
            for (size_t i = 0; i < scene.layerCount(); ++i)
                if (const Layer* l = scene.layerAt(i)) ids.push_back(l->id());
        }
        sceneDispatchRunning_.store(true, std::memory_order_relaxed);
        sceneProcessThread = std::thread([this, completionLog, ids]() {
            std::vector<std::thread> workers;
            workers.reserve(ids.size());
            for (Layer::Id id : ids)
                workers.emplace_back([this, id]() { dispatchLayerEvents(id); });
            for (auto& t : workers) t.join();
            sceneDispatchRunning_.store(false, std::memory_order_release);
            std::cout << completionLog;
        });
    }

    // Parse "host:port" into a RemoteScene endpoint. Returns false on garbage.
    static bool parseRemoteEndpoint(const std::string& s, RemoteScene::Endpoint& out) {
        const size_t colon = s.rfind(':');
        if (colon == std::string::npos || colon == 0 || colon + 1 >= s.size()) return false;
        try {
            const int port = std::stoi(s.substr(colon + 1));
            if (port <= 0 || port > 65535) return false;
            out.host = s.substr(0, colon);
            out.port = static_cast<uint16_t>(port);
            return !out.host.empty();
        } catch (...) {
            return false;
        }
    }

    // Download the remote snapshot into the collectors. On failure the caller
    // falls back to LocalScene (collectors are cleared first).
    void loadRemoteScene();
    // Recurring dispatch loop for the live remote stream. Reuses
    // sceneProcessThread (joined by the existing reset/shutdown paths).
    // The loop runs while remoteDispatchRun is set; stopRemoteDispatch()
    // flips it and joins (safe to call in local mode too: no-op).
    std::atomic<bool> remoteDispatchRun{false};
    void startRemoteDispatchLoop() {
        ensureLayerHandlers();
        remoteDispatchRun = true;
        sceneProcessThread = std::thread([this]() {
            std::cout << "[MyApp] remote dispatch loop started\n";
            while (remoteDispatchRun.load()) {
                dispatchAllEvents();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
            }
            std::cout << "[MyApp] remote dispatch loop stopped\n";
        });
    }
    void stopRemoteDispatch() {
        if (remoteDispatchRun.exchange(false)) {
            if (sceneProcessThread.joinable()) sceneProcessThread.join();
        }
    }
    // Disconnect the remote scene first (wakes mesh fetchers blocked on the
    // socket), before any thread joins or pool stops below.
    void stopRemoteStreaming() {
        stopRemoteDispatch();
        if (remoteScene) remoteScene->disconnect();
    }

// (setup implementation defined out-of-line below)

    void update(float deltaTime) override {

        // Agent queue first: camera/scene/layer commands must be applied
        // before input and before this frame's camera-derived state is built.
        drainAgentTasks();

        if (deltaTime > 0.0f) profiler_.times().fps = 1.0f / deltaTime;
        auto cpuUpdateT0 = std::chrono::high_resolution_clock::now();

        // Suppress all normal input when radial menu is visible
        bool radialMenuVisible = radialMenu && radialMenu->IsVisible();

        if (!radialMenuVisible) {
            keyboardPublisher.update(getWindow(), &eventManager, camera, deltaTime, &controllerManager, &brushManager, false);
            gamepadPublisher.update(&eventManager, camera, deltaTime, &controllerManager, &brushManager, false);
            nunchukPublisher.update();
            nunchukPublisher.applyControls(&eventManager, camera, deltaTime,
                                           &controllerManager, &brushManager,
                                            (world && !useRemote && !sceneContentLoading() &&
                                             world->scene().findLayer(LAYER_OPAQUE))
                                                ? world->scene().findLayer(LAYER_OPAQUE)->octree() : nullptr);
        } else {
            // Still poll nunchuk state so Home/A button edge detection works
            nunchukPublisher.update();
            // Poll gamepad left stick for radial menu input
            gamepadPublisher.pollLeftStick();
        }

        // Mouse: suppress when radial menu is visible or ImGui captures mouse.
        // A tiled scene pane is an ImGui window, but its image area is the 3D
        // viewport: allow look/drag there while real widgets still win.
        bool mouseSuppressed = (ImGui::GetIO().WantCaptureMouse && !scenePaneCameraHover_)
            || radialMenuVisible;
        mousePublisher.update(&eventManager, camera, &controllerManager,
                             &brushManager, mouseSuppressed);
        eventManager.processQueued();

        // Music analysis advances every frame, even with the UI hidden or the
        // Music widget closed: MusicScene / water read the features in
        // preRenderPass. tick() is main-thread only and never blocks.
        if (mp3Widget) {
            mp3Widget->tick();
            if (sceneRenderer && sceneRenderer->waterRenderer) {
                const AudioFeatures& af = mp3Widget->audioFeatures();
                const bool active = mp3Widget->musicReactiveActive() && af.valid;
                sceneRenderer->waterRenderer->updateMusicAudio(
                    af.amplitude, af.bassEnergy, af.midEnergy, af.highEnergy,
                    af.beatIntensity, active);
            }
        }
        applyMusicSceneAudio();

        // ── Radial menu toggle and input ──
        if (radialMenuHandler) {
            radialMenuVisible = radialMenuHandler->update(loadedTextureLayers);
        }

        // Phase 0: deterministic benchmark camera overrides any input motion
        // after the event queue has been processed.
        applyBenchCameraPath();

        // Every camera path above has now run (input, agent commands, bench
        // path). Publish the resulting pose once so camera-following systems
        // see all of them through one event instead of polling.
        publishCameraMovedEvent();

        // Headless window-workspace validation: open the active scene in a
        // tiled window as soon as its content is displayable.
        if (sceneWindowAutoOpen_ && !sceneWindowAutoOpened_ &&
            sceneManager_ && sceneContentReady() && !sceneContentLoading()) {
            openSceneWindow(activeSceneTab());
            sceneWindowAutoOpened_ = true;
        }

        // Headless split-screen validation: one extra Test tab, then tile both.
        if (sceneWindowTestPhase_ >= 0 && sceneManager_ &&
            sceneContentReady() && !sceneContentLoading()) {
            if (sceneWindowTestPhase_ == 0 && sceneManager_->tabCount() == 1) {
                sceneWindowTestPhase_ = 1;
                scene::LoadOptions options;
                options.testShape = selectedTestShape_ == TestShape::DirectionalSphereVoronoi
                    ? TestShape::DirectionalSpherePerlin
                    : TestShape::DirectionalSphereVoronoi;
                sceneManager_->requestNewTab(scene::kTestType, options, true);
                std::cout << "[SceneWindows] second Test tab requested\n";
            } else if (sceneWindowTestPhase_ == 1 &&
                       sceneManager_->tabCount() >= 2) {
                sceneWindowTestPhase_ = 2;
                tileAllSceneWindows();
                std::cout << "[SceneWindows] tiled " << sceneManager_->tabCount()
                          << " scenes\n";
            } else if (sceneWindowTestPhase_ == 2 &&
                       !sceneWindowAction_.empty() &&
                       ++sceneWindowActionFrame_ == 4) {
                const scene::SceneTab* focused = sceneWindowLayout_.focused();
                if (sceneWindowAction_ == "maximize") {
                    sceneWindowLayout_.maximize(focused);
                } else if (sceneWindowAction_ == "minimize") {
                    minimizeSceneWindow(focused);
                } else if (sceneWindowAction_ == "close") {
                    const int closeIndex = sceneTabIndex(focused);
                    minimizeSceneWindow(focused);
                    if (closeIndex >= 0 && sceneManager_->tabCount() > 1)
                        sceneManager_->requestClose(static_cast<size_t>(closeIndex));
                } else if (sceneWindowAction_ == "closeall") {
                    closeAllSceneWindows();
                } else if (sceneWindowAction_ == "restore") {
                    sceneWindowLayout_.maximize(focused);
                    sceneWindowLayout_.maximize(nullptr);
                }
                std::cout << "[SceneWindows] action: " << sceneWindowAction_
                          << std::endl;
            }
        }

        // Phase 3 capture helper: count only post-load frames, then request
        // the normal clean exit so the existing exit-screenshot path saves the
        // final swapchain image.
        // Headless captures must wait for the asynchronous raymarch table:
        // counting "content ready" frames before the first revision would
        // capture an empty scene. Remote/inactive raymarch is immediately ready.
        const bool raymarchReady =
            useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
            (raymarchTable_.version != 0 && !raymarchBuildFuture_.valid());
        if (benchExitAfterFrames_ > 0 && sceneContentReady() &&
            !sceneContentLoading() && raymarchReady) {
            if (++benchReadyFrames_ >= benchExitAfterFrames_) {
                std::cout << "[Bench] capture frame reached (" << benchExitAfterFrames_
                          << " ready frames); requesting exit" << std::endl;
                benchExitAfterFrames_ = 0;
                requestClose();
            }
        }


        // Drain the pending mesh queue populated by the background scene-loading
        // thread.  GPU uploads happen here on the main thread so newly generated
        // chunks become visible progressively without blocking the render loop.
        // Process pending meshes at a controlled rate (10 per frame).
        // Chunks closest to the camera are uploaded first. Drains pending
        // entries from the ONE shared queue.
        // S2: while the content worker owns the octrees, skip every scene
        // reader (syncLayers, maxChunkLod, drain/publish). There are no new
        // chunks during the build, and the tree must not be read concurrently.
        if (sceneRenderer && !isLoading && !sceneContentLoading()) {
            // Dynamic layers: pick up LayersWidget add/remove without restart.
            syncLayers();
            // Video-layer mesh uploads stage their indirect commands into the
            // renderer's per-frame cull slot, so the slot must already match the
            // frame being prepared (solid/water set theirs in preRenderPass; the
            // video pass only culls later, after the uploads).
            if (sceneRenderer->videoRenderer) {
                sceneRenderer->videoRenderer->getIndirectRenderer().setCullFrame(getCurrentFrame());
            }
            std::deque<PendingMeshData> pendingBatch;
            sceneRenderer->drainPendingMeshes(pendingBatch, 16);
            sceneRenderer->processPendingMeshes(this, pendingBatch);
        }

        // Octree SDF raymarch: rebuild the node table on a debounce and keep
        // every frame slot's revision current. Uploading here is safe: the
        // frame-slot fence for getCurrentFrame() was waited before update().
        // S2: the table reads the octree; build it only once content is final.
        if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer &&
            sceneContentReady() &&
            !sceneContentLoading()) {
            refreshRaymarchTable(deltaTime);
            sceneRenderer->octreeRaymarchRenderer->upload(getCurrentFrame(), raymarchTable_);
        }

#ifdef DEBUG
        // VRAM headroom watchdog: on 4 GB iGPUs (e.g. Radeon 680M) exceeding
        // device-local memory makes radv/amdgpu cancel the CS -> device lost
        // (observed at the end of the bulk chunk-upload burst). Log the
        // device-local heap usage every ~5 s so regressions are visible in
        // run.log instead of surfacing only as a mysterious device lost.
        if (++vramWatchdogCounter_ >= 300) {
            vramWatchdogCounter_ = 0;
            VkPhysicalDeviceMemoryProperties memProps{};
            vkGetPhysicalDeviceMemoryProperties(getPhysicalDevice(), &memProps);
            VmaBudget budgets[VK_MAX_MEMORY_HEAPS] = {};
            vmaGetHeapBudgets(getVmaAllocator(), budgets);
            uint64_t usedMB = 0, totalMB = 0;
            for (uint32_t h = 0; h < memProps.memoryHeapCount; ++h) {
                if (memProps.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
                    usedMB += budgets[h].usage;
                    totalMB += budgets[h].budget ? budgets[h].budget : memProps.memoryHeaps[h].size;
                }
            }
            std::cout << "[VRAM] device-local " << (usedMB >> 20) << " / "
                      << (totalMB >> 20) << " MB" << std::endl;
        }
#endif

        // Drive the async streaming subsystem each frame. prepareFrameWaits()
        // registers upload completion semaphores with this frame's submit, and
        // processUploads() submits as many queued jobs as staging allows — no
        // fixed per-frame cap. (Terrain/water copies currently still go
        // through IndirectRenderer; this is the integration point for migrating
        // them onto UploadManager.)
        if (sceneRenderer)
            sceneRenderer->streamer.update(this);

        // Streaming uploads stay asynchronous. The raymarch path owns local
        // terrain and does not need the old blocking initial flush; other
        // scene content registers its upload semaphores via prepareFrameWaits().

        // Drain the vegetation placement queue so chunkBuffers is populated
        // before preRenderPass records read barriers.  Must happen here
        // because barriers cannot be emitted inside dynamic rendering, and
        // draw() runs inside beginPass/endPass.
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->processPendingChunks(64);
        }

        mainTime += deltaTime;
        lastFrameDelta = deltaTime;
        // Weather transitions (season/time-of-day/preset) write the live
        // settings blocks before the sky/cloud/atmosphere uploads below.
        weatherSystem.update(deltaTime);
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->setWindTime(mainTime);
            sceneRenderer->vegetationRenderer->setImpostorDistance(settings.impostorDistance);
        }
        if (sceneRenderer && sceneRenderer->foliageRenderer) {
            // Leaf cards follow the shared wind field's global speed: the fBm
            // field's own direction is per-point, so the card sway uses the
            // ambient amplitude with a fixed diagonal for its bulk direction.
            const auto& wind = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindSettings()
                : weather::WindSettings{};
            const glm::vec3 windDirection(0.85f, 0.0f, 0.45f);
            const float windStrength = wind.enabled
                ? std::max(0.0f, wind.fbmAmplitude / 16.0f) : 0.0f;
            // The near cards only need to reach the real-to-impostor hand-off;
            // beyond it the atlas billboards own the tree, so cap the card
            // cull distance at the shared impostor distance.
            foliage::FoliageSettings drawSettings = settings.foliage;
            if (settings.impostorDistance > 0.0f &&
                (drawSettings.cullDistance <= 0.0f ||
                 drawSettings.cullDistance > settings.impostorDistance)) {
                drawSettings.cullDistance = settings.impostorDistance;
            }
            sceneRenderer->foliageRenderer->setSettings(drawSettings);
            sceneRenderer->foliageRenderer->update(
                mainTime, windDirection, windStrength);
            // The far billboards use the same bulk wind so the hand-off
            // between cards and impostors does not change the sway direction.
            if (sceneRenderer->treeImpostorRenderer) {
                sceneRenderer->treeImpostorRenderer->setWind(
                    glm::vec2(windDirection.x, windDirection.z),
                    std::min(1.0f, windStrength));
            }
        }
        if (sceneRenderer && sceneRenderer->skyRenderer) {
            // Frozen clock (reference scenes): a pure function of the sampled
            // time, so separate runs form a reproducible time series.
            const float cloudClock =
                (cloudTimeFreeze_ >= 0.0f) ? cloudTimeFreeze_ : mainTime;
            sceneRenderer->skyRenderer->setCloudTime(cloudClock);
            if (cloudDriftOverride_) {
                cloudWindDrift_ = cloudDriftValue_;
                sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
            }
            // Cloud drift: integrate the shared wind field's ambient fBm
            // velocity at a sky reference point so the cloud pattern travels
            // with the SAME wind the vegetation/water/fire/trails sample. The
            // GPU samples the field per pixel; the bulk offset is a path
            // integral, so the host accumulates it with a CPU mirror of the
            // field (math/WindFieldCpu.hpp). Reference = the camera's XZ at a
            // mid-cloud altitude: a local, smooth sample; the accumulated
            // offset keeps the drift continuous as the camera moves.
            if (sceneRenderer->vegetationRenderer && cloudTimeFreeze_ < 0.0f &&
                !cloudDriftOverride_ &&
                sceneRenderer->vegetationRenderer->getWindSettings().enabled) {
                const auto& ws = sceneRenderer->vegetationRenderer->getWindSettings();
                WindFieldCpu::FbmParams fbm;
                fbm.frequency = ws.fbmFrequency;
                fbm.lacunarity = ws.fbmLacunarity;
                fbm.gain = ws.fbmGain;
                fbm.amplitude = ws.fbmAmplitude;
                fbm.vertical = ws.fbmVertical;
                fbm.seed = ws.fbmSeed;
                fbm.speed = ws.speed;
                fbm.octaves = ws.fbmOctaves;
                const glm::vec3 refPoint(camera.getPosition().x, 3000.0f,
                                         camera.getPosition().z);
                const glm::vec3 windVec =
                    WindFieldCpu::windAmbient(refPoint, mainTime, fbm);
                cloudWindDrift_ += glm::vec2(windVec.x, windVec.z) *
                                   std::max(deltaTime, 0.0f);
                sceneRenderer->skyRenderer->setCloudWindDrift(cloudWindDrift_);
            }
            sceneRenderer->skyRenderer->setCloudsEnabled(settings.cloudsEnabled);
            // Ray-cast quality also drives the sky cloud raymarch (one cloud
            // ray per NxN screen-pixel block).
            sceneRenderer->skyRenderer->setRaycastPixelSize(settings.raycastPixelSize);
            sceneRenderer->skyRenderer->update(this);
        }

        // ── Brush undo (Ctrl+Z, Shift+Ctrl+Z for the <1 s group) ────────────
        pollBrushUndo();

        // ── Brush apply mode (Click vs Drag) ────────────────────────────────
        // In Drag mode, SPACE (keyboard) or B (Wiimote) applies continuously
        // every frame while held, enabling drag-apply across the terrain.
        // In Click mode, the edge-triggered event from the publisher handles
        // the single press — the continuous check below is skipped.
        {
            const ControllerParameters& cp = *controllerManager.getParameters();
            bool applyHeld = false;

            // Keyboard: SPACE held on BRUSH page in Drag mode
            bool spaceHeld = glfwGetKey(getWindow(), GLFW_KEY_SPACE) == GLFW_PRESS;
            if (spaceHeld
                && controllerManager.keyboardContext.activeCategory() == PageCategory::BRUSH
                && cp.keyboardBrushMode == BrushApplyMode::Drag)
            {
                applyHeld = true;
            }

            // Wiimote: B button held on BRUSH page in Drag mode
            // WIIMOTE_BUTTON_B = 0x0004 (defined in wiiuse.h)
            if (!applyHeld) {
                static constexpr uint16_t kWiimoteButtonB = 0x0004;
                WiimoteState wmState = nunchukPublisher.getState();
                bool bHeld = (wmState.buttons & kWiimoteButtonB) != 0;
                if (bHeld
                    && controllerManager.wiimoteContext.activeCategory() == PageCategory::BRUSH
                    && cp.wiimoteBrushMode == BrushApplyMode::Drag)
                {
                    applyHeld = true;
                }
            }

            if (applyHeld) {
                brushApplyToScenePending = true;
            }
        }

        // Camera-distance hand-off between the real tree octree and its baked
        // billboard instances. Runs late so it sees this frame's camera.
        updateTreeRealLayer();
        // Leaf-card rebuild when the Foliage editor or a content rebuild
        // changed the builder inputs. No-op in the steady state.
        refreshTreeFoliageAssets();

        profiler_.times().cpuUpdate = std::chrono::duration<float, std::milli>(
            std::chrono::high_resolution_clock::now() - cpuUpdateT0).count();
    }

    // Begin a ONE_TIME_SUBMIT primary command buffer for an async pass.
    // `name` completes the error context after "vkBeginCommandBuffer failed
    // for"; `tag` selects the log prefix. On failure the buffer is freed and
    // VK_NULL_HANDLE is returned so the caller can decide how to bail out.
    VkCommandBuffer beginAsyncTask(const char* name, const char* tag = "[Async]") {
        VkCommandBuffer cmd = allocatePrimaryCommandBuffer();
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
            std::cerr << tag << " vkBeginCommandBuffer failed for " << name << std::endl;
            freeCommandBuffer(cmd);
            return VK_NULL_HANDLE;
        }
        return cmd;
    }

    void preRenderPass(VkCommandBuffer &commandBuffer) override {

        // M12 (perf report 22): same idle path for a vegetation render-scale
        // change (the veg pass is written on the vegetation queue, so a
        // graphics-scoped wait would not cover it; this is a major rebuild).
        if (sceneRenderer && sceneRenderer->vegetationRenderScale() != settings.vegetationRenderScale) {
            vkDeviceWaitIdle(getDevice());
            sceneRenderer->setVegetationRenderScale(settings.vegetationRenderScale);
            sceneRenderer->recreateVegetationTargets(this, getWidth(), getHeight());
        }
        // C1 (perf report 23): a texture-array resolution change rebuilds the
        // five material arrays (device idle, full re-upload, mixer refresh).
        // Layer indices are resolution-independent, so every consumer binding
        // (materials, mixer targets, pickers) stays valid; this runs once, on
        // the frame the setting changes.
        {
            const uint32_t wantSize = static_cast<uint32_t>(std::clamp(settings.textureArraySize, 256, 4096));
            if (textureArrayManager.layerAmount != 0 && textureArrayManager.width != wantSize) {
                recreateTextureArrays(wantSize);
            }
        }

        uint32_t frameIdx = getCurrentFrame();

        // Per-frame cull buffers: each IndirectRenderer needs its own per-frame
        // compact/visibleCount buffer to avoid cross-frame overwrite races.
        // Must be set BEFORE prepareCull below so culls and drawPrepared use
        // the same per-frame compact/visibleCount slots (setCullFrame in
        // draw() would make every draw read a stale, never-culled slot).
        sceneRenderer->solidRenderer->getIndirectRenderer().setCullFrame(frameIdx);
        if (sceneRenderer->debugSDFRenderer) {
            sceneRenderer->debugSDFRenderer->setCullFrame(frameIdx);
            // The solid IndirectRenderer performs the SDF cube cull + compaction in
            // its OWN IndirectRenderer.comp dispatch (folded into the terrain cull), so point
            // the SDF debug renderer at it to draw from its SDF output buffers.
            sceneRenderer->debugSDFRenderer->setIndirectRenderer(&sceneRenderer->solidRenderer->getIndirectRenderer());
        }
        if (sceneRenderer->boundingBoxRenderer) {
            sceneRenderer->boundingBoxRenderer->setCullFrame(frameIdx);
            // Bounding-box frustum cull is folded into the solid IndirectRenderer's
            // IndirectRenderer.comp dispatch, so draw from its bbox output buffers.
            sceneRenderer->boundingBoxRenderer->setIndirectRenderer(&sceneRenderer->solidRenderer->getIndirectRenderer());
        }

        // Profiling: consume the completed frame's timestamps, then reset the
        // slots owned by this (main) command buffer.
        profiler_.setEnabled(profilingEnabled);
        profiler_.readback(this, frameIdx);
        // VULKAN_BENCH_REPORT=1: steady-state average for the benchmark table.
        // Accumulated here (not in the stats overlay) so headless captures with
        // VULKAN_HIDE_UI report identically. Only counted once the scene content
        // is ready AND the first raymarch revision is published: counting the
        // empty/loading frames reported a 2.9 ms GPU average against a 48.3 ms
        // steady frame (the 867-frame / 32-ready-frame case).
        //
        // T9: the window is tied to the update-side ready counter instead of
        // re-evaluating readiness, so there is exactly one sample per ready
        // frame. The raymarch-publish frame is ready *here* (update() already
        // published the table) but never incremented benchReadyFrames_, so the
        // old gate counted it too and every report said frames=N+1. The
        // no-EXIT_AFTER interactive report (ready counter never advances)
        // keeps the always-open window.
        const bool benchSceneReady =
            sceneContentReady() && !sceneContentLoading() &&
            (useRemote || !sceneRenderer || !sceneRenderer->octreeRaymarchRenderer ||
             (raymarchTable_.version != 0 && !raymarchBuildFuture_.valid()));
        const bool benchWindowOpen =
            benchExitAfterFrames_ == 0 ||
            benchReadyFrames_ > benchSampledReadyFrames_;
        if (benchReport_ && profilingEnabled && benchSceneReady && benchWindowOpen) {
            const app::GpuProfiler::Times& t = profiler_.times();
            benchSumGpu_ += t.gpuTotal();
            benchSumPost_ += t.postProcess;
            benchSumSky_ += t.sky;
            benchSumCpuUpdate_ += t.cpuUpdate;
            benchSumCpuRecord_ += t.cpuRecord;
            benchSumCull_ += t.cull;
            benchSumBrush_ += t.brush;
            benchSumVideo_ += t.video;
            benchSumCards_ += t.cards;
            benchSumImpostors_ += t.impostors;
            benchSumTraversal_ += t.octreeTraversal;
            benchSumSolid_ += t.solidDraw;
            benchSumVeg_ += t.vegetation;
            benchSumCpuRecordCull_ += t.cpuRecordCull;
            benchSumCpuRecordUbo_ += t.cpuRecordUbo;
            benchSumCpuRecordDesc_ += t.cpuRecordDesc;
            benchSumCpuRecordBarrier_ += t.cpuRecordBarrier;
            // T9 tail samples: same population as the means above.
            benchGpuSamples_.push_back(static_cast<double>(t.gpuTotal()));
            benchCpuUpdateSamples_.push_back(static_cast<double>(t.cpuUpdate));
            benchCpuRecordSamples_.push_back(static_cast<double>(t.cpuRecord));
            benchFrames_ += 1;
            benchSampledReadyFrames_ = benchReadyFrames_;
        }
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->readProfile(frameIdx);
        }
        profiler_.resetSlot(commandBuffer, frameIdx, 16, 4);

        auto cpuRecordT0 = std::chrono::high_resolution_clock::now();

        // T6: cpu_record sub-timers. They partition the main-thread record
        // path into cull / UBO build / descriptor update / barrier recording;
        // the async pass bodies are recorded by worker threads, so their join
        // wall time lands in the barrier bucket (the bodies are what record
        // this frame's image-layout transitions and pipeline barriers).
        using CpuRecordClock = std::chrono::high_resolution_clock;
        auto cpuRecordMsSince = [](CpuRecordClock::time_point start) {
            return std::chrono::duration<float, std::milli>(
                CpuRecordClock::now() - start).count();
        };

        // Rebuild projection matrix FIRST so viewProj below reflects current near/far settings
        {
            float aspectRatio = static_cast<float>(getWidth()) / static_cast<float>(getHeight());
            const float fovDegrees = std::clamp(agentFovDegrees_, 10.0f, 150.0f);
            glm::mat4 proj = glm::perspective(glm::radians(fovDegrees), aspectRatio, settings.nearPlane, settings.farPlane);
            proj[1][1] *= -1; // Vulkan Y-flip
            camera.setProjection(proj);
        }

        // Build per-frame UBO (viewProj now includes the updated projection)
        glm::mat4 viewProj = camera.getViewProjectionMatrix();
        uboStatic.viewProjection = viewProj;
        uboStatic.invViewProjection = glm::inverse(viewProj);
        // Debug-only camera dump for tools/overdraw_heatmap.py (the same
        // viewProj the foliage draw consumes this frame).
        if (const char* dumpPath = std::getenv("VULKAN_DUMP_FOLIAGE")) {
            const std::string file = std::string(dumpPath) + ".vp";
            if (FILE* f = std::fopen(file.c_str(), "wb")) {
                std::fwrite(glm::value_ptr(viewProj), sizeof(float), 16, f);
                std::fclose(f);
            }
        }
        uboStatic.viewPosition = camera.getPosition();
        uboStatic.lightDirection = glm::vec3(light.getDirection());
        uboStatic.lightElevation = uboStatic.lightDirection.y;
        // Sun colour * intensity drives every lit surface (and the sky disc);
        // the WeatherSystem authors both, the Light tab edits them directly.
        uboStatic.lightColor = light.getColor() * light.getIntensity();
        // Seasonal foliage target shared by grass, solid foliage materials and
        // tree impostors (weather/Foliage.glsl).
        uboStatic.foliageTint = weatherSystem.foliageTint();
        uboStatic.foliageTintStrength = weatherSystem.foliageTintStrength();
        // Canonical scene UBO fields (see vulkan/ubo/UniformObject.hpp)
        uboStatic.debugMode = settings.debugMode;
        uboStatic.roughnessEnabled = settings.roughnessEnabled ? 1u : 0u;
        uboStatic.ambientOcclusionEnabled = settings.aoEnabled ? 1u : 0u;
        uboStatic.triplanarThreshold = settings.triplanarThreshold;
        uboStatic.triplanarExponent = settings.triplanarExponent;
        uboStatic.tessNearDist = settings.tessMinDistance;
        uboStatic.tessFarDist = settings.tessMaxDistance;
        uboStatic.tessellationFactor = settings.tessellationFactor;
        uboStatic.tessellationEnabled = settings.tessellationEnabled ? 1u : 0u;
        // Screen-space octree raymarch hit tolerance (0 = off, see Settings).
        uboStatic.raymarchScreenEps = settings.octreeRaymarchScreenEps;
        // The new path is only globally active when at least one uploaded
        // material actually configures it. This keeps the default renderer
        // (no material displacement) bit-identical to the old path: the root
        // rejection box stays the stored surface AABB and no extra AO /
        // shadow-caster work is scheduled.
        bool anyMaterialDisplacement = false;
        float maxMaterialDisplacementBound = 0.0f;
        for (const MaterialProperties& m : materials) {
            const bool pattern = m.displacementPattern > 0;
            const float amplitude = pattern ? m.displacementPatternDisplacement
                                            : m.displacementAmplitude;
            // Primitive CSG is sized by radius/height, so it is configured even
            // when the Displace-mode amplitude is zero.
            const bool primitive = secondary_sdf::isPrimitive(m.displacementPattern);
            const bool primitiveConfigured =
                primitive && (m.displacementPatternRadius > 0.0f ||
                              m.displacementPatternHeight > 0.0f);
            const bool targetPrimitiveConfigured =
                secondary_sdf::isPrimitive(m.displacementPatternTarget) &&
                (m.displacementPatternTargetRadius > 0.0f ||
                 m.displacementPatternTargetHeight > 0.0f);
            if (m.displacementStrength > 0.0f &&
                (amplitude != 0.0f || primitiveConfigured ||
                 targetPrimitiveConfigured)) {
                anyMaterialDisplacement = true;
                float bound;
                if (pattern) {
                    bound = std::abs(amplitude) * m.displacementStrength *
                            std::clamp(m.displacementSegmentIntensity, 0.0f, 1.0f);
                    if (m.displacementPatternOperation !=
                        SecondarySdfOperation::Displace) {
                        // CSG secondary shapes extend beyond the surface
                        // offset; keep the root rejection box conservative.
                        bound = std::max(bound * 2.0f,
                                         m.displacementPatternRepeat * 0.5f);
                        if (primitive) {
                            bound = std::max(
                                bound,
                                std::max(m.displacementPatternRadius,
                                         m.displacementPatternHeight * 0.5f));
                        }
                        if (secondary_sdf::isPrimitive(m.displacementPatternTarget)) {
                            bound = std::max(
                                bound,
                                std::max(m.displacementPatternTargetRadius,
                                         m.displacementPatternTargetHeight * 0.5f));
                        } else if (secondary_sdf::isSolid(m.displacementPatternTarget)) {
                            bound = std::max(
                                bound,
                                std::min(m.displacementPatternTargetRadius,
                                         m.displacementPatternRepeat * 0.49f));
                        }
                    }
                } else {
                    float nmax = std::max(std::abs(-0.5f + m.displacementOffset),
                                          std::abs(0.5f + m.displacementOffset));
                    float configured = m.displacementBounds > 0.0f
                        ? m.displacementBounds
                        : std::abs(amplitude) * m.displacementStrength;
                    bound = std::min(configured,
                                     std::abs(amplitude) * m.displacementStrength * nmax);
                }
                maxMaterialDisplacementBound = std::max(maxMaterialDisplacementBound, bound);
            } else if (settings.tessellationEnabled && m.mappingMode) {
                maxMaterialDisplacementBound = std::max(
                    maxMaterialDisplacementBound, 0.5f * std::abs(m.tessHeightScale));
            }
        }
        uboStatic.displacementEnabled =
            (settings.displacementEnabled && anyMaterialDisplacement) ? 1u : 0u;
        uboStatic.displacementAOEnabled =
            (settings.displacementAOEnabled && anyMaterialDisplacement) ? 1u : 0u;
        uboStatic.displacementMaxBound = maxMaterialDisplacementBound;
        uboStatic.nearPlane = settings.nearPlane;
        uboStatic.farPlane = settings.farPlane;
        uboStatic.normalMappingEnabled = settings.normalMappingEnabled ? 1u : 0u;
        uboStatic.shadowsEnabled = settings.enableShadows ? 1u : 0u;
        uboStatic.shadowSoftness = std::max(settings.shadowSoftness, 0.0f);
        uboStatic.shadowMaxDistance = std::max(settings.shadowMaxDistance, 0.0f);
        uboStatic.shadowMaxSteps = static_cast<uint32_t>(std::clamp(
            settings.shadowMaxSteps, 1, 256));
        // Global secondary-ray gates: off means the shader skips the march
        // entirely (water mirror / water refraction / diffuse GI).
        uboStatic.reflectionsEnabled = settings.enableReflections ? 1u : 0u;
        uboStatic.refractionsEnabled = settings.enableRefractions ? 1u : 0u;
        uboStatic.diffuseGIEnabled = settings.diffuseGIEnabled ? 1u : 0u;
        uboStatic.diffuseGISamples = static_cast<uint32_t>(std::clamp(
            settings.diffuseGISamples, 1, 16));
        uboStatic.diffuseGIDistance = std::max(settings.diffuseGIDistance, 0.0f);
        uboStatic.diffuseGIIntensity = std::max(settings.diffuseGIIntensity, 0.0f);
        uboStatic.diffuseGISteps = static_cast<uint32_t>(std::clamp(
            settings.diffuseGISteps, 8, 128));

        // Music-reactive secondary SDFs are driven through the pattern
        // material fields in applyMusicSceneAudio() (see update()) instead of a
        // new shader input: the shader already reads displacementPattern* /
        // segment* from the material SSBO, so no pipeline change is needed.

        // Brush params: brushTextureIndex, brushMode, brushHSV
        {
            uint32_t brushTexIdx = 0u;
            uint32_t brushMode = 0u;
            glm::vec3 brushHSV(0.0f, 0.5f, 0.5f);
            const BrushEntry* brushEntry = brushManager.getSelectedEntry();
            if (brushEntry) {
                brushTexIdx = static_cast<uint32_t>(brushEntry->materialIndex);
                brushMode = static_cast<uint32_t>(brushEntry->brushMode);
                brushHSV = brushEntry->hsv;
            }
            uboStatic.brushTextureIndex = brushTexIdx;
            uboStatic.brushMode = brushMode;
            uboStatic.brushPhase = static_cast<float>(glfwGetTime());
            uboStatic.brushHsv = brushHSV;
        }

        // Reset command buffer state tracker and wire it to all sub-renderers.
        sceneRenderer->frameCmdState.reset();
        sceneRenderer->setCmdState(&sceneRenderer->frameCmdState);

        // ── GPU culling (solid / vegetation / brush / water) and the early brush
        // pass now run on a SEPARATE async command buffer (the "cull" task) that
        // signals semMainCull. This keeps the heavy solid/vegetation shading on
        // this main command buffer free to overlap the cull + vegetation
        // offscreen work. The vegetation pass runs on its own async command
        // buffer and waits on semMainCull (directly or via queue ordering) so
        // the shared visibleLods / brush-depth buffers are current before it
        // reads them.

        // Upload UBO to GPU (VMA persistently mapped — no map/unmap needed).
        if (sceneRenderer) {
            memcpy(sceneRenderer->mainUniformBuffers[frameIdx].mappedData, &uboStatic, sizeof(UniformObject));
        } else {
            std::cerr << "[MyApp::preRenderPass] sceneRenderer is null, skipping UBO upload\n";
        }

        // Per-window cameras/tables. Each visible tiled scene gets its own
        // view-projection and node-table slot; the shared scene settings are
        // copied from uboStatic.
        prepareSceneViewFrame(frameIdx);
        // T6 ubo bucket: projection rebuild + uboStatic field build + upload +
        // per-window UBO/table refresh above.
        profiler_.times().cpuRecordUbo = cpuRecordMsSince(cpuRecordT0);

        // Grass mode selector (Settings widget): bladed grass (triangle tufts
        // + captured impostors) or none. vegetationEnabled derives from it.
        if (settings.grassMode != appliedGrassMode) {
            appliedGrassMode = settings.grassMode;
            settings.vegetationEnabled =
                (settings.grassMode == Settings::GrassMode::Bladed);
        }
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            // Ray-cast quality (1..8 px blocks; default 2) for the SDF pass.
            sceneRenderer->sdfRenderer->setRaycastPixelSize(settings.raycastPixelSize);
            // March tiers (perf report 25 M12): step budget + smoke resolve
            // samples. The setters dedupe unchanged values (params slots go
            // dirty only on change), so these per-frame calls are cheap; the
            // values stream through SdfParamsUBO with no idle and no target
            // rebuild (unlike the water/vegetation render-scale path above).
            // No idle-guarded recreate applies here by design.
            sceneRenderer->sdfRenderer->setMaxSteps(settings.sdfMaxSteps);
            sceneRenderer->sdfRenderer->setSmokeSamples(settings.sdfSmokeSamples);
            // Ray-marching master gate (Settings toggle / Minimal preset):
            // off clears the SDF targets.
            sceneRenderer->sdfRenderer->setRayMarchingEnabled(settings.rayMarchingEnabled);
            // M10 (report 25): current view-projection for the CPU container
            // screen-overlap gate on the solid-depth preload copy.
            sceneRenderer->sdfRenderer->setOcclusionViewProj(camera.getViewProjectionMatrix());
        }

        // ── Wind-trail particles (WindRenderer) ─────────────────────────────
        // Compute cannot be recorded inside a dynamic-rendering scope, so the
        // particle step runs HERE on the main command buffer (before the
        // swapchain scope is opened). The trail draw happens in draw() after
        // the composite. The simulation reads the SHARED wind field UBO (set=0
        // binding 27, owned by VegetationRenderer), so these particles follow
        // the exact same gust/tornado field as the vegetation, fire and clouds.
        if (sceneRenderer && sceneRenderer->windRenderer) {
            const VkBuffer windFieldBuffer = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
                : VK_NULL_HANDLE;
            const bool windEnabled = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindSettings().enabled
                : true;
            // The particle far plane is bounded by the camera far plane
            // (Settings > Camera). Clamp the authored values every frame so a
            // camera-far change immediately pulls the band in, even when the
            // Wind Trails widget is closed.
            WindParticlesSettings& windParticles = settings.windParticles;
            const float farPlaneLimit = std::max(settings.farPlane, 1.0f);
            windParticles.spawnFarDistance =
                std::clamp(windParticles.spawnFarDistance, 0.0f, farPlaneLimit);
            windParticles.spawnNearDistance =
                std::clamp(windParticles.spawnNearDistance, 0.0f, windParticles.spawnFarDistance);
            sceneRenderer->windRenderer->dispatch(
                this, commandBuffer, frameIdx, settings.windParticlesEnabled,
                settings.windParticles, uboStatic.viewProjection, uboStatic.invViewProjection,
                uboStatic.viewPosition, settings.farPlane,
                glm::vec2(static_cast<float>(getWidth()), static_cast<float>(getHeight())),
                mainTime, std::clamp(lastFrameDelta, 0.0f, 0.1f), windFieldBuffer, windEnabled);
        }

        // Wind raymarch overlay: params UBO + host->fragment barrier must be
        // recorded OUTSIDE the rendering scope (a pipeline barrier inside
        // dynamic rendering may only use framebuffer-space stages). The draw
        // itself happens in draw().
        if (sceneRenderer && sceneRenderer->windRaymarchRenderer) {
            const VkBuffer windFieldBuffer = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer
                : VK_NULL_HANDLE;
            sceneRenderer->windRaymarchRenderer->prepare(
                this, commandBuffer, frameIdx, settings.windRaymarchEnabled,
                settings.windRaymarch, uboStatic.invViewProjection, uboStatic.viewPosition,
                sceneRenderer->solidRenderer->getDepthView(frameIdx), windFieldBuffer, mainTime);
        }

        // Octree SDF raymarch path: the ONLY terrain renderer. Every Solid +
        // Water layer is marched from the octree SDFs; there is no raster
        // branch, no toggle and no fallback. The table may be absent on the
        // first frames of a load (debounced rebuild), in which case the
        // fullscreen draw is a no-op and the depth target stays cleared.
        const bool octreeRaymarchActive = sceneRenderer
            && sceneRenderer->octreeRaymarchRenderer
            && sceneRenderer->brushRenderer;

        // The raster water pass is deleted. Water is shaded by the same
        // octree march (kind = Water root); only the target clearing remains
        // so the composite never samples stale bytes.
        const bool vegetationEnabled = settings.vegetationEnabled;
        // Bladed-grass impostor hand-off: captured blade tufts take over beyond
        // Settings::impostorDistance, so the impostor pass runs whenever
        // vegetation is enabled and the hand-off distance is set.
        const bool grassImpostorsEnabled =
            settings.vegetationEnabled && settings.impostorDistance > 0.0f;

        // ── Solid scene pass (sky offscreen + depth prepass + color pass) ──
        // Recorded on its OWN command buffer (solidCmd) and submitted to the
        // dedicated solidQueue. It waits on the cull task's visibleLods/brush
        // depth (semCullSolid), then signals semSolid. The main command buffer
        // (postprocess) and the water task composite wait on tlSolid
        // transitively. The "solid" task is launched later in draw().

        // ── Early brush pass moved to its own async command buffer (see the
        // "cull" task launched later in draw()). The brush pass writes brush
        // depth. (The legacy solid360 cubemap task was removed — water samples
        // the RT outputs + sky now.)

        // (Instance 1 depth pre-pass moved to the dedicated solid command buffer.)

        // (Instance 2 color pass moved to the dedicated solid command buffer.)


        // Launch asynchronous recording+submit for independent offscreen passes
        // using a persistent thread pool to avoid per-frame std::thread creation overhead.
        // Dependency graph (timeline semaphores, one per producer):
        //   cull task      : brush early pass + all GPU culls -> tlCull
        //   vegetation task: own offscreen color+depth -> tlVeg
        //   sdf task       : own offscreen color+depth (debug SDF cubes) -> tlSdf
        //   bbox task       : own offscreen color+depth (mesh bounding boxes) -> tlBbox
        // The main command buffer waits on the producer timelines via
        // m_extraWaitSemaphores / m_compositeTimelineWaits, which the tasks
        // register their signal semaphores into.
        // Frame-graph timeline semaphores: one per producer. A timeline semaphore's
        // counter is monotonic, so a single semaphore per producer is waited by every
        // consumer of that frame — collapsing the many binary per-consumer semaphores
        // into one. Created once and reused across frames; per-frame ordering is the
        // monotonically increasing tlFrameValue. They are NOT destroyed per frame
        // (unlike the old binary semaphores) — ResourceManager owns them until teardown.
        static VkSemaphore tlCull = VK_NULL_HANDLE, tlSky = VK_NULL_HANDLE;
        static VkSemaphore tlSolid = VK_NULL_HANDLE, tlBrush = VK_NULL_HANDLE;
        static VkSemaphore tlVeg = VK_NULL_HANDLE, tlSdf = VK_NULL_HANDLE, tlBbox = VK_NULL_HANDLE;
        static VkSemaphore tlViews = VK_NULL_HANDLE;
        static uint64_t tlFrameValue = 0;
        // Last frame value signaled on tlVeg (0 = none yet). The vegetation
        // consolidation copy waits on it so its overwrite of the inactive
        // instance pair never races the previous era's vegetation draws
        // (vegetation queue). Without this wait the copy overwrote instance
        // bytes under in-flight draws and every streaming consolidation flashed
        // wrong instances for a frame.
        static uint64_t lastVegSignal = 0;
        static bool tlInit = false;
        if (!tlInit) {
            tlCull      = createTimelineSemaphore();
            tlSky       = createTimelineSemaphore();
            tlSolid     = createTimelineSemaphore();
            tlBrush     = createTimelineSemaphore();
            tlVeg       = createTimelineSemaphore();
            tlSdf       = createTimelineSemaphore();
            tlBbox      = createTimelineSemaphore();
            tlViews     = createTimelineSemaphore();
            tlInit = true;
        }
        const uint64_t v = ++tlFrameValue;
        std::future<void> asyncCullFuture;
        std::future<void> asyncVegFuture, asyncSdfFuture, asyncBboxFuture;
        std::future<void> asyncSolidFuture, asyncSkyFuture, asyncViewsFuture;

        // --- Cull + early brush pass on its own command buffer (signals semMainCull) ---
        // T6 cull bucket: enqueue/record the indirect cull task and join it.
        const auto cpuRecordCullT0 = CpuRecordClock::now();
        if (sceneRenderer) {
            // Hand the vegetation renderer the cross-queue wait for its
            // consolidation copy BEFORE the cull task may submit one
            // (flicker fix: see lastVegSignal above).
            if (sceneRenderer->vegetationRenderer)
                sceneRenderer->vegetationRenderer->setConsolidationWait(tlVeg, lastVegSignal);
            asyncCullFuture = asyncThreadPool.enqueue([this, viewProj, frameIdx, v, grassImpostorsEnabled]() {
                MyApp* app = this;
                VkCommandBuffer cullCmd = app->beginAsyncTask("cull");
                if (cullCmd == VK_NULL_HANDLE) return;
                // Cull dispatch interval (24/25) is owned by this command
                // buffer and reset here exactly once per frame.
                profiler_.resetSlot(cullCmd, frameIdx, 24, 2);
                // Timeline semaphore: the cull results are signaled once on tlCull with
                // the current frame value v. Every consumer (veg, sdf, bbox,
                // solid, brush-solid, water, solid360, and the composite) waits on
                // tlCull@v, which is valid because a timeline semaphore may have many
                // waiters on the same value (unlike a binary semaphore).
                // Use a dedicated command-buffer state for this async command buffer.
                // Sharing frameCmdState with the main CB would let the cached
                // "last bound pipeline" from a different command buffer suppress the
                // vkCmdBindPipeline before a dispatch (the validation error we hit).
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                this->sceneRenderer->solidRenderer->getIndirectRenderer().acquireBuffers(cullCmd);
                if (this->sceneRenderer->vegetationRenderer &&
                    (settings.vegetationEnabled || grassImpostorsEnabled))
                    this->sceneRenderer->vegetationRenderer->prepareCull();
                if (settings.showSDFDebug && this->sceneRenderer && this->sceneRenderer->debugSDFRenderer)
                    this->sceneRenderer->debugSDFRenderer->registerToIndirect();
                if (settings.showBoundingBoxes && this->sceneRenderer && this->sceneRenderer->boundingBoxRenderer)
                    this->sceneRenderer->boundingBoxRenderer->registerBoundingBoxesToIndirect();
                else if (this->sceneRenderer && this->sceneRenderer->boundingBoxRenderer)
                    this->sceneRenderer->boundingBoxRenderer->clearBoundingBoxesToIndirect();
                profiler_.markTop(cullCmd, frameIdx, 24);
                this->sceneRenderer->solidRenderer->getIndirectRenderer().prepareCull(cullCmd, viewProj, camera.getPosition(), settings.lodBias, settings.maxTargetLod);
                profiler_.markBottom(cullCmd, frameIdx, 25);
                if (settings.showSDFDebug && this->sceneRenderer && this->sceneRenderer->debugSDFRenderer)
                    this->sceneRenderer->debugSDFRenderer->prepareCull(cullCmd);
                // Signal the single cull timeline semaphore; consumers wait on tlCull@v.
                // Cull is the root producer. The composite does not wait tlCull
                // directly (it is transitively implied through tlSolid and the
                // brush preview's own registered signal). Every consumer that
                // needs cull results waits it explicitly or transitively.
                app->submitCommandBufferAsyncToQueue(cullCmd, app->getGraphicsQueue(), &tlCull, {}, false, {}, {}, v, {}, false);
            });
            asyncCullFuture.get();
            // Restore the per-frame state for the main CB's continued recording.
            this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);

        }
        profiler_.times().cpuRecordCull = cpuRecordMsSince(cpuRecordCullT0);

        // SDF frame inputs + depth bindings, set on the MAIN THREAD before the
        // async SDF task records. vkUpdateDescriptorSets on a set referenced by
        // a pending command buffer is illegal (VUID 03047). refreshFrameBindings
        // is gated once per frame; the later SDF task only records barriers.
        // T6 descriptor bucket: those main-thread descriptor-set updates.
        const auto cpuRecordDescT0 = CpuRecordClock::now();
        if (sceneRenderer && sceneRenderer->sdfRenderer) {
            if (sceneRenderer->solidRenderer) {
                VkImageView dv = sceneRenderer->solidRenderer->getDepthView(frameIdx);
                if (dv != VK_NULL_HANDLE) {
                    // Image + extent too: render() pre-loads the SDF depth
                    // attachment with this solid depth so the hardware depth
                    // test rejects occluded SDF fragments at raster time.
                    sceneRenderer->sdfRenderer->setSceneDepth(dv,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        sceneRenderer->solidRenderer->getDepthImage(frameIdx),
                        sceneRenderer->solidRenderer->getRenderWidth(),
                        sceneRenderer->solidRenderer->getRenderHeight());
                }
            }
            // Water is raymarched into the solid color/depth; there is no
            // raster water-depth image to bind. Point binding 9 at the 1x1
            // water dummy and keep it disabled. Leaving the SdfRenderer's
            // self-depth placeholder there makes the same image both the
            // depth attachment and a sampled binding (VUID 00344).
            if (sceneRenderer->waterRenderer) {
                sceneRenderer->sdfRenderer->setWaterDepth(
                    sceneRenderer->waterRenderer->getDummyWaterColorView(),
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false);
            }
            sceneRenderer->sdfRenderer->setFrame(frameIdx);
            // SDF march counters (profiling UI): re-applied per frame so a
            // renderer rebuild cannot leave a stale gate.
            sceneRenderer->sdfRenderer->setProfileCounters(
                sdfProfilingEnabled_ && sceneRenderer->sdfRenderer->profileCountersSupported());
            sceneRenderer->sdfRenderer->refreshFrameBindings(frameIdx);
        }
        profiler_.times().cpuRecordDesc = cpuRecordMsSince(cpuRecordDescT0);

        // T6 barrier bucket: record, submit and join the async pass command
        // buffers. Their bodies (brush preview, sky, scene views, solid,
        // vegetation, bounding boxes, SDF) are recorded by workers, so the
        // main thread's join wall time is where the frame's image-layout
        // transitions and pipeline barriers are paid; the video pass closes the
        // interval on this thread.
        const auto cpuRecordBarrierT0 = CpuRecordClock::now();

        // --- Solid scene pass on its OWN command buffer (submitted to solidQueue) ---
        // Records the sky offscreen + solid depth pre-pass + solid color pass and
        // transitions the solid color/depth images to SHADER_READ_ONLY_OPTIMAL, all
        // on a dedicated command buffer that runs on solidQueue. It waits on the cull
        // task's visibleLods / brush depth (semCullSolid), then signals semSolid
        // (consumed by the main composite command buffer). Submitting to solidQueue
        // (which may alias graphicsQueue on HW that exposes few graphics queues)
        // keeps the solid shading decoupled from the composite/postprocess work.
        //
        // Directional shadows are evaluated per surface hit by SDF raymarching in
        // the octree fragment shader: there is no shadow-map producer task, no
        // cascade cull/blur and no tlShadow timeline to wait on.

        // --- Brush preview offscreen on its own queue (signals tlBrush) ---
        // SDF-raymarched brush preview (color + front depth) into the brush
        // targets the composite overlays. No tessellated brush geometry and
        // no dependency on the solid pass: the solid shader evaluates the
        // same brush params (set=1) directly for PAINT/REMOVE. The signal is
        // registered for the composite, which samples the brush targets.
        if (sceneRenderer && sceneRenderer->brushRenderer) {
            updateBrushPreview(frameIdx);
            // Apply the pending stroke HERE, immediately after the preview
            // captured its exact transform/sweep pair. Deferring it to
            // postSubmit (after this frame was recorded) made the painted
            // geometry one full frame behind the brush preview. Rebuild
            // the raymarch table now so the solid raymarch recorded below
            // already contains the stroke.
            if (brushApplyToScenePending && !sceneContentLoading()) {
                brushApplyToScenePending = false;
                applyBrushToScene();
            }
            // A brush edit may also arrive from the UI during
            // renderImGui() (undo/redo). Start the worker here so the next
            // update() publishes it; the current frame keeps the previous
            // revision (one frame of edit latency). The brush preview itself
            // remains live because it is a separate SDF pass.
            if (raymarchDirty_ && sceneContentReady() &&
                !sceneContentLoading() &&
                sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
                refreshRaymarchTable(0.0f);
            }
            VkCommandBuffer brushCmd = beginAsyncTask("brush preview", "[MyApp]");
            if (brushCmd == VK_NULL_HANDLE) {
                // First begin failed (CB allocation hiccup): retry the
                // allocation so tlBrush@v is still signaled — the
                // composite's registered timeline wait would otherwise
                // deadlock.
                brushCmd = allocatePrimaryCommandBuffer();
                VkCommandBufferBeginInfo bi{};
                bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                if (brushCmd == VK_NULL_HANDLE || vkBeginCommandBuffer(brushCmd, &bi) != VK_SUCCESS) {
                    if (brushCmd != VK_NULL_HANDLE) freeCommandBuffer(brushCmd);
                    brushCmd = VK_NULL_HANDLE;
                }
            }
            if (brushCmd != VK_NULL_HANDLE) {
                CommandBufferState brushState;
                this->sceneRenderer->setCmdState(&brushState);
                // Brush preview interval (26/27) is owned by this command
                // buffer and reset here exactly once per frame.
                profiler_.resetSlot(brushCmd, frameIdx, 26, 2);
                profiler_.markTop(brushCmd, frameIdx, 26);
                this->sceneRenderer->brushRenderer->recordPass(this, brushCmd, frameIdx, getMainDescriptorSet(),
                    this->sceneRenderer->mainUniformBuffers[frameIdx].buffer);
                profiler_.markBottom(brushCmd, frameIdx, 27);
                this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
                VkSemaphore brushWait = tlCull;
                submitCommandBufferAsyncToQueue(brushCmd, getBrushQueue(), &tlBrush, {brushWait}, true, {}, {v}, v, {}, true);
            }
        }

        // --- Sky offscreen on its OWN queue (skyQueue), in parallel with the solid
        //     pass. Writes the equirectangular sky image (sampled by water, solid360
        //     and the main composite for reflections). Signals semSky; the main
        //     composite auto-waits it (registered signal) and water/solid360 wait it
        //     explicitly. The fullscreen sky draw stays in the solid color pass.
        //
        // H8 (perf report 22): the cloudless equirect is view-independent —
        // SkyRendererEquirect.frag reads only the SkyUniform block and the light
        // direction/elevation, never the camera — so it is cached and
        // re-rendered only when those inputs change.
        // With clouds ON the equirect is camera- AND time-dependent by design:
        // SkyRendererEquirect.frag marches from ubo.viewPosition with the continuous
        // sky.cloudTime, exactly like the on-screen sky. Caching it (even at
        // the old 2 Hz quantization) freezes reflections in 0.5 s steps while
        // the sky moves smoothly, and a fixed origin would shift the
        // world-anchored pattern by the camera offset. So while clouds are
        // active the probe re-renders every frame; when off, the H8 cache
        // applies unchanged (cloudT collapses to 0).
        {
            const SkySettings& sky = this->sceneRenderer->getSkySettings();
            const CloudSettings& clouds = this->sceneRenderer->getCloudSettings();
            const glm::vec3 skyLightDir = glm::normalize(light.getDirection());
            const bool cloudsActive = settings.cloudsEnabled && clouds.enabled;
            // Quantize cloud time: 0.5 s steps balance drift smoothness vs cache hits.
            const float cloudT = settings.cloudsEnabled && clouds.enabled
                ? std::floor(mainTime * clouds.timeScale * 2.0f) / 2.0f : 0.0f;
            std::array<float, SKY_SIG_SIZE> skySigNow = {{
                sky.horizonColor.x, sky.horizonColor.y, sky.horizonColor.z,
                sky.zenithColor.x, sky.zenithColor.y, sky.zenithColor.z,
                sky.warmth, sky.exponent, sky.sunFlare,
                sky.night.horizon.r, sky.night.horizon.g, sky.night.horizon.b,
                sky.night.zenith.r, sky.night.zenith.g, sky.night.zenith.b,
                sky.night.intensity, sky.stars.intensity,
                sky.stars.mapEnabled ? 1.0f : 0.0f, sky.stars.mapIntensity,
                sky.stars.mapTiltDeg, sky.stars.mapYawDeg,
                sky.moon.enabled ? 1.0f : 0.0f, sky.moon.azimuthDeg, sky.moon.elevationDeg,
                sky.moon.distanceKm, sky.moon.distanceVariationKm,
                sky.moon.autoOrbit ? 1.0f : 0.0f,
                std::floor(sky.moon.orbitPhaseDeg * 100.0f) * 0.01f,
                sky.moon.orbitInclinationDeg, sky.moon.orbitSpeed,
                sky.moon.brightness, sky.moon.earthshine,
                skyLightDir.x, skyLightDir.y, skyLightDir.z,
                light.getColor().r * light.getIntensity(),
                light.getColor().g * light.getIntensity(),
                light.getColor().b * light.getIntensity(),
                settings.cloudsEnabled && clouds.enabled ? 1.0f : 0.0f,
                clouds.lowEnabled ? 1.0f : 0.0f, clouds.midEnabled ? 1.0f : 0.0f, clouds.highEnabled ? 1.0f : 0.0f,
                clouds.lowCoverage, clouds.midCoverage, clouds.highCoverage, cloudT,
                clouds.lowDensity, clouds.midDensity, clouds.highDensity,
                clouds.densityScale, clouds.windResponse, 0.0f,
                clouds.lowScale, clouds.midScale, clouds.highScale,
                clouds.lowBaseHeight, clouds.midBaseHeight, clouds.highBaseHeight,
                clouds.lowThickness, clouds.midThickness, clouds.highThickness,
                clouds.detailStrength, clouds.exposure,
                clouds.cloudTint.r, clouds.cloudTint.g, clouds.cloudTint.b,
                clouds.silverLining, clouds.ambientBoost, clouds.sunForwardG,
                static_cast<float>(clouds.raymarchSteps), static_cast<float>(clouds.lightSteps)
            }};
            bool skySigChanged = false;
            uint32_t skyRuns = 0;
            {
                // Written by the sky worker on successful begin (below).
                std::lock_guard<std::mutex> lock(skySigMutex);
                skySigChanged = !skySigValid;
                if (!skySigChanged) {
                    for (size_t i = 0; i < SKY_SIG_SIZE; ++i) {
                        if (skySigNow[i] != skySig[i]) { skySigChanged = true; break; }
                    }
                }
                skyRuns = skyRenderRuns;
            }
            // Clouds force a re-render every frame (see comment above):
            // continuous time + camera-anchored origin. Cloudless skies keep
            // the H8 cache (signature check only).
            const bool skyNeedsRender = !this->sceneRenderer->skyRenderer
                || skyRuns < SKY_CACHE_WARMUP || skySigChanged || cloudsActive;
            if (skyNeedsRender) {
                // NOTE: the signature commits only inside the task, after
                // beginAsyncTask succeeds. Committing it here would mark a
                // skipped/failed task as rendered, freezing a stale image
                // (e.g. a cloudy equirect persisting in water reflections
                // after disabling clouds) until the next parameter change.
                // A failed begin leaves the signature invalid, so the next
                // frame retries instead of caching stale contents.
                std::array<float, SKY_SIG_SIZE> sigCopy{};
                for (size_t i = 0; i < SKY_SIG_SIZE; ++i) sigCopy[i] = skySigNow[i];
                asyncSkyFuture = asyncThreadPool.enqueue([this, frameIdx, v, sigCopy]() {
                    MyApp* app = this;
                    VkCommandBuffer skyCmd = app->beginAsyncTask("sky");
                    if (skyCmd == VK_NULL_HANDLE) return;
                    {
                        std::lock_guard<std::mutex> lock(skySigMutex);
                        for (size_t i = 0; i < SKY_SIG_SIZE; ++i) skySig[i] = sigCopy[i];
                        skySigValid = true;
                        ++skyRenderRuns;
                    }
                    CommandBufferState taskState;
                    this->sceneRenderer->setCmdState(&taskState);
                    if (this->sceneRenderer->skyRenderer)
                        this->sceneRenderer->skyRenderer->renderOffscreen(this, skyCmd, frameIdx,
                            getMainDescriptorSet(), this->sceneRenderer->mainUniformBuffers[frameIdx], this->uboStatic);
                    this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
                    // submitCommandBufferAsyncToQueue ends the command buffer and submits
                    // it (do NOT call vkEndCommandBuffer here). registerSignal=true ->
                    // tlSky is auto-waited by the main composite; tlSky@v is also waited by
                    // the water/back-face pass (a timeline semaphore allows multiple waiters).
                    app->submitCommandBufferAsyncToQueue(skyCmd, app->getSkyQueue(), &tlSky, {},
                        true, {}, {}, v, {}, true);
                });
            } else {
                // Cached frame: no equirect render, but the timeline still needs
                // GPU signal v for the composite/water/back-face waits. A HOST
                // signal is invalid here: VUID-VkSemaphoreSignalInfo-value-03259
                // requires the host value to be less than any pending GPU signal
                // value, and the previous frame's sky submission (v-1) can still
                // be in flight. Submit an empty command buffer whose only job is
                // the signal, carrying the normal registration so the frame
                // graph's wait set is identical to a rendered frame. The cost is
                // the submission itself -- the ~2M pixels of equirect shading and
                // the descriptor/layout churn are what the cache removes.
                VkCommandBuffer skyCmd = allocatePrimaryCommandBuffer();
                VkCommandBufferBeginInfo cbegin{};
                cbegin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                cbegin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                if (vkBeginCommandBuffer(skyCmd, &cbegin) == VK_SUCCESS) {
                    asyncSkyFuture = asyncThreadPool.enqueue([this, skyCmd, v]() {
                        this->submitCommandBufferAsyncToQueue(skyCmd, this->getSkyQueue(), &tlSky, {},
                            true, {}, {}, v, {}, true);
                    });
                } else {
                    std::cerr << "[Sky] cached frame: vkBeginCommandBuffer failed" << std::endl;
                    freeCommandBuffer(skyCmd);
                }
            }
        }

        // Tiled scene windows: one command buffer records every visible
        // window's terrain march + sky composite into its own offscreen image.
        // Waits for the shared sky equirect (tlSky) and registers tlViews as a
        // producer of the main command buffer, which samples the final images
        // from ImGui.
        if (!frameSceneViews_.empty() && sceneRenderer &&
            sceneRenderer->skyRenderer && sceneRenderer->brushRenderer) {
            std::vector<SceneViewRenderer*> views = frameSceneViews_;
            VkImageView skyView = sceneRenderer->skyRenderer->getSkyView(frameIdx);
            VkDescriptorSet brushSet =
                sceneRenderer->brushRenderer->getParamsDescriptorSet(frameIdx);
            if (skyView != VK_NULL_HANDLE && brushSet != VK_NULL_HANDLE) {
                asyncViewsFuture = asyncThreadPool.enqueue(
                    [this, views, skyView, brushSet, frameIdx, v]() {
                        MyApp* app = this;
                        VkCommandBuffer viewCmd = app->beginAsyncTask("scene views");
                        if (viewCmd == VK_NULL_HANDLE) return;
                        for (SceneViewRenderer* view : views) {
                            if (view) view->record(viewCmd, app, frameIdx,
                                                   skyView, brushSet);
                        }
                        app->submitCommandBufferAsyncToQueue(
                            viewCmd, app->getGraphicsQueue(), &tlViews, {tlSky},
                            true, {}, {v}, v, {}, true);
                    });
                asyncViewsFuture.get();
            }
        }

        if (sceneRenderer && sceneRenderer->solidRenderer) {
            const bool windowsActive = !sceneWindowLayout_.empty();
            asyncSolidFuture = asyncThreadPool.enqueue([this, viewProj, frameIdx, v, octreeRaymarchActive, windowsActive]() {
                MyApp* app = this;
                VkCommandBuffer solidCmd = app->beginAsyncTask("solid");
                if (solidCmd == VK_NULL_HANDLE) return;
                // Multi-scene window mode owns the visible output through the
                // per-window renderers. Keep the frame-graph signal valid but
                // skip the single-scene sky/terrain pass (the sky offscreen is
                // still produced by its own task and consumed by the windows).
                if (windowsActive) {
                    std::vector<VkSemaphore> waits = {tlCull};
                    std::vector<uint64_t> values = {v};
                    if (v > 0) {
                        waits.push_back(tlSolid);
                        values.push_back(v - 1);
                    }
                    app->submitCommandBufferAsyncToQueue(
                        solidCmd, app->getSolidQueue(), &tlSolid, waits,
                        false, {}, values, v, {}, false);
                    return;
                }
                // Own command-buffer state (see cull task).
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);

                // Reset the query slots owned by this command buffer (octree
                // split, sky, solid draw and the card/impostor attribution
                // pairs) so the GPU profiling timestamps below start from a
                // clean state. Slots 12-13 belong to the vegetation CB, 16-19
                // to the main CB, 20-21 to the video pass, 22-23 to the SDF CB,
                // 24-25 to the cull CB and 26-27 to the brush CB; slots 4-7
                // (depth) and 14-15 (water) are retired and never written.
                profiler_.resetSlot(solidCmd, frameIdx, 0, 4);
                profiler_.resetSlot(solidCmd, frameIdx, 8, 4);
                profiler_.resetSlot(solidCmd, frameIdx, 28, 4);

                // ── Sky offscreen moved to its own queue (asyncSkyFuture) so the
                //    equirectangular sky image is produced in parallel with the
                //    solid pass. The fullscreen sky (render()) still draws into
                //    this solid color pass below. ──

                VkClearValue colorClear{};
                colorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                VkClearValue depthClear{};
                depthClear.depthStencil = {1.0f, 0};
                const uint32_t solidW = this->sceneRenderer->solidRenderer->getRenderWidth();
                const uint32_t solidH = this->sceneRenderer->solidRenderer->getRenderHeight();

                // The octree SDF raymarch owns the entire terrain path and
                // writes its own depth (CLEAR + gl_FragDepth). There is no
                // depth prepass and no raster solid draw.

                // Transition solid depth to DEPTH_STENCIL_ATTACHMENT_OPTIMAL.
                {
                    VkImage solidDepthImg = this->sceneRenderer->solidRenderer->getDepthImage(frameIdx);
                    if (solidDepthImg != VK_NULL_HANDLE) {
                        RendererUtils::transitionImageLayout(
                            solidCmd, solidDepthImg,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                            VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT,
                            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT,
                            VK_IMAGE_ASPECT_DEPTH_BIT);
                        setImageLayoutTracked(solidDepthImg, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
                    }
                }

                // Transition solid color to COLOR_ATTACHMENT_OPTIMAL for the color pass.
                {
                    VkImage solidColorImg = this->sceneRenderer->solidRenderer->getColorImage(frameIdx);
                    if (solidColorImg != VK_NULL_HANDLE) {
                        RendererUtils::transitionImageLayout(
                            solidCmd, solidColorImg,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                            VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
                        setImageLayoutTracked(solidColorImg, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 0, 1);
                    }
                }

                // GPU droplet simulation: recorded into this same command
                // buffer before the color pass so the droplet draw below reads
                // the freshly integrated state (the sim ends with a
                // compute -> vertex/fragment barrier).
                // GPU droplet simulation: recorded into this same command
                // buffer before the color pass so the droplet draw below reads
                // the freshly integrated state (the sim ends with a
                // compute -> vertex/fragment barrier).
                {
                    const bool resetDroplets =
                        physicsWidget && physicsWidget->resetRequested;
                    if (physicsWidget) physicsWidget->resetRequested = false;
                    droplets_.dispatch(this, solidCmd, settings, lastFrameDelta,
                                       dropletForcedDt, resetDroplets);
                }

                // ── Terrain color pass: SDF raymarch only ──
                {
                    const VkImageView solidColorView =
                        this->sceneRenderer->solidRenderer->getColorView(frameIdx);
                    const VkImageView solidDepthView =
                        this->sceneRenderer->solidRenderer->getDepthView(frameIdx);
                    // Set=1 brush SDF params: PAINT/REMOVE evaluates the brush
                    // field at each fragment directly. Both the single-pass
                    // path and the R1 shading pass bind it.
                    VkDescriptorSet brushParamsSet = this->sceneRenderer->brushRenderer
                        ? this->sceneRenderer->brushRenderer->getParamsDescriptorSet(frameIdx)
                        : VK_NULL_HANDLE;
                    // Publish this frame's host-side table upload and run the
                    // node payload derive pass when the slot got a new
                    // revision. Must happen before vkCmdBeginRendering: HOST
                    // is not a framebuffer-space stage and the compute
                    // dispatch is illegal inside a dynamic rendering scope.
                    this->sceneRenderer->octreeRaymarchRenderer->recordDerive(solidCmd, frameIdx);

                    // ── R1 pass 1: traversal (march -> hit record + depth) ──
                    // Its own dynamic-rendering scope (three record attachments
                    // + the depth clear) because the record layout transition
                    // needs a pipeline barrier, which is illegal inside a
                    // rendering instance. Interval 0/1 is traversal only;
                    // interval 2/3 is shading only. The sky draw below is
                    // outside both. Solid/Water visibility is controlled by
                    // LayersWidget's per-layer Render gates, not a global kill
                    // switch.
                    profiler_.markTop(solidCmd, frameIdx, 0);
                    const bool octreeSplit =
                        this->sceneRenderer->octreeRaymarchRenderer &&
                        this->sceneRenderer->octreeRaymarchRenderer->recordTraversalPass(
                            solidCmd, this, frameIdx, solidW, solidH, solidDepthView,
                            getMainDescriptorSet(), brushParamsSet, settings.debugMode);
                    if (octreeSplit)
                        profiler_.markBottom(solidCmd, frameIdx, 1);

                    // CLEAR + STORE colour; pass 1 already cleared and wrote the
                    // depth, so the shading scope LOADs it (the single-pass
                    // fallback still clears both here, unchanged).
                    if (octreeSplit) {
                        RendererUtils::beginColorDepthPassLoadDepth(
                            solidCmd, solidColorView, solidDepthView, solidW, solidH,
                            colorClear);
                    } else {
                        RendererUtils::beginColorDepthPass(
                            solidCmd, solidColorView, solidDepthView, solidW, solidH,
                            colorClear, depthClear);
                    }

                    profiler_.markTop(solidCmd, frameIdx, 8);
                    if (this->sceneRenderer->skyRenderer) {
                        SkySettings::Mode skyMode = this->sceneRenderer->getSkySettings().mode;
                        this->sceneRenderer->skyRenderer->render(this, solidCmd, getMainDescriptorSet(), skyMode);
                    }
                    profiler_.markBottom(solidCmd, frameIdx, 9);

                    profiler_.markTop(solidCmd, frameIdx, 10);

                    // R1 pass 2 reads the hit record and writes the final
                    // colour; the single-pass fallback marches and shades
                    // in one draw (march-telemetry debug views only).
                    if (octreeSplit) {
                        profiler_.markTop(solidCmd, frameIdx, 2);
                        this->sceneRenderer->octreeRaymarchRenderer->drawShading(
                            solidCmd, this, frameIdx, solidW, solidH,
                            getMainDescriptorSet(), brushParamsSet);
                        profiler_.markBottom(solidCmd, frameIdx, 3);
                    } else {
                        this->sceneRenderer->octreeRaymarchRenderer->draw(
                            solidCmd, this, frameIdx, solidW, solidH,
                            getMainDescriptorSet(), brushParamsSet);
                        // Single-pass debug views: traversal + shading are
                        // one draw, so interval 0/1 owns the whole march.
                        profiler_.markBottom(solidCmd, frameIdx, 1);
                    }

                    // Tree impostor billboards: opaque cutout quads in the
                    // same color+depth scope. The vertex shader culls
                    // instances inside the per-asset hand-off distance,
                    // where the SDF tree root is unhidden by
                    // updateTreeRealLayer() (same frame, visibility bit
                    // only - no table rebuild). A full-impostor layer
                    // (Render off, Impostor on) is pushed with a near-zero
                    // cull distance, so it covers the near range too.
                    if (this->sceneRenderer->treeImpostorRenderer) {
                        profiler_.markTop(solidCmd, frameIdx, 30);
                        this->sceneRenderer->treeImpostorRenderer->draw(
                            this, solidCmd, frameIdx, getMainDescriptorSet(),
                            settings.impostorDistance);
                        profiler_.markBottom(solidCmd, frameIdx, 31);
                    }
                    // Instanced leaf cards for the same trees. Alpha-cutout
                    // opaque cards, same colour+depth scope, drawn after the
                    // billboards so they win the depth tie at the trunk.
                    if (this->sceneRenderer->foliageRenderer) {
                        profiler_.markTop(solidCmd, frameIdx, 28);
                        this->sceneRenderer->foliageRenderer->draw(
                            this, solidCmd, frameIdx, getMainDescriptorSet());
                        // Alpha-cutout cards write colour + depth. A
                        // timestamp write accepts one stage; colour output
                        // is the last stage of the cutout draw, so the
                        // interval tail is the card fragment output rather
                        // than the next ALL_COMMANDS start mark.
                        profiler_.markBottom(
                            solidCmd, frameIdx, 29,
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
                    }

                    // Droplets: direct SDF ray marching in the same pass
                    // after the opaque geometry (depth test against the
                    // solid depth, no depth write, premultiplied coverage
                    // blend). Reads the state the dispatches above wrote.
                    {
                        VkImageView skyView = this->sceneRenderer->skyRenderer
                            ? this->sceneRenderer->skyRenderer->getSkyView(frameIdx)
                            : VK_NULL_HANDLE;
                        droplets_.draw(this, solidCmd, frameIdx,
                                       getMainDescriptorSet(), skyView, settings);
                    }

                    profiler_.markBottom(solidCmd, frameIdx, 11);

                    // Debug overlays on top
                    const bool showOctreeDebug = octreeExplorerWidget && octreeExplorerWidget->getShowDebugCubes();
                    if (showOctreeDebug) {
                        std::vector<DebugCubeRenderer::CubeWithColor> widgetCubes;
                        if (octreeExplorerWidget->isVisible()) {
                            const auto& wc = octreeExplorerWidget->getExpandedCubes();
                            widgetCubes.reserve(wc.size());
                            for (const auto& c : wc)
                                widgetCubes.push_back({BoundingBox(c.cube.getMin(), c.cube.getMax()), c.color});
                        }
                        this->sceneRenderer->debugCubeRenderer->renderOverlay(this, solidCmd, getMainDescriptorSet(), widgetCubes);
                    }

                    vkCmdEndRendering(solidCmd);
                }

                // Transition solid color+depth to SHADER_READ_ONLY_OPTIMAL so the
                // composite (main CB) and the water pass can sample them after
                // tlSolid is signaled.
                {
                    VkImage solidColorImg = this->sceneRenderer->solidRenderer->getColorImage(frameIdx);
                    VkImage solidDepthImg = this->sceneRenderer->solidRenderer->getDepthImage(frameIdx);
                    uint32_t bc = 0;
                    VkImageMemoryBarrier2 barriers[2]{};

                    if (solidColorImg != VK_NULL_HANDLE) {
                        barriers[bc].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                        barriers[bc].srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
                        barriers[bc].srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
                        barriers[bc].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                        barriers[bc].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                        barriers[bc].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                        barriers[bc].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                        barriers[bc].image = solidColorImg;
                        barriers[bc].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
                        ++bc;
                    }
                    if (solidDepthImg != VK_NULL_HANDLE) {
                        barriers[bc].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
                        barriers[bc].srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
                        barriers[bc].srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
                        barriers[bc].dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                        barriers[bc].dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
                        barriers[bc].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
                        barriers[bc].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
                        barriers[bc].image = solidDepthImg;
                        barriers[bc].subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
                        ++bc;
                    }
                    if (bc > 0) {
                        VkDependencyInfo dep{};
                        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                        dep.imageMemoryBarrierCount = bc;
                        dep.pImageMemoryBarriers = barriers;
                        vkCmdPipelineBarrier2(solidCmd, &dep);
                    }
                    if (solidColorImg != VK_NULL_HANDLE)
                        setImageLayoutTracked(solidColorImg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
                    if (solidDepthImg != VK_NULL_HANDLE)
                        setImageLayoutTracked(solidDepthImg, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
                }

                // Submit to the dedicated solid queue. Wait on the cull
                // (visibleLods + brush depth) results, then signal tlSolid@v
                // (registered so the main composite CB waits on it).
                // The brush preview is an independent offscreen pass; its signal
                // (tlBrush) goes straight to the composite, not through the
                // solid pass. tlSolid is registered for the composite.
                //
                // Solid SSR: SolidRenderer.frag samples the *previous* frame's solid
                // color/depth (bindings 19/20), so the solid CB additionally
                // waits on tlSolid@(v-1) — the previous frame's solid pass must
                // have completed before its images are marched.
                {
                    std::vector<VkSemaphore> solidWaitSemaphores = {tlCull};
                    std::vector<uint64_t> solidWaitValues = {v};
                    if (v > 0) {
                        solidWaitSemaphores.push_back(tlSolid);
                        solidWaitValues.push_back(v - 1);
                    }
                    app->submitCommandBufferAsyncToQueue(solidCmd, app->getSolidQueue(), &tlSolid, solidWaitSemaphores, false, {}, solidWaitValues, v, {}, false);
                }
                this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);
            });
            // Join the solid task before the main (composite) command buffer is recorded
            // and submitted, so semSolid is registered into m_extraWaitSemaphores and the
            // main CB waits on it (mirrors the cull / solid360 sync-join pattern).
            if (asyncSolidFuture.valid())
                asyncSolidFuture.get();
            // Join the sky task so semSky is registered before the solid360 task
            // (which samples the sky image) is submitted.
            if (asyncSkyFuture.valid())
                asyncSkyFuture.get();
        }
        // --- Solid360 360° capture: REMOVED ---
        // The old per-frame 6-face cubemap rasterization (6 culls + 6 raster
        // CBs + join + mip blits) no longer runs; Solid360Renderer and its
        // targets/sync/descriptors were deleted. Water waits tlSolid directly.

        // --- Vegetation pass on its own command buffer (signals semVeg) ---
        // Rendered to its own offscreen color+depth framebuffer (decoupled from
        // the solid pass). Occlusion against solid geometry is resolved at
        // composite time (PostProcessRenderer.frag). Like the other async passes, it
        // uses a dedicated CommandBufferState and signals semVeg (registered so the
        // composite waits on it).
        // H7 + M12 (perf report 27): single veg-pass decision owned by the
        // renderer (VegetationRenderer::beginVegPass over wantDraw +
        // hasDrawContent). hasDrawContent() is main-thread readable, so the
        // outcome is known BEFORE either the veg or the water task is
        // enqueued. Skipped frames enqueue no veg task at all (no CB, no
        // tlVeg signal); both water submits wait tlCull@v instead of tlVeg@v
        // (see the water blocks). tlCull is signaled unconditionally every
        // frame, and skipped frames leave the veg targets stable
        // SHADER_READ_ONLY with the cleared bytes the warmup frames left —
        // exactly what water's reflection lookup expects from an empty
        // meadow. Transitions/warmup always run full; the tlVeg wait is
        // restored automatically on content transitions (vegRun true again).
        // The old main-thread duplicate (vegPrevWantDraw/vegWarmupRuns) is
        // removed; the renderer holds the only transition/warmup state.
        {
            const glm::vec3 vegCamPos = camera.getPosition();
            // vegWantDraw matches the worker's (drawBillboards ||
            // drawImpostors): grassImpostorsEnabled already folds in
            // impostorDistance > 0, and the worker below uses the captured
            // vegImpostorDist snapshot instead of re-reading settings (same
            // capture pattern as the other flags), so the skip condition and
            // the worker's empty branch coincide provably.
            const bool vegWantDraw = vegetationEnabled || grassImpostorsEnabled;
            const float vegImpostorDist = settings.impostorDistance;
            const bool vegHasContent = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->hasDrawContent() : false;
            const bool vegRun = sceneRenderer->vegetationRenderer
                ? sceneRenderer->vegetationRenderer->beginVegPass(vegWantDraw, vegHasContent)
                : vegWantDraw;
            if (vegRun) {
            asyncVegFuture = asyncThreadPool.enqueue([this, frameIdx, viewProj, vegetationEnabled, grassImpostorsEnabled, vegCamPos, vegImpostorDist, v]() {
                MyApp* app = this;
                VkCommandBuffer vegCmd = app->beginAsyncTask("vegetation");
                if (vegCmd == VK_NULL_HANDLE) return;
                // Reset the query slots owned by this command buffer (12-13) so
                // the vegetation GPU timestamps start clean. The solid CB owns
                // 8-11, SDF 22-23 and the main CB 16-19; slots 6-7 (depth) and
                // 14-15 (water) are retired.
                profiler_.resetSlot(vegCmd, frameIdx, 12, 2);
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                VkImageView vegColorView = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegColorView(frameIdx) : VK_NULL_HANDLE;
                VkImageView vegDepthView = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegDepthView(frameIdx) : VK_NULL_HANDLE;
                if (vegColorView == VK_NULL_HANDLE || vegDepthView == VK_NULL_HANDLE) {
                app->submitCommandBufferAsyncToQueue(vegCmd, app->getVegetationQueue(), &tlVeg,
                    {tlCull}, true, {}, {v}, v, {}, true);
                lastVegSignal = v; // valid consolidation wait target (flicker fix)
                    return;
                }
                // H7 + M12 (perf report 27): no worker-side skip here. The
                // main thread already ran the unified arbiter (vegRun, see
                // above); this task is only enqueued on run frames, so it
                // always records + submits + signals tlVeg@v below. Skipped
                // frames never reach this lambda.
                // Render area must match the vegetation offscreen targets' backing size
                // (which are resized to the swapchain extent in SceneRenderer::onSwapchainResized).
                // Using getWidth()/getHeight() here caused VUID-VkRenderingInfo-pNext-06079 when the
                // window size advanced past the (stale) vegetation offscreen extent.
                const uint32_t w = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegWidth() : getSwapchainExtent().width;
                const uint32_t h = sceneRenderer->vegetationRenderer ? sceneRenderer->vegetationRenderer->getVegHeight() : getSwapchainExtent().height;
                VkImage vegColorImg = sceneRenderer->vegetationRenderer->getVegColorImage(frameIdx);
                VkImage vegDepthImg = sceneRenderer->vegetationRenderer->getVegDepthImage(frameIdx);
                VkImageLayout vegColorOld = sceneRenderer->vegetationRenderer->getVegColorLayout(frameIdx);
                VkImageLayout vegDepthOld = sceneRenderer->vegetationRenderer->getVegDepthLayout(frameIdx);
                app->recordTransitionImageLayoutLayer(vegCmd, vegColorImg, app->getSwapchainImageFormat(), vegColorOld, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
                app->recordTransitionImageLayoutLayer(vegCmd, vegDepthImg, VK_FORMAT_D32_SFLOAT, vegDepthOld, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
                sceneRenderer->vegetationRenderer->setVegColorLayout(frameIdx, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
                sceneRenderer->vegetationRenderer->setVegDepthLayout(frameIdx, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

                // Blade tufts and/or the captured impostors. The blades own
                // [0, impostorDistance) and the impostors take over beyond.
                const bool drawBillboards = vegetationEnabled;
                const bool drawImpostors = vegImpostorDist > 0.0f &&
                                           (vegetationEnabled || grassImpostorsEnabled);
                profiler_.markTop(vegCmd, frameIdx, 12);
                if ((drawBillboards || drawImpostors) && sceneRenderer->vegetationRenderer) {
                    sceneRenderer->vegetationRenderer->recordReadBarriers(vegCmd);
                    if (drawBillboards) {
                        // Instance 1: depth prepass (no color attachment)
                        RendererUtils::beginDepthOnlyPass(vegCmd, vegDepthView, w, h, 1.0f);
                        sceneRenderer->vegetationRenderer->drawDepth(this, vegCmd, vegCamPos);
                        RendererUtils::endDepthOnlyPass(vegCmd);
                        // Instance 2: color + depth (depth loaded from prepass)
                        VkClearValue vegColorClear{};
                        vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                        RendererUtils::beginColorDepthPassLoadDepth(vegCmd, vegColorView, vegDepthView,
                                                                    w, h, vegColorClear);
                        sceneRenderer->vegetationRenderer->drawColor(this, vegCmd, vegCamPos,
                                                                     /*drawBillboards=*/true,
                                                                     /*drawImpostors=*/drawImpostors);
                        vkCmdEndRendering(vegCmd);
                    } else {
                        // Grass Raycast impostor-only: one color+depth CLEAR
                        // instance. No billboard depth prepass is needed — the
                        // impostor pipeline writes the captured depth itself
                        // (gl_FragDepth from the captured view depth).
                        VkClearValue vegColorClear{};
                        vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                        VkClearValue vegDepthClear{};
                        vegDepthClear.depthStencil = {1.0f, 0};
                        RendererUtils::beginColorDepthPass(vegCmd, vegColorView, vegDepthView, w, h,
                                                           vegColorClear, vegDepthClear);
                        sceneRenderer->vegetationRenderer->drawColor(this, vegCmd, vegCamPos,
                                                                     /*drawBillboards=*/false,
                                                                     /*drawImpostors=*/true);
                        vkCmdEndRendering(vegCmd);
                    }
                } else {
                    // Clear the offscreen so the composite sees empty vegetation.
                    VkClearValue vegColorClear{};
                    vegColorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
                    VkClearValue vegDepthClear{};
                    vegDepthClear.depthStencil = {1.0f, 0};
                    RendererUtils::beginColorDepthPass(vegCmd, vegColorView, vegDepthView, w, h,
                                                       vegColorClear, vegDepthClear);
                    vkCmdEndRendering(vegCmd);
                }

                // Transition back to SHADER_READ_ONLY for the composite.
                app->recordTransitionImageLayoutLayer(vegCmd, vegColorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
                app->recordTransitionImageLayoutLayer(vegCmd, vegDepthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
                sceneRenderer->vegetationRenderer->setVegColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                sceneRenderer->vegetationRenderer->setVegDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

                profiler_.markBottom(vegCmd, frameIdx, 13);

                // Run on the dedicated vegetation queue (separate from graphicsQueue) so it
                // parallelizes with the solid pass. Wait on the cull task's GPU-written
                // vegetation instance/indirect buffers (tlCull@v) so they are visible
                // before the veg pass reads them. The wait provides the cross-queue
                // (graphics→vegetation) memory dependency, and being the same queue
                // family no ownership transfer is required.
                app->submitCommandBufferAsyncToQueue(vegCmd, app->getVegetationQueue(), &tlVeg,
                    {tlCull}, true, {}, {v}, v, {}, true);
                // Publish the value the consolidation copy must wait on
                // (flicker fix). Worker-thread write; the frame thread reads
                // it only after joining this future.
                lastVegSignal = v;
            });
            } // if (vegRun): skipped frames enqueue nothing (H7, report 27)
        }

        // --- Mesh bounding boxes on its own command buffer (signals semBbox) ---
        // Renders to its own offscreen color+depth framebuffer (decoupled from the
        // solid pass) so it runs in parallel with the solid/vegetation shading on the
        // dedicated bboxQueue. Depends on the cull task's bbox compact/count buffers
        // (written by the terrain IR's IndirectRenderer.comp), so it waits on its own
        // cull-result semaphore (semCullBbox). When the overlay is disabled it only
        // clears the offscreen so the composite shows no bounding boxes.
        {
            const bool bboxEnabled = settings.showBoundingBoxes;
            asyncBboxFuture = asyncThreadPool.enqueue([this, frameIdx, bboxEnabled, v]() {
                // C3: same steady-state elision as the SDF task above.
                static bool bboxPrevEnabled = false;
                static uint32_t bboxRuns = 0;
                const bool bboxTransition = (bboxEnabled != bboxPrevEnabled);
                bboxPrevEnabled = bboxEnabled;
                if (!bboxEnabled && !bboxTransition && bboxRuns >= 3) return;
                ++bboxRuns;
                MyApp* app = this;
                VkCommandBuffer bboxCmd = app->beginAsyncTask("bbox");
                if (bboxCmd == VK_NULL_HANDLE) return;
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                if (this->sceneRenderer->boundingBoxRenderer) {
                    this->sceneRenderer->boundingBoxRenderer->renderToOffscreen(this, bboxCmd, app->getMainDescriptorSet(), frameIdx, bboxEnabled);
                }
                // Wait on semCullBbox (own binary semaphore, distinct from the main
                // CB's semMainCull) so the cull task's GPU-written bbox buffers are
                // visible before the bbox pass reads them; signal semBbox for the composite.
                app->submitCommandBufferAsyncToQueue(bboxCmd, app->getBoundingBoxQueue(), &tlBbox, {tlCull}, true, {}, {v}, v, {}, true);
            });
        }

        // --- SDF debug cubes + generic SDF volumes (fire/grass) on one CB
        // (signals tlSdf) ---
        // Both passes render to their own offscreens on the dedicated
        // sdfQueue. Debug cubes depend on the cull task's SDF buffers
        // (tlCull); the generic SdfRenderer is self-contained (own grid
        // upload) and shares the same submit so only one tlSdf signal is
        // needed.
        {
            const bool sdfEnabled = settings.showSDFDebug;
            // M11 (report 25): content-gated SDF submit, mirroring the
            // report-22 SDF-task/bbox elision. An idle SDF frame (debug cubes
            // off, no generic containers, ray-march gate off) records only
            // clears, so past warmup and toggle transitions the task is not
            // even enqueued: no draw, no depth-preload copy, no
            // submit/signal. Skipped frames register no tlSdf value and the
            // composite only waits on registered timelines, so the DAG is
            // unchanged. Target layouts stay stable: the last recorded frame
            // left them cleared + SHADER_READ_ONLY.
            // NOTE: getContainerCount() is read lock-free (one frame stale at
            // most); a stale zero only delays newly-appeared content by one
            // frame, never a validation error.
            const bool sdfHasContent = this->sceneRenderer && this->sceneRenderer->sdfRenderer &&
                this->sceneRenderer->sdfRenderer->getContainerCount() > 0;
            const bool sdfIdle = !sdfEnabled && !sdfHasContent && !settings.rayMarchingEnabled;
            static bool sdfPrevIdle = false;
            static uint32_t sdfWarmupRuns = 0;
            const bool sdfTransition = (sdfIdle != sdfPrevIdle);
            sdfPrevIdle = sdfIdle;
            const bool sdfSkipSubmit = sdfIdle && !sdfTransition && sdfWarmupRuns >= 3;
            if (!sdfSkipSubmit) {
            if (sdfWarmupRuns < 3) ++sdfWarmupRuns;
            asyncSdfFuture = asyncThreadPool.enqueue([this, frameIdx, sdfEnabled, v]() {
                // SDF fire is always on, so the task runs every frame it is
                // enqueued (no steady-state elision inside the task: the same
                // CB carries the fire render when content exists).
                // The debug-cubes pass is gated by sdfEnabled internally.
                MyApp* app = this;
                auto tSdf = std::chrono::high_resolution_clock::now();
                VkCommandBuffer sdfCmd = app->beginAsyncTask("sdf");
                if (sdfCmd == VK_NULL_HANDLE) return;
                // Reset the query slots owned by this command buffer (22-23) so
                // the SDF engine GPU timestamps start clean. The solid CB owns
                // 8-11, vegetation 12-13 and the main CB 16-19; slots 6-7
                // (depth) and 14-15 (water) are retired.
                profiler_.resetSlot(sdfCmd, frameIdx, 22, 2);
                CommandBufferState taskState;
                this->sceneRenderer->setCmdState(&taskState);
                if (this->sceneRenderer->debugSDFRenderer) {
                    this->sceneRenderer->debugSDFRenderer->render(this, sdfCmd, app->getMainDescriptorSet(), frameIdx, sdfEnabled);
                }
                // Generic SDF volume (fire/grass): GPU-procedural animation
                // needs no CPU scene edits; just stream the time uniform per
                // frame. The scene slot + depth bindings were already
                // prepared on the main thread; prepareCull here only records
                // the HOST->shader barriers for this CB.
                if (this->sceneRenderer->sdfRenderer) {
                    float t = this->mainTime * (this->raymarchWidget ? this->raymarchWidget->timeScale : 1.0f);
                    this->sceneRenderer->sdfRenderer->setFrame(frameIdx);
                    this->sceneRenderer->sdfRenderer->updateParams(t, frameIdx);
                    // SDF engine GPU interval (slots 22-23): the host->shader
                    // barriers + the ray-march pass.
                    profiler_.markTop(sdfCmd, frameIdx, 22);
                    this->sceneRenderer->sdfRenderer->prepareCull(sdfCmd);
                    this->sceneRenderer->sdfRenderer->render(this, sdfCmd, app->getMainDescriptorSet(), frameIdx, true);
                    profiler_.markBottom(sdfCmd, frameIdx, 23);
                }
                // Wait on tlCull (cull buffers) and tlSolid (solid depth);
                // signal tlSdf for the composite. There is no raster water
                // pass, so tlWater is never signaled or waited on.
                std::vector<VkSemaphore> sdfWaitSemaphores = {tlCull, tlSolid};
                std::vector<uint64_t> sdfWaitValues = {v, v};
                app->submitCommandBufferAsyncToQueue(sdfCmd, app->getSdfQueue(), &tlSdf,
                    sdfWaitSemaphores, true, {}, sdfWaitValues, v, {}, true);
                this->profiler_.times().sdfCpu = std::chrono::duration<float, std::milli>(
                    std::chrono::high_resolution_clock::now() - tSdf).count();
            });
            } // !sdfSkipSubmit (M11 elision: no CB, no tlSdf signal)
        }
        // Wait for the vegetation async task (same rationale as above: keeps its
        // signal semaphore valid and avoids concurrent descriptor-set binds on
        // the shared renderers).
        if (asyncVegFuture.valid()) {
            try {
                asyncVegFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] vegetation task failed, skipping vegetation pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] vegetation task failed with unknown error, skipping vegetation pass this frame" << std::endl;
            }
        }
        if (asyncSdfFuture.valid()) {
            try {
                asyncSdfFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] sdf task failed, skipping SDF pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] sdf task failed with unknown error, skipping SDF pass this frame" << std::endl;
            }
        }
        if (asyncBboxFuture.valid()) {
            try {
                asyncBboxFuture.get();
            } catch (const std::exception &e) {
                std::cerr << "[Async] bbox task failed, skipping bounding-box pass this frame: " << e.what() << std::endl;
            } catch (...) {
                std::cerr << "[Async] bbox task failed with unknown error, skipping bounding-box pass this frame" << std::endl;
            }
        }
        // Restore the per-frame state for the main CB's continued recording.
        this->sceneRenderer->setCmdState(&this->sceneRenderer->frameCmdState);

        // ── Video layer pass (Solid -> Video) ──
        // Recorded on the main command buffer: the submit already waits on all
        // async passes and on the video-array uploads (extra wait semaphores),
        // so the composite sees current frames and no upload writes the array
        // while this pass samples it.
        if (sceneRenderer && sceneRenderer->videoRenderer) {
            // Video pass interval (20/21): owned by the main command buffer and
            // reset here exactly once per frame. It includes the video layer's
            // own cull dispatch and the 1280x720 draw/clear/transitions.
            profiler_.resetSlot(commandBuffer, frameIdx, 20, 2);
            profiler_.markTop(commandBuffer, frameIdx, 20);
            sceneRenderer->videoRenderer->draw(commandBuffer, this, frameIdx,
                                               getMainDescriptorSet(),
                                               camera.getViewProjectionMatrix(),
                                               camera.getPosition(),
                                               settings.lodBias,
                                               settings.maxTargetLod);
            profiler_.markBottom(commandBuffer, frameIdx, 21);
        }

        profiler_.times().cpuRecordBarrier = cpuRecordMsSince(cpuRecordBarrierT0);
        profiler_.times().cpuRecord = std::chrono::duration<float, std::milli>(
            std::chrono::high_resolution_clock::now() - cpuRecordT0).count();
    }

    blender_export::Extras collectBlenderExportExtras() {
        blender_export::Extras extras;
        if (!sceneRenderer || !sceneRenderer->sdfRenderer) return extras;
        const sdf_gpu::SdfScene& scene = sceneRenderer->sdfRenderer->exportScene();
        extras.sdfDefinitions.reserve(scene.definitions().size());
        for (const SdfDefinition& d : scene.definitions()) {
            extras.sdfDefinitions.push_back(
                {static_cast<uint32_t>(d.prim), d.params0, d.params1});
        }
        extras.sdfMaterials.reserve(scene.materials().size());
        for (const SdfMaterial& m : scene.materials()) {
            extras.sdfMaterials.push_back({m.baseColor, m.emission, m.emissionIntensity,
                                           m.roughness, m.metallic, m.opacity,
                                           m.textureLayer, m.textureTiling});
        }
        extras.sdfInstances.reserve(scene.instances().size());
        for (const SdfInstance& i : scene.instances()) {
            extras.sdfInstances.push_back({i.position, i.rotation, i.scale, i.heightScale,
                                           i.radiusScale, i.intensity, i.seed,
                                           i.defIdx, i.matIdx});
        }
        return extras;
    }

    void startBlenderExport(const std::string& path) {
        // S2: the export walks the octree without a long-held tree lock; do not
        // start it while the content worker is mutating the tree or while the
        // chunk dispatch is still reading it.
        if (sceneContentLoading() ||
            contentStreaming_.load(std::memory_order_acquire)) {
            std::cout << "[MyApp] Blender export ignored while content is loading\n";
            return;
        }
        if (!world || useRemote) {
            // Same guard as Save Scene: exporting the empty local scene while
            // rendering a remote one would write the wrong data.
            std::cerr << "[MyApp] Blender export ignored in remote mode\n";
            return;
        }
        blender_export::Options options;
        options.outputPath = path;
        if (sceneRenderer && sceneRenderer->vegetationRenderer) {
            options.billboardCount = sceneRenderer->vegetationRenderer->billboardCount;
            options.billboardScale = sceneRenderer->vegetationRenderer->billboardScale;
        }
        options.lightDirection = light.getDirection();
        // Carry the live engine view into the Blender scene: the generated
        // camera starts exactly where the app camera is looking.
        options.haveCamera = true;
        options.cameraPosition = camera.getPosition();
        options.cameraTarget = camera.getPosition() + camera.getForward() * 2048.0f;
        options.cameraFovYDegrees = camera.getFovYDegrees();
        const blender_export::Extras extras = collectBlenderExportExtras();
        blenderExport_.start(world->scene(), std::move(options), extras);
    }

    void pollBlenderExport() {
        blenderExport_.poll();
    }

    void renderImGui() override {
        static char sceneFolderBuf[512] = "default.scene";

        // VULKAN_HIDE_UI=1: skip the widget/menu UI entirely (headless captures
        // for diagnostics: the ImGui windows otherwise cover the 3D view).
        static const bool hideUi = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (hideUi) return;
        // VULKAN_HIDE_WIDGETS=1 keeps the menu/tab bar and tiled scene windows
        // but hides the floating editor panels and profiling overlay
        // (window-workspace captures).
        static const bool hideWidgets =
            std::getenv("VULKAN_HIDE_WIDGETS") != nullptr;

        // S2: while the content worker owns the octree, structural scene
        // commands are disabled and the explorer is suppressed. While chunks
        // are still streaming, structural commands stay disabled too (a new
        // build would have to join the dispatch threads on the main thread).
        // The rest of the UI (camera, settings, textures) stays interactive.
        const bool contentTreeLocked = sceneContentLoading();
        const bool contentBusy = sceneContentBusy();

        // Keep the tree editor in sync with the active tab every frame. The
        // editor only fires a build after the user stops editing, and
        // SceneManager coalesces requests that arrive while one is running.
        if (treeWidget && sceneManager_) {
            const scene::SceneType* activeType = sceneManager_->activeType();
            const bool testScene = activeType != nullptr &&
                                   activeType->testShapePicker;
            const bool treeActive = testScene &&
                isTreeShape(sceneManager_->activeTab().testShape());
            treeWidget->setSceneActive(testScene);
            treeWidget->setTreeActive(treeActive);
            treeWidget->setBusy(sceneContentLoading());
            if (testScene) {
                treeWidget->setPreset(treePresetForShape(
                    sceneManager_->activeTab().testShape()));
            }
        }

        // VULKAN_HIDE_UI also hides the menu bar for clean scene captures.
        static const bool hideUiMenu = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (!hideUiMenu && ImGui::BeginMainMenuBar()) {
            if (ImGui::BeginMenu("File")) {
                if (ImGui::BeginMenu("Generate Scene",
                                     !contentBusy && !useRemote)) {
                    if (ImGui::MenuItem("Main Scene")) {
                        sceneManager_->requestGenerate(scene::kMainType, {});
                    }
                    if (ImGui::MenuItem("Open World")) {
                        sceneManager_->requestGenerate(scene::kOpenWorldType, {});
                    }
                    if (ImGui::MenuItem("Lisbon")) {
                        sceneManager_->requestGenerate(scene::kLisbonType, {});
                    }
                    if (ImGui::MenuItem("Madeira")) {
                        sceneManager_->requestGenerate(scene::kMadeiraType, {});
                    }
                    if (ImGui::MenuItem("Test Shape")) {
                        scene::LoadOptions options;
                        options.testShape = selectedTestShape_;
                        sceneManager_->requestGenerate(scene::kTestType, options);
                    }
                    if (ImGui::MenuItem("Music Scene")) {
                        sceneManager_->requestGenerate(scene::kMusicType, {});
                    }
                    ImGui::EndMenu();
                }
                if (ImGui::BeginMenu("Scene Tabs",
                                     !contentBusy && !useRemote)) {
                    if (ImGui::MenuItem("New Empty Tab"))
                        sceneManager_->requestNewTab(scene::kEmptyType, {}, false);
                    if (ImGui::MenuItem("New Main Tab"))
                        sceneManager_->requestNewTab(scene::kMainType, {}, true);
                    if (ImGui::MenuItem("New Open World Tab"))
                        sceneManager_->requestNewTab(scene::kOpenWorldType, {}, true);
                    if (ImGui::MenuItem("New Lisbon Tab"))
                        sceneManager_->requestNewTab(scene::kLisbonType, {}, true);
                    if (ImGui::MenuItem("New Madeira Tab"))
                        sceneManager_->requestNewTab(scene::kMadeiraType, {}, true);
                    if (ImGui::MenuItem("New Test Shape Tab")) {
                        scene::LoadOptions options;
                        options.testShape = selectedTestShape_;
                        sceneManager_->requestNewTab(scene::kTestType, options, true);
                    }
                    if (ImGui::MenuItem("New Music Tab"))
                        sceneManager_->requestNewTab(scene::kMusicType, {}, true);
                    ImGui::Separator();
                    if (ImGui::MenuItem("Close Current Tab", nullptr, false,
                                        sceneManager_->tabCount() > 1))
                        sceneManager_->requestClose(sceneManager_->activeIndex());
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Action", nullptr, false, !contentBusy)) action();
                ImGui::Separator();
                if (ImGui::MenuItem("Save Scene...", nullptr, false, !contentBusy))
                    scenePicker_.open(sceneFolderBuf, true,  "Mode: Save");
                if (ImGui::MenuItem("Load Scene...", nullptr, false, !contentBusy))
                    scenePicker_.open(sceneFolderBuf, false, "Mode: Load");
                ImGui::Separator();
                if (ImGui::MenuItem("Export to Blender (.blend)...", nullptr, false, !contentBusy))
                    blenderPicker_.open(blenderExportBuf_, true, "Mode: Export");
                ImGui::Separator();
                if (ImGui::MenuItem("Exit")) requestClose();
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("View")) {
                ImGui::MenuItem("Show Demo", NULL, &imguiShowDemo);
                ImGui::MenuItem("Show Profiling", NULL, &profilingEnabled);
                if (ImGui::MenuItem("Fullscreen", "F11", isFullscreen)) {
                    toggleFullscreen();
                }
                ImGui::Separator();
                if (ImGui::BeginMenu("Editor Theme")) {
                    const bool futuristic =
                        settings.uiTheme == Settings::UiTheme::Futuristic;
                    if (ImGui::MenuItem("Futuristic", nullptr, futuristic)) {
                        settings.uiTheme = Settings::UiTheme::Futuristic;
                        app::applyImGuiTheme(settings.uiTheme);
                    }
                    if (ImGui::MenuItem("Classic", nullptr, !futuristic)) {
                        settings.uiTheme = Settings::UiTheme::Classic;
                        app::applyImGuiTheme(settings.uiTheme);
                    }
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Open Active Scene in Window")) {
                    openSceneWindow(activeSceneTab());
                }
                if (ImGui::MenuItem("Tile All Scenes in Windows")) {
                    tileAllSceneWindows();
                }
                const bool windowsOpen = !sceneWindowLayout_.empty();
                const bool hasMaximized = sceneWindowLayout_.maximized() != nullptr;
                if (ImGui::MenuItem("Maximize Focused Scene", nullptr, false, windowsOpen)) {
                    sceneWindowLayout_.maximize(sceneWindowLayout_.focused());
                }
                if (ImGui::MenuItem("Restore Window Layout", nullptr, false, hasMaximized)) {
                    sceneWindowLayout_.maximize(nullptr);
                }
                if (ImGui::MenuItem("Minimize Focused Scene", nullptr, false, windowsOpen)) {
                    minimizeSceneWindow(sceneWindowLayout_.focused());
                }
                if (ImGui::MenuItem("Close All Scene Windows", nullptr, false, windowsOpen)) {
                    closeAllSceneWindows();
                }
                ImGui::Separator();
                if (ImGui::BeginMenu("Scenes", sceneManager_ != nullptr)) {
                    // The tab strip is hidden while tiling; this list is the
                    // fallback switcher for scenes minimized out of the layout
                    // and for opening another scene as a tiled window.
                    for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
                        const scene::SceneTab* tab = sceneManager_->tabAt(i);
                        if (!tab) continue;
                        char label[160];
                        std::snprintf(label, sizeof(label), "%s##sceneMenu%zu",
                                      tab->name().c_str(), i);
                        const bool open = sceneWindowLayout_.contains(tab);
                        if (ImGui::MenuItem(label, nullptr, open)) {
                            if (open) {
                                sceneWindowLayout_.focus(tab);
                                if (i != sceneManager_->activeIndex())
                                    sceneManager_->requestSwitch(i);
                            } else {
                                openSceneWindow(tab);
                            }
                        }
                    }
                    ImGui::EndMenu();
                }
                ImGui::EndMenu();
            }
            // Widget menu
            widgetManager.renderMenu();
            ImGui::EndMainMenuBar();

            // Scene tab bar: a compact strip directly under the main menu.
            // Selecting a tab only records a request; SceneManager performs
            // the actual switch after present. In tiled window mode the scene
            // titles already live in the pane headers, so the strip is hidden
            // and the tiles take the space under the menu bar.
            static float sceneTabBarHeight = 0.0f;
            if (sceneWindowLayout_.empty()) {
                const ImGuiWindowFlags tabFlags =
                    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                    ImGuiWindowFlags_NoFocusOnAppearing;
                ImGui::SetNextWindowPos(ImVec2(0.0f, ImGui::GetFrameHeight()));
                ImGui::SetNextWindowSize(ImVec2(ImGui::GetIO().DisplaySize.x, 0.0f));
                ImGui::Begin("##SceneTabBar", nullptr, tabFlags);
                const size_t tabCount = sceneManager_ ? sceneManager_->tabCount() : 0;
                const size_t activeTab =
                    sceneManager_ ? sceneManager_->activeIndex() : 0;
                if (ImGui::BeginTabBar("##SceneTabs",
                                       ImGuiTabBarFlags_Reorderable |
                                       ImGuiTabBarFlags_AutoSelectNewTabs)) {
                    for (size_t i = 0; i < tabCount; ++i) {
                        const scene::SceneTab* tab = sceneManager_->tabAt(i);
                        if (!tab) continue;
                        char label[128];
                        std::snprintf(label, sizeof(label), "%s###sceneTab%zu",
                                      tab->name().c_str(), i);
                        const bool forceSelect = (i == activeTab &&
                                                  i != uiActiveTab_);
                        bool open = true;
                        const ImGuiTabItemFlags itemFlags =
                            forceSelect ? ImGuiTabItemFlags_SetSelected : 0;
                        if (ImGui::BeginTabItem(label, &open, itemFlags)) {
                            uiActiveTab_ = i;
                            // In window mode the tab bar is the scene switcher:
                            // selecting a minimized scene reopens its tiled pane.
                            // Selecting an already-open pane only focuses the
                            // layout; the active scene follows clicks inside the
                            // pane, so the tab bar cannot fight the workspace.
                            if (!sceneWindowLayout_.empty()) {
                                if (sceneWindowLayout_.contains(tab)) {
                                    sceneWindowLayout_.focus(tab);
                                    if (ImGui::IsItemClicked() && i != activeTab)
                                        sceneManager_->requestSwitch(i);
                                } else if (ImGui::IsItemClicked()) {
                                    openSceneWindow(tab);
                                }
                            } else if (i != activeTab) {
                                sceneManager_->requestSwitch(i);
                            }
                            ImGui::EndTabItem();
                        }
                        if (!open) {
                            if (sceneWindowLayout_.contains(tab))
                                minimizeSceneWindow(tab);
                            sceneManager_->requestClose(i);
                        }
                    }
                    if (ImGui::TabItemButton("+", ImGuiTabItemFlags_Trailing))
                        ImGui::OpenPopup("NewSceneTabPopup");
                    ImGui::EndTabBar();
                }
                if (ImGui::BeginPopup("NewSceneTabPopup")) {
                    if (ImGui::MenuItem("Empty Tab"))
                        sceneManager_->requestNewTab(scene::kEmptyType, {}, false);
                    if (ImGui::MenuItem("Main Scene"))
                        sceneManager_->requestNewTab(scene::kMainType, {}, true);
                    if (ImGui::MenuItem("Open World"))
                        sceneManager_->requestNewTab(scene::kOpenWorldType, {}, true);
                    if (ImGui::MenuItem("Lisbon"))
                        sceneManager_->requestNewTab(scene::kLisbonType, {}, true);
                    if (ImGui::MenuItem("Madeira"))
                        sceneManager_->requestNewTab(scene::kMadeiraType, {}, true);
                    if (ImGui::MenuItem("Test Shape")) {
                        scene::LoadOptions options;
                        options.testShape = selectedTestShape_;
                        sceneManager_->requestNewTab(scene::kTestType, options, true);
                    }
                    if (ImGui::MenuItem("Music Scene"))
                        sceneManager_->requestNewTab(scene::kMusicType, {}, true);
                    ImGui::EndPopup();
                }
                sceneTabBarHeight = ImGui::GetWindowSize().y;
                ImGui::End();
            } else {
                // No tab strip while tiling: the pane headers are the titles.
                sceneTabBarHeight = 0.0f;
            }

            // Tiled scene windows: lay out leaves first (the desired target
            // sizes drive this frame's offscreen renders), then draw the pane
            // chrome and its last completed image.
            sceneWorkspaceTop_ = ImGui::GetFrameHeight() + sceneTabBarHeight;
            layoutSceneWindows();
            updateSceneViewRenderers();
            renderSceneWindowsUi();

            std::filesystem::path chosenScene;
            if (scenePicker_.render(chosenScene) && !contentBusy) {
                std::string s = chosenScene.string();
                if (s.size() < sizeof(sceneFolderBuf)) {
                    std::memcpy(sceneFolderBuf, s.c_str(), s.size());
                    sceneFolderBuf[s.size()] = '\0';
                }
                if (scenePicker_.isSaveMode()) {
                    // Saving the (empty) local scene over a file while
                    // rendering remotely would destroy data: refuse.
                    if (world && !useRemote) world->scene().save(sceneFolderBuf, &settings);
                    else std::cout << "[MyApp] save ignored in remote mode\n";
                } else {
                    sceneManager_->requestLoadFile(sceneFolderBuf);
                }
            }

            std::filesystem::path chosenGlb;
            if (blenderPicker_.render(chosenGlb) && !contentBusy) {
                const std::string s = chosenGlb.string();
                if (s.size() < sizeof(blenderExportBuf_)) {
                    std::memcpy(blenderExportBuf_, s.c_str(), s.size());
                    blenderExportBuf_[s.size()] = '\0';
                }
                startBlenderExport(s);
            }

            // Small top-left overlay under the main menu bar. The widget only
            // draws a plain snapshot; no MyApp pointer crosses the boundary.
            {
                app::StatsOverlayData stats;
                stats.renderer = sceneRenderer;
                stats.loadedTextureLayers = loadedTextureLayers;
                stats.sceneTabBarHeight = sceneTabBarHeight;
                stats.profiling = profilingEnabled;
                stats.sdfProfiling = &sdfProfilingEnabled_;
                const app::GpuProfiler::Times& times = profiler_.times();
                // depthPrepass/water are retained for this overlay only; the
                // profiler no longer reads the retired depth/water queries.
                stats.depthPrepass = times.depthPrepass;
                stats.sky = times.sky;
                stats.solidDraw = times.solidDraw;
                stats.vegetation = times.vegetation;
                stats.water = times.water;
                stats.postProcess = times.postProcess;
                stats.imgui = times.imgui;
                stats.sdf = times.sdf;
                stats.sdfCpu = times.sdfCpu;
                stats.octreeMarch = times.octreeMarch;
                stats.fps = times.fps;
                stats.cpuUpdate = times.cpuUpdate;
                stats.cpuRecord = times.cpuRecord;
                stats.cpuRecordCull = times.cpuRecordCull;
                stats.cpuRecordUbo = times.cpuRecordUbo;
                stats.cpuRecordDesc = times.cpuRecordDesc;
                stats.cpuRecordBarrier = times.cpuRecordBarrier;
                stats.totalSubmitted = getTotalSubmitted();
                stats.memoryBudgets.reserve(4);
                for (const MemoryHeapBudget& b : getMemoryBudgets()) {
                    stats.memoryBudgets.push_back(
                        {static_cast<uint64_t>(b.flags), b.usage, b.budget, b.size});
                }
                if (!hideWidgets) statsOverlay_.render(stats);
            }

            // Small top-right overlay under the main menu bar showing gamepad connection
            {
                ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
                ImGui::SetNextWindowBgAlpha(0.35f);
                float padding = 10.0f;
                float y = ImGui::GetFrameHeight() + sceneTabBarHeight + 6.0f; // menu bar + scene tabs
                ImVec2 disp = ImGui::GetIO().DisplaySize;
                // anchor by top-right using pivot (1,0)
                ImGui::SetNextWindowPos(ImVec2(disp.x - padding, y), ImGuiCond_Always, ImVec2(1.0f, 0.0f));

                bool gamepadConnected = false;
                for (int jid = GLFW_JOYSTICK_1; jid <= GLFW_JOYSTICK_LAST; ++jid) {
                    if (glfwJoystickIsGamepad(jid)) { gamepadConnected = true; break; }
                }
                bool wiimoteConnected = nunchukPublisher.isConnected();

                ImGui::Begin("GamepadOverlay", nullptr, flags);

                // Keyboard (always present)
                {
                    const char* catLabel = controllerManager.keyboardContext.activeCategory() == PageCategory::CAMERA ? "CAM" : "BRU";
                    ImGui::Text("Keyboard %s", catLabel);
                    ImGui::Text("%s", controllerManager.keyboardContext.activeSubpageName().c_str());
                }

                if (gamepadConnected) {
                    ImGui::Separator();
                    const char* catLabel = controllerManager.gamepadContext.activeCategory() == PageCategory::CAMERA ? "CAM" : "BRU";
                    ImGui::Text("Gamepad %s", catLabel);
                    ImGui::Text("%s", controllerManager.gamepadContext.activeSubpageName().c_str());
                }

                if (wiimoteConnected) {
                    ImGui::Separator();
                    const char* catLabel = controllerManager.wiimoteContext.activeCategory() == PageCategory::CAMERA ? "CAM" : "BRU";
                    ImGui::Text("Wiimote %s", catLabel);
                    ImGui::Text("%s", controllerManager.wiimoteContext.activeSubpageName().c_str());
                }

                ImGui::End();
            }
        }

        if (imguiShowDemo) ImGui::ShowDemoWindow(&imguiShowDemo);

        // Update per-frame widget state (avoid storing VulkanApp* inside widgets)
        if (renderTargetsWidget) renderTargetsWidget->setFrameInfo(getCurrentFrame(), getWidth(), getHeight());
        if (vulkanResourcesManagerWidget) vulkanResourcesManagerWidget->updateWithApp(this);
        if (queueTimelineWidget) queueTimelineWidget->updateWithApp(this);

        // Render radial menu (behind all widgets)
        if (radialMenu) {
            radialMenu->Update();
            radialMenu->Draw();
        }

        // Blender export: progress while running, result modal when finished.
        if (blenderExport_.running()) {
            const std::string phase = blenderExport_.phase();
            if (ImGui::Begin("Blender Export", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
                ImGui::TextUnformatted("Tessellating the octree and writing the .glb...");
                ImGui::ProgressBar(blenderExport_.progress(), ImVec2(360.0f, 0.0f));
                ImGui::TextDisabled("%s", phase.c_str());
                if (ImGui::Button("Cancel")) blenderExport_.requestCancel();
            }
            ImGui::End();
        }
        if (blenderExport_.statusPending()) {
            blenderExport_.takeStatus(blenderExportStatsCopy_);
            ImGui::OpenPopup("Blender Export Result");
        }
        if (ImGui::BeginPopupModal("Blender Export Result", nullptr,
                                   ImGuiWindowFlags_AlwaysAutoResize)) {
            const blender_export::Stats& stats = blenderExportStatsCopy_;
            if (stats.ok) {
                ImGui::TextColored(ImVec4(0.2f, 0.9f, 0.2f, 1.0f),
                                   stats.blendWritten ? "Blender scene exported"
                                                      : "Export complete");
                ImGui::Text("%zu chunks, %zu solid tris, %zu water tris",
                            stats.chunks, stats.solidTriangles, stats.waterTriangles);
                ImGui::Text("%zu grass tufts, %zu SDF instances, %zu materials",
                            stats.grassInstances, stats.sdfInstances, stats.usedMaterials);
                ImGui::Separator();
                if (stats.blendWritten) {
                    ImGui::TextDisabled("%s", stats.blendPath.c_str());
                }
                if (!stats.outputPath.empty()) {
                    ImGui::TextDisabled("%s", stats.outputPath.c_str());
                }
                ImGui::TextDisabled("%s", stats.scriptPath.c_str());
                ImGui::TextDisabled("%s", stats.configPath.c_str());
                ImGui::TextDisabled("%s", stats.readmePath.c_str());
                if (!stats.blenderLogPath.empty()) {
                    ImGui::TextDisabled("%s", stats.blenderLogPath.c_str());
                }
                if (!stats.warning.empty()) {
                    ImGui::Spacing();
                    ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.1f, 1.0f), "%s",
                                       stats.warning.c_str());
                }
            } else {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Export failed");
                ImGui::TextWrapped("%s", stats.error.c_str());
            }
            ImGui::Separator();
            if (ImGui::Button("Close")) ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }

        // Render all widgets. S2: the octree explorer walks raw nodes without
        // the tree lock; skip it while the content worker is building.
        // VULKAN_HIDE_UI=1 keeps the 3D scene only (headless capture/A-B).
        static const bool hideUiForCapture = std::getenv("VULKAN_HIDE_UI") != nullptr;
        if (!hideUiForCapture && !hideWidgets) {
            if (contentTreeLocked) {
                std::vector<Widget*> skip;
                if (octreeExplorerWidget) skip.push_back(octreeExplorerWidget.get());
                widgetManager.renderAllExcept(skip);
            } else {
                widgetManager.renderAll();
            }
        }

        // Music analysis runs even when the widget window is hidden, then
        // the compact features are forwarded into the water GPU params
        // (SSBO musicAudio vecs) for MUSIC_REACTIVE_WATER. The analyser owns
        // the FFT; the shader only reads these uploaded values.
        if (mp3Widget) {
            if (sceneRenderer && sceneRenderer->waterRenderer) {
                const AudioFeatures& af = mp3Widget->audioFeatures();
                const bool active = mp3Widget->musicReactiveActive() && af.valid;
                sceneRenderer->waterRenderer->updateMusicAudio(
                    af.amplitude, af.bassEnergy, af.midEnergy, af.highEnergy,
                    af.beatIntensity, active);
            }
        }

        // S1: while the last boot stages run, keep a compact progress readout
        // on top of the full UI. It disappears when setup completes.
        if (isLoading) drawBootPanel(true);
        // S2: content build / chunk-streaming readout, independent of the boot
        // stage. It is the visible sign that the world is being built while
        // the camera and the rest of the UI stay live.
        if (sceneContentLoading() ||
            contentStreaming_.load(std::memory_order_acquire)) {
            drawContentPanel();
        }
    }

    void draw(VkCommandBuffer &commandBuffer) override {
        // Only record draw commands; command buffer and render pass are already active
        if (commandBuffer == VK_NULL_HANDLE) {
            std::cerr << "[MyApp::draw] Error: commandBuffer is VK_NULL_HANDLE, skipping draw." << std::endl;
            return;
        }
        if (!sceneRenderer) {
            std::cerr << "[MyApp::draw] Error: sceneRenderer is nullptr, skipping draw." << std::endl;
            return;
        }
        if (!world) {
            std::cerr << "[MyApp::draw] Error: world is nullptr, skipping draw." << std::endl;
            return;
        }

    

        uint32_t frameIdx = getCurrentFrame();

        // Multi-scene window mode: the scene images were rendered into their
        // own targets before this command buffer. The tiled ImGui windows sample
        // those images; the single-scene composite chain is bypassed.
        if (!sceneWindowLayout_.empty()) {
            ImDrawData* drawData = ImGui::GetDrawData();
            if (drawData) {
                std::lock_guard<std::mutex> qlock(
                    getQueueSubmitMutex(getGraphicsQueue()));
                ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
            }
            return;
        }

        glm::mat4 viewProj = camera.getViewProjectionMatrix();
        glm::mat4 invViewProj = glm::inverse(viewProj);

        // Composite offscreen scene + water + brush into the swapchain
        if (sceneRenderer && sceneRenderer->postProcessRenderer) {
            VkImageView skyViewPP = sceneRenderer->skyRenderer ? sceneRenderer->skyRenderer->getSkyView(frameIdx) : VK_NULL_HANDLE;
            VkImageView brushColorView = sceneRenderer->brushRenderer ? sceneRenderer->brushRenderer->getColorView(frameIdx) : VK_NULL_HANDLE;
            VkImageView brushDepthView = sceneRenderer->brushRenderer ? sceneRenderer->brushRenderer->getDepthView(frameIdx) : VK_NULL_HANDLE;
            VkImageView vegColorView = VK_NULL_HANDLE;
            VkImageView vegDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->vegetationRenderer) {
                vegColorView = sceneRenderer->vegetationRenderer->getVegColorView(frameIdx);
                vegDepthView = sceneRenderer->vegetationRenderer->getVegDepthView(frameIdx);
            }
            VkImageView sdfColorView = VK_NULL_HANDLE;
            VkImageView sdfDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->debugSDFRenderer) {
                sdfColorView = sceneRenderer->debugSDFRenderer->getSdfColorView(frameIdx);
                sdfDepthView = sceneRenderer->debugSDFRenderer->getSdfDepthView(frameIdx);
            }
            VkImageView bboxColorView = VK_NULL_HANDLE;
            VkImageView bboxDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->boundingBoxRenderer) {
                bboxColorView = sceneRenderer->boundingBoxRenderer->getBboxColorView(frameIdx);
                bboxDepthView = sceneRenderer->boundingBoxRenderer->getBboxDepthView(frameIdx);
            }
            VkImageView fireColorView = VK_NULL_HANDLE;
            VkImageView fireDepthView = VK_NULL_HANDLE;
            if (sceneRenderer->sdfRenderer) {
                fireColorView = sceneRenderer->sdfRenderer->getSdfColorView(frameIdx);
                fireDepthView = sceneRenderer->sdfRenderer->getSdfDepthView(frameIdx);
            }
            VkImageView videoColorView = sceneRenderer->videoRenderer
                                             ? sceneRenderer->videoRenderer->colorView(frameIdx) : VK_NULL_HANDLE;
            VkImageView videoDepthView = sceneRenderer->videoRenderer
                                             ? sceneRenderer->videoRenderer->depthView(frameIdx) : VK_NULL_HANDLE;
            float brushAlpha = 0.5f;
            float brushMode = 0.0f;
            const BrushEntry* brushEntry = brushManager.getSelectedEntry();
            if (brushEntry) {
                brushAlpha = brushEntry->opacity;
                brushMode = static_cast<float>(brushEntry->brushMode);
            }
            profiler_.markTop(commandBuffer, frameIdx, 16);
            sceneRenderer->postProcessRenderer->render(
                this,
                commandBuffer,
                sceneRenderer->solidRenderer->getColorView(frameIdx),
                sceneRenderer->solidRenderer->getDepthView(frameIdx),
                // Water is already in the solid color/depth (octree raymarch).
                // Bind the zero-alpha dummy so the composite's water branch
                // collapses to the base color.
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                brushColorView,
                brushDepthView,
                sceneRenderer->waterRenderer->getDummyWaterColorView(),
                vegColorView,
                vegDepthView,
                sdfColorView,
                sdfDepthView,
                bboxColorView,
                bboxDepthView,
                fireColorView,
                fireDepthView,
                videoColorView,
                videoDepthView,
                brushAlpha,
                brushMode,
                viewProj,
                invViewProj,
                uboStatic.viewPosition,
                frameIdx,
                skyViewPP,
                false, // no raster water pass: its blur inputs are dummies
                // M12 (perf report 22): the vegetation offscreen targets are
                // downscaled -> composite takes the closest of the 2x2
                // veg-depth taps instead of one bilinear sample.
                settings.vegetationRenderScale < 0.999f,
                // Shared wind field (binding 27) + clock for the wind debug
                // raymarch overlay. Buffer owned/streamed by
                // VegetationRenderer; mainTime matches the vegetation clock.
                sceneRenderer->vegetationRenderer->getWindFieldBuffer().buffer,
                mainTime,
                // Atmosphere partner inputs: the SAME SkyUniform buffer the
                // scene set binds at 6 (no second upload) + the sun data the
                // WaterUBO does not carry. sunDirection points TOWARD the sun
                // (lightDirection points from the light into the scene).
                sceneRenderer->skyRenderer->getSkyUniformBuffer().buffer,
                -glm::normalize(uboStatic.lightDirection),
                // Day factor: identical smoothstep the sky shader uses, so the
                // fog and the sky agree about when night falls.
                glm::smoothstep(-0.2f, 0.2f, -uboStatic.lightDirection.y));
            profiler_.markBottom(commandBuffer, frameIdx, 17);
        }

        // Brush overlay is composited inside the PostProcess pass using the
        // brush_color and brush_depth targets from the early brush pass, with
        // depth testing against both scene_depth (solids) and water_depth.

        // ── Wind raymarch mode (WindRaymarchRenderer) ────────────────────────
        // Renders |wind| == target speed of the shared field as a raymarched
        // isosurface over the composed frame. Its parameters UBO and host->
        // fragment barrier were recorded in preRenderPass (the barrier is not
        // legal inside dynamic rendering); the march is clipped by the solid
        // scene depth. Drawn before the trails so the particle overlay stays on
        // top.
        if (sceneRenderer && sceneRenderer->windRaymarchRenderer) {
            sceneRenderer->windRaymarchRenderer->render(
                this, commandBuffer, frameIdx, settings.windRaymarchEnabled);
        }

        // ── Wind-trail particles (WindRenderer) ──────────────────────────────
        // Translucent world-space streaks over the composed frame. The
        // simulation was dispatched in preRenderPass (compute cannot be
        // recorded inside this rendering scope) and its compute->vertex barrier
        // is already recorded, so the state read here is this frame's.
        if (sceneRenderer && sceneRenderer->windRenderer) {
            sceneRenderer->windRenderer->render(
                this, commandBuffer, frameIdx, settings.windParticlesEnabled,
                settings.windParticles);
        }

        // ImGui rendering
        // Agent captures are scene-only by default (the UI is still built; it
        // is just not recorded into the capture frame).
        const bool captureHidesUi = frameCaptureActive() && !frameCaptureIncludesUi();
        ImDrawData* draw_data = ImGui::GetDrawData();
        if (captureHidesUi) {
            // nothing to record
        } else if (!draw_data) {
            std::cerr << "[MyApp::draw] Warning: ImGui::GetDrawData() returned nullptr, skipping ImGui rendering." << std::endl;
        } else if (commandBuffer == VK_NULL_HANDLE) {
            std::cerr << "[MyApp::draw] Error: commandBuffer is VK_NULL_HANDLE before ImGui rendering, skipping ImGui." << std::endl;
        } else {
            profiler_.markTop(commandBuffer, getCurrentFrame(), 18);
            {
                // ImGui's dynamic texture uploads (font atlas created on the
                // first frame, widget textures) issue their own vkQueueSubmit /
                // vkQueueWaitIdle on this queue. Serialize with the engine's
                // frame and async upload submissions.
                std::lock_guard<std::mutex> qlock(getQueueSubmitMutex(getGraphicsQueue()));
                ImGui_ImplVulkan_RenderDrawData(draw_data, commandBuffer);
            }
            profiler_.markBottom(commandBuffer, getCurrentFrame(), 19);
        }
    }

    void clean() override {
    // Stop the raymarch table/vegetation worker before any scene/resource
    // teardown: it holds Scene& and reads the octrees.
    waitForRaymarchBuild();
    // Stop the Blender export worker before any scene/resource teardown: it
    // holds the scene alive through world->scene().
    blenderExport_.cancelAndJoin();
    // The scene manager joins its content builder in stopPools() before the
    // octrees/GPU resources are destroyed (CPU-only work).
    // Exit viewpoint, logged next to the saved exit screenshot so a report
    // of "X is not visible" can be reproduced pixel-exact in the CPU probe
    // (same format as the startup [Camera Setup] line).
    printf("[Camera Exit] Position: (%.1f, %.1f, %.1f)\n", camera.getPosition().x, camera.getPosition().y, camera.getPosition().z);
    printf("[Camera Exit] Forward: (%.3f, %.3f, %.3f)\n", camera.getForward().x, camera.getForward().y, camera.getForward().z);
    if (benchFrames_ > 0) {
        const double n = static_cast<double>(benchFrames_);
        // T9: mean keys stay in place for the existing parsers; median/p95 for
        // gpu/update/record follow them, then the T6 cpu_record sub-timer
        // means. Percentiles use linear interpolation over the same
        // ready-frame samples that feed the means (percentile() sorts a copy).
        printf("[Bench] frames=%llu gpu=%.3f post=%.3f sky=%.3f cpu_update=%.3f cpu_record=%.3f cull=%.3f brush=%.3f video=%.3f cards=%.3f impostors=%.3f traversal=%.3f solid=%.3f veg=%.3f gpu_median=%.3f gpu_p95=%.3f cpu_update_median=%.3f cpu_update_p95=%.3f cpu_record_median=%.3f cpu_record_p95=%.3f cpu_record_cull=%.3f cpu_record_ubo=%.3f cpu_record_desc=%.3f cpu_record_barrier=%.3f\n",
               static_cast<unsigned long long>(benchFrames_),
               benchSumGpu_ / n, benchSumPost_ / n, benchSumSky_ / n,
               benchSumCpuUpdate_ / n, benchSumCpuRecord_ / n,
               benchSumCull_ / n, benchSumBrush_ / n, benchSumVideo_ / n,
               benchSumCards_ / n, benchSumImpostors_ / n,
               benchSumTraversal_ / n, benchSumSolid_ / n, benchSumVeg_ / n,
               percentile(benchGpuSamples_, 50.0), percentile(benchGpuSamples_, 95.0),
               percentile(benchCpuUpdateSamples_, 50.0),
               percentile(benchCpuUpdateSamples_, 95.0),
               percentile(benchCpuRecordSamples_, 50.0),
               percentile(benchCpuRecordSamples_, 95.0),
               benchSumCpuRecordCull_ / n, benchSumCpuRecordUbo_ / n,
               benchSumCpuRecordDesc_ / n, benchSumCpuRecordBarrier_ / n);
    }
    // Ensure all GPU work is finished before tearing down any Vulkan resources.
    // Belt-and-suspenders: VulkanApp::cleanup() already calls deviceWaitIdle()
    // before clean(), but draining the upload queues and stopping thread pools
    // may have left work in flight.
    deviceWaitIdle();

    // Scene windows own independent offscreen targets/descriptors and ImGui
    // texture handles. Remove them while ImGui and the device are still alive.
    destroyAllSceneViews();

    // Video decoding workers must stop before the device (and the array layers
    // they upload into) go away. Deferred upload callbacks hold a weak reference
    // to the service internals, so they become no-ops after shutdown().
    if (videoTextureService) {
        videoTextureService->shutdown();
        videoTextureService.reset();
    }

    // Remote streaming stops first: disconnect wakes mesh fetchers blocked on
    // the socket (they run on the gen pools stopped below), then joins the
    // receiver and dispatch threads.
    stopRemoteStreaming();

    // Join tessellation thread before tearing down Vulkan resources.
    if (sceneProcessThread.joinable()) sceneProcessThread.join();

        // Free all ImGui descriptor sets owned by the widget while ImGui is still
        // alive. clean() is called before cleanupImGui(), so this is safe.
        // Without this, ~RenderTargetsWidget() (called from ~MyApp() after Vulkan
        // teardown) would try to free descriptors from a destroyed pool.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }

        if (impostorService) {
            impostorService->invalidateImGuiDescriptors();
            impostorService->cleanup();
        }

        // Stop serving before the scene is torn down (the providers reference
        // it, so the transport must be closed first).
        if (sceneServer) {
            sceneServer->stop();
            sceneServer.reset();
        }

        // Droplet sim/renderer own device-local buffers created through the
        // app; destroy them before the scene renderer drains its own resources.
        droplets_.shutdown(this);

        // Stop ALL thread pools BEFORE sceneRenderer->cleanup() drains the
        // upload queues. Workers may push new upload jobs via tessellation
        // callbacks; if pools are still running when streamer.destroy()
        // drains the MPSCQueues, new jobs pushed after the drain will be
        // left as orphans and crash during ~MPSCQueue().
        asyncThreadPool.stop();
        // Loader-owned listeners must be unsubscribed before their SceneTab
        // (and loader) is destroyed.
        detachTerrainListener();
        if (sceneManager_) sceneManager_->stopPools();
        if (world) world->stopPools();
        // Shared tree octrees are not tab-owned: stop their pools here too, so
        // no CPU worker survives into the GPU teardown path.
        if (globalTrees_) globalTrees_->stop();
        if (sceneRenderer) sceneRenderer->stopGenPools();

        // Cleanup scene renderer and all sub-renderers (must happen while
        // the Vulkan device is still alive). streamer.destroy() drains the
        // upload queues — safe now because all pools are stopped.
        if (sceneRenderer) {
            sceneRenderer->cleanup(this);
        }

        profiler_.destroy(this);
        // NOTE: Vulkan-owned objects for global managers are now cleaned up by
        // `VulkanResourceManager::cleanup(device)`. Avoid calling manager-level
        // destroy/cleanup routines here that perform Vulkan destroys to prevent
        // double-destruction ordering issues. If a manager needs CPU-only
        // cleanup, add a dedicated method and call it here.

        // Delete scene objects while the Vulkan device is still alive. Their
        // destructors (TerrainStreamer → UploadManager → MPSCQueue) must not
        // run after vkDestroyDevice().
        delete sceneRenderer; sceneRenderer = nullptr;
        sceneManager_.reset();
        world = nullptr;
    }

    void stopBackgroundThreads() override {
        // Device-lost teardown path: join/stop CPU threads only, never touch
        // Vulkan (any vkDestroy* on objects still tracked in use would trip a
        // validation error). Mirrors the thread-stopping half of clean().
        // Remote streaming stops first so blocked mesh fetchers wake up.
        stopRemoteStreaming();
        // Cancel the Blender export and join the content builder before the
        // scene/allocators are torn down.
        blenderExport_.cancelAndJoin();
        if (sceneProcessThread.joinable()) sceneProcessThread.join();
        asyncThreadPool.stop();
        detachTerrainListener();
        if (sceneManager_) sceneManager_->stopPools();
        if (world) world->stopPools();
        if (globalTrees_) globalTrees_->stop();
        if (sceneRenderer) sceneRenderer->stopGenPools();
        // Device lost: skip Vulkan cleanup (handles are gone with the device);
        // just drop the CPU-side view objects.
        sceneViewStates_.clear();
        frameSceneViews_.clear();
    }

    void onSwapchainResized(uint32_t width, uint32_t height) override {
        if (sceneRenderer) {
            sceneRenderer->onSwapchainResized(this, width, height);
        }
        // Per-window targets are independent of the swapchain size, but their
        // colour format may have changed. Force a recreate on the next update.
        for (auto& state : sceneViewStates_) {
            if (state) {
                state->targetW = 0;
                state->targetH = 0;
            }
        }
        // H8: the sky offscreen targets were recreated with undefined contents
        // (and possibly new handles); force re-rendering until the cache is
        // repopulated. A few warmup frames cover all in-flight consumers.
        {
            std::lock_guard<std::mutex> lock(skySigMutex);
            skyRenderRuns = 0;
            skySigValid = false;
        }
    }

    void preImGuiShutdown() override {
        // Free all ImGui descriptor sets BEFORE Shutdown while the old backend data
        // is still alive. This avoids freeing DS allocated with the old descriptor
        // set layout through the new backend data after a Shutdown/Init cycle.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        textureArrayManager.invalidateImGuiDescriptors();
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }
        if (impostorService) {
            impostorService->invalidateImGuiDescriptors();
        }
    }

    void onImGuiRecreated() override {
        // Widget handles were nulled by preImGuiShutdown(); this is a no-op.
        if (renderTargetsWidget) {
            renderTargetsWidget->invalidateImGuiDescriptors();
        }
        if (videoTextureService) {
            videoTextureService->invalidatePreviews();
        }
        if (impostorService) {
            impostorService->recreateImGuiDescriptors();
        }
    }

    void onEvent(const EventPtr &event) override {
        if (auto closeEvent = std::dynamic_pointer_cast<CloseWindowEvent>(event)) {
            requestClose();
            return;
        }
        if (auto fullscreenEvent = std::dynamic_pointer_cast<ToggleFullscreenEvent>(event)) {
            toggleFullscreen();
            return;
        }
        if (auto qualityEvent = std::dynamic_pointer_cast<SetGraphicsQualityEvent>(event)) {
            // Runs on the queued-event drain (main thread, before frame
            // recording). The authored per-layer WaterSettings are left
            // untouched, so nothing has to be re-uploaded to the water GPU
            // params; the renderer-owned ray/wind masters are set on the next
            // frame's sky/vegetation uploads.
            applyGraphicsPreset(qualityEvent->quality);
            return;
        }
        if (auto applyEvent = std::dynamic_pointer_cast<ApplyBrushToSceneEvent>(event)) {
            brushApplyToScenePending = true;
            return;
        }
        if (auto texEvent = std::dynamic_pointer_cast<SetBrushTextureEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be && be->materialIndex != texEvent->index) {
                be->materialIndex = texEvent->index;
            }
            return;
        }
        if (auto sdfEvent = std::dynamic_pointer_cast<SetBrushSdfTypeEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be && be->sdfType != sdfEvent->sdfType) {
                be->sdfType = sdfEvent->sdfType;
            }
            return;
        }
        if (auto ctrlEvent = std::dynamic_pointer_cast<SetBrushControlEvent>(event)) {
            brushManager.controlMode = ctrlEvent->mode;

            // Map BrushControlMode to PageControl
            PageControl pc = PageControl::TRANSLATE;
            switch (ctrlEvent->mode) {
                case BrushControlMode::TRANSLATE:  pc = PageControl::TRANSLATE;  break;
                case BrushControlMode::AIM:        pc = PageControl::AIM;        break;
                case BrushControlMode::SCALE:      pc = PageControl::SCALE;      break;
                case BrushControlMode::TEXTURE:    pc = PageControl::TEXTURE;    break;
                case BrushControlMode::ATTRIBUTE:  pc = PageControl::ATTRIBUTE;  break;
                case BrushControlMode::COLOR:      pc = PageControl::COLOR;      break;
                default: break;
            }

            // Switch all controller contexts to Brush page + selected subpage
            controllerManager.switchAllToBrush(pc);
            return;
        }
        if (auto pageEvent = std::dynamic_pointer_cast<SetPageEvent>(event)) {
            brushManager.controlMode = pageEvent->brushMode;

            controllerManager.switchAllContexts(pageEvent->category, pageEvent->control);
            return;
        }
        if (auto paintEvent = std::dynamic_pointer_cast<SetBrushPaintModeEvent>(event)) {
            brushManager.paintMode = paintEvent->mode;

            // Update brushMode on the selected entry so the renderer sees it
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be) {
                switch (paintEvent->mode) {
                    case BrushPaintMode::ADD:    be->brushMode = 0; break;
                    case BrushPaintMode::REMOVE: be->brushMode = 1; break;
                    case BrushPaintMode::PAINT:  be->brushMode = 2; break;
                    default: break;
                }
            }

            controllerManager.switchAllToBrush(PageControl::ATTRIBUTE);
            return;
        }
        if (auto dragEvent = std::dynamic_pointer_cast<SetBrushDragModeEvent>(event)) {
            brushManager.dragMode = dragEvent->mode;

            controllerManager.switchAllToBrush(PageControl::ATTRIBUTE);
            return;
        }
        if (auto hsvEvent = std::dynamic_pointer_cast<SetBrushHSVEvent>(event)) {
            BrushEntry* be = brushManager.getSelectedEntry();
            if (be) {
                if (hsvEvent->component == "Hue") {
                    be->hsv.x = hsvEvent->value;
                } else if (hsvEvent->component == "Saturation") {
                    be->hsv.y = hsvEvent->value / 100.0f;
                } else if (hsvEvent->component == "Value") {
                    be->hsv.z = hsvEvent->value / 100.0f;
                }
            }
            return;
        }
        if (auto lightEvent = std::dynamic_pointer_cast<SetLightEvent>(event)) {
            float azi, ele;
            light.getSpherical(azi, ele);
            if (lightEvent->component == "Azimuth") {
                light.setFromSpherical(lightEvent->value - 180.0f, ele);
            } else if (lightEvent->component == "Elevation") {
                light.setFromSpherical(azi, lightEvent->value - 90.0f);
            }
            return;
        }
    }

    // Called by VulkanApp after a frame has been submitted
    void postSubmit() override;
};



int main(int argc, char** argv) {
    // Allow threads (RADV driver, validation layers, miniaudio) to use
    // real-time scheduling. Without this, glibc's thread priority protection
    // code (tpp.c) hits an assertion when a library tries to promote a thread
    // to SCHED_FIFO but RLIMIT_RTPRIO is too low.
    struct rlimit rlim;
    if (getrlimit(RLIMIT_RTPRIO, &rlim) == 0) {
        rlim.rlim_cur = rlim.rlim_max;
        setrlimit(RLIMIT_RTPRIO, &rlim);
    }
    // Remote scene endpoint: --remote=HOST:PORT (or --remote HOST:PORT),
    // --local to skip the connection attempt, env VULKAN_REMOTE likewise
    // ("off"/"0" disables). Default tries 127.0.0.1:8080 and falls back to
    // LocalScene when unreachable.
    std::string remoteEndpoint = "127.0.0.1:8080";
    bool remoteDisabled = false;
    bool serveRequested = false;
    std::string servePort;
    std::string scenePath;
    if (const char* env = std::getenv("VULKAN_REMOTE")) {
        const std::string e = env;
        if (e.empty() || e == "off" || e == "0") remoteDisabled = true;
        else remoteEndpoint = e;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--local") remoteDisabled = true;
        else if (a.rfind("--remote=", 0) == 0) remoteEndpoint = a.substr(9);
        else if (a == "--remote" && i + 1 < argc) remoteEndpoint = argv[++i];
        else if (a == "--serve") serveRequested = true;
        else if (a.rfind("--serve=", 0) == 0) {
            serveRequested = true;
            servePort = a.substr(8);
        } else if (a == "--scene" && i + 1 < argc) scenePath = argv[++i];
        else if (a.rfind("--scene=", 0) == 0) scenePath = a.substr(8);
        else if (a == "--headless") {
            setenv("VULKAN_HIDE_WINDOW", "1", 1);
            setenv("VULKAN_HIDE_UI", "1", 1);
        } else if (a == "--hide-window") {
            setenv("VULKAN_HIDE_WINDOW", "1", 1);
        } else if (a == "--hide-ui") {
            setenv("VULKAN_HIDE_UI", "1", 1);
        }
    }
    // The env plumbing already owns the behavior; the flags only set it before
    // run() reads the settings, so `bin/app --serve --headless` is a complete
    // agent host: HTTP /render + /state and the JSON WebSocket control API.
    if (serveRequested) {
        setenv("VULKAN_SERVE", "1", 1);
        if (!servePort.empty()) setenv("VULKAN_SERVE_PORT", servePort.c_str(), 1);
    }
    if (!scenePath.empty()) setenv("VULKAN_SCENE", scenePath.c_str(), 1);

    // One running instance owns the GPU, window and audio at a time. A second
    // launch blocks here until the current instance exits, then continues with
    // its own window; the kernel releases the lock on exit, even on a crash.
    app::SingleInstanceLock instanceLock;
    instanceLock.acquire();

    try {
        MyApp app;
        app.remoteEndpoint = remoteEndpoint;
        app.remoteDisabled = remoteDisabled;
        app.run();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Fatal error: " << e.what() << std::endl;
        return 1;
    }
}

// ── Octree SDF raymarch table (only terrain geometry path) ───────────────────

uint64_t MyApp::raymarchLayerSignature() const {
    if (!world) return 0;
    const Scene& scene = world->activeScene();
    // FNV-1a over the layer list shape. IDs are stable handles; the octree
    // pointer catches a layer re-created with the same id.
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t v) {
        h ^= v;
        h *= 1099511628211ull;
    };
    mix(scene.layerCount());
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        const Layer* l = scene.layerAt(i);
        if (!l) {
            mix(0xffffffffu);
            continue;
        }
        mix(static_cast<uint64_t>(static_cast<uint32_t>(l->id())));
        mix(l->enabled() ? 1u : 0u);
        mix(static_cast<uint64_t>(l->renderer()));
        mix(reinterpret_cast<uintptr_t>(l->octree()));
    }
    // Late-bound scene forest: the tree octrees are stamped by a background
    // worker, so the layer list/pointers above do not change when a unit
    // attaches. This revision bumps once when the far batch lands, giving the
    // table one rebuild after the forest is settled (the near unit's cards and
    // impostors already attached without needing the SDF table).
    if (const auto* local = dynamic_cast<const LocalScene*>(&scene)) {
        mix(local->sceneForestRevision());
    }
    return h;
}

void MyApp::markRaymarchDirtyRegion(Layer::Id layer, const glm::vec3& min,
                                    const glm::vec3& max) {
    if (layer < 0 || raymarchFullRebuild_) return; // full walk already covers it
    RaymarchDirtyRegion& region = raymarchDirtyRegion_;
    if (!region.valid) {
        region.layer = layer;
        region.min = min;
        region.max = max;
        region.valid = true;
        region.wholeLayer = false;
        return;
    }
    if (region.layer != layer) {
        // One splice can only rebuild one contiguous slice; two edited layers
        // before the same revision need the full walk.
        markRaymarchWorldDirty();
        return;
    }
    region.min = glm::min(region.min, min);
    region.max = glm::max(region.max, max);
}

void MyApp::markRaymarchDirtySphere(Layer::Id layer, const glm::vec3& center,
                                    float radius) {
    const glm::vec3 extent(glm::max(radius, 0.0f));
    markRaymarchDirtyRegion(layer, center - extent, center + extent);
}

void MyApp::markRaymarchWholeLayerDirty(Layer::Id layer) {
    if (layer < 0 || raymarchFullRebuild_) return;
    RaymarchDirtyRegion& region = raymarchDirtyRegion_;
    if (region.valid && region.layer != layer) {
        markRaymarchWorldDirty();
        return;
    }
    region.layer = layer;
    region.valid = true;
    region.wholeLayer = true;
}

void MyApp::markRaymarchWorldDirty() {
    raymarchFullRebuild_ = true;
    raymarchDirtyRegion_ = RaymarchDirtyRegion{};
    raymarchFirstBuildWait_ = 0.0f;
}

void MyApp::waitForRaymarchBuild() {
    if (raymarchBuildFuture_.valid()) {
        try {
            (void)raymarchBuildFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] build worker failed: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] build worker failed (unknown)" << std::endl;
        }
    }
    waitForRaymarchSamples();
}

void MyApp::waitForRaymarchSamples() {
    if (raymarchSamplesFuture_.valid()) {
        try {
            (void)raymarchSamplesFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] sample worker failed: " << e.what() << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] sample worker failed (unknown)" << std::endl;
        }
    }
    raymarchPendingSamples_.reset();
}

void MyApp::startRaymarchSamples(std::unique_ptr<PendingRaymarchSamples> job) {
    if (!job || !job->table) return;
    if (raymarchSamplesFuture_.valid()) {
        // Keep only the newest request; the old table's samples are stale.
        raymarchPendingSamples_ = std::move(job);
        return;
    }
    auto table = std::move(job->table);
    auto previous = std::move(job->previous);
    const RaymarchDirtyRegion dirty = job->dirty;
    const bool scoped = job->scoped;
    const uint64_t generation = job->generation;
    raymarchSamplesFuture_ = std::async(
        std::launch::async,
        [table = std::move(table), previous = std::move(previous), dirty, scoped,
         generation, vegContext = vegetationContext_.get()]() {
            RaymarchSamplesResult result;
            result.generation = generation;
            const auto sampleStart = std::chrono::steady_clock::now();
            buildVegetationSamples(*table, previous, dirty, scoped,
                                   result.buckets, result.totalSamples,
                                   result.grassPatches, result.sampledPatches,
                                   result.dirtyBuckets, result.replacedBuckets,
                                   result.reusedPrevious, vegContext);
            result.sampleMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - sampleStart).count();
            result.bucketCount = result.buckets ? result.buckets->size() : 0;
            return result;
        });
}

void MyApp::pollRaymarchSamples() {
    if (raymarchSamplesFuture_.valid() &&
        raymarchSamplesFuture_.wait_for(std::chrono::seconds(0)) ==
            std::future_status::ready) {
        RaymarchSamplesResult result;
        try {
            result = raymarchSamplesFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] sample worker failed: " << e.what()
                      << std::endl;
        } catch (...) {
            std::cerr << "[raymarch] sample worker failed (unknown)" << std::endl;
        }
        if (result.generation != 0 &&
            result.generation == raymarchTable_.version) {
            raymarchSamples_ = std::move(result.buckets);
            raymarchSampleTotal_ = result.totalSamples;
            if (result.dirtyBuckets == 0 && !result.reusedPrevious) {
                raymarchGrassPatches_ = result.grassPatches;
                raymarchSampledPatches_ = result.sampledPatches;
            }
            generateVegetationFromRaymarchTable();
            std::string sampleScope;
            if (result.reusedPrevious) {
                sampleScope = "reused previous set";
            } else if (result.dirtyBuckets > 0) {
                sampleScope = "scoped " +
                    std::to_string(result.replacedBuckets) + "/" +
                    std::to_string(result.dirtyBuckets) + " buckets replaced";
            } else {
                sampleScope = "full";
            }
            std::cout << "[raymarch] samples revision " << result.generation
                      << ": " << raymarchSampleTotal_ << " samples, sample "
                      << result.sampleMs << " ms (" << sampleScope
                      << "), buckets " << result.bucketCount << std::endl;
        }
    }
    if (!raymarchSamplesFuture_.valid() && raymarchPendingSamples_) {
        startRaymarchSamples(std::move(raymarchPendingSamples_));
    }
}

void MyApp::refreshRaymarchTable(float deltaTime) {
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return;
    OctreeRaymarchRenderer& renderer = *sceneRenderer->octreeRaymarchRenderer;

    // Consume completed stage-2 grass work before starting a new table build.
    pollRaymarchSamples();

    // Consume a completed worker build first. The table and grass samples are
    // produced off the render thread; only the swap, upload and enqueue happen
    // here. A build that finished for an older generation is discarded.
    if (raymarchBuildFuture_.valid()) {
        if (raymarchBuildFuture_.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
            return;
        }
        RaymarchBuildResult result;
        try {
            result = raymarchBuildFuture_.get();
        } catch (const std::exception& e) {
            std::cerr << "[raymarch] build worker failed: " << e.what() << std::endl;
            return;
        } catch (...) {
            std::cerr << "[raymarch] build worker failed (unknown)" << std::endl;
            return;
        }
        if (result.generation == raymarchBuildGeneration_ && !useRemote) {
            const auto publishStart = std::chrono::steady_clock::now();
            // Ping-pong: the worker's table becomes current and the old table
            // becomes the next build target, keeping its vector capacity.
            std::swap(raymarchTable_, raymarchBuildTable_);
            raymarchTable_.version = ++raymarchTableVersion_;
            // Keep the next build target at least as large as the table just
            // published. The two-table swap then reuses capacity instead of
            // regrowing 74 MB from the 32k seed on every edit.
            if (raymarchBuildTable_.nodes.capacity() <
                raymarchTable_.nodes.size()) {
                raymarchBuildTable_.nodes.reserve(raymarchTable_.nodes.size());
            }
            raymarchTableView_.reset();
            // Publish into this frame's slot now; the other slots version-check
            // on their next use (upload() is a no-op when the revision matches).
            const auto uploadStart = std::chrono::steady_clock::now();
            renderer.upload(getCurrentFrame(), raymarchTable_);
            const double uploadMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - uploadStart).count();
            const double publishMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - publishStart).count();
            // Stage 2 starts from an immutable copy, so the render thread is
            // free to publish the table and keep drawing while grass is
            // sampled. The previous published set stays live until then.
            auto job = std::make_unique<PendingRaymarchSamples>();
            job->table = result.sampleTable;
            job->previous = result.previousSamples
                                ? result.previousSamples
                                : raymarchSamples_;
            job->dirty = result.dirty;
            job->generation = raymarchTable_.version;
            job->scoped = result.scoped;
            const bool samplesPending = static_cast<bool>(job->table);
            if (samplesPending) startRaymarchSamples(std::move(job));
            std::cout << "[raymarch] published revision " << raymarchTable_.version
                      << ": " << raymarchTable_.nodes.size() << " nodes, build "
                      << result.buildMs << " ms ("
                      << (result.mode == RaymarchBuildMode::Incremental
                              ? "incremental" : "full")
                      << "), publish " << publishMs << " ms (upload "
                      << uploadMs << " ms), "
                      << (samplesPending ? "samples pending" : "no samples");
            // The 65 MB FNV scan is a gate diagnostic, not a release cost.
            if (std::getenv("VULKAN_RAYMARCH_VERIFY") != nullptr) {
                std::cout << ", table hash "
                          << octreeRaymarchTableHash(raymarchTable_);
            }
            std::cout << std::endl;
        }
    }

    // S2: the table is walked from the octree. Never read it while the content
    // worker owns the tree; contentReady gates the empty pre-content state.
    if (sceneContentLoading() || !sceneContentReady()) return;
    // Remote scenes stream chunk records and carry no local octree SDFs, so
    // there is nothing to march. There is no raster terrain fallback.
    if (!world || useRemote) return;

    const uint64_t sig = raymarchLayerSignature();
    if (!raymarchSignaturePrimed_ || sig != raymarchLayerSignature_) {
        const bool firstBuild = !raymarchSignaturePrimed_;
        raymarchLayerSignature_ = sig;
        raymarchSignaturePrimed_ = true;
        raymarchDirty_ = true;
        // The layer list changed (load/tab switch/add/remove/re-renderer):
        // the slices are no longer a common base, so force the full walk. The
        // first build after content load starts immediately; later changes
        // keep the short debounce so a rebuild burst coalesces.
        markRaymarchWorldDirty();
        raymarchDirtyTime_ = firstBuild ? 1.0f : 0.0f;
    }
    if (!raymarchDirty_) return;
    // Phase 2: avoid a terrain-only first revision that the tree publish
    // immediately invalidates. The grace is bounded so a slow or stuck tree
    // build cannot hide the terrain indefinitely.
    if (raymarchTable_.version == 0 && globalTrees_ &&
        (globalTrees_->building() ||
         (globalTrees_->complete() && !globalTrees_->published())) &&
        raymarchFirstBuildWait_ < 3.0f) {
        raymarchFirstBuildWait_ += std::max(deltaTime, 0.0f);
        return;
    }
    raymarchDirtyTime_ += std::max(deltaTime, 0.0f);
    if (raymarchDirtyTime_ < 0.4f) return;
    if (raymarchBuildFuture_.valid()) return; // one build in flight

    raymarchDirty_ = false;
    raymarchDirtyTime_ = 0.0f;
    raymarchFirstBuildWait_ = 0.0f;
    const uint64_t generation = ++raymarchBuildGeneration_;
    // The scene outlives the build: reset/tab-switch paths join the future
    // before touching the tree or destructing the scene.
    Scene& scene = world->activeScene();
    const size_t maxNodes = renderer.maxNodes();
    // Consume the recorded edit scope. The worker owns the snapshot from here;
    // edits that land while it runs accumulate in raymarchDirtyRegion_ for the
    // next revision (a different layer invalidates the region -> full build).
    const bool fullBuild = raymarchFullRebuild_;
    const RaymarchDirtyRegion dirty =
        fullBuild ? RaymarchDirtyRegion{} : raymarchDirtyRegion_;
    raymarchFullRebuild_ = false;
    raymarchDirtyRegion_ = RaymarchDirtyRegion{};
    // Immutable snapshot for the scoped vegetation merge: only the pointer is
    // copied, the bucket payloads stay shared with the published set.
    std::shared_ptr<const std::vector<VegetationBucket>> previousSamples =
        raymarchSamples_;
    raymarchBuildTable_.version = 0;
    raymarchBuildFuture_ = std::async(
        std::launch::async,
        [this, &scene, maxNodes, generation, dirty, previousSamples]() {
            RaymarchBuildResult result;
            result.generation = generation;
            const auto buildStart = std::chrono::steady_clock::now();
            LocalScene* localScene = dynamic_cast<LocalScene*>(&scene);
            if (localScene != nullptr && dirty.valid) {
                // The ping-pong build target holds the revision before the
                // last publish, not the current one. Start every incremental
                // revision from the exact published table: the dirty slice
                // rebuild then splices onto the current state, not a stale
                // base (a copy is ~65 MB, an order of magnitude below the
                // saved full walk).
                raymarchBuildTable_ = raymarchTable_;
                raymarchBuildTable_.version = 0;
                result.mode = localScene->buildRaymarchTableIncremental(
                    raymarchBuildTable_, maxNodes, dirty);
                result.ok = !raymarchBuildTable_.nodes.empty();
            } else {
                raymarchBuildTable_.version = 0;
                result.ok = scene.buildRaymarchTable(raymarchBuildTable_, maxNodes);
                result.mode = RaymarchBuildMode::Full;
            }
            result.buildMs = std::chrono::duration<double, std::milli>(
                std::chrono::steady_clock::now() - buildStart).count();
            result.dirty = dirty;
            result.scoped =
                result.mode == RaymarchBuildMode::Incremental && dirty.valid &&
                previousSamples && !previousSamples->empty();
            result.previousSamples = previousSamples;
            // Immutable stage-2 input: the render thread swaps the built table
            // into raymarchTable_ while the grass worker reads this copy.
            if (result.ok)
                result.sampleTable =
                    std::make_shared<const OctreeRaymarchTable>(raymarchBuildTable_);
            return result;
        });
}

bool MyApp::treeFamilyEnabled(treebiome::Family family) const {
    switch (family) {
        case treebiome::Family::Cork: return settings.corkTreesEnabled;
        case treebiome::Family::Eucalyptus: return settings.eucalyptusTreesEnabled;
        case treebiome::Family::Pine: return settings.pineTreesEnabled;
        default: return true;
    }
}

void MyApp::refreshTreeImpostorAssets() {
    if (!world || !sceneRenderer || !sceneRenderer->treeImpostorRenderer) return;
    Scene& scene = world->activeScene();
    std::vector<Layer::Id> live;
    live.reserve(scene.layerCount());
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        live.push_back(layer->id());
        // Render and Impostor are independent gates. A family disabled in the
        // settings draws neither representation.
        bool renderEnabled = layer->enabled();
        bool impostorEnabled = layer->impostorEnabled();
        if (isTreeLayer(layer->id())) {
            const auto family = static_cast<treebiome::Family>(
                treeFamilyOfLayer(layer->id()));
            if (!treeFamilyEnabled(family)) {
                renderEnabled = false;
                impostorEnabled = false;
            }
        }
        std::shared_ptr<const LayerImpostor> asset = layer->impostor();
        sceneRenderer->treeImpostorRenderer->setLayerImpostor(
            this, layer->id(), std::move(asset), impostorEnabled, renderEnabled);
    }
    sceneRenderer->treeImpostorRenderer->retainLayers(this, live);
}

void MyApp::updateTreeRealLayer() {
    // The real octree is populated once at content build time and never
    // changes; the impostor only replaces its far view. Switching between the
    // two therefore costs NOTHING here: the layer's SDF stays resident in the
    // raymarch table (LocalScene::buildRaymarchTable keeps impostor layers)
    // and this function only recomputes one visibility bit per frame. Do not
    // toggle Layer::enabled() or dirty the table: that rebuilt the whole scene
    // table and regenerated 550k grass samples on every hand-off (seconds).
    if (!sceneRenderer || !sceneRenderer->octreeRaymarchRenderer) return;
    OctreeRaymarchRenderer& raymarch = *sceneRenderer->octreeRaymarchRenderer;

    // Always recompute from scratch: root indices are only stable within one
    // table revision, so a stale bit could hide an unrelated layer.
    uint32_t hiddenMask = 0;
    std::unordered_set<Layer::Id> hiddenRealLayers;
    if (world && !useRemote && !sceneContentLoading() && sceneContentReady()) {
        // Cheap idempotent sync: picks up the Layers widget's impostor gate and
        // any asset replaced by a content rebuild.
        refreshTreeImpostorAssets();

        Scene& scene = world->activeScene();
        const glm::vec3 cameraPos = camera.getPosition();
        std::vector<Layer::Id> live;
        live.reserve(scene.layerCount());
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* layer = scene.layerAt(i);
            if (!layer) continue;
            std::shared_ptr<const LayerImpostor> asset = layer->impostor();
            if (!asset || asset->instances.empty()) continue;
            live.push_back(layer->id());
            const float handoff = std::max(
                0.0f, asset->impostorDistance > 0.0f
                          ? asset->impostorDistance
                          : settings.impostorDistance);

            // Render and Impostor are independent gates:
            //   Render on,  Impostor off -> real geometry at every distance
            //   Render off, Impostor on  -> billboard at every distance
            //   Render on,  Impostor on  -> automatic near/far hand-off
            //   both off                 -> neither representation
            // A family disabled in the settings draws neither. Hide the real
            // raymarch root here and let refreshTreeImpostorAssets() disable
            // the billboards for the no-render cases.
            const bool familyEnabled =
                !isTreeLayer(layer->id()) ||
                treeFamilyEnabled(static_cast<treebiome::Family>(
                    treeFamilyOfLayer(layer->id())));
            const bool renderEnabled = layer->enabled() && familyEnabled;
            const bool impostorEnabled = layer->impostorEnabled() && familyEnabled;

            auto hideRealRoot = [&]() {
                hiddenRealLayers.insert(layer->id());
                for (size_t r = 0; r < raymarchTable_.layerRoots.size() &&
                                   r < 32u; ++r) {
                    if (raymarchTable_.layerRoots[r].layerId == layer->id()) {
                        hiddenMask |= 1u << r;
                        break;
                    }
                }
            };

            if (!renderEnabled) {
                // Render off: no real SDF at any distance. With Impostor on the
                // billboard is the full representation; with both off nothing
                // is drawn.
                bool& realVisible = impostorRealVisible_[layer->id()];
                realVisible = false;
                hideRealRoot();
                continue;
            }
            if (!impostorEnabled) {
                // Render on, Impostor off: the real SDF owns every distance.
                impostorRealVisible_[layer->id()] = true;
                continue;
            }

            // Grove bounds: one layer can contain several distant groves, so a
            // single layer-wide sphere is too coarse. The nearest instance is
            // the conservative grove distance; if it is farther than the
            // hand-off radius the whole root is outside the view's real
            // geometry and can be dropped from this frame's root count.
            float groveDistance = std::numeric_limits<float>::infinity();
            for (const LayerImpostorInstance& inst : asset->instances) {
                groveDistance = std::min(groveDistance,
                                         glm::distance(cameraPos, inst.position));
            }
            if (!std::isfinite(groveDistance)) continue;

            // Both gates on: hysteresis state is per layer. Real geometry owns
            // everything within the impostor distance; the billboards own the
            // rest. The reveal threshold sits just OUTSIDE the billboard cull
            // distance (1.10x > 1.0x) so an approaching camera never sees a gap
            // where the billboard is already culled but the SDF is still hidden.
            bool& realVisible = impostorRealVisible_[layer->id()];
            if (handoff <= 0.0f) {
                realVisible = true;
            } else if (!realVisible && groveDistance < handoff * 1.10f) {
                realVisible = true;
                std::cout << "[MyApp] real geometry shown (layer " << layer->id()
                          << " '" << layer->name() << "', grove distance "
                          << groveDistance << " m)\n";
            } else if (realVisible && groveDistance > handoff * 1.30f) {
                realVisible = false;
                std::cout << "[MyApp] real geometry hidden (layer " << layer->id()
                          << " '" << layer->name() << "', grove distance "
                          << groveDistance << " m)\n";
            }
            if (realVisible) continue;
            hideRealRoot();
        }
        // Drop hysteresis state for layers that no longer carry an impostor.
        for (auto it = impostorRealVisible_.begin();
             it != impostorRealVisible_.end();) {
            if (std::find(live.begin(), live.end(), it->first) == live.end())
                it = impostorRealVisible_.erase(it);
            else
                ++it;
        }
    }
    raymarch.setHiddenRootMask(hiddenMask);
    // Scene-forest roots are appended after terrain/water/landmarks. If the
    // whole tail is hidden, shrink the root count so the shader loops do not
    // visit those entries at all. Non-trailing hidden roots stay in the loop
    // and are skipped by hiddenRootMask.
    uint32_t visibleRootCount = std::min<uint32_t>(
        static_cast<uint32_t>(raymarchTable_.layerRoots.size()), 32u);
    while (visibleRootCount > 0 &&
           (hiddenMask & (1u << (visibleRootCount - 1u)))) {
        --visibleRootCount;
    }
    raymarch.setVisibleRootCount(visibleRootCount);

    // The same trailing-tier rule applies to the leaf cards: when the real
    // forest roots are hidden, their card tail is hidden with them. The
    // impostor billboards own the distance. Card ranges follow scene layer
    // order, so only a contiguous hidden tail can be trimmed.
    if (sceneRenderer->foliageRenderer) {
        uint32_t visibleCards =
            sceneRenderer->foliageRenderer->instanceCount();
        for (auto it = foliageLayerRanges_.rbegin();
             it != foliageLayerRanges_.rend(); ++it) {
            if (hiddenRealLayers.count(it->layer) == 0) break;
            visibleCards = it->count > visibleCards
                               ? 0u : visibleCards - it->count;
        }
        sceneRenderer->foliageRenderer->setVisibleInstanceCount(visibleCards);
    }
}

void MyApp::refreshTreeFoliageAssets() {
    if (!world || !sceneRenderer || !sceneRenderer->foliageRenderer) return;

    Scene& scene = world->activeScene();
    uint64_t signature = 1469598103934665603ull;
    auto mix = [&signature](uint64_t value) {
        signature ^= value;
        signature *= 1099511628211ull;
    };
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) {
            mix(0xffffffffu);
            continue;
        }
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        mix(static_cast<uint64_t>(layer->id()));
        mix(asset ? asset->revision : 0u);
        mix(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(asset.get())));
    }
    // The builder snapshot hash closes the load-time race the dirty flag alone
    // cannot see: the loader stamps its own FoliageSettings copy, and an edit
    // that lands while content is loading leaves every worker vector stale.
    const uint64_t currentSettingsHash = foliage::hashSettings(settings.foliage);
    mix(currentSettingsHash);
    if (signature == foliageAssetSignature_ && !foliageSettingsDirty_) return;
    foliageAssetSignature_ = signature;
    const bool settingsDirty = foliageSettingsDirty_;
    foliageSettingsDirty_ = false;

    foliageLayerRanges_.clear();
    std::vector<foliage::FoliageInstance> instances;
    size_t treeLayers = 0;
    size_t reusedLayers = 0;
    size_t rebuiltLayers = 0;

    // Reserve from the reusable vectors plus a builder estimate for the layers
    // that must be regenerated (dirty settings or transform-only assets).
    const size_t cardsPerCluster = static_cast<size_t>(
        std::clamp(settings.foliage.cardsPerCluster, 0, 32));
    size_t cardEstimate = 0;
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        if (!asset || !asset->tree || asset->transforms.empty()) continue;
        const bool canReuse = !settingsDirty && !asset->instances.empty() &&
                              asset->settingsHash == currentSettingsHash;
        if (canReuse) {
            cardEstimate += asset->instances.size();
        } else {
            cardEstimate += asset->transforms.size() *
                            asset->tree->generator.foliage.size() *
                            cardsPerCluster;
        }
    }
    instances.reserve(cardEstimate);

    const auto cardBuildStart = std::chrono::steady_clock::now();
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        Layer* layer = scene.layerAt(i);
        if (!layer) continue;
        const std::shared_ptr<const LayerFoliage> asset = layer->foliage();
        if (!asset || !asset->tree || asset->transforms.empty()) continue;
        ++treeLayers;
        // TestSceneLoader supplies transforms without cards; that layer takes
        // the rebuild path even when the settings are clean. The loader hash
        // must also match the live builder settings.
        const bool canReuse = !settingsDirty && !asset->instances.empty() &&
                              asset->settingsHash == currentSettingsHash;
        const size_t rangeStart = instances.size();
        if (canReuse) {
            instances.insert(instances.end(), asset->instances.begin(),
                             asset->instances.end());
            ++reusedLayers;
        } else {
            ++rebuiltLayers;
            for (size_t t = 0; t < asset->transforms.size(); ++t) {
                foliage::FoliageSystem::appendTree(
                    instances, *asset->tree, asset->transforms[t],
                    asset->family, settings.foliage,
                    asset->seedBase + static_cast<uint32_t>(t), -1,
                    glm::vec3(1.0f));
            }
        }
        const size_t layerCards = instances.size() - rangeStart;
        if (layerCards > 0) {
            foliageLayerRanges_.push_back(
                {layer->id(), static_cast<uint32_t>(layerCards)});
        }
    }

    const double cardBuildMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - cardBuildStart).count();

    // The previous instance buffer may still be referenced by the frame in
    // flight; drain the frame slots before replacing it.
    const auto drainStart = std::chrono::steady_clock::now();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    const double drainMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - drainStart).count();
    const auto uploadStart = std::chrono::steady_clock::now();
    if (!sceneRenderer->foliageRenderer->setInstances(this, instances)) {
        std::cerr << "[foliage] instance upload failed" << std::endl;
        return;
    }
    const double uploadMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - uploadStart).count();
    if (!instances.empty()) {
        std::cout << "[foliage] tree cards: " << instances.size()
                  << " instances across " << treeLayers << " tree layer(s) ("
                  << reusedLayers << " reused, " << rebuiltLayers
                  << " rebuilt), build " << cardBuildMs << " ms, drain "
                  << drainMs << " ms, upload " << uploadMs << " ms"
                  << std::endl;
    }
}

bool MyApp::buildVegetationSamples(
        const OctreeRaymarchTable& table,
        const std::shared_ptr<const std::vector<VegetationBucket>>& previous,
        const RaymarchDirtyRegion& dirty, bool scoped,
        std::shared_ptr<const std::vector<VegetationBucket>>& bucketsOut,
        size_t& totalSamples, size_t& grassPatches, size_t& sampledPatches,
        size_t& dirtyBuckets, size_t& replacedBuckets, bool& reusedPrevious,
        const MaterialVegetationContext* vegetation) {
    (void)dirty;
    totalSamples = 0;
    grassPatches = 0;
    sampledPatches = 0;
    dirtyBuckets = 0;
    replacedBuckets = 0;
    reusedPrevious = false;

    constexpr float kBucketSize = 512.0f;
    constexpr size_t kMaxSamples = 4'000'000;
    // Same placement rule as grass::kDensity (area-weighted slots), scaled up
    // for a denser field: the original 1-per-100-area-unit rate.
    constexpr float kDensity = 0.04f;
    constexpr uint32_t kMaxPerPatch = 2048;
    const auto grassMask = sceneGrassBrushMask();

    using ChunkCoord = std::array<int32_t, 3>;
    struct ChunkCoordHash {
        size_t operator()(const ChunkCoord& c) const noexcept {
            // FNV-1a over the three coordinates; the bucket map itself stays
            // an unordered map, the published vector is sorted by nid.
            uint64_t h = 1469598103934665603ull;
            for (int32_t v : c) {
                h ^= static_cast<uint32_t>(v);
                h *= 1099511628211ull;
            }
            return static_cast<size_t>(h);
        }
    };
    struct ScratchBucket {
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<int> brushes;
    };
    using ScratchMap = std::unordered_map<ChunkCoord, ScratchBucket, ChunkCoordHash>;

    auto chunkOf = [](const glm::vec3& p) -> ChunkCoord {
        return ChunkCoord{
            static_cast<int32_t>(std::floor(p.x / kBucketSize)),
            static_cast<int32_t>(std::floor(p.y / kBucketSize)),
            static_cast<int32_t>(std::floor(p.z / kBucketSize))};
    };
    auto nidOf = [](const ChunkCoord& c) -> uint64_t {
        // Preserved from the original spatial hash so existing renderer chunk
        // ids (and their per-chunk seeds) do not change.
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(c[0])) * 73856093ull) ^
            (static_cast<uint64_t>(static_cast<uint32_t>(c[1])) * 19349663ull) ^
            (static_cast<uint64_t>(static_cast<uint32_t>(c[2])) * 83492791ull);
        return key != 0 ? key : 1ull;
    };
    auto cubeOfBucket = [](const ChunkCoord& c, glm::vec3& mn, glm::vec3& mx) {
        mn = glm::vec3(c[0], c[1], c[2]) * kBucketSize;
        mx = mn + glm::vec3(kBucketSize);
    };

    auto makePublished = [&](ScratchMap& buckets) {
        auto out = std::make_shared<std::vector<VegetationBucket>>();
        out->reserve(buckets.size());
        for (auto& kv : buckets) {
            if (kv.second.positions.empty()) continue;
            VegetationBucket bucket;
            bucket.chunk = kv.first;
            bucket.nid = nidOf(kv.first);
            auto payload = std::make_shared<VegetationBucketData>();
            payload->positions = std::move(kv.second.positions);
            payload->normals = std::move(kv.second.normals);
            payload->brushes = std::move(kv.second.brushes);
            bucket.data = std::move(payload);
            out->push_back(std::move(bucket));
        }
        std::sort(out->begin(), out->end(),
                  [](const VegetationBucket& a, const VegetationBucket& b) {
                      return a.nid < b.nid;
                  });
        return out;
    };

    if (table.nodes.empty() || table.layerRoots.empty()) {
        bucketsOut = std::make_shared<const std::vector<VegetationBucket>>();
        return true;
    }

    // Emits every grass sample of one stored node. The callback receives the
    // sample's 512 m bucket coordinate and returns whether it was stored; the
    // global cap only advances for accepted samples, mirroring the original
    // per-layer/per-node walk order for a full rebuild.
    auto emitNode = [&](const OctreeRaymarchNode& rec, uint32_t nodeIndex,
                        size_t& total, size_t limit, size_t& patches,
                        size_t& sampled, bool& hitLimit, auto&& accept) {
        const uint32_t childMask = static_cast<uint32_t>(rec.hsv1.w + 0.5f);
        const bool leaf = (rec.meta.w & OctreeRaymarchTable::FLAG_LEAF) != 0;
        // Interior nodes are covered by their stored surface children.
        if (!leaf && childMask != 0) return;

        const float size = rec.cubeMinSize.w;
        if (!(size > 0.0f)) return;
        const BoundingCube cube(glm::vec3(rec.cubeMinSize), size);

        float sdf[8];
        for (int c = 0; c < 4; ++c) { sdf[c] = rec.sdf0[c]; sdf[c + 4] = rec.sdf1[c]; }
        if (SDF::eval(sdf) != SpaceType::Surface) return;

        const glm::vec3 p = SDF::getPosition(sdf, cube);
        glm::vec3 n = SDF::getNormalFromPosition(sdf, cube, p);
        const float n2 = glm::dot(n, n);
        if (!(n2 > 1e-8f)) return;
        n *= 1.0f / std::sqrt(n2);

        const int material = landbrush::resolveVertexMaterial(rec.meta.z, p, n);
        // Original creation rule: only blade-bearing grass-biome materials
        // seed tufts (sceneGrassBrushMask). Rock/snow/painted surfaces stay
        // bare instead of being covered uniformly.
        if (!grass::isGrassMaterial(grassMask, material)) return;
        if (n.y < 0.35f) return; // cliffs stay bare

        // Material-driven density: the same two-level blend the terrain
        // shader renders decides how much grass this patch can carry. A
        // grass->rock transition therefore thins out instead of ending at a
        // hard material boundary. Evaluated once per node, not per blade.
        float vegetationFactor = 1.0f;
        if (vegetation != nullptr && material >= 0) {
            vegetationFactor = vegetation->sampleAt(
                static_cast<uint32_t>(material), p, n).density.x;
        }
        if (vegetationFactor <= 0.001f) return;
        ++patches;

        // One sample per ~kDensity of the patch footprint, capped so a
        // coarse flat leaf cannot monopolise the instance budget.
        const float area = size * size * glm::clamp(n.y, 0.0f, 1.0f);
        uint32_t count = static_cast<uint32_t>(std::lround(
            static_cast<double>(area) * kDensity * vegetationFactor));
        count = std::clamp(count, 1u, kMaxPerPatch);
        ++sampled;

        const glm::vec3 cellMin(cube.getMin());
        const float cellMaxY = cube.getMax().y;
        const auto sdfAt = [&](float x, float y, float z) {
            return SDF::interpolate(sdf, glm::vec3(x, y, z), cube);
        };

        uint32_t rng = static_cast<uint32_t>(nodeIndex * 2654435761u) ^ 0x9e3779b9u;
        for (uint32_t k = 0; k < count; ++k) {
            if (total >= limit) { hitLimit = true; return; }
            const float fx = grass::randFloat(rng);
            const float fz = grass::randFloat(rng);
            const float x = cellMin.x + fx * size;
            const float z = cellMin.z + fz * size;

            // Vertical crossing inside this surface cell: bisect the
            // trilinear field so blades sit on the real SDF surface
            // instead of the patch-centre plane.
            float lo = cellMin.y, hi = cellMaxY;
            float flo = sdfAt(x, lo, z);
            float fhi = sdfAt(x, hi, z);

            if (flo * fhi > 0.0f) continue; // no surface in this column

            for (int it = 0; it < 12; ++it) {
                const float mid = 0.5f * (lo + hi);
                const float fm = sdfAt(x, mid, z);
                if (flo * fm <= 0.0f) { hi = mid; fhi = fm; }
                else { lo = mid; flo = fm; }
            }
            const float y = 0.5f * (lo + hi);

            if (accept(chunkOf(glm::vec3(x, y, z)), glm::vec3(x, y, z), n, material)) {
                ++total;
            }
        }
    };

    // ── Scope ───────────────────────────────────────────────────────────
    // Dirty buckets = buckets intersecting the recorded brush region plus the
    // cubes of every sample-seeding node in the edited layer that the brush
    // touched. Interior nodes are skipped by the placement walk, so their
    // (possibly coarse) cubes must not widen the scope; the brush AABB covers
    // nodes that were removed and therefore no longer appear in the table.
    std::unordered_set<ChunkCoord, ChunkCoordHash> dirtyCoords;
    bool reusePrevious = false;
    if (scoped && previous) {
        // A tree or water layer never seeds blades (both root slices are
        // skipped by the placement walk), so an edit confined to it cannot
        // change the published sample set.
        bool dirtyLayerFeedsGrass = false;
        for (const OctreeRaymarchRoot& root : table.layerRoots) {
            if (root.layerId == dirty.layer && root.kind == 0 &&
                !isTreeLayer(root.layerId)) {
                dirtyLayerFeedsGrass = true;
                break;
            }
        }
        if (!dirtyLayerFeedsGrass) {
            reusePrevious = true;
        } else {
            glm::vec3 scopeMin(0.0f);
            glm::vec3 scopeMax(0.0f);
            bool haveScope = false;
            auto addScopeCube = [&](const glm::vec3& mn, const glm::vec3& mx) {
                if (!haveScope) {
                    scopeMin = mn;
                    scopeMax = mx;
                    haveScope = true;
                } else {
                    scopeMin = glm::min(scopeMin, mn);
                    scopeMax = glm::max(scopeMax, mx);
                }
            };
            if (!dirty.wholeLayer) {
                addScopeCube(dirty.min, dirty.max);
            }
            const OctreeRaymarchRoot* dirtyRoot = nullptr;
            size_t dirtyRootIndex = 0;
            for (size_t r = 0; r < table.layerRoots.size(); ++r) {
                if (table.layerRoots[r].layerId == dirty.layer) {
                    dirtyRoot = &table.layerRoots[r];
                    dirtyRootIndex = r;
                    break;
                }
            }
            if (dirtyRoot != nullptr) {
                if (dirty.wholeLayer) {
                    addScopeCube(glm::vec3(dirtyRoot->surfaceMin),
                                 glm::vec3(dirtyRoot->surfaceMax));
                } else {
                    const uint32_t begin = dirtyRoot->nodeIndex;
                    const uint32_t end = (dirtyRootIndex + 1 < table.layerRoots.size())
                        ? table.layerRoots[dirtyRootIndex + 1].nodeIndex
                        : static_cast<uint32_t>(table.nodes.size());
                    for (uint32_t i = begin + 1; i < end; ++i) {
                        const OctreeRaymarchNode& rec = table.nodes[i];
                        const uint32_t childMask =
                            static_cast<uint32_t>(rec.hsv1.w + 0.5f);
                        const bool leaf =
                            (rec.meta.w & OctreeRaymarchTable::FLAG_LEAF) != 0;
                        if (!leaf && childMask != 0) continue;
                        const float size = rec.cubeMinSize.w;
                        if (!(size > 0.0f)) continue;
                        const glm::vec3 mn(rec.cubeMinSize);
                        const glm::vec3 mx = mn + glm::vec3(size);
                        if (mx.x < dirty.min.x || mn.x > dirty.max.x ||
                            mx.y < dirty.min.y || mn.y > dirty.max.y ||
                            mx.z < dirty.min.z || mn.z > dirty.max.z) {
                            continue;
                        }
                        addScopeCube(mn, mx);
                    }
                }
            }
            if (haveScope) {
                const int32_t cx0 = static_cast<int32_t>(std::floor(scopeMin.x / kBucketSize));
                const int32_t cy0 = static_cast<int32_t>(std::floor(scopeMin.y / kBucketSize));
                const int32_t cz0 = static_cast<int32_t>(std::floor(scopeMin.z / kBucketSize));
                const int32_t cx1 = static_cast<int32_t>(std::floor(scopeMax.x / kBucketSize));
                const int32_t cy1 = static_cast<int32_t>(std::floor(scopeMax.y / kBucketSize));
                const int32_t cz1 = static_cast<int32_t>(std::floor(scopeMax.z / kBucketSize));
                const int64_t nx = static_cast<int64_t>(cx1) - cx0 + 1;
                const int64_t ny = static_cast<int64_t>(cy1) - cy0 + 1;
                const int64_t nz = static_cast<int64_t>(cz1) - cz0 + 1;
                const int64_t volume = nx * ny * nz;
                // A scope covering more buckets than the published set means
                // a full rebuild is cheaper (and avoids a pathological loop).
                if (volume > 0 &&
                    volume <= static_cast<int64_t>(previous->size()) + 64) {
                    for (int32_t z = cz0; z <= cz1; ++z)
                        for (int32_t y = cy0; y <= cy1; ++y)
                            for (int32_t x = cx0; x <= cx1; ++x)
                                dirtyCoords.insert(ChunkCoord{x, y, z});
                }
            }
        }
    }

    if (reusePrevious) {
        // No stored node changed its sampling fields (e.g. a paint stroke that
        // resolved to the same material everywhere): the published set is
        // already exact.
        size_t kept = 0;
        for (const VegetationBucket& bucket : *previous) {
            kept += bucket.data ? bucket.data->positions.size() : 0;
        }
        bucketsOut = previous;
        totalSamples = kept;
        reusedPrevious = true;
        return true;
    }

    const bool canScope = scoped && previous && !dirtyCoords.empty();
    if (!canScope) {
        // ── Full placement ─────────────────────────────────────────────
        ScratchMap buckets;
        buckets.reserve(1024);
        size_t patches = 0;
        size_t sampled = 0;
        size_t total = 0;
        bool hitLimit = false;
        const size_t limit = kMaxSamples;
        for (size_t r = 0; r < table.layerRoots.size(); ++r) {
            const OctreeRaymarchRoot& root = table.layerRoots[r];
            if (root.kind != 0) continue; // 0 = Solid
            if (isTreeLayer(root.layerId)) continue;
            const uint32_t begin = root.nodeIndex;
            const uint32_t end = (r + 1 < table.layerRoots.size())
                ? table.layerRoots[r + 1].nodeIndex
                : static_cast<uint32_t>(table.nodes.size());
            for (uint32_t i = begin; i < end; ++i) {
                if (i == root.nodeIndex) continue; // whole-domain root cube
                emitNode(table.nodes[i], i, total, limit, patches, sampled,
                         hitLimit,
                         [&](const ChunkCoord& c, const glm::vec3& p,
                             const glm::vec3& n, int material) {
                             ScratchBucket& bucket = buckets[c];
                             bucket.positions.push_back(p);
                             bucket.normals.push_back(n);
                             bucket.brushes.push_back(material);
                             return true;
                         });
            }
        }
        auto published = makePublished(buckets);
        totalSamples = total;
        grassPatches = patches;
        sampledPatches = sampled;
        bucketsOut = std::move(published);
        return true;
    }

    // ── Scoped merge ──────────────────────────────────────────────────────
    // Re-place every node (from every grass layer) whose cube intersects the
    // dirty bucket union. Samples that land outside the dirty set belong to
    // kept buckets and are dropped here; samples inside replace the old
    // bucket wholesale, so the result is identical to a full rebuild of the
    // same table for every bucket in the scope.
    glm::vec3 resampleMin(0.0f);
    glm::vec3 resampleMax(0.0f);
    bool haveResample = false;
    for (const ChunkCoord& c : dirtyCoords) {
        glm::vec3 mn, mx;
        cubeOfBucket(c, mn, mx);
        if (!haveResample) {
            resampleMin = mn;
            resampleMax = mx;
            haveResample = true;
        } else {
            resampleMin = glm::min(resampleMin, mn);
            resampleMax = glm::max(resampleMax, mx);
        }
    }
    dirtyBuckets = dirtyCoords.size();

    size_t keptSamples = 0;
    for (const VegetationBucket& bucket : *previous) {
        if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
        keptSamples += bucket.data ? bucket.data->positions.size() : 0;
    }
    if (keptSamples >= kMaxSamples) {
        // The global cap was already reached; reproducing the full walk's
        // clipping is not possible from a bucket merge.
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation);
        bucketsOut = std::move(full);
        totalSamples = ft;
        grassPatches = fg;
        sampledPatches = fs;
        dirtyBuckets = 0;
        return true;
    }

    ScratchMap newBuckets;
    size_t newPatches = 0;
    size_t newSampled = 0;
    size_t newTotal = 0;
    bool hitLimit = false;
    const size_t limit = kMaxSamples - keptSamples;
    for (size_t r = 0; r < table.layerRoots.size(); ++r) {
        const OctreeRaymarchRoot& root = table.layerRoots[r];
        if (root.kind != 0) continue; // 0 = Solid
        if (isTreeLayer(root.layerId)) continue;
        const uint32_t begin = root.nodeIndex;
        const uint32_t end = (r + 1 < table.layerRoots.size())
            ? table.layerRoots[r + 1].nodeIndex
            : static_cast<uint32_t>(table.nodes.size());
        for (uint32_t i = begin; i < end; ++i) {
            if (i == root.nodeIndex) continue;
            const OctreeRaymarchNode& rec = table.nodes[i];
            const float size = rec.cubeMinSize.w;
            if (!(size > 0.0f)) continue;
            const glm::vec3 mn(rec.cubeMinSize);
            const glm::vec3 mx = mn + glm::vec3(size);
            if (!haveResample ||
                mx.x < resampleMin.x || mn.x > resampleMax.x ||
                mx.y < resampleMin.y || mn.y > resampleMax.y ||
                mx.z < resampleMin.z || mn.z > resampleMax.z) {
                continue;
            }
            emitNode(rec, i, newTotal, limit, newPatches, newSampled, hitLimit,
                     [&](const ChunkCoord& c, const glm::vec3& p,
                         const glm::vec3& n, int material) {
                         if (dirtyCoords.find(c) == dirtyCoords.end()) return false;
                         ScratchBucket& bucket = newBuckets[c];
                         bucket.positions.push_back(p);
                         bucket.normals.push_back(n);
                         bucket.brushes.push_back(material);
                         return true;
                     });
        }
    }
    if (hitLimit) {
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation);
        bucketsOut = std::move(full);
        totalSamples = ft;
        grassPatches = fg;
        sampledPatches = fs;
        dirtyBuckets = 0;
        return true;
    }

    auto merged = std::make_shared<std::vector<VegetationBucket>>();
    merged->reserve(previous->size() + newBuckets.size());
    for (const VegetationBucket& bucket : *previous) {
        if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
        merged->push_back(bucket);
    }
    for (auto& kv : newBuckets) {
        if (kv.second.positions.empty()) continue;
        VegetationBucket bucket;
        bucket.chunk = kv.first;
        bucket.nid = nidOf(kv.first);
        auto payload = std::make_shared<VegetationBucketData>();
        payload->positions = std::move(kv.second.positions);
        payload->normals = std::move(kv.second.normals);
        payload->brushes = std::move(kv.second.brushes);
        bucket.data = std::move(payload);
        merged->push_back(std::move(bucket));
        ++replacedBuckets;
    }
    std::sort(merged->begin(), merged->end(),
              [](const VegetationBucket& a, const VegetationBucket& b) {
                  return a.nid < b.nid;
              });
    totalSamples = keptSamples + newTotal;
    // Patch counters are not part of the vertex contract; carry the previous
    // totals so the diagnostic line stays meaningful without a global walk.
    grassPatches = 0;
    sampledPatches = 0;
    bucketsOut = std::move(merged);

    // Correctness harness (off by default; costs one full sampling pass):
    // the scoped replacement must reproduce the full placement for every
    // bucket in the dirty set, and leave every other bucket pointing at the
    // previous immutable payload. A full-vs-scoped comparison over ALL buckets
    // is not meaningful after a structural edit: absolute node indices shift,
    // so the index-seeded RNG intentionally keeps the unchanged buckets
    // instead of reshuffling the whole world.
    if (std::getenv("VULKAN_VEG_SCOPE_VERIFY") != nullptr) {
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation);
        auto indexByChunk = [](const std::shared_ptr<const std::vector<VegetationBucket>>& set) {
            std::unordered_map<ChunkCoord, const VegetationBucket*, ChunkCoordHash> map;
            if (set) {
                map.reserve(set->size() * 2 + 1);
                for (const VegetationBucket& bucket : *set) map.emplace(bucket.chunk, &bucket);
            }
            return map;
        };
        const auto previousMap = indexByChunk(previous);
        const auto scopedMap = indexByChunk(bucketsOut);
        const auto fullMap = indexByChunk(full);
        auto samePayload = [](const VegetationBucket* a, const VegetationBucket* b) {
            if (a == nullptr || b == nullptr) return a == b;
            if (!a->data || !b->data) return a->data == b->data;
            if (a->data->positions.size() != b->data->positions.size()) return false;
            if (a->data->positions.empty()) return true;
            return std::memcmp(a->data->positions.data(), b->data->positions.data(),
                               a->data->positions.size() * sizeof(glm::vec3)) == 0 &&
                   std::memcmp(a->data->normals.data(), b->data->normals.data(),
                               a->data->normals.size() * sizeof(glm::vec3)) == 0 &&
                   std::memcmp(a->data->brushes.data(), b->data->brushes.data(),
                               a->data->brushes.size() * sizeof(int)) == 0;
        };
        bool same = true;
        size_t comparedBuckets = 0;
        for (const VegetationBucket& bucket : *bucketsOut) {
            if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
            const auto it = previousMap.find(bucket.chunk);
            if (it == previousMap.end() || it->second->data != bucket.data) {
                same = false;
                break;
            }
        }
        for (const ChunkCoord& coord : dirtyCoords) {
            const auto s = scopedMap.find(coord);
            const auto f = fullMap.find(coord);
            const VegetationBucket* sp = s == scopedMap.end() ? nullptr : s->second;
            const VegetationBucket* fp = f == fullMap.end() ? nullptr : f->second;
            ++comparedBuckets;
            if (!samePayload(sp, fp)) {
                same = false;
                break;
            }
        }
        if (same) {
            std::cout << "[veg] scoped placement VERIFY MATCH (" << totalSamples
                      << " samples, " << comparedBuckets << " dirty bucket(s))"
                      << std::endl;
        } else {
            std::cerr << "[veg] scoped placement VERIFY FAILED (scoped "
                      << (bucketsOut ? bucketsOut->size() : 0) << " vs full "
                      << (full ? full->size() : 0)
                      << "); publishing the full placement" << std::endl;
            bucketsOut = std::move(full);
            totalSamples = ft;
            grassPatches = fg;
            sampledPatches = fs;
            dirtyBuckets = 0;
        }
    }
    return true;
}

void MyApp::generateVegetationFromRaymarchTable() {
    if (!sceneRenderer || !sceneRenderer->vegetationRenderer) return;
    VegetationRenderer* veg = sceneRenderer->vegetationRenderer.get();
    if (!veg) return;

    if (raymarchTable_.nodes.empty() || raymarchTable_.layerRoots.empty()) {
        veg->clearAllInstances();
        raymarchSamples_.reset();
        raymarchSampleTotal_ = raymarchGrassPatches_ = raymarchSampledPatches_ = 0;
        return;
    }

    // Replace the previous set (layer edits rebuild the table). The sampling
    // itself ran on the worker; this loop only hands the ready buckets to the
    // vegetation renderer, which queues them for the render thread. Kept for
    // both full and scoped builds: the 74 ms publish was dominated by the
    // table upload, and the per-bucket payloads are immutable shared blocks.
    veg->clearAllInstances();
    const size_t bucketCount = raymarchSamples_ ? raymarchSamples_->size() : 0;
    size_t queued = 0;
    if (raymarchSamples_) {
        for (const VegetationBucket& bucket : *raymarchSamples_) {
            if (!bucket.data || bucket.data->positions.empty()) continue;
            veg->generateForSamples(this, bucket.nid, bucket.data->positions,
                                    bucket.data->normals, bucket.data->brushes);
            ++queued;
        }
    }

    std::cout << "[veg] raymarch placement: samples=" << raymarchSampleTotal_
              << " chunks=" << queued << "/" << bucketCount
              << " grassPatches=" << raymarchGrassPatches_
              << " sampledPatches=" << raymarchSampledPatches_
              << " queued=" << veg->pendingChunkCount() << std::endl;
}

// Perf report 23 C1: rebuild the five material arrays at a new resolution.
// Called from preRenderPass when Settings::textureArraySize changes, so the
// frame is not yet recorded and the device can be idled for the rebuild.
void MyApp::recreateTextureArrays(uint32_t size) {
    if (textureArrayManager.layerAmount == 0) return;
    if (textureArrayManager.width == size) return;
    const uint32_t layers = textureArrayManager.layerAmount;
    const uint32_t oldSize = textureArrayManager.width;
    std::cout << "[MyApp] texture arrays: " << oldSize << "^2 -> " << size
              << "^2 x " << layers << " layers (perf report 23 C1)\n";

    // Major resource rebuild: the five arrays are sampled by the solid pass
    // (graphics queue), the brush/vegetation passes and the composite, and
    // written by the mixer. This is the AGENTS.md "major resource rebuild"
    // case where a device idle is allowed; it also makes the deferred
    // destroys below provably runnable through processPendingCommandBuffers().
    vkDeviceWaitIdle(getDevice());
    processPendingCommandBuffers();

    // Swap the images underneath the manager (deferred-frees the old ones,
    // creates the new, bumps version, notifies the allocation listeners once
    // with the new views), then re-upload the same triples.
    textureArrayManager.recreate(this, layers, size, size);
    std::vector<TextureTriple> textureTripleViews;
    textureTripleViews.reserve(textureTriples_.size());
    for (const SceneTextureTriple& t : textureTriples_) {
        textureTripleViews.push_back({t.albedo.c_str(), t.normal.c_str(), t.height.c_str(),
                                      t.rough.c_str(), t.ao.c_str()});
    }
    loadedTextureLayers = textureArrayManager.loadTriples(this, textureTripleViews);
    if (loadedTextureLayers != textureTriples_.size()) {
        std::cerr << "[MyApp] texture-array rebuild loaded " << loadedTextureLayers
                  << " of " << textureTriples_.size() << " triples (capacity "
                  << textureArrayManager.layerAmount << " layers)\n";
    }

    // Refresh the generated layers. The mixer rebuilds its compute-view
    // bindings per generation (perf report 23 C2), so the re-created arrays
    // need no explicit rebind here.
    if (textureMixer) {
        // Mixer slots are GPU-evaluated definitions now; the recreated arrays
        // only need the source triples. Refresh the (layer-count independent)
        // mixing tables in case the library was rebuilt.
        materialMixManager.uploadIfDirty(this, materialMixLibrary);
    }

    // Re-flag the editable placeholder layer (allocate() reset the flags).
    // loadTriples() only returns the triple count; the mix-material slots and
    // the paint margin follow it, so account for them explicitly.
    const uint32_t editableLayer = static_cast<uint32_t>(textureTriples_.size() + kSceneMixerCount);
    loadedTextureLayers = std::min(editableLayer, layers);
    if (editableLayer < layers) {
        textureArrayManager.setLayerInitialized(editableLayer, true);
    }
    // The video array has its own size/lifetime and survives the rebuild; only
    // the conversion push constants and descriptor bindings are refreshed.
    if (videoTextureService) videoTextureService->onArraysRecreated();

    // The old images/samplers/views are deferred; every queue is idle, so this
    // runs the callbacks now and the transient double commitment is one call
    // long. Must come after the mixer rebind so no bound set references a
    // freed sampler.
    processPendingCommandBuffers();

    textureArrayManager.logMemoryUtilization("main");
}

// Implementation: setup vegetation textures
void MyApp::setupVegetationTextures() {
    // Bladed grass: no billboard textures. The impostor capture renders
    // procedural blade tufts directly; the capture arrays feed the far-LOD
    // impostor quads. Kept under the legacy name so setup() needs no change.
    impostorService = std::make_shared<ImpostorService>();
    // Must be set before init(): the capture pipeline shares the renderer's
    // set=2 wind params descriptor set/layout instead of duplicating them.
    impostorService->setVegetationRenderer(sceneRenderer->vegetationRenderer.get());
    impostorService->init(this);
    impostorWidget = std::make_shared<ImpostorWidget>(impostorService);
    impostorWidget->setVegetationRenderer(sceneRenderer->vegetationRenderer.get());

    // Instanced tree foliage editor. The widget edits the live
    // Settings::foliage block and pushes draw-only values straight into the
    // renderer; builder edits request a card rebuild on the next frame.
    if (sceneRenderer->foliageRenderer) {
        sceneRenderer->foliageRenderer->setSettings(settings.foliage);
        foliageWidget = std::make_shared<FoliageWidget>(
            sceneRenderer->foliageRenderer.get(), &settings.foliage);
        foliageWidget->setOnChanged([this]() {
            foliageSettingsDirty_ = true;
        });
    }
    // Tree impostor preview in the same panel (read-only atlas browser).
    if (impostorWidget && sceneRenderer->treeImpostorRenderer) {
        impostorWidget->setTreeImpostorRenderer(
            sceneRenderer->treeImpostorRenderer.get());
    }

    // Capture the 3 blade variants x 20 views immediately (procedural, no
    // source textures) and wire the arrays into the vegetation renderer.
    if (impostorService) {
        impostorService->setSource(VK_NULL_HANDLE, VK_NULL_HANDLE,
                                   VK_NULL_HANDLE, VK_NULL_HANDLE);
    }
}

// Parsed-SVG cache for the SVG brush (sdfType 10). Keyed by the path as typed
// in the widget; failed loads are cached as null so a broken file logs once.
static std::shared_ptr<const SvgShape> loadSvgShapeCached(const std::string& path,
                                                          std::string* error = nullptr) {
    static std::mutex mutex;
    static std::unordered_map<std::string, std::shared_ptr<const SvgShape>> cache;
    static std::unordered_map<std::string, std::string> errors;
    std::lock_guard<std::mutex> lock(mutex);
    const auto it = cache.find(path);
    if (it != cache.end()) {
        if (error) *error = errors[path];
        return it->second;
    }
    SvgShape shape;
    std::string err;
    std::string resolved;
    if (!SvgShape::loadFromFileResolved(path, shape, err, &resolved)) {
        errors[path] = err;
        cache[path] = nullptr;
        if (error) *error = err;
        std::cerr << "[SvgBrush] " << err << std::endl;
        return nullptr;
    }
    auto shared = std::make_shared<const SvgShape>(std::move(shape));
    std::cout << "[SvgBrush] loaded '" << resolved << "': " << shared->contours.size()
              << " contours" << std::endl;
    errors[path].clear();
    cache[path] = shared;
    if (error) error->clear();
    return shared;
}

// Construct a brush primitive for both the current transform (fn2) and the
// sweep start (fn1), wrap the pair in SweepSignedDistanceFunction when
// sweepMode is on, then run callback on the resulting function. `args` are
// the primitive's leading constructor arguments (radii/endpoints); model and
// minSize are appended for fn2, prevModel and minSize for fn1, matching the
// per-case construction order the switch used to spell out.
template<typename T, typename Fn, typename... Args>
static void applyPrimitive(const BrushEntry& entry, const Transformation& model,
                           const glm::vec3& sweepStart, float minSize,
                           Fn&& callback, const Args&... args) {
    T fn2(args..., model, minSize);
    if (entry.sweepMode) {
        Transformation prevModel(entry.scale, sweepStart, entry.rot);
        T fn1(args..., prevModel, minSize);
        SweepSignedDistanceFunction<T> sweepFn(fn1, fn2, model, minSize);
        callback(sweepFn);
    } else { callback(fn2); }
}

// Shared SDF creation: dispatches on entry.sdfType and calls callback on the
// constructed primitive (or its sweep wrapper).
template<typename Fn>
static void forEachBrushSDF(const BrushEntry& entry, const Transformation& model,
                            const glm::vec3& sweepStart, float minSize,
                            const char* logPrefix, Fn&& callback) {
    switch (entry.sdfType) {
        case 0: // Sphere
            applyPrimitive<SphereDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 1: // Box
            applyPrimitive<BoxDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 2: // Capsule
            applyPrimitive<CapsuleDistanceFunction>(entry, model, sweepStart, minSize, callback,
                entry.capsuleA, entry.capsuleB, entry.capsuleRadius);
            break;
        case 3: // Octahedron
            applyPrimitive<OctahedronDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 4: // Pyramid
            applyPrimitive<PyramidDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 5: // Torus
            applyPrimitive<TorusDistanceFunction>(entry, model, sweepStart, minSize, callback,
                entry.torusRadii);
            break;
        case 6: // Cone
            applyPrimitive<ConeDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 7: // Cylinder
            applyPrimitive<CylinderDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        case 8: // Tapered Cylinder
            applyPrimitive<TaperedCylinderDistanceFunction>(entry, model, sweepStart, minSize, callback,
                entry.taperedCylinderRadii.x, entry.taperedCylinderRadii.y);
            break;
        case 9: // Tapered Capsule
            applyPrimitive<TaperedCapsuleDistanceFunction>(entry, model, sweepStart, minSize, callback,
                entry.capsuleA, entry.capsuleB, entry.taperedCapsuleRadii.x, entry.taperedCapsuleRadii.y);
            break;
        case 10: { // SVG extrusion intersected with the brush box
            std::string svgError;
            std::shared_ptr<const SvgShape> shape = loadSvgShapeCached(entry.svgPath, &svgError);
            if (!shape) {
                std::cerr << logPrefix << " SVG brush (" << entry.svgPath << "): " << svgError
                          << std::endl;
                break;
            }
            applyPrimitive<SvgPolygonDistanceFunction>(entry, model, sweepStart, minSize,
                                                       callback, shape);
            break;
        }
        case 11: // Tetrahedron
            applyPrimitive<TetrahedronDistanceFunction>(entry, model, sweepStart, minSize, callback);
            break;
        default:
            std::cerr << logPrefix << " Unknown sdfType " << entry.sdfType << ", skipping" << std::endl;
            break;
    }
}

// Shared effect+apply: wraps func in the selected effect (if any) and applies to octree.
static void applyBrushWithEffect(const BrushEntry& entry, SignedDistanceFunction& func,
                                 Octree& octree, const SignedDistanceOperation& op,
                                 const Transformation& model, const BrushPainter& brush,
                                 const Simplifier& simplifier,
                                 Octree::OctreeNodeDataHandler& updateHandler,
                                 Octree::OctreeNodeDataHandler& deleteHandler) {
    float minSize = entry.minSize;
    if (entry.useEffect) {
        switch (entry.effectType) {
            case 0: {
                PerlinDistortDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 1: {
                PerlinCarveDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                // Keep the brush's UI threshold in effect while the constructor
                // stays aligned with PerlinDistortDistanceEffect.
                effect.threshold = entry.effectThreshold;
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 2: {
                SineDistortDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectFrequency, glm::vec3(0), model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            case 3: {
                VoronoiCarveDistanceEffect effect(func,
                    entry.effectAmplitude, entry.effectCellSize,
                    glm::vec3(0), entry.effectBrightness, entry.effectContrast, model, minSize);
                octree.apply(op, effect, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
            }
            default:
                octree.apply(op, func, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
                break;
        }
    } else {
        octree.apply(op, func, brush, TriplanarMappingPainter(), minSize, simplifier, updateHandler, deleteHandler);
    }
}

// Bounds of one brush application (union of the current and, in sweep mode,
// the previous placement), padded for the optional effect displacement. Shared
// Bounds for one primitive (or its sweep trail), using the same fixed
// non-sweep placement the GPU preview sees. `sweepStart` is ignored when
// `entry.sweepMode` is off.
static BoundingSphere brushEntryBounds(const BrushEntry& entry, const glm::vec3& sweepStart) {
    BoundingSphere s;
    s.center = entry.translate;
    s.radius = glm::length(entry.scale);
    BrushEntry noSweep = entry;
    noSweep.sweepMode = false;
    auto sphereFor = [&](const glm::vec3& where) {
        Transformation m(entry.scale, where, entry.rot);
        forEachBrushSDF(noSweep, m, where, entry.minSize, "[computeBrushBounds]",
            [&](SignedDistanceFunction& func) {
                BoundingSphere bs = func.getSphere(m, entry.minSize);
                if (bs.radius > 0.0f) s = bs;
                else { s.center = func.getCenter(); s.radius = glm::length(entry.scale); }
            });
    };
    sphereFor(entry.translate);
    if (entry.sweepMode) {
        const BoundingSphere current = s;
        sphereFor(sweepStart);
        const BoundingSphere prev = s;
        const glm::vec3 delta = current.center - prev.center;
        const float dist = glm::length(delta);
        const float radius = (dist + current.radius + prev.radius) * 0.5f;
        s.center = (dist < 1e-6f) ? current.center
            : prev.center + delta * ((radius - prev.radius) / dist);
        s.radius = radius;
    }
    return s;
}

static BoundingSphere unionBoundingSpheres(const BoundingSphere& a, const BoundingSphere& b) {
    const glm::vec3 delta = b.center - a.center;
    const float dist = glm::length(delta);
    if (dist + b.radius <= a.radius) return a;
    if (dist + a.radius <= b.radius) return b;
    const float radius = 0.5f * (dist + a.radius + b.radius);
    const glm::vec3 center = (dist > 1e-6f)
        ? a.center + delta * ((radius - a.radius) / dist)
        : a.center;
    return BoundingSphere(center, radius);
}

// by the GPU preview and the undo history intersection tests.
static void computeBrushBounds(const BrushEntry& entry, const glm::vec3& sweepStart,
                               glm::vec3& boundsCenter, float& boundsRadius) {
    BoundingSphere bounds = brushEntryBounds(entry, sweepStart);
    if (entry.useInterpolation) {
        const BrushEntry target = brushEntryFromTarget(entry.interpolationTarget);
        const glm::vec3 targetSweepStart = target.sweepMode ? target.previousTranslate
                                                            : target.translate;
        bounds = unionBoundingSpheres(bounds, brushEntryBounds(target, targetSweepStart));
    }
    if (entry.useEffect) {
        float pad = entry.effectAmplitude * 1.97f;
        if (entry.effectType == 2) pad = entry.effectAmplitude * 0.5f;
        else if (entry.effectType == 3) pad = std::abs(entry.effectAmplitude * entry.effectContrast);
        bounds.radius += pad;
    }
    boundsRadius = std::max(bounds.radius, 0.1f) * 1.05f;
    boundsCenter = bounds.center;
}

// Per-frame brush preview update: stream the selected entry's SDF
// description into the BrushSdfRenderer's UBO (consumed by the preview
// raymarcher and by the solid shader's PAINT/REMOVE intersection test). No
// octree and no tessellation: moving/scaling the brush is just a UBO rewrite.
void MyApp::applyBenchCameraPath() {
    // Hold the start pose while content is building, then advance from frame
    // zero of the ready period. This keeps two A/B runs aligned even when
    // their load times differ.
    const bool frozen = !sceneContentReady() || sceneContentLoading();
    benchCamera_.update(camera, frozen);
}

void MyApp::updateBrushPreview(uint32_t frameIndex) {
    if (!sceneRenderer || !sceneRenderer->brushRenderer) return;

    BrushEntry* entry = brushManager.getSelectedEntry();
    if (!entry) {
        if (brushInterpolationWidget) {
            if (brushInterpolationWasEnabled_) brushInterpolationWidget->hide();
            brushInterpolationWasEnabled_ = false;
        }
        // No brush: zero-radius bounds disable both the preview and the
        // solid PAINT/REMOVE evaluation.
        sceneRenderer->brushRenderer->updateParams(frameIndex, BrushEntry{}, glm::vec3(0.0f),
                                                   glm::vec3(0.0f), 0.0f,
                                                   getWidth(), getHeight());
        sceneRenderer->brushRenderer->setCompositeProgram(frameIndex, nullptr);
        return;
    }

    // Open/close the target-SDF window on interpolation transitions.
    if (brushInterpolationWidget) {
        if (entry->useInterpolation && !brushInterpolationWasEnabled_)
            brushInterpolationWidget->show();
        else if (!entry->useInterpolation && brushInterpolationWasEnabled_)
            brushInterpolationWidget->hide();
    }
    brushInterpolationWasEnabled_ = entry->useInterpolation;

    // Sweep start = the position captured on the previous frame (the same pair
    // applyBrushToScene consumes via cachedSweepStart).
    // Diagnostic transform override (headless composite validation): forced
    // every frame because loading a scene replaces the manager's entries.
    // VULKAN_BRUSH_SCALE (uniform) / VULKAN_BRUSH_TRANSLATE=x,y,z.
    {
        static const char* scaleEnv = std::getenv("VULKAN_BRUSH_SCALE");
        static const char* translateEnv = std::getenv("VULKAN_BRUSH_TRANSLATE");
        if (scaleEnv != nullptr) {
            entry->scale = glm::vec3(std::max(1.0f, static_cast<float>(std::atof(scaleEnv))));
        }
        if (translateEnv != nullptr) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (std::sscanf(translateEnv, "%f,%f,%f", &x, &y, &z) == 3) {
                entry->translate = glm::vec3(x, y, z);
            }
        }
    }

    cachedSweepStart = entry->sweepMode ? entry->previousTranslate : entry->translate;
    const BrushSdfTarget& target = entry->interpolationTarget;
    cachedTargetSweepStart_ = target.sweepMode ? target.previousTranslate : target.translate;
    const glm::vec3 targetSweepStart = cachedTargetSweepStart_;

    // Bounding sphere: union of the current and (for sweep mode) start
    // placements, each evaluated as a non-sweep primitive with its matching
    // model so capsule-style getSphere(model) calls see the right translate.
    // (SweepSignedDistanceFunction::getSphere reuses the outer model for both
    // ends, which collapses the trail for capsule-likes — so it is not used
    // here.) Padded for the optional effect displacement like the CPU effect
    // constructors (bias += amplitude * factor). The target's current/sweep
    // bounds are merged when interpolation is enabled.
    glm::vec3 boundsCenter(entry->translate);
    float boundsRadius = glm::length(entry->scale);
    computeBrushBounds(*entry, cachedSweepStart, boundsCenter, boundsRadius);

    // Recursive composition: compile only when the authoritative CPU model
    // changed, then upload the cached linear program to this frame's buffers.
    if (entry->useComposite && entry->composite.hasRoot()) {
        if (!cachedComposite_.isUpToDateWith(entry->composite)) {
            cachedComposite_ = compileCompositeBrush(entry->composite);
            cachedCompositeRevision_ = entry->composite.revision();
        }
        sceneRenderer->brushRenderer->setCompositeProgram(
            frameIndex, cachedComposite_.valid ? &cachedComposite_ : nullptr);

        // Conservative preview bounds: union of every primitive's bounding
        // sphere (effects and sweeps are padded the same way as the CPU path).
        bool first = true;
        for (const CompositePrimitive& primitive : entry->composite.primitives()) {
            const float radius = glm::length(primitive.scale) +
                (primitive.useEffect ? std::abs(primitive.effectAmplitude) : 0.0f) +
                (primitive.sweepMode ? glm::distance(primitive.previousTranslate,
                                                     primitive.translate) : 0.0f);
            if (radius <= 0.0f) continue;
            if (first) {
                boundsCenter = primitive.translate;
                boundsRadius = radius;
                first = false;
                continue;
            }
            const float distance = glm::distance(boundsCenter, primitive.translate);
            if (distance + radius > boundsRadius) {
                const float outer = distance + radius;
                if (distance > 1.0e-6f)
                    boundsCenter += (primitive.translate - boundsCenter) *
                                    ((outer - boundsRadius) / distance);
                boundsRadius = outer;
            }
        }
        sceneRenderer->brushRenderer->updateParams(frameIndex, *entry, cachedSweepStart,
                                                   boundsCenter, boundsRadius,
                                                   getWidth(), getHeight(), targetSweepStart);
    } else {
        sceneRenderer->brushRenderer->setCompositeProgram(frameIndex, nullptr);
        sceneRenderer->brushRenderer->updateParams(frameIndex, *entry, cachedSweepStart,
                                                   boundsCenter, boundsRadius,
                                                   getWidth(), getHeight(), targetSweepStart);
    }

    // Advance the sweep start for the next frame's trail.
    if (entry->sweepMode) entry->previousTranslate = entry->translate;
    if (entry->useInterpolation && entry->interpolationTarget.sweepMode) {
        entry->interpolationTarget.previousTranslate = entry->interpolationTarget.translate;
    }
}

void MyApp::syncBrushMaterialDisplacement(const BrushEntry& entry) {
    if (!sceneRenderer || entry.materialIndex < 0) return;
    const size_t idx = static_cast<size_t>(entry.materialIndex);
    if (idx >= materials.size()) return;

    MaterialProperties& mat = materials[idx];
    const int pattern = entry.useSecondarySdf
        ? std::clamp(entry.secondarySdfType, 0, secondary_sdf::kCount - 1) : 0;
    const int target = (entry.useSecondarySdf &&
                        secondary_sdf::isSolid(pattern) &&
                        secondary_sdf::isSolid(entry.secondarySdfTargetType))
        ? entry.secondarySdfTargetType : 0;
    const float displacement = pattern > 0 ? entry.secondarySdfDisplacement : 0.0f;
    const float repeat = std::max(entry.secondarySdfRepeat, 1.0e-3f);
    const float intensity = std::clamp(entry.secondarySdfIntensity, 0.0f, 1.0f);
    const glm::vec3 velocity = entry.secondarySdfVelocity;
    const SecondarySdfOperation operation = entry.useSecondarySdf
        ? entry.secondarySdfOperation : SecondarySdfOperation::Displace;
    glm::vec3 patternAxis = entry.secondarySdfAxis;
    if (entry.secondarySdfAxisMode == 2) {
        patternAxis = entry.surfaceNormal;
    }
    if (glm::dot(patternAxis, patternAxis) <= 1.0e-8f) {
        patternAxis = glm::vec3(0.0f, 1.0f, 0.0f);
    }
    patternAxis = glm::normalize(patternAxis);
    const int patternAxisMode = entry.secondarySdfAxisMode == 0 ? 0 : 1;

    const bool changed =
        mat.displacementPattern != pattern ||
        mat.voronoiGeometric != (pattern == 4) ||
        mat.displacementPatternOperation != operation ||
        mat.displacementPatternDisplacement != displacement ||
        mat.displacementPatternRepeat != repeat ||
        mat.displacementSegmentTime != entry.secondarySdfSegmentTime ||
        mat.displacementSegmentVelocity != velocity ||
        mat.displacementSegmentIntensity != intensity ||
        mat.displacementPatternRadius != entry.secondarySdfRadius ||
        mat.displacementPatternHeight != entry.secondarySdfHeight ||
        mat.displacementPatternTopRadius != entry.secondarySdfTopRadius ||
        mat.displacementPatternVariation != entry.secondarySdfVariation ||
        mat.displacementPatternAxis != patternAxis ||
        mat.displacementPatternAxisMode != patternAxisMode ||
        mat.displacementPatternCaps != entry.secondarySdfCaps ||
        mat.displacementPatternTarget != target ||
        mat.displacementPatternBlend != entry.secondarySdfBlend ||
        mat.displacementPatternBlendEasing != entry.secondarySdfBlendEasing ||
        mat.displacementPatternBlendRamp != entry.secondarySdfBlendRamp ||
        mat.displacementPatternBlendRampOffset != entry.secondarySdfBlendRampOffset ||
        mat.displacementPatternBlendRampLength != entry.secondarySdfBlendRampLength ||
        mat.displacementPatternTargetRadius != entry.secondarySdfTargetRadius ||
        mat.displacementPatternTargetHeight != entry.secondarySdfTargetHeight ||
        mat.displacementPatternTargetTopRadius != entry.secondarySdfTargetTopRadius;
    if (!changed) return;

    mat.displacementPattern = pattern;
    mat.voronoiGeometric = (pattern == 4);
    mat.displacementPatternOperation = operation;
    mat.displacementPatternDisplacement = displacement;
    mat.displacementPatternRepeat = repeat;
    mat.displacementSegmentTime = entry.secondarySdfSegmentTime;
    mat.displacementSegmentVelocity = velocity;
    mat.displacementSegmentIntensity = intensity;
    mat.displacementPatternRadius = entry.secondarySdfRadius;
    mat.displacementPatternHeight = entry.secondarySdfHeight;
    mat.displacementPatternTopRadius = entry.secondarySdfTopRadius;
    mat.displacementPatternVariation = entry.secondarySdfVariation;
    mat.displacementPatternAxis = patternAxis;
    mat.displacementPatternAxisMode = patternAxisMode;
    mat.displacementPatternCaps = entry.secondarySdfCaps;
    mat.displacementPatternTarget = target;
    mat.displacementPatternBlend = std::clamp(entry.secondarySdfBlend, 0.0f, 1.0f);
    mat.displacementPatternBlendEasing =
        std::clamp(entry.secondarySdfBlendEasing, 0.0f, 1.0f);
    mat.displacementPatternBlendRamp =
        std::clamp(entry.secondarySdfBlendRamp, 0.0f, 1.0f);
    mat.displacementPatternBlendRampOffset = entry.secondarySdfBlendRampOffset;
    mat.displacementPatternBlendRampLength =
        std::max(entry.secondarySdfBlendRampLength, 0.0f);
    mat.displacementPatternTargetRadius =
        std::max(entry.secondarySdfTargetRadius, 0.0f);
    mat.displacementPatternTargetHeight =
        std::max(entry.secondarySdfTargetHeight, 0.0f);
    mat.displacementPatternTargetTopRadius =
        std::max(entry.secondarySdfTargetTopRadius, 0.0f);
    if (pattern > 0 && mat.displacementStrength <= 0.0f)
        mat.displacementStrength = 1.0f;
    materialManager.update(idx, mat, this);
}

void MyApp::applyBrushEventToLayer(const BrushEntry& entry, const glm::vec3& sweepStart, Layer::Id targetLayer) {
    if (!world || !sceneRenderer || useRemote) return;

    // The secondary SDF is GPU-only, but its material block must be current
    // before this application starts a raymarch-table rebuild.
    syncBrushMaterialDisplacement(entry);

    AddSignedDistanceOperation addOp;
    DeleteSignedDistanceOperation deleteOp;
    PaintSignedDistanceOperation paintOp;
    const SignedDistanceOperation &brushOp = [&]() -> const SignedDistanceOperation & {
        switch (entry.brushMode) {
            case 1:  return deleteOp;
            case 2:  return paintOp;
            default: return addOp;
        }
    }();

    ensureLayerHandlers();
    if (!world->activeScene().validLayer(targetLayer)) {
        std::cerr << "[applyBrushEventToLayer] invalid targetLayer " << static_cast<int>(targetLayer) << std::endl;
        return;
    }
    Layer* targetLayerPtr = world->scene().findLayer(targetLayer);
    Octree* octreePtr = targetLayerPtr ? targetLayerPtr->octree() : nullptr;
    if (!octreePtr) return;
    Octree& octree = *octreePtr;

    Octree::OctreeNodeDataHandler updateHandler, deleteHandler;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (targetLayer < 0 || static_cast<size_t>(targetLayer) >= collectors.size()) return;
        updateHandler = collectors[targetLayer]->updateHandler;
        deleteHandler = collectors[targetLayer]->deleteHandler;
    }

    Transformation model(entry.scale, entry.translate, entry.rot);
    SimpleBrush simpleBrush(entry.materialIndex, entry.hsv);
    std::unique_ptr<SvgBrush> svgBrush;
    if (entry.sdfType == 10) {
        if (std::shared_ptr<const SvgShape> shape = loadSvgShapeCached(entry.svgPath, nullptr)) {
            svgBrush = std::make_unique<SvgBrush>(entry.materialIndex, entry.hsv);
        }
    }
    const BrushPainter& brush =
        svgBrush ? static_cast<const BrushPainter&>(*svgBrush)
                 : static_cast<const BrushPainter&>(simpleBrush);

    Simplifier simplifier(0.05f);
    // The tetrahedron's sampled field needs a finer octree lattice than the
    // widget default to represent its beveled edges; other primitives keep the
    // user's Min Size unchanged.
    BrushEntry sampled = entry;
    sampled.minSize = brushSdfSampleMinSize(entry.sdfType, entry.scale, entry.minSize);
    auto applyEntry = [&](SignedDistanceFunction& sourceFunc) {
        if (!sampled.useInterpolation) {
            applyBrushWithEffect(sampled, sourceFunc, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler);
            return;
        }

        BrushEntry target = brushEntryFromTarget(sampled.interpolationTarget);
        target.minSize = brushSdfSampleMinSize(target.sdfType, target.scale, target.minSize);
        const Transformation targetModel(target.scale, target.translate, target.rot);
        const glm::vec3 targetSweepStart = target.sweepMode ? target.previousTranslate
                                                            : target.translate;
        bool mixedApplied = false;
        auto applyTarget = [&](SignedDistanceFunction& targetFunc) {
            InterpolatedDistanceFunction mixed(sourceFunc, targetFunc,
                                               sampled.interpolationFactor, model, sampled.minSize);
            applyBrushWithEffect(sampled, mixed, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler);
            mixedApplied = true;
        };
        forEachBrushSDF(target, targetModel, targetSweepStart, target.minSize,
                        "[applyBrushEventToLayer:target]", applyTarget);
        if (!mixedApplied) {
            // Invalid target SDF (e.g. an unreadable SVG): keep the source.
            applyBrushWithEffect(sampled, sourceFunc, octree, brushOp, model, brush, simplifier,
                                 updateHandler, deleteHandler);
        }
    };
    BoundingSphere compositeBounds;
    if (entry.useComposite && entry.composite.hasRoot()) {
        // Recursive composite: still uses the existing primitive SDF classes
        // (CompositeBrushEvaluator constructs them per primitive) and the same
        // octree apply/effect path. The GPU program is compiled from this same
        // CPU value by updateBrushPreview().
        if (validateCompositeBrush(entry.composite)) {
            CompositeBrushSdf compositeFunc(entry.composite, &loadSvgShapeCached);
            compositeBounds = compositeFunc.bounds();
            applyBrushWithEffect(sampled, compositeFunc, octree, brushOp, model, brush,
                                 simplifier, updateHandler, deleteHandler);
        } else {
            std::cerr << "[applyBrushEventToLayer] invalid composite brush, skipping"
                      << std::endl;
        }
    } else {
        forEachBrushSDF(sampled, model, sweepStart, sampled.minSize, "[applyBrushEventToLayer]", applyEntry);
    }

    // Record the edit scope for the incremental table/vegetation revision.
    // The octree rewrites corner samples down to `minSize`; the analytic brush
    // bounds are padded by two lattice cells so every node whose stored SDF
    // could have changed is inside the scoped vegetation region. The table
    // slice rebuild itself is bounded by the layer, not this AABB.
    glm::vec3 boundsCenter(entry.translate);
    float boundsRadius = glm::length(entry.scale);
    computeBrushBounds(entry, sweepStart, boundsCenter, boundsRadius);
    if (compositeBounds.radius > 0.0f) {
        boundsCenter = compositeBounds.center;
        boundsRadius = compositeBounds.radius;
    }
    markRaymarchDirtySphere(targetLayer, boundsCenter,
                            boundsRadius + std::max(sampled.minSize, 0.0f) * 2.0f);

    // A brush edit changes stored SDF corners even for chunks whose
    // tessellation batch is not drained this frame (e.g. edits outside the
    // current LoD/visibility window). Mark the raymarch table dirty here, at
    // the single place every paint/undo application funnels through, so the
    // debounced rebuild never depends on mesh-upload timing. The timer is set
    // past the debounce: a paint stroke is interactive, so the very next
    // refreshRaymarchTable() must rebuild instead of waiting 0.4 s.
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
}

void MyApp::ensureBrushBase(Layer::Id layer, Octree& tree) {
    if (layer < 0) return;
    if (brushHistories.size() <= static_cast<size_t>(layer)) brushHistories.resize(static_cast<size_t>(layer) + 1);
    LayerBrushHistory& history = brushHistories[static_cast<size_t>(layer)];
    if (history.hasBase) return;

    std::ostringstream stream(std::ios::binary);
    {
        std::shared_lock<std::shared_mutex> lock(tree.treeMutex);
        OctreeFile file(&tree, "brush-undo-base");
        file.writeToStream(stream);
    }
    const std::string raw = stream.str();
    if (raw.empty()) return;

    uLongf compressedSize = compressBound(static_cast<uLong>(raw.size()));
    std::vector<uint8_t> compressed(compressedSize);
    if (compress2(compressed.data(), &compressedSize,
                  reinterpret_cast<const Bytef*>(raw.data()), static_cast<uLong>(raw.size()),
                  Z_BEST_SPEED) != Z_OK) {
        std::cerr << "[BrushUndo] failed to compress the base snapshot for layer " << layer << "\n";
        return;
    }
    compressed.resize(compressedSize);
    history.baseSnapshot = std::move(compressed);
    history.baseRawBytes = raw.size();
    history.hasBase = true;
    std::cout << "[BrushUndo] layer " << layer << " base snapshot: " << history.baseSnapshot.size() / 1048576.0
              << " MiB compressed (" << history.baseRawBytes / 1048576.0 << " MiB raw)\n";
}

void MyApp::recordBrushEvent(Layer::Id layer, const BrushHistoryEvent& event) {
    if (layer < 0) return;
    if (brushHistories.size() <= static_cast<size_t>(layer)) brushHistories.resize(static_cast<size_t>(layer) + 1);
    brushHistories[static_cast<size_t>(layer)].events.push_back(event);
}

void MyApp::undoBrushLayer(Layer::Id layer, bool group) {
    if (useRemote) {
        std::cout << "[BrushUndo] ignored in remote mode (server owns the scene)\n";
        return;
    }
    if (!world || !sceneRenderer || layer < 0 || static_cast<size_t>(layer) >= brushHistories.size()) return;
    LayerBrushHistory& history = brushHistories[static_cast<size_t>(layer)];
    if (!history.hasBase || history.events.empty()) {
        std::cout << "[BrushUndo] layer " << layer << " has nothing to undo\n";
        return;
    }
    if (!world->activeScene().validLayer(layer)) return;
    Layer* layerPtr = world->scene().findLayer(layer);
    Octree* tree = layerPtr ? layerPtr->octree() : nullptr;
    if (!tree) return;

    size_t undoCount = 1;
    if (group) {
        // Chain consecutive events whose gap is below 1 s, so an entire rapid
        // stroke is undone (not just the last second of it). A pause of 1 s or
        // more starts a new group.
        double newer = history.events.back().timestamp;
        while (undoCount < history.events.size()) {
            const double older = history.events[history.events.size() - 1 - undoCount].timestamp;
            if (newer - older >= 1.0) break;
            ++undoCount;
            newer = older;
        }
    }

    // Quiesce the background tessellation, drop pending uploads destined for
    // this layer (they reference the pre-undo node pointers), upload the other
    // layers' outstanding work, then free this layer's GPU chunks.
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    {
        std::deque<PendingMeshData> pending;
        sceneRenderer->drainPendingMeshes(pending, std::numeric_limits<size_t>::max());
        for (auto it = pending.begin(); it != pending.end();) {
            if (it->layer == layer) it = pending.erase(it);
            else ++it;
        }
        if (!pending.empty()) {
            sceneRenderer->processPendingMeshes(this, pending);
        }
    }
    sceneRenderer->removeAllLayerMeshes(layer);

    std::vector<uint8_t> raw(history.baseRawBytes);
    uLongf rawSize = static_cast<uLongf>(raw.size());
    const int rc = uncompress(raw.data(), &rawSize, history.baseSnapshot.data(),
                              static_cast<uLong>(history.baseSnapshot.size()));
    if (rc != Z_OK || rawSize != history.baseRawBytes) {
        std::cerr << "[BrushUndo] failed to decompress the base snapshot for layer " << layer
                  << " (zlib " << rc << ")\n";
        return;
    }
    {
        std::unique_lock<std::shared_mutex> lock(tree->treeMutex);
        tree->reset();
        std::istringstream stream(std::string(reinterpret_cast<const char*>(raw.data()), raw.size()),
                                  std::ios::binary);
        OctreeFile file(tree, "brush-undo-base");
        file.readFromStream(stream);
        if (!tree->root) {
            std::cerr << "[BrushUndo] restored base has no root for layer " << layer << "\n";
            return;
        }
    }

    history.events.resize(history.events.size() - undoCount);

    // Restoring the base rewrites the whole layer, not just the replayed
    // brush bounds: mark the layer's entire slice/bucket set dirty.
    markRaymarchWholeLayerDirty(layer);

    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < static_cast<Layer::Id>(collectors.size()) && collectors[layer]) collectors[layer]->clear();
    }

    undoReplaying = true;
    for (const BrushHistoryEvent& event : history.events) {
        applyBrushEventToLayer(event.entry, event.sweepStart, layer);
    }
    undoReplaying = false;

    // The restored base changes the stored SDF corners; the raymarch table must
    // be rebuilt even when no events remain to replay (applyBrushEventToLayer
    // would otherwise be the only place that marks it dirty).
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;

    dispatchAllEvents();
    // Re-emit synchronously: the restored tree has fresh node pointers, so the
    // old tessellation dedup must be dropped and every chunk re-requested.
    {
        Scene& scene = world->activeScene();
        Layer* l = scene.findLayer(layer);
        if (l) scene.invalidateTessellationCache(*l);
        Octree::OctreeNodeDataHandler updateHandler;
        {
            std::lock_guard<std::mutex> lock(layersSyncMutex_);
            if (layer >= 0 && static_cast<size_t>(layer) < collectors.size() && collectors[layer]) {
                updateHandler = collectors[layer]->updateHandler;
            }
        }
        if (updateHandler && l) {
            scene.reemitLayer(*l, updateHandler);
            dispatchLayerEvents(layer);
        }
    }
    std::cout << "[BrushUndo] layer " << layer << ": undid " << undoCount << " event(s), replayed "
              << history.events.size() << " (base " << history.baseSnapshot.size() / 1048576.0
              << " MiB compressed)\n";
}

void MyApp::clearBrushHistory() {
    brushHistories.clear();
    undoReplaying = false;
    undoKeyWasDown = false;
}

void MyApp::pollBrushUndo() {
    // S2: undo replays brush events into the octree; defer while content builds.
    if (sceneContentLoading()) return;
    GLFWwindow* glfwWindow = getWindow();
    if (!glfwWindow) return;
    const bool ctrl = glfwGetKey(glfwWindow, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
                      glfwGetKey(glfwWindow, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
    const bool shift = glfwGetKey(glfwWindow, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
                       glfwGetKey(glfwWindow, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
    const bool z = glfwGetKey(glfwWindow, GLFW_KEY_Z) == GLFW_PRESS;
    const bool combo = ctrl && z;
    if (combo && !undoKeyWasDown) {
        const bool uiCapture = ImGui::GetIO().WantCaptureKeyboard;
        const bool radial = radialMenu && radialMenu->IsVisible();
        if (!uiCapture && !radial) {
            const BrushEntry* entry = brushManager.getSelectedEntry();
            if (entry) undoBrushLayer(entry->targetLayer, shift);
        }
    }
    undoKeyWasDown = combo;
}

void MyApp::applyBrushToScene() {
    if (!world || !sceneRenderer) return;
    // S2: never mutate the tree while the content worker owns it.
    if (sceneContentLoading()) return;
    // Brush edits target the LOCAL octrees; in remote mode there is nothing
    // local to edit (the server owns the SDF), so refuse instead of silently
    // building invisible local content.
    if (useRemote) {
        std::cout << "[MyApp::applyBrushToScene] ignored in remote mode (server owns the scene)\n";
        return;
    }

    const BrushEntry* selectedEntry = brushManager.getSelectedEntry();
    if (!selectedEntry) return;
    BrushEntry entry = *selectedEntry;
    if (entry.useInterpolation) {
        // Use the same start placement the preview captured this frame.
        entry.interpolationTarget.previousTranslate = cachedTargetSweepStart_;
    }
    const Layer::Id targetLayer = entry.targetLayer;
    if (!world->activeScene().validLayer(targetLayer)) {
        std::cerr << "[MyApp::applyBrushToScene] invalid targetLayer " << entry.targetLayer << std::endl;
        return;
    }

    if (!undoReplaying) {
        Layer* targetLayerPtr = world->scene().findLayer(targetLayer);
        if (Octree* tree = targetLayerPtr ? targetLayerPtr->octree() : nullptr) {
            ensureBrushBase(targetLayer, *tree);
            BrushHistoryEvent event;
            event.entry = entry;
            event.sweepStart = cachedSweepStart;
            event.timestamp = glfwGetTime();
            computeBrushBounds(entry, cachedSweepStart, event.boundsCenter, event.boundsRadius);
            // Record only after the apply succeeds? The apply has no return
            // value; recording first preserves ordering even if the SDF is a
            // no-op, which is what the history-based replay expects.
            recordBrushEvent(targetLayer, event);
        }
    }

    applyBrushEventToLayer(entry, cachedSweepStart, targetLayer);
    dispatchAllEvents();

    if (entry.sweepMode) {
        BrushEntry* mutableEntry = brushManager.getSelectedEntry();
        if (mutableEntry) mutableEntry->previousTranslate = mutableEntry->translate;
    }
    if (entry.useInterpolation && entry.interpolationTarget.sweepMode) {
        BrushEntry* mutableEntry = brushManager.getSelectedEntry();
        if (mutableEntry) {
            mutableEntry->interpolationTarget.previousTranslate =
                mutableEntry->interpolationTarget.translate;
        }
    }
}

// Ensure pending texture generation requests are flushed after a frame is submitted
// so array-layer transitions happen outside of active draw command buffers.

void MyApp::action() {
    // S2: the content worker owns the octree; a re-tessellation must wait.
    if (sceneContentLoading()) {
        std::cout << "[MyApp::action] ignored while content is loading\n";
        return;
    }
    // Remote mode has no local tessellation pass; restart live dispatch.
    if (useRemote) {
        stopRemoteDispatch();
        startRemoteDispatchLoop();
        return;
    }
    // Join any previous background tessellation thread
    if (sceneProcessThread.joinable()) sceneProcessThread.join();

    // The table worker reads the scene; join it before touching the tree/GPU.
    waitForRaymarchBuild();
    // Drain the frame slots instead of idling the whole device: every renderer
    // write is fenced by a frame submission.
    waitForFrameFences();

    // Tessellate chunks in a background thread. Solid and water are handled on
    // separate threads so both layers tessellate truly in parallel (water no
    // longer waits for solid to finish).
    startTessellationThreads("[MyApp::action] Scene chunk tessellation complete\n");
}

void MyApp::resetSceneState(bool clearOctreeContent) {
    clearBrushHistory();
    // The table/vegetation worker reads the outgoing scene; the new content
    // has no reusable slices or buckets.
    markRaymarchWorldDirty();
    // The manager owns the content thread and joins/finalizes it before this
    // hook runs; only GPU-side streaming counters reset here.
    contentStreaming_.store(false);
    contentChunksExpected_.store(0);
    // The Blender export walks the octree: stop it before resetting the tree.
    blenderExport_.cancelAndJoin();
    // Quiesce live dispatch first: its handlers are the producers that feed
    // the scene server (pushUpsert/pushDelete), so no worker may register a
    // node id while the in-place stream reset below clears the mapping.
    stopRemoteDispatch();
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    sceneDispatchRunning_.store(false);
    // The scene server holds references into the live scene. An in-place
    // content rebuild (same LocalScene) keeps the transport and the agent
    // connection alive; only the chunk-id stream is reset. A tab switch/new
    // world is a different object and requires a full stop.
    if (sceneServer) {
        LocalScene* activeLocal = world
            ? dynamic_cast<LocalScene*>(&world->activeScene()) : nullptr;
        if (activeLocal && sceneServer->serves(*activeLocal)) {
            sceneServer->resetStream();
        } else {
            sceneServer->stop();
            sceneServer.reset();
        }
    }
    waitForRaymarchBuild();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    processPendingCommandBuffers();

    // S2: the previous scene's raymarch table references copied nodes that no
    // longer exist. Clear it now (device idle) so the old isosurface does not
    // linger while the new content builds.
    if (sceneRenderer && sceneRenderer->octreeRaymarchRenderer) {
        raymarchTable_.clear();
        raymarchTableView_.reset();
        raymarchSamples_.reset();
        raymarchSampleTotal_ = raymarchGrassPatches_ = raymarchSampledPatches_ = 0;
        // Hand-off state belongs to the old scene: its Layer::Ids may be
        // reused by the next one.
        impostorRealVisible_.clear();
        for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
            sceneRenderer->octreeRaymarchRenderer->upload(f, raymarchTable_);
    }
    if (sceneRenderer) {
        if (sceneRenderer->treeImpostorRenderer)
            sceneRenderer->treeImpostorRenderer->clearAll(this);
        if (sceneRenderer->foliageRenderer)
            sceneRenderer->foliageRenderer->clearInstances(this);
        foliageAssetSignature_ = 0;
        sceneRenderer->removeAllMeshes();
        world->chunkManager().removeAll();
        if (sceneRenderer->debugCubeRenderer) sceneRenderer->debugCubeRenderer->clearCubes();
        if (sceneRenderer->debugSDFRenderer) sceneRenderer->debugSDFRenderer->clearCubes();
        if (sceneRenderer->vegetationRenderer) {
            sceneRenderer->vegetationRenderer->clearAllInstances();
        }
        if (sceneRenderer->sdfRenderer) {
            sceneRenderer->sdfRenderer->clearLava();
        }
    }

    // The content tree is about to change: its droplet collision table can no
    // longer be valid. Rebuild it in finalizeContentLoad() after the build.
    droplets_.destroy(this);

    // Remote mode has no local octree content; the GPU/collector clearing
    // above is the whole reset (all callers that rebuild octrees are guarded
    // to local mode). Keep the live stream flowing.
    if (useRemote) {
        startRemoteDispatchLoop();
        return;
    }

    if (clearOctreeContent) world->scene().resetAllLayers();

    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (auto& c : collectors) c->clear();
    }
}

void MyApp::dispatchLayerEvents(Layer::Id layer) {
    std::shared_ptr<UniqueChangeCollector> collector;
    Octree::OctreeNodeDataHandler onAdd, onDel;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < 0 || static_cast<size_t>(layer) >= collectors.size()) return;
        if (static_cast<size_t>(layer) >= layerAddHandlers.size()) return;
        collector = collectors[static_cast<size_t>(layer)];
        onAdd = layerAddHandlers[static_cast<size_t>(layer)];
        onDel = layerRemoveHandlers[static_cast<size_t>(layer)];
    }
    if (!collector) return;
    // Disabled layers drop queued events (no tessellation while hidden).
    // repopulateLayer() re-queues on re-enable.
    if (world) {
        const Layer* l = world->activeScene().findLayer(layer);
        if (!l || !l->enabled()) {
            collector->clear();
            return;
        }
    }
    // The scene server is a second consumer of the same deduped changes, so a
    // client sees every edit the local renderer does.
    Octree::OctreeNodeDataHandler serverAdd, serverDel;
    if (sceneServer && sceneServer->running()) {
        serverAdd = [this, layer](const OctreeNodeData& nd) {
            sceneServer->pushUpsert(nd, static_cast<int>(layer));
        };
        serverDel = [this, layer](const OctreeNodeData& nd) {
            sceneServer->pushDelete(nd, static_cast<int>(layer));
        };
    }
    collector->dispatch(
        [&](const OctreeNodeData& nd) {
            if (onAdd) onAdd(nd);
            if (serverAdd) serverAdd(nd);
        },
        [&](const OctreeNodeData& nd) {
            if (onDel) onDel(nd);
            if (serverDel) serverDel(nd);
        });
}

void MyApp::dispatchAllEvents() {
    // Snapshot the live layer ids; per-layer dispatch re-locks to copy.
    std::vector<Layer::Id> ids;
    if (world) {
        Scene& scene = world->activeScene();
        ids.reserve(scene.layerCount());
        for (size_t i = 0; i < scene.layerCount(); ++i)
            if (const Layer* l = scene.layerAt(i)) ids.push_back(l->id());
    }
    for (Layer::Id id : ids) dispatchLayerEvents(id);
}

void MyApp::ensureLayerHandlers() {
    if (!world || !sceneRenderer) return;
    std::lock_guard<std::mutex> lock(layersSyncMutex_);
    Scene& scene = world->activeScene();
    // Live ids (stable, never reused) and the vector size that covers them.
    std::vector<Layer::Id> ids;
    ids.reserve(scene.layerCount());
    Layer::Id maxId = 1;
    for (size_t i = 0; i < scene.layerCount(); ++i) {
        if (const Layer* l = scene.layerAt(i)) {
            ids.push_back(l->id());
            maxId = std::max(maxId, l->id());
        }
    }
    const size_t n = static_cast<size_t>(maxId) + 1;
    sceneRenderer->ensureLayerStates(n);
    if (ids == knownLayerIds_ && collectors.size() == n &&
        layerAddHandlers.size() == n && layerRemoveHandlers.size() == n)
        return;
    knownLayerIds_ = ids;
    // Per-id dispatch arrays. Holes are removed layers: keep null collector
    // entries so a queued id can be dropped without touching another layer.
    collectors.resize(n);
    for (size_t i = 0; i < n; ++i)
        if (!collectors[i]) collectors[i] = std::make_shared<UniqueChangeCollector>();
    layerAddHandlers.assign(n, {});
    layerRemoveHandlers.assign(n, {});
    // Rebuild the handlers for every live layer: build() captures
    // PublishTarget references to the layer's heap-allocated GPU state, so a
    // removed layer's handlers must not stay reachable.
    Scene* sceneForChanges = &world->activeScene();
    for (Layer::Id id : ids) {
        auto handlers = build(
            sceneRenderer, this, sceneForChanges, id,
            &sceneRenderer->layerGenPool(id),
            {
                sceneRenderer->pendingMeshQueue,
                sceneRenderer->pendingMeshMutex,
                sceneRenderer->layerChunks(id),
                sceneRenderer->layerMutex(id),
                sceneRenderer->layerPendingDeletes(id)
            });
        layerAddHandlers[id] = handlers.first;
        layerRemoveHandlers[id] = handlers.second;
    }
    // Drop queued events for ids that no longer exist.
    for (size_t i = 0; i < n; ++i) {
        if (std::find(ids.begin(), ids.end(), static_cast<Layer::Id>(i)) == ids.end() && collectors[i])
            collectors[i]->clear();
    }
}

void MyApp::syncLayers() {
    // S2: the content worker owns the trees and the file path can replace the
    // layer list. Do not rebuild handlers or re-point widgets until it is done.
    if (sceneContentLoading()) return;
    if (!world) return;
    Scene* active = &world->activeScene();
    {
        static size_t knownLayerCount = 0;
        const size_t layerCount = active->layerCount();
        if (layerCount != knownLayerCount) {
            if (knownLayerCount != 0) clearBrushHistory();
            knownLayerCount = layerCount;
        }
    }
    if (layersWidget) {
        layersWidget->setScene(active);
        layersWidget->setAllowStructureEdit(
            !useRemote && !contentStreaming_.load(std::memory_order_acquire));
    }
    if (brush3dWidget) brush3dWidget->setScene(active);
    if (octreeExplorerWidget) octreeExplorerWidget->setScene(active);
    ensureLayerHandlers();
}

void MyApp::installGlobalLayers(Scene& scene) {
    if (!globalTrees_) return;
    if (auto* local = dynamic_cast<LocalScene*>(&scene)) {
        local->addGlobalLayers(globalTrees_->layers());
    }
}

namespace {
bool isSceneForestLayerName(const std::string& name) {
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            if (name == treebiome::layerName(
                    static_cast<treebiome::Family>(family), generation)) {
                return true;
            }
        }
    }
    return false;
}
} // namespace

void MyApp::removeSceneForestLayers(LocalScene& scene) {
    for (size_t i = 0; i < scene.layerCount();) {
        Layer* layer = scene.layerAt(i);
        if (layer == nullptr || layer->isGlobal() ||
            !isSceneForestLayerName(layer->name())) {
            ++i;
            continue;
        }
        // removeLayer retires the object, so the pointer stays valid and the
        // next layer shifts into this index.
        if (!scene.removeLayer(*layer)) break;
    }
}

void MyApp::installGlobalLayersForTab(scene::SceneTab& tab) {
    const scene::SceneType* type = sceneTypes_.find(tab.typeId());
    auto* local = dynamic_cast<LocalScene*>(&tab.world().scene());
    const bool loadedFile = !tab.sourcePath().empty();
    // A loaded .scene file gets the Empty type. Keep a scene-local forest saved
    // in the bundle; a file without one keeps the historical behavior and
    // adopts the shared global forest.
    bool keepSceneForest = type != nullptr && (type->sceneForest ||
        (type->id == scene::kEmptyType && loadedFile));
    if (keepSceneForest && local) {
        bool hasForest = false;
        for (size_t i = 0; i < local->layerCount(); ++i) {
            const Layer* layer = local->layerAt(i);
            if (layer && !layer->isGlobal() &&
                isSceneForestLayerName(layer->name())) {
                hasForest = true;
                break;
            }
        }
        keepSceneForest = hasForest;
    } else if (!keepSceneForest && local) {
        removeSceneForestLayers(*local);
    }
    bool adoptGlobal = type == nullptr || type->globalForest;
    if (type != nullptr && type->id == scene::kEmptyType && loadedFile &&
        !keepSceneForest) {
        adoptGlobal = true;
    }
    if (!adoptGlobal) {
        if (local) local->removeGlobalLayers();
        return;
    }
    // Switching/regenerating onto a terrain scene must drop scene-local forest
    // layers first: they use ids 3..11 and would block the shared global layers.
    if (local && keepSceneForest) removeSceneForestLayers(*local);
    installGlobalLayers(tab.world().scene());
    if (globalTrees_) {
        globalTrees_->setVegetationContext(vegetationContext_.get());
        globalTrees_->start(settings);
    }
}

void MyApp::ensureSceneForestLayers(Scene& scene) {
    auto* local = dynamic_cast<LocalScene*>(&scene);
    if (!local) return;
    if (std::getenv("VULKAN_NO_TREES") != nullptr) return;
    if (const char* env = std::getenv("VULKAN_TREES_PER_FAMILY")) {
        if (std::atol(env) == 0) return;
    }
    // Keep the nine forest layers at the end of the layer list: the root
    // visibility gate trims trailing hidden roots from the shader root count.
    bool forestSeen = false;
    bool reorder = false;
    for (size_t i = 0; i < local->layerCount(); ++i) {
        const Layer* layer = local->layerAt(i);
        if (!layer) continue;
        if (isSceneForestLayerName(layer->name())) {
            forestSeen = true;
        } else if (forestSeen) {
            reorder = true;
            break;
        }
    }
    if (reorder) removeSceneForestLayers(*local);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        for (size_t generation = 0; generation < treebiome::kGenerations;
             ++generation) {
            const char* name = treebiome::layerName(
                static_cast<treebiome::Family>(family), generation);
            bool present = false;
            for (size_t i = 0; i < local->layerCount(); ++i) {
                const Layer* layer = local->layerAt(i);
                if (layer && layer->name() == name) {
                    present = true;
                    break;
                }
            }
            if (!present) {
                local->addLayerWithId(
                    treeLayerId(family, generation), name,
                    LayerRendererType::Solid);
            }
        }
    }
}

void MyApp::ensureLisbonLayers(Scene& scene) {
    auto* local = dynamic_cast<LocalScene*>(&scene);
    if (!local) return;
    // Landmarks keep ids 12..16 and are appended before the scene forest so
    // the nine forest roots are the trailing root entries. The visibility
    // gate can then trim the root count when the camera is outside the groves.
    struct LandmarkLayer {
        Layer::Id id;
        const char* name;
    };
    constexpr LandmarkLayer kLayers[] = {
        {12, LisbonLoader::kCristoReiLayerName},
        {13, LisbonLoader::kBridgeLayerName},
        {14, LisbonLoader::kCasteloLayerName},
        {15, LisbonLoader::kAquedutoLayerName},
        {16, LisbonLoader::kPadraoLayerName},
    };
    for (const LandmarkLayer& def : kLayers) {
        bool present = false;
        for (size_t i = 0; i < local->layerCount(); ++i) {
            const Layer* layer = local->layerAt(i);
            if (layer && layer->name() == def.name) {
                present = true;
                break;
            }
        }
        if (!present) {
            if (local->addLayerWithId(def.id, def.name,
                                      LayerRendererType::Solid) == nullptr) {
                std::cerr << "[MyApp] Lisbon landmark layer '" << def.name
                          << "' could not take id " << def.id
                          << " (already in use)\n";
            }
        }
    }
}

void MyApp::tabCreated(scene::SceneTab& tab) {
    // Only terrain scenes adopt the app-global synthetic forest. Madeira is a
    // real-world crop, and the isolated test/music/pattern scenes keep their
    // small raymarch tables (the nine extra roots otherwise dominate captures).
    if (!useRemote) installGlobalLayersForTab(tab);
}

void MyApp::pollGlobalTrees() {
    if (!globalTrees_) return;
    if (!globalTrees_->complete()) return;

    if (globalTreesPublishPending_) {
        globalTreesPublishPending_ = false;
        globalTreesRefreshPending_ = true;
        globalTrees_->publish();
        // Attaching impostors makes the hidden tree layers eligible for the
        // raymarch table (LocalScene keeps disabled layers only when they have
        // an impostor). Force the next table revision.
        markRaymarchWorldDirty();
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }

    if (!globalTreesRefreshPending_) return;
    if (sceneContentBusy()) return;
    if (!sceneRenderer || !sceneRenderer->treeImpostorRenderer ||
        !sceneRenderer->foliageRenderer) {
        return; // renderers finish later during boot
    }

    refreshTreeImpostorAssets();
    refreshTreeFoliageAssets();
    globalTreesRefreshPending_ = false;
}

void MyApp::repopulateLayer(Layer::Id layer) {
    if (!world || !sceneRenderer) return;
    // S2: re-emitting walks the octree; wait for the content build to finish.
    if (sceneContentLoading()) return;
    Scene& scene = world->activeScene();
    Layer* layerPtr = scene.findLayer(layer);
    if (!layerPtr || !layerPtr->enabled()) return;
    // Global tree layers are rendered by the raymarch table; their octrees
    // were stamped with no chunk collectors, so there is nothing to re-emit.
    if (layerPtr->isGlobal()) return;
    // Landmark layers (Cristo Rei, Ponte 25 de Abril, Castelo de São Jorge,
    // Aqueduto das Águas Livres, Padrão dos Descobrimentos) use the same
    // near/far raymarch+impostor path and are stamped without chunk collectors.
    if (layerPtr->impostor()) return;
    ensureLayerHandlers();
    // The GPU slots were freed; the octree still holds the data but the
    // tessellation dedup cache considers it up-to-date, so invalidate first
    // (otherwise the re-emit below is skipped as a no-op).
    scene.invalidateTessellationCache(*layerPtr);
    Octree::OctreeNodeDataHandler updateHandler;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        if (layer < 0 || static_cast<size_t>(layer) >= collectors.size() || !collectors[layer])
            return;
        updateHandler = collectors[layer]->updateHandler;
    }
    scene.reemitLayer(*layerPtr, updateHandler);
    // Dispatch on a worker thread (same pattern as startTessellationThreads):
    // the collector replay enqueues tessellation onto the layer's gen pool
    // and returns quickly; the main thread uploads results progressively.
    // Detached: dispatchLayerEvents only holds shared_ptr copies, so a
    // concurrent add/remove cannot free anything under it.
    std::thread([this, layer]() { dispatchLayerEvents(layer); }).detach();
}

void MyApp::applyDebugOverlaySettings() {
    if (!world || !sceneRenderer) return;
    // The controller suppresses the octree walk while the content worker owns
    // the trees.
    debugOverlay_.update(*world, *sceneRenderer, settings, sceneContentLoading());
}

// Builds (once) the GPU droplet simulation + renderer for the active scene.
//
// The collision table is the cropped octree SDF region: the same node layout
// the GPU topology pass consumes (entry 0 = world root, corner samples with
// INFINITY sentinels, children indices), so a droplet collides with the
// identical trilinear SDF the terrain mesh is generated from. Rendering and
// physics are independent: this table is never rebuilt because the render LoD
// or the droplet's render settings change, only when the scene changes.
void MyApp::ensureDroplets() {
    if (!world) return;
    droplets_.ensure(this, *world, settings);
}

bool MyApp::gpuBusy() const {
    return contentStreaming_.load(std::memory_order_acquire) ||
           sceneDispatchRunning_.load(std::memory_order_acquire);
}

void MyApp::attachTerrainListener(scene::SceneTab* tab) {
    detachTerrainListener();
    if (!tab || useRemote) return;
    SceneLoaderCallback* loader = tab->loader();
    IEventHandler* handler = loader ? loader->eventHandler() : nullptr;
    if (!handler) return;

    // The host may have rebuilt its change collectors since the loader was
    // built (tab switch). Rebinding keeps the listener's stamped terrain
    // feeding the live collector instead of a destroyed one.
    std::vector<Octree::OctreeNodeDataHandler> updateHandlers;
    std::vector<Octree::OctreeNodeDataHandler> deleteHandlers;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        updateHandlers.reserve(collectors.size());
        deleteHandlers.reserve(collectors.size());
        for (const auto& collector : collectors) {
            if (!collector) continue;
            updateHandlers.push_back(collector->updateHandler);
            deleteHandlers.push_back(collector->deleteHandler);
        }
    }
    loader->rebindEventHandlers(updateHandlers, deleteHandlers);

    terrainEventHandler_ = handler;
    eventManager.subscribe(handler);
    // The listener should see the current pose even if the camera has not
    // moved since the tab was activated.
    hasPublishedCameraPosition_ = false;
}

void MyApp::detachTerrainListener() {
    if (terrainEventHandler_) {
        eventManager.unsubscribe(terrainEventHandler_);
        terrainEventHandler_ = nullptr;
    }
    hasPublishedCameraPosition_ = false;
}

void MyApp::publishCameraMovedEvent() {
    if (!terrainEventHandler_) return;
    const glm::vec3 position = camera.getPosition();
    if (hasPublishedCameraPosition_) {
        const glm::vec3 delta = position - lastPublishedCameraPosition_;
        if (glm::dot(delta, delta) < 1.0e-6f) return;
    }
    lastPublishedCameraPosition_ = position;
    hasPublishedCameraPosition_ = true;
    eventManager.publish(std::make_shared<CameraMovedEvent>(position));
}

void MyApp::processTerrainListenerWork() {
    if (!world || useRemote || sceneContentLoading()) return;
    if (!terrainEventHandler_) return;
    scene::SceneTab* tab = activeSceneTab();
    SceneLoaderCallback* loader = tab ? tab->loader() : nullptr;
    if (!loader || !loader->hasPendingEvents()) return;

    // The layer list is editable. If the opaque layer the loader built into was
    // removed, its octree is retired: never apply live terrain to it.
    Octree* targetOctree = loader->eventLayerOctree();
    Layer* targetLayer = world->activeScene().layerAt(0);
    if (!targetOctree || !targetLayer || targetLayer->octree() != targetOctree) {
        detachTerrainListener();
        return;
    }

    const std::vector<size_t> layers = loader->processPendingEvents();
    for (size_t index : layers) {
        if (Layer* layer = world->activeScene().layerAt(index)) {
            dispatchLayerEvents(layer->id());
        }
    }
    if (!layers.empty()) {
        // The SDF raymarch table walks the octree; rebuild it on the next
        // update so the newly generated surface appears in the same frame
        // slot that is safe to update (postSubmit runs after present). The
        // listener has no useful bounds for the expanded map, so the affected
        // layer is rebuilt as a whole slice (still cheaper than every layer).
        if (world) {
            for (size_t index : layers) {
                if (const Layer* layer = world->activeScene().layerAt(index)) {
                    markRaymarchWholeLayerDirty(layer->id());
                }
            }
        }
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }
}

void MyApp::prepareContentLoad(scene::SceneTab& tab) {
    // The loader that owns the outgoing listener is about to be replaced.
    detachTerrainListener();
    if (useRemote) {
        std::cout << "[MyApp] local content load ignored in remote mode\n";
        return;
    }
    world = &tab.world();
    if (sceneRenderer) sceneRenderer->setWorld(world);
    // The loader camera pose was applied before this hook; re-anchor an
    // active deterministic benchmark path to the new scene.
    benchCamera_.rebaseIfActive(camera);

    const scene::SceneType* type = sceneManager_
        ? sceneManager_->typeFor(tab) : nullptr;
    configureSecondaryPatternMaterials(type != nullptr && type->musicReactive);
    selectedTestShape_ = tab.testShape();
    installGlobalLayersForTab(tab);
    // Lisbon landmarks go in first; the scene forest is appended last so its
    // nine roots can be trimmed from the raymarch root count as a tail.
    if (type != nullptr && type->id == scene::kLisbonType)
        ensureLisbonLayers(tab.world().scene());
    if (type != nullptr && type->sceneForest)
        ensureSceneForestLayers(tab.world().scene());

    // Main-thread reset: joins old workers, waits the GPU, clears meshes and
    // resets the CPU trees. Nothing below this point touches Vulkan.
    resetSceneState();
    ensureLayerHandlers();
    if (layersWidget) layersWidget->setAllowStructureEdit(false);
}

void MyApp::prepareLoadOptions(scene::LoadOptions& options) {
    options.videoBrushIndex = videoCubeMaterialIndex;
    options.sdfGivenBrushIndex = sdfGivenMaterialIndex;
    options.patternMaterialBase = patternMaterialBase_;
    options.foliage = settings.foliage;
    options.treeCache = biomeTreeCache_;
    // The tree editor snapshot is the UI source of truth for a Test build
    // (the tab's copy is restored on tab switches, which keeps this in sync).
    options.treeParams = treeParams_;
}

scene::LoadContext MyApp::makeLoadContext(scene::SceneTab& tab) {
    scene::LoadContext context;
    Scene& scene = tab.world().scene();
    const size_t layerCount = scene.layerCount();
    context.updateHandlers.reserve(layerCount);
    context.deleteHandlers.reserve(layerCount);
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (size_t i = 0; i < layerCount; ++i) {
            const Layer* layer = scene.layerAt(i);
            const Layer::Id id = layer ? layer->id() : -1;
            if (id >= 0 && static_cast<size_t>(id) < collectors.size() &&
                collectors[static_cast<size_t>(id)]) {
                context.updateHandlers.push_back(
                    collectors[static_cast<size_t>(id)]->updateHandler);
                context.deleteHandlers.push_back(
                    collectors[static_cast<size_t>(id)]->deleteHandler);
            } else {
                // Keep the handler vector positional even for a layer whose
                // collector is temporarily missing (e.g. a removed/readded
                // id); the loader must never index a shorter vector.
                context.updateHandlers.emplace_back(
                    [](const OctreeNodeData&) {});
                context.deleteHandlers.emplace_back(
                    [](const OctreeNodeData&) {});
            }
        }
    }
    context.videoBrushIndex = videoCubeMaterialIndex;
    context.sdfGivenBrushIndex = sdfGivenMaterialIndex;
    context.patternMaterialBase = patternMaterialBase_;
    context.settings = &settings;
    return context;
}

void MyApp::prepareTabSwitch(scene::SceneTab& from, scene::SceneTab& to) {
    (void)to;
    // The outgoing tab's loader-owned listener must not observe events while
    // the renderer is being rebound to another scene.
    detachTerrainListener();
    if (useRemote) {
        std::cout << "[MyApp] scene tabs are local-only in remote mode\n";
        return;
    }
    if (sceneProcessThread.joinable()) sceneProcessThread.join();
    sceneDispatchRunning_.store(false);
    stopRemoteDispatch();
    if (sceneServer) {
        sceneServer->stop();
        sceneServer.reset();
    }
    waitForRaymarchBuild();
    waitForFrameFences();
    waitForAllPendingCommandBuffers();
    processPendingCommandBuffers();

    if (sceneRenderer) {
        {
            // Drop queued uploads from the outgoing tab: entries carry only a
            // Layer::Id and a node copy, so they would otherwise publish into
            // the activated tab's slots.
            std::lock_guard<std::mutex> lock(sceneRenderer->pendingMeshMutex);
            sceneRenderer->pendingMeshQueue.clear();
        }
        if (sceneRenderer->octreeRaymarchRenderer) {
            raymarchTable_.clear();
            raymarchTableView_.reset();
            impostorRealVisible_.clear();
            for (uint32_t f = 0; f < MAX_FRAMES_IN_FLIGHT; ++f)
                sceneRenderer->octreeRaymarchRenderer->upload(f, raymarchTable_);
        }
        if (sceneRenderer->treeImpostorRenderer)
            sceneRenderer->treeImpostorRenderer->clearAll(this);
        if (sceneRenderer->foliageRenderer)
            sceneRenderer->foliageRenderer->clearInstances(this);
        foliageAssetSignature_ = 0;
        sceneRenderer->removeAllMeshes();
        if (sceneRenderer->debugCubeRenderer) sceneRenderer->debugCubeRenderer->clearCubes();
        if (sceneRenderer->debugSDFRenderer) sceneRenderer->debugSDFRenderer->clearCubes();
        if (sceneRenderer->vegetationRenderer) sceneRenderer->vegetationRenderer->clearAllInstances();
        if (sceneRenderer->sdfRenderer) sceneRenderer->sdfRenderer->clearLava();
    }
    from.world().chunkManager().removeAll();
    droplets_.destroy(this);
}

// ── Multi-scene tiled window workspace ────────────────────────────────────
// Each open pane has its own SceneViewRenderer so terrain and sky for every
// visible scene are marched in the same frame. The tab bar stays the switcher:
// minimizing a pane removes it from the tiled layout but keeps its SceneTab.

int MyApp::sceneTabIndex(const scene::SceneTab* tab) const {
    if (!sceneManager_ || !tab) return -1;
    for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
        if (sceneManager_->tabAt(i) == tab) return static_cast<int>(i);
    }
    return -1;
}

scene::SceneTab* MyApp::activeSceneTab() {
    if (!sceneManager_ || sceneManager_->tabCount() == 0) return nullptr;
    return sceneManager_->tabAt(sceneManager_->activeIndex());
}

MyApp::SceneViewState* MyApp::findSceneView(const scene::SceneTab* tab) {
    for (auto& state : sceneViewStates_) {
        if (state && state->tab == tab) return state.get();
    }
    return nullptr;
}

MyApp::SceneViewState* MyApp::ensureSceneView(const scene::SceneTab* tab) {
    if (!tab) return nullptr;
    if (SceneViewState* existing = findSceneView(tab)) return existing;
    auto state = std::make_unique<SceneViewState>();
    state->tab = tab;
    sceneViewStates_.push_back(std::move(state));
    return sceneViewStates_.back().get();
}

void MyApp::recreateSceneViewTextures(SceneViewState& view) {
    if (!view.renderer || !ImGui::GetCurrentContext()) return;
    std::array<ImTextureID, SceneViewRenderer::FRAMES> textures{};
    for (uint32_t fi = 0; fi < SceneViewRenderer::FRAMES; ++fi) {
        VkImageView image = view.renderer->finalView(fi);
        if (image == VK_NULL_HANDLE) continue;
        textures[fi] = reinterpret_cast<ImTextureID>(ImGui_ImplVulkan_AddTexture(
            view.renderer->sampler(), image,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL));
    }
    view.textures = textures;
}

void MyApp::destroySceneView(SceneViewState& view) {
    // ImGui texture removal frees descriptor sets that the last scene-view
    // command buffer may still reference; this is the pane teardown exception.
    if (view.renderer) deviceWaitIdle();
    if (ImGui::GetCurrentContext()) {
        for (ImTextureID& tex : view.textures) {
            if (tex != 0) {
                ImGui_ImplVulkan_RemoveTexture(
                    reinterpret_cast<VkDescriptorSet>(tex));
                tex = 0;
            }
        }
    }
    if (view.renderer) {
        view.renderer->cleanup(this);
        view.renderer.reset();
    }
    view.targetW = view.targetH = 0;
    view.tableReady = false;
}

void MyApp::destroyAllSceneViews() {
    for (auto& state : sceneViewStates_) {
        if (state) destroySceneView(*state);
    }
    sceneViewStates_.clear();
    frameSceneViews_.clear();
    sceneWindowLeaves_.clear();
    sceneWindowHandles_.clear();
    sceneWindowLayout_ = scene::SceneWindowLayout{};
}

void MyApp::openSceneWindow(const scene::SceneTab* tab) {
    if (!tab) return;
    sceneWindowLayout_.open(tab);
    ensureSceneView(tab);
    sceneWindowLayout_.focus(tab);
    const int index = sceneTabIndex(tab);
    if (index >= 0 && static_cast<size_t>(index) != sceneManager_->activeIndex())
        sceneManager_->requestSwitch(static_cast<size_t>(index));
}

void MyApp::minimizeSceneWindow(const scene::SceneTab* tab) {
    if (!tab) return;
    sceneWindowLayout_.close(tab);
    for (auto it = sceneViewStates_.begin(); it != sceneViewStates_.end(); ++it) {
        if (*it && (*it)->tab == tab) {
            SceneViewRenderer* renderer = (*it)->renderer.get();
            destroySceneView(**it);
            sceneViewStates_.erase(it);
            if (renderer) {
                frameSceneViews_.erase(
                    std::remove(frameSceneViews_.begin(), frameSceneViews_.end(),
                                renderer),
                    frameSceneViews_.end());
            }
            break;
        }
    }
    if (sceneWindowLayout_.empty()) {
        frameSceneViews_.clear();
        return;
    }
    const scene::SceneTab* focused = sceneWindowLayout_.focused();
    const int index = sceneTabIndex(focused);
    if (index >= 0 && static_cast<size_t>(index) != sceneManager_->activeIndex())
        sceneManager_->requestSwitch(static_cast<size_t>(index));
}

void MyApp::closeAllSceneWindows() {
    const std::vector<const scene::SceneTab*> open = sceneWindowLayout_.tabs();
    for (const scene::SceneTab* tab : open) minimizeSceneWindow(tab);
}

void MyApp::tileAllSceneWindows() {
    if (!sceneManager_) return;
    std::vector<const scene::SceneTab*> tabs;
    tabs.reserve(sceneManager_->tabCount());
    for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
        if (const scene::SceneTab* tab = sceneManager_->tabAt(i)) tabs.push_back(tab);
    }
    if (tabs.empty()) return;
    sceneWindowLayout_.openAll(tabs);
    for (const scene::SceneTab* tab : tabs) ensureSceneView(tab);
    const scene::SceneTab* focused = activeSceneTab();
    if (focused && sceneWindowLayout_.contains(focused))
        sceneWindowLayout_.focus(focused);
}

void MyApp::pruneSceneWindows() {
    if (!sceneManager_) {
        destroyAllSceneViews();
        return;
    }
    const auto valid = [this](const scene::SceneTab* tab) {
        return sceneTabIndex(tab) >= 0;
    };
    sceneWindowLayout_.prune(valid);
    bool removed = false;
    for (auto it = sceneViewStates_.begin(); it != sceneViewStates_.end();) {
        if (!*it || !valid((*it)->tab)) {
            if (*it) destroySceneView(**it);
            it = sceneViewStates_.erase(it);
            removed = true;
        } else {
            ++it;
        }
    }
    if (removed) frameSceneViews_.clear();
    if (sceneWindowLayout_.empty()) frameSceneViews_.clear();
}

void MyApp::layoutSceneWindows() {
    sceneWindowLeaves_.clear();
    sceneWindowHandles_.clear();
    if (sceneWindowLayout_.empty()) return;

    const ImGuiIO& io = ImGui::GetIO();
    scene::SceneWindowLayout::Rect area;
    area.x = 0.0f;
    area.y = sceneWorkspaceTop_;
    area.w = io.DisplaySize.x;
    area.h = std::max(0.0f, io.DisplaySize.y - sceneWorkspaceTop_);
    if (area.w < 32.0f || area.h < 32.0f) return;

    sceneWindowLayout_.layout(area, sceneWindowLeaves_, sceneWindowHandles_);

    const float scaleX = static_cast<float>(getWidth()) /
                         std::max(io.DisplaySize.x, 1.0f);
    const float scaleY = static_cast<float>(getHeight()) /
                         std::max(io.DisplaySize.y, 1.0f);
    constexpr float kHeader = 24.0f;
    const double now = glfwGetTime();
    for (auto& [tab, rect] : sceneWindowLeaves_) {
        SceneViewState* view = ensureSceneView(tab);
        if (!view) continue;
        const float contentH = std::max(0.0f, rect.h - kHeader);
        const uint32_t wantW = static_cast<uint32_t>(std::clamp(
            std::lround(rect.w * scaleX), 64L, 4096L));
        const uint32_t wantH = static_cast<uint32_t>(std::clamp(
            std::lround(contentH * scaleY), 64L, 4096L));
        if (wantW != view->desiredW || wantH != view->desiredH) {
            view->desiredW = wantW;
            view->desiredH = wantH;
            view->desiredSince = now;
        }
    }
}

void MyApp::updateSceneViewRenderers() {
    if (!sceneRenderer || !sceneDescriptorLayout) return;

    const uint32_t textureVersion = textureArrayManager.getVersion();
    if (textureVersion != sceneViewTextureVersion_) {
        sceneViewTextureVersion_ = textureVersion;
        // Freeing/recreating the per-pane sets requires every command buffer
        // that referenced them to be complete. The texture-array rebuild is the
        // documented major-rebuild exception, so use the device-wide drain
        // here; the interactive scene-view paths do not take this branch.
        deviceWaitIdle();
        for (auto& state : sceneViewStates_) {
            if (state && state->renderer)
                state->renderer->refreshSceneBindings(this);
        }
    }

    frameSceneViews_.clear();
    const scene::SceneTab* active = activeSceneTab();
    const double now = glfwGetTime();
    for (auto& statePtr : sceneViewStates_) {
        SceneViewState& state = *statePtr;
        if (!state.tab) continue;
        if (!state.renderer) {
            state.renderer = std::make_unique<SceneViewRenderer>();
            state.renderer->init(this, sceneDescriptorLayout.get());
        }
        if (!state.renderer) continue;
        const int writableIndex = sceneTabIndex(state.tab);
        scene::SceneTab* writableTab = writableIndex >= 0
            ? sceneManager_->tabAt(static_cast<size_t>(writableIndex)) : nullptr;

        // ---- CPU node table ------------------------------------------------
        if (writableTab && writableTab->contentReady() && !sceneContentLoading()) {
            if (state.tab == active && raymarchTable_.version != 0 &&
                raymarchTable_.version != state.sourceTableVersion) {
                if (!raymarchTable_.nodes.empty() && !raymarchTable_.layerRoots.empty()) {
                    if (!raymarchTableView_ ||
                        raymarchTableView_->version != raymarchTable_.version) {
                        raymarchTableView_ =
                            std::make_shared<OctreeRaymarchTable>(raymarchTable_);
                        std::cout << "[SceneView] sharing raymarch revision "
                                  << raymarchTable_.version << " across "
                                  << sceneViewStates_.size() << " pane state(s)"
                                  << std::endl;
                    }
                    state.renderer->setTable(raymarchTableView_,
                                              raymarchTable_.version);
                    state.tableReady = true;
                    state.sourceTableVersion = raymarchTable_.version;
                }
            } else if (!state.tableReady) {
                OctreeRaymarchTable built;
                if (writableTab->world().activeScene().buildRaymarchTable(
                        built, state.renderer->maxNodes())) {
                    if (!built.nodes.empty() && !built.layerRoots.empty()) {
                        built.version = ++sceneViewTableVersion_;
                        auto shared = std::make_shared<OctreeRaymarchTable>(
                            std::move(built));
                        state.renderer->setTable(shared, shared->version);
                    }
                    // Empty/remote scenes are final too: stop retrying the
                    // build every frame. The view composites sky only.
                    state.tableReady = true;
                    state.sourceTableVersion = 0;
                }
            }
        }

        // ---- Target size (debounced while a splitter is dragged) -----------
        if (state.renderer && state.desiredW >= 16 && state.desiredH >= 16) {
            const bool initial = state.targetW == 0 || state.targetH == 0;
            const bool changed = state.desiredW != state.targetW ||
                                 state.desiredH != state.targetH;
            if (changed && (initial || now - state.desiredSince >= 0.18)) {
                // Remove ImGui descriptors while the old images still exist;
                // resize() waits for the frame fences before destroying them.
                if (ImGui::GetCurrentContext()) {
                    for (ImTextureID& tex : state.textures) {
                        if (tex != 0) {
                            ImGui_ImplVulkan_RemoveTexture(
                                reinterpret_cast<VkDescriptorSet>(tex));
                            tex = 0;
                        }
                    }
                }
                state.renderer->resize(this, state.desiredW, state.desiredH);
                state.targetW = state.renderer->width();
                state.targetH = state.renderer->height();
                recreateSceneViewTextures(state);
            }
        }

        if (state.renderer && state.renderer->ready() && state.tableReady &&
            state.textures[0] != 0)
            frameSceneViews_.push_back(state.renderer.get());
    }
}

void MyApp::prepareSceneViewFrame(uint32_t frameIdx) {
    if (frameSceneViews_.empty()) return;
    const scene::SceneTab* active = activeSceneTab();
    for (auto& statePtr : sceneViewStates_) {
        SceneViewState& state = *statePtr;
        if (!state.renderer || !state.tableReady) continue;
        if (std::find(frameSceneViews_.begin(), frameSceneViews_.end(),
                      state.renderer.get()) == frameSceneViews_.end())
            continue;
        const bool isActive = state.tab == active;
        const Camera& viewCamera = isActive ? camera : state.tab->camera();
        const float aspect = static_cast<float>(state.renderer->width()) /
                             std::max(1u, state.renderer->height());
        glm::mat4 projection = glm::perspective(
            glm::radians(60.0f), aspect, settings.nearPlane, settings.farPlane);
        projection[1][1] *= -1.0f;
        const glm::mat4 viewProj = projection * viewCamera.getViewMatrix();
        state.renderer->writeFrameUbo(frameIdx, uboStatic, viewProj,
                                      viewCamera.getPosition());
        state.renderer->uploadTable(frameIdx);
    }
}

void MyApp::renderSceneWindowsUi() {
    scenePaneCameraHover_ = false;
    if (sceneWindowLeaves_.empty()) return;
    const uint32_t frameIdx = getCurrentFrame() % SceneViewRenderer::FRAMES;
    constexpr float kHeader = 24.0f;

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    for (const auto& [tab, rect] : sceneWindowLeaves_) {
        const int index = sceneTabIndex(tab);
        if (index < 0) continue;
        char windowId[64];
        std::snprintf(windowId, sizeof(windowId), "###sceneWindow%d", index);
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoScrollWithMouse |
            ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::SetNextWindowPos(ImVec2(rect.x, rect.y));
        ImGui::SetNextWindowSize(ImVec2(rect.w, rect.h));
        ImGui::Begin(windowId, nullptr, flags);

        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            ImGui::IsMouseClicked(0)) {
            sceneWindowLayout_.focus(tab);
            if (static_cast<size_t>(index) != sceneManager_->activeIndex())
                sceneManager_->requestSwitch(static_cast<size_t>(index));
        }

        char headerId[80];
        std::snprintf(headerId, sizeof(headerId), "###sceneWindowHeader%d", index);
        ImGui::BeginChild(headerId, ImVec2(0.0f, kHeader), false,
                          ImGuiWindowFlags_NoScrollbar |
                          ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(tab->name().c_str());

        const float buttonWidth = 24.0f;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(),
                                 ImGui::GetWindowWidth() - buttonWidth * 3.0f - 10.0f));
        char minimizeId[48];
        char maximizeId[48];
        char closeId[48];
        std::snprintf(minimizeId, sizeof(minimizeId), "_##min%d", index);
        std::snprintf(maximizeId, sizeof(maximizeId), "[]##max%d", index);
        std::snprintf(closeId, sizeof(closeId), "x##close%d", index);
        if (ImGui::SmallButton(minimizeId)) {
            ImGui::EndChild();
            ImGui::End();
            minimizeSceneWindow(tab);
            ImGui::PopStyleVar(3);
            return;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Minimize to the tab switcher");
        ImGui::SameLine();
        const bool maximized = sceneWindowLayout_.isMaximized(tab);
        if (ImGui::SmallButton(maximized ? "[]##restore" : maximizeId)) {
            sceneWindowLayout_.maximize(maximized ? nullptr : tab);
            if (!maximized && static_cast<size_t>(index) != sceneManager_->activeIndex())
                sceneManager_->requestSwitch(static_cast<size_t>(index));
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip(maximized ? "Restore the tiled layout"
                                        : "Maximize this scene");
        ImGui::SameLine();
        if (ImGui::SmallButton(closeId)) {
            ImGui::EndChild();
            ImGui::End();
            const int closeIndex = sceneTabIndex(tab);
            minimizeSceneWindow(tab);
            if (closeIndex >= 0 && sceneManager_ && sceneManager_->tabCount() > 1)
                sceneManager_->requestClose(static_cast<size_t>(closeIndex));
            ImGui::PopStyleVar(3);
            return;
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Close this scene");
        ImGui::EndChild();

        SceneViewState* view = findSceneView(tab);
        const ImVec2 avail = ImGui::GetContentRegionAvail();
        const ImVec2 imageMin = ImGui::GetCursorScreenPos();
        const ImVec2 imageMax(imageMin.x + avail.x, imageMin.y + avail.y);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) &&
            mouse.x >= imageMin.x && mouse.x < imageMax.x &&
            mouse.y >= imageMin.y && mouse.y < imageMax.y &&
            !ImGui::IsAnyItemActive()) {
            scenePaneCameraHover_ = true;
        }
        if (view && view->textures[frameIdx] != 0 && avail.x > 0.0f && avail.y > 0.0f) {
            ImGui::Image(view->textures[frameIdx], avail);
        } else {
            ImGui::Dummy(avail);
            if (avail.x > 20.0f && avail.y > 20.0f) {
                ImGui::GetWindowDrawList()->AddText(
                    ImGui::GetCursorScreenPos(), IM_COL32(180, 180, 180, 255),
                    "scene view loading...");
            }
        }

        if (sceneWindowLayout_.focused() == tab) {
            ImGui::GetWindowDrawList()->AddRect(
                ImVec2(rect.x, rect.y),
                ImVec2(rect.x + rect.w, rect.y + rect.h),
                IM_COL32(90, 170, 255, 220), 0.0f, 0, 1.5f);
        }
        ImGui::End();
    }
    ImGui::PopStyleVar(3);

    // Splitter handles: tiny input-only windows, one per divider, so the rest
    // of the pane area keeps receiving scene focuses.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
    for (const scene::SceneWindowLayout::SplitHandle& handle : sceneWindowHandles_) {
        char id[48];
        std::snprintf(id, sizeof(id), "###sceneSplit%d", handle.id);
        const ImGuiWindowFlags flags =
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
            ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar |
            ImGuiWindowFlags_NoFocusOnAppearing;
        ImGui::SetNextWindowPos(ImVec2(handle.rect.x, handle.rect.y));
        ImGui::SetNextWindowSize(ImVec2(handle.rect.w, handle.rect.h));
        ImGui::Begin(id, nullptr, flags);
        ImGui::InvisibleButton("##grab", ImVec2(handle.rect.w, handle.rect.h));
        if (ImGui::IsItemHovered())
            ImGui::SetMouseCursor(handle.vertical ? ImGuiMouseCursor_ResizeEW
                                                  : ImGuiMouseCursor_ResizeNS);
        if (ImGui::IsItemActive() && ImGui::IsMouseDown(0)) {
            const ImVec2 mouse = ImGui::GetIO().MousePos;
            sceneWindowLayout_.dragHandle(handle.id, mouse.x, mouse.y);
        }
        ImGui::End();
    }
    ImGui::PopStyleVar(2);
}

void MyApp::selectTestShape(TestShape shape) {
    const TestShape previous = sceneManager_
        ? sceneManager_->activeTab().testShape() : selectedTestShape_;
    selectedTestShape_ = shape;
    const tree::TreePreset preset = treePresetForShape(shape);
    const bool treeShape = isTreeShape(shape);

    if (treeShape && preset != tree::TreePreset::Generic &&
        preset != tree::TreePreset::Count && shape != previous) {
        // Entering a paper archetype seeds its tuned parameters. The widget
        // then owns those values and can be edited freely.
        treeParams_ = tree::treePresetParameters(preset);
        if (treeWidget) treeWidget->setParams(treeParams_);
    } else if (treeWidget) {
        // The tree editor's local snapshot is the freshest source for a Test
        // build (the tab copy is only written when an edit is applied).
        treeParams_ = treeWidget->params();
    }
    if (testSceneWidget) testSceneWidget->setSelected(shape);
    if (sceneManager_) sceneManager_->requestTestShape(shape, treeParams_);
    if (treeWidget) {
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(treeShape && preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        if (treeShape && !treeWidget->isVisible()) treeWidget->show();
    }
}

void MyApp::finishTabSwitch(scene::SceneTab& to) {
    world = &to.world();
    installGlobalLayersForTab(to);
    sceneRenderer->setWorld(world);
    world->setActiveScene(nullptr);
    useRemote = false;

    // The manager already swapped the shared camera value; the material slots
    // are app-global, so re-point them at this tab's scene type.
    const scene::SceneType* type = sceneManager_
        ? sceneManager_->typeFor(to) : nullptr;
    configureSecondaryPatternMaterials(type != nullptr && type->musicReactive);
    selectedTestShape_ = to.testShape();
    treeParams_ = to.treeParams();
    const bool testScene = type != nullptr && type->testShapePicker;
    contentChunksExpected_.store(0);
    contentStreaming_.store(false);

    // Force handler/collector rebuilds: the new scene's layer ids collide with
    // the outgoing scene's slots.
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        knownLayerIds_.clear();
        collectors.clear();
        layerAddHandlers.clear();
        layerRemoveHandlers.clear();
        brushHistories.clear();
    }
    raymarchSignaturePrimed_ = false;
    raymarchLayerSignature_ = 0;
    markRaymarchWorldDirty();
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;
    ensureLayerHandlers();
    syncLayers();
    // Re-subscribe the incoming tab's loader listener only after the new
    // collectors exist; attachTerrainListener rebinds its handler lambdas. A
    // tab whose content is still building is attached by contentLoadFinished.
    if (to.contentReady()) attachTerrainListener(&to);
    else detachTerrainListener();
    refreshTreeImpostorAssets();
    // Switching to an already-loaded tab has no contentLoadFinished callback;
    // rebuild the cards from the incoming tab's layer assets here.
    refreshTreeFoliageAssets();
    if (testSceneWidget) {
        testSceneWidget->setSelected(selectedTestShape_);
        testSceneWidget->setSceneActive(testScene);
        if (testScene && !testSceneWidget->isVisible()) testSceneWidget->show();
    }
    if (treeWidget) {
        const tree::TreePreset preset =
            treePresetForShape(selectedTestShape_);
        treeWidget->setParams(treeParams_);
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        treeWidget->setSceneActive(testScene);
        treeWidget->setTreeActive(testScene && isTreeShape(selectedTestShape_));
        if (testScene && isTreeShape(selectedTestShape_) &&
            !treeWidget->isVisible()) {
            treeWidget->show();
        }
    }

    // Re-publish the tab's CPU scene into the newly freed GPU slots. Dispatch
    // synchronously so no worker can still be reading the old world.
    if (to.contentReady()) {
        Scene& scene = world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            Layer* layer = scene.layerAt(i);
            if (!layer || !layer->enabled()) continue;
            if (layer->isGlobal()) continue; // raymarched; nothing to re-emit
            const Layer::Id id = layer->id();
            Octree::OctreeNodeDataHandler updateHandler;
            {
                std::lock_guard<std::mutex> lock(layersSyncMutex_);
                if (id < 0 || static_cast<size_t>(id) >= collectors.size() ||
                    !collectors[static_cast<size_t>(id)])
                    continue;
                updateHandler = collectors[static_cast<size_t>(id)]->updateHandler;
            }
            scene.invalidateTessellationCache(*layer);
            scene.reemitLayer(*layer, updateHandler);
            dispatchLayerEvents(id);
        }
        ensureDroplets();
    }
    startSceneServerIfEnabled();
}

void MyApp::startSceneServerIfEnabled() {
    if (!settings.serveScene || sceneServer || !world) return;
    if (auto* local = dynamic_cast<LocalScene*>(&world->activeScene())) {
        sceneServer = std::make_unique<SceneServer>(
            *local, static_cast<uint16_t>(std::clamp(settings.serveScenePort, 1024, 65535)));
        installAgentHandlers();
        try {
            sceneServer->start();
        } catch (const std::exception& e) {
            std::cerr << "[MyApp] scene server failed to start: " << e.what() << std::endl;
            sceneServer.reset();
            settings.serveScene = false;
        }
    } else {
        std::cerr << "[MyApp] scene server unavailable: the active scene is remote" << std::endl;
        settings.serveScene = false;
    }
}

void MyApp::contentLoadFinished(scene::SceneTab& tab, bool ok) {
    if (!ok) {
        contentStreaming_.store(false);
        std::cerr << "[MyApp] content load failed: "
                  << (sceneManager_ ? sceneManager_->contentError() : std::string())
                  << "\n";
        if (layersWidget) layersWidget->setAllowStructureEdit(!useRemote);
        return;
    }

    // A file load replaces the per-scene layer list; keep the app-global tree
    // layers present in non-Madeira tabs.
    installGlobalLayersForTab(tab);

    Settings loaded;
    if (sceneManager_ && sceneManager_->takeLoadedSettings(loaded)) {
        // Server lifecycle is owned by the running process, not by the scene
        // document: loading a file must never open a listener (or move it off
        // the port an agent is connected to) because the file happened to be
        // saved with the toggle on.
        const bool serveScene = settings.serveScene;
        const int serveScenePort = settings.serveScenePort;
        settings = loaded;
        settings.serveScene = serveScene;
        settings.serveScenePort = serveScenePort;
        // Explicit environment/CLI intent wins over any saved settings.
        if (const char* env = std::getenv("VULKAN_SERVE")) {
            if (env[0] != '0') settings.serveScene = true;
        }
        if (const char* env = std::getenv("VULKAN_SERVE_PORT")) {
            settings.serveScenePort = std::clamp(std::atoi(env), 1024, 65535);
        }
    }
    // Subscribe the loader's live listener only for the tab the renderer is
    // actually displaying. The loader is kept alive by SceneTab.
    if (sceneManager_ && sceneManager_->tabAt(sceneManager_->activeIndex()) == &tab) {
        attachTerrainListener(&tab);
    } else {
        detachTerrainListener();
    }

    selectedTestShape_ = tab.testShape();
    treeParams_ = tab.treeParams();

    // The TestScene is the single-object material/shape showcase. Keep the
    // deterministic view the headless captures use (VULKAN_TEST_SCENE_CLEAN):
    // the droplet rain and wind trails are world effects that cost far more
    // than the twenty-node test object itself, and a perforated CSG pattern
    // (the directional swept-sphere examples) exposes the droplets that the
    // solid sphere would otherwise occlude, roughly doubling a full-screen
    // frame. That could push the first rendered frame past the amdgpu watchdog
    // (device lost) even though the pattern itself now marches cheaply.
    // The widgets can re-enable any of these after the load.
    if (tab.typeId() == scene::kTestType) {
        settings.dropletsEnabled = false;
        settings.windParticlesEnabled = false;
        settings.vegetationEnabled = false;
        settings.cloudsEnabled = false;
    }

    // New octree content is the ONE geometry source now (terrain does not
    // mesh), so skip the debounce: the first post-load update rebuilds and
    // uploads the raymarch table immediately.
    markRaymarchWorldDirty();
    raymarchDirty_ = true;
    raymarchDirtyTime_ = 1.0f;

    size_t expected = 0;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        for (auto& c : collectors) {
            if (c) expected += c->size();
        }
    }
    contentChunksExpected_.store(
        static_cast<uint32_t>(std::min<size_t>(expected, UINT32_MAX)),
        std::memory_order_relaxed);

    const bool fromFile = sceneManager_ && sceneManager_->contentIsFile();
    // The loader attached any baked layer impostors during the background
    // build; mirror them on the GPU before the first frame that can draw.
    // Phase 0 L7: this synchronous mirror was previously outside every timer.
    const auto impostorUploadStart = std::chrono::steady_clock::now();
    refreshTreeImpostorAssets();
    const double impostorUploadMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - impostorUploadStart).count();
    std::cout << "[load] impostor upload " << impostorUploadMs << " ms"
              << std::endl;
    refreshTreeFoliageAssets();
    startSceneServerIfEnabled();
    startTessellationThreads(fromFile
        ? "[MyApp::loadSceneFromFile] Scene tessellation complete\n"
        : "[MyApp::generateMap] Scene chunk tessellation complete\n");

    ensureDroplets();
    contentStreaming_.store(contentChunksExpected_.load(std::memory_order_relaxed) > 0,
                            std::memory_order_relaxed);
    if (layersWidget) {
        layersWidget->setAllowStructureEdit(!useRemote &&
                                            !contentStreaming_.load());
    }

    if (testSceneWidget) {
        const scene::SceneType* type = sceneManager_
            ? sceneManager_->activeType() : nullptr;
        const bool testScene = type != nullptr && type->testShapePicker;
        testSceneWidget->setSelected(selectedTestShape_);
        testSceneWidget->setSceneActive(testScene);
        if (testScene && !testSceneWidget->isVisible()) testSceneWidget->show();
    }
    if (treeWidget) {
        const scene::SceneType* type = sceneManager_
            ? sceneManager_->activeType() : nullptr;
        const bool testScene = type != nullptr && type->testShapePicker;
        const tree::TreePreset preset =
            treePresetForShape(selectedTestShape_);
        treeWidget->setParams(treeParams_);
        treeWidget->setPreset(preset);
        treeWidget->setDefaults(preset != tree::TreePreset::Count
                                    ? tree::treePresetParameters(preset)
                                    : tree::TreeParameters{});
        treeWidget->setSceneActive(testScene);
        treeWidget->setTreeActive(testScene && isTreeShape(selectedTestShape_));
        if (testScene && isTreeShape(selectedTestShape_) &&
            !treeWidget->isVisible()) {
            treeWidget->show();
        }
    }

    if (sceneRenderer) sceneRenderer->logMemoryUtilization();
    std::cout << "[MyApp] content ready: expected chunk events="
              << contentChunksExpected_.load(std::memory_order_relaxed)
              << (fromFile ? " (file)" : " (generated)") << "\n";
}

void MyApp::configureSecondaryPatternMaterials(bool musicScene) {
    if (sceneMaterials_) sceneMaterials_->configurePatterns(musicScene);
    applyPatternTestOverrides();
    applyBlendTestOverrides();
}

void MyApp::applyPatternTestOverrides() {
    const size_t count = static_cast<size_t>(secondary_sdf::kCount - 1);
    if (patternMaterialBase_ + count > materials.size()) return;

    auto envFloat = [](const char* name, float fallback) {
        if (const char* v = std::getenv(name))
            return static_cast<float>(std::atof(v));
        return fallback;
    };
    const bool hasScale = std::getenv("VULKAN_PATTERN_SCALE") != nullptr;
    const bool hasRepeat = std::getenv("VULKAN_PATTERN_REPEAT") != nullptr;
    const bool hasIntensity = std::getenv("VULKAN_PATTERN_INTENSITY") != nullptr;
    const bool hasRadius = std::getenv("VULKAN_PATTERN_RADIUS") != nullptr;
    const bool hasHeight = std::getenv("VULKAN_PATTERN_HEIGHT") != nullptr;
    const bool hasTop = std::getenv("VULKAN_PATTERN_TOP_RADIUS") != nullptr;
    const bool hasVariation = std::getenv("VULKAN_PATTERN_VARIATION") != nullptr;
    const char* axisEnv = std::getenv("VULKAN_PATTERN_AXIS");
    const char* opEnv = std::getenv("VULKAN_SECONDARY_SDF_OP");
    const char* blendTargetEnv = std::getenv("VULKAN_PATTERN_BLEND_TARGET");
    const bool hasBlend = std::getenv("VULKAN_PATTERN_BLEND") != nullptr;
    const bool hasBlendEasing =
        std::getenv("VULKAN_PATTERN_BLEND_EASING") != nullptr;
    const bool hasBlendRamp =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP") != nullptr;
    const bool hasBlendRampOffset =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP_OFFSET") != nullptr;
    const bool hasBlendRampLength =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP_LENGTH") != nullptr;
    const bool hasTargetRadius =
        std::getenv("VULKAN_PATTERN_TARGET_RADIUS") != nullptr;
    const bool hasTargetHeight =
        std::getenv("VULKAN_PATTERN_TARGET_HEIGHT") != nullptr;
    const bool hasTargetTop =
        std::getenv("VULKAN_PATTERN_TARGET_TOP_RADIUS") != nullptr;
    const bool disableNewPrimitives =
        std::getenv("VULKAN_PATTERN_DISABLE_NEW") != nullptr;
    const bool disableStar =
        std::getenv("VULKAN_PATTERN_DISABLE_STAR") != nullptr;
    if (!hasScale && !hasRepeat && !hasIntensity && !hasRadius && !hasHeight &&
        !hasTop && !hasVariation && axisEnv == nullptr && opEnv == nullptr &&
        blendTargetEnv == nullptr && !hasBlend && !hasBlendEasing &&
        !hasBlendRamp && !hasBlendRampOffset && !hasBlendRampLength &&
        !hasTargetRadius && !hasTargetHeight && !hasTargetTop &&
        !disableNewPrimitives && !disableStar) {
        return;
    }

    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    bool axisValid = false;
    if (axisEnv) {
        float x = 0.0f, y = 1.0f, z = 0.0f;
        if (std::sscanf(axisEnv, "%f,%f,%f", &x, &y, &z) == 3 &&
            (x * x + y * y + z * z) > 1.0e-8f) {
            axis = glm::normalize(glm::vec3(x, y, z));
            axisValid = true;
        }
    }
    const int operation = opEnv ? std::clamp(std::atoi(opEnv), 0, 3) : -1;
    const int blendTarget = blendTargetEnv
        ? std::clamp(std::atoi(blendTargetEnv), 0, secondary_sdf::kCount - 1)
        : -1;

    for (size_t i = 0; i < count; ++i) {
        const size_t index = patternMaterialBase_ + i;
        MaterialProperties& m = materials[index];
        if (disableNewPrimitives &&
            i >= static_cast<size_t>(secondary_sdf::kSphere - 1)) {
            m.displacementPattern = secondary_sdf::kTexture;
            m.displacementStrength = 0.0f;
        }
        if (disableStar &&
            m.displacementPattern == secondary_sdf::kStarIcosahedron) {
            m.displacementPattern = secondary_sdf::kTexture;
            m.displacementStrength = 0.0f;
        }
        if (hasScale)
            m.displacementPatternDisplacement =
                std::max(0.0f, envFloat("VULKAN_PATTERN_SCALE", 4.0f));
        if (hasRepeat)
            m.displacementPatternRepeat =
                std::max(0.01f, envFloat("VULKAN_PATTERN_REPEAT", 48.0f));
        if (hasIntensity)
            m.displacementSegmentIntensity = std::clamp(
                envFloat("VULKAN_PATTERN_INTENSITY", 1.0f), 0.0f, 1.0f);
        if (secondary_sdf::isPrimitive(m.displacementPattern)) {
            if (hasRadius)
                m.displacementPatternRadius =
                    std::max(0.01f, envFloat("VULKAN_PATTERN_RADIUS", 16.0f));
            if (hasHeight)
                m.displacementPatternHeight =
                    std::max(0.01f, envFloat("VULKAN_PATTERN_HEIGHT", 36.0f));
            if (hasTop)
                m.displacementPatternTopRadius =
                    std::max(0.0f, envFloat("VULKAN_PATTERN_TOP_RADIUS", 0.0f));
            if (hasVariation)
                m.displacementPatternVariation = std::clamp(
                    envFloat("VULKAN_PATTERN_VARIATION", 0.15f), 0.0f, 1.0f);
            if (axisValid) {
                m.displacementPatternAxis = axis;
                m.displacementPatternAxisMode = 1;
            }
        }
        if (blendTarget >= 0 && secondary_sdf::isSolid(m.displacementPattern)) {
            if (secondary_sdf::isSolid(blendTarget)) {
                m.displacementPatternTarget = blendTarget;
                m.displacementPatternBlend = hasBlend
                    ? std::clamp(envFloat("VULKAN_PATTERN_BLEND", 0.5f),
                                 0.0f, 1.0f)
                    : 0.5f;
                if (hasBlendEasing)
                    m.displacementPatternBlendEasing = std::clamp(
                        envFloat("VULKAN_PATTERN_BLEND_EASING", 1.0f),
                        0.0f, 1.0f);
                if (hasBlendRamp)
                    m.displacementPatternBlendRamp = std::clamp(
                        envFloat("VULKAN_PATTERN_BLEND_RAMP", 0.0f),
                        0.0f, 1.0f);
                if (hasBlendRampOffset)
                    m.displacementPatternBlendRampOffset =
                        envFloat("VULKAN_PATTERN_BLEND_RAMP_OFFSET", 0.0f);
                if (hasBlendRampLength)
                    m.displacementPatternBlendRampLength = std::max(
                        envFloat("VULKAN_PATTERN_BLEND_RAMP_LENGTH", 0.0f),
                        0.0f);
                if (secondary_sdf::isPrimitive(blendTarget)) {
                    m.displacementPatternTargetRadius = hasTargetRadius
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_RADIUS",
                                            m.displacementPatternRadius), 0.01f)
                        : m.displacementPatternRadius;
                    m.displacementPatternTargetHeight = hasTargetHeight
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_HEIGHT",
                                            m.displacementPatternHeight), 0.01f)
                        : m.displacementPatternHeight;
                    m.displacementPatternTargetTopRadius = hasTargetTop
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_TOP_RADIUS",
                                            0.0f), 0.0f)
                        : m.displacementPatternTopRadius;
                } else {
                    m.displacementPatternTargetRadius = hasTargetRadius
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_RADIUS",
                                            m.displacementPatternRadius), 0.01f)
                        : m.displacementPatternRadius;
                    m.displacementPatternTargetHeight = m.displacementPatternHeight;
                    m.displacementPatternTargetTopRadius = 0.0f;
                }
            } else {
                m.displacementPatternTarget = 0;
                m.displacementPatternBlend = 0.0f;
            }
        }
        if (operation >= 0) {
            m.displacementPatternOperation =
                static_cast<SecondarySdfOperation>(operation);
        }
        materialManager.update(index, m, this);
    }
    std::cout << "[MyApp] pattern test overrides applied to " << count
              << " materials\n";
}

void MyApp::applyBlendTestOverrides() {
    if (std::getenv("VULKAN_BLEND_TEST") == nullptr) return;
    const size_t count = 5;
    if (patternMaterialBase_ + 8 + count > materials.size()) return;

    auto envFloat = [](const char* name, float fallback) {
        if (const char* v = std::getenv(name)) return static_cast<float>(std::atof(v));
        return fallback;
    };
    auto envInt = [](const char* name, int fallback) {
        if (const char* v = std::getenv(name)) return std::atoi(v);
        return fallback;
    };

    const int source = std::clamp(envInt("VULKAN_BLEND_TEST_SOURCE",
                                         secondary_sdf::kSphere),
                                  secondary_sdf::kTetrahedron,
                                  secondary_sdf::kCylinder);
    const int target = std::clamp(envInt("VULKAN_BLEND_TEST_TARGET",
                                         secondary_sdf::kCylinder),
                                  0, secondary_sdf::kStarIcosahedron);
    const int operation = std::clamp(envInt("VULKAN_BLEND_TEST_OP", 2), 0, 3);
    const float repeat = std::max(envFloat("VULKAN_BLEND_TEST_REPEAT", 200.0f),
                                  1.0f);
    // The primary acceptance scene is a sphere at the blended envelope. The
    // source sphere can use its full radius; cone/cylinder targets use a
    // radius/height whose corners also sit on that envelope, so Intersection
    // displays the pure finite shape instead of a sphere-clipped version.
    const float sourceRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_SOURCE_RADIUS", 50.0f), 0.01f);
    const float sourceHeight = std::max(
        envFloat("VULKAN_BLEND_TEST_SOURCE_HEIGHT", 60.0f), 0.01f);
    const float targetRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_TARGET_RADIUS", 35.0f), 0.01f);
    const float targetHeight = std::max(
        envFloat("VULKAN_BLEND_TEST_TARGET_HEIGHT", 60.0f), 0.01f);
    const float solidRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_SOLID_RADIUS", 49.5f), 0.01f);
    const float ramp = std::clamp(envFloat("VULKAN_BLEND_TEST_RAMP", 0.0f),
                                  0.0f, 1.0f);
    const float rampLength = std::max(
        envFloat("VULKAN_BLEND_TEST_RAMP_LENGTH", repeat * 2.0f), 0.0f);
    const bool hasBlendValue =
        std::getenv("VULKAN_BLEND_TEST_BLEND") != nullptr;
    const float blendValue = std::clamp(
        envFloat("VULKAN_BLEND_TEST_BLEND", 0.5f), 0.0f, 1.0f);
    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    if (const char* a = std::getenv("VULKAN_BLEND_TEST_AXIS")) {
        float x = 0.0f, y = 1.0f, z = 0.0f;
        if (std::sscanf(a, "%f,%f,%f", &x, &y, &z) == 3 &&
            (x * x + y * y + z * z) > 1.0e-8f) {
            axis = glm::normalize(glm::vec3(x, y, z));
        }
    }

    for (size_t i = 0; i < count; ++i) {
        const size_t index = patternMaterialBase_ + 8 + i;
        MaterialProperties& m = materials[index];
        m.mappingMode = true;
        m.textureIndex = 6;
        m.voronoiGeometric = false;
        m.displacementPattern = source;
        m.displacementPatternTarget = target;
        m.displacementPatternBlend = hasBlendValue
            ? blendValue : static_cast<float>(i) * 0.25f;
        m.displacementPatternBlendEasing = 1.0f;
        m.displacementPatternBlendRamp = ramp;
        m.displacementPatternBlendRampOffset = 0.0f;
        m.displacementPatternBlendRampLength = rampLength;
        m.displacementPatternOperation =
            static_cast<SecondarySdfOperation>(operation);
        m.displacementPatternDisplacement = 4.0f;
        m.displacementPatternRepeat = repeat;
        const bool sourceAxial =
            source == secondary_sdf::kCone ||
            source == secondary_sdf::kCylinder;
        m.displacementPatternRadius = sourceAxial ? targetRadius : sourceRadius;
        m.displacementPatternHeight = sourceAxial ? targetHeight : sourceHeight;
        m.displacementPatternTopRadius = 0.0f;
        m.displacementPatternVariation = 0.0f;
        m.displacementPatternAxis = axis;
        m.displacementPatternAxisMode = 1;
        m.displacementPatternCaps = true;
        m.displacementPatternTargetRadius =
            secondary_sdf::isPrimitive(target) ? targetRadius : solidRadius;
        m.displacementPatternTargetHeight = targetHeight;
        m.displacementPatternTargetTopRadius = 0.0f;
        // Freeze the pattern lattice: age = max(brushPhase - segmentTime, 0)
        // is zero for any realistic application clock, so the five objects
        // sample exactly the same cell phase every frame.
        m.displacementSegmentTime = 1.0e9f;
        m.displacementSegmentVelocity = glm::vec3(0.0f);
        m.displacementSegmentIntensity = 1.0f;
        m.displacementStrength = 1.0f;
        materialManager.update(index, m, this);
    }
    std::cout << "[MyApp] blend test overrides: source="
              << secondary_sdf::name(source) << " target="
              << secondary_sdf::name(target) << " op=" << operation
              << " repeat=" << repeat << "\n";
}

void MyApp::applyMusicSceneAudio() {
    const scene::SceneType* type = sceneManager_
        ? sceneManager_->activeType() : nullptr;
    if (!type || !type->musicReactive || !mp3Widget || !sceneMaterials_) return;

    const AudioFeatures& af = mp3Widget->audioFeatures();
    scene::MusicAudioFrame frame;
    frame.playing = mp3Widget->musicPlaying() && af.valid;
    if (frame.playing) {
        frame.amplitude = af.amplitude;
        frame.bass = af.bassEnergy;
        frame.mid = af.midEnergy;
        frame.high = af.highEnergy;
        frame.beat = af.beatIntensity;
    }
    sceneMaterials_->updateMusic(frame);
}

void MyApp::loadRemoteScene() {
    if (!useRemote || !remoteScene) return;
    ensureLayerHandlers();
    // The loader callback is meaningless remotely (no local octree to build);
    // RemoteScene ignores it and replays the server snapshot instead.
    MainSceneLoader loader;
    std::vector<Octree::OctreeNodeDataHandler> ups, dels;
    {
        std::lock_guard<std::mutex> lock(layersSyncMutex_);
        ups.reserve(collectors.size());
        dels.reserve(collectors.size());
        for (auto& c : collectors) { ups.push_back(c->updateHandler); dels.push_back(c->deleteHandler); }
    }
    remoteScene->loadScene(loader, ups, dels);
    if (remoteScene->failed() || !remoteScene->isConnected()) {
        // Fall back to LocalScene: drop partial remote events, disconnect,
        // and generate locally instead. The renderer never saw a mix because
        // nothing was dispatched yet (dispatch starts below, only on success).
        std::cout << "[MyApp::loadRemoteScene] snapshot failed; falling back to LocalScene\n";
        {
            std::lock_guard<std::mutex> lock(layersSyncMutex_);
            for (auto& c : collectors) c->clear();
        }
        remoteScene->disconnect();
        remoteScene.reset();
        useRemote = false;
        if (world) world->setActiveScene(nullptr);
        if (sceneManager_) sceneManager_->requestGenerate(scene::kMainType, {});
        return;
    }
    std::cout << "[MyApp::loadRemoteScene] snapshot replayed; starting live dispatch\n";
    startRemoteDispatchLoop();
}

void MyApp::postSubmit() {
    // ── Scene manager pump ───────────────────────────────────────────────
    // The manager finalizes finished builds, then consumes tab/content
    // requests. It never runs during frame recording: postSubmit is after
    // present, so the GPU state changes it triggers cannot split a frame.
    if (sceneManager_) {
        // Headless multi-tab validation (VULKAN_TAB_TEST): create, switch,
        // load, switch back and close before the bench exits.
        if (tabTestPhase_ >= 0) {
            if (tabTestPhase_ == 0 && sceneManager_->activeIndex() == 0 &&
                sceneManager_->contentReady()) {
                tabTestPhase_ = 1;
                sceneManager_->requestNewTab(
                    scene::kTestType,
                    scene::LoadOptions{selectedTestShape_}, true);
            } else if (tabTestPhase_ == 1 &&
                       sceneManager_->activeIndex() == 1 &&
                       sceneManager_->contentReady() &&
                       sceneManager_->activeType() != nullptr &&
                       sceneManager_->activeType()->id == scene::kTestType) {
                tabTestPhase_ = 2;
                sceneManager_->requestClose(1);
            } else if (tabTestPhase_ == 2 &&
                       sceneManager_->activeIndex() == 0 &&
                       sceneManager_->tabCount() == 1) {
                tabTestPhase_ = 3;
                // T9: this restarts the bench window (the ready counter goes
                // back to 0), so the means, the percentile samples and the
                // sample gate restart with it; otherwise a multi-phase run
                // mixed the two scenes (mean over both, median over one).
                benchReadyFrames_ = 0;
                benchSampledReadyFrames_ = 0;
                benchFrames_ = 0;
                benchSumGpu_ = benchSumPost_ = benchSumSky_ = 0.0;
                benchSumCpuUpdate_ = benchSumCpuRecord_ = 0.0;
                benchSumCull_ = benchSumBrush_ = benchSumVideo_ = 0.0;
                benchSumCards_ = benchSumImpostors_ = 0.0;
                benchSumTraversal_ = benchSumSolid_ = benchSumVeg_ = 0.0;
                benchSumCpuRecordCull_ = benchSumCpuRecordUbo_ = 0.0;
                benchSumCpuRecordDesc_ = benchSumCpuRecordBarrier_ = 0.0;
                benchGpuSamples_.clear();
                benchCpuUpdateSamples_.clear();
                benchCpuRecordSamples_.clear();
                std::cout << "[MyApp] tab test complete: second tab loaded, "
                             "switched back and closed\n";
            }
        }
        sceneManager_->poll();
        pollGlobalTrees();
        if (sceneManager_->tabCount() == 0) {
            uiActiveTab_ = 0;
        } else if (uiActiveTab_ >= sceneManager_->tabCount()) {
            uiActiveTab_ = sceneManager_->tabCount() - 1;
        }
        pruneSceneWindows();
    }

    // H3 (perf report 29): follow the overlay settings every frame. The widget
    // writes settings.showSDFDebug / showBoundingBoxes directly, so this is the
    // single place that turns them into collection gates (a toggle-on also runs
    // the one-shot re-collection). Steady state is four relaxed atomic loads.
    // S2: the recollect walk reads the octree; do not run it while the content
    // worker holds the tree's write lock.
    if (!sceneContentLoading()) applyDebugOverlaySettings();
    pollBlenderExport();
    // Droplet diagnostics: throttled counter readback (never in the hot path).
    droplets_.updateStats(settings, lastFrameDelta);
    // Lazy bring-up: toggling the master gate on after startup builds the sim.
    // S2: never build it before the octree content exists (the old ordering
    // built a one-node table against an empty tree and never refreshed it).
    if (sceneContentReady() &&
        !sceneContentLoading() &&
        settings.dropletsEnabled && sceneRenderer && !droplets_.ready()) {
        ensureDroplets();
    }

    // Scene server: start/stop with the settings toggle (or VULKAN_SERVE=1).
    // Only a LocalScene can be served; a remote scene already has a server.
    // S2: start it only after the content tree is final.
    if (sceneContentReady() &&
        !sceneContentLoading() &&
        settings.serveScene && !sceneServer && world) {
        startSceneServerIfEnabled();
    } else if (!settings.serveScene && sceneServer) {
        sceneServer->stop();
        sceneServer.reset();
    }
    // VULKAN_STREAM_DIAG=1: periodic chunk-streaming counters (loaded/tracked
    // per layer + the cull's visible counts) so a headless run can be checked
    // for permanently missing regions without reading the UI overlay.
    if (std::getenv("VULKAN_STREAM_DIAG") != nullptr && sceneRenderer) {
        static auto lastDiag = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        static int diagTick = 0;
        if (std::chrono::duration<double>(now - lastDiag).count() >= 20.0) {
            lastDiag = now;
            const size_t solidLoaded = sceneRenderer->solidRenderer
                ? sceneRenderer->solidRenderer->getIndirectRenderer().getMeshCount() : 0;
            const size_t waterLoaded = 0; // water is SDF-raymarched
            const StreamStats ss = sceneRenderer->streamStats();
            std::cout << "[stream-diag] tick=" << ++diagTick
                      << " solidLoaded=" << solidLoaded << " waterLoaded=" << waterLoaded
                      << " tracked=" << sceneRenderer->getRegisteredModelCount()
                      << " opaqueVisible=" << sceneRenderer->getLastOpaqueVisible()
                      << " transparentVisible=" << sceneRenderer->getLastTransparentVisible()
                      << " | topoReady=" << ss.topologyReady
                      << " topoUpToDate=" << ss.topologyUpToDate
                      << " topoUnavailable=" << ss.topologyUnavailable
                      << " built=" << ss.residentBuilt
                      << " empty=" << ss.residentEmpty
                      << " failed=" << ss.residentFailed
                      << " cpuFallback=" << ss.cpuFallback
                      << std::endl;
            if (std::getenv("VULKAN_CHUNK_PROFILE") != nullptr)
                sceneRenderer->logChunkMeshProfiles();
        }
    }
    if (textureMixer) {
        textureMixer->flushPendingRequests(this);
        textureMixer->pollPendingGenerations(this);
    }
    // Mixer edits (widgets/scene setup) bump the library revision; the upload
    // is a no-op unless a parameter actually changed.
    materialMixManager.uploadIfDirty(this, materialMixLibrary);

    // Video textures: advance playback clocks, publish decoded frames into the
    // array layers and log diagnostics on request. This never blocks: when the
    // requested frame is not decoded yet the layer keeps the previous frame.
    if (videoTextureService) {
        videoTextureService->update(std::clamp(lastFrameDelta, 0.0f, 0.25f));
    }

    if (brushApplyToScenePending && !sceneContentLoading()) {
        brushApplyToScenePending = false;
        applyBrushToScene();
        // The table rebuild itself is deferred to the next update(): postSubmit
        // runs after this frame's submission, so touching the current frame
        // slot's descriptors here would update a set still in use by the
        // pending command buffer (VUID-vkUpdateDescriptorSets-None-03047).
        // update() runs after the slot fence wait, and the dirty timestamp is
        // past the debounce so the next recorded frame already contains the
        // stroke.
        raymarchDirty_ = true;
        raymarchDirtyTime_ = 1.0f;
    }

    // Loader-owned live work (Main's infinite terrain). The listener only set
    // a pending flag during CameraMovedEvent dispatch; the octree apply happens
    // here, after present, so its exclusive tree lock cannot split a frame.
    processTerrainListenerWork();

    // Agent brush tasks are likewise applied after present; each one replies to
    // its waiting WebSocket/HTTP client once the octree edit has completed. The
    // SDF raymarch table refresh follows in the next update().
    processAgentBrushTasks();

    if (remoteLoadPending && !sceneContentLoading()) {
        remoteLoadPending = false;
        loadRemoteScene();
        if (sceneRenderer) sceneRenderer->logMemoryUtilization();
    }

    // S2: the streaming indicator lives until every layer worker has finished
    // dispatching and the main thread has drained the pending publish queue.
    if (contentStreaming_.load(std::memory_order_relaxed) &&
        !sceneDispatchRunning_.load(std::memory_order_acquire) &&
        sceneRenderer && sceneRenderer->getPendingMeshCount() == 0) {
        contentStreaming_.store(false, std::memory_order_relaxed);
        if (layersWidget) layersWidget->setAllowStructureEdit(!useRemote);
    }
}

// ── Agent control API ────────────────────────────────────────────────────────
//
// The engine is driven from tools (LLM agents, scripts) over the same web
// server that already streams the chunk ladder:
//
//   GET  /state   -> JSON snapshot (scene, camera, layers, brush)
//   GET  /render  -> one captured frame (PNG/JPEG) with optional camera query
//   WS   text     -> JSON commands, one response per command
//
// Commands mutate the scene only on the render thread: the transport thread
// parks a task in agentTasks_ and blocks on the result; update()/updateBoot()
// drains the queue. Brush edits additionally park in agentBrushTasks_ and are
// applied from postSubmit(), after the current frame is presented.

namespace {

agentjson::Value agentVec3(const glm::vec3& v) {
    agentjson::Value out = agentjson::Value::array();
    out.push(agentjson::Value(v.x));
    out.push(agentjson::Value(v.y));
    out.push(agentjson::Value(v.z));
    return out;
}

agentjson::Value agentQuat(const glm::quat& q) {
    agentjson::Value out = agentjson::Value::array();
    out.push(agentjson::Value(q.x));
    out.push(agentjson::Value(q.y));
    out.push(agentjson::Value(q.z));
    out.push(agentjson::Value(q.w));
    return out;
}

bool agentReadNumber(const agentjson::Value& value, float& out) {
    if (!value.isNumber()) return false;
    out = static_cast<float>(value.asNumber());
    return true;
}

bool agentReadVec3(const agentjson::Value* value, glm::vec3& out) {
    if (!value) return false;
    if (value->isArray()) {
        const auto& items = value->items();
        if (items.size() < 3) return false;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (!agentReadNumber(items[0], x) || !agentReadNumber(items[1], y) ||
            !agentReadNumber(items[2], z))
            return false;
        out = glm::vec3(x, y, z);
        return true;
    }
    if (value->isObject()) {
        const agentjson::Value* x = value->find("x");
        const agentjson::Value* y = value->find("y");
        const agentjson::Value* z = value->find("z");
        float fx = 0.0f, fy = 0.0f, fz = 0.0f;
        if (!x || !y || !z || !agentReadNumber(*x, fx) || !agentReadNumber(*y, fy) ||
            !agentReadNumber(*z, fz))
            return false;
        out = glm::vec3(fx, fy, fz);
        return true;
    }
    return false;
}

bool agentReadQuat(const agentjson::Value* value, glm::quat& out) {
    if (!value) return false;
    if (!value->isArray() || value->items().size() < 4) return false;
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    if (!agentReadNumber(value->items()[0], x) || !agentReadNumber(value->items()[1], y) ||
        !agentReadNumber(value->items()[2], z) || !agentReadNumber(value->items()[3], w))
        return false;
    out = glm::quat(w, x, y, z);
    return true;
}

bool agentBoolish(const agentjson::Value* value, bool fallback) {
    if (!value) return fallback;
    if (value->isBool()) return value->asBool();
    if (value->isNumber()) return value->asNumber() != 0.0;
    return fallback;
}

std::string agentLower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

agentjson::Value agentOkResult(const agentjson::Value& command) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(true);
    if (const agentjson::Value* id = command.find("id")) out["id"] = *id;
    return out;
}

agentjson::Value agentErrorResult(const agentjson::Value& command, const std::string& message) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(false);
    out["error"] = agentjson::Value(message);
    if (const agentjson::Value* id = command.find("id")) out["id"] = *id;
    return out;
}

std::string agentErrorJson(const std::string& message,
                           const std::string& idJson = std::string()) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(false);
    out["error"] = agentjson::Value(message);
    if (!idJson.empty()) out["id"] = agentjson::Value(idJson);
    return agentjson::dump(out);
}

// Camera orientation whose local -Z axis looks from `eye` toward `target`.
glm::quat agentLookAtQuat(const glm::vec3& eye, const glm::vec3& target,
                          const glm::vec3& upHint) {
    glm::vec3 forward = target - eye;
    if (glm::dot(forward, forward) < 1.0e-12f) return glm::quat(1, 0, 0, 0);
    forward = glm::normalize(forward);
    glm::vec3 up = upHint;
    if (glm::dot(up, up) < 1.0e-12f) up = glm::vec3(0.0f, 1.0f, 0.0f);
    if (std::fabs(glm::dot(forward, glm::normalize(up))) > 0.999f) {
        up = std::fabs(forward.y) > 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f)
                                         : glm::vec3(0.0f, 1.0f, 0.0f);
    }
    up = glm::normalize(up);
    const glm::vec3 right = glm::normalize(glm::cross(forward, up));
    const glm::vec3 trueUp = glm::cross(right, forward);
    const glm::mat3 basis(right, trueUp, -forward);
    return glm::normalize(glm::quat_cast(basis));
}

agentjson::Value agentLayerJson(const Layer& layer, size_t index, const SceneRenderer* renderer) {
    agentjson::Value out = agentjson::Value::object();
    out["index"] = agentjson::Value(static_cast<double>(index));
    out["id"] = agentjson::Value(static_cast<double>(layer.id()));
    out["name"] = agentjson::Value(layer.name());
    out["enabled"] = agentjson::Value(layer.enabled());
    {
        const std::shared_ptr<const LayerImpostor> impostor = layer.impostor();
        out["impostor"] = agentjson::Value(
            impostor ? static_cast<double>(impostor->instances.size()) : 0.0);
        out["impostorEnabled"] = agentjson::Value(layer.impostorEnabled());
    }
    const LayerRendererType rendererType = layer.renderer();
    out["renderer"] = agentjson::Value(rendererType == LayerRendererType::Water ? "water"
                                       : rendererType == LayerRendererType::Video ? "video"
                                                                                  : "solid");
    out["rendererIndex"] = agentjson::Value(static_cast<double>(rendererType));
    out["hasOctree"] = agentjson::Value(layer.hasOctree());
    out["chunks"] = agentjson::Value(
        renderer ? static_cast<double>(renderer->getLayerModelCount(layer.id())) : 0.0);
    return out;
}

agentjson::Value agentBrushJson(const BrushEntry& e, int index, bool selected) {
    agentjson::Value out = agentjson::Value::object();
    out["index"] = agentjson::Value(static_cast<double>(index));
    out["selected"] = agentjson::Value(selected);
    out["sdfType"] = agentjson::Value(static_cast<double>(e.sdfType));
    out["mode"] = agentjson::Value(e.brushMode == 1 ? "remove"
                                     : e.brushMode == 2 ? "paint"
                                                        : "add");
    out["brushMode"] = agentjson::Value(static_cast<double>(e.brushMode));
    out["layer"] = agentjson::Value(static_cast<double>(e.targetLayer));
    out["materialIndex"] = agentjson::Value(static_cast<double>(e.materialIndex));
    out["position"] = agentVec3(e.translate);
    out["scale"] = agentVec3(e.scale);
    out["minSize"] = agentjson::Value(e.minSize);
    out["opacity"] = agentjson::Value(e.opacity);
    out["hsv"] = agentVec3(e.hsv);
    out["sweepMode"] = agentjson::Value(e.sweepMode);
    out["previousPosition"] = agentVec3(e.previousTranslate);
    return out;
}

bool agentApplyBrushFields(const agentjson::Value& src, BrushEntry& e, std::string& error) {
    const agentjson::Value* sdfType = src.find("sdfType");
    if (sdfType && sdfType->isNumber())
        e.sdfType = std::clamp(static_cast<int>(sdfType->asNumber()), 0, 11);

    const agentjson::Value* mode = src.find("mode");
    if (const agentjson::Value* brushMode = src.find("brushMode")) mode = brushMode;
    if (mode) {
        if (mode->isString()) {
            const std::string name = agentLower(mode->asString());
            if (name == "add") e.brushMode = 0;
            else if (name == "remove" || name == "subtract") e.brushMode = 1;
            else if (name == "paint") e.brushMode = 2;
            else {
                error = "mode must be add, remove or paint";
                return false;
            }
        } else if (mode->isNumber()) {
            e.brushMode = std::clamp(static_cast<int>(mode->asNumber()), 0, 2);
        }
    }

    if (const agentjson::Value* layer = src.find("layer"))
        if (layer->isNumber()) e.targetLayer = static_cast<int>(layer->asNumber());
    if (const agentjson::Value* layer = src.find("targetLayer"))
        if (layer->isNumber()) e.targetLayer = static_cast<int>(layer->asNumber());
    if (const agentjson::Value* material = src.find("materialIndex"))
        if (material->isNumber()) e.materialIndex = static_cast<int>(material->asNumber());
    if (const agentjson::Value* material = src.find("material"))
        if (material->isNumber()) e.materialIndex = static_cast<int>(material->asNumber());

    const agentjson::Value* position = src.find("position");
    if (!position) position = src.find("translate");
    if (position) {
        glm::vec3 v;
        if (!agentReadVec3(position, v)) {
            error = "position must be [x,y,z]";
            return false;
        }
        e.translate = v;
    }

    const agentjson::Value* previous = src.find("previousPosition");
    if (!previous) previous = src.find("previousTranslate");
    if (!previous) previous = src.find("from");
    if (previous) {
        glm::vec3 v;
        if (!agentReadVec3(previous, v)) {
            error = "previousPosition must be [x,y,z]";
            return false;
        }
        e.previousTranslate = v;
    }

    if (const agentjson::Value* scale = src.find("scale")) {
        if (scale->isNumber()) {
            e.scale = glm::vec3(static_cast<float>(scale->asNumber()));
        } else {
            glm::vec3 v;
            if (!agentReadVec3(scale, v)) {
                error = "scale must be a number or [x,y,z]";
                return false;
            }
            e.scale = v;
        }
    }
    if (const agentjson::Value* radius = src.find("radius"))
        if (radius->isNumber()) e.scale = glm::vec3(static_cast<float>(radius->asNumber()));

    if (const agentjson::Value* minSize = src.find("minSize"))
        if (minSize->isNumber()) e.minSize = std::max(0.01f, static_cast<float>(minSize->asNumber()));
    if (const agentjson::Value* opacity = src.find("opacity"))
        if (opacity->isNumber()) e.opacity = glm::clamp(static_cast<float>(opacity->asNumber()), 0.0f, 1.0f);
    if (const agentjson::Value* hsv = src.find("hsv")) {
        glm::vec3 v;
        if (agentReadVec3(hsv, v)) e.hsv = v;
    }
    if (const agentjson::Value* sweep = src.find("sweepMode"))
        e.sweepMode = agentBoolish(sweep, e.sweepMode);
    if (const agentjson::Value* useInterp = src.find("useInterpolation"))
        e.useInterpolation = agentBoolish(useInterp, e.useInterpolation);
    if (const agentjson::Value* factor = src.find("interpolationFactor"))
        if (factor->isNumber())
            e.interpolationFactor = glm::clamp(static_cast<float>(factor->asNumber()), 0.0f, 1.0f);
    if (const agentjson::Value* useEffect = src.find("useEffect"))
        e.useEffect = agentBoolish(useEffect, e.useEffect);
    if (const agentjson::Value* effectType = src.find("effectType"))
        if (effectType->isNumber())
            e.effectType = std::clamp(static_cast<int>(effectType->asNumber()), 0, 3);
    if (const agentjson::Value* amplitude = src.find("effectAmplitude"))
        if (amplitude->isNumber()) e.effectAmplitude = static_cast<float>(amplitude->asNumber());
    if (const agentjson::Value* frequency = src.find("effectFrequency"))
        if (frequency->isNumber()) e.effectFrequency = static_cast<float>(frequency->asNumber());
    if (const agentjson::Value* threshold = src.find("effectThreshold"))
        if (threshold->isNumber()) e.effectThreshold = static_cast<float>(threshold->asNumber());
    if (const agentjson::Value* cell = src.find("effectCellSize"))
        if (cell->isNumber()) e.effectCellSize = static_cast<float>(cell->asNumber());
    if (const agentjson::Value* useSecondary = src.find("useSecondarySdf"))
        e.useSecondarySdf = agentBoolish(useSecondary, e.useSecondarySdf);
    if (const agentjson::Value* secondaryType = src.find("secondarySdfType"))
        if (secondaryType->isNumber())
            e.secondarySdfType = std::clamp(static_cast<int>(secondaryType->asNumber()), 0, 9);
    if (const agentjson::Value* secondaryDisp = src.find("secondarySdfDisplacement"))
        if (secondaryDisp->isNumber())
            e.secondarySdfDisplacement = static_cast<float>(secondaryDisp->asNumber());
    if (const agentjson::Value* secondaryRepeat = src.find("secondarySdfRepeat"))
        if (secondaryRepeat->isNumber())
            e.secondarySdfRepeat = static_cast<float>(secondaryRepeat->asNumber());
    if (const agentjson::Value* yaw = src.find("yaw"))
        if (yaw->isNumber()) e.yaw = static_cast<float>(yaw->asNumber());
    if (const agentjson::Value* pitch = src.find("pitch"))
        if (pitch->isNumber()) e.pitch = static_cast<float>(pitch->asNumber());
    if (const agentjson::Value* roll = src.find("roll"))
        if (roll->isNumber()) e.roll = static_cast<float>(roll->asNumber());
    if (const agentjson::Value* svg = src.find("svgPath"))
        if (svg->isString()) e.svgPath = svg->asString();
    return true;
}

} // namespace

void MyApp::installAgentHandlers() {
    if (!sceneServer) return;
    sceneServer->setTextHandler([this](const std::string& payload) {
        return agentText(payload);
    });
    sceneServer->setRenderHandler([this](const AgentRenderRequest& request,
                                         AgentRenderResult& out,
                                         std::string& error) {
        return agentRender(request, out, error);
    });
}

bool MyApp::enqueueAgentCommand(const std::string& payload, std::string& response, int timeoutMs) {
    auto result = std::make_shared<AgentResult>();
    {
        std::lock_guard<std::mutex> lock(agentMutex_);
        agentTasks_.push_back(AgentTask{payload, result});
    }
    std::unique_lock<std::mutex> lock(result->mutex);
    if (!result->cv.wait_for(lock, std::chrono::milliseconds(std::max(0, timeoutMs)),
                             [&]() { return result->done; })) {
        response = agentErrorJson("timed out waiting for the render thread (is the app loading?)");
        return false;
    }
    response = result->response;
    return true;
}

void MyApp::drainAgentTasks() {
    for (;;) {
        AgentTask task;
        {
            std::lock_guard<std::mutex> lock(agentMutex_);
            if (agentTasks_.empty()) break;
            task = std::move(agentTasks_.front());
            agentTasks_.pop_front();
        }
        bool deferred = false;
        std::string response;
        try {
            response = executeAgentCommand(task.json, task.result, deferred);
        } catch (const std::exception& e) {
            response = agentErrorJson(std::string("command failed: ") + e.what());
        } catch (...) {
            response = agentErrorJson("command failed with an unknown error");
        }
        if (deferred) continue;
        {
            std::lock_guard<std::mutex> lock(task.result->mutex);
            task.result->response = std::move(response);
            task.result->done = true;
        }
        task.result->cv.notify_all();
    }
}

void MyApp::processAgentBrushTasks() {
    for (;;) {
        AgentBrushTask task;
        {
            std::lock_guard<std::mutex> lock(agentMutex_);
            if (agentBrushTasks_.empty()) break;
            task = std::move(agentBrushTasks_.front());
            agentBrushTasks_.pop_front();
        }

        agentjson::Value out = agentjson::Value::object();
        out["ok"] = agentjson::Value(false);
        std::string error;
        if (!world || !sceneRenderer) {
            error = "no active scene";
        } else if (useRemote) {
            error = "the active scene is remote; the server owns its octree";
        } else if (sceneContentLoading()) {
            error = "scene content is loading; retry after contentReady";
        } else {
            const Layer::Id layer = task.entry.targetLayer;
            Layer* layerPtr = world->activeScene().findLayer(layer);
            Octree* tree = layerPtr ? layerPtr->octree() : nullptr;
            if (!tree) {
                error = "target layer has no octree";
            } else {
                ensureBrushBase(layer, *tree);
                BrushHistoryEvent event;
                event.entry = task.entry;
                event.sweepStart = task.sweepStart;
                event.timestamp = glfwGetTime();
                computeBrushBounds(task.entry, task.sweepStart,
                                   event.boundsCenter, event.boundsRadius);
                recordBrushEvent(layer, event);
                applyBrushEventToLayer(task.entry, task.sweepStart, layer);
                dispatchAllEvents();
                // postSubmit is after this frame's submit; the raymarch table
                // upload must wait for the next frame slot's fence wait in
                // update(). applyBrushEventToLayer() already marks the table
                // dirty; the immediate timestamp bypasses the debounce so the
                // very next recorded frame contains the stroke.
                raymarchDirty_ = true;
                raymarchDirtyTime_ = 1.0f;
                out["ok"] = agentjson::Value(true);
                out["layer"] = agentjson::Value(static_cast<double>(layer));
                out["brushMode"] = agentjson::Value(static_cast<double>(task.entry.brushMode));
                out["position"] = agentVec3(task.entry.translate);
                out["sweepStart"] = agentVec3(task.sweepStart);
            }
        }
        if (!error.empty()) out["error"] = agentjson::Value(error);

        {
            std::lock_guard<std::mutex> lock(task.result->mutex);
            task.result->response = agentjson::dump(out);
            task.result->done = true;
        }
        task.result->cv.notify_all();
    }
}

std::string MyApp::agentText(const std::string& payload) {
    std::string parseError;
    const agentjson::Value command = agentjson::parse(payload, parseError);
    if (!parseError.empty() || !command.isObject())
        return agentErrorJson(parseError.empty() ? "command must be a JSON object" : parseError);

    if (command.getString("cmd") == "render") {
        // The render-thread half applies the camera override (if any); the
        // actual capture is queued by this transport thread afterwards, so the
        // camera is guaranteed to be current.
        std::string ack;
        if (!enqueueAgentCommand(payload, ack, 15000)) return ack;
        {
            std::string ackError;
            const agentjson::Value ackValue = agentjson::parse(ack, ackError);
            if (!ackError.empty() || !ackValue.getBool("ok", false)) return ack;
        }
        AgentRenderRequest request;
        if (!parseAgentRenderRequest(command, request))
            return agentjson::dump(agentErrorResult(command, "invalid render request"));
        AgentRenderResult result;
        std::string error;
        if (!captureAgentFrame(request, result, error))
            return agentjson::dump(agentErrorResult(command, error));
        agentjson::Value out = agentOkResult(command);
        out["cmd"] = agentjson::Value("render");
        out["width"] = agentjson::Value(static_cast<double>(result.width));
        out["height"] = agentjson::Value(static_cast<double>(result.height));
        out["mime"] = agentjson::Value(result.contentType);
        out["image_base64"] = agentjson::Value(agentjson::base64Encode(result.bytes));
        return agentjson::dump(out);
    }

    std::string response;
    enqueueAgentCommand(payload, response);
    return response;
}

bool MyApp::parseAgentRenderRequest(const agentjson::Value& command,
                                    AgentRenderRequest& request) const {
    request.format = agentLower(command.getString("format", "png"));
    if (request.format == "jpg" || request.format == "jpeg") request.format = "jpeg";
    else request.format = "png";
    request.includeUi = agentBoolish(command.find("ui"),
                                     agentBoolish(command.find("includeUi"), false));

    const agentjson::Value* cameraOverride = command.find("camera");
    const agentjson::Value& source =
        (cameraOverride && cameraOverride->isObject()) ? *cameraOverride : command;

    const agentjson::Value* position = source.find("position");
    if (!position) position = source.find("pos");
    if (position) {
        glm::vec3 v;
        if (!agentReadVec3(position, v)) return false;
        request.position[0] = v.x;
        request.position[1] = v.y;
        request.position[2] = v.z;
        request.hasPosition = true;
    }
    const agentjson::Value* orientation = source.find("orientation");
    if (!orientation) orientation = source.find("quat");
    if (orientation) {
        if (!orientation->isArray() || orientation->items().size() < 4) return false;
        for (int i = 0; i < 4; ++i) {
            if (!orientation->items()[i].isNumber()) return false;
            request.orientation[i] = static_cast<float>(orientation->items()[i].asNumber());
        }
        request.hasOrientation = true;
    }
    const agentjson::Value* target = source.find("target");
    if (target) {
        glm::vec3 v;
        if (!agentReadVec3(target, v)) return false;
        request.target[0] = v.x;
        request.target[1] = v.y;
        request.target[2] = v.z;
        request.hasTarget = true;
    }
    const agentjson::Value* up = source.find("up");
    if (up) {
        glm::vec3 v;
        if (!agentReadVec3(up, v)) return false;
        request.up[0] = v.x;
        request.up[1] = v.y;
        request.up[2] = v.z;
        request.hasUp = true;
    }
    const agentjson::Value* fov = source.find("fov");
    if (!fov) fov = command.find("fov");
    if (fov) {
        if (!fov->isNumber()) return false;
        request.fov = static_cast<float>(fov->asNumber());
        request.hasFov = true;
    }
    return true;
}

bool MyApp::agentRender(const AgentRenderRequest& request, AgentRenderResult& out,
                        std::string& error) {
    // Apply the optional camera override on the render thread first. Sending
    // this as a normal queued command keeps the same FIFO ordering as WS
    // camera commands: /render always captures the pose the agent just set.
    agentjson::Value prep = agentjson::Value::object();
    prep["cmd"] = agentjson::Value("render");
    if (request.hasPosition) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.position) v.push(agentjson::Value(f));
        prep["position"] = v;
    }
    if (request.hasOrientation) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.orientation) v.push(agentjson::Value(f));
        prep["orientation"] = v;
    }
    if (request.hasTarget) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.target) v.push(agentjson::Value(f));
        prep["target"] = v;
    }
    if (request.hasUp) {
        agentjson::Value v = agentjson::Value::array();
        for (float f : request.up) v.push(agentjson::Value(f));
        prep["up"] = v;
    }
    if (request.hasFov) prep["fov"] = agentjson::Value(request.fov);

    std::string ack;
    if (!enqueueAgentCommand(agentjson::dump(prep), ack, 15000)) {
        error = ack;
        return false;
    }
    {
        std::string ackError;
        const agentjson::Value ackValue = agentjson::parse(ack, ackError);
        if (!ackError.empty() || !ackValue.getBool("ok", false)) {
            error = ackValue.getString("error", ack);
            return false;
        }
    }
    return captureAgentFrame(request, out, error);
}

bool MyApp::captureAgentFrame(const AgentRenderRequest& request, AgentRenderResult& out,
                              std::string& error) {
    FrameCaptureParams params;
    params.format = request.format;
    params.includeUi = request.includeUi;
    if (!captureFrameImage(params, out.bytes, out.contentType,
                           out.width, out.height, error, 20000)) {
        return false;
    }
    return true;
}

void MyApp::applyAgentCameraPose(const glm::vec3& position, const glm::quat& orientation) {
    glm::quat q = orientation;
    if (!(glm::length(q) > 1.0e-6f)) q = glm::quat(1, 0, 0, 0);
    q = glm::normalize(q);
    camera.setPose(position, q);
    // Keep the active tab's stored camera in sync so switching tabs away and
    // back does not restore the pre-agent pose.
    if (sceneManager_) sceneManager_->activeCamera().setPose(position, q);
}

void MyApp::agentCameraSnapshot(agentjson::Value& out) const {
    out["position"] = agentVec3(camera.getPosition());
    out["orientation"] = agentQuat(camera.getOrientation());
    out["forward"] = agentVec3(camera.getForward());
    out["up"] = agentVec3(camera.getUp());
    out["fov"] = agentjson::Value(agentFovDegrees_);
    out["nearPlane"] = agentjson::Value(settings.nearPlane);
    out["farPlane"] = agentjson::Value(settings.farPlane);
}

std::string MyApp::executeAgentCommand(const std::string& payload,
                                       const std::shared_ptr<AgentResult>& result,
                                       bool& deferred) {
    deferred = false;
    std::string parseError;
    const agentjson::Value command = agentjson::parse(payload, parseError);
    if (!parseError.empty() || !command.isObject())
        return agentErrorJson(parseError.empty() ? "command must be a JSON object" : parseError);

    const std::string name = command.getString("cmd");
    if (name.empty()) return agentErrorJson("missing cmd");
    auto error = [&](const std::string& message) {
        return agentjson::dump(agentErrorResult(command, message));
    };

    agentjson::Value out = agentOkResult(command);
    out["cmd"] = agentjson::Value(name);

    // Applies the common camera fields (position/pos, orientation/quat, yaw/
    // pitch/roll, target/up, fov) from an object. Returns an error string.
    auto applyCameraObject = [&](const agentjson::Value& src) -> std::string {
        glm::vec3 position = camera.getPosition();
        glm::quat orientation = camera.getOrientation();
        bool changed = false;

        const agentjson::Value* pos = src.find("position");
        if (!pos) pos = src.find("pos");
        if (pos) {
            if (!agentReadVec3(pos, position)) return "position must be [x,y,z]";
            changed = true;
        }
        const agentjson::Value* quat = src.find("orientation");
        if (!quat) quat = src.find("quat");
        if (quat) {
            if (!agentReadQuat(quat, orientation)) return "orientation must be [x,y,z,w]";
            changed = true;
        }
        const agentjson::Value* yaw = src.find("yaw");
        const agentjson::Value* pitch = src.find("pitch");
        const agentjson::Value* roll = src.find("roll");
        if (yaw || pitch || roll) {
            const float y = yaw ? static_cast<float>(yaw->asNumber(0.0)) : 0.0f;
            const float p = pitch ? static_cast<float>(pitch->asNumber(0.0)) : 0.0f;
            const float r = roll ? static_cast<float>(roll->asNumber(0.0)) : 0.0f;
            orientation = Math::eulerToQuat(y, p, r);
            changed = true;
        }
        const agentjson::Value* target = src.find("target");
        if (target) {
            glm::vec3 t;
            if (!agentReadVec3(target, t)) return "target must be [x,y,z]";
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            if (const agentjson::Value* upValue = src.find("up")) {
                if (!agentReadVec3(upValue, up)) return "up must be [x,y,z]";
            }
            orientation = agentLookAtQuat(position, t, up);
            changed = true;
        }
        if (const agentjson::Value* fov = src.find("fov")) {
            if (!fov->isNumber()) return "fov must be a number";
            agentFovDegrees_ = glm::clamp(static_cast<float>(fov->asNumber()), 10.0f, 150.0f);
            changed = true;
        }
        if (changed) applyAgentCameraPose(position, orientation);
        return {};
    };

    auto layerById = [&](int id) -> Layer* {
        if (!world) return nullptr;
        return world->activeScene().findLayer(static_cast<Layer::Id>(id));
    };

    auto editableError = [&]() -> std::string {
        if (!world || !sceneRenderer) return "no active renderable scene";
        if (useRemote) return "the active scene is remote; the server owns its octree";
        if (sceneContentLoading()) return "scene content is loading; retry when contentReady is true";
        return {};
    };

    auto sceneState = [&]() -> agentjson::Value {
        agentjson::Value scene = agentjson::Value::object();
        scene["tabCount"] = agentjson::Value(static_cast<double>(sceneManager_ ? sceneManager_->tabCount() : 0));
        scene["activeIndex"] = agentjson::Value(static_cast<double>(sceneManager_ ? sceneManager_->activeIndex() : 0));
        scene["contentReady"] = agentjson::Value(sceneManager_ ? sceneManager_->contentReady() : false);
        scene["contentLoading"] = agentjson::Value(sceneManager_ ? sceneManager_->contentLoading() : false);
        scene["contentBusy"] = agentjson::Value(sceneManager_ ? sceneManager_->contentBusy() : false);
        scene["remote"] = agentjson::Value(useRemote);
        if (sceneManager_) {
            const scene::SceneTab& tab = sceneManager_->activeTab();
            scene["type"] = agentjson::Value(tab.typeId());
            scene["name"] = agentjson::Value(tab.name());
            scene["path"] = agentjson::Value(tab.sourcePath());
            if (const scene::SceneType* type = sceneManager_->activeType())
                scene["typeName"] = agentjson::Value(type->displayName);
            scene["contentError"] = agentjson::Value(sceneManager_->contentError());
            scene["contentPath"] = agentjson::Value(sceneManager_->contentPath());
        }
        if (world) {
            scene["layerCount"] = agentjson::Value(static_cast<double>(world->activeScene().layerCount()));
        }
        return scene;
    };

    auto layersArray = [&]() -> agentjson::Value {
        agentjson::Value layers = agentjson::Value::array();
        if (!world) return layers;
        Scene& scene = world->activeScene();
        for (size_t i = 0; i < scene.layerCount(); ++i) {
            if (const Layer* layer = scene.layerAt(i))
                layers.push(agentLayerJson(*layer, i, sceneRenderer));
        }
        return layers;
    };

    auto brushState = [&]() -> agentjson::Value {
        agentjson::Value brush = agentjson::Value::object();
        brush["selectedIndex"] = agentjson::Value(static_cast<double>(brushManager.getSelectedIndex()));
        brush["count"] = agentjson::Value(static_cast<double>(brushManager.entries.size()));
        agentjson::Value entries = agentjson::Value::array();
        for (size_t i = 0; i < brushManager.entries.size(); ++i)
            entries.push(agentBrushJson(brushManager.entries[i], static_cast<int>(i),
                                        static_cast<int>(i) == brushManager.getSelectedIndex()));
        brush["entries"] = entries;
        return brush;
    };

    auto deferBrush = [&](const BrushEntry& entry, const glm::vec3& sweepStart) -> std::string {
        if (!result) return "internal error: no deferred result slot";
        AgentBrushTask task;
        task.entry = entry;
        task.sweepStart = sweepStart;
        task.result = result;
        {
            std::lock_guard<std::mutex> lock(agentMutex_);
            agentBrushTasks_.push_back(std::move(task));
        }
        deferred = true;
        return {};
    };

    if (name == "ping") {
        out["pong"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    if (name == "capabilities" || name == "help") {
        static const char* kCommands[] = {
            "state", "ping", "capabilities",
            "camera.get", "camera.set", "camera.lookAt", "camera.translate",
            "camera.rotate", "camera.fov",
            "scene.info", "scene.list", "scene.types", "scene.switch", "scene.close",
            "scene.load", "scene.generate", "scene.new", "scene.save",
            "layers.list", "layer.add", "layer.remove", "layer.setEnabled",
            "layer.rename", "layer.setRenderer", "layer.setImpostorEnabled",
            "brush.list", "brush.add", "brush.select", "brush.set", "brush.apply",
            "brush.stroke", "brush.undo", "brush.clearHistory",
            "render",
        };
        agentjson::Value commands = agentjson::Value::array();
        for (const char* cmd : kCommands) commands.push(agentjson::Value(cmd));
        out["commands"] = commands;
        out["http"] = agentjson::Value("/state, /render[?format=png|jpg&pos=x,y,z&target=x,y,z&fov=60&ui=0]");
        out["scene"] = sceneState();
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        out["brush"] = brushState();
        return agentjson::dump(out);
    }

    if (name == "state" || name == "scene.info") {
        out["app"] = agentjson::Value("vulkan-engine");
        out["scene"] = sceneState();
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        out["layers"] = layersArray();
        out["brush"] = brushState();
        out["render"] = agentjson::Value::object();
        out["render"]["width"] = agentjson::Value(static_cast<double>(getWidth()));
        out["render"]["height"] = agentjson::Value(static_cast<double>(getHeight()));
        out["render"]["captureAvailable"] = agentjson::Value(supportsFrameCapture());
        return agentjson::dump(out);
    }

    // ── Camera ────────────────────────────────────────────────────────────
    if (name == "camera.get") {
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.set" || name == "camera.lookAt") {
        if (name == "camera.lookAt" && !command.find("target"))
            return error("camera.lookAt requires target [x,y,z]");
        const std::string e = applyCameraObject(command);
        if (!e.empty()) return error(e);
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.translate") {
        glm::vec3 delta;
        if (!agentReadVec3(command.find("delta"), delta)) return error("delta must be [x,y,z]");
        camera.translate(delta);
        applyAgentCameraPose(camera.getPosition(), camera.getOrientation());
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.rotate") {
        const float yaw = static_cast<float>(command.getNumber("yaw", 0.0));
        const float pitch = static_cast<float>(command.getNumber("pitch", 0.0));
        const float roll = static_cast<float>(command.getNumber("roll", 0.0));
        camera.rotateEuler(yaw, pitch, roll);
        applyAgentCameraPose(camera.getPosition(), camera.getOrientation());
        agentjson::Value cam = agentjson::Value::object();
        agentCameraSnapshot(cam);
        out["camera"] = cam;
        return agentjson::dump(out);
    }
    if (name == "camera.fov") {
        const agentjson::Value* fov = command.find("fov");
        if (!fov || !fov->isNumber()) return error("fov must be a number");
        agentFovDegrees_ = glm::clamp(static_cast<float>(fov->asNumber()), 10.0f, 150.0f);
        out["fov"] = agentjson::Value(agentFovDegrees_);
        return agentjson::dump(out);
    }

    // ── Scene documents ───────────────────────────────────────────────────
    if (name == "scene.list") {
        agentjson::Value tabs = agentjson::Value::array();
        if (sceneManager_) {
            for (size_t i = 0; i < sceneManager_->tabCount(); ++i) {
                const scene::SceneTab* tab = sceneManager_->tabAt(i);
                if (!tab) continue;
                agentjson::Value entry = agentjson::Value::object();
                entry["index"] = agentjson::Value(static_cast<double>(i));
                entry["type"] = agentjson::Value(tab->typeId());
                entry["name"] = agentjson::Value(tab->name());
                entry["path"] = agentjson::Value(tab->sourcePath());
                entry["active"] = agentjson::Value(i == sceneManager_->activeIndex());
                entry["contentReady"] = agentjson::Value(tab->contentReady());
                tabs.push(entry);
            }
        }
        out["tabs"] = tabs;
        return agentjson::dump(out);
    }
    if (name == "scene.types") {
        agentjson::Value types = agentjson::Value::array();
        for (const scene::SceneType& type : sceneTypes_.all()) {
            agentjson::Value entry = agentjson::Value::object();
            entry["id"] = agentjson::Value(type.id);
            entry["name"] = agentjson::Value(type.displayName);
            entry["testShapePicker"] = agentjson::Value(type.testShapePicker);
            entry["musicReactive"] = agentjson::Value(type.musicReactive);
            entry["editable"] = agentjson::Value(type.editable);
            types.push(entry);
        }
        out["types"] = types;
        return agentjson::dump(out);
    }
    if (name == "scene.switch") {
        if (!sceneManager_) return error("no scene manager");
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= sceneManager_->tabCount())
            return error("index out of range");
        sceneManager_->requestSwitch(static_cast<size_t>(index));
        out["index"] = agentjson::Value(index);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.close") {
        if (!sceneManager_) return error("no scene manager");
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= sceneManager_->tabCount())
            return error("index out of range");
        if (sceneManager_->tabCount() <= 1) return error("cannot close the only scene");
        sceneManager_->requestClose(static_cast<size_t>(index));
        out["index"] = agentjson::Value(index);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.load") {
        if (!sceneManager_) return error("no scene manager");
        if (sceneManager_->contentLoading() || sceneManager_->contentBusy())
            return error("scene content is busy; retry when contentLoading is false");
        const std::string path = command.getString("path");
        if (path.empty()) return error("path is required");
        sceneManager_->requestLoadFile(path);
        out["path"] = agentjson::Value(path);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.generate" || name == "scene.new") {
        if (!sceneManager_) return error("no scene manager");
        if (sceneManager_->contentLoading() || sceneManager_->contentBusy())
            return error("scene content is busy; retry when contentLoading is false");
        const std::string typeId = command.getString("type", scene::kMainType);
        if (!sceneTypes_.find(typeId)) return error("unknown scene type: " + typeId);
        scene::LoadOptions options;
        const int shape = command.getInt("shape", static_cast<int>(selectedTestShape_));
        if (shape >= 0 && shape < static_cast<int>(TestShape::Count))
            options.testShape = static_cast<TestShape>(shape);
        options.keepCamera = command.getBool("keepCamera", false);
        if (name == "scene.new")
            sceneManager_->requestNewTab(typeId, options, true);
        else
            sceneManager_->requestGenerate(typeId, options);
        out["type"] = agentjson::Value(typeId);
        out["requested"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "scene.save") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        auto* local = dynamic_cast<LocalScene*>(&world->activeScene());
        if (!local) return error("only a local scene can be saved");
        const std::string path = command.getString("path");
        if (path.empty()) return error("path is required");
        local->save(path, &settings);
        std::error_code ec;
        if (!std::filesystem::exists(path, ec))
            return error("save did not produce " + path);
        out["path"] = agentjson::Value(path);
        out["saved"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    // ── Layers ────────────────────────────────────────────────────────────
    if (name == "layers.list" || name == "layer.list") {
        out["layers"] = layersArray();
        return agentjson::dump(out);
    }
    if (name == "layer.add") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const std::string rendererName = agentLower(command.getString("renderer", "solid"));
        LayerRendererType rendererType = LayerRendererType::Solid;
        if (rendererName == "solid") rendererType = LayerRendererType::Solid;
        else if (rendererName == "water") rendererType = LayerRendererType::Water;
        else if (rendererName == "video") rendererType = LayerRendererType::Video;
        else return error("renderer must be solid, water or video");
        Scene& scene = world->activeScene();
        const std::string layerName = command.getString("name", "Layer");
        Layer* added = scene.addLayer(layerName, rendererType);
        if (!added) return error("failed to add layer");
        sceneRenderer->ensureLayerStates(static_cast<size_t>(added->id()) + 1);
        syncLayers();
        out["layer"] = agentLayerJson(*added, scene.layerCount() - 1, sceneRenderer);
        return agentjson::dump(out);
    }
    if (name == "layer.remove") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (layer->isGlobal()) return error("global layers are owned by the app");
        if (world->activeScene().layerCount() <= 1) return error("cannot remove the only layer");
        const Layer::Id removedId = layer->id();
        sceneRenderer->removeAllLayerMeshes(removedId);
        if (!world->activeScene().removeLayer(*layer)) return error("failed to remove layer");
        syncLayers();
        out["id"] = agentjson::Value(static_cast<double>(removedId));
        out["removed"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "layer.setEnabled") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        const bool enabled = agentBoolish(command.find("enabled"), true);
        // Impostor-backed layers are raymarched and have no chunk meshes to
        // free/repopulate; their gate changes only the real/billboard mode.
        const bool impostorBacked = layer->impostor() != nullptr;
        if (!enabled) {
            if (!impostorBacked) sceneRenderer->removeAllLayerMeshes(layer->id());
            layer->setEnabled(false);
        } else {
            layer->setEnabled(true);
            if (!impostorBacked) repopulateLayer(layer->id());
        }
        // Global tree layers are raymarched: their table membership depends on
        // enabled/impostor state, so force the next revision.
        if (layer->isGlobal()) {
            markRaymarchWorldDirty();
            raymarchDirty_ = true;
            raymarchDirtyTime_ = 1.0f;
        }
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["enabled"] = agentjson::Value(enabled);
        return agentjson::dump(out);
    }
    if (name == "layer.setImpostorEnabled") {
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (!layer->impostor()) return error("layer has no impostor asset");
        const bool enabled = agentBoolish(command.find("enabled"), true);
        layer->setImpostorEnabled(enabled);
        refreshTreeImpostorAssets();
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["impostorEnabled"] = agentjson::Value(enabled);
        return agentjson::dump(out);
    }
    if (name == "layer.rename") {
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        const std::string newName = command.getString("name");
        if (newName.empty()) return error("name is required");
        layer->setName(newName);
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["name"] = agentjson::Value(layer->name());
        return agentjson::dump(out);
    }
    if (name == "layer.setRenderer") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int id = command.getInt("id", -1);
        Layer* layer = layerById(id);
        if (!layer) return error("unknown layer id");
        if (layer->isGlobal()) return error("global layers are always solid");
        const std::string rendererName = agentLower(command.getString("renderer", "solid"));
        LayerRendererType rendererType = LayerRendererType::Solid;
        if (rendererName == "solid") rendererType = LayerRendererType::Solid;
        else if (rendererName == "water") rendererType = LayerRendererType::Water;
        else if (rendererName == "video") rendererType = LayerRendererType::Video;
        else return error("renderer must be solid, water or video");
        sceneRenderer->removeAllLayerMeshes(layer->id());
        layer->setRenderer(rendererType);
        repopulateLayer(layer->id());
        out["id"] = agentjson::Value(static_cast<double>(layer->id()));
        out["renderer"] = agentjson::Value(rendererName);
        return agentjson::dump(out);
    }

    // ── Brush ─────────────────────────────────────────────────────────────
    if (name == "brush.list") {
        out["brush"] = brushState();
        return agentjson::dump(out);
    }
    if (name == "brush.add") {
        brushManager.addEntry();
        BrushEntry* entry = brushManager.getSelectedEntry();
        if (!entry) return error("failed to add brush");
        std::string e;
        if (!agentApplyBrushFields(command, *entry, e)) return error(e);
        out["index"] = agentjson::Value(static_cast<double>(brushManager.getSelectedIndex()));
        out["brush"] = agentBrushJson(*entry, brushManager.getSelectedIndex(), true);
        return agentjson::dump(out);
    }
    if (name == "brush.select") {
        const int index = command.getInt("index", -1);
        if (index < 0 || static_cast<size_t>(index) >= brushManager.entries.size())
            return error("index out of range");
        brushManager.setSelectedIndex(index);
        out["index"] = agentjson::Value(index);
        return agentjson::dump(out);
    }
    if (name == "brush.set") {
        BrushEntry* entry = brushManager.getSelectedEntry();
        if (!entry) return error("no brush entries");
        std::string e;
        if (!agentApplyBrushFields(command, *entry, e)) return error(e);
        out["brush"] = agentBrushJson(*entry, brushManager.getSelectedIndex(), true);
        return agentjson::dump(out);
    }
    if (name == "brush.apply" || name == "brush.stroke") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        BrushEntry entry;
        glm::vec3 sweepStart(0.0f);
        if (name == "brush.stroke") {
            std::string parseErr;
            if (!agentApplyBrushFields(command, entry, parseErr)) return error(parseErr);
            glm::vec3 from, to;
            const bool hasFrom = agentReadVec3(command.find("from"), from);
            const bool hasTo = agentReadVec3(command.find("to"), to) ||
                               agentReadVec3(command.find("position"), to);
            if (!hasTo) return error("brush.stroke requires to or position [x,y,z]");
            if (!hasFrom) from = to;
            entry.translate = to;
            entry.previousTranslate = from;
            entry.sweepMode = true;
            sweepStart = from;
        } else {
            const BrushEntry* selected = brushManager.getSelectedEntry();
            if (!selected) return error("no brush entries");
            entry = *selected;
            sweepStart = entry.sweepMode ? entry.previousTranslate : entry.translate;
            if (entry.useInterpolation)
                entry.interpolationTarget.previousTranslate = entry.interpolationTarget.translate;
        }
        if (!world->activeScene().validLayer(entry.targetLayer))
            return error("target layer does not exist");
        if (entry.brushMode < 0 || entry.brushMode > 2)
            return error("brushMode must be 0 (add), 1 (remove) or 2 (paint)");
        const std::string deferError = deferBrush(entry, sweepStart);
        if (!deferError.empty()) return error(deferError);
        return {};
    }
    if (name == "brush.undo") {
        const std::string e = editableError();
        if (!e.empty()) return error(e);
        const int layer = command.getInt("layer", -1);
        if (!world->activeScene().validLayer(layer)) return error("unknown layer id");
        undoBrushLayer(static_cast<Layer::Id>(layer), command.getBool("group", false));
        out["layer"] = agentjson::Value(layer);
        out["undone"] = agentjson::Value(true);
        return agentjson::dump(out);
    }
    if (name == "brush.clearHistory") {
        clearBrushHistory();
        out["cleared"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    // ── Render preparation ────────────────────────────────────────────────
    // The actual capture is performed by the transport thread (HTTP /render or
    // the WS render handler) after this ack. Applying the optional camera here
    // keeps it ordered behind earlier camera commands and in front of capture.
    if (name == "render") {
        const agentjson::Value* cameraObj = command.find("camera");
        const agentjson::Value& source =
            (cameraObj && cameraObj->isObject()) ? *cameraObj : command;
        const std::string e = applyCameraObject(source);
        if (!e.empty()) return error(e);
        out["queued"] = agentjson::Value(true);
        return agentjson::dump(out);
    }

    return error("unknown cmd: " + name);
}
