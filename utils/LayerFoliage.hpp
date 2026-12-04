#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "foliage/FoliageInstance.hpp"
#include "foliage/FoliageTreeFamily.hpp"
#include "math/geometry/Transformation.hpp"

namespace tree {
class TreeHandler;
}

// CPU-owned instanced leaf-card asset attached to one tree layer.
//
// The tree handler is retained with the layer so the editor can rebuild the
// cards from a new FoliageSettings without restamping the SDF tree. transforms
// are the exact world transforms used by the SDF tree and the impostor bake,
// so cards, branches and billboards line up.
struct LayerFoliage {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::vector<Transformation> transforms;
    foliage::TreeFamily family = foliage::TreeFamily::CorkOak;
    uint32_t seedBase = 0;
    std::vector<foliage::FoliageInstance> instances;
    uint64_t revision = 0;
};
