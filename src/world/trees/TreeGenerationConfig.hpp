#pragma once

#include <cstdint>

#include "src/world/trees/TreeParameters.hpp"

namespace tree {

// Stable generation-configuration identifier used by model/atlas caches. The
// hash mixes explicit integer/float fields (never raw struct bytes), so padding
// cannot make it unstable.
struct TreeGenerationConfig {
    std::uint64_t hash = 0;

    bool operator==(const TreeGenerationConfig&) const = default;
};

// Explicit schema revisions for the domain-separated geometry/material keys.
// Bump a revision whenever that key's field set changes intentionally.
inline constexpr std::uint32_t kTreeGeometryConfigRevision = 1u;
inline constexpr std::uint32_t kTreeMaterialConfigRevision = 1u;

// Legacy mixed-field hash retained byte-compatible for BiomeTreeCache and
// existing regression tests until the dedicated cache-migration task.
TreeGenerationConfig treeGenerationConfig(const TreeParameters& params);

// Geometry-only dependency key: skeleton, roots, trunk details, foliage
// placement/silhouette, reproductive geometry and meshMinSize. Excludes all
// material identity/appearance, foliage palettes/bump/morphology and light.
TreeGenerationConfig treeGeometryConfig(const TreeParameters& params);

// Material/presentation dependency key: semantic binding, bark/foliage/feature
// material inputs and the five light fields. Excludes pure geometry fields.
TreeGenerationConfig treeMaterialConfig(const TreeParameters& params);

} // namespace tree
