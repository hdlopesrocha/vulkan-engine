#pragma once

// One live scene window's GPU render path.
//
// The engine's main SceneRenderer is a single-scene stack. A scene window needs
// its own terrain table, per-view uniform buffer and offscreen targets so every
// visible window can be marched in the same frame. This class owns exactly that
// slice: an OctreeRaymarchRenderer (table revisions + SDF terrain pass) and a
// small composite pass that fills misses with the shared sky. The main
// single-scene post-process chain stays untouched and keeps owning vegetation,
// video, fire, brush overlays and the tabbed (non-window) view.
//
// Lifetime: create on the main thread, call resize() after the source scene
// descriptor sets exist, uploadTable() when the CPU table changes, then record()
// per frame from the async scene-view command buffer. cleanup() waits for the
// device before destroying the per-view images.

#include <array>
#include <cstdint>
#include <memory>

#include <vulkan/vulkan.h>
#include <glm/glm.hpp>

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/geometry/octree/raymarch/OctreeRaymarchTable.hpp"
#include "src/render/passes/octree/OctreeRaymarchRenderer.hpp"

class SceneDescriptorLayout;
struct UniformObject;

class SceneViewRenderer {
public:
    static constexpr uint32_t FRAMES = OctreeRaymarchRenderer::RAYMARCH_FRAMES;

    SceneViewRenderer() = default;
    ~SceneViewRenderer() = default;

    SceneViewRenderer(const SceneViewRenderer&) = delete;
    SceneViewRenderer& operator=(const SceneViewRenderer&) = delete;

    // `sceneLayout` is the application's set-0 layout (SceneDescriptorLayout).
    // The per-view sets are copies of the application's static scene bindings
    // with only binding 0 (main UBO) redirected.
    void init(VulkanApp* app, SceneDescriptorLayout* sceneLayout);

    // Recreates the per-view targets at `width` x `height`. The caller must
    // republish the ImGui texture ids returned by finalView(). Waits for the
    // device (major resource rebuild).
    void resize(VulkanApp* app, uint32_t width, uint32_t height);

    // Re-copies the static scene bindings from the application's main sets.
    // Call after the texture arrays / material tables are rebuilt.
    void refreshSceneBindings(VulkanApp* app);

    // Share the immutable CPU revision across panes; only the descriptor
    // set/buffers are per-pane. The table must outlive every uploadTable() call.
    void setTable(std::shared_ptr<const OctreeRaymarchTable> table, uint64_t version);
    // Select the flat/procedural octree shader variants for this pane's normal
    // render path (procedural variant pipelines are compiled lazily on use).
    void setProceduralShaderRequired(bool proceduralTrace, bool proceduralShade) {
        if (raymarch_)
            raymarch_->setProceduralShaderRequired(proceduralTrace, proceduralShade);
    }
    void setStadiumCompactShader(bool enabled) {
        if (raymarch_) raymarch_->setStadiumCompactShader(enabled);
    }
    void setVehicleCompactFlatShader(bool enabled) {
        if (raymarch_) raymarch_->setVehicleCompactFlatShader(enabled);
    }
    void setCharacterCompactFlatShader(bool enabled) {
        if (raymarch_) raymarch_->setCharacterCompactFlatShader(enabled);
    }
    uint64_t tableVersion() const { return tableVersion_; }
    // Publish the CPU table into the frame slot. Call on the main thread after
    // the frame slot's fence wait, before record().
    void uploadTable(uint32_t frameIndex);

    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }
    size_t maxNodes() const { return raymarch_ ? raymarch_->maxNodes() : 0; }
    bool ready() const { return width_ > 0 && height_ > 0 && mainSets_[0] != VK_NULL_HANDLE; }

    // Per-view camera UBO for the frame. `base` is the app's current scene UBO;
    // the view projection/position are overridden.
    void writeFrameUbo(uint32_t frameIndex, const UniformObject& base,
                       const glm::mat4& viewProjection,
                       const glm::vec3& viewPosition);

    // Record this view into `cmd`: terrain march, then sky composite. The caller
    // must record this outside any dynamic-rendering scope.
    void record(VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
                VkImageView skyView, VkDescriptorSet brushSet);

    VkImageView finalView(uint32_t frameIndex) const;
    VkSampler sampler() const { return sampler_; }

    // Waits for the device, destroys the per-view images and registered objects.
    void cleanup(VulkanApp* app);

private:
    struct TargetSet {
        VkImage color = VK_NULL_HANDLE;
        VmaAllocation colorAlloc = VK_NULL_HANDLE;
        VkDeviceMemory colorMemory = VK_NULL_HANDLE;
        VkImageView colorView = VK_NULL_HANDLE;

        VkImage depth = VK_NULL_HANDLE;
        VmaAllocation depthAlloc = VK_NULL_HANDLE;
        VkDeviceMemory depthMemory = VK_NULL_HANDLE;
        VkImageView depthView = VK_NULL_HANDLE;

        VkImage final = VK_NULL_HANDLE;
        VmaAllocation finalAlloc = VK_NULL_HANDLE;
        VkDeviceMemory finalMemory = VK_NULL_HANDLE;
        VkImageView finalView = VK_NULL_HANDLE;
    };

    void createCompositeResources(VulkanApp* app);
    void createMainDescriptorSets(VulkanApp* app);
    void destroyTargets(VulkanApp* app);
    void destroyImages(VulkanApp* app, TargetSet& t);
    void updateCompositeDescriptor(uint32_t frameIndex, VkImageView skyView);

    VulkanApp* app_ = nullptr;
    SceneDescriptorLayout* sceneLayout_ = nullptr;

    std::unique_ptr<OctreeRaymarchRenderer> raymarch_;
    std::shared_ptr<const OctreeRaymarchTable> table_;
    uint64_t tableVersion_ = 0;
    bool hasTable_ = false;
    int debugMode_ = 0;

    uint32_t width_ = 0;
    uint32_t height_ = 0;
    VkFormat colorFormat_ = VK_FORMAT_UNDEFINED;

    std::array<TargetSet, FRAMES> targets_{};

    // Per-view set-0 copies (main UBO + SSR redirection).
    VkDescriptorPool mainPool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, FRAMES> mainSets_{};
    std::array<Buffer, FRAMES> mainUbos_{};

    // Small sky composite pass.
    VkDescriptorSetLayout compositeLayout_ = VK_NULL_HANDLE;
    VkPipelineLayout compositePipelineLayout_ = VK_NULL_HANDLE;
    VkPipeline compositePipeline_ = VK_NULL_HANDLE;
    VkDescriptorPool compositePool_ = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, FRAMES> compositeSets_{};
    std::array<Buffer, FRAMES> compositeUbos_{};
    VkSampler sampler_ = VK_NULL_HANDLE;
};
