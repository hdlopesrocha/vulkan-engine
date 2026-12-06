#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../../utils/OctreeRaymarchTable.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

// Octree SDF raymarch terrain path (the ONLY solid/water renderer).
//
// Owns the set-2 descriptor layout (node table + layer roots + derived QEF
// payload), the revision-shared node/root/payload buffers, the fullscreen
// raymarch pipeline and the R1 split pair (traversal + shading).
//
// R1 split: the shipped path is two fullscreen passes.
//   1. OctreeRaymarchTrace.frag marches the octree (rmTraversePrimary), writes
//      gl_FragDepth and a per-pixel hit record into three RGBA32F colour
//      attachments (48 B/px: world position + t, geometric normal + node index,
//      root index + material + flags, accepted march iterations). No shading,
//      no shadow ray, no water composition runs there.
//   2. OctreeRaymarchShade.frag samples that record (set 3), reconstructs the
//      same solid/water shading the single-pass shader runs
//      (RaymarchShadeBody.glsl) and writes the final colour. It has depth test
//      and depth write disabled: pass 1 already wrote the depth.
// The two passes are separate dynamic-rendering scopes because a pipeline
// barrier (needed for the record layout transition) is illegal inside a
// dynamic-rendering instance (VUID-vkCmdPipelineBarrier2-None-09554). The
// single-pass OctreeRaymarch.frag pipeline is kept for the debug views that
// read march-local telemetry which is deliberately not part of the record
// (needsMarchTelemetry()).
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
// and uploaded here only when its revision differs from the slot's revision.
// The table buffers are allocated on the first upload, so an empty scene pays
// no ~64 MB per-frame-slot reservation.
//
// Synchronization: upload() is called from MyApp::update(), which runs after
// the frame-slot fence wait (VulkanApp::drawFrame). The slot's previous GPU
// readers are therefore complete, so the host can safely rewrite the mapped
// buffers. draw()/recordDerive() publish those writes with a HOST barrier
// because the node buffer is persistently mapped and written with plain
// memcpy; a slot that received a new revision first runs the OctreeDerive.comp
// payload pass and barriers its writes to the fragment march.
class OctreeRaymarchRenderer : public Renderer {
public:
    static constexpr uint32_t RAYMARCH_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;

    // Hit-record attachments (R1). Fixed at 3 x RGBA32F; must stay in sync with
    // the output locations in OctreeRaymarchTrace.frag and the set-3 sampler
    // bindings in OctreeRaymarchShade.frag.
    static constexpr uint32_t HIT_RECORD_ATTACHMENTS = 3;
    static constexpr VkFormat HIT_RECORD_FORMAT = VK_FORMAT_R32G32B32A32_SFLOAT;

    // Hard CPU-side cap: 3,145,728 nodes * 96 B = 288 MiB per frame slot, plus
    // derived QEF payload. The wide Lisbon map (40 x 50 km at 125 m), its water
    // slab, the five landmark layers and the OSM road network need ~2.2M nodes;
    // the nine tree layers add ~220k (about 2.43M total). The breadth-first walk stores the shallow
    // levels whole and prunes the deepest surface children when a scene exceeds
    // the cap; the parent's trilinear field keeps those regions continuous
    // instead of leaving holes. Larger scenes degrade the same way.
    static constexpr size_t NODE_CAP = 3'145'728;
    // One root per visible terrain layer (Solid + Water). Generous for a
    // dynamic layer list; extra layers beyond this are ignored.
    static constexpr size_t ROOT_CAP = 256;

    // Primary camera-ray step budget (T1 step-budget A/B). init() reads the
    // optional VULKAN_PRIMARY_STEPS environment value once, clamps it into
    // [kPrimaryStepsMin, kPrimaryStepsMax] and every raymarch push carries it in
    // PushConstants::primarySteps. The shader's RM_MAX_STEPS is the default, so
    // 1024 reproduces the historical march bit for bit; the shadow budget has
    // its own constants and is not affected.
    static constexpr uint32_t kPrimaryStepsMin = 64;
    static constexpr uint32_t kPrimaryStepsMax = 1024;
    static constexpr uint32_t kPrimaryStepsDefault = 1024;

    // PushConstants::flags bit for the opt-in water secondary-lobe caps
    // (VULKAN_WATER_DISTANCE_CAPS=1). Bit 1 is the cheap child-exit test; the
    // default is 0, so the water distance caps are off unless requested.
    static constexpr uint32_t kFlagsWaterDistanceCaps = 4u;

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
    };
    static_assert(offsetof(PushConstants, hiddenRootMask) == 32,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");
    static_assert(offsetof(PushConstants, primarySteps) == 36,
                  "OctreeRaymarchRenderer::PushConstants must match OctreeRaymarchPush");

    OctreeRaymarchRenderer() = default;
    ~OctreeRaymarchRenderer() override = default;

    // Builds the set-2 layout/pool/sets, the fullscreen raymarch pipeline and
    // the lazy per-frame table buffers. Safe to call once; SceneRenderer owns
    // the lifetime.
    void init(VulkanApp* app);
    void cleanup(VulkanApp* app) override;

    // Maximum node count that fits the device's storage-buffer descriptor
    // range. MyApp passes this to Scene::buildRaymarchTable so every child
    // index in the table is addressable.
    size_t maxNodes() const { return maxNodes_; }

    // Per-frame root visibility bits: bit i silences table root i. The
    // impostor hand-off keeps a static layer's SDF resident in the table (built
    // once) and hides the root here while the billboards own the distance, so
    // the switch costs no rebuild and no upload. Bits must be recomputed from
    // the current root list whenever the table revision changes, because root
    // indices are only stable within one revision.
    void setHiddenRootMask(uint32_t mask) { hiddenRootMask_ = mask; }
    uint32_t hiddenRootMask() const { return hiddenRootMask_; }
    // Number of leading root entries the shader must visit. Root visibility
    // trims trailing hidden roots (the scene forest is ordered last) so the
    // root loops do not pay for them at all. UINT32_MAX = use the full table.
    void setVisibleRootCount(uint32_t count) { visibleRootCount_ = count; }
    uint32_t visibleRootCount() const { return visibleRootCount_; }

    // Publish `table` into the frame slot's buffers. Cheap when the slot
    // already holds this revision (the common case: rebuilds are debounced).
    // An actual upload marks the slot for recordDerive().
    void upload(uint32_t frameIndex, const OctreeRaymarchTable& table);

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
    // runs.
    void recordHostWriteBarrier(VkCommandBuffer cmd);

    // Record the fullscreen pass into the already-begun solid color+depth
    // scope. `width`/`height` are the solid target extent (dynamic viewport,
    // scissor and ray reconstruction).
    void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
              uint32_t width, uint32_t height,
              VkDescriptorSet mainSet, VkDescriptorSet brushSet);

    // ── R1 split pair ───────────────────────────────────────────────────────
    // Debug views whose pixels read march-local telemetry (rmDebugIterations /
    // rmDebugStep / rmDebugResidual / rmDebugDisplacement) which is not part of
    // the hit record. Those frames keep the single-pass pipeline; every other
    // view - including water, DEBUG_MODE_OCTREE_SDF_RAYMARCH, DISPLACED_NORMALS
    // and the shadow/LOD contract views - runs the split pair.
    static bool needsMarchTelemetry(int debugMode);

    // Pass 1: records the hit-record + depth dynamic-rendering scope, the
    // traversal draw and the record->shading barrier, and leaves this slot's
    // hit-record images in SHADER_READ_ONLY_OPTIMAL. MUST be called OUTSIDE
    // any dynamic-rendering scope, before the solid colour+depth scope.
    // Returns true when the split path was recorded; the caller must then open
    // the solid colour scope with beginColorDepthPassLoadDepth() (the depth was
    // cleared here) and call drawShading() instead of draw().
    bool recordTraversalPass(VkCommandBuffer cmd, VulkanApp* app,
                             uint32_t frameIndex, uint32_t width, uint32_t height,
                             VkImageView depthView, VkDescriptorSet mainSet,
                             VkDescriptorSet brushSet, int debugMode);

    // Pass 2: hit record -> final colour. Records only the fullscreen draw into
    // the caller's already-begun solid colour+depth scope; it never touches the
    // depth attachment (the pipeline has depth test and write disabled).
    void drawShading(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                     uint32_t width, uint32_t height,
                     VkDescriptorSet mainSet, VkDescriptorSet brushSet);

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
    struct SharedRevision {
        Buffer node;
        Buffer root;
        Buffer payload;
        uint64_t version = 0;
        uint32_t nodeCount = 0;
        uint32_t rootCount = 0;
        uint32_t users = 0;
        bool derived = false;
    };
    bool bindSlotRevision(uint32_t fi, int revision);
    void releaseSlotRevision(uint32_t fi);
    int acquireRevision();
    void destroyRevisionBuffers(SharedRevision& revision);

    // Creates/destroys the per-slot hit-record images and (re)writes the set-3
    // sampling descriptors. createHitRecordTargets is a no-op when the size is
    // already correct; it must only be called while the GPU is idle (init /
    // swapchain resize).
    bool createHitRecordTargets(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyHitRecordTargets(VulkanApp* app);
    // True when the split pair can run for this slot/size this frame (pipelines,
    // descriptors, images, a bound table revision and a non-telemetry view).
    bool splitPathReady(uint32_t fi, uint32_t width, uint32_t height,
                        int debugMode) const;
    // Shared draw body for the three fullscreen pipelines: binds the pipeline,
    // pins the viewport/scissor to the solid extent, binds `setCount` sets and
    // pushes `pc`.
    void recordFullscreenDraw(VkCommandBuffer cmd, uint32_t width, uint32_t height,
                              VkPipeline pipeline, VkPipelineLayout layout,
                              uint32_t setCount, const VkDescriptorSet* sets,
                              const PushConstants& pc);

    VulkanApp* app_ = nullptr;
    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, RAYMARCH_FRAMES> sets_{};
    std::vector<SharedRevision> revisions_;
    std::array<int, RAYMARCH_FRAMES> slotRevision_{-1, -1, -1};

    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    // See setHiddenRootMask(). Re-pushed with every fullscreen march draw.
    uint32_t hiddenRootMask_ = 0;
    uint32_t visibleRootCount_ = 0xFFFFFFFFu;
    // T1 step-budget A/B knob (VULKAN_PRIMARY_STEPS), read once in init() and
    // pushed as PushConstants::primarySteps by every raymarch draw. Compiled-in
    // default is kPrimaryStepsDefault = 1024 = the shader's RM_MAX_STEPS.
    uint32_t primarySteps_ = kPrimaryStepsDefault;
    // T2 opt-in: VULKAN_WATER_DISTANCE_CAPS=1 sets kFlagsWaterDistanceCaps in
    // every push. Default false keeps the pre-T2 water image.
    bool waterDistanceCaps_ = false;

    // R1 split pair: pass 1 (march -> record + depth) and pass 2 (record ->
    // colour). Both are fullscreen pipelines with no vertex input; pass 1 writes
    // the three record attachments + depth, pass 2 writes only the solid colour.
    VkPipeline tracePipeline_ = VK_NULL_HANDLE;
    VkPipeline shadingPipeline_ = VK_NULL_HANDLE;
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
    // VULKAN_OCTREE_SINGLE_PASS=1 escape hatch (A/B and driver workaround); see
    // init(). Forces every frame through pipeline_ regardless of the view.
    bool forceSinglePass_ = false;
    // One-shot diagnostic so a size mismatch (resize hook not reached) does not
    // spam the log every frame; the frame falls back to the single-pass path.
    bool loggedHitRecordSizeMismatch_ = false;

    // Once-per-revision payload derive pass (OctreeDerive.comp): writes the
    // resolved material, 1/Lipschitz bound and the payload flag into the
    // record's dead bytes, and the QEF position/normal into the shared
    // revision payload. Null when the module/pipeline was unavailable; the
    // fragment march then keeps its QEF / fixed-0.5 fallback.
    VkPipeline derivePipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout deriveLayout_ = VK_NULL_HANDLE;

    size_t maxNodes_ = 0;
};
