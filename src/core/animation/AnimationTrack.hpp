#pragma once

#include <string>
#include <vector>

#include "src/core/animation/AnimationKeyframe.hpp"
#include "src/core/animation/AnimationModifier.hpp"

// A multi-keyframe animation track targeting one registered property id.
// Segment interpolation is chosen per keyframe (Inherit = track default) and
// modifiers are evaluated in order after the base keyframe interpolation.
class AnimationTrack {
public:
    std::string propertyId;
    std::string displayName;
    bool enabled = true;
    InterpolationMode defaultInterpolation = InterpolationMode::Linear;
    std::vector<AnimationKeyframe> keyframes;
    std::vector<AnimationModifier> modifiers;

    // Inserts a keyframe and keeps time order; returns its index. Replaces an
    // existing key at the same timestamp (within epsilon) when replaceEqual.
    int addKeyframe(double timeSeconds, const AnimationValue& value,
                    InterpolationMode interpolation = InterpolationMode::Inherit,
                    bool replaceEqual = true);
    void removeKeyframe(int index);
    void moveKeyframe(int index, double newTimeSeconds);
    void sortKeyframes();
    void setInterpolation(int index, InterpolationMode mode);

    // True when this track has at least one keyframe.
    bool hasValue() const { return !keyframes.empty(); }

    // Evaluates the track (interpolated + modifiers). Returns false and leaves
    // `out` untouched when the track has no keyframes or is disabled.
    bool evaluate(double timeSeconds, AnimationValue& out) const;
    // Evaluates without modifiers (used by camera path display / diagnostics).
    bool evaluateBase(double timeSeconds, AnimationValue& out) const;
};
