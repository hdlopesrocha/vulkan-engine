#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/scene/Renderer.hpp"
#include "src/world/weather/VolumetricSunlightSettings.hpp"

class OctreeRaymarchRenderer;

// Shadow-aware volumetric sunlight and crepuscular-ray pass.
//
// Owns the volumetric pipeline, per-frame-in-flight descriptor sets, UBOs and
// HDR output/history targets. The pass is recorded by MyApp inside the async
// solid-shade command buffer after opaque depth has been transitioned to
// SHADER_READ_ONLY_OPTIMAL. It reuses the existing octree node/root/dynamic-SDF
// descriptors (set 2) and the shared RaymarchShadow library, and emits linear
// in-scatter RGB + luminance transmittance consumed by PostProcessRenderer.
class VolumetricSunlightRenderer : public Renderer {
public:
    static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;

    VolumetricSunlightRenderer();
    ~VolumetricSunlightRenderer() override;

    // Create the renderer-owned layout, descriptor sets, UBOs, sampler,
    // pipeline and initial scaled targets. depthViews are the per-slot solid
    // D32_SFLOAT depth views that the pass samples.
    void init(VulkanApp* app, uint32_t solidWidth, uint32_t solidHeight,
              VkDescriptorSetLayout octreeSetLayout,
              const std::array<VkImageView, FRAMES>& depthViews);

    void cleanup(VulkanApp* app) override;

    // Recreate the scaled colour/history-depth images and rewrite descriptors.
    // Caller ensures the device is idle (resize/render-scale change path).
    void recreateTargets(VulkanApp* app, uint32_t solidWidth,
                         uint32_t solidHeight, float resolutionScale,
                         const std::array<VkImageView, FRAMES>& depthViews);

    // Update targets for a swapchain resize at the current resolution scale.
    void onSwapchainResized(VulkanApp* app, uint32_t solidWidth,
                            uint32_t solidHeight,
                            const std::array<VkImageView, FRAMES>& depthViews);

    float resolutionScale() const { return resolutionScale_; }
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    bool ready() const { return pipeline_ != VK_NULL_HANDLE && ready_; }

    // Write this frame's volumetric UBO and update previous-frame tracking /
    // history validity. Called from MyApp::preRenderPass() on the main thread
    // before the solid task is launched.
    void prepareFrame(VulkanApp* app, uint32_t frameIndex,
                      const VolumetricSunlightSettings& settings,
                      const glm::mat4& viewProjection,
                      const glm::vec3& viewPosition,
                      const glm::vec3& sunDirection,
                      const glm::vec3& sunColor, float dayFactor);

    // Record the full-screen volumetric pass after the solid depth target is
    // in SHADER_READ_ONLY_OPTIMAL. Returns false when disabled/unavailable or
    // the slot has no published octree revision.
    bool recordPass(VkCommandBuffer cmd, uint32_t frameIndex,
                    uint32_t solidWidth, uint32_t solidHeight,
                    VkDescriptorSet mainSet, OctreeRaymarchRenderer& octree);

    VkImageView outputView(uint32_t frameIndex) const;
    bool isActive() const { return active_; }
    void resetHistory() { historyAvailable_ = false; }

private:
    struct SlotTarget {
        VkImage colorImage = VK_NULL_HANDLE;
        VmaAllocation colorAllocation = VK_NULL_HANDLE;
        VkDeviceMemory colorMemory = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE;
        VkImage depthImage = VK_NULL_HANDLE;
        VmaAllocation depthAllocation = VK_NULL_HANDLE;
        VkDeviceMemory depthMemory = VK_NULL_HANDLE;
        VkImageView depthView = VK_NULL_HANDLE;
    };

    void createResources(VulkanApp* app);
    void createDescriptorSets(VulkanApp* app);
    void createPipeline(VulkanApp* app);
    void destroyTargets(VulkanApp* app);
    bool createTargets(VulkanApp* app);
    void writeDescriptors(VulkanApp* app,
                          const std::array<VkImageView, FRAMES>& depthViews);
    void destroyPipeline(VulkanApp* app);

    TrackedHandle<VkDescriptorSetLayout> setLayout_;
    TrackedHandle<VkDescriptorSetLayout> emptySetLayout_;
    VkDescriptorSetLayout octreeLayout_ = VK_NULL_HANDLE;
    TrackedHandle<VkDescriptorPool> descriptorPool_;
    std::array<TrackedHandle<VkDescriptorSet>, FRAMES> sets_{};
    TrackedHandle<VkPipelineLayout> pipelineLayout_;
    TrackedHandle<VkPipeline> pipeline_;
    TrackedHandle<VkSampler> sampler_;
    std::array<Buffer, FRAMES> ubos_{};
    Buffer visibilityDummy_{};

    std::array<SlotTarget, FRAMES> targets_{};

    uint32_t width_ = 0;
    uint32_t height_ = 0;
    float resolutionScale_ = 0.5f;
    bool ready_ = false;
    bool active_ = false;
    bool wasEnabled_ = false;
    bool historyAvailable_ = false;
    bool historyValidNext_ = false;
    bool loggedRecordSkip_ = false;
    bool loggedFirstPass_ = false;
    uint64_t lastSettingsSignature_ = 0;
    glm::mat4 lastViewProjection_{1.0f};
    glm::vec3 lastViewPosition_{0.0f};
    glm::vec3 lastSunDirection_{0.0f, 1.0f, 0.0f};
};
