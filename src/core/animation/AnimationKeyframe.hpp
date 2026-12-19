#pragma once

#include <glm/glm.hpp>

#include "src/core/animation/AnimationValue.hpp"
#include "src/core/animation/InterpolationMode.hpp"

// One editable keyframe. `interpolation` controls the outgoing segment to the
// next keyframe (Inherit = use the track default). Hermite/Catmull-Rom tangent
// fields and cubic-Bezier handles are optional per-key overrides; when not
// custom the evaluator computes automatic Catmull-Rom slopes / smooth handles.
struct AnimationKeyframe {
    double timeSeconds = 0.0;
    AnimationValue value;
    InterpolationMode interpolation = InterpolationMode::Inherit;

    bool useCustomTangents = false;
    AnimationValue inTangent;
    AnimationValue outTangent;

    // Normalized handle positions (x in time 0..1, y in value delta fraction
    // relative to the segment value difference). Default 1/3 gives a smooth
    // cubic-Bezier segment.
    glm::vec2 bezierIn = glm::vec2(1.0f / 3.0f, 1.0f / 3.0f);
    glm::vec2 bezierOut = glm::vec2(1.0f / 3.0f, 1.0f / 3.0f);

    int id = 0;
};
