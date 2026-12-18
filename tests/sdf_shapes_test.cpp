// Standalone CPU tests for the revolution/twist operations, the prism,
// capped-torus, chain-link and vesica primitives, and the glyph 2D profile.
//
// Build/run: scripts/test_sdf_shapes.sh

#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/operations/RevolveDistanceFunction.hpp"
#include "src/geometry/sdf/operations/TwistDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Box2DDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CappedTorusDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ChainLinkDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/HexagonalPrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RevolvedVesicaDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TriangularPrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/Vesica2DDistanceFunction.hpp"
#include "src/geometry/text/GlyphCurve.hpp"
#include "src/geometry/text/GlyphOutline.hpp"
#include "src/geometry/text/GlyphProfile2D.hpp"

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
    ++checks;
    if (std::fabs(a - b) > tolerance) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s (%.6f vs %.6f, tol %.6f)\n",
                     what, a, b, tolerance);
    }
}

text::GlyphCurve line(glm::vec2 a, glm::vec2 b) {
    text::GlyphCurve c;
    c.type = text::GlyphCurveType::Line;
    c.p0 = a;
    c.p1 = b;
    return c;
}

std::shared_ptr<text::GlyphOutline> squareOutline() {
    auto outline = std::make_shared<text::GlyphOutline>();
    text::GlyphContour contour;
    contour.curves = {
        line({-0.5f, -0.5f}, {0.5f, -0.5f}),
        line({0.5f, -0.5f}, {0.5f, 0.5f}),
        line({0.5f, 0.5f}, {-0.5f, 0.5f}),
        line({-0.5f, 0.5f}, {-0.5f, -0.5f}),
    };
    outline->contours = {contour};
    outline->finalize();
    return outline;
}

} // namespace

int main() {
    // ── Revolution around arbitrary local axes ───────────────────────────
    const auto boxProfile = std::make_shared<Box2DDistanceFunction>(
        glm::vec2(0.5f, 0.0f), glm::vec2(0.25f, 0.4f));
    {
        const Transformation model(glm::vec3(2.0f, 3.0f, 7.0f),
                                   glm::vec3(10.0f, 0.0f, 0.0f), 0, 0, 0);
        RevolveDistanceFunction aroundY(boxProfile, model, 5.0f);
        near(aroundY.getAxis().y, 1.0f, 1.0e-6f, "revolve: default axis is Y");
        // Profile point (0.5, 0.2) is 0.2 inside the box; min scale is 2.
        // scale.x maps radial profile x, so world radial = 0.5 * 2 = 1.
        near(aroundY.distance(glm::vec3(10.0f + 1.0f, 3.0f * 0.2f, 0.0f)),
             -0.4f, 1.0e-4f, "revolve Y: radial/axial profile mapping");
        // Profile point (1, 0) is 0.25 outside the box.
        near(aroundY.distance(glm::vec3(10.0f + 2.0f * 1.0f, 0.0f, 0.0f)),
             0.5f, 1.0e-4f, "revolve Y: outside profile distance");
        near(aroundY.distance(glm::vec3(10.0f, 3.0f * 0.2f, 1.0f)),
             -0.4f, 1.0e-4f, "revolve Y: radial symmetry");
        const BoundingSphere bound = aroundY.getBoundingSphere();
        const float pr = boxProfile->maxRadius();
        near(bound.radius, std::sqrt(4.0f * pr * pr + 9.0f * pr * pr) + 5.0f,
             1.0e-4f, "revolve Y: conservative bound with bias");
        near(aroundY.getSphere(model, 0.0f).radius, bound.radius, 1.0e-4f,
             "revolve Y: getSphere returns constructor bound");
        near(aroundY.getCenter().x, 10.0f, 1.0e-5f, "revolve Y: centre");

        RevolveDistanceFunction aroundX(boxProfile, model, 0.0f,
                                        glm::vec3(3.0f, 0.0f, 0.0f));
        near(aroundX.getAxis().x, 1.0f, 1.0e-6f, "revolve X: axis normalized");
        // axial = local x, radial = sqrt(y^2 + z^2); world radial = 0.5 * 2 = 1.
        near(aroundX.distance(glm::vec3(10.0f + 3.0f * 0.2f, 1.0f, 0.0f)),
             -0.4f, 1.0e-4f, "revolve X: axial x, radial y");
        near(aroundX.distance(glm::vec3(10.0f + 3.0f * 0.2f, 0.0f, 1.0f)),
             -0.4f, 1.0e-4f, "revolve X: radial z symmetry");

        RevolveDistanceFunction zeroAxis(boxProfile, model, 0.0f, glm::vec3(0.0f));
        near(zeroAxis.getAxis().y, 1.0f, 1.0e-6f, "revolve: zero axis falls back to Y");
    }
    {
        // Rotated model: local X maps to world Y under a +90 degree Z turn.
        const Transformation rotated(
            glm::vec3(1.0f), glm::vec3(0.0f),
            glm::quat(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f))));
        RevolveDistanceFunction function(boxProfile, rotated, 0.0f);
        // Local point (radial=0.5, axial=0.2) maps to world (-0.2, 0.5, 0).
        near(function.distance(glm::vec3(-0.2f, 0.5f, 0.0f)), -0.2f, 1.0e-4f,
             "revolve: model rotation is respected");
    }

    // ── Twist deformation around arbitrary local axes ────────────────────
    {
        const Transformation identity;
        BoxDistanceFunction box(Transformation(glm::vec3(1.0f), glm::vec3(0.0f), 0, 0, 0),
                                0.0f);
        TwistDistanceFunction zero(box, 0.0f, identity, 0.0f);
        const glm::vec3 sample(0.7f, 0.4f, 0.2f);
        near(zero.distance(sample), box.distance(sample), 1.0e-5f,
             "twist: zero rate equals base field");

        const float rate = 0.5f;
        TwistDistanceFunction aroundY(box, rate, identity, 3.0f);
        near(aroundY.getAxis().y, 1.0f, 1.0e-6f, "twist: default axis is Y");
        const float angle = rate * sample.y;
        const float c = std::cos(angle);
        const float s = std::sin(angle);
        const glm::vec3 twistedY(c * sample.x - s * sample.z, sample.y,
                                 s * sample.x + c * sample.z);
        const float radialY = std::sqrt(sample.x * sample.x + sample.z * sample.z);
        near(aroundY.distance(sample),
             box.distance(twistedY) / (1.0f + rate * radialY), 1.0e-5f,
             "twist Y: matches rotation and Lipschitz bound");
        near(aroundY.getBoundingSphere().radius,
             box.getBoundingSphere().radius + 3.0f, 1.0e-5f,
             "twist: bound adds bias");

        TwistDistanceFunction aroundX(box, rate, identity, 0.0f,
                                      glm::vec3(2.0f, 0.0f, 0.0f));
        near(aroundX.getAxis().x, 1.0f, 1.0e-6f, "twist X: axis normalized");
        const float angleX = rate * sample.x;
        const float cx = std::cos(angleX);
        const float sx = std::sin(angleX);
        const glm::vec3 twistedX(sample.x, cx * sample.y + sx * sample.z,
                                 cx * sample.z - sx * sample.y);
        const float radialX = std::sqrt(sample.y * sample.y + sample.z * sample.z);
        near(aroundX.distance(sample),
             box.distance(twistedX) / (1.0f + rate * radialX), 1.0e-5f,
             "twist X: Rodrigues rotation and Lipschitz bound");

        TwistDistanceFunction zeroAxis(box, rate, identity, 0.0f, glm::vec3(0.0f));
        near(zeroAxis.getAxis().y, 1.0f, 1.0e-6f, "twist: zero axis falls back to Y");
    }

    // ── Triangular prism ─────────────────────────────────────────────────
    {
        TriangularPrismDistanceFunction prism(1.0f, 1.0f, Transformation(), 0.0f);
        near(prism.distance(glm::vec3(0.0f)), -0.5f, 1.0e-4f,
             "tri prism: centroid inradius");
        near(prism.distance(glm::vec3(0.0f, 1.0f, 0.0f)), 0.0f, 1.0e-4f,
             "tri prism: +Y apex");
        near(prism.distance(glm::vec3(-0.8660254f, -0.5f, 0.0f)), 0.0f, 1.0e-4f,
             "tri prism: base vertex");
        near(prism.distance(glm::vec3(0.0f, 0.0f, 1.0f)), 0.0f, 1.0e-4f,
             "tri prism: +Z cap");
        near(prism.distance(glm::vec3(0.0f, 0.0f, 1.5f)), 0.5f, 1.0e-4f,
             "tri prism: outside slab distance");
        near(prism.distance(glm::vec3(0.0f, 2.0f, 0.0f)), 1.0f, 1.0e-4f,
             "tri prism: outside apex distance");

        const Transformation scaledModel(glm::vec3(2.0f, 3.0f, 4.0f),
                                         glm::vec3(5.0f, 0.0f, 0.0f), 0, 0, 0);
        TriangularPrismDistanceFunction scaled(1.0f, 1.0f, scaledModel, 1.0f);
        near(scaled.distance(glm::vec3(5.0f, 0.0f, 0.0f)), -1.0f, 1.0e-4f,
             "tri prism: min-scale scales local distance");
        near(scaled.getBoundingSphere().radius,
             std::sqrt(4.0f + 9.0f + 16.0f) + 1.0f, 1.0e-4f,
             "tri prism: conservative bound");
        near(scaled.distance(glm::vec3(5.0f, 0.0f, 6.0f)), 1.0f, 1.0e-4f,
             "tri prism: slab scales by min scale");

        const Transformation rotatedModel(
            glm::vec3(1.0f), glm::vec3(2.0f, 3.0f, 4.0f),
            glm::quat(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f))));
        TriangularPrismDistanceFunction rotated(1.0f, 1.0f, rotatedModel, 0.0f);
        // Local apex (0,1,0) rotates to (-1,0,0).
        near(rotated.distance(glm::vec3(1.0f, 3.0f, 4.0f)), 0.0f, 1.0e-4f,
             "tri prism: rotation and translation");
    }

    // ── Hexagonal prism ──────────────────────────────────────────────────
    {
        HexagonalPrismDistanceFunction prism(1.0f, 1.0f, Transformation(), 0.0f);
        near(prism.distance(glm::vec3(0.0f)), -0.8660254f, 1.0e-4f,
             "hex prism: centroid inradius");
        near(prism.distance(glm::vec3(1.0f, 0.0f, 0.0f)), 0.0f, 1.0e-4f,
             "hex prism: +X vertex");
        near(prism.distance(glm::vec3(0.0f, 0.8660254f, 0.0f)), 0.0f, 1.0e-4f,
             "hex prism: flat top edge");
        near(prism.distance(glm::vec3(0.0f, 1.1160254f, 0.0f)), 0.25f, 1.0e-4f,
             "hex prism: outside flat edge distance");
        near(prism.distance(glm::vec3(0.0f, 0.0f, 1.5f)), 0.5f, 1.0e-4f,
             "hex prism: outside slab distance");

        const Transformation scaledModel(glm::vec3(2.0f, 3.0f, 4.0f),
                                         glm::vec3(1.0f, 2.0f, 3.0f), 0, 0, 0);
        HexagonalPrismDistanceFunction scaled(1.0f, 1.0f, scaledModel, 2.0f);
        near(scaled.distance(glm::vec3(1.0f, 2.0f, 3.0f)), -0.8660254f * 2.0f,
             1.0e-4f, "hex prism: min scale");
        near(scaled.getBoundingSphere().radius,
             std::sqrt(4.0f + 9.0f + 16.0f) + 2.0f,
             1.0e-4f, "hex prism: conservative bound");
    }

    // ── Generic prism (N sides) ──────────────────────────────────────────
    {
        constexpr float pi = 3.14159265359f;
        for (int n = 3; n <= 10; ++n) {
            PrismDistanceFunction prism(n, 1.0f, 1.0f, Transformation(), 0.0f);
            check(prism.sides == n, "generic prism: sides stored");
            const float an = pi / static_cast<float>(n);
            const float apothem = std::cos(an);
            near(prism.distance(glm::vec3(0.0f)), -apothem, 1.0e-4f,
                 "generic prism: centroid inradius");
            near(prism.distance(glm::vec3(1.0f, 0.0f, 0.0f)), 0.0f, 1.0e-4f,
                 "generic prism: first vertex on +X");
            const float step = 2.0f * pi / static_cast<float>(n);
            near(prism.distance(glm::vec3(std::cos(step), std::sin(step), 0.0f)),
                 0.0f, 1.0e-4f, "generic prism: rotated vertex");
            near(prism.distance(glm::vec3(0.0f, 0.0f, 1.0f)), 0.0f, 1.0e-4f,
                 "generic prism: top cap");
            near(prism.distance(glm::vec3(0.0f, 0.0f, 1.5f)), 0.5f, 1.0e-4f,
                 "generic prism: outside slab distance");
            const float beyond = apothem + 0.25f;
            near(prism.distance(glm::vec3(beyond * std::cos(an),
                                          beyond * std::sin(an), 0.0f)),
                 0.25f, 1.0e-4f, "generic prism: outside edge distance");
        }
    }
    {
        const Transformation model(
            glm::vec3(1.5f, 2.0f, 0.75f), glm::vec3(1.0f, -2.0f, 3.0f),
            glm::quat(glm::angleAxis(0.4f, glm::vec3(0.0f, 0.0f, 1.0f))));
        PrismDistanceFunction generic(6, 1.5f, 0.75f, model, 0.0f);
        HexagonalPrismDistanceFunction hex(1.5f, 0.75f, model, 0.0f);
        const glm::vec3 samples[] = {
            model.translate,
            model.translate + glm::vec3(2.0f, 0.0f, 0.0f),
            model.translate + glm::vec3(0.0f, 1.5f, 0.0f),
            model.translate + glm::vec3(0.0f, 0.0f, 2.0f),
            model.translate + glm::vec3(1.2f, -0.7f, -0.4f),
            model.translate + glm::vec3(-3.0f, 2.0f, 3.5f),
        };
        for (const glm::vec3 &p : samples) {
            near(generic.distance(p), hex.distance(p), 1.0e-4f,
                 "generic prism N=6: matches hex prism");
        }
        near(generic.getBoundingSphere().radius, hex.getBoundingSphere().radius,
             1.0e-4f, "generic prism N=6: bound radius matches hex prism");
        near(generic.getBoundingSphere().center.x, hex.getBoundingSphere().center.x,
             1.0e-5f, "generic prism N=6: bound center x matches hex prism");
        near(generic.getBoundingSphere().center.y, hex.getBoundingSphere().center.y,
             1.0e-5f, "generic prism N=6: bound center y matches hex prism");
        near(generic.getBoundingSphere().center.z, hex.getBoundingSphere().center.z,
             1.0e-5f, "generic prism N=6: bound center z matches hex prism");
    }
    {
        PrismDistanceFunction clamped(2, 1.0f, 1.0f, Transformation(), 0.0f);
        PrismDistanceFunction triangle(3, 1.0f, 1.0f, Transformation(), 0.0f);
        check(clamped.sides == 3, "generic prism: sides=2 clamps to 3");
        near(clamped.distance(glm::vec3(0.0f)), triangle.distance(glm::vec3(0.0f)),
             1.0e-6f, "generic prism: clamped sides centroid");
        near(clamped.distance(glm::vec3(1.0f, 0.0f, 0.0f)),
             triangle.distance(glm::vec3(1.0f, 0.0f, 0.0f)),
             1.0e-6f, "generic prism: clamped sides vertex");
        near(clamped.distance(glm::vec3(0.2f, -0.3f, 0.4f)),
             triangle.distance(glm::vec3(0.2f, -0.3f, 0.4f)),
             1.0e-6f, "generic prism: clamped sides interior sample");
    }
    {
        constexpr float pi = 3.14159265359f;
        const Transformation model(
            glm::vec3(2.0f, 3.0f, 4.0f), glm::vec3(5.0f, -1.0f, 2.0f),
            glm::quat(glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f))));
        PrismDistanceFunction scaled(4, 1.0f, 1.0f, model, 1.5f);
        PrismDistanceFunction unbiased(4, 1.0f, 1.0f, model, 0.0f);
        const glm::vec3 center(5.0f, -1.0f, 2.0f);
        const float apothem = std::cos(pi / 4.0f);
        near(scaled.distance(center), -apothem * 2.0f, 1.0e-4f,
             "generic prism: nonuniform min-scale");
        // Local vertex (1, 0, 0) is scaled by 2, then rotated +90° around Z to +Y.
        near(scaled.distance(center + glm::vec3(0.0f, 2.0f, 0.0f)), 0.0f,
             1.0e-4f, "generic prism: rotation, translation and scale vertex");
        near(scaled.distance(center + glm::vec3(0.0f, 0.0f, 4.0f)), 0.0f,
             1.0e-4f, "generic prism: top cap under nonuniform scale");
        near(scaled.distance(center + glm::vec3(0.0f, 0.0f, 6.0f)), 1.0f,
             1.0e-4f, "generic prism: slab distance under nonuniform scale");

        const float expectedBound =
            std::sqrt((2.0f * 1.0f) * (2.0f * 1.0f) +
                      (3.0f * 1.0f) * (3.0f * 1.0f) +
                      (4.0f * 1.0f) * (4.0f * 1.0f)) + 1.5f;
        near(scaled.getBoundingSphere().radius, expectedBound, 1.0e-4f,
             "generic prism: conservative bound");
        near(scaled.getBoundingSphere().center.x, center.x, 1.0e-5f,
             "generic prism: bound center x");
        near(scaled.getBoundingSphere().center.y, center.y, 1.0e-5f,
             "generic prism: bound center y");
        near(scaled.getBoundingSphere().center.z, center.z, 1.0e-5f,
             "generic prism: bound center z");

        for (const glm::vec3 &p : {center, center + glm::vec3(1.0f, 0.5f, -0.25f),
                                   center + glm::vec3(-0.6f, 1.9f, 0.3f)}) {
            near(scaled.distance(p), unbiased.distance(p), 1.0e-6f,
                 "generic prism: bias does not affect distance");
        }
        near(scaled.getBoundingSphere().radius - unbiased.getBoundingSphere().radius,
             1.5f, 1.0e-4f, "generic prism: bias expands bound only");
    }

    // ── Vesica piscis 2D profile and its revolution ──────────────────────
    {
        Vesica2DDistanceFunction vesica(1.0f, 0.5f);
        near(vesica.distance(glm::vec2(0.0f)), -0.5f, 1.0e-4f,
             "vesica: centre distance");
        near(vesica.distance(glm::vec2(0.5f, 0.0f)), 0.0f, 1.0e-4f,
             "vesica: +X tip");
        near(vesica.distance(glm::vec2(0.0f, 0.8660254f)), 0.0f, 1.0e-4f,
             "vesica: +Y corner");
        near(vesica.distance(glm::vec2(0.75f, 0.0f)), 0.25f, 1.0e-4f,
             "vesica: outside tip distance");
        near(vesica.distance(glm::vec2(0.0f, 1.1160254f)), 0.25f, 1.0e-4f,
             "vesica: outside corner distance");
        near(vesica.distance(glm::vec2(-0.75f, -0.2f)),
             vesica.distance(glm::vec2(0.75f, 0.2f)), 1.0e-5f,
             "vesica: axis symmetry");
        near(vesica.maxRadius(), 1.0f, 1.0e-6f, "vesica: conservative max radius");
        Vesica2DDistanceFunction clamped(1.0f, 2.0f);
        check(clamped.offset() < clamped.radius(), "vesica: offset clamped below radius");
    }
    {
        const Transformation model(glm::vec3(2.0f, 3.0f, 1.0f),
                                   glm::vec3(4.0f, 5.0f, 6.0f), 20, 30, 40);
        auto profile = std::make_shared<Vesica2DDistanceFunction>(1.0f, 0.5f);
        RevolveDistanceFunction aroundY(profile, model, 1.0f, glm::vec3(0, 1, 0));
        RevolvedVesicaDistanceFunction vesicaY(1.0f, 0.5f, model, 1.0f,
                                               glm::vec3(0, 1, 0));
        const std::vector<glm::vec3> samples = {
            {0.0f, 0.0f, 0.0f}, {1.0f, 2.0f, 3.0f},
            {10.0f, 5.0f, 6.0f}, {4.0f, 8.0f, 6.0f}
        };
        for (const glm::vec3& p : samples) {
            near(vesicaY.distance(p), aroundY.distance(p), 1.0e-4f,
                 "revolved vesica Y: matches revolve(profile)");
        }
        near(vesicaY.getBoundingSphere().radius, aroundY.getBoundingSphere().radius,
             1.0e-4f, "revolved vesica Y: matches profile bound");
        near(vesicaY.getAxis().y, 1.0f, 1.0e-6f, "revolved vesica: default axis Y");

        RevolveDistanceFunction aroundX(profile, model, 0.0f, glm::vec3(1, 0, 0));
        RevolvedVesicaDistanceFunction vesicaX(1.0f, 0.5f, model, 0.0f,
                                               glm::vec3(1, 0, 0));
        for (const glm::vec3& p : samples) {
            near(vesicaX.distance(p), aroundX.distance(p), 1.0e-4f,
                 "revolved vesica X: matches revolve(profile)");
        }
    }

    // ── Capped torus ─────────────────────────────────────────────────────
    {
        CappedTorusDistanceFunction full(glm::vec2(0.5f, 0.25f),
                                         6.28318530718f, Transformation(), 0.0f);
        near(full.distance(glm::vec3(0.5f, 0.0f, 0.0f)), -0.25f, 1.0e-4f,
             "capped torus: full centerline");
        near(full.distance(glm::vec3(0.75f, 0.0f, 0.0f)), 0.0f, 1.0e-4f,
             "capped torus: full outer surface");
        near(full.distance(glm::vec3(0.0f)), 0.25f, 1.0e-4f,
             "capped torus: full centre hole");

        CappedTorusDistanceFunction half(glm::vec2(0.5f, 0.25f),
                                         3.14159265359f, Transformation(), 0.0f);
        near(half.distance(glm::vec3(0.5f, 0.0f, 0.0f)), -0.25f, 1.0e-4f,
             "capped torus: half arc middle");
        near(half.distance(glm::vec3(0.0f, 0.0f, 0.5f)), -0.25f, 1.0e-4f,
             "capped torus: half arc endpoint cap");
        near(half.distance(glm::vec3(0.0f, 0.0f, -0.5f)), -0.25f, 1.0e-4f,
             "capped torus: opposite endpoint cap");
        near(half.distance(glm::vec3(0.5f, 0.25f, 0.0f)), 0.0f, 1.0e-4f,
             "capped torus: tube surface");
        near(half.distance(glm::vec3(-0.25f, 0.0f, 0.0f)),
             std::sqrt(0.25f * 0.25f + 0.5f * 0.5f) - 0.25f, 1.0e-4f,
             "capped torus: outside nearest endpoint");
        near(half.distance(glm::vec3(0.0f, 0.0f, 0.7f)),
             half.distance(glm::vec3(0.0f, 0.0f, -0.7f)), 1.0e-5f,
             "capped torus: Z symmetry");

        CappedTorusDistanceFunction quarter(glm::vec2(0.5f, 0.25f),
                                            1.57079632679f, Transformation(), 0.0f);
        const float q = 0.5f / std::sqrt(2.0f);
        near(quarter.distance(glm::vec3(q, 0.0f, q)), -0.25f, 1.0e-4f,
             "capped torus: quarter arc endpoint cap");
    }
    {
        const Transformation scaled(glm::vec3(2.0f), glm::vec3(1.0f, 2.0f, 3.0f), 0, 0, 0);
        CappedTorusDistanceFunction function(glm::vec2(0.5f, 0.25f),
                                             3.14159265359f, scaled, 1.0f);
        // Arc middle is at local +X * major radius = (0.5, 0, 0).
        near(function.distance(glm::vec3(1.0f + 1.0f, 2.0f, 3.0f)),
             -0.25f * 2.0f, 1.0e-4f, "capped torus: scale and translation");
        const float outer = 0.5f + 0.25f;
        near(function.getBoundingSphere().radius,
             std::sqrt((2.0f * outer) * (2.0f * outer) + (2.0f * 0.25f) * (2.0f * 0.25f)) + 1.0f,
             1.0e-4f, "capped torus: conservative bound");
    }

    // ── Chain link ───────────────────────────────────────────────────────
    {
        ChainLinkDistanceFunction link(0.5f, 0.3f, 0.1f, Transformation(), 0.0f);
        near(link.distance(glm::vec3(0.3f, 0.2f, 0.0f)), -0.1f, 1.0e-4f,
             "chain link: straight centerline");
        near(link.distance(glm::vec3(-0.3f, -0.2f, 0.0f)), -0.1f, 1.0e-4f,
             "chain link: opposite straight centerline");
        near(link.distance(glm::vec3(0.0f, 0.8f, 0.0f)), -0.1f, 1.0e-4f,
             "chain link: top cap centerline");
        near(link.distance(glm::vec3(0.0f, -0.8f, 0.0f)), -0.1f, 1.0e-4f,
             "chain link: bottom cap centerline");
        near(link.distance(glm::vec3(0.3f, 0.2f, 0.1f)), 0.0f, 1.0e-4f,
             "chain link: straight tube surface");
        near(link.distance(glm::vec3(0.0f, 0.9f, 0.0f)), 0.0f, 1.0e-4f,
             "chain link: cap tube surface");
        near(link.distance(glm::vec3(2.0f, 0.0f, 0.0f)), 1.6f, 1.0e-4f,
             "chain link: far outside distance");
        near(link.distance(glm::vec3(0.1f, 0.2f, 0.2f)),
             link.distance(glm::vec3(-0.1f, -0.2f, -0.2f)), 1.0e-5f,
             "chain link: axis symmetry");

        const Transformation scaled(glm::vec3(2.0f, 3.0f, 4.0f),
                                    glm::vec3(1.0f, 2.0f, 3.0f), 0, 0, 0);
        ChainLinkDistanceFunction placed(0.5f, 0.3f, 0.1f, scaled, 1.5f);
        near(placed.distance(glm::vec3(1.0f + 0.6f, 2.0f, 3.0f)),
             -0.1f * 2.0f, 1.0e-4f, "chain link: scale and translation");
        near(placed.getBoundingSphere().radius,
             std::sqrt((2.0f * 0.4f) * (2.0f * 0.4f) +
                       (3.0f * 0.9f) * (3.0f * 0.9f) +
                       (4.0f * 0.1f) * (4.0f * 0.1f)) + 1.5f,
             1.0e-4f, "chain link: conservative bound");
    }

    // ── GlyphProfile2D and revolution of a glyph outline ─────────────────
    {
        auto outline = squareOutline();
        text::GlyphProfile2D profile(outline, glm::vec2(0.0f));
        near(profile.distance(glm::vec2(0.0f)), -0.5f, 1.0e-4f,
             "glyph profile: centre inside");
        near(profile.distance(glm::vec2(0.6f, 0.0f)), 0.1f, 1.0e-4f,
             "glyph profile: outside distance");
        near(profile.maxRadius(), std::sqrt(0.5f), 1.0e-4f,
             "glyph profile: rectangle corner max radius");
        near(profile.halfExtentEm().x, 0.5f, 1.0e-5f, "glyph profile: half extent");

        auto profilePtr = std::make_shared<text::GlyphProfile2D>(outline, glm::vec2(0.0f));
        const Transformation model(glm::vec3(2.0f, 2.0f, 1.0f),
                                   glm::vec3(0.0f), 0, 0, 0);
        RevolveDistanceFunction revolved(profilePtr, model, 0.0f);
        near(revolved.distance(glm::vec3(1.2f, 0.0f, 0.0f)), 0.2f, 1.0e-4f,
             "revolved glyph profile: radial outside");
        near(revolved.distance(glm::vec3(0.8f, 0.2f, 0.0f)), -0.2f, 1.0e-4f,
             "revolved glyph profile: inside");
        near(revolved.distance(glm::vec3(0.0f, 0.2f, 0.8f)), -0.2f, 1.0e-4f,
             "revolved glyph profile: radial symmetry");
    }

    std::printf("sdf shapes test: %d checks, %d failure(s)\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
