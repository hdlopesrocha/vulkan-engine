#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Serializable configuration for the individual-brick masonry destruction
// simulation. Every brick is a separate rigid body bonded by simplified mortar
// links and structural support; no Voronoi fracture or arbitrary subdivision
// is used. Stored per AnimationSequence so the Real Brick Wall Destruction
// film is independently authored, editable and deterministic.
class SdfMasonryWallDestructionSettings {
public:
    struct Wall {
        // Running-bond stretcher bond: standard clay brick modules with 10 mm
        // mortar joints. The layout derives rows/columns from these values.
        float width = 2.475f;
        float height = 2.015f;
        float thickness = 0.1025f;
        float brickLength = 0.215f;
        float brickHeight = 0.065f;
        float brickDepth = 0.1025f;
        float mortar = 0.01f;
        float mortarRecess = 0.006f;
        float brickDensity = 1900.0f;
        float mortarDensity = 2000.0f;
        float irregularity = 0.25f;
        uint32_t seed = 7331u;
    };

    struct Sphere {
        float radius = 0.5f;
        float density = 7800.0f;
        glm::vec3 startPosition = glm::vec3(0.0f, 0.5f, 16.5f);
        glm::vec3 initialVelocity = glm::vec3(0.0f, 0.0f, -8.0f);
        glm::vec3 initialAngularVelocity = glm::vec3(-16.0f, 0.0f, 0.0f);
    };

    struct Structure {
        // Simplified mortar/support model. Bonds break locally around the
        // impact and propagate a crack front; bricks detach only after losing
        // support or exceeding their accumulated load/delay.
        float mortarStrength = 1.0f;
        float directImpactRadius = 0.56f;
        float damageRadius = 1.75f;
        float crackSpeed = 0.58f;
        float supportDelay = 0.55f;
        float neighborLoad = 0.50f;
        float bondFailureLoad = 0.95f;
        float impactImpulse = 1.0f;
        uint32_t randomSeed = 9241u;
    };

    struct Physics {
        float gravity = 9.81f;
        float simulationFrequency = 30.0f;
        int solverIterations = 10;
        int substeps = 4;
        float restitution = 0.12f;
        float staticFriction = 0.70f;
        float dynamicFriction = 0.50f;
        float contactTolerance = 0.0015f;
        float sleepingLinearThreshold = 0.045f;
        float sleepingAngularThreshold = 0.10f;
        float sleepTime = 0.55f;
        bool continuousCollision = true;
    };

    struct Visual {
        float dustIntensity = 1.0f;
        float secondaryDebris = 1.0f;
        bool dustEnabled = true;
        bool debrisEnabled = true;
        bool shadowsEnabled = true;
    };

    bool enabled = false;
    Wall wall;
    Sphere sphere;
    Structure structure;
    Physics physics;
    Visual visual;

    void clamp();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node,
                         SdfMasonryWallDestructionSettings& out,
                         std::string* error = nullptr);

    // Effective fixed substep: 1 / (simulationFrequency * substeps). The
    // default 30 Hz * 4 substeps yields 120 Hz physics and four fixed steps
    // per 30 FPS output frame.
    double substepSeconds() const;
    int fixedStepsForDuration(double seconds) const;
};
