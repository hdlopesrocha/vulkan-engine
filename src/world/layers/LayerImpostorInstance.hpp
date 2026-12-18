#pragma once

#include <glm/glm.hpp>

// One world placement of a layer impostor atlas (see LayerImpostor.hpp).
//
// The instance keeps the canonical asset dimensions untouched: `scale` is a
// uniform world-space multiplier applied to the atlas' canonical height/width,
// `yaw` rotates the billboard around +Y and `tint` multiplies the sampled
// albedo. The renderer packs these fields into its 48-byte GPU instance
// record (position/height, yaw/cell aspect, tint); the cell aspect comes from
// the atlas' square fit box, not the tight tree bounds.
struct LayerImpostorInstance {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;    // radians around +Y
    float scale = 1.0f;  // uniform world scale of the canonical asset
    // Wind-sway multiplier. Trees keep 1; static monuments/bridges set 0 so
    // the far billboard is rigid.
    float sway = 1.0f;
    glm::vec3 tint{1.0f};
};
