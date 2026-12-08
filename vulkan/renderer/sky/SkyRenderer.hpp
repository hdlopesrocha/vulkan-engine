#pragma once

#include "../Renderer.hpp"
#include "../../core/VulkanApp.hpp"
#include "../../core/TrackedHandle.hpp"
#include "../../resources/SkySphere.hpp"
#include "../../pipeline/ShaderStage.hpp"
#include "../../ubo/UniformObject.hpp"
#include "../../../weather/SkySettings.hpp"
#include "../../../weather/CloudSettings.hpp"
#include "../../../weather/AtmosphereSettings.hpp"
#include <array>
#include "../CommandBufferState.hpp"

class SkyRenderer : public Renderer {
public:
    explicit SkyRenderer();
    ~SkyRenderer();

    // Create sky pipelines using dynamic rendering
    void init(VulkanApp* app);

    // Render sky sphere using internal VBO/descriptor/uniform
    void render(VulkanApp* app, VkCommandBuffer &cmd, VkDescriptorSet descriptorSet, SkySettings::Mode skyMode);

    // Initialize the sky sphere and internal VBO (optional)
    void init(VulkanApp* app, SkySettings& skySettings, VkDescriptorSet descriptorSet);
    // Attach cloud settings (shares the SkyUBO) + animation clock.
    void setCloudSettings(CloudSettings* clouds);
    // Attach the atmosphere settings (depth/height fog + scattering). The
    // atmosphere block is appended to the same SkyUBO (binding 6), so the
    // scene set and the post-process set read one upload.
    void setAtmosphereSettings(AtmosphereSettings* atmosphere);
    // Attach the dynamic ground-snow block (weather/SnowSettings); shares the
    // sky UBO, no extra binding.
    void setSnowSettings(weather::SnowSettings* snow);
    void setCloudTime(float t);
    // Accumulated cloud wind drift (world metres): host-integrated from the
    // shared wind field's ambient velocity so the cloud pattern travels with
    // the wind. Forwarded to the SkySphere UBO.
    void setCloudWindDrift(const glm::vec2& drift);
    void setCloudsEnabled(bool e);
    // Cloud ray-cast quality (Settings::raycastPixelSize): one cloud ray per
    // NxN screen-pixel block; forwarded to the SkySphere UBO.
    void setRaycastPixelSize(int px);

    // Update sky internals (e.g. SkySphere animation)
    void update(VulkanApp* app);

    void cleanup(VulkanApp* app) override;

    // --- Offscreen sky rendering ---
    // Create offscreen render targets (color + depth, 2 frames in flight)
    void createOffscreenTargets(VulkanApp* app);
    void destroyOffscreenTargets(VulkanApp* app);

    // Render the sky to its own offscreen color attachment
    void renderOffscreen(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex,
                         VkDescriptorSet descriptorSet, Buffer &uniformBuffer,
                         const UniformObject &ubo);

    // Access offscreen sky color view for sampling
    VkImageView getSkyView(uint32_t frameIndex) const {
        VkImageView v = skyColorImageViews[frameIndex % SKY_FRAMES];
        if (v != VK_NULL_HANDLE) return v;
        for (size_t i = skyColorImageViews.size(); i-- > 0; )
            if (skyColorImageViews[i] != VK_NULL_HANDLE) return skyColorImageViews[i];
        return VK_NULL_HANDLE;
    }

    // Sky UBO (binding 6) accessor — consumed by SceneRenderer for RT scene views.
    Buffer getSkyUniformBuffer() const;

    // Real all-sky photo bound at set-0 binding 29 (see CelestialSphere.glsl).
    // Null when the texture could not be loaded; the shader then falls back to
    // the procedural star lattice.
    VkImageView getStarMapView() const { return starMapView; }
    VkSampler getStarMapSampler() const { return starMapSampler; }
    bool starMapAvailable() const { return starMapView != VK_NULL_HANDLE && !starMapPlaceholder; }

    // Real lunar maps (bindings 30/31/32): albedo, tangent-space normal and a
    // packed surface map (R roughness, G ambient occlusion, B height). Always
    // valid: a 1x1 fallback keeps the bindings alive when the assets are
    // missing; moonTexturesAvailable() then selects the procedural disc.
    VkImageView getMoonAlbedoView() const { return moonAlbedo.view; }
    VkSampler getMoonAlbedoSampler() const { return moonAlbedo.sampler; }
    VkImageView getMoonNormalView() const { return moonNormal.view; }
    VkSampler getMoonNormalSampler() const { return moonNormal.sampler; }
    VkImageView getMoonSurfaceView() const { return moonSurface.view; }
    VkSampler getMoonSurfaceSampler() const { return moonSurface.sampler; }
    bool moonTexturesAvailable() const {
        return moonAlbedo.view != VK_NULL_HANDLE && !moonAlbedo.placeholder &&
               moonNormal.view != VK_NULL_HANDLE && !moonNormal.placeholder &&
               moonSurface.view != VK_NULL_HANDLE && !moonSurface.placeholder;
    }

private:
    // Load the equirectangular all-sky photo (assets/textures/sky/milkyway.jpg) into
    // a mipmapped device-local image + clap/repeat sampler. Called once from
    // init(app); a missing file logs and leaves the procedural fallback active.
    void loadStarMap(VulkanApp* app);
    void destroyStarMap(VulkanApp* app);

    // One 2D sky texture (albedo / normal / packed surface). The helper loads
    // RGBA8, builds a full mip chain and falls back to a 1x1 pixel so the
    // statically-used binding is always valid.
    struct SkyTexture {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        bool placeholder = true;
    };
    void loadMoonMaps(VulkanApp* app);
    void destroyMoonMaps(VulkanApp* app);
    bool loadSkyTexture(VulkanApp* app, const char* path, VkFormat format,
                        const uint32_t fallbackRGBA[4], const char* debugName,
                        SkyTexture& out);
    void destroySkyTexture(VulkanApp* app, SkyTexture& texture,
                           const char* debugName);

    TrackedHandle<VkShaderModule> skyFragModule;
    TrackedHandle<VkShaderModule> skyGridFragModule;

    // Fullscreen pipelines (used for on-screen sky — no vertex input, 3 vertices total)
    TrackedHandle<VkPipeline> skyFullscreenPipeline;
    TrackedHandle<VkPipelineLayout> skyFullscreenPipelineLayout;
    TrackedHandle<VkPipeline> skyFullscreenGridPipeline;
    TrackedHandle<VkPipelineLayout> skyFullscreenGridPipelineLayout;
    TrackedHandle<VkShaderModule> skyFullscreenVertModule;

    // SkySphere owns the dedicated SkyUBO (binding 6); consumed by
    // SceneRenderer for RT scene views. The on-screen/offscreen sky passes are
    // fullscreen triangles with no sphere geometry (the sphere pipelines and
    // VBO were removed with Solid360Renderer — perf report 22 M9).
    std::unique_ptr<SkySphere> skySphere;

    // Equirectangular all-sky photo (binding 29). Device-local, mipmapped;
    // the sampler wraps longitude and clamps latitude.
    VkImage starMapImage = VK_NULL_HANDLE;
    VmaAllocation starMapAllocation = VK_NULL_HANDLE;
    VkDeviceMemory starMapMemory = VK_NULL_HANDLE;
    VkImageView starMapView = VK_NULL_HANDLE;
    VkSampler starMapSampler = VK_NULL_HANDLE;
    // True when starMapView is the 1x1 black fallback (asset missing); the
    // shader then uses the procedural star field.
    bool starMapPlaceholder = false;

    // Real lunar maps. The fallback pixels keep all three bindings valid when
    // the assets are missing; moonTexturesAvailable() then selects the
    // procedural disc.
    SkyTexture moonAlbedo;
    SkyTexture moonNormal;
    SkyTexture moonSurface;
    // Cloud attachment staged before SkySphere exists (init order).
    CloudSettings* pendingClouds = nullptr;
    AtmosphereSettings* pendingAtmosphere = nullptr;
    weather::SnowSettings* pendingSnow = nullptr;
    float pendingCloudTime = 0.0f;
    glm::vec2 pendingCloudWindDrift{0.0f};
    bool pendingCloudsEnabled = true;
    bool hasPendingCloudsEnabled = false;

    // --- Offscreen equirectangular sky resources matching MAX_FRAMES_IN_FLIGHT ---
    static constexpr uint32_t SKY_FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    std::array<VkImage, SKY_FRAMES> skyColorImages = {};
    std::array<VmaAllocation, SKY_FRAMES> skyColorAllocations = {};
    std::array<VkDeviceMemory, SKY_FRAMES> skyColorMemories = {};
    std::array<VkImageView, SKY_FRAMES> skyColorImageViews = {};
    std::array<VkImageLayout, SKY_FRAMES> skyColorLayouts = {};

    // Equirect pipeline (fullscreen triangle, no vertex input, no depth)
    TrackedHandle<VkPipeline> skyEquirectPipeline;
    TrackedHandle<VkPipelineLayout> skyEquirectPipelineLayout;
    TrackedHandle<VkShaderModule> skyEquirectVertModule;
    TrackedHandle<VkShaderModule> skyEquirectFragModule;

    uint32_t offscreenWidth = 0;
    uint32_t offscreenHeight = 0;
};
