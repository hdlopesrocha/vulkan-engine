#pragma once

#include <glm/glm.hpp>

#include "Layer.hpp"

// One pending octree edit, recorded at the paint/apply funnel and consumed by
// the next raymarch-table build. `min`/`max` bound every node the edit could
// have touched; the table worker rebuilds the layer's whole contiguous BFS
// slice and the vegetation sampler re-places only the buckets that intersect
// the node cubes in this region.
//
// A region starts invalid (full build). `wholeLayer` is the conservative
// fallback used by undo and live terrain expansion, where the funnel has no
// useful bounds; the slice rebuild still works, but every bucket the layer
// covers is re-sampled. Two different dirty layers before one build coalesce
// into an invalid region (the table build then falls back to the full walk).
struct RaymarchDirtyRegion {
    Layer::Id layer = -1;
    glm::vec3 min = glm::vec3(0.0f);
    glm::vec3 max = glm::vec3(0.0f);
    bool valid = false;
    bool wholeLayer = false;
};
