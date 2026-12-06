#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../resources/Buffer.hpp"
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
// instanced quad pipeline and the static instance buffer. It draws inside an
// already-begun solid colour+depth scope, after the terrain and tree impostors,
// so the cards share the scene depth buffer. Cards are two-sided alpha cutouts:
// they depth-test and depth-write, never blend.
//
// Wind is computed in the vertex shader from the live time/direction/strength
// and the per-instance stiffness/phase. Branch sway is a card displacement
// around the static branch SDF; it does not deform the SDF branches.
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

    // Uploads a completed CPU card vector. Must be called outside frame
    // recording; when replacing a buffer that may still be in flight, wait for
    // the device to go idle first (the normal scene-load path has no prior
    // draw). Empty input clears the instance buffer.
    bool setInstances(VulkanApp* app, std::span<const foliage::FoliageInstance> instances);

    // Drops the instance buffer while keeping the pipeline and atlases.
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
    // True when at least one card is uploaded (independent of settings.enabled).
    bool hasContent() const { return instanceCount_ > 0 && instanceBuffer_.buffer != VK_NULL_HANDLE; }
    uint32_t instanceCount() const { return instanceCount_; }

    // Scene forests upload their cards contiguously at the end of the shared
    // instance buffer. When the camera leaves a trailing grove, the matching
    // tail is hidden from the draw; 0 disables all cards for this frame.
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

    // Matches the five vec4 instance attributes in Foliage.vert.
    struct GpuInstance {
        glm::vec4 centerSize;
        glm::vec4 axisXStiffness;
        glm::vec4 axisYPhase;
        glm::vec4 axisZCell;
        glm::vec4 tintFade;
    };
    static_assert(sizeof(GpuInstance) == 80, "Foliage GPU instance stride");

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

    Buffer instanceBuffer_{};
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
