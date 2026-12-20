#pragma once

#include <cstdint>
#include <vector>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfContactManifold.hpp"
#include "src/geometry/physics/SdfRigidBody.hpp"

// Deterministic sequential-impulse contact solver with accumulated normal and
// tangent impulses, warm starting, Coulomb static/dynamic friction,
// restitution, angular response and bounded positional correction.
class SdfContactSolver {
public:
    struct Stats {
        uint64_t manifoldCount = 0u;
        uint64_t contactCount = 0u;
        uint64_t iterationsRun = 0u;
        uint64_t wakingEvents = 0u;
    };

    static void solve(std::vector<SdfRigidBody>& bodies,
                      std::vector<SdfContactManifold>& manifolds,
                      const SdfWallDestructionSettings::Physics& settings,
                      float dt, Stats& stats);
};
