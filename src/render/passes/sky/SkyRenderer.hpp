#pragma once

#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/weather/AtmosphereFogMap.hpp"
#include "src/world/weather/AtmosphereLut.hpp"
#include "src/world/weather/MoonRuntime.hpp"

#include "src/render/scene/Renderer.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/gpu/resources/SkySphere.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/render/gpu/ubo/UniformObject.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include <array>
#include "src/render/scene/CommandBufferState.hpp"

namespace weather { struct DustSettings; }
namespace weather { struct PrecipitationSettings; }
namespace weather { struct LightningRuntime; }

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
    // Optional Phase 9 terrain-aware fog map built from the Open World climate
    // field. Copied into the renderer and uploaded on the next update().
    void setAtmosphereFogMap(const AtmosphereFogMap& map);
    // Attach the dynamic ground-snow block (src/world/weather/SnowSettings); shares the
    // sky UBO, no extra binding.
    void setSnowSettings(weather::SnowSettings* snow);
    // Optional Phase 8 spatial climate shading/SDF overlay (forwarded to
    // SkySphere; disabled by default).
    void setClimateRenderSettings(const ClimateRenderSettings& settings);
    // Attach the procedural ground flying-dust block (src/world/weather/DustSettings);
    // shares the sky UBO, no extra binding.
    void setDustSettings(weather::DustSettings* dust);
    // Accumulated dust wind drift (world metres): host-integrated from the
    // shared wind field so the dust volume drifts with the live wind.
    // Forwarded to the SkySphere UBO.
    void setDustWindDrift(const glm::vec2& drift);
    // Thunderstorm/rain live blocks + surface-water params forwarded to the
    // SkyUniform tail (shared by cloud/lightning/surface shading).
    void setWeatherEffects(const weather::PrecipitationSettings* precip,
                           const weather::LightningRuntime* lightning);
    void setSurfaceWaterParams(const glm::vec4& grid, const glm::vec4& layout,
                               const glm::vec4& visual, const glm::vec4& weather);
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
    // Publish the per-frame derived Moon state (from MyApp/WeatherSystem).
    // Queued until the SkySphere exists, then forwarded live.
    void setMoonRuntime(const weather::MoonRuntime& runtime);

    void cleanup(VulkanApp* app) override;

    // --- Offscreen sky rendering ---
    // Create offscreen render targets (color + depth, 2 frames in flight)
    void createOffscreenTargets(VulkanApp* app);
    void destroyOffscreenTargets(VulkanApp* app);

    // Render the sky to its own offscreen color attachment
    void renderOffscreen(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex,
                         VkDescriptorSet descriptorSet);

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
    Buffer getSkyUniformBufferForFrame(uint32_t frame) const;
    void writeSkyDescriptorSetForFrame(VulkanApp* app,
                                       VkDescriptorSet descriptorSet,
                                       uint32_t frame);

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

    // GPU IFS aurora density texture (set 0 binding 33): RGBA32F 2D array,
    // 256x256, one layer per frame in flight (3). Written in place each frame
    // by the aurora compute resolve pass in VK_IMAGE_LAYOUT_GENERAL and sampled
    // by the sky shaders at that same layout.
    VkImageView getAuroraView() const { return auroraView; }
    VkSampler getAuroraSampler() const { return auroraSampler; }

    // Phase 9 compact atmospheric lookup tables (scene set bindings 49/50):
    // 64x32 RGBA32F transmittance LUT and 32x24x24 RGBA32F sky-view LUT.
    // Always valid after init(); updated in place when AtmosphereSettings
    // scattering/quality change so descriptors never need rewriting.
    VkImageView getAtmosphereTransmittanceView() const { return transmittanceLut_.view; }
    VkSampler getAtmosphereTransmittanceSampler() const { return transmittanceLut_.sampler; }
    VkImageView getAtmosphereSkyView() const { return skyLut_.view; }
    VkSampler getAtmosphereSkySampler() const { return skyLut_.sampler; }
    // Phase 9 terrain-aware fog map (post binding 44): 64x64 RGBA32F climate
    // height/fog-potential/humidity/moisture map; 1x1 zero fallback when no
    // climate field has been attached.
    VkImageView getAtmosphereFogMapView() const { return fogMapTexture_.view; }
    VkSampler getAtmosphereFogMapSampler() const { return fogMapTexture_.sampler; }

    // Record the per-frame IFS aurora density compute pass (accumulate into
    // bins, resolve into the current frame's array layer). No-op when the
    // aurora is disabled or the compute resources are unavailable.
    void recordAuroraCompute(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex);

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

    // GPU IFS aurora density compute pass (set 0 binding 33). Constants must
    // match shaders/computation/weather/AuroraAccumulate.comp and
    // AuroraResolve.comp (width = height = 256, AURORA_LAYERS = 3, 8-byte bins,
    // 4 chaos-game sample chains accumulated into each bin).
    static constexpr uint32_t kAuroraWidth = 256;
    static constexpr uint32_t kAuroraHeight = 256;
    static constexpr uint32_t kAuroraLayers = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    static constexpr uint32_t kAuroraChainsPerBin = 4;
    static constexpr VkDeviceSize kAuroraBinBytes = 8;
    static constexpr VkDeviceSize kAuroraBinsBytes =
        static_cast<VkDeviceSize>(kAuroraWidth) * kAuroraHeight * kAuroraBinBytes;
    // Domain constants matching shaders/includes/weather/AuroraIfs.glsl; keep
    // both copies equal.
    static constexpr float kAuroraExtent = 1.2f;
    static constexpr float kAuroraAzSpan = 2.4f;
    static constexpr float kAuroraElSpan = 0.45f;
    static constexpr float kAuroraElCenter = 0.5f;
    static constexpr uint32_t kAuroraMaxIterations = 48;

    void createAuroraResources(VulkanApp* app);
    void destroyAuroraResources(VulkanApp* app);

    struct AtmosphereLutTexture {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkSampler sampler = VK_NULL_HANDLE;
        bool uploaded = false;
    };
    void createAtmosphereLutResources(VulkanApp* app);
    void destroyAtmosphereLutResources(VulkanApp* app);
    void uploadAtmosphereLutTextures(VulkanApp* app);
    void uploadFogMapTexture(VulkanApp* app);
    uint64_t atmosphereLutSignature(const AtmosphereSettings& settings) const;

    AtmosphereLut atmosphereLut_;
    AtmosphereLutTexture transmittanceLut_;
    AtmosphereLutTexture skyLut_;
    AtmosphereLutTexture fogMapTexture_;
    AtmosphereFogMap fogMap_;
    bool fogMapDirty_ = false;
    uint64_t lutSignature_ = 0;
    bool lutBaked_ = false;

    VkImage auroraImage = VK_NULL_HANDLE;
    VmaAllocation auroraAllocation = VK_NULL_HANDLE;
    VkDeviceMemory auroraMemory = VK_NULL_HANDLE;
    VkImageView auroraView = VK_NULL_HANDLE;
    VkSampler auroraSampler = VK_NULL_HANDLE;
    Buffer auroraBins{};
    VkDescriptorSetLayout auroraDescriptorSetLayout = VK_NULL_HANDLE;
    VkPipelineLayout auroraPipelineLayout = VK_NULL_HANDLE;
    VkDescriptorPool auroraDescriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet auroraDescriptorSet = VK_NULL_HANDLE;
    VkPipeline auroraAccumulatePipeline = VK_NULL_HANDLE;
    VkPipeline auroraResolvePipeline = VK_NULL_HANDLE;
    // Live SkySettings (owned by SceneRenderer), stored by init(app, settings,
    // descriptorSet) so recordAuroraCompute reads the current aurora block.
    SkySettings* skySettings_ = nullptr;
    bool hasPendingMoonRuntime = false;
    weather::MoonRuntime pendingMoonRuntime{};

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
    ClimateRenderSettings pendingClimateRender{};
    weather::DustSettings* pendingDust = nullptr;
    const weather::PrecipitationSettings* pendingPrecipitation = nullptr;
    const weather::LightningRuntime* pendingLightning = nullptr;
    glm::vec4 pendingSurfaceWaterGrid{0.0f};
    glm::vec4 pendingSurfaceWaterLayout{0.0f};
    glm::vec4 pendingSurfaceWaterVisual{0.0f};
    glm::vec4 pendingSurfaceWaterWeather{0.0f};
    float pendingCloudTime = 0.0f;
    glm::vec2 pendingCloudWindDrift{0.0f};
    glm::vec2 pendingDustWindDrift{0.0f};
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
