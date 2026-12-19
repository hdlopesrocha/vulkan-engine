#pragma once

#include <cstdint>

#include <glm/glm.hpp>

#include "src/core/animation/AnimationModifierBlend.hpp"
#include "src/core/animation/AnimationModifierType.hpp"
#include "src/core/animation/AnimationValue.hpp"

// Composable procedural animation modifier. Every modifier is a pure,
// deterministic function of time, the base value and an explicit seed; no
// global RNG or wall clock is consulted.
struct AnimationModifier {
    AnimationModifierType type = AnimationModifierType::Sine;
    AnimationModifierBlend blend = AnimationModifierBlend::Add;
    bool enabled = true;

    glm::vec4 amplitude = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    glm::vec4 offset = glm::vec4(0.0f);
    float frequency = 1.0f;
    float phase = 0.0f;
    uint32_t seed = 0;
    int octaves = 3;
    float lacunarity = 2.0f;
    float gain = 0.5f;
    float damping = 4.0f;

    // Evaluates the modifier's delta at `timeSeconds` and blends it into the
    // supplied base value. Components beyond the value type are ignored.
    AnimationValue apply(const AnimationValue& base, double timeSeconds) const;
};
