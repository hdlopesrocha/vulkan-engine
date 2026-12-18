// Standalone field subtraction (base - cut) wrapper.
//
// Build/run: scripts/test_subtracted_distance_function.sh

#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/operations/SubtractedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, float tolerance, const char* what) {
    check(std::fabs(a - b) <= tolerance, what);
}

// A field with no finite bounds (the heightfield case in the octree build).
class InfiniteField : public SignedDistanceFunction {
public:
    float distance(const glm::vec3&) const override { return -1000.0f; }
    bool isInfinite() const override { return true; }
};

} // namespace

int main() {
    const glm::vec3 center(0.0f);
    const Transformation sphereModel(BoundingSphere(center, 10.0f), 0.0f, 0.0f, 0.0f);
    const Transformation boxModel(
        BoundingBox(center - glm::vec3(2.0f), center + glm::vec3(2.0f)),
        0.0f, 0.0f, 0.0f);
    SphereDistanceFunction sphere(sphereModel, 0.0f);
    BoxDistanceFunction cut(boxModel, 0.0f);
    SubtractedDistanceFunction subtraction(sphere, cut);

    check(subtraction.distance(center) > 0.0f, "subtraction: cut centre is empty");
    check(subtraction.distance(glm::vec3(8.0f, 0.0f, 0.0f)) < 0.0f,
          "subtraction: base shell outside the cut stays solid");
    check(subtraction.distance(glm::vec3(12.0f, 0.0f, 0.0f)) > 0.0f,
          "subtraction: outside the base stays empty");
    near(subtraction.distance(glm::vec3(0.0f, 8.0f, 0.0f)), sphere.distance(glm::vec3(0.0f, 8.0f, 0.0f)),
         1.0e-5f, "subtraction: untouched side matches the base");

    // Result is a subset of the base: its centre and bound come from the base.
    near(subtraction.getCenter().x, 0.0f, 1.0e-5f, "subtraction: centre follows base");
    near(subtraction.getBoundingSphere().radius, sphere.getBoundingSphere().radius,
         1.0e-5f, "subtraction: bound follows base");
    near(subtraction.getSphere(Transformation(), 2.0f).radius,
         sphere.getBoundingSphere().radius + 2.0f, 1.0e-5f,
         "subtraction: bias is added to the base bound");
    check(!subtraction.isInfinite(), "subtraction: finite base stays finite");

    check(subtraction.check(BoundingCube(glm::vec3(-1.0f), 2.0f)) == ContainmentType::Disjoint,
          "subtraction: a cube filled by the cut is disjoint");
    check(subtraction.check(BoundingCube(glm::vec3(6.0f, -1.0f, -1.0f), 2.0f)) == ContainmentType::Contains,
          "subtraction: a base-only cube is contained");
    check(subtraction.check(BoundingCube(glm::vec3(20.0f, -1.0f, -1.0f), 2.0f)) == ContainmentType::Disjoint,
          "subtraction: a cube outside the base is disjoint");
    check(subtraction.check(BoundingCube(glm::vec3(10.0f, -1.0f, -1.0f), 4.0f)) == ContainmentType::Intersects,
          "subtraction: a partially covered cube intersects");
    check(subtraction.isContained(BoundingCube(glm::vec3(-16.0f), 32.0f)),
          "subtraction: base containment implies result containment");

    {
        InfiniteField infinite;
        SubtractedDistanceFunction fromInfinite(infinite, sphere);
        check(fromInfinite.isInfinite(), "subtraction: finite cut of infinite base stays infinite");
        check(fromInfinite.distance(center) > 0.0f, "subtraction: cut removed from infinite base");
        check(fromInfinite.distance(glm::vec3(20.0f, 0.0f, 0.0f)) < 0.0f,
              "subtraction: infinite base remains outside the cut");
    }

    std::printf("subtracted distance test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
