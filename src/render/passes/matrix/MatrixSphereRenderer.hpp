#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

#include "src/core/animation/MatrixSphereRain.hpp"
#include "src/core/settings/MatrixSphereSettings.hpp"
#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/render/gpu/ubo/MatrixSphereUniform.hpp"

class VulkanApp;

// Matrix Digital Rain Sphere renderer.
//
// One pure analytic SDF sphere shell, a GPU-instanced upright glyph volume
// expanded from a logical stream SSBO, an alpha-tested cube shadow map for
// real glyph shadows on the inner shell, and a sphere-only source mask consumed
// by PostProcessRenderer's lens flare. The visible rain is drawn inside the
// existing solid color+depth scope: the back shell pass writes dark stage +
// sphere far depth, glyphs are additive depth-tested billboards, and the front
// translucent shell blends over them. No CPU object or allocation per glyph.
class MatrixSphereRenderer {
public:
    static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    static constexpr uint32_t kMaxStreams = 512;
    static constexpr uint32_t kShadowFaces = 6;
    static constexpr VkFormat kSourceMaskFormat = VK_FORMAT_R8G8B8A8_UNORM;

    MatrixSphereRenderer();
    ~MatrixSphereRenderer();

    void init(VulkanApp* app);
    void cleanup(VulkanApp* app);

    bool ready() const { return ready_; }
    const MatrixSphereSettings& settings() const { return settings_; }

    // Called from MyApp::preRenderPass() on the main thread before the solid
    // task is launched. Uploads the per-frame UBO and (only when the rain
    // revision changes) the stream descriptor table for this frame slot.
    void prepareFrame(VulkanApp* app, uint32_t frameIndex,
                      const MatrixSphereSettings& settings,
                      const MatrixSphereRain& rain,
                      const glm::mat4& viewProjection,
                      const glm::mat4& invViewProjection,
                      const glm::vec3& cameraPosition,
                      float timeSeconds,
                      uint32_t width, uint32_t height);

    // Records the shadow-map depth pass and the sphere-only source-mask pass
    // into the async solid-shade command buffer before the solid scope begins.
    void recordPrepass(VkCommandBuffer cmd, uint32_t frameIndex,
                       uint32_t width, uint32_t height);

    // Records back shell/background, glyph volume and front shell inside the
    // already-open solid color+depth rendering scope.
    void drawScene(VkCommandBuffer cmd, uint32_t frameIndex,
                   uint32_t width, uint32_t height);

    VkImageView sourceMaskView(uint32_t frameIndex) const;

private:
    struct Slot {
        VkImage shadowImage = VK_NULL_HANDLE;
        VmaAllocation shadowAllocation = VK_NULL_HANDLE;
        VkDeviceMemory shadowMemory = VK_NULL_HANDLE;
        VkImageView shadowArrayView = VK_NULL_HANDLE;
        std::array<VkImageView, kShadowFaces> shadowLayerViews{};
        bool shadowLayoutInitialized = false;

        VkImage maskImage = VK_NULL_HANDLE;
        VmaAllocation maskAllocation = VK_NULL_HANDLE;
        VkDeviceMemory maskMemory = VK_NULL_HANDLE;
        VkImageView maskView = VK_NULL_HANDLE;
        bool maskLayoutInitialized = false;

        Buffer ubo;
        Buffer streams;
        VkDescriptorSet set = VK_NULL_HANDLE;
        uint64_t streamRevision = 0;
        bool streamUploaded = false;
        uint32_t glyphInstances = 0;
    };

    void createDescriptors(VulkanApp* app);
    void createPipelines(VulkanApp* app);
    void createTargets(VulkanApp* app, uint32_t width, uint32_t height,
                       uint32_t shadowResolution);
    void destroyTargets(VulkanApp* app);
    void writeSet(VulkanApp* app, uint32_t slot);
    void releaseImageView(VulkanApp* app, VkImageView& view);

    VulkanApp* app_ = nullptr;
    bool initialized_ = false;
    bool ready_ = false;

    uint32_t width_ = 0;
    uint32_t height_ = 0;
    uint32_t shadowResolution_ = 0;
    MatrixSphereSettings settings_{};

    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;

    VkPipeline sourceMaskPipeline_ = VK_NULL_HANDLE;
    VkPipeline shadowPipeline_ = VK_NULL_HANDLE;
    VkPipeline shellBackPipeline_ = VK_NULL_HANDLE;
    VkPipeline glyphPipeline_ = VK_NULL_HANDLE;
    VkPipeline shellFrontPipeline_ = VK_NULL_HANDLE;

    std::array<Slot, FRAMES> slots_{};
};
