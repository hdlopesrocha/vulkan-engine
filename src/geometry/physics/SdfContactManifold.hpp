#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/physics/SdfContactPoint.hpp"

// Contact manifold between two rigid bodies (A, B) for one fixed step.
struct SdfContactManifold {
    uint32_t bodyA = 0u;
    uint32_t bodyB = 0u;
    std::vector<SdfContactPoint> points;
    float friction = 0.5f;
    float restitution = 0.15f;
    bool active = false;
};
