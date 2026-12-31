#pragma once

#include <array>
#include <cstdint>

#include <glm/glm.hpp>

#include "src/geometry/octree/traversal/CameraPrioritySnapshotParameters.hpp"
#include "src/geometry/octree/traversal/CameraPriorityStatus.hpp"
#include "src/geometry/octree/traversal/CameraProjectionType.hpp"

// Immutable, self-contained value representing one quantized camera state at a
// caller-supplied snapshot ID. It holds no Camera pointer, matrix pointer,
// callback, GPU/runtime object or mutable external state. Construction
// validates explicit projection parameters and rejects invalid/default
// identity projections rather than fabricating a camera.
//
// Projection contract: right-handed view space looking down -Z, Vulkan
// zero-to-one clip depth, column-major glm::mat4 indexing. Both Y-flipped
// (m[1][1] < 0, as used by MyApp) and non-flipped matrices are accepted for
// the same right-handed basis; the sign is retained in the canonical
// projection matrix and in frustum extraction.
//
// Frustum planes: 6 normalized world-space inward planes stored in
//   [0]=left, [1]=right, [2]=bottom, [3]=top, [4]=near, [5]=far
// order, each (nx,ny,nz,d) with inside test n.point + d >= 0.
// Plane normal length is 1 within the documented quantization/normalization
// tolerance. Extraction uses Vulkan zero-to-one clip depth: near = clip.z>=0
// and far = clip.w-clip.z>=0 (not OpenGL row4+row3).
class CameraPrioritySnapshot {
public:
    // Documented validation/quantization constants (double arithmetic).
    static constexpr double kBasisUnitTolerance = 1.0e-4;
    static constexpr double kBasisOrthogonalityTolerance = 1.0e-4;
    static constexpr double kProjectionStructureTolerance = 1.0e-4;
    static constexpr double kAspectTolerance = 1.0e-3;
    static constexpr double kMinFovYDegrees = 5.0;
    static constexpr double kMaxFovYDegrees = 170.0;
    static constexpr double kIdentityTolerance = 1.0e-6;
    static constexpr double kPositionQuantization = 1.0e-4;
    static constexpr double kBasisQuantization = 1.0e-6;
    static constexpr double kScalarQuantization = 1.0e-6;
    static constexpr double kFovQuantization = 1.0e-5;
    static constexpr double kAspectQuantization = 1.0e-6;
    static constexpr double kFocalQuantization = 1.0e-4;
    static constexpr double kLodPixelsQuantization = 1.0e-4;
    static constexpr double kFrustumTolerance = 1.0e-5;

    static constexpr std::size_t kFrustumPlaneCount = 6;

    CameraPrioritySnapshot() = default;

    // Builds the canonical Vulkan zero-to-one projection matrices used by the
    // engine contract (glm::perspective/glm::ortho with
    // GLM_FORCE_DEPTH_ZERO_TO_ONE and optional MyApp Y flip). Helpers do not
    // validate; tryCreate validates the resulting matrix/parameters.
    static glm::mat4 vulkanPerspectiveMatrix(double fovYDegrees, double aspect,
                                             double nearPlane, double farPlane,
                                             bool yFlip = true);
    static glm::mat4 vulkanOrthographicMatrix(double width, double height,
                                              double nearPlane,
                                              double farPlane,
                                              bool yFlip = true);

    // Returns the validation status for params without constructing a
    // snapshot; Ok iff tryCreate would succeed.
    static CameraPriorityStatus validate(
        const CameraPrioritySnapshotParameters& params);

    // Creates a validated quantized snapshot. On failure `out` is untouched
    // and `status` (when non-null) receives the specific diagnostic.
    static bool tryCreate(const CameraPrioritySnapshotParameters& params,
                          CameraPrioritySnapshot& out,
                          CameraPriorityStatus* status = nullptr);

    bool valid() const { return valid_; }
    std::uint64_t snapshotId() const { return snapshotId_; }
    const glm::dvec3& position() const { return position_; }
    const glm::dvec3& forward() const { return forward_; }
    const glm::dvec3& up() const { return up_; }
    const glm::dvec3& right() const { return right_; }
    CameraProjectionType projectionType() const { return projectionType_; }
    const glm::dmat4& projectionMatrix() const { return projection_; }
    bool isYAxisFlipped() const { return yFlipped_; }
    double verticalFovDegrees() const { return verticalFovDegrees_; }
    double horizontalFovDegrees() const { return horizontalFovDegrees_; }
    double nearPlane() const { return nearPlane_; }
    double farPlane() const { return farPlane_; }
    double orthographicWidth() const { return orthographicWidth_; }
    double orthographicHeight() const { return orthographicHeight_; }
    std::uint32_t viewportWidth() const { return viewportWidth_; }
    std::uint32_t viewportHeight() const { return viewportHeight_; }
    double aspectRatio() const { return aspectRatio_; }
    double lodPixels() const { return lodPixels_; }
    double focalPixelsX() const { return focalPixelsX_; }
    double focalPixelsY() const { return focalPixelsY_; }
    double maxProjectedPixels() const { return maxProjectedPixels_; }
    const std::array<glm::dvec4, kFrustumPlaneCount>& frustumPlanes() const {
        return frustumPlanes_;
    }

private:
    bool valid_ = false;
    std::uint64_t snapshotId_ = 0;
    glm::dvec3 position_{0.0};
    glm::dvec3 forward_{0.0, 0.0, -1.0};
    glm::dvec3 up_{0.0, 1.0, 0.0};
    glm::dvec3 right_{1.0, 0.0, 0.0};
    CameraProjectionType projectionType_ = CameraProjectionType::Perspective;
    glm::dmat4 projection_{1.0};
    bool yFlipped_ = true;
    double verticalFovDegrees_ = 0.0;
    double horizontalFovDegrees_ = 0.0;
    double nearPlane_ = 0.0;
    double farPlane_ = 0.0;
    double orthographicWidth_ = 0.0;
    double orthographicHeight_ = 0.0;
    std::uint32_t viewportWidth_ = 0;
    std::uint32_t viewportHeight_ = 0;
    double aspectRatio_ = 0.0;
    double lodPixels_ = 8.0;
    double focalPixelsX_ = 0.0;
    double focalPixelsY_ = 0.0;
    double maxProjectedPixels_ = 0.0;
    std::array<glm::dvec4, kFrustumPlaneCount> frustumPlanes_{};
};
