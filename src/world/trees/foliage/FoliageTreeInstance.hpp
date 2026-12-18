#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/math/geometry/Transformation.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"

namespace tree {
class TreeHandler;
}

// One placement of a generated tree. The transform must match the transform
// used to stamp the SDF tree and the baked impostor, so cards, branches and
// the far billboard all line up. `tree` is borrowed and must outlive the
// FoliageSystem::buildAll() call. seed is the per-spot variation seed (0 lets
// FoliageSystem derive one from the build order).
namespace foliage {

struct FoliageTreeInstance {
    const tree::TreeHandler* tree = nullptr;
    Transformation transform{};
    TreeFamily family = TreeFamily::CorkOak;
    int leafTypeOverride = -1; // -1 = family pair, else exact atlas cell
    std::uint32_t seed = 0u;
    glm::vec3 tint{1.0f};
};

} // namespace foliage
