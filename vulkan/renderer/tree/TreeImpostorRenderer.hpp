#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../resources/Buffer.hpp"
#include "../../../utils/LayerImpostor.hpp"
#include "../../../utils/Layer.hpp"

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

// Renders Layer::impostor() billboards into the solid color/depth pass.
//
// Each layer's CPU asset is uploaded once when the loader publishes it: a
// premultiplied albedo atlas with its full mip chain and a half-resolution
// shading atlas (tree-space normal, leaf mask, AO). The draw is a single
// instanced quad draw per asset, so a far biome with hundreds of trees costs
// one draw and two sampled textures. The vertex shader culls every instance
// closer than the shared impostor distance: inside that range the layer's real
// SDF geometry is revealed by MyApp.
class TreeImpostorRenderer : public Renderer {
public:
    using LayerNameResolver = std::function<std::string(Layer::Id)>;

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

    // ── Read-only inspection (Impostor widget / diagnostics) ───────────────
    // Every layer with an uploaded atlas, in publish order. Disabled assets
    // stay listed so a widget can preview a family that is currently culled.
    std::vector<Layer::Id> treeLayers() const;
    bool hasTreeImpostor(Layer::Id layer) const;
    // Descriptor set (combined image sampler) wrapping the layer's atlas, for
    // ImGui::Image/ImDrawList::AddImageQuad. VK_NULL_HANDLE when absent.
    VkDescriptorSet getAtlasImGuiDescSet(Layer::Id layer) const;
    // Optional display-name source used by the inspection API; when unset,
    // layerLabel() falls back to "Tree layer <id>".
    void setLayerNameResolver(LayerNameResolver resolver);
    std::string layerLabel(Layer::Id layer) const;

    // Conservative billboard sway. The state is pushed as a constant and
    // modulates upper vertices only, so the trunk base stays planted and the
    // impostor-distance cull is unaffected. Disabled by strength = 0.
    void setWind(const glm::vec2& directionXZ, float strength);
    glm::vec2 windDirection() const { return windDirection_; }
    float windStrength() const { return windStrength_; }

    // Records into an already-begun solid color+depth scope.
    void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex,
              VkDescriptorSet mainSet, float impostorDistance);

private:
    struct Asset {
        Layer::Id layer = -1;
        std::shared_ptr<const LayerImpostor> cpu;
        Buffer instances;
        uint32_t instanceCount = 0;
        uint32_t mipLevels = 1;
        // Colour atlas: linear premultiplied albedo + coverage.
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        // Shading atlas: octahedral tree-space normal, leaf mask, AO.
        VkImage normalImage = VK_NULL_HANDLE;
        VmaAllocation normalAllocation = VK_NULL_HANDLE;
        VkDeviceMemory normalMemory = VK_NULL_HANDLE;
        VkImageView normalView = VK_NULL_HANDLE;
        // Shared by both atlas images (explicit LOD 0 for the shading data).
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
    LayerNameResolver nameResolver_;
    glm::vec2 windDirection_{0.92f, 0.39f};
    float windStrength_ = 0.35f;
    std::chrono::steady_clock::time_point windEpoch_ =
        std::chrono::steady_clock::now();
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descSetLayout_ = VK_NULL_HANDLE;
    Buffer quadVertexBuffer_{};
    Buffer quadIndexBuffer_{};
    uint32_t quadIndexCount_ = 0;
};
