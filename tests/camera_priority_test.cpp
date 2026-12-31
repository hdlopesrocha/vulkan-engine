// CPU-only acceptance suite for Phase 6B Task B: immutable camera snapshots,
// exact AABB distance/depth, conservative frustum classification, projected
// pixel footprint/detail deficit, readiness categories and deterministic
// priority ordering. No Vulkan/GPU/runtime dependencies.
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>
#include <string>
#include <vector>

#include "src/geometry/octree/morton/MortonCode.hpp"
#include "src/geometry/octree/morton/MortonTraversalOrder.hpp"
#include "src/geometry/octree/traversal/CameraPriorityEvaluator.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"
#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"
#include "src/geometry/octree/traversal/CellPriority.hpp"
#include "src/geometry/octree/traversal/CellPriorityInput.hpp"
#include "src/geometry/octree/traversal/CellReadiness.hpp"
#include "src/geometry/octree/traversal/FrustumClassification.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

constexpr double kPi = 3.14159265358979323846;

double radians(double degreesValue) {
    return degreesValue * (kPi / 180.0);
}

glm::vec3 direction(double x, double y, double z) {
    glm::dvec3 v(x, y, z);
    const double len = glm::length(v);
    return glm::vec3(v / len);
}

glm::mat4 actualPerspectiveMatrix(double fovDegrees, double aspect,
                                  double nearPlane, double farPlane,
                                  bool yFlip = true) {
    glm::mat4 projection =
        glm::perspective(glm::radians(static_cast<float>(fovDegrees)),
                         static_cast<float>(aspect),
                         static_cast<float>(nearPlane),
                         static_cast<float>(farPlane));
    if (yFlip) projection[1][1] *= -1.0f;
    return projection;
}

glm::mat4 actualOrthoMatrix(double width, double height, double nearPlane,
                            double farPlane, bool yFlip = true) {
    glm::mat4 projection = glm::ortho(-static_cast<float>(width * 0.5),
                                      static_cast<float>(width * 0.5),
                                      -static_cast<float>(height * 0.5),
                                      static_cast<float>(height * 0.5),
                                      static_cast<float>(nearPlane),
                                      static_cast<float>(farPlane));
    if (yFlip) projection[1][1] *= -1.0f;
    return projection;
}

CameraPrioritySnapshotParameters perspectiveParams() {
    CameraPrioritySnapshotParameters params;
    params.snapshotId = 77u;
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
    params.forward = glm::vec3(0.0f, 0.0f, -1.0f);
    params.up = glm::vec3(0.0f, 1.0f, 0.0f);
    params.right = glm::vec3(1.0f, 0.0f, 0.0f);
    params.projectionType = CameraProjectionType::Perspective;
    params.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1, 8092.0, true);
    params.viewportWidth = 1280u;
    params.viewportHeight = 720u;
    params.lodPixels = 8.0;
    return params;
}

CameraPrioritySnapshot makeSnapshot(const CameraPrioritySnapshotParameters& p,
                                    const char* label) {
    CameraPrioritySnapshot snapshot;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    const bool ok = CameraPrioritySnapshot::tryCreate(p, snapshot, &status);
    check(ok, label);
    if (!ok) {
        std::fprintf(stderr, "  snapshot creation failed: %s (%s)\n", label,
                     cameraPriorityStatusName(status));
    }
    return snapshot;
}

CellPriorityInput pointInput(const glm::vec3& point) {
    CellPriorityInput input;
    input.boundsMin = point;
    input.boundsMax = point;
    input.currentEdgeLength = 1.0;
    input.desiredEdgeLength = 1.0;
    input.lodTargetScale = 1.0;
    input.readiness = CellReadiness::GpuPublished;
    return input;
}

CellPriorityInput boxInput(const glm::vec3& min, const glm::vec3& max) {
    CellPriorityInput input;
    input.boundsMin = min;
    input.boundsMax = max;
    return input;
}

bool nearlyEqual(double a, double b, double tolerance) {
    return std::fabs(a - b) <= tolerance;
}

bool snapshotFieldsEqual(const CameraPrioritySnapshot& a,
                         const CameraPrioritySnapshot& b) {
    if (a.valid() != b.valid()) return false;
    if (a.snapshotId() != b.snapshotId()) return false;
    if (a.position() != b.position() || a.forward() != b.forward() ||
        a.up() != b.up() || a.right() != b.right())
        return false;
    if (a.projectionType() != b.projectionType() ||
        a.isYAxisFlipped() != b.isYAxisFlipped() ||
        a.projectionMatrix() != b.projectionMatrix())
        return false;
    if (a.verticalFovDegrees() != b.verticalFovDegrees() ||
        a.horizontalFovDegrees() != b.horizontalFovDegrees() ||
        a.nearPlane() != b.nearPlane() || a.farPlane() != b.farPlane() ||
        a.orthographicWidth() != b.orthographicWidth() ||
        a.orthographicHeight() != b.orthographicHeight() ||
        a.viewportWidth() != b.viewportWidth() ||
        a.viewportHeight() != b.viewportHeight() ||
        a.aspectRatio() != b.aspectRatio() ||
        a.lodPixels() != b.lodPixels() ||
        a.focalPixelsX() != b.focalPixelsX() ||
        a.focalPixelsY() != b.focalPixelsY() ||
        a.maxProjectedPixels() != b.maxProjectedPixels())
        return false;
    for (std::size_t i = 0; i < a.frustumPlanes().size(); ++i)
        if (a.frustumPlanes()[i] != b.frustumPlanes()[i]) return false;
    return true;
}

void testSnapshotValidationAndContract() {
    const CameraPrioritySnapshotParameters params = perspectiveParams();
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(params, "valid perspective snapshot");
    check(snapshot.valid(), "snapshot valid");
    check(snapshot.snapshotId() == 77u, "snapshot id preserved");
    check(snapshot.projectionType() == CameraProjectionType::Perspective,
          "perspective type preserved");
    check(snapshot.isYAxisFlipped(), "actual MyApp projection Y flip detected");
    check(nearlyEqual(snapshot.verticalFovDegrees(), 60.0, 1e-3),
          "vertical FOV derived from matrix");
    check(snapshot.horizontalFovDegrees() > snapshot.verticalFovDegrees(),
          "horizontal FOV wider for 16:9 aspect");
    check(nearlyEqual(snapshot.nearPlane(), 0.1, 1e-4) &&
              snapshot.farPlane() > 7900.0 &&
              snapshot.farPlane() < 8093.0,
          "near/far recovered from zero-to-one matrix (float-matrix precision)");
    check(nearlyEqual(snapshot.aspectRatio(), 1280.0 / 720.0, 1e-5),
          "aspect ratio stored");
    check(snapshot.viewportWidth() == 1280u &&
              snapshot.viewportHeight() == 720u,
          "viewport preserved");
    check(nearlyEqual(snapshot.lodPixels(), 8.0, 1e-9),
          "lodPixels default 8 preserved");
    const double expectedFocal =
        0.5 * 720.0 / std::tan(radians(60.0) * 0.5);
    check(nearlyEqual(snapshot.focalPixelsY(), expectedFocal, 1e-2) &&
              nearlyEqual(snapshot.focalPixelsX(), expectedFocal, 1e-2),
          "perspective focal pixel scales derived from FOV/viewport");
    check(snapshot.maxProjectedPixels() >
              std::hypot(1280.0, 720.0) - 1e-3 &&
              snapshot.maxProjectedPixels() <=
                  std::hypot(1280.0, 720.0) + 1e-3,
          "projected pixel conservative maximum equals viewport diagonal");
    check(snapshot.frustumPlanes().size() == 6u,
          "six frustum planes");
    for (const glm::dvec4& plane : snapshot.frustumPlanes()) {
        const double len =
            std::sqrt(plane.x * plane.x + plane.y * plane.y +
                      plane.z * plane.z);
        check(nearlyEqual(len, 1.0, 2e-5), "frustum plane normalized");
        check(std::isfinite(plane.w), "frustum plane offset finite");
    }

    // Snapshot helper matrix matches actual glm::perspective + Vulkan ZO +
    // MyApp Y flip.
    const glm::mat4 helper = CameraPrioritySnapshot::vulkanPerspectiveMatrix(
        60.0, 1280.0 / 720.0, 0.1, 8092.0, true);
    bool matrixMatches = true;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            matrixMatches = matrixMatches &&
                std::fabs(static_cast<double>(helper[c][r]) -
                          static_cast<double>(params.projection[c][r])) <
                    1e-4;
    check(matrixMatches,
          "vulkanPerspectiveMatrix matches actual glm zero-to-one matrix");

    // Zero-to-one plane validation: near and far planes sit at world z=-near
    // and z=-far; inside point at mid depth is positive; camera is behind near.
    const auto planeDistance = [](const glm::dvec4& plane,
                                  const glm::dvec3& p) {
        return plane.x * p.x + plane.y * p.y + plane.z * p.z + plane.w;
    };
    const glm::dvec4& nearPlane = snapshot.frustumPlanes()[4];
    const glm::dvec4& farPlane = snapshot.frustumPlanes()[5];
    check(nearlyEqual(planeDistance(nearPlane,
                                    glm::dvec3(0.0, 0.0,
                                               -snapshot.nearPlane())),
                      0.0, 2e-4),
          "near plane matches Vulkan zero-to-one depth location");
    check(nearlyEqual(planeDistance(farPlane,
                                    glm::dvec3(0.0, 0.0,
                                               -snapshot.farPlane())),
                      0.0, 1e-2),
          "far plane matches far depth location");
    const glm::dvec3 midPoint(0.0, 0.0,
                              -0.5 * (snapshot.nearPlane() +
                                      snapshot.farPlane()));
    bool midInside = true;
    for (const glm::dvec4& plane : snapshot.frustumPlanes())
        midInside = midInside && planeDistance(plane, midPoint) > 0.0;
    check(midInside, "forward mid-depth point inside all six planes");
    check(planeDistance(nearPlane, glm::dvec3(0.0, 0.0, 1.0)) < 0.0,
          "point behind camera is outside near plane");

    // Non-flipped perspective matrix is also valid and preserved.
    CameraPrioritySnapshotParameters noFlipParams = params;
    noFlipParams.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1, 8092.0, false);
    const CameraPrioritySnapshot noFlip =
        makeSnapshot(noFlipParams, "non-Y-flipped perspective valid");
    check(noFlip.valid() && !noFlip.isYAxisFlipped(),
          "Y flip sign represented explicitly");

    // Validation factory agrees with tryCreate and reports specific statuses.
    check(CameraPrioritySnapshot::validate(params) ==
              CameraPriorityStatus::Ok,
          "validate returns Ok for valid snapshot");

    CameraPrioritySnapshot rejected;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    CameraPrioritySnapshotParameters defaultParams;
    defaultParams.viewportWidth = 1280u;
    defaultParams.viewportHeight = 720u;
    check(!CameraPrioritySnapshot::tryCreate(defaultParams, rejected,
                                             &status),
          "default identity projection rejected");
    check(status == CameraPriorityStatus::IdentityProjection,
          "default identity projection status");
    check(!rejected.valid(), "rejected output remains invalid");
    check(CameraPrioritySnapshot::validate(defaultParams) ==
              CameraPriorityStatus::IdentityProjection,
          "validate reports default identity projection");

    auto expectStatus = [&](const CameraPrioritySnapshotParameters& bad,
                            CameraPriorityStatus expected,
                            const char* label) {
        CameraPrioritySnapshot out;
        CameraPriorityStatus actual = CameraPriorityStatus::Ok;
        const bool ok =
            CameraPrioritySnapshot::tryCreate(bad, out, &actual);
        check(!ok, label);
        check(actual == expected, label);
        check(!out.valid(), "rejected snapshot output untouched/invalid");
        if (CameraPrioritySnapshot::validate(bad) != expected) {
            std::fprintf(stderr, "  validate mismatch: %s actual=%s expected=%s\n",
                         label,
                         cameraPriorityStatusName(
                             CameraPrioritySnapshot::validate(bad)),
                         cameraPriorityStatusName(expected));
        }
        check(CameraPrioritySnapshot::validate(bad) == expected,
              "validate agrees with tryCreate rejection");
    };

    CameraPrioritySnapshotParameters bad = params;
    bad.viewportWidth = 0u;
    expectStatus(bad, CameraPriorityStatus::InvalidViewport,
                 "zero viewport width rejected");
    bad = params;
    bad.viewportHeight = 0u;
    expectStatus(bad, CameraPriorityStatus::InvalidViewport,
                 "zero viewport height rejected");
    bad = params;
    bad.projectionType = static_cast<CameraProjectionType>(7);
    expectStatus(bad, CameraPriorityStatus::UnsupportedProjectionType,
                 "unsupported projection type rejected");
    bad = params;
    bad.viewportHeight = 720u;
    bad.viewportWidth = 720u; // 1:1 vs 16:9 projection
    expectStatus(bad, CameraPriorityStatus::AspectMismatch,
                 "projection/viewport aspect mismatch rejected");
    bad = params;
    bad.position.x = std::numeric_limits<float>::quiet_NaN();
    expectStatus(bad, CameraPriorityStatus::NonFiniteCamera,
                 "NaN camera position rejected");
    bad = params;
    bad.forward.y = std::numeric_limits<float>::infinity();
    expectStatus(bad, CameraPriorityStatus::NonFiniteCamera,
                 "infinite forward rejected");
    bad = params;
    bad.position = glm::vec3(std::numeric_limits<float>::infinity(), 0.0f,
                             0.0f);
    expectStatus(bad, CameraPriorityStatus::NonFiniteCamera,
                 "infinite camera position rejected");
    bad = params;
    bad.forward = glm::vec3(0.0f, 0.0f, 0.0f);
    expectStatus(bad, CameraPriorityStatus::InvalidBasis,
                 "zero forward basis rejected");
    bad = params;
    bad.up = glm::vec3(0.0f, 2.0f, 0.0f);
    expectStatus(bad, CameraPriorityStatus::InvalidBasis,
                 "unnormalized basis rejected");
    bad = params;
    bad.up = glm::normalize(glm::vec3(0.0f, 1.0f, 1.0f));
    expectStatus(bad, CameraPriorityStatus::NonOrthogonalBasis,
                 "non-orthogonal forward/up rejected");
    bad = params;
    bad.right = glm::vec3(-1.0f, 0.0f, 0.0f);
    expectStatus(bad, CameraPriorityStatus::InvalidBasis,
                 "left-handed basis rejected");
    bad = params;
    bad.projection[0][1] = 0.01f;
    expectStatus(bad, CameraPriorityStatus::UnsupportedProjection,
                 "arbitrary off-diagonal projection rejected");
    bad = params;
    bad.projectionType = CameraProjectionType::Orthographic;
    expectStatus(bad, CameraPriorityStatus::UnsupportedProjection,
                 "perspective matrix rejected as orthographic");
    bad = params;
    bad.projection =
        actualPerspectiveMatrix(4.0, 1280.0 / 720.0, 0.1, 8092.0, true);
    expectStatus(bad, CameraPriorityStatus::InvalidFov,
                 "FOV below supported 5..170 range rejected");
    bad = params;
    bad.projection =
        actualPerspectiveMatrix(171.0, 1280.0 / 720.0, 0.1, 8092.0, true);
    expectStatus(bad, CameraPriorityStatus::InvalidFov,
                 "FOV above supported 5..170 range rejected");
    bad = params;
    bad.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.0, 100.0, true);
    expectStatus(bad, CameraPriorityStatus::InvalidClipPlanes,
                 "zero near plane rejected");
    bad = params;
    bad.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 2.0, 1.0, true);
    expectStatus(bad, CameraPriorityStatus::InvalidClipPlanes,
                 "far <= near rejected");
    bad = params;
    bad.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, -1.0, 100.0, true);
    expectStatus(bad, CameraPriorityStatus::InvalidClipPlanes,
                 "negative near plane rejected");
    bad = params;
    bad.projection = glm::mat4(0.0f);
    expectStatus(bad, CameraPriorityStatus::InvalidProjection,
                 "zero/degenerate projection matrix rejected");
    bad = params;
    bad.projection[2][2] = std::numeric_limits<float>::quiet_NaN();
    expectStatus(bad, CameraPriorityStatus::InvalidProjection,
                 "NaN projection matrix rejected");
    bad = params;
    bad.projection[0][0] = 0.0f;
    expectStatus(bad, CameraPriorityStatus::InvalidFocalScale,
                 "zero projection x focal scale rejected");
    bad = params;
    bad.projection[1][1] = 0.0f;
    expectStatus(bad, CameraPriorityStatus::InvalidFocalScale,
                 "zero projection y focal scale rejected");
    bad = params;
    bad.lodPixels = 0.0;
    expectStatus(bad, CameraPriorityStatus::InvalidLodTarget,
                 "zero lodPixels rejected");
    bad = params;
    bad.lodPixels = -8.0;
    expectStatus(bad, CameraPriorityStatus::InvalidLodTarget,
                 "negative lodPixels rejected");
    bad = params;
    bad.lodPixels = std::numeric_limits<double>::quiet_NaN();
    expectStatus(bad, CameraPriorityStatus::InvalidLodTarget,
                 "NaN lodPixels rejected");
    bad = params;
    bad.lodPixels = std::numeric_limits<double>::infinity();
    expectStatus(bad, CameraPriorityStatus::InvalidLodTarget,
                 "infinite lodPixels rejected");

    // Orthographic mode supported by explicit validated matrix.
    CameraPrioritySnapshotParameters orthoParams;
    orthoParams.snapshotId = 91u;
    orthoParams.viewportWidth = 1600u;
    orthoParams.viewportHeight = 900u;
    orthoParams.projectionType = CameraProjectionType::Orthographic;
    orthoParams.projection =
        actualOrthoMatrix(16.0, 9.0, 1.0, 100.0, true);
    orthoParams.lodPixels = 8.0;
    const CameraPrioritySnapshot ortho =
        makeSnapshot(orthoParams, "valid orthographic snapshot");
    check(ortho.valid(), "orthographic snapshot valid");
    check(ortho.projectionType() == CameraProjectionType::Orthographic,
          "orthographic type preserved");
    check(nearlyEqual(ortho.orthographicWidth(), 16.0, 1e-3) &&
              nearlyEqual(ortho.orthographicHeight(), 9.0, 1e-3),
          "orthographic extents recovered");
    check(nearlyEqual(ortho.nearPlane(), 1.0, 1e-4) &&
              nearlyEqual(ortho.farPlane(), 100.0, 1e-2),
          "orthographic near/far recovered");
    check(ortho.verticalFovDegrees() == 0.0 &&
              ortho.horizontalFovDegrees() == 0.0,
          "orthographic FOV fields are zero/not applicable");
    check(nearlyEqual(ortho.focalPixelsX(), 100.0, 1e-2) &&
              nearlyEqual(ortho.focalPixelsY(), 100.0, 1e-2),
          "orthographic focal pixel scales = viewport/extent");
    bad = orthoParams;
    bad.projection[3][0] = 0.5f; // off-center unsupported
    expectStatus(bad, CameraPriorityStatus::UnsupportedProjection,
                 "off-center orthographic projection rejected");
    bad = orthoParams;
    bad.projectionType = CameraProjectionType::Perspective;
    expectStatus(bad, CameraPriorityStatus::UnsupportedProjection,
                 "orthographic matrix rejected as perspective");

    // Quantization determinism and snapshot immutability/value semantics.
    CameraPrioritySnapshotParameters q1 = params;
    CameraPrioritySnapshotParameters q2 = params;
    q2.position.x = 2.0e-5f; // below half of 1e-4 grid
    q2.lodPixels = 8.00002;  // below half of 1e-4 grid
    q2.forward.x = 1.0e-7f;  // quantizes to same normalized grid vector
    q2.forward.z = -1.0f;
    q2.right.x = 1.0f;
    q2.right.z = 1.0e-7f;
    CameraPrioritySnapshot s1;
    CameraPrioritySnapshot s2;
    CameraPriorityStatus qs1 = CameraPriorityStatus::Ok;
    CameraPriorityStatus qs2 = CameraPriorityStatus::Ok;
    check(CameraPrioritySnapshot::tryCreate(q1, s1, &qs1) &&
              CameraPrioritySnapshot::tryCreate(q2, s2, &qs2) &&
              qs1 == CameraPriorityStatus::Ok &&
              qs2 == CameraPriorityStatus::Ok,
          "quantization pair snapshots valid");
    check(snapshotFieldsEqual(s1, s2),
          "sub-grid input differences quantize to identical snapshot");
    CameraPrioritySnapshot s3 = s1;
    check(snapshotFieldsEqual(s1, s3),
          "snapshot value copy preserves all fields");
    CameraPrioritySnapshotParameters differentId = params;
    differentId.snapshotId = 78u;
    const CameraPrioritySnapshot s4 =
        makeSnapshot(differentId, "snapshot different id");
    check(s4.valid() && s4.snapshotId() == 78u &&
              nearlyEqual(s4.position().x, snapshot.position().x, 0.0) &&
              s4.frustumPlanes() == snapshot.frustumPlanes(),
          "snapshot ID is caller-supplied and independent of geometry");
}

void testAabbDistance() {
    CameraPrioritySnapshotParameters params = perspectiveParams();
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
    params.projection = actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1,
                                                1000.0, true);
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(params, "distance snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    struct DistanceCase {
        glm::vec3 min;
        glm::vec3 max;
        double expectedSquared;
        const char* label;
    };
    const DistanceCase cases[] = {
        {{2.0f, 4.0f, 6.0f}, {3.0f, 5.0f, 7.0f}, 56.0,
         "outside all axes corner distance"},
        {{2.0f, -3.0f, -7.0f}, {4.0f, -1.0f, -5.0f}, 30.0,
         "outside mixed sign bounds"},
        {{-4.0f, 2.0f, -3.0f}, {-1.0f, 5.0f, 4.0f}, 5.0,
         "closest point on +x face distance"},
        {{-1.0f, -1.0f, -1.0f}, {1.0f, 1.0f, 1.0f}, 0.0,
         "camera inside bounds distance zero"},
        {{0.0f, 0.0f, -5.0f}, {0.0f, 0.0f, -5.0f}, 25.0,
         "camera on corner-like point distance"},
        {{0.0f, 0.0f, -5.0f}, {4.0f, 2.0f, 0.0f}, 0.0,
         "camera on face/edge boundary distance zero"},
        {{-2.0e5f, 1.0e5f, -3.0e5f}, {-1.0e5f, 2.0e5f, -2.0e5f},
         1.0e10 + 1.0e10 + 4.0e10, "very large bounds distance"},
        {{3.0f, -1.0f, -2.0f}, {1.0e4f, -0.5f, -1.5f},
         9.0 + 0.25 + 2.25, "elongated non-cubic bounds distance"},
        {{-10.0f, -20.0f, -30.0f}, {-8.0f, -15.0f, -25.0f},
         64.0 + 225.0 + 625.0, "negative coordinate bounds distance"},
    };
    for (const DistanceCase& c : cases) {
        CellPriorityInput input = boxInput(c.min, c.max);
        const CellPriority result = evaluator.evaluate(input);
        check(result.valid(), "distance case valid");
        check(std::isfinite(result.squaredAabbDistance()),
              "distance finite");
        const double expected = c.expectedSquared;
        const double tolerance = std::max(1e-4, std::fabs(expected) * 1e-6);
        if (!nearlyEqual(result.squaredAabbDistance(), expected,
                         tolerance)) {
            std::fprintf(stderr, "  %s got %.9g expected %.9g\n", c.label,
                         result.squaredAabbDistance(), expected);
        }
        check(nearlyEqual(result.squaredAabbDistance(), expected,
                          tolerance),
              c.label);
        check(result.distanceBand() <= 64u,
              "distance band bounded");
    }

    // Double-intermediate stability: a coordinate difference smaller than
    // float single-precision resolution around a large value still behaves
    // consistently; repeated evaluation is exactly equal.
    CellPriorityInput large = boxInput(
        glm::vec3(1.0e7f, 1.0e7f, -1.0e7f),
        glm::vec3(1.0e7f + 4.0f, 1.0e7f + 4.0f, -1.0e7f + 4.0f));
    const CellPriority a = evaluator.evaluate(large);
    const CellPriority b = evaluator.evaluate(large);
    check(a.valid() && a == b,
          "large-bounds distance evaluation deterministic");
    check(std::isfinite(a.squaredAabbDistance()) &&
              a.squaredAabbDistance() > 0.0,
          "large-bounds distance finite positive");
}

void testDepthInterval() {
    CameraPrioritySnapshotParameters params = perspectiveParams();
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
    params.projection = actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1,
                                                1000.0, true);
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(params, "depth snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    const CellPriority front = evaluator.evaluate(
        boxInput(glm::vec3(-1.0f, -1.0f, -10.0f),
                 glm::vec3(1.0f, 1.0f, -6.0f)));
    check(front.valid(), "front depth valid");
    check(nearlyEqual(front.minCameraDepth(), 6.0, 1e-4) &&
              nearlyEqual(front.maxCameraDepth(), 10.0, 1e-4),
          "fully in front depth interval complete AABB");

    const CellPriority behind = evaluator.evaluate(
        boxInput(glm::vec3(-1.0f, -1.0f, 2.0f),
                 glm::vec3(1.0f, 1.0f, 5.0f)));
    check(behind.valid(), "behind depth still evaluated valid");
    check(nearlyEqual(behind.minCameraDepth(), -5.0, 1e-4) &&
              nearlyEqual(behind.maxCameraDepth(), -2.0, 1e-4),
          "fully behind camera negative depth interval");
    check(behind.frustumClassification() ==
              FrustumClassification::Outside,
          "behind box outside frustum (not discarded but classified)");

    const CellPriority crossing = evaluator.evaluate(
        boxInput(glm::vec3(-1.0f, -1.0f, -2.0f),
                 glm::vec3(1.0f, 1.0f, 3.0f)));
    check(nearlyEqual(crossing.minCameraDepth(), -3.0, 1e-4) &&
              nearlyEqual(crossing.maxCameraDepth(), 2.0, 1e-4),
          "box crossing camera plane depth interval");

    const CellPriority nearCrossing = evaluator.evaluate(
        boxInput(glm::vec3(-0.2f, -0.2f, -0.5f),
                 glm::vec3(0.2f, 0.2f, -0.05f)));
    check(nearlyEqual(nearCrossing.minCameraDepth(), 0.05, 1e-4) &&
              nearlyEqual(nearCrossing.maxCameraDepth(), 0.5, 1e-4),
          "box crossing near plane depth interval");

    // Oblique camera direction: use explicit normalized forward not aligned
    // with axes and verify full support calculation.
    CameraPrioritySnapshotParameters obliqueParams = params;
    obliqueParams.forward = direction(1.0, 2.0, -3.0);
    const glm::vec3 upCandidate(0.0f, 1.0f, 0.0f);
    const glm::vec3 rightOblique = glm::normalize(glm::cross(
        obliqueParams.forward, upCandidate));
    const glm::vec3 upOblique =
        glm::normalize(glm::cross(rightOblique, obliqueParams.forward));
    obliqueParams.right = rightOblique;
    obliqueParams.up = upOblique;
    const CameraPrioritySnapshot obliqueSnapshot =
        makeSnapshot(obliqueParams, "oblique snapshot");
    const CameraPriorityEvaluator obliqueEval(obliqueSnapshot);
    const glm::vec3 bmin(-2.0f, 1.0f, -5.0f);
    const glm::vec3 bmax(4.0f, 3.5f, -1.0f);
    const CellPriority oblique =
        obliqueEval.evaluate(boxInput(bmin, bmax));
    const glm::dvec3 center =
        0.5 * (glm::dvec3(bmin) + glm::dvec3(bmax));
    const glm::dvec3 half =
        0.5 * (glm::dvec3(bmax) - glm::dvec3(bmin));
    const glm::dvec3 fwd = obliqueSnapshot.forward();
    const double centerDepth = glm::dot(center, fwd);
    const double extent = std::fabs(fwd.x) * half.x +
                          std::fabs(fwd.y) * half.y +
                          std::fabs(fwd.z) * half.z;
    check(nearlyEqual(oblique.minCameraDepth(), centerDepth - extent, 1e-4) &&
              nearlyEqual(oblique.maxCameraDepth(), centerDepth + extent,
                          1e-4),
          "oblique non-cubic complete AABB depth support");

    const CellPriority huge = evaluator.evaluate(
        boxInput(glm::vec3(-1.0e5f, -1.0e5f, -2.0e5f),
                 glm::vec3(1.0e5f, 1.0e5f, 1.0e5f)));
    check(huge.valid() && std::isfinite(huge.minCameraDepth()) &&
              std::isfinite(huge.maxCameraDepth()) &&
              huge.minCameraDepth() <= huge.maxCameraDepth(),
          "very large AABB depth interval finite and ordered");
}

void testFrustumClassification() {
    CameraPrioritySnapshotParameters params = perspectiveParams();
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
    params.projection = actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 1.0,
                                                100.0, true);
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(params, "frustum snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    const auto classify = [&](const glm::vec3& mn, const glm::vec3& mx) {
        return evaluator.evaluate(boxInput(mn, mx)).frustumClassification();
    };
    check(classify(glm::vec3(-0.5f, -0.5f, -10.5f),
                   glm::vec3(0.5f, 0.5f, -9.5f)) ==
              FrustumClassification::Inside,
          "fully inside box");
    check(classify(glm::vec3(-100.0f, -1.0f, -12.0f),
                   glm::vec3(-99.0f, 1.0f, -8.0f)) ==
              FrustumClassification::Outside,
          "outside left plane");
    check(classify(glm::vec3(99.0f, -1.0f, -12.0f),
                   glm::vec3(100.0f, 1.0f, -8.0f)) ==
              FrustumClassification::Outside,
          "outside right plane");
    check(classify(glm::vec3(-1.0f, 99.0f, -12.0f),
                   glm::vec3(1.0f, 100.0f, -8.0f)) ==
              FrustumClassification::Outside,
          "outside top/bottom positive-y plane");
    check(classify(glm::vec3(-1.0f, -100.0f, -12.0f),
                   glm::vec3(1.0f, -99.0f, -8.0f)) ==
              FrustumClassification::Outside,
          "outside top/bottom negative-y plane");
    check(classify(glm::vec3(-0.05f, -0.05f, -0.5f),
                   glm::vec3(0.05f, 0.05f, -0.2f)) ==
              FrustumClassification::Outside,
          "outside near plane (closer than near clip)");
    check(classify(glm::vec3(-1.0f, -1.0f, -200.0f),
                   glm::vec3(1.0f, 1.0f, -150.0f)) ==
              FrustumClassification::Outside,
          "outside far plane");

    // Intersecting and touching each of the six planes using the snapshot's
    // normalized inward planes and a small box placed on the plane.
    const glm::dvec3 insideCenter(0.0, 0.0, -10.0);
    const glm::dvec3 half(0.25, 0.25, 0.25);
    const auto makeBoxAt = [&](const glm::dvec3& center) {
        return boxInput(glm::vec3(center - half), glm::vec3(center + half));
    };
    for (std::size_t i = 0; i < snapshot.frustumPlanes().size(); ++i) {
        const glm::dvec4& plane = snapshot.frustumPlanes()[i];
        const glm::dvec3 normal(plane.x, plane.y, plane.z);
        const double centerDistance = glm::dot(normal, insideCenter) + plane.w;
        const double radius = std::fabs(plane.x) * half.x +
                              std::fabs(plane.y) * half.y +
                              std::fabs(plane.z) * half.z;
        // Put the box center exactly on the plane: box straddles it.
        const glm::dvec3 onPlane = insideCenter - normal * centerDistance;
        const CellPriority intersecting =
            evaluator.evaluate(makeBoxAt(onPlane));
        check(intersecting.frustumClassification() ==
                  FrustumClassification::Intersecting,
              "intersecting each frustum plane");

        // Touching: move outward until the box's near face touches the plane
        // (max signed distance exactly zero). Must never classify Outside.
        const double maxDistance = centerDistance + radius;
        const glm::dvec3 touching = insideCenter - normal * maxDistance;
        const CellPriority touchingResult =
            evaluator.evaluate(makeBoxAt(touching));
        check(touchingResult.frustumClassification() !=
                  FrustumClassification::Outside,
              "touching each frustum plane is never Outside");
        check(touchingResult.frustumClassification() ==
                  FrustumClassification::Intersecting,
              "touching each frustum plane is Intersecting");
    }

    // Intersecting multiple planes at once (box in a frustum corner).
    check(classify(glm::vec3(-20.0f, -15.0f, -20.0f),
                   glm::vec3(-10.0f, -10.0f, -10.0f)) ==
              FrustumClassification::Intersecting,
          "box intersecting multiple side/near planes remains Intersecting");
    // Camera inside AABB and very large box.
    check(classify(glm::vec3(-2.0f, -2.0f, -2.0f),
                   glm::vec3(2.0f, 2.0f, 2.0f)) !=
              FrustumClassification::Outside,
          "camera-inside AABB not Outside");
    {
        const FrustumClassification hugeClassification =
            classify(glm::vec3(-1000.0f, -1000.0f, -1000.0f),
                     glm::vec3(1000.0f, 1000.0f, 1000.0f));
        check(hugeClassification != FrustumClassification::Outside,
              "very large AABB is never Outside");
    }
    // Non-cubic / negative coordinates inside.
    check(classify(glm::vec3(-7.0f, -2.0f, -20.0f),
                   glm::vec3(-4.0f, 1.5f, -17.0f)) ==
              FrustumClassification::Inside,
          "non-cubic negative-coordinate box inside");

    // Tolerance boundary: just outside a plane by less than tolerance is
    // conservative Intersecting; far beyond tolerance is Outside.
    {
        const glm::dvec4& rightPlane = snapshot.frustumPlanes()[1];
        const glm::dvec3 n(rightPlane.x, rightPlane.y, rightPlane.z);
        const double cDist = glm::dot(n, insideCenter) + rightPlane.w;
        const double radius = std::fabs(n.x) * half.x +
                              std::fabs(n.y) * half.y +
                              std::fabs(n.z) * half.z;
        const double currentMax = cDist + radius;
        const double tol = CameraPrioritySnapshot::kFrustumTolerance;
        const glm::dvec3 slightlyOut =
            insideCenter - n * (currentMax + tol * 0.5);
        const glm::dvec3 clearlyOut =
            insideCenter - n * (currentMax + tol * 20.0);
        check(evaluator.evaluate(makeBoxAt(slightlyOut))
                      .frustumClassification() !=
                  FrustumClassification::Outside,
              "within-tolerance outside remains conservatively Intersecting");
        check(evaluator.evaluate(makeBoxAt(clearlyOut))
                      .frustumClassification() ==
                  FrustumClassification::Outside,
              "beyond-tolerance outside classifies Outside");
    }
    (void)classify;
}

void testProjectedFootprintAndLod() {
    CameraPrioritySnapshotParameters params = perspectiveParams();
    params.position = glm::vec3(0.0f, 0.0f, 0.0f);
    params.projection = actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1,
                                                1000.0, true);
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(params, "footprint snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    const CellPriority nearBox = evaluator.evaluate(
        boxInput(glm::vec3(-0.5f, -0.5f, -11.5f),
                 glm::vec3(0.5f, 0.5f, -10.5f)));
    const CellPriority farBox = evaluator.evaluate(
        boxInput(glm::vec3(-0.5f, -0.5f, -101.5f),
                 glm::vec3(0.5f, 0.5f, -100.5f)));
    check(nearBox.valid() && farBox.valid(), "near/far footprints valid");
    check(nearBox.projectedPixelFootprint() > 0.0 &&
              farBox.projectedPixelFootprint() > 0.0,
          "near/far footprints positive");
    check(nearBox.projectedPixelFootprint() >
              farBox.projectedPixelFootprint(),
          "near box footprint larger than far box");
    // Expected projected extent for the near cube using corner projection.
    {
        const double depth = 10.5;
        const double expected =
            2.0 * (0.5 / depth) * snapshot.focalPixelsX();
        check(nearlyEqual(nearBox.projectedPixelFootprint(), expected, 0.05),
              "near box footprint matches corner projection");
    }

    const CellPriority smallBox = evaluator.evaluate(
        boxInput(glm::vec3(-0.1f, -0.1f, -10.1f),
                 glm::vec3(0.1f, 0.1f, -9.9f)));
    const CellPriority largeBox = evaluator.evaluate(
        boxInput(glm::vec3(-1.0f, -1.0f, -11.0f),
                 glm::vec3(1.0f, 1.0f, -9.0f)));
    check(largeBox.projectedPixelFootprint() >=
              smallBox.projectedPixelFootprint(),
          "larger box footprint >= smaller box footprint");

    const double maxProjected = snapshot.maxProjectedPixels();
    const CellPriority insideCamera = evaluator.evaluate(
        boxInput(glm::vec3(-1.0f, -1.0f, -1.0f),
                 glm::vec3(1.0f, 1.0f, 1.0f)));
    check(nearlyEqual(insideCamera.projectedPixelFootprint(), maxProjected,
                      1e-6),
          "camera-inside AABB returns conservative maximum footprint");

    const CellPriority crossingCamera = evaluator.evaluate(
        boxInput(glm::vec3(-0.5f, -0.5f, -1.0f),
                 glm::vec3(0.5f, 0.5f, 2.0f)));
    check(nearlyEqual(crossingCamera.projectedPixelFootprint(), maxProjected,
                      1e-6),
          "camera-plane crossing returns conservative maximum footprint");

    const CellPriority crossingNear = evaluator.evaluate(
        boxInput(glm::vec3(-0.5f, -0.5f, -2.0f),
                 glm::vec3(0.5f, 0.5f, -0.05f)));
    check(nearlyEqual(crossingNear.projectedPixelFootprint(), maxProjected,
                      1e-6),
          "near-plane crossing returns conservative maximum footprint");

    const CellPriority hugeBox = evaluator.evaluate(
        boxInput(glm::vec3(-500.0f, -500.0f, -501.0f),
                 glm::vec3(500.0f, 500.0f, -5.0f)));
    check(hugeBox.projectedPixelFootprint() <= maxProjected + 1e-6 &&
              hugeBox.projectedPixelFootprint() > 0.0,
          "very large AABB footprint capped at conservative maximum");

    const CellPriority elongated = evaluator.evaluate(
        boxInput(glm::vec3(-10.0f, -0.1f, -11.0f),
                 glm::vec3(10.0f, 0.1f, -9.0f)));
    check(elongated.projectedPixelFootprint() >=
              largeBox.projectedPixelFootprint(),
          "elongated box conservative footprint covers long extent");

    // Viewport resolution doubles focal scales/footprint for same snapshot
    // geometry/FOV.
    CameraPrioritySnapshotParameters highRes = params;
    highRes.viewportWidth = 2560u;
    highRes.viewportHeight = 1440u;
    highRes.projection =
        actualPerspectiveMatrix(60.0, 2560.0 / 1440.0, 0.1, 1000.0, true);
    const CameraPrioritySnapshot highResSnapshot =
        makeSnapshot(highRes, "high resolution snapshot");
    const CameraPriorityEvaluator highResEval(highResSnapshot);
    const CellPriority highResBox = highResEval.evaluate(
        boxInput(glm::vec3(-0.5f, -0.5f, -11.5f),
                 glm::vec3(0.5f, 0.5f, -10.5f)));
    check(nearlyEqual(highResBox.projectedPixelFootprint(),
                      2.0 * nearBox.projectedPixelFootprint(), 0.2),
          "double resolution doubles projected pixel footprint");
    check(highResSnapshot.focalPixelsX() >
              1.9 * snapshot.focalPixelsX(),
          "resolution increases focal pixel scales");

    // Narrower FOV increases footprint.
    CameraPrioritySnapshotParameters narrow = params;
    narrow.projection =
        actualPerspectiveMatrix(30.0, 1280.0 / 720.0, 0.1, 1000.0, true);
    const CameraPrioritySnapshot narrowSnapshot =
        makeSnapshot(narrow, "narrow FOV snapshot");
    const CellPriority narrowBox =
        CameraPriorityEvaluator(narrowSnapshot)
            .evaluate(boxInput(glm::vec3(-0.5f, -0.5f, -11.5f),
                               glm::vec3(0.5f, 0.5f, -10.5f)));
    check(narrowBox.projectedPixelFootprint() >
              nearBox.projectedPixelFootprint(),
          "narrower FOV increases projected footprint");

    // Different aspect ratio (portrait) remains valid and finite.
    CameraPrioritySnapshotParameters portrait = params;
    portrait.viewportWidth = 720u;
    portrait.viewportHeight = 1280u;
    portrait.projection =
        actualPerspectiveMatrix(60.0, 720.0 / 1280.0, 0.1, 1000.0, true);
    const CameraPrioritySnapshot portraitSnapshot =
        makeSnapshot(portrait, "portrait snapshot");
    check(portraitSnapshot.valid(), "portrait aspect snapshot valid");
    const CellPriority portraitBox =
        CameraPriorityEvaluator(portraitSnapshot)
            .evaluate(boxInput(glm::vec3(-0.5f, -0.5f, -11.5f),
                               glm::vec3(0.5f, 0.5f, -10.5f)));
    check(portraitBox.valid() &&
              portraitBox.projectedPixelFootprint() > 0.0 &&
              std::isfinite(portraitBox.projectedPixelFootprint()),
          "portrait aspect footprint finite positive");

    // Orthographic footprint is viewport/extent-based and depth-independent.
    CameraPrioritySnapshotParameters orthoParams;
    orthoParams.viewportWidth = 1600u;
    orthoParams.viewportHeight = 900u;
    orthoParams.projectionType = CameraProjectionType::Orthographic;
    orthoParams.projection =
        actualOrthoMatrix(16.0, 9.0, 1.0, 100.0, true);
    const CameraPrioritySnapshot orthoSnapshot =
        makeSnapshot(orthoParams, "footprint orthographic snapshot");
    const CameraPriorityEvaluator orthoEval(orthoSnapshot);
    const CellPriority orthoNear = orthoEval.evaluate(
        boxInput(glm::vec3(-1.0f, -0.5f, -12.0f),
                 glm::vec3(1.0f, 0.5f, -10.0f)));
    const CellPriority orthoFar = orthoEval.evaluate(
        boxInput(glm::vec3(-1.0f, -0.5f, -80.0f),
                 glm::vec3(1.0f, 0.5f, -78.0f)));
    check(nearlyEqual(orthoNear.projectedPixelFootprint(), 200.0, 1e-2),
          "orthographic width footprint = 2 * extent * 100 px/unit");
    check(nearlyEqual(orthoNear.projectedPixelFootprint(),
                      orthoFar.projectedPixelFootprint(), 1e-2),
          "orthographic footprint independent of depth");
    const CellPriority orthoHuge = orthoEval.evaluate(
        boxInput(glm::vec3(-100.0f, -100.0f, -100.0f),
                 glm::vec3(100.0f, 100.0f, 100.0f)));
    check(nearlyEqual(orthoHuge.projectedPixelFootprint(),
                      orthoSnapshot.maxProjectedPixels(), 1e-6),
          "orthographic huge/inside footprint capped at maximum");

    // Detail deficit: no-deficit small cell gets worst detail band and zero
    // screen-space error with the default 8-pixel target.
    CellPriorityInput noDeficit = boxInput(
        glm::vec3(-0.01f, -0.01f, -10.01f),
        glm::vec3(0.01f, 0.01f, -9.99f));
    noDeficit.currentEdgeLength = 1.0;
    noDeficit.desiredEdgeLength = 1.0;
    noDeficit.lodTargetScale = 1.0;
    const CellPriority noDeficitResult = evaluator.evaluate(noDeficit);
    check(noDeficitResult.valid() &&
              nearlyEqual(noDeficitResult.targetPixelSize(), 8.0, 1e-9) &&
              nearlyEqual(noDeficitResult.detailDeficitRatio(), 1.0, 1e-9) &&
              noDeficitResult.detailDeficitBand() ==
                  CameraPriorityEvaluator::kDetailBandMax &&
              nearlyEqual(noDeficitResult.screenSpaceErrorPixels(), 0.0,
                          1e-9),
          "no-deficit cell gets worst detail band and zero screen error");

    CellPriorityInput deficitBase = noDeficit;
    CellPriorityInput deficit1 = deficitBase;
    deficit1.currentEdgeLength = 2.0;
    deficit1.desiredEdgeLength = 1.0;
    const CellPriority r1 = evaluator.evaluate(deficit1);
    CellPriorityInput deficit2 = deficitBase;
    deficit2.currentEdgeLength = 4.0;
    deficit2.desiredEdgeLength = 1.0;
    const CellPriority r2 = evaluator.evaluate(deficit2);
    check(r1.detailDeficitRatio() > noDeficitResult.detailDeficitRatio() &&
              r2.detailDeficitRatio() > r1.detailDeficitRatio(),
          "edge deficit ratio monotonic");
    check(r2.detailDeficitBand() < r1.detailDeficitBand() &&
              r1.detailDeficitBand() < noDeficitResult.detailDeficitBand(),
          "more detail deficit yields strictly smaller detail band");
    check(r2 < r1 && r1 < noDeficitResult,
          "higher detail deficit sorts earlier when other keys equal");

    // Footprint deficit: same edges, bigger projected box yields more deficit
    // and earlier priority with identical work identity.
    CellPriorityInput footprintSmall = boxInput(
        glm::vec3(-0.1f, -0.1f, -10.1f),
        glm::vec3(0.1f, 0.1f, -9.9f));
    footprintSmall.currentEdgeLength = 1.0;
    footprintSmall.desiredEdgeLength = 1.0;
    CellPriorityInput footprintLarge = boxInput(
        glm::vec3(-1.0f, -1.0f, -11.0f),
        glm::vec3(1.0f, 1.0f, -9.0f));
    footprintLarge.currentEdgeLength = 1.0;
    footprintLarge.desiredEdgeLength = 1.0;
    const CellPriority smallDeficitResult =
        evaluator.evaluate(footprintSmall);
    const CellPriority largeDeficitResult =
        evaluator.evaluate(footprintLarge);
    check(largeDeficitResult.projectedPixelFootprint() >
              smallDeficitResult.projectedPixelFootprint() &&
              largeDeficitResult.detailDeficitBand() <=
                  smallDeficitResult.detailDeficitBand(),
          "larger projected footprint increases/keeps detail band urgency");

    // Water layer scale 0.25 yields finer target pixels and higher priority
    // than solid scale 1.0 for identical geometry/deficit.
    CellPriorityInput solid = boxInput(
        glm::vec3(-0.5f, -0.5f, -10.5f),
        glm::vec3(0.5f, 0.5f, -9.5f));
    solid.currentEdgeLength = 1.0;
    solid.desiredEdgeLength = 1.0;
    solid.lodTargetScale = 1.0;
    CellPriorityInput water = solid;
    water.lodTargetScale = 0.25;
    const CellPriority solidResult = evaluator.evaluate(solid);
    const CellPriority waterResult = evaluator.evaluate(water);
    check(nearlyEqual(solidResult.targetPixelSize(), 8.0, 1e-9) &&
              nearlyEqual(waterResult.targetPixelSize(), 2.0, 1e-9),
          "water layer 0.25 scale preserves raymarch water target");
    check(waterResult.detailDeficitBand() <
              solidResult.detailDeficitBand() &&
              waterResult.screenSpaceErrorPixels() >=
                  solidResult.screenSpaceErrorPixels(),
          "water finer target increases deficit/priority");
    check(waterResult < solidResult,
          "water target prioritizes before equivalent solid cell");

    // Custom snapshot LOD pixel target still defaults/preserves semantics.
    CameraPrioritySnapshotParameters lodParams = params;
    lodParams.lodPixels = 4.0;
    const CameraPrioritySnapshot lodSnapshot =
        makeSnapshot(lodParams, "custom lodPixels snapshot");
    check(nearlyEqual(lodSnapshot.lodPixels(), 4.0, 1e-9),
          "snapshot preserves custom lodPixels");
    const CellPriority customTarget =
        CameraPriorityEvaluator(lodSnapshot).evaluate(noDeficit);
    check(nearlyEqual(customTarget.targetPixelSize(), 4.0, 1e-9),
          "cell target pixel size uses snapshot lodPixels * layer scale");
}

void testReadinessAndPriorityOrdering() {
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(perspectiveParams(), "ordering snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    // Every readiness category is representable with matching band.
    CellPriorityInput base = boxInput(glm::vec3(-0.5f, -0.5f, -10.5f),
                                        glm::vec3(0.5f, 0.5f, -9.5f));
    base.currentEdgeLength = 1.0;
    base.desiredEdgeLength = 4.0; // no edge deficit
    base.lodTargetScale = 1000.0; // huge target -> no footprint deficit
    std::vector<CellPriority> byReadiness;
    for (int i = 0; i <= static_cast<int>(CellReadiness::CapPruned); ++i) {
        CellPriorityInput input = base;
        input.readiness = static_cast<CellReadiness>(i);
        input.workId = 100u + static_cast<std::uint64_t>(i);
        const CellPriority result = evaluator.evaluate(input);
        check(result.valid(), "readiness category valid");
        check(result.readiness() == input.readiness &&
                  result.readinessBand() == static_cast<std::uint32_t>(i),
              "readiness category/band matches explicit input");
        check(result.visibilityBand() ==
                  static_cast<std::uint32_t>(
                      FrustumClassification::Inside),
              "readiness base cells inside");
        check(result.detailDeficitBand() ==
                  CameraPriorityEvaluator::kDetailBandMax,
              "readiness comparison has no detail deficit");
        byReadiness.push_back(result);
    }
    for (std::size_t i = 1; i < byReadiness.size(); ++i) {
        check(byReadiness[i - 1] < byReadiness[i],
              "lower readiness band has higher priority");
    }
    // Invalid readiness enum value.
    CellPriorityInput badReadiness = base;
    badReadiness.readiness = static_cast<CellReadiness>(200);
    const CellPriority invalidReadiness = evaluator.evaluate(badReadiness);
    check(!invalidReadiness.valid() &&
              invalidReadiness.status() ==
                  CameraPriorityStatus::InvalidReadiness,
          "invalid readiness enum rejected deterministically");

    // Visibility dominates detail/distance: Inside no-deficit beats Outside
    // huge deficit.
    CellPriorityInput inside = base;
    inside.boundsMin = glm::vec3(-0.5f, -0.5f, -10.5f);
    inside.boundsMax = glm::vec3(0.5f, 0.5f, -9.5f);
    inside.workId = 1u;
    inside.currentEdgeLength = 4.0;
    inside.desiredEdgeLength = 1.0; // huge deficit
    CellPriorityInput outside = inside;
    outside.boundsMin = glm::vec3(50.0f, 50.0f, -10.5f);
    outside.boundsMax = glm::vec3(50.5f, 50.5f, -9.5f);
    outside.currentEdgeLength = 1.0;
    outside.desiredEdgeLength = 1.0;
    outside.workId = 0u;
    const CellPriority insideResult = evaluator.evaluate(inside);
    const CellPriority outsideResult = evaluator.evaluate(outside);
    check(insideResult.frustumClassification() ==
                  FrustumClassification::Inside &&
              outsideResult.frustumClassification() ==
                  FrustumClassification::Outside,
          "visibility test classifications");
    check(insideResult.visibilityBand() < outsideResult.visibilityBand(),
          "visibility bands ordered Inside < Intersecting < Outside");
    check(insideResult < outsideResult,
          "visibility tier dominates detail/distance ordering");

    // Detail band dominates distance: two Outside boxes equal visibility,
    // detail deficit A > B despite A farther.
    CellPriorityInput detailA = inside;
    detailA.boundsMin = glm::vec3(100.0f, 100.0f, -10.5f);
    detailA.boundsMax = glm::vec3(100.5f, 100.5f, -9.5f);
    detailA.currentEdgeLength = 8.0;
    detailA.desiredEdgeLength = 1.0;
    detailA.workId = 5u;
    CellPriorityInput detailB = detailA;
    detailB.boundsMin = glm::vec3(45.0f, 45.0f, -10.5f);
    detailB.boundsMax = glm::vec3(45.5f, 45.5f, -9.5f);
    detailB.currentEdgeLength = 1.0;
    detailB.desiredEdgeLength = 1.0;
    detailB.workId = 4u;
    const CellPriority da = evaluator.evaluate(detailA);
    const CellPriority db = evaluator.evaluate(detailB);
    check(da.visibilityBand() == db.visibilityBand() &&
              da.detailDeficitBand() < db.detailDeficitBand(),
          "detail deficit bands differ as expected");
    check(da < db, "detail deficit band dominates distance");

    // Exact AABB distance precedes depth and later tie-breakers when earlier
    // fields equal. Use huge LOD target and no edge deficit so detail band is
    // equal; boxes Outside so visibility equal; compare distance.
    CellPriorityInput nearer = base;
    nearer.lodTargetScale = 1000.0;
    nearer.desiredEdgeLength = 4.0;
    nearer.workId = 9u;
    nearer.boundsMin = glm::vec3(50.0f, 0.0f, -10.5f);
    nearer.boundsMax = glm::vec3(50.5f, 0.5f, -9.5f);
    CellPriorityInput farther = nearer;
    farther.boundsMin = glm::vec3(80.0f, 0.0f, -10.5f);
    farther.boundsMax = glm::vec3(80.5f, 0.5f, -9.5f);
    farther.workId = 0u;
    const CellPriority nearerResult = evaluator.evaluate(nearer);
    const CellPriority fartherResult = evaluator.evaluate(farther);
    check(nearerResult.visibilityBand() == fartherResult.visibilityBand() &&
              nearerResult.detailDeficitBand() ==
                  fartherResult.detailDeficitBand() &&
              nearerResult.squaredAabbDistance() <
                  fartherResult.squaredAabbDistance(),
          "distance comparison setup");
    check(nearerResult < fartherResult,
          "exact AABB distance orders before depth/IDs");

    // Same exact squared distance, different depth: smaller minDepth first.
    CellPriorityInput depthA = base;
    depthA.lodTargetScale = 1000.0;
    depthA.desiredEdgeLength = 4.0;
    depthA.boundsMin = depthA.boundsMax = glm::vec3(0.0f, 0.0f, -10.0f);
    depthA.workId = 9u;
    CellPriorityInput depthB = depthA;
    depthB.boundsMin = depthB.boundsMax = glm::vec3(6.0f, 0.0f, -8.0f);
    depthB.workId = 0u;
    const CellPriority dA = evaluator.evaluate(depthA);
    const CellPriority dB = evaluator.evaluate(depthB);
    check(nearlyEqual(dA.squaredAabbDistance(), 100.0, 1e-4) &&
              nearlyEqual(dB.squaredAabbDistance(), 100.0, 1e-4) &&
              dA.minCameraDepth() > dB.minCameraDepth(),
          "depth tie setup equal squared distance");
    check(dB < dA,
          "smaller min camera depth orders before work ID when distance ties");

    // Fairness bucket descending.
    CellPriorityInput fair = base;
    fair.lodTargetScale = 1000.0;
    fair.desiredEdgeLength = 4.0;
    fair.workId = 3u;
    CellPriorityInput fairOld = fair;
    CellPriorityInput fairNew = fair;
    fairOld.fairnessAgeBucket = 7u;
    fairNew.fairnessAgeBucket = 2u;
    const CellPriority rOld = evaluator.evaluate(fairOld);
    const CellPriority rNew = evaluator.evaluate(fairNew);
    check(rOld < rNew,
          "larger fairness-age bucket is processed first");

    // Canonical Morton ancestor-first / sibling tie-breaking, then layer, then
    // work ID, then snapshot ID.
    MortonCode root = MortonCode::root();
    MortonCode c0, c1, c00, c01;
    check(MortonCode::tryFromOctants(std::array<std::uint8_t, 1>{0u}, c0) &&
              MortonCode::tryFromOctants(std::array<std::uint8_t, 1>{1u},
                                         c1) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 2>{0u, 0u}, c00) &&
              MortonCode::tryFromOctants(
                  std::array<std::uint8_t, 2>{0u, 1u}, c01),
          "Morton ordering test codes");
    CellPriorityInput mor = base;
    mor.lodTargetScale = 1000.0;
    mor.desiredEdgeLength = 4.0;
    mor.layerId = 3u;
    mor.workId = 1u;
    mor.morton = root;
    CellPriorityInput morC0 = mor;
    morC0.morton = c0;
    CellPriorityInput morC1 = mor;
    morC1.morton = c1;
    CellPriorityInput morC00 = mor;
    morC00.morton = c00;
    morC00.layerId = 0u;
    const CellPriority mr = evaluator.evaluate(mor);
    const CellPriority mc0 = evaluator.evaluate(morC0);
    const CellPriority mc1 = evaluator.evaluate(morC1);
    const CellPriority mc00 = evaluator.evaluate(morC00);
    check(mr < mc0 && mc0 < mc00 && mc00 < mc1,
          "canonical Morton ancestor-first ordering used in tie-break");
    CellPriorityInput layerLow = mor;
    layerLow.morton = c1;
    layerLow.layerId = 1u;
    layerLow.workId = 99u;
    const CellPriority ml = evaluator.evaluate(layerLow);
    check(ml < mc1,
          "layer ID orders after Morton and before work ID");
    CellPriorityInput workLow = morC1;
    workLow.workId = 0u;
    const CellPriority mw = evaluator.evaluate(workLow);
    check(mw < mc1, "work ID orders after layer ID");

    CameraPrioritySnapshotParameters otherId = perspectiveParams();
    otherId.snapshotId = 78u;
    otherId.position = glm::vec3(10.0f, 20.0f, 30.0f);
    otherId.projection =
        actualPerspectiveMatrix(60.0, 1280.0 / 720.0, 0.1, 8092.0, true);
    const CameraPrioritySnapshot snapshot2 =
        makeSnapshot(otherId, "ordering snapshot 2");
    const CameraPriorityEvaluator evaluator2(snapshot2);
    const CellPriority snapshotHigher = evaluator.evaluate(mor);
    const CellPriority snapshotLowerId = evaluator2.evaluate(mor);
    check(snapshotHigher.valid() && snapshotLowerId.valid() &&
              snapshotHigher.snapshotId() < snapshotLowerId.snapshotId(),
          "snapshot ID setup");
    // Geometry differs because position differs; snapshot ID only reached
    // when all earlier keys equal. Use two snapshots with same geometry/id
    // difference via same params but different IDs.
    CameraPrioritySnapshotParameters sameGeomDifferentId = perspectiveParams();
    sameGeomDifferentId.snapshotId = 99u;
    const CameraPrioritySnapshot snapshot99 =
        makeSnapshot(sameGeomDifferentId, "ordering snapshot 99");
    const CameraPrioritySnapshot snapshot77 =
        makeSnapshot(perspectiveParams(), "ordering snapshot 77");
    const CellPriority p99 =
        CameraPriorityEvaluator(snapshot99).evaluate(mor);
    const CellPriority p77 =
        CameraPriorityEvaluator(snapshot77).evaluate(mor);
    check(p77 < p99,
          "snapshot ID is final deterministic tie-break");

    // Invalid input diagnostics and deterministic lowest-priority behavior.
    CellPriorityInput invalidBounds = base;
    invalidBounds.boundsMin.x = std::numeric_limits<float>::quiet_NaN();
    const CellPriority invNan = evaluator.evaluate(invalidBounds);
    check(!invNan.valid() &&
              invNan.status() == CameraPriorityStatus::NonFiniteBounds,
          "NaN bounds rejected");
    CellPriorityInput inverted = base;
    inverted.boundsMin = glm::vec3(2.0f, 0.0f, 0.0f);
    inverted.boundsMax = glm::vec3(1.0f, 1.0f, 1.0f);
    const CellPriority invInverted = evaluator.evaluate(inverted);
    check(!invInverted.valid() &&
              invInverted.status() == CameraPriorityStatus::InvertedBounds,
          "inverted bounds rejected");
    CellPriorityInput badEdge = base;
    badEdge.currentEdgeLength = 0.0;
    const CellPriority invEdge = evaluator.evaluate(badEdge);
    check(!invEdge.valid() &&
              invEdge.status() == CameraPriorityStatus::InvalidDetail,
          "zero current edge rejected");
    badEdge = base;
    badEdge.desiredEdgeLength = -1.0;
    check(!evaluator.evaluate(badEdge).valid() &&
              evaluator.evaluate(badEdge).status() ==
                  CameraPriorityStatus::InvalidDetail,
          "negative desired edge rejected");
    badEdge = base;
    badEdge.lodTargetScale = 0.0;
    check(!evaluator.evaluate(badEdge).valid() &&
              evaluator.evaluate(badEdge).status() ==
                  CameraPriorityStatus::InvalidLodScale,
          "zero layer LOD scale rejected");
    badEdge = base;
    badEdge.lodTargetScale = std::numeric_limits<double>::infinity();
    check(!evaluator.evaluate(badEdge).valid() &&
              evaluator.evaluate(badEdge).status() ==
                  CameraPriorityStatus::InvalidLodScale,
          "infinite layer LOD scale rejected");
    CellPriorityInput badLayer = base;
    badLayer.layerId = CellPriorityInput::kInvalidLayerId;
    check(!evaluator.evaluate(badLayer).valid() &&
              evaluator.evaluate(badLayer).status() ==
                  CameraPriorityStatus::InvalidLayerId,
          "invalid layer ID rejected");
    CellPriorityInput badWork = base;
    badWork.workId = CellPriorityInput::kInvalidWorkId;
    check(!evaluator.evaluate(badWork).valid() &&
              evaluator.evaluate(badWork).status() ==
                  CameraPriorityStatus::InvalidWorkId,
          "invalid work ID rejected");
    CameraPrioritySnapshot invalidSnapshot;
    const CellPriority invSnap =
        CameraPriorityEvaluator(invalidSnapshot).evaluate(base);
    check(!invSnap.valid() &&
              invSnap.status() == CameraPriorityStatus::InvalidSnapshot,
          "evaluating with invalid snapshot returns InvalidSnapshot");

    // Valid results always precede invalid results even if invalid has low
    // IDs; repeated sorting deterministic.
    std::vector<CellPriority> mixed = {invNan, insideResult,
                                       invInverted, outsideResult,
                                       invEdge};
    std::vector<CellPriority> sortedForward = mixed;
    std::sort(sortedForward.begin(), sortedForward.end());
    std::vector<CellPriority> sortedBackward = mixed;
    std::reverse(sortedBackward.begin(), sortedBackward.end());
    std::sort(sortedBackward.begin(), sortedBackward.end());
    check(sortedForward == sortedBackward,
          "sorting invalid/valid mixed list deterministic");
    bool seenInvalid = false;
    for (const CellPriority& entry : sortedForward) {
        if (!entry.valid()) seenInvalid = true;
        check(!(entry.valid() && seenInvalid),
              "valid result never sorts after invalid result");
    }
    const CellPriority repeated = evaluator.evaluate(base);
    check(repeated == evaluator.evaluate(base),
          "identical input repeated evaluation is value-equal");
}

void testComparatorInvariants() {
    const CameraPrioritySnapshot snapshot =
        makeSnapshot(perspectiveParams(), "comparator snapshot");
    const CameraPriorityEvaluator evaluator(snapshot);

    std::mt19937 rng(0x5eed1234u);
    std::uniform_real_distribution<float> coordinate(-20.0f, 20.0f);
    std::uniform_real_distribution<float> halfExtent(0.0f, 3.0f);
    std::uniform_int_distribution<int> readinessDist(
        0, static_cast<int>(CellReadiness::CapPruned));
    std::uniform_int_distribution<int> fairnessDist(0, 5);
    std::uniform_int_distribution<int> layerDist(0, 4);
    std::uniform_real_distribution<double> edgeDist(0.5, 8.0);

    std::vector<CellPriority> results;
    results.reserve(80);
    for (int i = 0; i < 70; ++i) {
        CellPriorityInput input;
        const glm::vec3 center(coordinate(rng), coordinate(rng),
                               coordinate(rng));
        const glm::vec3 half(halfExtent(rng), halfExtent(rng),
                             halfExtent(rng));
        input.boundsMin = center - half;
        input.boundsMax = center + half;
        input.layerId = static_cast<std::uint32_t>(layerDist(rng));
        input.workId = 1000u + static_cast<std::uint64_t>(i);
        input.currentEdgeLength = edgeDist(rng);
        input.desiredEdgeLength = edgeDist(rng);
        input.readiness =
            static_cast<CellReadiness>(readinessDist(rng));
        input.lodTargetScale = (i % 5 == 0) ? 0.25 : 1.0;
        input.fairnessAgeBucket =
            static_cast<std::uint32_t>(fairnessDist(rng));
        // Mix expected depths and sibling paths deterministically.
        const std::uint32_t depth = static_cast<std::uint32_t>(i % 5);
        const std::uint64_t side = std::uint64_t{1} << depth;
        MortonCode code;
        check(MortonCode::tryFromLocal(
                  glm::i64vec3(static_cast<std::int64_t>(i % side),
                               static_cast<std::int64_t>((i * 3) % side),
                               static_cast<std::int64_t>((i * 7) % side)),
                  depth, code),
              "comparator Morton code generated");
        input.morton = code;
        const CellPriority result = evaluator.evaluate(input);
        check(result.valid(), "comparator test input valid");
        results.push_back(result);
    }
    // Add invalid results to the comparator set.
    CellPriorityInput invalidInput =
        pointInput(glm::vec3(std::numeric_limits<float>::infinity(), 0.0f,
                             0.0f));
    invalidInput.workId = 5000u;
    results.push_back(evaluator.evaluate(invalidInput));
    CellPriorityInput invalidReadinessInput = pointInput(glm::vec3(0.0f));
    invalidReadinessInput.readiness = static_cast<CellReadiness>(99);
    invalidReadinessInput.workId = 5001u;
    results.push_back(evaluator.evaluate(invalidReadinessInput));

    // Irreflexivity and equality consistency.
    for (const CellPriority& result : results) {
        check(CellPriority::comparePriority(result, result) ==
                  std::strong_ordering::equal,
              "comparator irreflexive (equal for self)");
        check(!(result < result), "operator< irreflexive");
    }
    // Asymmetry and transitivity over sampled triples.
    for (std::size_t i = 0; i < results.size(); i += 3) {
        for (std::size_t j = 0; j < results.size(); j += 5) {
            const std::strong_ordering ij =
                CellPriority::comparePriority(results[i], results[j]);
            const std::strong_ordering ji =
                CellPriority::comparePriority(results[j], results[i]);
            check(ij == std::strong_ordering::equal
                      ? ji == std::strong_ordering::equal
                      : (ij == std::strong_ordering::less
                             ? ji == std::strong_ordering::greater
                             : ji == std::strong_ordering::less),
                  "comparator asymmetry");
            check((results[i] < results[j]) ==
                      (ij == std::strong_ordering::less),
                  "operator< matches comparePriority");
            for (std::size_t k = 0; k < results.size(); k += 11) {
                const std::strong_ordering jk =
                    CellPriority::comparePriority(results[j], results[k]);
                const std::strong_ordering ik =
                    CellPriority::comparePriority(results[i], results[k]);
                const bool iLeJ = ij != std::strong_ordering::greater;
                const bool jLeK = jk != std::strong_ordering::greater;
                const bool iLeK = ik != std::strong_ordering::greater;
                check(!(iLeJ && jLeK) || iLeK,
                      "comparator transitivity");
            }
        }
    }
    // Total order across distinct generated work IDs + invalid results.
    for (std::size_t i = 0; i < results.size(); ++i) {
        for (std::size_t j = i + 1; j < results.size(); ++j) {
            const std::strong_ordering order =
                CellPriority::comparePriority(results[i], results[j]);
            if (results[i].valid() && results[j].valid())
                check(order != std::strong_ordering::equal,
                      "valid distinct work items are totally ordered");
        }
    }
    // Sorting independent of insertion/container order.
    auto sorted = results;
    std::sort(sorted.begin(), sorted.end());
    for (std::size_t i = 1; i < sorted.size(); ++i)
        check(!(sorted[i] < sorted[i - 1]),
              "sorted comparator output non-decreasing");
    auto reversed = results;
    std::reverse(reversed.begin(), reversed.end());
    std::sort(reversed.begin(), reversed.end());
    check(sorted == reversed,
          "sorted output independent of insertion order");
    std::shuffle(results.begin(), results.end(), rng);
    std::sort(results.begin(), results.end());
    check(sorted == results,
          "sorted output independent of shuffle order");
    // Ancestor/descendant explicit comparator check with all other equal.
    CellPriorityInput ancestor = pointInput(glm::vec3(0.0f, 0.0f, -10.0f));
    ancestor.currentEdgeLength = 1.0;
    ancestor.desiredEdgeLength = 4.0;
    ancestor.lodTargetScale = 1000.0;
    MortonCode root = MortonCode::root();
    MortonCode descendant;
    check(root.tryChild(0u, descendant), "ancestor child code");
    ancestor.morton = root;
    CellPriorityInput descendantInput = ancestor;
    descendantInput.morton = descendant;
    check(evaluator.evaluate(ancestor) < evaluator.evaluate(descendantInput),
          "ancestor sorts before descendant in priority tie-break");
}

void testRegressionTaskAMorton() {
    // Canonical Morton code and opt-in cyclic orders remain unchanged Task A
    // contracts; camera priority uses canonical ordering only.
    MortonCode code;
    check(MortonCode::tryFromLocal(glm::i64vec3(4, 0, 7), 3u, code),
          "Task A canonical Morton encode unchanged");
    check(code.canonicalCode() == 329u,
          "Task A canonical code value unchanged");
    MortonCode decoded;
    glm::i64vec3 local(0);
    check(code.tryLocal(local) && local == glm::i64vec3(4, 0, 7),
          "Task A canonical Morton decode unchanged");
    const MortonTraversalOrder canonical =
        MortonTraversalOrder::canonical();
    const MortonTraversalOrder cyclic =
        MortonTraversalOrder::cyclicDepth();
    check(canonical.order() == MortonOrder::Canonical &&
              cyclic.order() == MortonOrder::CyclicDepth,
          "Task A canonical default and opt-in cyclic orders unchanged");
    (void)decoded;
}

} // namespace

int main() {
    testSnapshotValidationAndContract();
    testAabbDistance();
    testDepthInterval();
    testFrustumClassification();
    testProjectedFootprintAndLod();
    testReadinessAndPriorityOrdering();
    testComparatorInvariants();
    testRegressionTaskAMorton();
    std::printf("camera_priority_test: %d checks, %d failures\n", checks,
                failures);
    return failures == 0 ? 0 : 1;
}
