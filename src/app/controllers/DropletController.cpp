#include "src/app/controllers/DropletController.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>

#include "src/render/passes/wind/ParticlePhysicsSim.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/passes/water/DropletRenderer.hpp"
#include "src/render/scene/world/World.hpp"

namespace app {

DropletController::DropletController() = default;
DropletController::~DropletController() = default;

bool DropletController::ready() const {
    return sim_ && sim_->ready();
}

void DropletController::ensure(VulkanApp* app, World& world,
                               const Settings& settings) {
    if (app == nullptr) return;
    if (!renderer_) renderer_ = std::make_unique<DropletRenderer>();
    if (!renderer_->ready()) renderer_->init(app);
    if (!sim_) sim_ = std::make_shared<ParticlePhysicsSim>();
    if (sim_->ready()) return;

    // Region: a vertical column around the spawn XZ wide enough for the spawn
    // ball plus its spread, spanning the whole octree height so the terrain
    // surface is inside the table at every spawn position. Droplets that leave
    // the region are retired by the finalize pass, so it never has to cover
    // the whole map.
    const float lateral = std::max(16.0f, settings.dropletSpawnRadius) * 2.5f;
    Layer* dropletLayer = world.scene().findLayer(LAYER_OPAQUE);
    if (!dropletLayer) {
        std::cerr << "[MyApp] droplet simulation disabled: no opaque layer\n";
        return;
    }
    const glm::vec3 rootMin = world.scene().lodRootMin(*dropletLayer);
    const glm::vec3 rootMax =
        rootMin + glm::vec3(world.scene().lodRootSize(*dropletLayer));
    regionMin_ = glm::vec3(-lateral, rootMin.y, -lateral);
    regionMax_ = glm::vec3(lateral, rootMax.y, lateral);

    std::vector<OctreeGpuNode> nodes;
    if (!world.scene().buildSdfRegionTable(*dropletLayer, regionMin_, regionMax_,
                                           nodes, ParticlePhysicsSim::kMaxRegionNodes) ||
        nodes.empty()) {
        std::cerr << "[MyApp] droplet simulation disabled: no SDF region table for layer 0\n";
        return;
    }
    sim_->init(app);
    sim_->uploadRegion(nodes);
    sim_->setParticleShape(settings.dropletRadius, 1.0f);
    const float terrainY = sim_->terrainHeightAt(0.0f, 0.0f);
    spawnCenter_ = glm::vec3(
        0.0f, terrainY + std::max(5.0f, settings.dropletSpawnHeight), 0.0f);
    sim_->requestReset();
    shapeRadius_ = settings.dropletRadius;
    resetSeconds_ = 0.0f;
    std::cout << "[Droplets] simulation ready: " << nodes.size()
              << " SDF nodes, " << settings.dropletCount << " particles, terrain Y="
              << terrainY << ", spawn centre Y=" << spawnCenter_.y << "\n";
}

void DropletController::destroy(VulkanApp* app) {
    if (sim_) {
        sim_->destroy(app);
        sim_.reset();
    }
    drawCount_ = 0;
    resetSeconds_ = 0.0f;
}

void DropletController::shutdown(VulkanApp* app) {
    destroy(app);
    if (renderer_) {
        renderer_->destroy(app);
        renderer_.reset();
    }
}

void DropletController::resetForDeterministicRender(VulkanApp* app,
                                                    const Settings& settings) {
    (void)app;
    resetSeconds_ = 0.0f;
    if (!sim_ || !sim_->ready()) return;
    sim_->setParticleShape(settings.dropletRadius, 1.0f);
    shapeRadius_ = settings.dropletRadius;
    sim_->resetDeterministic(1u);
}

void DropletController::advanceOfflineSimulation(VulkanApp* app, VkCommandBuffer cmd,
                                                 const Settings& settings,
                                                 float frameDelta) {
    (void)app;
    if (!settings.dropletsEnabled || !sim_ || !sim_->ready()) return;
    if (settings.dropletResetSeconds > 0.0f) {
        resetSeconds_ += std::max(frameDelta, 0.0f);
        if (resetSeconds_ >= settings.dropletResetSeconds) {
            sim_->requestReset();
            resetSeconds_ = 0.0f;
        }
    }
    if (shapeRadius_ != settings.dropletRadius) {
        sim_->setParticleShape(settings.dropletRadius, 1.0f);
        shapeRadius_ = settings.dropletRadius;
    }
    ParticlePhysicsSim::Config config;
    config.particleCount = static_cast<uint32_t>(std::clamp(
        settings.dropletCount, 1,
        static_cast<int>(ParticlePhysicsSim::kMaxParticles)));
    config.spawnRadius = settings.dropletSpawnRadius;
    config.spawnCenter = spawnCenter_;
    config.gravity = settings.dropletGravity;
    config.restitution = settings.dropletRestitution;
    config.friction = settings.dropletFriction;
    config.damping = settings.dropletDamping;
    config.waterLevel = 0.0f;
    config.particleRadius = settings.dropletRadius;
    config.solverIterations = settings.dropletSolverIterations;
    config.substeps = settings.dropletSubsteps;
    config.regionMin = regionMin_;
    config.regionMax = regionMax_;
    const float frameDt = std::clamp(frameDelta, 0.0f, 0.1f);
    const float substep = frameDt / static_cast<float>(std::max(1, config.substeps));
    sim_->dispatch(cmd, substep, config);
}

uint32_t DropletController::dispatch(VulkanApp* app, VkCommandBuffer cmd,
                                     const Settings& settings, float frameDelta,
                                     float forcedDt, bool resetRequested, bool simulate) {
    (void)app;
    drawCount_ = 0;
    if (!settings.dropletsEnabled || !sim_ || !sim_->ready()) return 0;

    if (!simulate) {
        const uint32_t count = static_cast<uint32_t>(std::clamp(
            settings.dropletCount, 1,
            static_cast<int>(ParticlePhysicsSim::kMaxParticles)));
        drawCount_ = count;
        return drawCount_;
    }

    if (settings.dropletResetSeconds > 0.0f) {
        resetSeconds_ += std::max(frameDelta, 0.0f);
        if (resetSeconds_ >= settings.dropletResetSeconds) {
            sim_->requestReset();
            resetSeconds_ = 0.0f;
        }
    }
    if (resetRequested) {
        sim_->requestReset();
        resetSeconds_ = 0.0f;
    }
    if (shapeRadius_ != settings.dropletRadius) {
        sim_->setParticleShape(settings.dropletRadius, 1.0f);
        shapeRadius_ = settings.dropletRadius;
    }

    ParticlePhysicsSim::Config config;
    config.particleCount = static_cast<uint32_t>(std::clamp(
        settings.dropletCount, 1,
        static_cast<int>(ParticlePhysicsSim::kMaxParticles)));
    config.spawnRadius = settings.dropletSpawnRadius;
    config.spawnCenter = spawnCenter_;
    config.gravity = settings.dropletGravity;
    config.restitution = settings.dropletRestitution;
    config.friction = settings.dropletFriction;
    config.damping = settings.dropletDamping;
    config.waterLevel = 0.0f; // HeightmapIslandTerrain sea-level clip top
    config.particleRadius = settings.dropletRadius;
    config.solverIterations = settings.dropletSolverIterations;
    config.substeps = settings.dropletSubsteps;
    config.regionMin = regionMin_;
    config.regionMax = regionMax_;

    // Fixed substep: the frame delta is split into `substeps` equal slices,
    // clamped so a hitch can never tunnel a droplet through the SDF in one
    // step.
    const float frameDt = (forcedDt > 0.0f)
        ? forcedDt
        : std::clamp(frameDelta, 0.0f, 0.1f);
    const float substep =
        frameDt / static_cast<float>(std::max(1, config.substeps));
    sim_->dispatch(cmd, substep, config);
    drawCount_ = config.particleCount;
    return drawCount_;
}

void DropletController::draw(VulkanApp* app, VkCommandBuffer cmd,
                             uint32_t frameIndex, VkDescriptorSet mainSet,
                             VkImageView skyView, const Settings& settings) {
    if (!settings.dropletsEnabled || !renderer_ || !sim_ || !sim_->ready() ||
        drawCount_ == 0u) {
        return;
    }
    renderer_->draw(cmd, frameIndex, mainSet, sim_->stateBuffer(), drawCount_,
                    1.0f, settings.dropletIor, 0.0f, skyView);
    (void)app;
}

void DropletController::updateStats(const Settings& settings, float frameDelta) {
    if (!settings.dropletsEnabled || !settings.dropletStats || !sim_ ||
        !sim_->ready()) {
        return;
    }
    statsClock_ += std::max(frameDelta, 0.0f);
    if (statsClock_ < 1.0) return;
    statsClock_ = 0.0;

    const ParticlePhysicsSim::Stats stats = sim_->readStats();
    const ParticlePhysicsSim::Probe probe = sim_->probeParticles();
    std::cout << "[droplets] pairContacts=" << stats.pairContacts
              << " terrain+escaped=" << stats.terrainAndEscaped
              << " gridOverflow=" << stats.gridOverflow
              << " maxContactsPerParticle=" << stats.maxContactsPerParticle
              << " | active=" << probe.activeCount
              << " y[min=" << probe.minY << " mean=" << probe.meanY
              << " max=" << probe.maxY << "]";
    if (probe.probed > 0u) {
        const glm::vec4& p0 = probe.positions[0];
        const glm::vec4& v0 = probe.velocities[0];
        std::cout << " | p0=(" << p0.x << "," << p0.y << "," << p0.z << ")"
                  << " r=" << p0.w << " |v0|=" << v0.w;
    }
    std::cout << std::endl;
}

} // namespace app
