#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/ecosystem/EcosystemSpeciesSample.hpp"
#include "src/world/ecology/EcologicalRenderTree.hpp"

// Immutable renderer-facing snapshot of persistent ecological state. The
// renderer/placement consumers read this snapshot and never own or mutate the
// ecological simulation. Derived arrays are indexed by the world-space
// ecological grid; tree instances are compact representatives of living and
// persistent dead trees mapped onto the existing three-family age-stage layers.
class EcologicalRenderSnapshot {
public:
    EcologicalRenderSnapshot() = default;

    bool valid() const { return valid_; }
    bool empty() const { return renderTrees_.empty(); }
    std::uint64_t revision() const { return revision_; }
    std::uint32_t seed() const { return seed_; }
    double worldTimeYears() const { return worldTimeYears_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }

    bool hasData() const { return valid_; }
    bool sampleTreeFamily(float x, float z, int treeFamily,
                          EcosystemSpeciesSample& out) const;
    bool sampleGroundCover(float x, float z,
                           EcosystemSpeciesSample& out) const;

    const std::vector<EcologicalRenderTree>& renderTrees() const {
        return renderTrees_;
    }
    const std::vector<std::uint32_t>& groundSpeciesMask() const {
        return groundSpeciesMask_;
    }
    std::size_t memoryBytes() const;

private:
    friend class EcologicalWorld;

    bool cellCoords(float x, float z, int& col, int& row, float& tx,
                    float& tz) const;
    float bilinear(const std::vector<float>& values, int col, int row,
                   float tx, float tz) const;

    bool valid_ = false;
    std::uint64_t revision_ = 0u;
    std::uint32_t seed_ = 0u;
    double worldTimeYears_ = 0.0;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;

    // Per-cell ground cover and dominant species for grass/SDF placement.
    std::vector<float> groundCoverDensity_;
    std::vector<float> understoryLight_;
    std::vector<glm::vec3> groundTint_;
    std::vector<std::uint8_t> groundSpecies_;
    // Per-cell, per-tree-family (0..2) local tree density and structural
    // descriptors used by the existing density/placement fallback.
    std::vector<float> treeDensity_;      // family-major [family * cells + cell]
    std::vector<float> treeHeight_;       // family-major
    std::vector<float> treeHealth_;       // family-major
    std::vector<std::uint32_t> groundSpeciesMask_;
    std::vector<EcologicalRenderTree> renderTrees_;
};
