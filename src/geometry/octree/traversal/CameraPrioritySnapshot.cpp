#include "src/geometry/octree/traversal/CameraPrioritySnapshot.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

using dvec3 = glm::dvec3;
using dvec4 = glm::dvec4;
using dmat4 = glm::dmat4;

double radians(double degrees) {
    return degrees * (3.14159265358979323846 / 180.0);
}

double degrees(double radiansValue) {
    return radiansValue * (180.0 / 3.14159265358979323846);
}

bool finiteVec3(const dvec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finiteMat4(const dmat4& m) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (!std::isfinite(m[c][r])) return false;
    return true;
}

double normalizeZero(double value) {
    return value == 0.0 ? 0.0 : value;
}

bool quantize(double value, double step, double& out) {
    if (!std::isfinite(value) || !std::isfinite(step) || step <= 0.0)
        return false;
    const double scaled = value / step;
    if (!std::isfinite(scaled) || std::fabs(scaled) > 1.0e15) return false;
    const long long rounded = std::llround(scaled);
    if (rounded == 0) {
        out = 0.0;
        return true;
    }
    const double result = static_cast<double>(rounded) * step;
    if (!std::isfinite(result)) return false;
    out = normalizeZero(result);
    return true;
}

bool quantizeVec3(const dvec3& in, double step, dvec3& out) {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    if (!quantize(in.x, step, x) || !quantize(in.y, step, y) ||
        !quantize(in.z, step, z))
        return false;
    out = dvec3(x, y, z);
    return finiteVec3(out);
}

dvec3 cross3(const dvec3& a, const dvec3& b) {
    return dvec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                 a.x * b.y - a.y * b.x);
}

double dot3(const dvec3& a, const dvec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double length3(const dvec3& v) {
    return std::sqrt(dot3(v, v));
}

bool normalized(const dvec3& v, dvec3& out) {
    if (!finiteVec3(v)) return false;
    const double len = length3(v);
    if (!std::isfinite(len) || len <= 1.0e-12) return false;
    out = v / len;
    return finiteVec3(out);
}

bool isIdentityMatrix(const dmat4& m, double tolerance) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) {
            const double expected = (c == r) ? 1.0 : 0.0;
            if (std::fabs(m[c][r] - expected) > tolerance) return false;
        }
    return true;
}

double maxAbsEntry(const dmat4& m) {
    double result = 0.0;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            result = std::max(result, std::fabs(m[c][r]));
    return result;
}

bool nearZero(double value, double tolerance) {
    return std::fabs(value) <= tolerance;
}

dvec4 matrixRow(const dmat4& m, int row) {
    return dvec4(m[0][row], m[1][row], m[2][row], m[3][row]);
}

dvec4 add4(const dvec4& a, const dvec4& b) {
    return dvec4(a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w);
}

dvec4 sub4(const dvec4& a, const dvec4& b) {
    return dvec4(a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w);
}


} // namespace

glm::mat4 CameraPrioritySnapshot::vulkanPerspectiveMatrix(
    double fovYDegrees, double aspect, double nearPlane, double farPlane,
    bool yFlip) {
    const double f = 1.0 / std::tan(radians(fovYDegrees) * 0.5);
    dmat4 m(0.0);
    m[0][0] = f / aspect;
    m[1][1] = yFlip ? -f : f;
    m[2][2] = farPlane / (nearPlane - farPlane);
    m[2][3] = -1.0;
    m[3][2] = -(farPlane * nearPlane) / (farPlane - nearPlane);
    return glm::mat4(m);
}

glm::mat4 CameraPrioritySnapshot::vulkanOrthographicMatrix(
    double width, double height, double nearPlane, double farPlane,
    bool yFlip) {
    dmat4 m(1.0);
    m[0][0] = 2.0 / width;
    m[1][1] = yFlip ? -2.0 / height : 2.0 / height;
    m[2][2] = -1.0 / (farPlane - nearPlane);
    m[3][2] = -nearPlane / (farPlane - nearPlane);
    m[3][3] = 1.0;
    return glm::mat4(m);
}

CameraPriorityStatus CameraPrioritySnapshot::validate(
    const CameraPrioritySnapshotParameters& params) {
    CameraPrioritySnapshot temporary;
    CameraPriorityStatus status = CameraPriorityStatus::Ok;
    const bool ok = tryCreate(params, temporary, &status);
    return ok ? CameraPriorityStatus::Ok : status;
}

bool CameraPrioritySnapshot::tryCreate(
    const CameraPrioritySnapshotParameters& params,
    CameraPrioritySnapshot& out, CameraPriorityStatus* status) {
    const auto fail = [&](CameraPriorityStatus reason) {
        if (status != nullptr) *status = reason;
        return false;
    };

    // Viewport and projection type first; cheap scalar checks.
    if (params.viewportWidth == 0u || params.viewportHeight == 0u)
        return fail(CameraPriorityStatus::InvalidViewport);
    if (params.projectionType != CameraProjectionType::Perspective &&
        params.projectionType != CameraProjectionType::Orthographic)
        return fail(CameraPriorityStatus::UnsupportedProjectionType);
    const double viewportWidth = static_cast<double>(params.viewportWidth);
    const double viewportHeight = static_cast<double>(params.viewportHeight);
    const double viewportAspect = viewportWidth / viewportHeight;
    if (!std::isfinite(viewportAspect) || viewportAspect <= 0.0)
        return fail(CameraPriorityStatus::InvalidViewport);

    // Camera position/basis validation.
    const dvec3 rawPosition(params.position);
    if (!finiteVec3(rawPosition))
        return fail(CameraPriorityStatus::NonFiniteCamera);
    const dvec3 rawForward(params.forward);
    const dvec3 rawUp(params.up);
    const dvec3 rawRight(params.right);
    if (!finiteVec3(rawForward) || !finiteVec3(rawUp) ||
        !finiteVec3(rawRight))
        return fail(CameraPriorityStatus::NonFiniteCamera);
    const double forwardLen = length3(rawForward);
    const double upLen = length3(rawUp);
    const double rightLen = length3(rawRight);
    if (!std::isfinite(forwardLen) || !std::isfinite(upLen) ||
        !std::isfinite(rightLen) || forwardLen <= 1.0e-12 ||
        upLen <= 1.0e-12 || rightLen <= 1.0e-12)
        return fail(CameraPriorityStatus::InvalidBasis);
    if (std::fabs(forwardLen - 1.0) > kBasisUnitTolerance ||
        std::fabs(upLen - 1.0) > kBasisUnitTolerance ||
        std::fabs(rightLen - 1.0) > kBasisUnitTolerance)
        return fail(CameraPriorityStatus::InvalidBasis);
    const dvec3 forwardNorm = rawForward / forwardLen;
    const dvec3 upNorm = rawUp / upLen;
    const dvec3 rightNorm = rawRight / rightLen;
    if (std::fabs(dot3(forwardNorm, upNorm)) >
            kBasisOrthogonalityTolerance ||
        std::fabs(dot3(forwardNorm, rightNorm)) >
            kBasisOrthogonalityTolerance ||
        std::fabs(dot3(upNorm, rightNorm)) >
            kBasisOrthogonalityTolerance)
        return fail(CameraPriorityStatus::NonOrthogonalBasis);
    const dvec3 expectedRight = cross3(forwardNorm, upNorm);
    if (length3(expectedRight - rightNorm) > kBasisOrthogonalityTolerance)
        return fail(CameraPriorityStatus::InvalidBasis);

    // Quantize position and basis, then deterministically re-orthonormalize
    // the quantized basis so tiny input differences below the grid collapse
    // to identical values.
    dvec3 qPosition(0.0);
    if (!quantizeVec3(rawPosition, kPositionQuantization, qPosition))
        return fail(CameraPriorityStatus::NonFiniteCamera);
    dvec3 qForwardRaw(0.0);
    dvec3 qUpRaw(0.0);
    dvec3 qRightRaw(0.0);
    if (!quantizeVec3(forwardNorm, kBasisQuantization, qForwardRaw) ||
        !quantizeVec3(upNorm, kBasisQuantization, qUpRaw) ||
        !quantizeVec3(rightNorm, kBasisQuantization, qRightRaw))
        return fail(CameraPriorityStatus::InvalidBasis);
    dvec3 qForward(0.0);
    if (!normalized(qForwardRaw, qForward))
        return fail(CameraPriorityStatus::InvalidBasis);
    dvec3 qRightOrtho = qRightRaw - qForward * dot3(qRightRaw, qForward);
    dvec3 qRight(0.0);
    if (!normalized(qRightOrtho, qRight))
        return fail(CameraPriorityStatus::InvalidBasis);
    dvec3 qUp = cross3(qRight, qForward);
    if (!normalized(qUp, qUp))
        return fail(CameraPriorityStatus::InvalidBasis);
    if (dot3(qUp, qUpRaw) <= 0.0)
        return fail(CameraPriorityStatus::InvalidBasis);

    // Projection matrix validation/extraction.
    const dmat4 rawProjection(params.projection);
    if (!finiteMat4(rawProjection))
        return fail(CameraPriorityStatus::InvalidProjection);
    if (isIdentityMatrix(rawProjection, kIdentityTolerance))
        return fail(CameraPriorityStatus::IdentityProjection);
    const double largestEntry = maxAbsEntry(rawProjection);
    if (!std::isfinite(largestEntry) || largestEntry <= 0.0)
        return fail(CameraPriorityStatus::InvalidProjection);
    // Scale-aware structure tolerance for zero entries.
    const double structTol =
        kProjectionStructureTolerance * std::max(1.0, largestEntry);

    bool yFlipped = false;
    double nearRaw = 0.0;
    double farRaw = 0.0;
    double fovRaw = 0.0;
    double aspectProjectionRaw = 0.0;
    double orthoWidthRaw = 0.0;
    double orthoHeightRaw = 0.0;
    if (params.projectionType == CameraProjectionType::Perspective) {
        const dmat4& m = rawProjection;
        const auto zeroOrFail = [&](int c, int r) {
            return nearZero(m[c][r], structTol);
        };
        if (!zeroOrFail(0, 1) || !zeroOrFail(0, 2) || !zeroOrFail(0, 3) ||
            !zeroOrFail(1, 0) || !zeroOrFail(1, 2) || !zeroOrFail(1, 3) ||
            !zeroOrFail(2, 0) || !zeroOrFail(2, 1) || !zeroOrFail(3, 0) ||
            !zeroOrFail(3, 1) || !zeroOrFail(3, 3))
            return fail(CameraPriorityStatus::UnsupportedProjection);
        if (!nearZero(m[2][3] + 1.0, structTol))
            return fail(CameraPriorityStatus::UnsupportedProjection);
        const double m00 = m[0][0];
        const double m11 = m[1][1];
        const double a = m[2][2];
        const double b = m[3][2];
        if (!std::isfinite(m00) || !std::isfinite(m11) ||
            std::fabs(m00) <= 1.0e-9 || std::fabs(m11) <= 1.0e-9)
            return fail(CameraPriorityStatus::InvalidFocalScale);
        if (!std::isfinite(a) || !std::isfinite(b) || a >= 0.0 ||
            b >= 0.0 || std::fabs(1.0 + a) <= 1.0e-12)
            return fail(CameraPriorityStatus::InvalidClipPlanes);
        nearRaw = b / a;
        farRaw = nearRaw * a / (1.0 + a);
        if (!std::isfinite(nearRaw) || !std::isfinite(farRaw) ||
            nearRaw <= 0.0 || farRaw <= nearRaw)
            return fail(CameraPriorityStatus::InvalidClipPlanes);
        const double absM11 = std::fabs(m11);
        const double absM00 = std::fabs(m00);
        fovRaw = degrees(2.0 * std::atan(1.0 / absM11));
        aspectProjectionRaw = absM11 / absM00;
        if (!std::isfinite(fovRaw) || fovRaw < kMinFovYDegrees ||
            fovRaw > kMaxFovYDegrees)
            return fail(CameraPriorityStatus::InvalidFov);
        yFlipped = m11 < 0.0;
        if (!std::isfinite(aspectProjectionRaw) ||
            aspectProjectionRaw <= 0.0)
            return fail(CameraPriorityStatus::AspectMismatch);
    } else {
        const dmat4& m = rawProjection;
        const auto zeroOrFail = [&](int c, int r) {
            return nearZero(m[c][r], structTol);
        };
        if (!zeroOrFail(0, 1) || !zeroOrFail(0, 2) || !zeroOrFail(0, 3) ||
            !zeroOrFail(1, 0) || !zeroOrFail(1, 2) || !zeroOrFail(1, 3) ||
            !zeroOrFail(2, 0) || !zeroOrFail(2, 1) || !zeroOrFail(2, 3) ||
            !zeroOrFail(3, 0) || !zeroOrFail(3, 1))
            return fail(CameraPriorityStatus::UnsupportedProjection);
        if (!nearZero(m[3][3] - 1.0, structTol))
            return fail(CameraPriorityStatus::UnsupportedProjection);
        const double m00 = m[0][0];
        const double m11 = m[1][1];
        const double a = m[2][2];
        const double b = m[3][2];
        if (!std::isfinite(m00) || !std::isfinite(m11) ||
            std::fabs(m00) <= 1.0e-9 || std::fabs(m11) <= 1.0e-9)
            return fail(CameraPriorityStatus::InvalidFocalScale);
        if (!std::isfinite(a) || !std::isfinite(b) || a >= 0.0 ||
            std::fabs(a) <= 1.0e-12)
            return fail(CameraPriorityStatus::InvalidClipPlanes);
        nearRaw = b / a;
        farRaw = nearRaw - 1.0 / a;
        if (!std::isfinite(nearRaw) || !std::isfinite(farRaw) ||
            nearRaw <= 0.0 || farRaw <= nearRaw)
            return fail(CameraPriorityStatus::InvalidClipPlanes);
        orthoWidthRaw = 2.0 / std::fabs(m00);
        orthoHeightRaw = 2.0 / std::fabs(m11);
        aspectProjectionRaw = orthoWidthRaw / orthoHeightRaw;
        if (!std::isfinite(aspectProjectionRaw) ||
            aspectProjectionRaw <= 0.0)
            return fail(CameraPriorityStatus::AspectMismatch);
        yFlipped = m11 < 0.0;
    }

    const double aspectTolerance =
        kAspectTolerance * std::max(1.0, std::max(viewportAspect,
                                                  aspectProjectionRaw));
    if (std::fabs(aspectProjectionRaw - viewportAspect) > aspectTolerance)
        return fail(CameraPriorityStatus::AspectMismatch);

    // Quantize scalar projection parameters, then rebuild the canonical
    // projection matrix from quantized values.
    double nearQ = 0.0;
    double farQ = 0.0;
    double aspectQ = 0.0;
    double fovQ = 0.0;
    double orthoWidthQ = 0.0;
    double orthoHeightQ = 0.0;
    double lodQ = 0.0;
    if (!quantize(nearRaw, kScalarQuantization, nearQ) ||
        !quantize(farRaw, kScalarQuantization, farQ) ||
        !quantize(viewportAspect, kAspectQuantization, aspectQ))
        return fail(CameraPriorityStatus::InvalidClipPlanes);
    if (nearQ <= 0.0 || farQ <= nearQ)
        return fail(CameraPriorityStatus::InvalidClipPlanes);
    if (!std::isfinite(params.lodPixels) || params.lodPixels <= 0.0)
        return fail(CameraPriorityStatus::InvalidLodTarget);
    if (!quantize(params.lodPixels, kLodPixelsQuantization, lodQ) ||
        lodQ <= 0.0)
        return fail(CameraPriorityStatus::InvalidLodTarget);
    if (!std::isfinite(aspectQ) || aspectQ <= 0.0)
        return fail(CameraPriorityStatus::AspectMismatch);
    if (params.projectionType == CameraProjectionType::Perspective) {
        if (!quantize(fovRaw, kFovQuantization, fovQ))
            return fail(CameraPriorityStatus::InvalidFov);
        if (fovQ < kMinFovYDegrees || fovQ > kMaxFovYDegrees)
            return fail(CameraPriorityStatus::InvalidFov);
    } else {
        if (!quantize(orthoWidthRaw, kFovQuantization, orthoWidthQ) ||
            !quantize(orthoHeightRaw, kFovQuantization, orthoHeightQ) ||
            orthoWidthQ <= 0.0 || orthoHeightQ <= 0.0)
            return fail(CameraPriorityStatus::InvalidClipPlanes);
    }

    dmat4 canonicalProjection(0.0);
    double verticalFov = 0.0;
    double horizontalFov = 0.0;
    if (params.projectionType == CameraProjectionType::Perspective) {
        canonicalProjection = dmat4(vulkanPerspectiveMatrix(
            fovQ, aspectQ, nearQ, farQ, yFlipped));
        verticalFov = fovQ;
        const double halfTan = std::tan(radians(fovQ) * 0.5);
        horizontalFov = degrees(2.0 * std::atan(halfTan * aspectQ));
        if (!std::isfinite(horizontalFov))
            return fail(CameraPriorityStatus::InvalidFov);
        double horizontalQ = 0.0;
        if (!quantize(horizontalFov, kFovQuantization, horizontalQ))
            return fail(CameraPriorityStatus::InvalidFov);
        horizontalFov = horizontalQ;
    } else {
        canonicalProjection = dmat4(vulkanOrthographicMatrix(
            orthoWidthQ, orthoHeightQ, nearQ, farQ, yFlipped));
    }
    if (!finiteMat4(canonicalProjection))
        return fail(CameraPriorityStatus::InvalidProjection);

    // Focal pixel scales from the canonical projection and viewport.
    double focalX = 0.0;
    double focalY = 0.0;
    if (params.projectionType == CameraProjectionType::Perspective) {
        focalX = 0.5 * viewportWidth * std::fabs(canonicalProjection[0][0]);
        focalY = 0.5 * viewportHeight * std::fabs(canonicalProjection[1][1]);
    } else {
        focalX = viewportWidth / orthoWidthQ;
        focalY = viewportHeight / orthoHeightQ;
    }
    double focalXQ = 0.0;
    double focalYQ = 0.0;
    if (!std::isfinite(focalX) || !std::isfinite(focalY) || focalX <= 0.0 ||
        focalY <= 0.0 ||
        !quantize(focalX, kFocalQuantization, focalXQ) ||
        !quantize(focalY, kFocalQuantization, focalYQ) ||
        focalXQ <= 0.0 || focalYQ <= 0.0)
        return fail(CameraPriorityStatus::InvalidFocalScale);

    // Vulkan zero-to-one frustum plane extraction in view space, then
    // transform to world space with inward normalized orientation.
    const dvec4 row0 = matrixRow(canonicalProjection, 0);
    const dvec4 row1 = matrixRow(canonicalProjection, 1);
    const dvec4 row2 = matrixRow(canonicalProjection, 2);
    const dvec4 row3 = matrixRow(canonicalProjection, 3);
    const std::array<dvec4, kFrustumPlaneCount> viewPlanes = {
        add4(row3, row0), // left:   clip.x >= -w
        sub4(row3, row0), // right:  clip.x <=  w
        add4(row3, row1), // bottom: clip.y >= -w
        sub4(row3, row1), // top:    clip.y <=  w
        row2,             // near:   clip.z >= 0  (Vulkan zero-to-one)
        sub4(row3, row2)  // far:    clip.z <= w
    };
    std::array<dvec4, kFrustumPlaneCount> worldPlanes{};
    for (std::size_t i = 0; i < viewPlanes.size(); ++i) {
        const dvec4& vp = viewPlanes[i];
        const dvec3 nV(vp.x, vp.y, vp.z);
        const dvec3 nW = qRight * nV.x + qUp * nV.y - qForward * nV.z;
        const double dW = vp.w - dot3(nW, qPosition);
        if (!std::isfinite(nW.x) || !std::isfinite(nW.y) ||
            !std::isfinite(nW.z) || !std::isfinite(dW))
            return fail(CameraPriorityStatus::DegenerateFrustum);
        const double len = length3(nW);
        if (!std::isfinite(len) || len <= 1.0e-12)
            return fail(CameraPriorityStatus::DegenerateFrustum);
        const double inv = 1.0 / len;
        const dvec4 plane(nW.x * inv, nW.y * inv, nW.z * inv, dW * inv);
        if (!std::isfinite(plane.x) || !std::isfinite(plane.y) ||
            !std::isfinite(plane.z) || !std::isfinite(plane.w))
            return fail(CameraPriorityStatus::DegenerateFrustum);
        worldPlanes[i] = plane;
    }
    // Reference point on the forward axis midway between near and far must be
    // inside every extracted plane; catches wrong extraction/conventions.
    const dvec3 reference =
        qPosition + qForward * (0.5 * (nearQ + farQ));
    for (const dvec4& plane : worldPlanes) {
        const double distance =
            plane.x * reference.x + plane.y * reference.y +
            plane.z * reference.z + plane.w;
        if (!std::isfinite(distance) || distance < -1.0e-4)
            return fail(CameraPriorityStatus::DegenerateFrustum);
    }

    double maxProjected = std::hypot(viewportWidth, viewportHeight);
    double maxProjectedQ = 0.0;
    if (!std::isfinite(maxProjected) ||
        !quantize(maxProjected, kFocalQuantization, maxProjectedQ) ||
        maxProjectedQ <= 0.0)
        return fail(CameraPriorityStatus::InvalidViewport);

    CameraPrioritySnapshot result;
    result.valid_ = true;
    result.snapshotId_ = params.snapshotId;
    result.position_ = qPosition;
    result.forward_ = qForward;
    result.up_ = qUp;
    result.right_ = qRight;
    result.projectionType_ = params.projectionType;
    result.projection_ = canonicalProjection;
    result.yFlipped_ = yFlipped;
    result.verticalFovDegrees_ = verticalFov;
    result.horizontalFovDegrees_ = horizontalFov;
    result.nearPlane_ = nearQ;
    result.farPlane_ = farQ;
    result.orthographicWidth_ =
        params.projectionType == CameraProjectionType::Orthographic
            ? orthoWidthQ
            : 0.0;
    result.orthographicHeight_ =
        params.projectionType == CameraProjectionType::Orthographic
            ? orthoHeightQ
            : 0.0;
    result.viewportWidth_ = params.viewportWidth;
    result.viewportHeight_ = params.viewportHeight;
    result.aspectRatio_ = aspectQ;
    result.lodPixels_ = lodQ;
    result.focalPixelsX_ = focalXQ;
    result.focalPixelsY_ = focalYQ;
    result.maxProjectedPixels_ = maxProjectedQ;
    result.frustumPlanes_ = worldPlanes;
    out = result;
    if (status != nullptr) *status = CameraPriorityStatus::Ok;
    return true;
}
