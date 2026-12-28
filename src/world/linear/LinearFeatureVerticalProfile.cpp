#include "src/world/linear/LinearFeatureVerticalProfile.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

std::size_t clampIndex(int index, std::size_t count) {
    if (count == 0) return 0;
    return static_cast<std::size_t>(
        std::clamp(index, 0, static_cast<int>(count) - 1));
}

} // namespace

bool LinearFeatureVerticalProfile::build(
    const LinearFeatureCurve& curve, const HeightFunction& terrain,
    const LinearFeatureStyle& rawStyle) {
    points_.clear();
    length_ = 0.0f;
    spacing_ = 1.0f;
    constraintsFeasible_ = true;
    maxAbsGrade_ = 0.0f;
    minCutFill_ = 0.0f;
    maxCutFill_ = 0.0f;
    if (!curve.valid()) return false;
    LinearFeatureStyle style = rawStyle;
    style.sanitize();
    length_ = curve.lengthMeters();
    if (!(length_ > 1.0e-4f)) return false;

    const int requestedSamples = static_cast<int>(
        std::ceil(length_ / std::max(style.profileStepMeters, 0.5f))) + 1;
    const std::size_t count = static_cast<std::size_t>(
        std::clamp(requestedSamples, 4, 16384));
    spacing_ = length_ / static_cast<float>(count - 1);
    points_.resize(count);

    std::vector<float> original(count, 0.0f);
    std::vector<float> desired(count, 0.0f);
    std::vector<float> adapted(count, 0.0f);
    std::vector<bool> anchored(count, false);
    std::vector<float> anchors(count, 0.0f);
    const std::vector<float>& controlDistances =
        curve.controlPointDistances();
    const auto& controls = curve.controlPoints();
    for (std::size_t i = 0; i < controls.size() &&
                            i < controlDistances.size();
         ++i) {
        if (!controls[i].hasElevationConstraint) continue;
        const int index = static_cast<int>(
            std::lround(controlDistances[i] / spacing_));
        const std::size_t clamped = clampIndex(index, count);
        anchored[clamped] = true;
        anchors[clamped] = controls[i].elevation;
    }

    for (std::size_t i = 0; i < count; ++i) {
        const float s = static_cast<float>(i) * spacing_;
        LinearFeatureFrame frame;
        if (!curve.sampleAtDistance(s, frame)) return false;
        float h = terrain.getHeightAt(frame.position.x, frame.position.y);
        if (!std::isfinite(h)) h = 0.0f;
        original[i] = h;
        desired[i] = anchored[i] ? anchors[i] : h;
        points_[i].distance = s;
        points_[i].terrainElevation = h;
    }

    // Smoothed target profile preserves explicit elevation anchors.
    for (int pass = 0; pass < style.profileSmoothPasses; ++pass) {
        std::vector<float> next = desired;
        for (std::size_t i = 1; i + 1 < count; ++i) {
            if (anchored[i]) continue;
            next[i] = 0.25f * desired[i - 1] + 0.5f * desired[i] +
                      0.25f * desired[i + 1];
        }
        desired.swap(next);
    }
    for (std::size_t i = 0; i < count; ++i) {
        if (anchored[i]) desired[i] = anchors[i];
    }
    adapted = desired;

    // Projection onto the feasible envelope: grade bounds and cut/fill bounds.
    // The iteration converges quickly for feasible routes and terminates
    // deterministically with constraintsFeasible=false on impossible anchors.
    const float gradeLimit = style.maxGrade;
    const float maxStep = gradeLimit * spacing_;
    for (int iteration = 0; iteration < 512; ++iteration) {
        float maxChange = 0.0f;
        for (std::size_t i = 1; i < count; ++i) {
            const float next = std::clamp(
                adapted[i], adapted[i - 1] - maxStep,
                adapted[i - 1] + maxStep);
            maxChange = std::max(maxChange, std::fabs(next - adapted[i]));
            adapted[i] = next;
        }
        for (std::size_t i = count - 1; i-- > 0;) {
            const float next = std::clamp(
                adapted[i], adapted[i + 1] - maxStep,
                adapted[i + 1] + maxStep);
            maxChange = std::max(maxChange, std::fabs(next - adapted[i]));
            adapted[i] = next;
        }
        for (std::size_t i = 0; i < count; ++i) {
            const float lo = original[i] - style.maxCutDepth;
            const float hi = original[i] + style.maxFillHeight;
            const float next = std::clamp(adapted[i], lo, hi);
            maxChange = std::max(maxChange, std::fabs(next - adapted[i]));
            adapted[i] = next;
        }
        if (maxChange < 1.0e-5f) break;
    }

    maxAbsGrade_ = 0.0f;
    minCutFill_ = std::numeric_limits<float>::max();
    maxCutFill_ = std::numeric_limits<float>::lowest();
    for (std::size_t i = 0; i < count; ++i) {
        points_[i].desiredElevation = desired[i];
        points_[i].adaptedElevation = adapted[i];
        points_[i].cutFillMeters = adapted[i] - original[i];
        float grade = 0.0f;
        if (i > 0 && i + 1 < count) {
            grade = (adapted[i + 1] - adapted[i - 1]) / (2.0f * spacing_);
        } else if (i + 1 < count) {
            grade = (adapted[i + 1] - adapted[i]) / spacing_;
        } else if (i > 0) {
            grade = (adapted[i] - adapted[i - 1]) / spacing_;
        }
        points_[i].grade = grade;
        maxAbsGrade_ = std::max(maxAbsGrade_, std::fabs(grade));
        minCutFill_ = std::min(minCutFill_, points_[i].cutFillMeters);
        maxCutFill_ = std::max(maxCutFill_, points_[i].cutFillMeters);
    }
    if (count == 0) minCutFill_ = maxCutFill_ = 0.0f;
    if (count == 1) {
        minCutFill_ = maxCutFill_ = points_[0].cutFillMeters;
    }
    constraintsFeasible_ =
        maxAbsGrade_ <= gradeLimit + 2.0e-3f &&
        minCutFill_ >= -style.maxCutDepth - 1.0e-3f &&
        maxCutFill_ <= style.maxFillHeight + 1.0e-3f;
    for (std::size_t i = 0; i < count; ++i) {
        // Keep anchor metadata out of the public POD; the desired layer already
        // preserves the authored constraint target.
        (void)anchored[i];
    }
    return true;
}

bool LinearFeatureVerticalProfile::sample(
    float s, float& terrainElevation, float& desiredElevation,
    float& adaptedElevation, float& grade, float& cutFillMeters) const {
    terrainElevation = desiredElevation = adaptedElevation = 0.0f;
    grade = cutFillMeters = 0.0f;
    if (!valid() || !std::isfinite(s)) return false;
    const float clamped = std::clamp(s, 0.0f, length_);
    const float position = clamped / std::max(spacing_, 1.0e-6f);
    const std::size_t i0 = clampIndex(
        static_cast<int>(std::floor(position)), points_.size());
    const std::size_t i1 = std::min(i0 + 1, points_.size() - 1);
    const float frac =
        i0 == i1 ? 0.0f : std::clamp(position - static_cast<float>(i0),
                                     0.0f, 1.0f);
    const LinearFeatureProfilePoint& a = points_[i0];
    const LinearFeatureProfilePoint& b = points_[i1];
    terrainElevation = glm::mix(a.terrainElevation, b.terrainElevation, frac);
    desiredElevation = glm::mix(a.desiredElevation, b.desiredElevation, frac);
    adaptedElevation = glm::mix(a.adaptedElevation, b.adaptedElevation, frac);
    grade = glm::mix(a.grade, b.grade, frac);
    cutFillMeters = glm::mix(a.cutFillMeters, b.cutFillMeters, frac);
    return true;
}

float LinearFeatureVerticalProfile::adaptedElevationAt(float s) const {
    float terrain = 0.0f, desired = 0.0f, adapted = 0.0f, grade = 0.0f,
          cutFill = 0.0f;
    return sample(s, terrain, desired, adapted, grade, cutFill) ? adapted
                                                                 : 0.0f;
}

float LinearFeatureVerticalProfile::gradeAt(float s) const {
    float terrain = 0.0f, desired = 0.0f, adapted = 0.0f, grade = 0.0f,
          cutFill = 0.0f;
    return sample(s, terrain, desired, adapted, grade, cutFill) ? grade : 0.0f;
}
