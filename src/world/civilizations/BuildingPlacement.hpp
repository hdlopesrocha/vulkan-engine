#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/civilizations/BuildingPlacementTransform.hpp"
#include "src/world/civilizations/BuildingWorldBounds.hpp"

class ModelDocument;
struct ArchitecturalPlan;
struct BuildingGenerationResult;

// One deterministic building placement into the existing octree world. The
// model document owns the generated `.vkmodel` geometry; the placement adds
// stable site identity, world translation + Y yaw, deterministic placement
// seed, provenance and the target root/layer supplied by the owning world
// system. No Vulkan ownership, raw owning pointers or global mutable state are
// involved.
struct BuildingPlacement {
    std::string siteId;
    std::string typologyId;
    std::shared_ptr<const ModelDocument> modelDocument;
    BuildingPlacementTransform transform;
    // Placement-specific deterministic seed (may be derived with
    // BuildingSeedSubstream from sourceSeed and siteId).
    uint64_t seed = 0;
    // Provenance of the source building programme request/result.
    uint64_t sourceSeed = 0;
    std::string sourceProgramId;
    std::string sourceGeneratorId;
    std::string styleId;
    std::string regionId;
    std::string periodId;
    std::vector<std::string> provenance;
    std::string targetRootId;
    std::string targetLayerId;

    // Validates identity, document validity and the supported transform.
    bool validate(std::string* error = nullptr) const;

    // Local model root AABB (`bounds.rootOffset` .. `rootOffset + rootLength`
    // on every axis) in double precision.
    bool localRootBounds(glm::dvec3& outMin, glm::dvec3& outMax,
                         std::string* error = nullptr) const;

    // Transforms all 8 corners of the local model root cube by the supported
    // placement transform and returns the enclosing world-space AABB.
    bool computeWorldBounds(BuildingWorldBounds& out,
                            std::string* error = nullptr) const;

    // Converts an ArchitecturalPlan to the existing `.vkmodel` ModelDocument
    // representation (no second geometry generator/evaluator).
    static bool modelDocumentFromPlan(
        const ArchitecturalPlan& plan,
        std::shared_ptr<const ModelDocument>& out,
        std::string* error = nullptr);

    // Consumes a successful A1 BuildingGenerationResult through
    // plan -> .vkmodel/ModelDocument -> placement. Unsupported/failed results
    // and agricultural landscape programmes are rejected (landscapes are not
    // standalone building placements).
    static bool fromGenerationResult(
        const BuildingGenerationResult& result, const std::string& siteId,
        const BuildingPlacementTransform& transform, BuildingPlacement& out,
        std::string* error = nullptr);
};
