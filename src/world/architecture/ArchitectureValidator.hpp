#pragma once

#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/architecture/ArchitectureModel.hpp"

// Geometry-backed validator for ArchitectureModel. `Probe` returns the signed
// distance of the scene's real SDF/octree at a world point (negative inside
// solid, positive in free space). Every logical edge is checked by sampling
// the actual geometry, and only geometry-validated edges enter the journey
// graph. Failures are reported with identifier, issue type, attempted
// connection and reason.
class ArchitectureValidator {
public:
    using Probe = std::function<float(const glm::vec3&)>;

    struct Issue {
        std::string id;
        std::string type;
        std::string attempted;
        std::string reason;
    };

    struct Report {
        std::vector<Issue> issues;
        int checks = 0;
        int validatedEdges = 0;
        int validatedRoutes = 0;
        int signCount = 0;
        int lightingZones = 0;
        int legacyStairExceptions = 0;
        bool passed() const { return issues.empty(); }
    };

    Report validate(const ArchitectureModel& model, const Probe& probe) const;
};
