#pragma once

#include "src/render/scene/Renderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/layers/Layer.hpp"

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
// one draw and two sampled textures. The vertex shader normally culls every
// instance closer than the asset's hand-off distance: inside that range the
// layer's real SDF geometry is revealed by MyApp. A full-impostor asset
// (Render off, Impostor on) is pushed with a near-zero cull distance instead,
// so billboards cover the near range too.
class TreeImpostorRenderer : public Renderer {
public:
    using LayerNameResolver = std::function<std::string(Layer::Id)>;

    TreeImpostorRenderer() = default;
    ~TreeImpostorRenderer() override = default;

    void cleanup(VulkanApp* app) override;

    // Publish (or replace) one layer's CPU impostor. Passing a null asset or
    // an invalid atlas clears the layer. `impostorEnabled` gates the draw;
    // `renderEnabled` is the layer's Render gate and selects the distance mode:
    // with Render off the real SDF root is hidden and this asset becomes a
    // full impostor (no near cull), so billboards cover every distance.
    // Safe to call from the main thread outside frame recording.
    void setLayerImpostor(VulkanApp* app, Layer::Id layer,
                          std::shared_ptr<const LayerImpostor> impostor,
                          bool impostorEnabled, bool renderEnabled);
    // Drops every uploaded asset while keeping the pipeline alive. Call after
    // deviceWaitIdle() when the scene content is about to be replaced.
    void clearAll(VulkanApp* app);
    // Drops assets whose layer is no longer live (layer removal).
    void retainLayers(VulkanApp* app, const std::vector<Layer::Id>& live);

    bool hasContent() const;
    // ── Read-only inspection (Impostor widget / diagnostics) ───────────────
    // Every layer with an uploaded atlas, in publish order. Disabled assets
    // stay listed so a widget can preview a family that is currently culled.
    std::vector<Layer::Id> treeLayers() const;
    bool hasTreeImpostor(Layer::Id layer) const;
    // Dedicated ImGui backend descriptor set (its 1-binding SAMPLED_IMAGE
    // layout) wrapping the layer's albedo atlas, for ImGui::Image or
    // ImDrawList::AddImageQuad. Separate from the renderer's two-binding
    // render descriptor set. VK_NULL_HANDLE when absent.
    VkDescriptorSet getAtlasImGuiDescSet(Layer::Id layer) const;
    // Optional display-name source used by the inspection API; when unset,
    // layerLabel() falls back to "Tree layer <id>".
    void setLayerNameResolver(LayerNameResolver resolver);
    std::string layerLabel(Layer::Id layer) const;

    // Conservative billboard sway. The state is pushed as a constant and
    // modulates upper vertices only, so the trunk base stays planted and the
    // impostor-distance cull is unaffected. Disabled by strength = 0.
    void setWind(const glm::vec2& directionXZ, float strength);
    // Scene clock seconds (deterministic offline rendering / shared wind clock).
    void setWindTime(float timeSeconds) { windTime_ = timeSeconds; }
    float windTime() const { return windTime_; }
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
        // Two-binding render set (albedo + shading atlas) used by draw().
        VkDescriptorSet descSet = VK_NULL_HANDLE;
        // Separate backend-owned ImGui set wrapping only the albedo atlas.
        VkDescriptorSet imguiDescSet = VK_NULL_HANDLE;
        bool enabled = true;
        // Render gate off + Impostor on: the billboard owns every distance,
        // including the near range where the SDF root is normally revealed.
        bool fullImpostor = false;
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
    float windTime_ = 0.0f;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout descSetLayout_ = VK_NULL_HANDLE;
    Buffer quadVertexBuffer_{};
    Buffer quadIndexBuffer_{};
    uint32_t quadIndexCount_ = 0;
};
