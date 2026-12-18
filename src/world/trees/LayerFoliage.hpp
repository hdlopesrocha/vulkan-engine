#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/trees/foliage/FoliageInstance.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/core/math/geometry/Transformation.hpp"

namespace tree {
class TreeHandler;
}

// CPU-owned instanced leaf-card asset attached to one tree layer.
//
// The tree handler is retained with the layer so the editor can rebuild the
// cards from a new FoliageSettings without restamping the SDF tree. transforms
// are the exact world transforms used by the SDF tree and the impostor bake,
// so cards, branches and billboards line up.
//
// cards is ONE shared local-space card arrangement for this tree model. Every
// transform in `transforms` reuses it; the renderer composes a card with its
// tree's Transformation on the GPU. The vector is built once per model from
// the loader's FoliageSettings snapshot and never per instance. It may be
// empty for a transform-only asset (TestSceneLoader); MyApp then builds a
// template once on the render thread. `settingsHash` covers the template
// settings.
struct LayerFoliage {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::vector<Transformation> transforms;
    foliage::TreeFamily family = foliage::TreeFamily::CorkOak;
    // Per-layer multiplicative card tint (desert plant blooms tint the shared
    // leaf atlas cells); white keeps the authored tree-foliage look.
    glm::vec3 tint{1.0f};
    uint32_t seedBase = 0;
    std::shared_ptr<const std::vector<foliage::FoliageInstance>> cards;
    // foliage::hashSettings() of the loader's builder snapshot. MyApp reuses
    // `instances` only when this matches the current settings and the asset is
    // otherwise current; 0 marks a transform-only asset (TestSceneLoader).
    uint64_t settingsHash = 0;
    uint64_t revision = 0;
};
