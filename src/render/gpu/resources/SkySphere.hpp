#pragma once

#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/world/climate/ClimateRenderSettings.hpp"
#include "src/world/weather/MoonRuntime.hpp"
#include <array>
#include <vector>
#include <memory>

struct SkySettings;
struct CloudSettings;
struct AtmosphereSettings;
namespace weather { struct SnowSettings; }
namespace weather { struct DustSettings; }
namespace weather { struct PrecipitationSettings; }
namespace weather { struct LightningRuntime; }
class AtmosphereFogMap;

class SkySphere {
public:
    explicit SkySphere();
    ~SkySphere();

    // Initialize sky buffer and bind into provided descriptor sets (binding 6)
    void init(VulkanApp* app, SkySettings& settings,
              VkDescriptorSet descriptorSet);
    // Attach cloud settings + animation clock (clouds share the SkyUBO).
    void setCloudSettings(CloudSettings* clouds) { cloudSettings = clouds; }
    // Attach the atmosphere settings (depth/height fog + scattering). The
    // atmosphere block is appended to the SAME SkyUBO: no new binding.
    void setAtmosphereSettings(AtmosphereSettings* atmosphere) { atmosphereSettings = atmosphere; }
    // Dynamic ground snow block (src/world/weather/SnowSettings). Shares the sky UBO;
    // null disables snow.
    void setSnowSettings(weather::SnowSettings* snow) { snowSettings = snow; }
    // Optional Phase 8 spatial climate shading/SDF overlay (copied POD;
    // disabled by default so existing snow/wetness shading is unchanged).
    void setClimateRenderSettings(const ClimateRenderSettings& settings) {
        climateRenderSettings = settings;
    }
    // Optional Phase 9 terrain-aware fog height/potential map. Pointer is
    // owned by SkyRenderer and stays valid until the next set; null disables
    // the local terrain fog layer without touching global height fog.
    void setAtmosphereFogMap(const AtmosphereFogMap* map) {
        atmosphereFogMap = map;
    }
    // Procedural ground flying-dust block (src/world/weather/DustSettings). Shares the
    // sky UBO; null disables dust.
    void setDustSettings(weather::DustSettings* dust) { dustSettings = dust; }
    // Host-integrated shared-wind drift (world metres) for the dust layer.
    void setDustWindDrift(const glm::vec2& d) { dustWindDrift = d; }
    // Thunderstorm/rain live blocks (pointers owned by WeatherSystem; stable
    // addresses).
    void setWeatherEffects(const weather::PrecipitationSettings* precip,
                           const weather::LightningRuntime* lightning) {
        precipitationSettings = precip;
        lightningRuntime = lightning;
    }
    // Dynamic surface-water grid/visual parameters (owned by the app's
    // SurfaceWaterController; copied per frame into the sky UBO tail).
    void setSurfaceWaterParams(const glm::vec4& grid, const glm::vec4& layout,
                               const glm::vec4& visual, const glm::vec4& weather) {
        surfaceWaterGridUniform = grid;
        surfaceWaterLayoutUniform = layout;
        surfaceWaterVisualUniform = visual;
        surfaceWaterWeatherUniform = weather;
    }
    void setCloudTime(float t) { cloudTime = t; }
    // Accumulated cloud wind displacement (world metres), integrated on the
    // host from the shared wind field; drives the cloud pattern drift.
    void setCloudWindDrift(const glm::vec2& d) { cloudWindDrift = d; }
    void setCloudsEnabled(bool e) { cloudsEnabledOverride = e; hasCloudsOverride = true; }
    // Cloud ray-cast quality (Settings::raycastPixelSize): one cloud ray per
    // NxN screen-pixel block (block center). 1 = per pixel.
    void setRaycastPixelSize(int px) { raycastPixelSize_ = (px < 1) ? 1 : ((px > 8) ? 8 : px); }
    // Whether the real all-sky photo was loaded and bound (binding 29). The
    // authored SkySettings::stars.mapEnabled is ANDed with this, so a missing
    // texture falls back to the procedural star field instead of sampling a
    // 1x1 placeholder.
    void setStarMapAvailable(bool available) { starMapAvailable_ = available; }
    // Whether the real lunar albedo/normal/surface maps were loaded and bound
    // (bindings 30/31/32). False keeps the procedural moon path.
    void setMoonTexturesAvailable(bool available) { moonTexturesAvailable_ = available; }
    // Derived lunar geometry/illusion/Moonlight state for the current frame.
    // MyApp computes it once from the active scene's MoonSettings, sun and
    // atmosphere, then fills both SkyUniform and UniformObject::moonLight.
    void setMoonRuntime(const weather::MoonRuntime& runtime) {
        moonRuntime_ = runtime;
        moonRuntimeValid_ = true;
    }

    // Write sky UBO buffer to an additional descriptor set (for multi-frame setups)
    void writeDescriptorSet(VulkanApp* app, VkDescriptorSet descriptorSet);

    // Update sky UBO contents from SkySettings (call per-frame if UI may change)
    void update(VulkanApp* app);

    // Access the sky uniform buffer for binding to descriptor sets. The sky
    // UBO is triple-buffered per frame slot so offline rendering can have
    // multiple frames in flight without the CPU overwriting the clock /
    // atmosphere / cloud state a previous frame's GPU work is still reading.
    Buffer getBuffer() const { return skyBuffers[activeSkyBuffer_]; }
    Buffer getBufferForFrame(uint32_t frame) const {
        return skyBuffers[frame % skyBuffers.size()];
    }
    void writeDescriptorSetForFrame(VulkanApp* app, VkDescriptorSet descriptorSet,
                                    uint32_t frame);

    // Destroy GPU resources
    void cleanup();

private:
    void fillSkyUniform(struct SkyUniform& out) const;
    std::array<Buffer, 3> skyBuffers{};
    uint32_t activeSkyBuffer_ = 0;
    VkDeviceSize skyBufferSize = 0;
    SkySettings* skySettings = nullptr;
    CloudSettings* cloudSettings = nullptr;
    AtmosphereSettings* atmosphereSettings = nullptr;
    weather::SnowSettings* snowSettings = nullptr;
    ClimateRenderSettings climateRenderSettings{};
    const AtmosphereFogMap* atmosphereFogMap = nullptr;
    weather::DustSettings* dustSettings = nullptr;
    const weather::PrecipitationSettings* precipitationSettings = nullptr;
    const weather::LightningRuntime* lightningRuntime = nullptr;
    glm::vec4 surfaceWaterGridUniform{0.0f};
    glm::vec4 surfaceWaterLayoutUniform{0.0f};
    glm::vec4 surfaceWaterVisualUniform{0.0f};
    glm::vec4 surfaceWaterWeatherUniform{0.0f};
    float cloudTime = 0.0f;
    // Host-integrated cloud drift (world metres) from the shared wind field.
    glm::vec2 cloudWindDrift{0.0f};
    // Host-integrated dust drift (world metres) from the shared wind field.
    glm::vec2 dustWindDrift{0.0f};
    bool cloudsEnabledOverride = true;
    bool hasCloudsOverride = false;
    // Settings::raycastPixelSize mirror (cloud march block size).
    int raycastPixelSize_ = 2;
    // True when the equirectangular star photo is loaded and bound at 29.
    bool starMapAvailable_ = false;
    // True when the real lunar maps are loaded and bound at 30/31/32.
    bool moonTexturesAvailable_ = false;
    // Last derived lunar state (valid after the first MyApp update). The
    // fallback computes geometry/phase with a default sun direction so the
    // initial init() upload still has sane values before the first frame.
    weather::MoonRuntime moonRuntime_{};
    bool moonRuntimeValid_ = false;
    // Note: no stored VulkanApp*; callers must pass VulkanApp* to init/update as needed
};
