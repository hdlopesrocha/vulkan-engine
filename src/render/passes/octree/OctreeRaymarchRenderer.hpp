#pragma once

#include "src/render/scene/Renderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/ssbo/VirtualSdfCacheGpu.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/geometry/octree/raymarch/progressive/gpu/ProgressiveGpuStreamingCoordinator.hpp"
#include "src/render/passes/octree/DynamicSdfRecord.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include <glm/glm.hpp>

// Octree SDF raymarch terrain path (the ONLY solid/water renderer).
//
// Owns the set-2 descriptor layout (node table + layer roots), the
// revision-shared node/root buffers, the fullscreen raymarch pipeline and the
// R1 split pair (traversal + shading).
//
// R1 split: the shipped path is two fullscreen passes.
//   1. OctreeRaymarchTrace.frag marches the octree (rmTraversePrimary), writes
//      gl_FragDepth and a per-pixel hit record into three RGBA32F colour
//      attachments (48 B/px: world position + t, geometric normal + node index,
//      root index + material + flags, accepted march iterations). No shading,
//      no shadow ray, no water composition runs there.
//   2. OctreeRaymarchShade.frag / OctreeRaymarchWaterShade.frag sample that
//      record (set 3), run the shared shading body (RaymarchShadeBody.glsl)
//      and write the final colour. The shading pipelines have depth test and
//      depth write disabled: pass 1 already wrote the depth.
// The two passes are separate dynamic-rendering scopes because a pipeline
// barrier (needed for the record layout transition) is illegal inside a
// dynamic-rendering instance (VUID-vkCmdPipelineBarrier2-None-09554). The
// march-telemetry debug views that read march-local telemetry which is
// deliberately not part of the record (needsMarchTelemetry()) use the small telemetry-only
// OctreeRaymarchTelemetry.frag pipeline; there is no monolithic full-shading
// fallback.
//
// The table covers EVERY terrain layer (Solid + Water): the shader marches all
// layer roots and keeps the nearest hit, so solid and water surfaces occlude
// each other in one pass. Solid hits shade through the shared solid surface
// body (raster-style three-brush barycentric blending, tessellation
// displacement folded into the SDF, LOD-locked SDF/cloud shadows, optional inline RT
// reflections/contact shadows); water hits take the water-surface shading
// branch (layer tint + Fresnel + specular, opaque because the pass writes the
// solid color/depth targets).
// The table itself is built by the CPU (Scene::buildRaymarchTable) on a debounce
// and published here only when its revision differs from the slot's revision.
// Revision buffers are device-local and allocated on first use, so an empty
// scene reserves nothing; a cleared table releases them.
//
// Synchronization: upload() is called from MyApp::update(), which runs after
// the frame-slot fence wait (VulkanApp::drawFrame). A published revision is
// immutable: the upload submission copies the host staging arena into the new
// device-local buffers and waits on the graphics queue before the slot is
// rebound, and its TRANSFER_WRITE -> SHADER_READ barrier publishes both buffers
// to the fragment march and the derive compute pass. A slot that first uses a
// revision records OctreeDerive.comp and barriers its writes to that slot's
// march (see recordDerive()).
class SdfWallDestructionSimulation;
class SdfMasonryWallSimulation;

class OctreeRaymarchRenderer : public Renderer {
public:
    static constexpr uint32_t RAYMARCH_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;

    // Hit-record attachments (R1). Fixed at 3 x RGBA32F; must stay in sync with
    // the output locations in OctreeRaymarchTrace.frag and the set-3 sampler
    // bindings in OctreeRaymarchShade.frag.
    static constexpr uint32_t HIT_RECORD_ATTACHMENTS = 3;
    static constexpr VkFormat HIT_RECORD_FORMAT = VK_FORMAT_R32G32B32A32_SFLOAT;
    // Base OctreeRaymarchPush bytes (72 B) used by every normal/telemetry/
    // shading pipeline layout; the experimental SVSO trace layout separately
    // ranges over the full 104 B PushConstants (append-only fields).
    static constexpr VkDeviceSize kBasePushSize = 72;

    // Hard CPU-side cap: NODE_CAP nodes * 96 B ≈ 672 MiB per frame slot. The
    // wide Lisbon map (40 x 50 km at 125 m), its water
    // slab and the five landmark layers need ~1.9M nodes; the nine tree layers
    // add ~220k (about 2.1M total). The breadth-first walk stores the shallow
    // levels whole and prunes the deepest surface children when a scene exceeds
    // the cap; the parent's trilinear field keeps those regions continuous
    // instead of leaving holes. Larger scenes degrade the same way.
    //
    // T7: upload() refuses (and logs) a table whose node vector exceeds
    // maxNodes() or NODE_CAP; the old silent std::min() truncation is gone.
    // Madeira is an 11-root scene (terrain + water + nine forest roots) whose
    // 720 OSM-density-driven trees push the stored table to ~3.26M nodes, past
    // the original 3.15M cap; a cap overflow falls back to an equal per-layer
    // budget, which prunes the deepest nodes first and thins exactly the dense
    // groves. The OSM inland-water extract (58 lakes + 1024 rivers stamped on
    // 8 m tiles) then added ~1.9M water nodes on its own: with the forest that
    // is ~4.9M, so 4.19M was no longer enough and the table would have been
    // refused outright. The 48 m wide, 16 m deep river prisms that keep the
    // ribbons continuous through the distance LOD add another ~0.6M, so the
    // full Madeira extract now stores ~5.4M nodes. 7.34M keeps it at ~73%
    // while Lisbon stays at ~2.1M (and 3 x 672 MiB of node buffers still fits
    // the target GPUs).
    static constexpr size_t NODE_CAP = 7'340'032;
    // Hard shader root limit: mirrors RM_MAX_ROOTS in
    // shaders/includes/octree/RaymarchPrelude.glsl, whose root-interval arrays
    // are sized RM_MAX_ROOTS at compile time. The two constants must match:
    // raising this one without raising the GLSL value (and rebuilding the
    // shaders) would silently drop every root past the GLSL bound, so upload()
    // refuses such a table instead and init() logs the requirement (T7).
    //
    // T7 raised the pair from 16 to 32 after Lisbon published exactly 16/16
    // (100%, zero root headroom) while still holding 42.7% node headroom. The
    // new point is 16/32 (50%). 32 is also the largest count the per-frame
    // hidden-root gate can address: PushConstants::hiddenRootMask is one
    // 32-bit word (asserted below), so a 33rd root would need a second mask.
    // The root buffer is 32 * 48 B = 1536 B, far below ROOT_CAP * 48 B =
    // 12 KiB and below the 128 MiB minimum VkPhysicalDeviceLimits::
    // maxStorageBufferRange every Vulkan 1.3 device guarantees; init() still
    // checks the runtime range and logs the budget.
    static constexpr size_t SHADER_MAX_ROOTS = 32;
    // Upper bound the buffer/descriptor model was sized for. It is inactive
    // while SHADER_MAX_ROOTS is the publish gate; a future paged root table
    // would use it as the page capacity. Kept so callers/docs do not grow the
    // root buffer past the layout the shader was designed against.
    static constexpr size_t ROOT_CAP = 256;
    static_assert(SHADER_MAX_ROOTS <= ROOT_CAP,
                  "the shader root limit must fit the root-buffer ceiling");
    static_assert(SHADER_MAX_ROOTS <= 32,
                  "hiddenRootMask is one 32-bit word; a larger root count "
                  "needs a second visibility word before the publish gate");

    // Primary camera-ray step budget (T1 step-budget A/B). init() reads the
    // optional VULKAN_PRIMARY_STEPS environment value once, clamps it into
    // [kPrimaryStepsMin, kPrimaryStepsMax] and every raymarch push carries it in
    // PushConstants::primarySteps. The shader's RM_MAX_STEPS is the default, so
    // 1024 reproduces the historical march bit for bit; the shadow budget has
    // its own constants and is not affected.
    static constexpr uint32_t kPrimaryStepsMin = 64;
    static constexpr uint32_t kPrimaryStepsMax = 16384;
    static constexpr uint32_t kPrimaryStepsDefault = 16384;

    // PushConstants::flags bits (shared with RaymarchPrelude.glsl RM_FLAG_*).
    // Exact optimizations are on by default and can be disabled together for
    // an in-binary reference A/B with VULKAN_RAYMARCH_OPT=0 (or a numeric
    // subset bitmask). The water distance caps stay opt-in and default off.
    static constexpr uint32_t kFlagsRootIntervalReuse = 1u;
    static constexpr uint32_t kFlagsFastChildExit = 2u;
    static constexpr uint32_t kFlagsWaterDistanceCaps = 4u;
    // Opt-in experimental only: skipping stored Empty/Solid children when the
    // coarse screen-space LOD gate stops descent changed distant terrain
    // shading/silhouette samples on Main (mean image diff 0.040 vs the 0.0008
    // same-binary noise floor), so it is not part of the default exact mask.
    static constexpr uint32_t kFlagsCoarseLodChildSkip = 8u;
    // Opt-in experimental only: refunds pure-descent iterations from the march
    // budget, which changes budget-limited displaced/snow coverage (fills holes
    // on grazing rays). Not part of the exact default; enable explicitly with
    // VULKAN_RAYMARCH_OPT bit 16 for experiments only.
    static constexpr uint32_t kFlagsBatchDescent = 16u;
    static constexpr uint32_t kFlagsShadowExact = 32u;
    static constexpr uint32_t kFlagsPrimarySkyClear = 64u;
    static constexpr uint32_t kFlagsPrimaryFrustumMask = 128u;
    static constexpr uint32_t kFlagsChildDisplacedBounds = 256u;
    // Opt-in experimental only: reconstructing the shading ancestor stack from
    // the hit position changed derivative/ring neighbourhoods on Main (mean
    // image diff 0.013 vs the 0.0008 noise floor), so it is excluded from the
    // default exact mask until the ancestor selection is made bit-exact.
    static constexpr uint32_t kFlagsAncestorStack = 512u;
    static constexpr uint32_t kFlagsExactOptimizations =
        kFlagsRootIntervalReuse | kFlagsFastChildExit | kFlagsShadowExact |
        kFlagsPrimarySkyClear | kFlagsPrimaryFrustumMask |
        kFlagsChildDisplacedBounds;  // 483
    static constexpr uint32_t kFlagsAll = kFlagsExactOptimizations |
        kFlagsWaterDistanceCaps | kFlagsCoarseLodChildSkip |
        kFlagsBatchDescent | kFlagsAncestorStack;  // 1023

    // PushConstants::visibilityFlags bits (mirror shaders/includes/RayVisibility.glsl).
    static constexpr uint32_t kVisibilityFlagEnabled = 8u;
    static constexpr uint32_t kVisibilityFlagStats = 16u;

    // Ray visibility / opacity defaults (all overridable from init() env).
    static constexpr float kOpacityThresholdDefault = 0.995f;
    static constexpr uint32_t kOpacityLayersDefault = 8u;
    static constexpr uint32_t kOpacityLayersMax = 16u;
    static constexpr float kVisibilityEpsilonDefault = 1.0f / 4096.0f;

    // Unified ray transport defaults / clamping (A/B flags + bounded medium).
    static constexpr uint32_t kTransportFlagsMax = 15u;
    static constexpr uint32_t kTransportMediumStepsMin = 2u;
    static constexpr uint32_t kTransportMediumStepsMax = 16u;
    static constexpr uint32_t kTransportMediumStepsDefault = 8u;
    static constexpr float kTransportContributionEpsilonMax = 0.05f;
    static constexpr float kTransportContributionEpsilonDefault = 0.01f;

    struct PushConstants {
        glm::vec4 viewport;         // xy = solid target extent, zw unused
        uint32_t rootCount = 0;     // roots uploaded for this frame slot
        uint32_t tableVersion = 0;  // low 32 bits of the table revision
        uint32_t nodeCount = 0;     // records uploaded for this frame slot
        uint32_t flags = 0;         // bit1 = cheap child-exit test
        // Per-frame root visibility gate (see setHiddenRootMask). Bit i hides
        // table root i in every march (camera, shadow, water-bed).
        uint32_t hiddenRootMask = 0;
        // Primary camera-ray step budget (T1 step-budget A/B). Clamped from
        // VULKAN_PRIMARY_STEPS in init() to [kPrimaryStepsMin, kPrimaryStepsMax]
        // and pushed by every raymarch draw. The default 1024 is the shader's
        // RM_MAX_STEPS, so an unset environment is byte-identical to the
        // historical march; shadow rays keep their separate budget.
        uint32_t primarySteps = kPrimaryStepsDefault;
        // Ray visibility map / opacity accumulation controls.
        float opacityThreshold = kOpacityThresholdDefault;
        uint32_t visibilityFlags = 0;
        uint32_t opacityLayers = kOpacityLayersDefault;
        float visibilityWeightEpsilon = kVisibilityEpsilonDefault;
        // Unified ray transport A/B controls (RayTransport.glsl): bit flags,
        // bounded-medium segment budget, contribution epsilon. The last word
        // is the per-frame primary-camera-only root mask (was reserved).
        uint32_t transportFlags = 0;
        uint32_t transportMediumSteps = kTransportMediumStepsDefault;
        float transportContributionEpsilon = kTransportContributionEpsilonDefault;
        uint32_t primaryRootMask = 0xFFFFFFFFu;
        // Shared Virtual SDF Octree (SVSO) runtime controls + cache revision.
        // 104 B total, still inside the 128 B minimum push-constant budget.
        uint32_t virtualFlags = 0;
        uint32_t virtualMaxDepth = 3;
        uint32_t virtualMaxNodes = 64;
        float virtualMinCellSize = 0.1f;
        uint32_t virtualStrategy = 0;
        uint32_t virtualTableRevHi = 0;
        uint32_t virtualMaterialRevLo = 0;
        uint32_t virtualMaterialRevHi = 0;
    };
    static_assert(offsetof(PushConstants, hiddenRootMask) == 32,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, primarySteps) == 36,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, opacityThreshold) == 40,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, visibilityFlags) == 44,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, opacityLayers) == 48,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, visibilityWeightEpsilon) == 52,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, transportFlags) == 56,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, transportMediumSteps) == 60,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, transportContributionEpsilon) == 64,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, primaryRootMask) == 68,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualFlags) == kBasePushSize,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualMaxDepth) == 76,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualMaxNodes) == 80,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualMinCellSize) == 84,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualStrategy) == 88,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualTableRevHi) == 92,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualMaterialRevLo) == 96,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, virtualMaterialRevHi) == 100,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(sizeof(PushConstants) == 104,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");

    OctreeRaymarchRenderer() = default;
    ~OctreeRaymarchRenderer() override = default;

    // Per-frame shader-variant request, set in MyApp::preRenderPass() from the
    // active procedural brush set:
    //   * `proceduralTrace` selects the procedural geometry-only trace/telemetry
    //     module when a live 3D procedural SDF CSG field is active
    //     (displacement master on + active procedural relief);
    //   * `proceduralShade` selects the full procedural shading modules when
    //     any active procedural brush evaluates the live 3D material shading.
    // Loaded-only frames leave both false and never bind a procedural variant.
    // The first request queues the heavy procedural pipelines on
    // PipelineManager::asyncCompiler() (High priority) and keeps the flat
    // variant bound until the worker publishes the finished handles, so the
    // frame thread never blocks on a cold RADV shader compile. The selected
    // variant is logged once per change.
    void setProceduralShaderRequired(bool proceduralTrace, bool proceduralShade) {
        proceduralTraceRequested_.store(proceduralTrace,
                                        std::memory_order_release);
        proceduralShadeRequested_.store(proceduralShade,
                                        std::memory_order_release);
    }

    // Scene-scoped request for the compact live-stadium procedural shading
    // module. It is only used when the renderer also detects RADV Mesa 25.2.8
    // (where the full procedural solid-shade module SIGSEGVs during ACO cold
    // compilation); other drivers keep the normal procedural module.
    void setStadiumCompactShader(bool enabled) {
        stadiumCompactShaderRequested_.store(enabled, std::memory_order_release);
    }
    // Vehicle Lab compact flat shading module selection (RADV ACO-safe flat
    // module with automotive PBR/clearcoat/transmission retained).
    void setVehicleCompactFlatShader(bool enabled) {
        vehicleCompactFlatShaderRequested_.store(enabled, std::memory_order_release);
    }
    // Human/anatomy compact flat shading module selection (RADV ACO-safe flat
    // module retaining the full dynamic character field, skin sidecar, hair
    // block/BVH, hair shading and character diagnostic views; static feedback
    // uses a compact Lambert/sky response).
    void setCharacterCompactFlatShader(bool enabled) {
        characterCompactFlatShaderRequested_.store(enabled,
                                                   std::memory_order_release);
    }

    // True while a requested procedural variant is still compiling
    // asynchronously (or its handle has not been adopted yet). Headless
    // capture/benchmark gating uses this so the ready-frame count and exit
    // screenshot wait for the requested variant instead of measuring the flat
    // fallback; interactive rendering never blocks on it.
    bool proceduralPipelinesPending() const {
        const bool traceRequested =
            proceduralTraceRequested_.load(std::memory_order_acquire);
        const bool shadeRequested =
            proceduralShadeRequested_.load(std::memory_order_acquire);
        if (traceRequested) {
            // While an SVSO virtual trace is requested it supersedes the
            // normal procedural trace compile (resolveShaderVariants skips
            // that job). Wait for the virtual pipeline instead; if the
            // virtual compile fails the normal procedural trace fallback is
            // requested and gated normally.
            const bool virtualRequested =
                virtualTraceRequested_.load(std::memory_order_acquire);
            const bool virtualFailed =
                virtualTraceFailed_.load(std::memory_order_acquire);
            if (virtualRequested && !virtualFailed) {
                if (!virtualTraceReady_.load(std::memory_order_acquire))
                    return true;
            } else if (
                !proceduralTraceReady_.load(std::memory_order_acquire) &&
                !proceduralTraceFailed_.load(std::memory_order_acquire)) {
                return true;
            }
        }
        if (shadeRequested) {
            if (!proceduralShadeReady_.load(std::memory_order_acquire) &&
                !proceduralShadeFailed_.load(std::memory_order_acquire))
                return true;
            if (proceduralWaterShadingEnabled_ &&
                !proceduralWaterReady_.load(std::memory_order_acquire) &&
                !proceduralWaterShadeFailed_.load(std::memory_order_acquire))
                return true;
        }
        if (virtualTraceRequested_.load(std::memory_order_acquire) &&
            !virtualTraceReady_.load(std::memory_order_acquire) &&
            !virtualTraceFailed_.load(std::memory_order_acquire))
            return true;
        if (compressedPipelinesPending_.load(std::memory_order_acquire))
            return true;
        return false;
    }

    // Builds the set-2 layout/pool/sets, the fullscreen raymarch pipeline and
    // the lazy per-frame table buffers. Safe to call once; SceneRenderer owns
    // the lifetime.
    //
    // T10: every raymarch pipeline (split traversal, split shading, the lazy
    // march-telemetry debug pipeline and the derive compute pass) is announced
    // before its vkCreate*Pipelines call and logs its own elapsed compile time
    // afterwards, at default verbosity. init() also logs one pipeline variant
    // fingerprint (FNV-1a over the six SPIR-V modules this renderer loads),
    // so a run log states which shader variant produced its compile times.
    void init(VulkanApp* app);
    void cleanup(VulkanApp* app) override;

    // Maximum node count that fits the device's storage-buffer descriptor
    // range. MyApp passes this to Scene::buildRaymarchTable so every child
    // index in the table is addressable.
    size_t maxNodes() const { return maxNodes_; }

    // Publish the persistent surface-water / GPU-rain SSBO on octree set 2
    // binding 6 for every frame-in-flight slot. Pass VK_NULL_HANDLE to restore
    // the zeroed dummy binding (feature disabled). Call when the buffer handle
    // changes while no frame is in flight (or right after init before the
    // first submit).
    void setSurfaceWaterBuffers(VkBuffer mainBuffer);

    // Per-frame root visibility bits: bit i silences table root i. The
    // impostor hand-off keeps a static layer's SDF resident in the table (built
    // once) and hides the root here while the billboards own the distance, so
    // the switch costs no rebuild and no upload. Bits must be recomputed from
    // the current root list whenever the table revision changes, because root
    // indices are only stable within one revision.
    void setHiddenRootMask(uint32_t mask) { hiddenRootMask_ = mask; }
    uint32_t hiddenRootMask() const { return hiddenRootMask_; }
    // Unified ray transport runtime controls (called from MyApp::preRenderPass
    // after clamping; values are pushed with every raymarch draw). `flags`
    // bits: 1 unified traversal, 2 adaptive medium, 4 interval merging,
    // 8 contribution termination.
    void setRayTransport(uint32_t flags, uint32_t mediumSteps,
                         float contributionEpsilon) {
        const uint32_t nextFlags = std::min(flags, kTransportFlagsMax);
        const uint32_t nextSteps = std::clamp(
            mediumSteps, kTransportMediumStepsMin, kTransportMediumStepsMax);
        const float nextEps = std::clamp(
            contributionEpsilon, 0.0f, kTransportContributionEpsilonMax);
        const bool changed = nextFlags != transportFlags_ ||
            nextSteps != transportMediumSteps_ ||
            nextEps != transportContributionEpsilon_;
        transportFlags_ = nextFlags;
        transportMediumSteps_ = nextSteps;
        transportContributionEpsilon_ = nextEps;
        if (changed) logRayTransportOnce();
    }
    uint32_t rayTransportFlags() const { return transportFlags_; }
    uint32_t rayTransportMediumSteps() const { return transportMediumSteps_; }
    float rayTransportContributionEpsilon() const {
        return transportContributionEpsilon_;
    }

    // Experimental Shared Virtual SDF Octree runtime controls (SVSO). The
    // feature is disabled by default; `proceduralActive`/`debugViewActive`
    // decide whether the separate OctreeRaymarchVirtualTrace pipeline is
    // requested (compiled asynchronously on the pipeline compiler). All fields
    // are sanitized here; the shader only ever sees clamped values.
    void setVirtualSdfConfig(bool enableLocal, bool enableShared,
                             uint32_t maxDepth, uint32_t maxNodes,
                             float minCellSize, uint32_t strategy,
                             bool detailedStats, uint64_t materialRevision,
                             bool proceduralActive, bool debugViewActive);
    bool virtualSdfLocalEnabled() const { return virtualLocalEnabled_; }
    bool virtualSdfSharedEnabled() const { return virtualSharedEnabled_; }
    uint32_t virtualSdfFlags() const { return virtualFlags_; }
    uint32_t virtualSdfMaxDepth() const { return virtualMaxDepth_; }
    uint32_t virtualSdfMaxNodes() const { return virtualMaxNodes_; }
    float virtualSdfMinCellSize() const { return virtualMinCellSize_; }
    uint32_t virtualSdfStrategy() const { return virtualStrategy_; }
    uint64_t virtualSdfMaterialRevision() const { return virtualMaterialRevision_; }
    // Number of leading root entries the shader must visit. Root visibility
    // trims trailing hidden roots (the scene forest is ordered last) so the
    // root loops do not pay for them at all. UINT32_MAX = use the full table.
    void setVisibleRootCount(uint32_t count) { visibleRootCount_ = count; }
    uint32_t visibleRootCount() const { return visibleRootCount_; }

    // Publish `table` into the frame slot's buffers. Cheap when the slot
    // already holds this revision (the common case: rebuilds are debounced).
    // An actual upload marks the slot for recordDerive().
    //
    // T7 (budget): once per published revision this logs
    //   budget revision=<v> roots=<n>/<RM_MAX_ROOTS> (<pct>%) nodes=<n>/<NODE_CAP> (<pct>%)
    // plus a WARNING line per metric at >= 80%. A table that overflows the
    // shader root limit, NODE_CAP or the device descriptor range is refused
    // (logged) and the slot keeps its previous revision; the silent
    // std::min() truncation is gone.
    //
    // T8 (upload cost): revisions are immutable and shared, so a republish
    // still allocates fresh device buffers, but only the node pages whose
    // bytes changed are gathered on the host; the unchanged ranges are
    // device-copied from the previous revision's node buffer. The first
    // revision, a content-hash/layout mismatch, a base that is already gone
    // or derived too recently, and tables whose changed set covers most of
    // the buffer fall back to the full host upload. See upload() and the
    // README notes for the staging-arena lifetime and memory contract.
    //
    // T8 verification: VULKAN_OCTREE_PUBLISH_HASH=1 (read in init(), debug /
    // verification only) appends `hash=<16 hex>` to every publish/adopt line:
    // octreeRaymarchTableHash() of the exact uploaded bytes, so a partial and
    // a full publish of the same table can be compared across runs without
    // reading the rendered frame. It hashes the whole node table, so it is
    // deliberately off by default (a 2.4M-node Lisbon table is ~230 MB).
    void upload(uint32_t frameIndex, const OctreeRaymarchTable& table);

    // Task F opt-in progressive GPU streaming (VULKAN_PROGRESSIVE_GPU_STREAMING=1).
    // The consumer supplies an immutable Task D node set and its authoritative
    // Task E source identity. The coordinator plans/validates exact upload
    // ranges and CPU mirror parity; the renderer executes the actual immutable
    // T8 partial/full GPU transfer and frame-slot publication. Disabled by
    // default: callers must keep using upload() when this returns false.
    bool progressiveGpuStreamingEnabled() const {
        return progressiveGpuStreamingEnabled_;
    }
    bool hasPublishedProgressiveGpuRepresentation() const;
    bool uploadProgressive(uint32_t frameIndex,
                           const ProgressiveNodeSet& nodeSet,
                           const ProgressiveSourceIdentity& authoritativeSource,
                           bool freshBase = false);
    // Frame-safe rebinding of the current slot to the already-published
    // progressive revision (no-op/new upload attempts are handled separately).
    bool pumpProgressiveGpuStreaming(uint32_t frameIndex);
    void invalidateProgressiveGpuSource(uint64_t contentEpoch);
    void resetProgressiveGpuStreaming();
    const ProgressiveGpuStreamingCoordinator* progressiveGpuCoordinator() const {
        return progressiveGpuCoordinator_.get();
    }

    // Publish the flat packed compressed SDF scene table (set 2 binding 2)
    // for `frameIndex`. Revisions are immutable and shared across slots like
    // the node table; the first publish is a full upload, later revisions copy
    // unchanged 64 KiB pages from the previous compressed device buffer and
    // transfer only changed pages (incremental upload). Passing an empty word
    // vector releases the slot's compressed revision and binds a zeroed header
    // dummy so the compressed shader variant falls back to the original node
    // field cleanly. `version` must increase whenever `words` changes.
    void uploadCompressed(uint32_t frameIndex,
                          const std::vector<uint32_t>& words, uint64_t version);
    bool compressedTableActive() const {
        return compressedActive_.load(std::memory_order_acquire);
    }

    // Dynamic SDF scene layer (set=2 bindings 3/4/5): analytic SDF bodies
    // outside the static octree (the brick wall, projectile, Voronoi fragments
    // and debris). `uploadDynamicSdf` copies the current simulation snapshot
    // into the frame slot's host-visible buffers after that slot's fence wait;
    // recordTraversalPass publishes the host writes with a HOST_WRITE ->
    // FRAGMENT_SHADER barrier. Passing nullptr clears the dynamic list.
    void setDynamicSdfSimulation(const SdfWallDestructionSimulation* simulation) {
        dynamicSdfSimulation_ = simulation;
    }
    // Individual-brick masonry simulation (Real Brick Wall Destruction).
    // When set and enabled it uploads one compact record per brick plus the
    // shared mortar backing and debris; precedence is override > masonry >
    // Voronoi wall simulation.
    void setDynamicSdfMasonrySimulation(const SdfMasonryWallSimulation* simulation) {
        dynamicSdfMasonrySimulation_ = simulation;
    }
    // Direct analytic body list for time-authored cinematic dynamic SDF
    // scenes (for example the brick-text construction). When non-null it takes
    // precedence over the wall-destruction simulation; records are copied up
    // to kDynamicSdfMaxBodies by uploadDynamicSdf().
    void setDynamicSdfBodiesOverride(const std::vector<DynamicSdfBodyGpu>* bodies) {
        dynamicSdfBodiesOverride_ = bodies;
    }
    // Optional combined-character SDF word buffer (set=2 binding=7); used
    // when the override body list contains a kCharacterField record.
    void setDynamicSdfCharacterWordsOverride(
        const std::vector<glm::vec4>* words) {
        dynamicSdfCharacterWordsOverride_ = words;
    }
    void uploadDynamicSdf(uint32_t frameIndex);
    uint32_t dynamicSdfBodyCount(uint32_t frameIndex) const;
    uint32_t dynamicSdfPlaneCount(uint32_t frameIndex) const;
    uint32_t dynamicSdfCharacterWordCount(uint32_t frameIndex) const;
    // True when the published octree table contains a water-kind layer root;
    // the flat water shading pipeline is compiled lazily only when needed.
    bool hasWaterLayer() const { return waterRootsPresent_; }

    // Publish the shared revision's host-side table/root upload and, when the
    // revision has not been derived yet, run the once-per-revision payload
    // derive pass (OctreeDerive.comp) before the march. MUST be recorded OUTSIDE any
    // dynamic rendering scope: HOST is not a framebuffer-space stage, and
    // vkCmdPipelineBarrier2 / compute dispatches inside
    // vkCmdBeginRendering/vkCmdEndRendering are illegal. Call immediately
    // before beginning the solid color pass.
    void recordDerive(VkCommandBuffer cmd, uint32_t frameIndex);

    // Make the host writes to the shared revision's mapped table/root buffers
    // visible to fragment shader reads. Kept for the fragment-only fallback
    // path; MyApp records recordDerive(), which calls this when no derive pass
    // runs. The T8 publish path barriers its own transfer submission, so this is
    // a no-op for the shipped path.
    void recordHostWriteBarrier(VkCommandBuffer cmd);

    // Record the march-telemetry debug pass into the already-begun solid
    // color+depth scope. Runs the telemetry-only shader and is valid only when
    // needsMarchTelemetry(debugMode) is true (other modes are ignored). Normal
    // frames must use recordTraversalPass() + drawShading().
    void drawTelemetry(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                       uint32_t width, uint32_t height,
                       VkDescriptorSet mainSet, int debugMode);

    // ── R1 split pair ───────────────────────────────────────────────────────
    // Debug views whose pixels read march-local telemetry (rmDebugIterations /
    // rmDebugStep / rmDebugResidual / rmDebugDisplacement) which is not part of
    // the hit record. Those five frames use the telemetry-only pipeline; every
    // other view - including water, DEBUG_MODE_OCTREE_SDF_RAYMARCH,
    // DISPLACED_NORMALS and the shadow/LOD contract views - runs the split pair.
    static bool needsMarchTelemetry(int debugMode);

    // Pass 1: records the hit-record + depth dynamic-rendering scope, the
    // traversal draw and the record->shading barrier, and leaves this slot's
    // hit-record images in SHADER_READ_ONLY_OPTIMAL. MUST be called OUTSIDE
    // any dynamic-rendering scope, before the solid colour+depth scope.
    // Returns true when the split path was recorded; the caller must then open
    // the solid colour scope with beginColorDepthPassLoadDepth() (the depth was
    // cleared here) and call drawShading(). Returns false for telemetry views
    // and when the split pair/targets are unavailable; the caller must not
    // substitute a full-shading or telemetry draw in that case.
    bool recordTraversalPass(VkCommandBuffer cmd, VulkanApp* app,
                             uint32_t frameIndex, uint32_t width, uint32_t height,
                             VkImageView depthView, VkDescriptorSet mainSet,
                             int debugMode);

    // Pass 2: hit record -> final colour. Records only the fullscreen draws
    // into the caller's already-begun solid colour+depth scope; it never
    // touches the depth attachment (depth test rejects misses, depth write is
    // disabled). drawShading() records both specialised pipelines in order;
    // drawSolidShading()/drawWaterShading() allow the caller to timestamp them
    // separately (used by MyApp's profiler).
    void drawShading(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                     uint32_t width, uint32_t height,
                     VkDescriptorSet mainSet, VkDescriptorSet brushSet);
    void drawSolidShading(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                          uint32_t width, uint32_t height,
                          VkDescriptorSet mainSet, VkDescriptorSet brushSet);
    void drawWaterShading(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                          uint32_t width, uint32_t height,
                          VkDescriptorSet mainSet);

    // CPU primary-only root visibility inputs: recomputed once per frame by
    // MyApp from the active camera, displacement and snow state. The renderer
    // evaluates them against the exact revision a frame slot binds, producing
    // a 32-bit primaryRootMask and the O(1) upward-sky flag; secondary rays
    // (shadows, reflections, GI) still use hiddenRootMask only.
    void setPrimaryView(const glm::mat4& viewProjection,
                        const glm::vec3& viewPosition,
                        bool displacementEnabled,
                        bool tessellationEnabled,
                        float displacementMaxBound,
                        bool snowActive,
                        float snowHeightBound);

    // Exact optimization A/B flag word (VULKAN_RAYMARCH_OPT in init()) and
    // depth-rejection toggle (VULKAN_SHADE_DEPTH_REJECT in init()).
    uint32_t exactOptimizationFlags() const { return exactOptFlags_; }
    bool shadeDepthRejectionEnabled() const { return shadeDepthReject_; }

    // Accessors for auxiliary full-screen passes that reuse the octree shadow
    // library (currently the volumetric sunlight pass). The returned set-2
    // layout/sets are the exact node/root/compressed/dynamic tables bound to
    // the terrain march; buildAuxiliaryPushConstants() fills the shared 72-byte
    // push block with the slot's published revision state (visibility-map
    // flags cleared so the auxiliary pass never writes ray-visibility data).
    VkDescriptorSetLayout octreeDescriptorSetLayout() const { return setLayout_; }
    VkDescriptorSet octreeDescriptorSet(uint32_t frameIndex) const {
        return sets_[frameIndex % RAYMARCH_FRAMES];
    }
    bool buildAuxiliaryPushConstants(uint32_t frameIndex, uint32_t width,
                                     uint32_t height,
                                     PushConstants& out) const;

    // Destroys and recreates the per-frame hit-record images for the new solid
    // target size. Called from SceneRenderer::onSwapchainResized, which is
    // idle-safe, so in-flight frames never reference a destroyed image.
    void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height);

private:
    // One per-frame-in-flight hit-record attachment. everTransitioned tracks
    // whether the image has left VK_IMAGE_LAYOUT_UNDEFINED (the barrier before
    // the traversal pass needs the real old layout).
    struct HitRecordTarget {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        bool everTransitioned = false;
    };
    // One immutable table revision shared by every frame slot that displays
    // it. users counts the slot descriptors currently pointing here; when it
    // reaches zero the buffers are destroyed (the last user has passed its
    // fence). This is the F18 lifetime protocol.
    struct RootBounds {
        glm::vec4 surfaceMin{0.0f};
        glm::vec4 surfaceMax{0.0f};
        glm::vec4 cubeMinSize{0.0f};
        uint32_t kind = 0;
    };
    struct SharedRevision {
        Buffer node;
        Buffer root;
        std::vector<RootBounds> rootBounds;
        uint64_t version = 0;
        uint32_t nodeCount = 0;
        uint32_t rootCount = 0;
        uint32_t users = 0;
        bool derived = false;
        // T8: frame slot and upload serial at which recordDerive() first
        // inserted the derive dispatch for this revision. The next upload()
        // call for the same slot runs after that slot's fence wait, so a later
        // publish may read this revision's node buffer as a copy source only
        // once slotUploadSerial_[derivedSlot] has advanced past derivedSerial.
        // Record fields are re-derived in the new revision, so this is a
        // liveness guard for the buffer read, not a data dependency.
        uint32_t derivedSlot = 0;
        uint64_t derivedSerial = 0;
        ProgressiveGpuRepresentationMetadata progressiveMetadata{};
        bool hasProgressiveMetadata = false;
    };
    struct DynamicSdfSlot {
        Buffer bodies;
        Buffer planes;
        Buffer params;
        Buffer characterWords;
        uint32_t bodyCount = 0u;
        uint32_t planeCount = 0u;
        uint32_t characterWordCount = 0u;
    };
    bool createDynamicSdfBuffers(VulkanApp* app);
    void destroyDynamicSdfBuffers(VulkanApp* app);

    // One immutable compressed scene-table revision shared by frame slots.
    struct CompressedRevision {
        Buffer buffer;
        uint32_t wordCount = 0;
        uint64_t version = 0;
        uint32_t users = 0;
    };
    // T8 persistent host staging arena. It mirrors the most recently published
    // revision's host bytes: node records at offset 0, root entries at
    // nodeBytes. It is both the diff reference for the next revision and the
    // transfer source for the changed ranges, so a publish never allocates or
    // zero-fills a full-size staging buffer. Capacity grows to the largest
    // table this renderer publishes; a growth (or a failed allocation)
    // invalidates the mirror and forces the next publish through the full host
    // path. HOST_COHERENT + persistently mapped.
    struct UploadStaging {
        Buffer buffer;
        VkDeviceSize capacity = 0;
        VkDeviceSize nodeBytes = 0;
        uint32_t nodeCount = 0;
        uint32_t rootCount = 0;
        uint64_t version = 0;
        bool valid = false;
    };
    bool bindSlotRevision(uint32_t fi, int revision);
    void releaseSlotRevision(uint32_t fi);
    int acquireRevision();
    void destroyRevisionBuffers(SharedRevision& revision);
    // Compressed scene-table revisions (set 2 binding 2).
    bool bindSlotCompressed(uint32_t fi, int revision);
    void releaseSlotCompressed(uint32_t fi);
    int acquireCompressedRevision();
    void destroyCompressedRevisionBuffers(CompressedRevision& revision);
    int publishCompressedRevision(const std::vector<uint32_t>& words,
                                  uint64_t version);
    bool ensureCompressedStaging(VkDeviceSize bytes);
    void destroyCompressedStaging();
    // Creates or grows the persistent staging arena to at least `bytes`.
    // Reallocation drops the mirror (valid = false) so no stale bytes can be
    // used as a diff base. Returns false when no mapped host buffer is
    // available; upload() then uses the legacy createDeviceLocalBuffer() path.
    bool ensureUploadStaging(VkDeviceSize bytes);
    void destroyUploadStaging();
    // Publishes `table` as a new revision and returns its index, or -1 when
    // the buffers could not be created. Caller binds it to the frame slot.
    // Optional Task F metadata is attached atomically to the immutable
    // revision; ordinary upload() calls pass nullptr and clear the flag.
    int publishRevision(
        const OctreeRaymarchTable& table,
        const ProgressiveGpuRepresentationMetadata* progressiveMetadata = nullptr);
    bool ensureProgressiveGpuCoordinator();
    void resetProgressiveGpuStreamingInternal();
    // T7: one budget line per published revision plus a warning line for every
    // metric at >= 80%. Percentages use NODE_CAP and SHADER_MAX_ROOTS.
    void logBudget(uint64_t version, size_t rootCount, size_t nodeCount) const;

    // Creates/destroys the per-slot hit-record images and (re)writes the set-3
    // sampling descriptors. createHitRecordTargets is a no-op when the size is
    // already correct; it must only be called while the GPU is idle (init /
    // swapchain resize).
    bool createHitRecordTargets(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyHitRecordTargets(VulkanApp* app);
    // Per-frame 8 B/px ray visibility map (set 3 binding 3). Created with the
    // hit-record targets and resized with them; the stats buffer is a single
    // host-visible 320 B target shared by every frame (binding 4).
    bool createVisibilityTargets(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyVisibilityTargets(VulkanApp* app);
    void readVisibilityStats(VulkanApp* app);
    // Builds the small telemetry-only debug pipeline on first use. It is
    // deliberately deferred: normal frames run the split pair and never compile
    // it. There is no monolithic full-shading fallback. Variant 0 = flat, 1 =
    // procedural.
    bool ensureTelemetryPipeline(VulkanApp* app, uint32_t variant);
    // Shader variants: 0 = flat (OCTREE_NO_PROCEDURAL_SDF), 1 = procedural,
    // 2 = compressed flat, 3 = compressed procedural. Compressed variants are
    // built lazily/asynchronously only while a compressed table is active.
    static constexpr uint32_t kShaderVariantFlat = 0;
    static constexpr uint32_t kShaderVariantProcedural = 1;
    static constexpr uint32_t kShaderVariantCompressedFlat = 2;
    static constexpr uint32_t kShaderVariantCompressedProcedural = 3;
    static constexpr uint32_t kShaderVariantCount = 4;
    // Shared mailbox between the async pipeline compiler worker and this
    // renderer. The worker only owns a shared_ptr to this state (never the
    // renderer), so a SceneViewRenderer destroyed while a compile is running
    // cannot be used after free: cleanup marks cancelled, drains published
    // handles and releases them, and the worker releases anything it finishes
    // afterwards instead of writing to a dead renderer.
    struct ProceduralAsyncState {
        std::mutex mutex;
        bool cancelled = false;
        std::array<VkPipeline, kShaderVariantCount> traceReady{};
        std::array<VkPipeline, kShaderVariantCount> shadingReady{};
        std::array<VkPipeline, kShaderVariantCount> waterShadingReady{};
        std::array<bool, kShaderVariantCount> traceFailed{};
        std::array<bool, kShaderVariantCount> shadingFailed{};
        std::array<bool, kShaderVariantCount> waterShadingFailed{};
        VkPipeline virtualTraceReady = VK_NULL_HANDLE;
        bool virtualTraceFailed = false;
    };
    // Variant compilation helpers. `compileLog` prints the per-pipeline
    // compile time lines used by the T10 diagnostics.
    bool buildTracePipeline(VulkanApp* app, uint32_t variant, bool compileLog);
    bool buildShadePipelines(VulkanApp* app, uint32_t variant, bool compileLog);
    void resolveShaderVariants(VulkanApp* app, int debugMode);
    void logSelectedVariantOnce();
    // Queue the procedural variants on the unified async pipeline compiler.
    // These never call vkCreateGraphicsPipelines on the caller's thread.
    // Trace and solid shading are separate High-priority jobs so each becomes
    // usable as soon as it finishes. The full procedural water-only shading
    // module duplicates the procedural evaluator into the water path and its
    // cold RADV compile consumes unbounded memory/time on the reference
    // hardware; it is opt-in via VULKAN_PROCEDURAL_WATER=1, and otherwise the
    // water pass uses the flat water pipeline (baked procedural texture
    // fallback) while solid shading stays on the live procedural variant.
    bool enqueueProceduralTracePipeline(VulkanApp* app);
    bool enqueueProceduralShadePipeline(VulkanApp* app);
    bool enqueueProceduralWaterShadePipeline(VulkanApp* app);
    bool enqueueCompressedTracePipeline(VulkanApp* app, uint32_t variant);
    bool enqueueCompressedShadePipeline(VulkanApp* app, uint32_t variant);
    bool enqueueCompressedWaterShadePipeline(VulkanApp* app, uint32_t variant);
    bool enqueueVirtualTracePipeline(VulkanApp* app);
    void readVirtualStats(VulkanApp* app);
    // Move completed async handles into tracePipeline_/shadingPipeline_/
    // waterShadingPipeline_ on the render thread. Called by
    // resolveShaderVariants() before selecting the active variant.
    void adoptProceduralPipelines();
    // Mark the mailbox cancelled and release handles that were published but
    // not yet adopted. Called from cleanup() before the renderer is destroyed.
    void releaseProceduralMailbox(VulkanApp* app);
    // True when the split pair can run for this slot/size this frame (pipelines,
    // descriptors, images, a bound table revision and a non-telemetry view).
    bool splitPathReady(uint32_t fi, uint32_t width, uint32_t height,
                        int debugMode) const;
    // Shared draw body for the fullscreen raymarch pipelines: binds the
    // pipeline, pins the viewport/scissor to the solid extent, binds the
    // primary descriptor range starting at `firstSet` (`setCount` sets) and an
    // optional second range (`splitFirstSet`, `splitSetCount`, `splitSets`) so
    // passes can leave statically unused descriptor sets unbound, then pushes
    // `pc`.
    void recordFullscreenDraw(VkCommandBuffer cmd, uint32_t width, uint32_t height,
                              VkPipeline pipeline, VkPipelineLayout layout,
                              uint32_t firstSet, uint32_t setCount,
                              const VkDescriptorSet* sets,
                              const PushConstants& pc, VkDeviceSize pushSize,
                              bool pinDepthToOne = false,
                              uint32_t splitFirstSet = 0,
                              uint32_t splitSetCount = 0,
                              const VkDescriptorSet* splitSets = nullptr,
                              VkShaderStageFlags pushStageFlags =
                                  VK_SHADER_STAGE_FRAGMENT_BIT,
                              uint32_t vertexCount = 3u,
                              uint32_t instanceCount = 1u);
    bool ensureVirtualDebugPipeline(VulkanApp* app);
    // Fills every shared push-constant field from one revision and the
    // runtime flags. extraFlags is OR'd over exactOptFlags_ (water caps,
    // sky-clear/time flags); primaryMask is the primary-camera root mask.
    PushConstants buildPushConstants(const SharedRevision& rev,
                                     uint32_t width, uint32_t height,
                                     uint32_t extraFlags,
                                     uint32_t primaryMask) const;
    void computePrimaryVisibility(const SharedRevision& rev, uint32_t& mask,
                                  bool& skyClear) const;
    void recordShadeDraw(bool waterPipeline,
                         VkCommandBuffer cmd, VulkanApp* app,
                         uint32_t frameIndex, uint32_t width, uint32_t height,
                         VkDescriptorSet mainSet, VkDescriptorSet brushSet);

    VulkanApp* app_ = nullptr;
    // Shared empty descriptor-set layout used at dead slots 0/1 of deriveLayout_
    // and slot 1 of pipelineLayout_/virtualPipelineLayout_ so set-2/3 numbering
    // stays intact without requiring a brush descriptor set.
    VkDescriptorSetLayout emptySetLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, RAYMARCH_FRAMES> sets_{};
    std::vector<SharedRevision> revisions_;
    std::array<int, RAYMARCH_FRAMES> slotRevision_{-1, -1, -1};
    // Compressed scene-table state. Each slot binds either a shared immutable
    // compressed revision or the zeroed-header dummy buffer (slotCompressed_ < 0).
    std::vector<CompressedRevision> compressedRevisions_;
    std::array<int, RAYMARCH_FRAMES> slotCompressed_{-1, -1, -1};
    Buffer compressedDummy_{};
    Buffer surfaceWaterDummy_{};
    Buffer compressedStaging_{};
    const SdfWallDestructionSimulation* dynamicSdfSimulation_ = nullptr;
    const SdfMasonryWallSimulation* dynamicSdfMasonrySimulation_ = nullptr;
    const std::vector<DynamicSdfBodyGpu>* dynamicSdfBodiesOverride_ = nullptr;
    const std::vector<glm::vec4>* dynamicSdfCharacterWordsOverride_ = nullptr;
    std::array<DynamicSdfSlot, RAYMARCH_FRAMES> dynamicSdfSlots_{};
    VkDeviceSize compressedStagingCapacity_ = 0;
    std::vector<uint32_t> compressedMirror_;
    uint64_t compressedMirrorVersion_ = 0;
    bool compressedMirrorValid_ = false;
    bool waterRootsPresent_ = false;
    std::atomic<bool> compressedActive_{false};
    std::atomic<bool> compressedPipelinesPending_{false};
    std::array<bool, 2> compressedTraceAttempted_{};
    std::array<bool, 2> compressedShadeAttempted_{};
    std::array<bool, 2> compressedTraceFailed_{};
    std::array<bool, 2> compressedShadeFailed_{};
    std::array<bool, 2> compressedWaterAttempted_{};
    std::array<bool, 2> compressedWaterFailed_{};

    // ── T7/T8 publish bookkeeping ──────────────────────────────────────────
    UploadStaging uploadStaging_;
    // Monotonic count of upload() calls (one per frame slot opportunity). It
    // timestamps recordDerive() and proves a base revision's derive finished
    // before its node buffer is read as a copy source.
    uint64_t uploadSerial_ = 0;
    // Highest upload serial seen per frame slot. A slot only gets a new upload
    // after drawFrame() waited its fence, so a base revision's derive is
    // provably complete once the serial for derivedSlot moved past the serial
    // recorded by recordDerive().
    std::array<uint64_t, RAYMARCH_FRAMES> slotUploadSerial_{};
    // A table revision refused by the hard budget gate is logged once; every
    // later upload() of the same revision is a silent no-op until a different
    // revision (or an empty table clear) arrives.
    uint64_t refusedVersion_ = 0;
    // A revision whose publish failed (staging/buffer allocation or transfer)
    // is also not retried every frame: the failure is logged once and the same
    // version stays skipped until a new revision arrives or the table clears.
    uint64_t failedVersion_ = 0;
    // T8 opt-out: VULKAN_OCTREE_PARTIAL_UPLOAD=0 forces the full host upload
    // (A/B reference and escape hatch for the persistent staging arena).
    bool partialUpload_ = true;
    // Task F opt-in progressive GPU streaming state (default off).
    bool progressiveGpuStreamingEnabled_ = false;
    std::unique_ptr<ProgressiveGpuStreamingCoordinator> progressiveGpuCoordinator_;
    std::array<uint64_t, RAYMARCH_FRAMES> progressiveGpuSlotTokens_{};
    std::array<uint64_t, RAYMARCH_FRAMES> progressiveGpuSlotBoundSequence_{};
    uint64_t nextProgressiveGpuFrameToken_ = 1u;
    uint64_t nextProgressiveGpuBindingToken_ = 1u;
    uint64_t progressiveGpuBindingToken_ = 1u;
    int progressiveRevisionIndex_ = -1;
    // T8 verification hook: VULKAN_OCTREE_PUBLISH_HASH=1 (read in init()) adds
    // octreeRaymarchTableHash() of the uploaded bytes to every publish/adopt
    // line, so the second-revision partial publish and its full-upload control
    // can be compared by hash. Off by default because it walks the whole node
    // table (~230 MB on Lisbon).
    bool publishHash_ = false;

    std::array<VkPipeline, kShaderVariantCount> telemetryPipeline_{};
    std::array<bool, kShaderVariantCount> telemetryPipelineAttempted_{};
    // Optional march-telemetry pipeline is compiled asynchronously at low
    // priority; the worker publishes the finished handle here and the render
    // thread picks it up on a later frame (telemetry view is skipped until
    // ready, never binding an unfinished pipeline).
    std::mutex telemetryAsyncMutex_;
    std::array<VkPipeline, kShaderVariantCount> telemetryAsyncReady_{};
    bool loggedSplitUnavailable_ = false;
    bool loggedTelemetryUnavailable_ = false;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    // Per-frame procedural variant requests (written by the main thread in
    // MyApp::preRenderPass()/prepareSceneViewFrame(), read by the recording
    // worker) and the resolved active shader variants (0 flat / 1 procedural,
    // render/record thread only).
    std::atomic<bool> proceduralTraceRequested_{false};
    std::atomic<bool> proceduralShadeRequested_{false};
    std::atomic<bool> stadiumCompactShaderRequested_{false};
    std::atomic<bool> vehicleCompactFlatShaderRequested_{false};
    VkPipeline vehicleCompactFlatShadingPipeline_ = VK_NULL_HANDLE;
    bool vehicleCompactFlatShaderAttempted_ = false;
    std::atomic<bool> characterCompactFlatShaderRequested_{false};
    VkPipeline characterCompactFlatShadingPipeline_ = VK_NULL_HANDLE;
    bool characterCompactFlatShaderAttempted_ = false;
    bool flatCharacterCompactActive_ = false;
    bool proceduralTraceAttempted_ = false;
    bool proceduralShadeAttempted_ = false;
    // Whether the currently queued live procedural solid-shade job uses the
    // RADV Mesa 25.2.8 compact-stadium module instead of the full procedural
    // module (reported at compile and adoption; recorded on the render thread).
    bool proceduralShadeCompactModule_ = false;
    bool proceduralWaterShadeAttempted_ = false;
    bool proceduralWaterShadingEnabled_ = false;
    // The full compressed water-only shading module duplicates the compressed
    // evaluator into the water secondary-ray path and is very slow to cold
    // compile on RADV (~881 KiB SPIR-V, similar to the procedural water
    // module). Default off like VULKAN_PROCEDURAL_WATER: the compressed trace
    // still drives water geometry/normals and the flat water module handles
    // secondary shading; opt in with VULKAN_COMPRESSED_WATER=1.
    bool compressedWaterShadingEnabled_ = false;
    uint32_t activeTraceVariant_ = kShaderVariantFlat;
    uint32_t activeShadeVariant_ = kShaderVariantFlat;
    // Async procedural variant compilation (see ProceduralAsyncState above).
    // The ready/failed atomics mirror publication state for the lock-free
    // proceduralPipelinesPending() query from the main thread.
    std::shared_ptr<ProceduralAsyncState> proceduralAsyncState_;
    uint64_t asyncInstanceId_ = 0;
    std::atomic<bool> proceduralTraceReady_{false};
    std::atomic<bool> proceduralTraceFailed_{false};
    std::atomic<bool> proceduralShadeReady_{false};
    std::atomic<bool> proceduralShadeFailed_{false};
    std::atomic<bool> proceduralWaterReady_{false};
    std::atomic<bool> proceduralWaterShadeFailed_{false};
    int loggedVariant_ = -1;
    // See setHiddenRootMask(). Re-pushed with every fullscreen draw.
    uint32_t hiddenRootMask_ = 0;
    uint32_t visibleRootCount_ = 0xFFFFFFFFu;
    // T1 step-budget A/B knob (VULKAN_PRIMARY_STEPS), read once in init() and
    // pushed as PushConstants::primarySteps by every raymarch draw. Compiled-in
    // default is kPrimaryStepsDefault = 1024 = the shader's RM_MAX_STEPS.
    uint32_t primarySteps_ = kPrimaryStepsDefault;
    // T2 opt-in: VULKAN_WATER_DISTANCE_CAPS=1 sets kFlagsWaterDistanceCaps in
    // every push. Default false keeps the pre-T2 water image.
    bool waterDistanceCaps_ = false;
    // Exact optimization flags pushed in pc.flags (default all exact opts;
    // VULKAN_RAYMARCH_OPT=0 restores the reference path for A/B).
    uint32_t exactOptFlags_ = kFlagsExactOptimizations;
    // Split-shading hardware depth rejection (pinned viewport 1.0 + GREATER).
    bool shadeDepthReject_ = true;
    // Primary-visibility inputs set by MyApp::preRenderPass(); evaluated per
    // bound revision inside the render thread.
    glm::mat4 primaryViewProjection_{1.0f};
    glm::vec3 primaryViewPosition_{0.0f};
    bool primaryViewValid_ = false;
    bool primaryDisplacementEnabled_ = false;
    bool primaryTessellationEnabled_ = false;
    float primaryDisplacementMaxBound_ = 0.0f;
    bool primarySnowActive_ = false;
    float primarySnowHeightBound_ = 0.0f;

    // Ray visibility / opacity configuration, parsed once in init() and
    // pushed by every raymarch draw. VULKAN_VISIBILITY=0 reproduces the
    // original nearest-hit single-layer renderer for A/B measurements.
    bool visibilityEnabled_ = true;
    bool visibilityStats_ = false;
    float opacityThreshold_ = kOpacityThresholdDefault;
    uint32_t opacityLayers_ = kOpacityLayersDefault;
    float visibilityWeightEpsilon_ = kVisibilityEpsilonDefault;
    // Unified ray transport A/B controls (see setRayTransport()). Initialized
    // to the reference configuration (A); MyApp publishes the clamped Settings
    // values before the first raymarch draw.
    uint32_t transportFlags_ = 0u;
    uint32_t transportMediumSteps_ = kTransportMediumStepsDefault;
    float transportContributionEpsilon_ = kTransportContributionEpsilonDefault;
    void logRayTransportOnce();
    std::array<Buffer, RAYMARCH_FRAMES> visibilityBuffers_{};
    Buffer visibilityStatsBuffer_{};
    uint32_t visibilityWidth_ = 0;
    uint32_t visibilityHeight_ = 0;

    // R1 split pair: pass 1 (march -> record + depth) and pass 2 (record ->
    // colour), one pipeline per shader variant (flat / procedural). Pass 1
    // writes the three record attachments + depth, pass 2 writes only solid
    // colour. The flat variant is built in init(); the procedural variant is
    // created asynchronously on first procedural request and adopted here once
    // the compiler worker publishes it.
    std::array<VkPipeline, kShaderVariantCount> tracePipeline_{};
    // Task M7 opt-in tile-local primary ordering (default off). Isolated
    // pipeline/layout handles, created only when the env switches are enabled;
    // all calls fall back to tracePipeline_ when unavailable/unsupported.
    VkPipelineLayout tileLocalPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline tileLocalTracePipeline_ = VK_NULL_HANDLE;
    VkPipeline statsTracePipeline_ = VK_NULL_HANDLE;
    bool tileLocalPrimaryEnabled_ = false;
    bool tileLocalPrimaryStatsEnabled_ = false;
    bool loggedTileLocalActive_ = false;
    bool loggedTileLocalFallback_ = false;
    bool loggedStatsTraceActive_ = false;
    bool loggedStatsTraceFallback_ = false;
    std::array<VkPipeline, kShaderVariantCount> shadingPipeline_{};
    std::array<VkPipeline, kShaderVariantCount> waterShadingPipeline_{};
    // Experimental SVSO trace pipeline (procedural + VirtualSdfOctree.glsl).
    // Compiled lazily/asynchronously only when requested; normal trace paths
    // are untouched and act as the fallback while it compiles or if missing.
    VkPipeline virtualTracePipeline_ = VK_NULL_HANDLE;
    bool virtualTraceAttempted_ = false;
    std::atomic<bool> virtualTraceRequested_{false};
    std::atomic<bool> virtualTraceReady_{false};
    std::atomic<bool> virtualTraceFailed_{false};
    // Isolated SVSO layout (set 3 bindings 3..6, 104 B push) so the normal
    // octree pipeline layouts and pipeline cache entries remain unchanged.
    VkDescriptorSetLayout virtualHitRecordSetLayout_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, RAYMARCH_FRAMES> virtualRecordSets_{};
    VkPipelineLayout virtualPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline virtualDebugPipeline_ = VK_NULL_HANDLE;
    bool virtualDebugPipelineAttempted_ = false;
    int currentDebugMode_ = -1;

    // ── Shared Virtual SDF Octree configuration / GPU resources ────────────
    // Defaults off. The cache is a per-frame-slot direct-mapped table cleared
    // by a GPU fill at the start of each SVSO traversal pass.
    bool virtualLocalEnabled_ = false;
    bool virtualSharedEnabled_ = false;
    bool virtualStatsEnabled_ = false;
    uint32_t virtualFlags_ = 0;
    uint32_t virtualMaxDepth_ = 3;
    uint32_t virtualMaxNodes_ = 64;
    float virtualMinCellSize_ = 0.1f;
    uint32_t virtualStrategy_ = 0;
    uint64_t virtualMaterialRevision_ = 0;
    uint64_t virtualConfigLogKey_ = ~0ull;
    uint32_t virtualCacheEntries_ = 16384;
    VkDeviceSize virtualCacheBytes_ = 0;
    std::array<Buffer, RAYMARCH_FRAMES> virtualCacheBuffers_{};
    Buffer virtualStatsBuffer_{};
    bool loggedVirtualDebugUnavailable_ = false;
    bool loggedVirtualTraceActive_ = false;
    // Set 3: the hit record samplers. Separate from sets 0/1/2 so the existing
    // main/brush/octree layouts are untouched.
    VkDescriptorSetLayout hitRecordSetLayout_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, RAYMARCH_FRAMES> hitRecordSets_{};
    VkSampler hitRecordSampler_ = VK_NULL_HANDLE;
    VkPipelineLayout shadingLayout_ = VK_NULL_HANDLE;
    std::array<std::array<HitRecordTarget, HIT_RECORD_ATTACHMENTS>, RAYMARCH_FRAMES>
        hitRecordTargets_{};
    uint32_t hitRecordWidth_ = 0;
    uint32_t hitRecordHeight_ = 0;
    // One-shot diagnostic so a size mismatch (resize hook not reached) does not
    // spam the log every frame; the frame skips terrain until the split
    // targets match the solid extent again.
    bool loggedHitRecordSizeMismatch_ = false;

    // Once-per-revision payload derive pass (OctreeDerive.comp): writes the
    // resolved material, 1/Lipschitz bound and the payload flag into the
    // record's dead bytes. Null when the module/pipeline was unavailable; the
    // fragment march then classifies at the cell centre and uses the fixed
    // 0.5 step factor.
    VkPipeline derivePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout deriveLayout_ = VK_NULL_HANDLE;

    size_t maxNodes_ = 0;
};
