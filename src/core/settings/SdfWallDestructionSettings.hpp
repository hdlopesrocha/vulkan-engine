#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Serializable configuration for the SDF brick-wall destruction simulation.
// Stored per AnimationSequence so every sequence owns its wall, projectile,
// fracture, physics and visual controls. The default is disabled; only a
// sequence that opts in (preset or UI controls) drives the destruction system.
class SdfWallDestructionSettings {
public:
    struct Wall {
        float width = 4.0f;
        float height = 3.0f;
        float thickness = 0.55f;
        float brickWidth = 0.42f;
        float brickHeight = 0.19f;
        float mortar = 0.015f;
        float mortarRecess = 0.006f;
        float brickDensity = 1850.0f;
        float mortarDensity = 2100.0f;
        float irregularity = 0.18f;
        uint32_t seed = 1337u;
    };

    struct Sphere {
        float radius = 0.16f;
        float density = 11340.0f;
        glm::vec3 startPosition = glm::vec3(0.0f, 1.3f, -5.0f);
        glm::vec3 initialVelocity = glm::vec3(0.0f, 2.7f, 12.0f);
        glm::vec3 initialAngularVelocity = glm::vec3(0.0f);
    };

    struct Fracture {
        int seedCount = 24;
        int resolution = 24;
        uint32_t randomSeed = 4242u;
        float irregularity = 0.35f;
        float materialAwareStrength = 0.65f;
        float affectedWidth = 1.5f;
        float affectedHeight = 1.15f;
        float impactImpulseFraction = 1.0f;
    };

    struct Physics {
        float gravity = 9.81f;
        float simulationFrequency = 120.0f;
        int solverIterations = 8;
        int substeps = 1;
        float restitution = 0.18f;
        float staticFriction = 0.65f;
        float dynamicFriction = 0.45f;
        float contactTolerance = 0.0015f;
        float sleepingLinearThreshold = 0.04f;
        float sleepingAngularThreshold = 0.08f;
        float sleepTime = 0.45f;
        bool continuousCollision = true;
    };

    struct Visual {
        float fragmentDetail = 1.0f;
        float dustIntensity = 0.8f;
        float secondaryDebris = 1.0f;
        float shadowQuality = 1.0f;
        bool dustEnabled = true;
        bool debrisEnabled = true;
        bool shadowsEnabled = true;
    };

    bool enabled = false;
    Wall wall;
    Sphere sphere;
    Fracture fracture;
    Physics physics;
    Visual visual;

    void clamp();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SdfWallDestructionSettings& out,
                         std::string* error = nullptr);

    // Fixed-step helpers. The effective fixed substep is
    // 1 / (simulationFrequency * max(1, substeps)); at 120 Hz / 1 substep an
    // output frame at 30 FPS advances exactly four fixed steps.
    double substepSeconds() const;
    int fixedStepsForDuration(double seconds) const;
};
