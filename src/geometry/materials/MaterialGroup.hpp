#pragma once

#include <string>
#include <vector>

#include "src/geometry/materials/GroupMixerSettings.hpp"
#include "src/geometry/materials/MaterialVariation.hpp"

// A Material Group is a family of related terrain materials (Grass, Rock,
// Soil, Sand, Mud, Forest Floor, Moss, Gravel, Leaves, Snow, ...). It owns one
// reusable Group Texture Mixer that blends its explicitly authored texture
// variations. The group never selects a texture by itself: the Land Brush
// assigns one member material, and the mixer interpolates between the group's
// variations around that assignment.
struct MaterialGroup {
    std::string name;

    // Up to four variations are uploaded to the GPU (kMaxVariations). More can
    // be authored on the CPU; validation reports the ones that would be
    // dropped, so the designer sees the budget instead of silent truncation.
    std::vector<MaterialVariation> variations;

    // Level 1: noise settings that blend the variations above.
    GroupMixerSettings mixer;

    // How strongly the non-assigned variations participate [0..1]. 0 keeps the
    // assigned material only (legacy look and lowest cost); 1 gives the group
    // mixer full control. The assigned variation is always present.
    float variationInfluence = 1.0f;

    // Independent texture scale multiplier for the group. 1 keeps the per
    // material mapping; other values let a group use a different world-space
    // feature size without touching the octree or the triplanar helpers.
    float textureScale = 1.0f;

    // Stable group id used by vegetation rules and debug views. Assigned by
    // MaterialMixLibrary::addGroup; not serialized.
    uint32_t id = 0;

    // ── Material-driven vegetation compatibility ────────────────────────
    // Aggregate densities per group: x = grass/ground tufts,
    // y = bushes/understory, z = ground-cover plants, w = trees.
    // 0 = no vegetation of that kind on this material family. These are the
    // GPU-side signals used by placement and debug views; the detailed
    // per-type rules (species, curves, colour) live in src/world/vegetation/ and are
    // keyed by the same group id.
    glm::vec4 vegetationDensity = glm::vec4(0.0f);
    // Linear tint applied to spawned vegetation (rgb) and the canopy coverage
    // used to attenuate understory growth (w).
    glm::vec4 vegetationTint = glm::vec4(1.0f, 1.0f, 1.0f, 0.0f);

    static constexpr uint32_t kMaxVariations = 4;
};
