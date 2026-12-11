#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../resources/Buffer.hpp"
#include "../../../math/geometry/Transformation.hpp"
#include "../../../models/tree/foliage/FoliageInstance.hpp"
#include "../../../models/tree/foliage/FoliageLeafType.hpp"
#include "../../../models/tree/foliage/FoliageSettings.hpp"

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

// Instanced leaf-card renderer for procedural trees.
//
// The renderer owns the three atlas array images (colour sRGB, tangent-space
// normal, packed AO/roughness/opacity), a sampled-image descriptor set, the
// instanced quad pipeline, one shared local-space card set per tree model and
// one compact transform per tree instance. It draws inside an already-begun
// solid colour+depth scope, after the terrain and tree impostors, so the cards
// share the scene depth buffer. Cards are two-sided alpha cutouts: they
// depth-test and depth-write, never blend.
//
// A model's cards are uploaded once; each draw expands `cardCount * treeCount`
// instances and the vertex shader composes the two streams. The per-instance
// data is only the tree Transformation (position, scale, rotation), not a
// private copy of the cards.
//
// Wind is computed in the vertex shader from the live time/direction/strength
// and the per-card stiffness/phase plus a per-tree phase offset. Branch sway
// is a card displacement around the static branch SDF; it does not deform the
// SDF branches.
class FoliageRenderer : public Renderer {
public:
    FoliageRenderer() = default;
    ~FoliageRenderer() override = default;

    // Loads the three atlases and creates the sampler, descriptor set, pipeline
    // and unit quad. Safe to call more than once; returns false on failure and
    // leaves the renderer clean.
    bool init(VulkanApp* app);

    // Releases every GPU resource. Must run while the device is valid.
    void cleanup(VulkanApp* app) override;

    // Builder/render settings. Called from the editor or the scene loader.
    void setSettings(const foliage::FoliageSettings& settings);
    const foliage::FoliageSettings& settings() const { return settings_; }

    // One model's shared card set and the transforms that reuse it.
    struct CardLayer {
        std::span<const foliage::FoliageInstance> cards;
        std::span<const Transformation> trees;
    };

    // Uploads the shared card sets and per-tree transforms. Cards are copied
    // once per layer/model; trees are copied as compact 48-byte transforms.
    // Must be called outside frame recording; when replacing buffers that may
    // still be in flight, wait for the device to go idle first.
    bool setForest(VulkanApp* app, std::span<const CardLayer> layers);

    // Drops the card/tree buffers while keeping the pipeline and atlases.
    void clearInstances(VulkanApp* app);
    void clear(VulkanApp* app) { clearInstances(app); }

    // Per-frame wind state. timeSeconds is a monotonically increasing clock;
    // direction is flattened to the XZ plane and normalized; strength >= 0.
    void update(float timeSeconds, const glm::vec3& windDirection,
                float windStrength);

    // Records the instanced card draw into an active solid colour+depth scope.
    // mainSet is the scene set 0 (UniformObject UBO); frameIndex is accepted
    // for call-site symmetry even though the draw has no per-frame resources.
    void draw(VulkanApp* app, VkCommandBuffer commandBuffer, uint32_t frameIndex,
              VkDescriptorSet mainSet);

    bool ready() const;
    // True when at least one rendered card is uploaded (independent of
    // settings.enabled).
    bool hasContent() const {
        return instanceCount_ > 0 && cardBuffer_.buffer != VK_NULL_HANDLE &&
               treeBuffer_.buffer != VK_NULL_HANDLE;
    }
    uint32_t instanceCount() const { return instanceCount_; }

    // Layer draw ranges are appended in scene order. When the camera leaves a
    // trailing grove, the matching rendered-card tail is hidden from the
    // per-layer draws; 0 disables all cards for this frame.
    void setVisibleInstanceCount(uint32_t count);
    uint32_t visibleInstanceCount() const { return visibleInstanceCount_; }

    // CPU down-sampled copy of the colour atlas for the editor preview. The
    // full atlas is 2048x1024 with 512 px cells; the preview is 256x128 with
    // 64 px cells. Out-of-range reads return transparent black.
    uint32_t atlasPreviewWidth() const { return previewWidth_; }
    uint32_t atlasPreviewHeight() const { return previewHeight_; }
    glm::u8vec4 atlasPreviewPixel(uint32_t x, uint32_t y) const;

private:
    struct AtlasImage {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        uint32_t mipLevels = 1;
    };

    // Compact per-tree transform read by Foliage.vert. Uniform scale matches
    // every procedural forest placement; a non-uniform scale still gets the
    // correct centre and normalised axes.
    struct GpuTree {
        glm::vec4 position; // xyz = world position
        glm::vec4 scale;    // xyz = model scale
        glm::vec4 rotation; // quaternion xyzw
    };
    static_assert(sizeof(GpuTree) == 48, "Foliage GPU tree stride");

    // One shared card set expanded over its tree transforms in the draw.
    struct LayerDraw {
        uint32_t cardOffset = 0;
        uint32_t cardCount = 0;
        uint32_t treeOffset = 0;
        uint32_t treeCount = 0;
    };

    bool loadAtlas(VulkanApp* app, const char* path, VkFormat format,
                   const char* debugName, bool makePreview, AtlasImage& out);
    void destroyAtlas(VulkanApp* app, AtlasImage& atlas);
    bool createPipeline(VulkanApp* app);
    void destroyPipeline(VulkanApp* app);
    bool updateDescriptors(VulkanApp* app);

    AtlasImage colorAtlas_{};
    AtlasImage normalAtlas_{};
    AtlasImage paramsAtlas_{};
    VkSampler atlasSampler_ = VK_NULL_HANDLE;

    VkDescriptorSetLayout descriptorSetLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet_ = VK_NULL_HANDLE;

    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout_ = VK_NULL_HANDLE;

    Buffer quadVertexBuffer_{};
    Buffer quadIndexBuffer_{};
    uint32_t quadIndexCount_ = 0;

    Buffer cardBuffer_{};
    Buffer treeBuffer_{};
    std::vector<LayerDraw> layers_;
    uint32_t instanceCount_ = 0;
    uint32_t visibleInstanceCount_ = 0;

    foliage::FoliageSettings settings_{};
    float timeSeconds_ = 0.0f;
    glm::vec3 windDirection_{1.0f, 0.0f, 0.0f};
    float windStrength_ = 1.0f;

    std::vector<glm::u8vec4> previewPixels_;
    uint32_t previewWidth_ = 0;
    uint32_t previewHeight_ = 0;

    bool initialized_ = false;
};
