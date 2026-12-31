#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include <vulkan/vulkan.h>

#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/ProceduralSdfSettings.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/gpu/resources/TextureImage.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialActivation.hpp"

class VulkanApp;
class TextureArrayManager;
class MaterialManager;
class MaterialMixLibrary;
struct BrushMap;

// GPU-only procedural texture generator for every source material in the
// engine material table. There is no CPU texture generation and no readback in
// the normal path.
//
// Brush indices select the generated counterpart with the most significant bit
// (src/core/types/BrushIndex.hpp): loaded textures stay untouched at MSB-clear indices,
// while `makeProceduralBrush(base)` samples the procedural cache layer listed
// in BrushMap[kProceduralBrushMapOffset + base]. The cache reuses the 33
// legacy mixer material layers (the old baked mixer layers are GPU-evaluated
// by MaterialMixLibrary now) plus a small appended reserve; all 32 variations
// of the built-in material groups fit simultaneously, so material-group
// blending propagates the procedural bit to every participating variation.
//
// Editing one profile marks only that base material dirty. Updates are
// coalesced/throttled and dispatch the surface -> normal -> preview compute
// chain synchronously through runSingleTimeCommands() with Synchronization2
// barriers. Every material family in the 113-entry catalogue has a complete
// procedural implementation with subtype selection and per-feature controls.
class ProceduralMaterialGenerator {
public:
    // Explicit synchronous base-generation outcome. AlreadyClean is a valid
    // success (assigned, generated and matching current settings; no dispatch
    // was needed). Generated means the required stage and/or preview work ran
    // and completed successfully. Failed means validation, allocation,
    // command recording/submission or resource state did not complete; the
    // base remains dirty/pending for a later retry where applicable.
    enum class BaseGenerationResult : std::uint8_t {
        AlreadyClean,
        Generated,
        Failed,
    };

    // Source 0..112 plus the dedicated stadium material slots 199..252. The
    // reserved 113..198 slots stay zero/default so every scene-wide profile
    // lookup is bounded by kMaterialSlotLimit (253).
    static constexpr uint32_t kBaseMaterialCount =
        StadiumMaterialProfiles::kMaterialSlotLimit;
    static constexpr uint32_t kStageCount = 2;

    struct Stats {
        uint64_t generations = 0;
        uint64_t dispatches = 0;       // dispatches in the last generation
        uint64_t totalDispatches = 0;
        uint64_t previewDispatches = 0;
        uint64_t cacheEvictions = 0;
        float lastCpuMs = 0.0f;
        float lastGpuTotalMs = 0.0f;
        float lastStageMs[kStageCount] = {0.0f, 0.0f};
        float lastPreviewMs = 0.0f;
        float avgCpuMs = 0.0f;
        float lastUpdateLatencyMs = 0.0f;
        uint64_t intermediateBytes = 0;
        uint64_t previewBytes = 0;
        uint32_t poolSlots = 0;
        uint32_t assignedSlots = 0;
        uint32_t generatedBases = 0;
        uint32_t width = 0;
        uint32_t height = 0;
        bool timestampsSupported = false;
        uint32_t lastBase = 0;
        uint32_t lastFamily = 0;
        uint32_t lastSubtype = 0;
    };

    ProceduralMaterialGenerator() = default;
    ~ProceduralMaterialGenerator() = default;
    ProceduralMaterialGenerator(const ProceduralMaterialGenerator&) = delete;
    ProceduralMaterialGenerator& operator=(const ProceduralMaterialGenerator&) = delete;

    // Creates pipelines, descriptors, parameter buffer, intermediate and the
    // storage views for the supplied cache layers. `sourceCount` is the number
    // of loaded source triples; `poolLayers` are the texture-array layers used
    // as procedural cache storage (mixer layers + appended reserve). Must run
    // on the render thread with a live device and allocated arrays.
    bool initialize(VulkanApp* app,
                    TextureArrayManager* textures,
                    MaterialManager* materialManager,
                    const MaterialMixLibrary* mixLibrary,
                    BrushMap* brushMap,
                    uint32_t sourceCount,
                    const std::vector<uint32_t>& poolLayers);

    // Releases owned device resources while the device is still alive.
    void shutdown(VulkanApp* app);

    [[nodiscard]] bool ready() const { return initialized_; }
    [[nodiscard]] uint32_t baseCount() const { return baseCount_; }
    [[nodiscard]] uint32_t poolSlotCount() const { return static_cast<uint32_t>(poolLayers_.size()); }
    [[nodiscard]] uint32_t poolLayer(uint32_t slot) const;
    [[nodiscard]] uint32_t resolution() const { return resWidth_; }

    [[nodiscard]] ProceduralTextureSettings& settings(uint32_t base);

    // Universal SDF quality preset applied when packing profiles into the
    // 288-byte scene/parameter records. Changing it updates the live scene
    // table immediately and queues the assigned baked slices/thumbnails for
    // regeneration; it never changes repetition counts/seeds or disables SDF
    // geometry.
    void setQuality(const ProceduralSdfSettings& quality);
    [[nodiscard]] const ProceduralSdfSettings& quality() const { return quality_; }

    // Versioned app-level profile persistence (all 113 ProceduralTextureSettings
    // records and the quality preset). Missing/older files fall back to
    // catalogue defaults; unknown trailing records are ignored safely.
    bool saveProfiles(const std::string& path) const;
    bool loadProfiles(const std::string& path);

    [[nodiscard]] int slotForBase(uint32_t base) const;
    [[nodiscard]] uint32_t layerForBase(uint32_t base) const;
    [[nodiscard]] bool isBaseGenerated(uint32_t base) const;
    [[nodiscard]] bool isBaseDirty(uint32_t base) const;
    [[nodiscard]] uint32_t generatedBaseCount() const;
    [[nodiscard]] int previewBase() const { return previewBase_; }

    // Reset one base material to its authored catalogue defaults and queue a
    // regeneration.
    void resetBase(uint32_t base);
    // Notify an edit through the same path as the widget; coalesces/throttles
    // the next GPU update.
    void notifyEdited(uint32_t base);
    // Widget selection: make `base` the combined-preview target, assign a
    // cache slot if needed and schedule generation when it is not current.
    void selectPreview(uint32_t base);

    // Assign cache slots for every base material needed by a procedural brush
    // index. Material Groups and Terrain Group Mixers are resolved through the
    // MaterialMixLibrary, so all variants of a procedural group are resident.
    // `generateNow` synchronously generates them (used before scene loads and
    // for explicit cache warm-up); otherwise update() drains the pending queue.
    bool ensureBase(uint32_t base, bool generateNow = false,
                    std::string* error = nullptr);
    bool ensureBrush(int brush, bool generateNow = false,
                     std::string* error = nullptr);
    void ensureAllGroupMaterials(bool generateNow = false);

    // Thread-safe plain-brush request publication (safe from content/worker
    // threads). The actual ensureBrush work happens only in
    // activatePendingBrushes() on the render/main thread.
    bool requestBrushActivation(int rawBrush);
    bool requestBrushActivationForGeneration(uint64_t generation, int rawBrush);

    // Render/main-thread scene generation activation lifecycle. begin/end
    // release previous pins and reject obsolete queued requests; activate
    // drains queued brushes through checked ensureBrush and pins expanded
    // procedural bases for the active generation.
    void beginActivationGeneration(uint64_t generation);
    void endActivationGeneration(uint64_t generation);
    bool activatePendingBrushes(std::string* error = nullptr,
                                std::vector<int>* activatedBrushes = nullptr);
    [[nodiscard]] bool isActivationReady(uint64_t generation) const;
    [[nodiscard]] uint64_t activationGeneration() const;
    bool ensureBrushForGeneration(int brush, uint64_t generation,
                                  bool generateNow = true,
                                  std::string* error = nullptr);
    void resetActivationState();

    // Per-frame pump called from MyApp::update() before frame recording.
    // Detects edits, coalesces/throttles dispatches, refreshes the selected
    // preview and runs at most one pending profile generation per call.
    // Only bases assigned to a cache slot are generated; pending catalogue
    // entries that no brush/scene references stay lazy until assigned.
    void update(VulkanApp* app, float deltaSeconds);

    // Synchronously generate every dirty base that currently owns a cache
    // slot. Deterministic offline rendering calls this before frame 0 so no
    // timed background profile generation can land between captured frames.
    void flushAssignedNow(VulkanApp* app);

    // Generate/refresh one base material synchronously (also used at startup,
    // resolution rebuilds and headless validation). AlreadyClean is a success
    // when the assigned base is valid and already matches current resources;
    // Failed leaves the base pending/dirty for retry. `error` receives a
    // diagnostic only on Failed.
    BaseGenerationResult generateBaseNow(VulkanApp* app, uint32_t base,
                                         std::string* error = nullptr);
    bool generatePreviewNow(VulkanApp* app, uint32_t base);

    // Regenerate every assigned cache base that actually requires work. Clean
    // bases are verified without dispatch; all assigned bases are attempted
    // even after a failure (the first failing base/error is retained), and any
    // failure returns false without publishing activation readiness. An empty
    // assignment set is a successful no-op.
    bool regenerateAssignedNow(VulkanApp* app, std::string* error = nullptr);

    // Called by MyApp::recreateTextureArrays() after new images were
    // allocated: invalidates generated-slot state, rebuilds intermediates,
    // views and descriptors and marks assigned bases for regeneration.
    // Returns false with a diagnostic when the rebuild is incomplete; readiness
    // remains false until a later successful regeneration.
    bool onTextureArraysRecreated(VulkanApp* app, std::string* error = nullptr);

    // Scene-wide 288-byte profile table bound at set 0 binding 45 for live 3D
    // SDF evaluation (ray-march geometry + world-space shading). Host-coherent
    // and updated whenever a profile is edited or packed.
    [[nodiscard]] const Buffer& sceneParamsBuffer() const { return sceneParamsBuffer_; }
    [[nodiscard]] VkDeviceSize sceneParamsBufferSize() const { return sceneParamsSize_; }
    // Monotonic revision of the live host-coherent 288-byte profile table
    // (incremented whenever a packed profile/quality record is written). The
    // experimental SVSO shared cache includes it in its invalidation key.
    [[nodiscard]] uint64_t sceneParamsRevision() const {
        return sceneParamsRevision_;
    }
    // Active scene brush indices referenced by the active raymarch table
    // (raw signed brush values, MSB preserved; DISCARD excluded). The
    // generator expands procedural brushes and explicit Texture Mixer entries
    // carrying per-entry MSB into procedural base profiles. The base-index
    // overload (MSB stripped) treats every supplied base as procedural.
    // The queries below use this set instead of scanning all 113 catalogue
    // defaults; an unconfigured generator or an unresolvable active procedural
    // brush keeps the conservative all-profile fallback.
    void setActiveSceneBrushes(const std::vector<int32_t>& rawBrushes);
    // Procedural Texture Lab active-composition gate. The reserved lab brush
    // resolves through the lab GPU table rather than a base profile; these
    // flags let the app include the lab's live relief in the shader-variant and
    // root rejection-box decisions without touching generator cache slots.
    void setActiveLabComposition(bool active, float maxReliefMeters);
    // True when an active procedural brush references a profile with live 3D
    // shading enabled (componentB.w > 0.5).
    [[nodiscard]] bool hasActiveProceduralMaterials() const;
    // Largest world-space SDF displacement bound across the active procedural
    // profiles (metres), used by MyApp to expand raymarch root rejection boxes
    // and bias columns.
    [[nodiscard]] float maxSdfReliefMeters() const;
    // True when an active procedural profile has a non-zero 3D solid/gap CSG
    // relief (sdfEnabled + relief/bump amplitude > 0), gating the procedural
    // trace/CSG shader variant and ubo.displacementEnabled.
    [[nodiscard]] bool hasActiveSdfMaterials() const;

    // Widget combined-preview descriptor (binding 0 = sampled image reading the
    // generator-owned lit preview image, registered through
    // ImGui_ImplVulkan_AddTexture). Lazily created after texture-array/ImGui
    // recreation; valid until the next preview recreation or ImGui teardown.
    [[nodiscard]] VkDescriptorSet previewDescriptorSet();

    // Test Scene material-picker thumbnails: one 64x64 RGBA8 lit sample per
    // procedural base, generated by ProceduralTextureThumbnail.comp from the
    // shared 3D evaluator and preview lighting into a device-local
    // image2DArray (baseCount layers, ~1.8 MiB). `requestThumbnails()` asks
    // the next eligible update() to build the initial array or refresh it
    // after profile edits; `generateThumbnailsNow()` runs synchronously for
    // headless/validation paths. Each descriptor samples one base layer.
    static constexpr uint32_t kThumbnailSize = 64;
    void requestThumbnails();
    [[nodiscard]] bool thumbnailsReady() const { return thumbnailsReady_; }
    [[nodiscard]] VkDescriptorSet thumbnailDescriptorSet(uint32_t base);
    bool generateThumbnailsNow(VulkanApp* app);

    // Drop cached ImGui-pool descriptors before the ImGui backend/pool is
    // recreated; previewDescriptorSet()/thumbnailDescriptorSet() lazily
    // re-register them against the new pool.
    void invalidateImGuiDescriptors();

    [[nodiscard]] const Stats& stats() const { return stats_; }

    // Validation/debug helper: log a one-line summary for a base material's
    // current cache slot (used by VULKAN_PROCEDURAL_STATS). Normal path never
    // reads textures back.
    void logState(const char* tag, uint32_t base) const;

    static ProceduralTextureParamsGpu packParameters(
        uint32_t base, const ProceduralTextureSettings& s, uint32_t resolution,
        const ProceduralSdfSettings* quality = nullptr);
    static bool settingsEqual(const ProceduralTextureSettings& a,
                              const ProceduralTextureSettings& b);

#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    // Narrow CPU-only failure-injection seam. It initializes synthetic slot/
    // resource state and replaces only the Vulkan dispatch body of
    // generateBaseNow()/onTextureArraysRecreated() so the real state machine
    // can be tested without a GPU or production env flags.
    void testSeamInitialize(uint32_t baseCount, uint32_t slotCount);
    void testSeamSetBaseFailure(uint32_t base, bool fail);
    void testSeamSetRecreateFailure(bool fail);
    void testSeamSetParamsMapped(bool mapped);
    void testSeamSetDescriptorMissing(uint32_t slot, bool missing);
    void testSeamSetOutputViewMissing(uint32_t slot, uint32_t map, bool missing);
    [[nodiscard]] uint32_t testSeamGenerationAttempts(uint32_t base) const;
    [[nodiscard]] uint64_t testSeamTotalGenerationAttempts() const;
    [[nodiscard]] uint64_t testSeamRecreateAttempts() const;
    [[nodiscard]] uint32_t testSeamPinnedBaseCount() const;
    void testSeamResetGenerationAttempts();
#endif

private:
    void createPipelines(VulkanApp* app);
    void createDescriptorResources(VulkanApp* app);
    void createIntermediates(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyIntermediates(VulkanApp* app);
    void createOutputViews(VulkanApp* app);
    void destroyOutputViews(VulkanApp* app);
    void createPreviewImage(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyPreviewImage(VulkanApp* app);
    void createThumbnailResources(VulkanApp* app);
    void destroyThumbnailResources(VulkanApp* app);
    void writeDescriptors(VulkanApp* app);
    void updateMemoryStats();
    void publishMapping(uint32_t base, uint32_t layer);
    void syncSceneParam(uint32_t base);
    void syncAllSceneParams();
    int assignSlot(VulkanApp* app, uint32_t base);
    void collectBrushMaterials(uint32_t baseBrush, std::vector<uint32_t>& out) const;
    bool ensureBaseChecked(uint32_t base, bool generateNow,
                           std::string* error);
    // Recomputes activeProceduralBases_ from activeRawBrushes_ and the
    // current material mix library; sets activeUseFallbackAll_ when
    // unconfigured or an active procedural brush cannot be resolved.
    void refreshActiveProceduralBases();
    void logGeneration(uint32_t base, uint32_t slot, uint32_t dispatches,
                       float previewMs) const;

    VulkanApp* app_ = nullptr;
    TextureArrayManager* textures_ = nullptr;
    MaterialManager* materialManager_ = nullptr;
    const MaterialMixLibrary* mixLibrary_ = nullptr;
    BrushMap* brushMap_ = nullptr;
    uint32_t sourceCount_ = 0;
    uint32_t baseCount_ = 0;
    std::vector<uint32_t> poolLayers_;

    bool initialized_ = false;

    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> descriptorSets_;
    std::array<VkPipeline, kStageCount> pipelines_{};
    VkPipeline previewPipeline_ = VK_NULL_HANDLE;
    Buffer paramsBuffer_{};
    Buffer sceneParamsBuffer_{};
    VkDeviceSize sceneParamsSize_ = 0;
    uint64_t sceneParamsRevision_ = 0;

    TextureImage surfaceTex_{};  // RGBA32F height/roughness intermediate
    uint32_t resWidth_ = 0;
    uint32_t resHeight_ = 0;
    std::vector<VkImageView> outputViews_;  // poolSlot * 5 + map

    TextureImage previewImage_{};
    VkImageLayout previewLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;
    VkDescriptorSet previewSet_ = VK_NULL_HANDLE;

    // Material-picker thumbnails (RGBA8 64x64 image2DArray, one layer/base).
    TextureImage thumbnailImage_{};
    VkImageLayout thumbnailLayout_ = VK_IMAGE_LAYOUT_UNDEFINED;
    VkImageView thumbnailArrayView_ = VK_NULL_HANDLE;
    std::vector<VkImageView> thumbnailLayerViews_;
    std::vector<VkDescriptorSet> thumbnailSets_;
    VkDescriptorSetLayout thumbnailComputeSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool thumbnailComputePool_ = VK_NULL_HANDLE;
    VkDescriptorSet thumbnailComputeSet_ = VK_NULL_HANDLE;
    VkPipelineLayout thumbnailPipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline thumbnailPipeline_ = VK_NULL_HANDLE;
    bool thumbnailsRequested_ = false;
    bool thumbnailsReady_ = false;
    bool thumbnailRefreshPending_ = true;

    VkQueryPool timestampPool_ = VK_NULL_HANDLE;
    bool timestampsSupported_ = false;
    float timestampPeriodMs_ = 0.0f;

    std::vector<ProceduralTextureSettings> settings_;
    ProceduralSdfSettings quality_ =
        ProceduralSdfSettings::preset(ProceduralSdfQuality::Balanced);
    std::vector<int32_t> activeRawBrushes_;
    ProceduralMaterialActivation activation_;
    uint64_t activatedGeneration_ = 0;
    bool activationReady_ = false;
    std::vector<uint32_t> activeProceduralBases_;
    uint64_t activeProceduralMixRevision_ = 0;
    bool activeProceduralConfigured_ = false;
    bool activeUseFallbackAll_ = true;
    bool activeLab_ = false;
    bool activeLabBrushInScene_ = false;
    float activeLabMaxRelief_ = 0.0f;
    std::vector<int> baseToSlot_;
    std::vector<int> slotBase_;
    std::vector<uint64_t> slotLastUse_;
    std::vector<bool> slotGenerated_;
    std::vector<ProceduralTextureSettings> slotGeneratedSettings_;
    std::vector<bool> pending_;
    std::vector<uint64_t> pendingSince_;
    uint64_t useCounter_ = 0;
    int previewBase_ = -1;
    bool previewDirty_ = false;
    int lastEditedBase_ = -1;

    float minIntervalSeconds_ = 0.08f;
    float settleSeconds_ = 0.03f;
    float throttleTimer_ = 0.0f;
    float settleTimer_ = 0.0f;
    std::chrono::steady_clock::time_point editStamp_{};
    uint32_t generationBase_ = 0;
    Stats stats_{};
#ifdef PROCEDURAL_MATERIAL_GENERATOR_TEST_SEAM
    bool testSeamActive_ = false;
    bool testSeamRecreateFail_ = false;
    std::vector<bool> testSeamFailBases_;
    std::vector<uint32_t> testSeamAttempts_;
    uint64_t testSeamTotalAttempts_ = 0;
    uint64_t testSeamRecreateAttempts_ = 0;
    uint8_t testSeamDummyByte_ = 0;
#endif
};
