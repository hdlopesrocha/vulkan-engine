#include "src/world/trees/TreeGeometry.hpp"

#include <algorithm>

namespace tree {

namespace {

std::vector<TaperedCapsuleDistanceFunction> buildCapsules(
    std::span<const TreeSegment> segments, const Transformation& model,
    float radiusFloor) {
    std::vector<TaperedCapsuleDistanceFunction> capsules;
    capsules.reserve(segments.size());
    for (const TreeSegment& segment : segments) {
        const glm::vec3 span = segment.end - segment.start;
        if (glm::dot(span, span) <= 1.0e-10f) continue;
        capsules.emplace_back(segment.start, segment.end,
                              std::max(segment.r1, radiusFloor),
                              std::max(segment.r2, radiusFloor), model, 0.0f);
    }
    return capsules;
}

std::vector<const SignedDistanceFunction*> capsulePointers(
    const std::vector<TaperedCapsuleDistanceFunction>& capsules) {
    std::vector<const SignedDistanceFunction*> shapes;
    shapes.reserve(capsules.size());
    for (const TaperedCapsuleDistanceFunction& capsule : capsules) {
        shapes.push_back(&capsule);
    }
    return shapes;
}

} // namespace

TreeGeometry::TreeGeometry(std::span<const TreeSegment> segments,
                           const Transformation& model, float radiusFloor)
    : capsules_(buildCapsules(segments, model, radiusFloor)),
      union_(capsulePointers(capsules_)) {}

} // namespace tree
