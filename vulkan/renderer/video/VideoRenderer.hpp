#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../core/TrackedHandle.hpp"
#include "../../resources/TextureImage.hpp"
#include "../indirect/IndirectRenderer.hpp"
#include "../CommandBufferState.hpp"
#include "../../pipeline/VideoTestShapePushConstants.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

class VideoTextureService;

// ── Video layer renderer ──────────────────────────────────────────────────
// Renders the video scene layer: octree geometry whose materials are
// MaterialKind::Video. The layer is drawn after solid and water (the composite
// order is Solid -> Water -> Video) into its own offscreen color+depth target.
//
// The color target stores the material albedo in rgb and the material blend
// mode in alpha, encoded as (mode + 1) / 32 with 0 meaning "no video". The
// post-process composite decodes it and applies the matching Photoshop-style
// blend mode (shaders/includes/BlendModes.glsl) against the already composed
// scene color, which is why the video layer needs a separate pass: a forward
// draw cannot read the destination it blends with.
//
// Geometry uses the engine's standard octree mesh format (IndirectRenderer),
// the non-tessellated solid vertex shader and a dedicated fragment shader that
// samples the video texture array through the material's textureIndex. The
// second set binding carries the per-frame derived map array (its roughness
// channel feeds the lighting). Surface relief comes from the Albedo-derived
// bump/carving height field stored in the packed Material parameters, so the
// layer is shaded with the material's default lighting values.
//
// The Test scene's VideoSphere1/2/3 and VideoCube1/2/3 entries have no octree
// geometry: the same pass draws them with dedicated fullscreen analytic-SDF
// fragment shaders that intersect the displaced sphere or cube. setTestShape()
// selects that path; its hit colour and depth land in the same color/depth
// targets as the raster video layer.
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

    // Which analytic-SDF test shape the video pass should draw.
    enum class VideoTestShapeKind { None, Sphere, Cube };

    // Configure the analytic-SDF raymarched video test shape. The Test scene
    // forwards VideoSphere1/2/3 (spheres) and VideoCube1/2/3 (cubes) here;
    // materialIndex selects the reserved video material and slot selects the
    // video-array layer. Disabled when no test shape is active.
    void setTestShape(VideoTestShapeKind kind, int materialIndex, int slot);

    // Record the whole video pass: GPU-cull the layer's chunks, clear the
    // target, draw every visible mesh, optionally raymarch the test shape and
    // transition the targets back to SHADER_READ_ONLY.
    void draw(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
              VkDescriptorSet sceneSet, const glm::mat4& viewProjection,
              const glm::vec3& cameraPos, float lodBias, int maxTargetLod);

    IndirectRenderer& getIndirectRenderer() { return indirectRenderer; }

    VkImageView colorView(uint32_t frameIndex) const {
        return (frameIndex < VIDEO_FRAMES) ? colorViews[frameIndex] : VK_NULL_HANDLE;
    }
    VkImageView depthView(uint32_t frameIndex) const {
        return (frameIndex < VIDEO_FRAMES) ? depthViews[frameIndex] : VK_NULL_HANDLE;
    }

private:
    // Opens the dynamic-rendering scope with a cleared color (0,0,0,0) and
    // depth (1.0); endPass() closes it and restores the sampled layouts.
    bool beginPass(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex);
    void endPass(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex);
    bool createVideoDescriptorSet(VulkanApp* app);
    void writeVideoDescriptor(VulkanApp* app, VkImageView albedoView, VkSampler albedoSampler,
                              VkImageView derivedView, VkSampler derivedSampler);

    IndirectRenderer indirectRenderer;
    TrackedHandle<VkPipeline> pipeline;
    TrackedHandle<VkPipelineLayout> pipelineLayout;
    TrackedHandle<VkPipeline> testPipeline;
    TrackedHandle<VkPipelineLayout> testPipelineLayout;
    TrackedHandle<VkPipeline> cubePipeline;
    VideoTestShapeKind testShapeKind_ = VideoTestShapeKind::None;
    int testShapeMaterial_ = -1;
    int testShapeSlot_ = -1;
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
