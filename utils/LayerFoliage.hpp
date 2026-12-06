#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "models/tree/foliage/FoliageInstance.hpp"
#include "models/tree/foliage/FoliageTreeFamily.hpp"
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
//
// instances is the flat card vector the stamp workers build from exactly these
// transforms and the loader's FoliageSettings snapshot. An enabled
// FoliageSettings::cardLod can make it smaller than
// transforms.size() * clusters * cardsPerCluster (whole ranks are omitted at
// build time); the layer order and the surviving cards' data are unchanged.
// When the asset is current and the editor settings are clean MyApp publishes
// it verbatim instead of walking the trees again on the render thread; a layer
// that only carries transforms (TestSceneLoader) is rebuilt from tree as a
// fallback.
struct LayerFoliage {
    std::shared_ptr<const tree::TreeHandler> tree;
    std::vector<Transformation> transforms;
    foliage::TreeFamily family = foliage::TreeFamily::CorkOak;
    uint32_t seedBase = 0;
    std::vector<foliage::FoliageInstance> instances;
    // foliage::hashSettings() of the loader's builder snapshot. MyApp reuses
    // `instances` only when this matches the current settings and the asset is
    // otherwise current; 0 marks a transform-only asset (TestSceneLoader).
    uint64_t settingsHash = 0;
    uint64_t revision = 0;
};
