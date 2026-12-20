#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"

// Analytic procedural running-bond brick wall SDF shared by the CPU physics,
// fracture integrator, tests and the GLSL twin
// (shaders/includes/physics/SdfBrickWall.glsl). Wall-local coordinates are
// centred on the wall box: x in [-width/2, width/2], y in [-height/2,
// height/2], z in [-thickness/2, thickness/2].
class SdfBrickWallSdf {
public:
    enum class Material : uint32_t { None = 0, Brick = 1, Mortar = 2 };

    struct Sample {
        float distance = 1.0f;
        Material material = Material::None;
        float brickVariation = 0.0f; // 0..1 deterministic per-brick variation
        uint32_t brickRow = 0;
        uint32_t brickCol = 0;
    };

    explicit SdfBrickWallSdf(
        const SdfWallDestructionSettings::Wall& settings = {});

    const SdfWallDestructionSettings::Wall& settings() const { return settings_; }

    float distance(const glm::vec3& p) const;
    Sample sample(const glm::vec3& p) const;
    glm::vec3 gradient(const glm::vec3& p, float eps = 0.0015f) const;

    glm::vec3 halfExtents() const;

    static uint32_t hashCell(int col, int row, uint32_t seed);
    static float unitHash(uint32_t h);

private:
    float brickDistance(const glm::vec3& p, float* variation,
                        uint32_t* outRow, uint32_t* outCol) const;

    SdfWallDestructionSettings::Wall settings_{};
};
