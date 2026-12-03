#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../resources/Buffer.hpp"
#include "../../../utils/LayerImpostor.hpp"
#include "../../../utils/Layer.hpp"

#include <memory>
#include <vector>

#include <glm/glm.hpp>

// Renders Layer::impostor() billboards into the solid color/depth pass.
//
// Each layer's atlas is uploaded once when the loader publishes it. The draw
// is a single instanced quad draw per asset, so a far biome with hundreds of
// trees costs one indirect-free draw and one sampled texture. The vertex
// shader culls every instance closer than the shared impostor distance: inside
// that range the layer's real SDF geometry is revealed by MyApp.
class TreeImpostorRenderer : public Renderer {
public:
    TreeImpostorRenderer() = default;
    ~TreeImpostorRenderer() override = default;

    void cleanup(VulkanApp* app) override;

    // Publish (or replace) one layer's CPU impostor. Passing a null asset or
    // an invalid atlas clears the layer. Safe to call from the main thread
    // outside frame recording.
    void setLayerImpostor(VulkanApp* app, Layer::Id layer,
                          std::shared_ptr<const LayerImpostor> impostor,
                          bool enabled);
    void clearLayerImpostor(VulkanApp* app, Layer::Id layer);
    // Drops every uploaded asset while keeping the pipeline alive. Call after
    // deviceWaitIdle() when the scene content is about to be replaced.
    void clearAll(VulkanApp* app);
    // Drops assets whose layer is no longer live (layer removal).
    void retainLayers(VulkanApp* app, const std::vector<Layer::Id>& live);

    bool hasContent() const;
    // Nearest instance distance to `cameraPos`, ignoring disabled assets.
    // +infinity when no instanced impostor exists.
    float nearestDistance(const glm::vec3& cameraPos) const;

    // Records into an already-begun solid color+depth scope.
    void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex,
              VkDescriptorSet mainSet, float impostorDistance);

private:
    struct Asset {
        Layer::Id layer = -1;
        std::shared_ptr<const LayerImpostor> cpu;
        Buffer instances;
        uint32_t instanceCount = 0;
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        VkDescriptorPool descPool = VK_NULL_HANDLE;
        VkDescriptorSet descSet = VK_NULL_HANDLE;
        bool enabled = true;
    };

    // Matches TreeImpostor.vert (48-byte instance stride).
    struct GPUInstance {
        glm::vec4 positionHeight; // xyz = world position, w = world height
        glm::vec4 yawAspect;      // x = yaw, y = width/height, zw unused
        glm::vec4 tint;           // rgb tint, w unused
    };
    static_assert(sizeof(GPUInstance) == 48, "Tree impostor instance stride");

    bool ensurePipeline(VulkanApp* app);
    bool ensureAsset(VulkanApp* app, Asset& asset,
                     std::shared_ptr<const LayerImpostor> impostor);
    void destroyAsset(VulkanApp* app, Asset& asset);
    Asset* findAsset(Layer::Id layer);

    std::vector<Asset> assets_;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descSetLayout_ = VK_NULL_HANDLE;
    Buffer quadVertexBuffer_{};
    Buffer quadIndexBuffer_{};
    uint32_t quadIndexCount_ = 0;
};
