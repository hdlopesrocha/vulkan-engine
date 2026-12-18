// Standalone field union (A | B) wrapper.
//
// Build/run: scripts/test_united_distance_function.sh

#include <cmath>
#include <cstdio>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/operations/UnitedDistanceFunction.hpp"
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

class InfiniteField : public SignedDistanceFunction {
public:
    float distance(const glm::vec3&) const override { return -1000.0f; }
    bool isInfinite() const override { return true; }
};

} // namespace

int main() {
    const Transformation aModel(BoundingSphere(glm::vec3(0.0f), 10.0f), 0.0f, 0.0f, 0.0f);
    const Transformation bModel(BoundingSphere(glm::vec3(30.0f, 0.0f, 0.0f), 5.0f),
                                0.0f, 0.0f, 0.0f);
    SphereDistanceFunction a(aModel, 0.0f);
    SphereDistanceFunction b(bModel, 0.0f);
    UnitedDistanceFunction united(a, b);

    check(united.distance(glm::vec3(0.0f)) < 0.0f, "union: first sphere inside");
    check(united.distance(glm::vec3(30.0f, 0.0f, 0.0f)) < 0.0f, "union: second sphere inside");
    check(united.distance(glm::vec3(15.0f, 0.0f, 0.0f)) > 0.0f, "union: gap outside");
    near(united.distance(glm::vec3(8.0f, 0.0f, 0.0f)), a.distance(glm::vec3(8.0f, 0.0f, 0.0f)),
         1.0e-5f, "union: first operand distance wins where only it is present");

    // The union encloses both operand bounds.
    const BoundingSphere bound = united.getBoundingSphere();
    check(bound.contains(glm::vec3(0.0f)) && bound.contains(glm::vec3(30.0f, 0.0f, 0.0f)),
          "union: bound encloses both operands");
    near(united.getCenter().x, bound.center.x, 1.0e-5f, "union: centre is the bound centre");
    near(united.getSphere(Transformation(), 2.0f).radius, bound.radius + 2.0f,
         1.0e-5f, "union: bias is added to the bound");
    check(!united.isInfinite(), "union: two finite operands stay finite");

    check(united.check(BoundingCube(glm::vec3(-1.0f), 2.0f)) == ContainmentType::Contains,
          "union: a cube inside one operand is contained");
    check(united.check(BoundingCube(glm::vec3(80.0f), 2.0f)) == ContainmentType::Disjoint,
          "union: a cube outside both operands is disjoint");
    check(united.check(BoundingCube(glm::vec3(24.0f, -1.0f, -1.0f), 2.0f)) ==
              ContainmentType::Intersects,
          "union: a cube in the gap intersects");
    check(united.isContained(BoundingCube(glm::vec3(-20.0f, -20.0f, -20.0f), 80.0f)),
          "union: a cube holding both operands contains the result");
    check(!united.isContained(BoundingCube(glm::vec3(-20.0f), 40.0f)),
          "union: a cube holding only one operand does not contain the result");

    {
        InfiniteField infinite;
        UnitedDistanceFunction withInfinite(infinite, a);
        check(withInfinite.isInfinite(), "union: one infinite operand makes the result infinite");
        check(withInfinite.distance(glm::vec3(15.0f, 0.0f, 0.0f)) < 0.0f,
              "union: infinite operand fills the gap");
    }

    std::printf("united distance test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
