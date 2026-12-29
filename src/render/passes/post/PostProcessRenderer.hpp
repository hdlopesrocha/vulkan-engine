#pragma once

#include "src/render/scene/Renderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/passes/post/PostProcessSurfaceResources.hpp"
#include "src/render/gpu/ubo/MatrixLensFlareUniform.hpp"
#include <glm/glm.hpp>
#include <algorithm>
#include <array>
#include "src/render/scene/CommandBufferState.hpp"

// Forward-declare shared water types (defined in WaterRenderer.hpp)
struct WaterSettings;
struct WaterUBO;

class PostProcessRenderer : public Renderer {
public:
    PostProcessRenderer();
    ~PostProcessRenderer();

    void init(VulkanApp* app);
    void cleanup(VulkanApp* app) override;

    /// Composite scene + water + brush into the swapchain framebuffer.
    /// Brush color/depth views come from the SDF brush preview offscreen
    /// targets (BrushSdfRenderer).
    /// waterBodyView is the water refraction+tint body (RGB) with the body
    /// weight in A; waterColumnView packs the measured water depth (m, R) and
    /// the per-material blur radius in pixels (G). Together they drive the
    /// depth-guided water blur performed in this final pass, which blurs only
    /// the body so reflections stay sharp.
    /// waterGeomDepthView is the raw water geometry depth buffer (D32).
    /// brushAlpha controls the brush overlay opacity (0.0 = invisible, 1.0 = fully opaque).
    /// brushMode: 0=overlay, 2=PAINT (replace solid texture within brush volume).
    /// waterBlurEnabled: false now that water is raymarched into the solid
    /// target (no offscreen water body/column to blur). When false (no
    /// layer has enableBlur && blurRadius > 0, or water-in-main is active) the
    /// composite performs no waterBody/waterColumn fetches at all; the water
    /// pass wrote only the color target (H4, perf report 19).
    /// vegetationScaled: pass (Settings::vegetationRenderScale < 1). When true
    /// the composite resolves the vegetation depth with the closest of the
    /// 2x2 taps instead of one bilinear sample (perf report 22 M12).
    /// surfaceResources: scene UBO/material/brush/water buffers and the four
    /// material texture arrays the atmospheric SDF solid/water shading samples
    /// (written into post bindings 34-41).
    /// emitterPosition/emitterColor/emitterIntensity/emitterRadius: optional
    /// additive tree-emitter halo (world centre, linear colour, glow strength,
    /// halo radius in metres). Disabled when emitterIntensity <= 0.
    void render(VulkanApp* app, VkCommandBuffer cmd,
                VkImageView sceneColorView, VkImageView sceneDepthView,
                VkImageView waterColorView,
                VkImageView waterBodyView, VkImageView waterColumnView,
                VkImageView brushColorView, VkImageView brushDepthView,
                VkImageView waterGeomDepthView,
                VkImageView vegColorView, VkImageView vegDepthView,
                VkImageView sdfColorView, VkImageView sdfDepthView,
                VkImageView bboxColorView, VkImageView bboxDepthView,
                VkImageView fireColorView, VkImageView fireDepthView,
                VkImageView videoColorView, VkImageView videoDepthView,
                float brushAlpha, float brushMode,
                const glm::mat4& viewProj, const glm::mat4& invViewProj,
                const glm::vec3& viewPos,
                uint32_t frameIdx,
                VkImageView skyView = VK_NULL_HANDLE,
                bool waterBlurEnabled = true,
                bool vegetationScaled = false,
                VkBuffer windFieldBuffer = VK_NULL_HANDLE,
                float windTime = 0.0f,
                VkBuffer skyBuffer = VK_NULL_HANDLE,
                const PostProcessSurfaceResources& surfaceResources =
                    PostProcessSurfaceResources{},
                const glm::vec3& sunDirection = glm::vec3(0.0f, 1.0f, 0.0f),
                float dayFactor = 1.0f,
                const glm::vec3& emitterPosition = glm::vec3(0.0f),
                const glm::vec3& emitterColor = glm::vec3(0.0f),
                float emitterIntensity = 0.0f,
                float emitterRadius = 0.0f,
                float rainIntensity = 0.0f,
                float snowIntensity = 0.0f,
                float lightningFlash = 0.0f,
                VkImageView volumetricView = VK_NULL_HANDLE,
                bool volumetricActive = false,
                bool volumetricDebugView = false,
                const MatrixLensFlareUniform& matrixFlare = MatrixLensFlareUniform{},
                VkImageView matrixSourceMaskView = VK_NULL_HANDLE,
                float lightningBoltWidth = 1.0f,
                VkImageView atmosphereFogMapView = VK_NULL_HANDLE);

    VkSampler getLinearSampler() const { return linearSampler; }

    void setRenderSize(uint32_t width, uint32_t height);
    // Opt-in filmic HDR tone mapping for cinematic scenes authored with an
    // initialEnvironment.cinematicToneMapping block. Defaults disabled so
    // every unrelated scene stays on the established display-referred path.
    void setCinematicToneMapping(bool enabled, float exposure = 1.0f) {
        cinematicToneMappingEnabled_ = enabled;
        cinematicToneMappingExposure_ =
            std::clamp(std::isfinite(exposure) ? exposure : 1.0f, 0.1f, 4.0f);
    }

private:
    bool cinematicToneMappingEnabled_ = false;
    float cinematicToneMappingExposure_ = 1.0f;
    void createSampler(VulkanApp* app);
    void createPipeline(VulkanApp* app);
    void createDescriptorSets(VulkanApp* app);
    // Phase 2 (VK_EXT_descriptor_buffer): allocate 3 host-visible descriptor
    // buffers (one per frame slot). No-op when !app->useDescriptorBuffer().
    void createDescriptorBuffers(VulkanApp* app);
    void destroyDescriptorBuffers(VulkanApp* app);
    // Write one frame slot's descriptor-buffer memory (bindings 0-7, 9-18 + 27).
    // Returns false when the DB path cannot be used (caller falls back).
    bool writeSlotToDescriptorBuffer(VulkanApp* app, uint32_t slot,
                                     const std::array<VkDescriptorImageInfo, 22>& imageInfos,
                                     const VkDescriptorImageInfo& skyImageInfo,
                                     const VkDescriptorBufferInfo& bufferInfo,
                                     const VkDescriptorBufferInfo& windBufferInfo,
                                     const VkDescriptorBufferInfo& skyBufferInfo,
                                     const PostProcessSurfaceResources& surfaceResources,
                                     const VkDescriptorImageInfo& matrixMaskInfo,
                                     const VkDescriptorBufferInfo& matrixFlareInfo,
                                     const VkDescriptorImageInfo& fogMapInfo);

    TrackedHandle<VkPipeline> pipeline;
    TrackedHandle<VkPipelineLayout> pipelineLayout;
    TrackedHandle<VkDescriptorSetLayout> descriptorSetLayout;
    TrackedHandle<VkDescriptorPool> descriptorPool;
    static constexpr uint32_t FRAMES_IN_FLIGHT = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    std::array<TrackedHandle<VkDescriptorSet>, FRAMES_IN_FLIGHT> descriptorSets;

    // Descriptor-buffer state (live only when useDescriptorBuffer()).
    // Layout = descriptorSetLayout (18 bindings: 17 images + 1 UBO).
    std::array<Buffer, FRAMES_IN_FLIGHT> descBuffers_{};
    std::array<VkDeviceAddress, FRAMES_IN_FLIGHT> descAddresses_{};
    VkDeviceSize descSetSize_ = 0;
    std::array<VkDeviceSize, 45> descBindingOffsets_{};
    bool descReady_ = false;

    // Per-frame-slot cache of the last descriptor contents written by render().
    // The offscreen target views bound here are stable per frame slot, so the
    // descriptor writes are skipped while every input (sampler/view/layout per
    // binding + UBO) is unchanged — steady state issues 0 descriptor updates
    // (per-frame UBO contents stream via mapped memcpy into the already-bound
    // buffer, overlapped with compute on the GPU timeline).
    // `valid` starts false, guaranteeing the first frame always writes.
    // Classic path: cache miss triggers vkUpdateDescriptorSets.
    // Descriptor-buffer path (layout created with
    // VK_DESCRIPTOR_SET_LAYOUT_CREATE_DESCRIPTOR_BUFFER_BIT_EXT, bound via
    // vkCmdBindDescriptorBuffersEXT): cache miss triggers direct
    // DescriptorBufferHelper host writes (plain memcpys, no driver validation).
    struct FrameDescriptorSignature {
        std::array<VkSampler, 22> samplers{};
        std::array<VkImageView, 22> views{};
        std::array<VkImageLayout, 22> layouts{};
        VkBuffer uboBuffer = VK_NULL_HANDLE;
        VkDeviceSize uboOffset = 0;
        VkDeviceSize uboRange = 0;
        VkBuffer windBuffer = VK_NULL_HANDLE;
        VkBuffer skyBuffer = VK_NULL_HANDLE;
        // Matrix lens-flare sphere source mask (post binding 43).
        VkSampler matrixMaskSampler = VK_NULL_HANDLE;
        VkImageView matrixMaskView = VK_NULL_HANDLE;
        VkImageLayout matrixMaskLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        // Phase 9 terrain-aware fog map (post binding 44).
        VkSampler fogMapSampler = VK_NULL_HANDLE;
        VkImageView fogMapView = VK_NULL_HANDLE;
        VkImageLayout fogMapLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        // Atmospheric SDF surface resources (post bindings 34-41).
        std::array<VkSampler, 4> surfaceSamplers{};
        std::array<VkImageView, 4> surfaceViews{};
        VkBuffer surfaceSceneUbo = VK_NULL_HANDLE;
        VkDeviceSize surfaceSceneUboSize = 0;
        VkBuffer surfaceMaterials = VK_NULL_HANDLE;
        VkDeviceSize surfaceMaterialsSize = 0;
        VkBuffer surfaceBrushMap = VK_NULL_HANDLE;
        VkDeviceSize surfaceBrushMapSize = 0;
        VkBuffer surfaceWaterParams = VK_NULL_HANDLE;
        VkDeviceSize surfaceWaterParamsSize = 0;
        bool valid = false; // true once this slot has been written at least once
        bool matches(const FrameDescriptorSignature& o) const {
            return samplers == o.samplers && views == o.views && layouts == o.layouts &&
                   uboBuffer == o.uboBuffer && uboOffset == o.uboOffset && uboRange == o.uboRange &&
                   windBuffer == o.windBuffer && skyBuffer == o.skyBuffer &&
                   matrixMaskSampler == o.matrixMaskSampler &&
                   matrixMaskView == o.matrixMaskView &&
                   matrixMaskLayout == o.matrixMaskLayout &&
                   fogMapSampler == o.fogMapSampler &&
                   fogMapView == o.fogMapView &&
                   fogMapLayout == o.fogMapLayout &&
                   surfaceSamplers == o.surfaceSamplers &&
                   surfaceViews == o.surfaceViews &&
                   surfaceSceneUbo == o.surfaceSceneUbo &&
                   surfaceSceneUboSize == o.surfaceSceneUboSize &&
                   surfaceMaterials == o.surfaceMaterials &&
                   surfaceMaterialsSize == o.surfaceMaterialsSize &&
                   surfaceBrushMap == o.surfaceBrushMap &&
                   surfaceBrushMapSize == o.surfaceBrushMapSize &&
                   surfaceWaterParams == o.surfaceWaterParams &&
                   surfaceWaterParamsSize == o.surfaceWaterParamsSize;
        }
    };
    std::array<FrameDescriptorSignature, FRAMES_IN_FLIGHT> descriptorWriteCache;

    Buffer uniformBuffer;
    Buffer matrixFlareBuffer;
    TrackedHandle<VkSampler> linearSampler;

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
};