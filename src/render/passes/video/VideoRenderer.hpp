#pragma once

#include "src/render/scene/Renderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/gpu/resources/TextureImage.hpp"
#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/gpu/pipeline/VideoTestShapePushConstants.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

class VideoTextureService;

// ── Video layer renderer ──────────────────────────────────────────────────
// Renders the video scene layer: every video material is drawn as an analytic
// SDF whose surface is displaced by the Albedo-derived height field, after
// solid and water (the composite order is Solid -> Water -> Video) into its own
// offscreen color+depth target.
//
// The color target stores the material albedo in rgb and the material blend
// mode in alpha, encoded as (mode + 1) / 32 with 0 meaning "no video". The
// post-process composite decodes it and applies the matching Photoshop-style
// blend mode (shaders/includes/BlendModes.glsl) against the already composed
// scene color, which is why the video layer needs a separate pass: a forward
// draw cannot read the destination it blends with.
//
// The video shapes are true-displacement implicit surfaces:
//   sphere: F(p) = length(p - centre) - radius - H(dir(p))
//   cube:   F(p) = sdBox(p - centre, halfExtent) - H(dir(p))
// H is the signed world-space height extracted from the video Albedo and
// sampled on the undisplaced base surface, so colour and relief stay locked to
// the shape. The camera ray is marched against F, the hit depth is written to
// gl_FragDepth, and the shading normal is reconstructed from the spatial
// derivatives of the same field. There is no raster displacement fallback.
//
// The Test scene's original VideoCube plus VideoSphere1/2/3 and
// VideoCube1/2/3 are drawn this way. setTestShape() selects the active shape,
// its material/slot and its centre/extent; the hit colour and depth land in the
// same color/depth targets as the composited video layer.
class VideoRenderer : public Renderer {
public:
    static constexpr uint32_t VIDEO_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;

    VideoRenderer();
    ~VideoRenderer() override;

    void init(VulkanApp* app);
    void createPipelines(VulkanApp* app);
    void createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height);
    void destroyRenderTargets(VulkanApp* app);
    void onSwapchainResized(VulkanApp* app, uint32_t width, uint32_t height);
    void cleanup(VulkanApp* app) override;

    // Bind the video texture array (set 1). Pass nullptr to keep the dummy
    // 1x1 black texture (no video service: the layer clears to "no video").
    void setVideoTexture(VulkanApp* app, VideoTextureService* service);

    // Which analytic-SDF video shape the pass should draw.
    enum class VideoTestShapeKind { None, Sphere, Cube };

    // Configure the analytic-SDF raymarched video shape. The Test scene
    // forwards the original VideoCube (Cube, centre at the origin, half extent
    // 64) plus VideoSphere1/2/3 (Spheres, radius 40) and VideoCube1/2/3
    // (Cubes, half extent 40). materialIndex selects the video material and
    // slot selects the video-array layer. Disabled when no shape is active.
    void setTestShape(VideoTestShapeKind kind, int materialIndex, int slot,
                      const glm::vec3& center = glm::vec3(0.0f),
                      float extent = 40.0f);

    // True only while setTestShape() has an enabled shape. When false the
    // caller must not record draw() (nothing samples the target anyway) and
    // must bind dummyColorView() to the composite, because the real targets
    // may still hold the last active frame.
    bool hasActiveShape() const { return testShapeKind_ != VideoTestShapeKind::None; }

    // Record the whole video pass: clear the target, draw the active analytic
    // displaced shape and transition the targets back to SHADER_READ_ONLY.
    void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
              VkDescriptorSet sceneSet);

    VkImageView colorView(uint32_t frameIndex) const {
        return (frameIndex < VIDEO_FRAMES) ? colorViews[frameIndex] : VK_NULL_HANDLE;
    }
    VkImageView depthView(uint32_t frameIndex) const {
        return (frameIndex < VIDEO_FRAMES) ? depthViews[frameIndex] : VK_NULL_HANDLE;
    }
    // 1x1 black-with-alpha-0 layer in SHADER_READ_ONLY_OPTIMAL. The composite
    // decodes alpha 0 as "no video", so binding this view for both video
    // inputs makes an inactive/absent pass indistinguishable from a cleared
    // pass without touching the full-resolution targets. Valid once
    // createPipelines() (or setVideoTexture()) has created the descriptor set;
    // both color and depth inputs must use it (the stale depth target is still
    // in DEPTH_STENCIL_ATTACHMENT_OPTIMAL and is not sampleable as-is).
    VkImageView dummyColorView() const { return dummyVideo.view; }

private:
    // Opens the dynamic-rendering scope with a cleared color (0,0,0,0) and
    // depth (1.0); endPass() closes it and restores the sampled layouts.
    bool beginPass(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex);
    void endPass(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex);
    bool createVideoDescriptorSet(VulkanApp* app);
    void writeVideoDescriptor(VulkanApp* app, VkImageView albedoView, VkSampler albedoSampler,
                              VkImageView derivedView, VkSampler derivedSampler);

    TrackedHandle<VkPipeline> testPipeline;
    TrackedHandle<VkPipelineLayout> testPipelineLayout;
    TrackedHandle<VkPipeline> cubePipeline;
    VideoTestShapeKind testShapeKind_ = VideoTestShapeKind::None;
    int testShapeMaterial_ = -1;
    int testShapeSlot_ = -1;
    glm::vec3 testShapeCenter_{0.0f};
    float testShapeExtent_ = 40.0f;
    TrackedHandle<VkDescriptorSetLayout> videoSetLayout;
    TrackedHandle<VkDescriptorPool> videoSetPool;
    VkDescriptorSet videoSet = VK_NULL_HANDLE;
    VkImageView boundVideoView = VK_NULL_HANDLE;
    VkSampler boundVideoSampler = VK_NULL_HANDLE;
    VkImageView boundDerivedView = VK_NULL_HANDLE;
    VkSampler boundDerivedSampler = VK_NULL_HANDLE;

    // Dummy 1x1 layers used until a real video array is bound.
    TextureImage dummyVideo;
    TextureImage dummyDerived;
    VkSampler dummySampler = VK_NULL_HANDLE;

    std::array<VkImage, VIDEO_FRAMES> colorImages{};
    std::array<VmaAllocation, VIDEO_FRAMES> colorAllocations{};
    std::array<VkDeviceMemory, VIDEO_FRAMES> colorMemories{};
    std::array<VkImageView, VIDEO_FRAMES> colorViews{};
    std::array<VkImageLayout, VIDEO_FRAMES> colorLayouts{};

    std::array<VkImage, VIDEO_FRAMES> depthImages{};
    std::array<VmaAllocation, VIDEO_FRAMES> depthAllocations{};
    std::array<VkDeviceMemory, VIDEO_FRAMES> depthMemories{};
    std::array<VkImageView, VIDEO_FRAMES> depthViews{};
    std::array<VkImageLayout, VIDEO_FRAMES> depthLayouts{};

    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
};
