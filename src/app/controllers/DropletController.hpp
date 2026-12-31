#pragma once

#include <cstdint>
#include <memory>

#include <glm/glm.hpp>
#include <vulkan/vulkan.h>

class DropletRenderer;
class ParticlePhysicsSim;
class Settings;
class VulkanApp;
class World;

namespace app {

// Owns the GPU droplet simulation/renderer and the per-scene collision region.
// MyApp only decides when a frame needs a dispatch/draw and forwards settings.
class DropletController {
public:
    DropletController();
    ~DropletController();

    DropletController(const DropletController&) = delete;
    DropletController& operator=(const DropletController&) = delete;

    // Builds the SDF collision region and GPU sim for the active world once.
    void ensure(VulkanApp* app, World& world, const Settings& settings);

    // Drops the simulation (scene/tab change). The renderer pipelines are kept.
    void destroy(VulkanApp* app);
    // Full teardown, including the renderer.
    void shutdown(VulkanApp* app);

    // Records the physics dispatch into the solid command buffer and returns
    // the particle count to draw this frame. `simulate=false` only prepares the
    // draw count (deterministic offline renders step the simulation once per
    // output frame through advanceOfflineSimulation()).
    uint32_t dispatch(VulkanApp* app, VkCommandBuffer cmd,
                      const Settings& settings, float frameDelta,
                      float forcedDt, bool resetRequested, bool simulate = true);

    // Deterministic offline render reset: fixed spawn seed and reset timer.
    void resetForDeterministicRender(VulkanApp* app, const Settings& settings);

    // One deterministic simulation step (no draw) for offline pre-roll and
    // skipped frames; records the compute work and waits for completion.
    void advanceOfflineSimulation(VulkanApp* app, VkCommandBuffer cmd,
                                  const Settings& settings, float frameDelta);

    // Draws the ray-marched droplets after the solid pass. No-op when empty.
    void draw(VulkanApp* app, VkCommandBuffer cmd, uint32_t frameIndex,
              VkDescriptorSet mainSet, VkImageView skyView,
              const Settings& settings);

    // Throttled diagnostic readback (VULKAN droplet stats).
    void updateStats(const Settings& settings, float frameDelta);

    bool ready() const;
    // Conservative Phase 5 consumer query: true when the active collision
    // region overlaps an axis-aligned chunk cube. An active droplet consumer
    // cannot be partially invalidated safely, so page-out refuses overlap.
    bool regionIntersectsCube(const glm::vec3& cubeMin, float cubeLength) const {
        if (!ready() || !(cubeLength > 0.0f)) return false;
        const glm::vec3 cubeMax = cubeMin + glm::vec3(cubeLength);
        return cubeMin.x <= regionMax_.x && cubeMax.x >= regionMin_.x &&
               cubeMin.y <= regionMax_.y && cubeMax.y >= regionMin_.y &&
               cubeMin.z <= regionMax_.z && cubeMax.z >= regionMin_.z;
    }
    // Spawn centre computed when the simulation is built (terrain + spawn height).
    glm::vec3 spawnCenter() const { return spawnCenter_; }

private:
    std::shared_ptr<ParticlePhysicsSim> sim_;
    std::unique_ptr<DropletRenderer> renderer_;
    uint32_t drawCount_ = 0;
    float shapeRadius_ = -1.0f;
    float resetSeconds_ = 0.0f;
    double statsClock_ = 0.0;
    glm::vec3 spawnCenter_{0.0f};
    glm::vec3 regionMin_{0.0f};
    glm::vec3 regionMax_{0.0f};
};

} // namespace app
