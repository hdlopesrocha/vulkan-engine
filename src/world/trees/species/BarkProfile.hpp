#pragma once

#include <glm/glm.hpp>

#include "src/world/trees/species/BarkType.hpp"

namespace tree {

// Species bark description stored in the immutable profile and copied into
// TreeParameters. Values are normalized authoring controls consumed by the
// generator/export metadata, not a separate texture generator.
struct BarkProfile {
    BarkType type = BarkType::Fissured;
    glm::vec3 primaryColor{0.33f, 0.27f, 0.20f};
    glm::vec3 secondaryColor{0.20f, 0.16f, 0.12f};
    float roughness = 0.65f;        // 0..1
    float fissureDepth = 0.45f;     // 0..1
    float fissureFrequency = 4.0f;  // ridges per normalized metre
    float plateScale = 1.0f;        // relative plate/lenticel scale
    float corkThickness = 0.0f;     // 0..1 thick cork layer
    float peeling = 0.0f;           // 0..1 exfoliating patch amount
    float twist = 0.0f;             // 0..1 spiral/twisted folds
    float knotTendency = 0.1f;      // 0..1 burl/knot likelihood
    int materialBase = 30;          // existing procedural bark catalogue base

    bool operator==(const BarkProfile&) const = default;
};

} // namespace tree
