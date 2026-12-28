#pragma once

#include <cstddef>
#include <vector>

#include "src/core/math/HeightFunction.hpp"
#include "src/world/linear/LinearFeatureCurve.hpp"
#include "src/world/linear/LinearFeatureProfilePoint.hpp"
#include "src/world/linear/LinearFeatureStyle.hpp"

// Deterministic grade-limited, cut/fill-bounded road vertical profile built
// from the shared terrain HeightFunction. Route evaluation never mutates the
// terrain; only the adapted surface grid applies these elevations.
class LinearFeatureVerticalProfile {
public:
    bool build(const LinearFeatureCurve& curve, const HeightFunction& terrain,
               const LinearFeatureStyle& style);

    bool valid() const { return !points_.empty(); }
    float lengthMeters() const { return length_; }
    float sampleSpacingMeters() const { return spacing_; }
    const std::vector<LinearFeatureProfilePoint>& points() const {
        return points_;
    }

    // Samples all profile layers at arc length s (clamped to the curve).
    bool sample(float s, float& terrainElevation, float& desiredElevation,
                float& adaptedElevation, float& grade,
                float& cutFillMeters) const;
    float adaptedElevationAt(float s) const;
    float gradeAt(float s) const;

    bool constraintsFeasible() const { return constraintsFeasible_; }
    float maxAbsGrade() const { return maxAbsGrade_; }
    float minCutFill() const { return minCutFill_; }
    float maxCutFill() const { return maxCutFill_; }

private:
    std::vector<LinearFeatureProfilePoint> points_;
    float length_ = 0.0f;
    float spacing_ = 1.0f;
    bool constraintsFeasible_ = true;
    float maxAbsGrade_ = 0.0f;
    float minCutFill_ = 0.0f;
    float maxCutFill_ = 0.0f;
};
