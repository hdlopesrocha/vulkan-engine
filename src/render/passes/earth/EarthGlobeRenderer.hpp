#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vulkan/vulkan.h>

#include "src/render/gpu/core/TrackedHandle.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/Buffer.hpp"
#include "src/world/planetary/EarthAtmosphereFrame.hpp"

class VulkanApp;

// Persistent Level-A global Earth representation renderer. One full-screen
// analytic radial-graph ray march over a compact deterministic equirectangular
// RGBA32F map (elevation, surface class, water depth, moisture) generated from
// the exact EarthTerrainSdf field. It renders the complete spherical planet
// with zero octree terrain chunks, integrates into the existing solid
// color+depth scope with real depth, and lets local refined octree terrain
// overwrite only where its own depth is closer. No separate terrain/water
// engine or triangle mesh is involved.
class EarthGlobeRenderer {
public:
    static constexpr uint32_t FRAMES = VulkanApp::MAX_FRAMES_IN_FLIGHT;

    struct FrameParams {
        const std::vector<glm::vec4>* mapPixels = nullptr;
        int mapWidth = 0;
        int mapHeight = 0;
        uint64_t dataRevision = 0;
        glm::vec3 planetCentreLocal{0.0f};
        float referenceRadiusMeters = 6371000.0f;
        float maxReliefMeters = 9000.0f;
        float seaLevelMeters = 0.0f;
        glm::quat planetFixedToLocal{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 sunDirectionTowardSun{0.0f, 1.0f, 0.0f};
        glm::vec3 sunColor{1.0f, 1.0f, 1.0f};
        float sunIntensity = 1.0f;
        float ambientStrength = 0.08f;
        glm::mat4 viewProjection{1.0f};
        glm::mat4 invViewProjection{1.0f};
        glm::vec3 cameraPosition{0.0f};
        glm::vec3 cameraForward{0.0f, 0.0f, -1.0f};
        glm::vec3 cameraRight{1.0f, 0.0f, 0.0f};
        glm::vec3 cameraUp{0.0f, 1.0f, 0.0f};
        float tanHalfFovY = 0.577350f;
        float tanHalfFovX = 1.0264f;
        std::array<glm::vec4, 8> refinedTerrainRegions{};
        int refinedRegionCount = 0;
        float timeSeconds = 0.0f;
        uint32_t width = 1;
        uint32_t height = 1;

        // Spherical atmosphere + volumetric cloud frame (built from the live
        // WeatherSystem AtmosphereSettings/CloudSettings and overrides).
        EarthAtmosphereFrame atmosphere{};
        // Exact double-precision camera position relative to the planet
        // centre in planet-fixed axes. When hasCameraPlanetFixedDouble is
        // false the renderer derives it in double from cameraPosition and
        // planetCentreLocal/orientation.
        bool hasCameraPlanetFixedDouble = false;
        glm::dvec3 cameraPlanetFixedDouble{0.0};
        // Moon direction in scene-local/inertial frame for the space
        // background; lighting uses the same sun direction as Earth.
        glm::vec3 moonDirectionLocal{0.0f, 0.0f, 1.0f};
        float moonAngularRadiusRad = 0.0f;
        glm::vec3 moonTint{1.0f};
        float moonBrightness = 0.0f;
    };

    EarthGlobeRenderer();
    ~EarthGlobeRenderer();

    void init(VulkanApp* app);
    void cleanup(VulkanApp* app);
    bool ready() const { return ready_; }

    // Main thread, before the async solid task: uploads the compact global map
    // only when its revision/dimensions change and writes this frame's UBO.
    void prepareFrame(VulkanApp* app, uint32_t frameIndex,
                      const FrameParams& params);

    // Records the full-screen global globe pass inside the already-open solid
    // color+depth rendering scope (after local octree shading). Depth test LESS
    // plus depth write keeps local closer terrain and renders complete global
    // Earth everywhere local chunks are absent.
    void draw(VkCommandBuffer cmd, uint32_t frameIndex, uint32_t width,
              uint32_t height);

    std::uint64_t gpuMapBytes() const { return gpuMapBytes_; }
    int uploadCount() const { return uploadCount_; }

private:
    struct Slot {
        Buffer ubo;
        VkDescriptorSet set = VK_NULL_HANDLE;
    };

    struct MapTexture {
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        VmaAllocation allocation = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        int width = 0;
        int height = 0;
        uint64_t revision = 0;
        bool valid = false;
    };

    void createDescriptors(VulkanApp* app);
    void createPipelines(VulkanApp* app);
    void writeSet(VulkanApp* app, uint32_t slotIndex);
    void uploadMap(VulkanApp* app, const std::vector<glm::vec4>& pixels,
                   int width, int height, uint64_t revision);
    void destroyMap(VulkanApp* app);

    VulkanApp* app_ = nullptr;
    bool initialized_ = false;
    bool ready_ = false;

    VkDescriptorSetLayout setLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;

    MapTexture map_{};
    std::array<Slot, FRAMES> slots_{};
    std::uint64_t gpuMapBytes_ = 0;
    int uploadCount_ = 0;
    bool loggedFirstDraw_ = false;
    bool loggedAtmosphere_ = false;
};
