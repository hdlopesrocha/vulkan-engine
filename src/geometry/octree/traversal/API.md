# `src/geometry/octree/traversal/` API

Signature-level reference for Phase 6B Task B camera priority evaluation.
Include only the owning header needed; there is no umbrella header.

## Enums

### `CameraPriorityStatus` (`CameraPriorityStatus.hpp`)
```cpp
enum class CameraPriorityStatus : std::uint8_t {
    Ok = 0, NonFiniteCamera, InvalidBasis, NonOrthogonalBasis,
    InvalidViewport, UnsupportedProjectionType, IdentityProjection,
    InvalidProjection, UnsupportedProjection, AspectMismatch, InvalidFov,
    InvalidClipPlanes, DegenerateFrustum, InvalidFocalScale,
    InvalidLodTarget, NonFiniteBounds, InvertedBounds, InvalidDetail,
    InvalidLodScale, InvalidReadiness, InvalidLayerId, InvalidWorkId,
    InvalidSnapshot, InvalidMorton
};
inline constexpr const char* cameraPriorityStatusName(CameraPriorityStatus);
```

### `CameraProjectionType` (`CameraProjectionType.hpp`)
`enum class CameraProjectionType : std::uint8_t { Perspective = 0, Orthographic = 1 }`; `cameraProjectionTypeName()`.

### `FrustumClassification` (`FrustumClassification.hpp`)
`enum class FrustumClassification : std::uint8_t { Inside = 0, Intersecting = 1, Outside = 2 }`; numeric value is the visibility priority band (lower = higher priority). `frustumClassificationName()`.

### `CellReadiness` (`CellReadiness.hpp`)
`enum class CellReadiness : std::uint8_t { GpuPublished = 0, StagedForGpu = 1, CpuResident = 2, DiskPersisted = 3, Loading = 4, Unloading = 5, Unavailable = 6, CapPruned = 7 }`; numeric value is the readiness/work-class band (lower = preferred). `cellReadinessName()`. Values only; no manager/GPU dependency.

## Value inputs

### `CameraPrioritySnapshotParameters` (`CameraPrioritySnapshotParameters.hpp`)
Public fields: `std::uint64_t snapshotId = 0`; `glm::vec3 position`, `forward`, `up`, `right`; `CameraProjectionType projectionType = Perspective`; `glm::mat4 projection{1.0f}` (default identity rejected); `std::uint32_t viewportWidth = 0`, `viewportHeight = 0`; `double lodPixels = 8.0`.

### `CellPriorityInput` (`CellPriorityInput.hpp`)
Constants `kInvalidLayerId = UINT32_MAX`, `kInvalidWorkId = UINT64_MAX` (reserved invalid sentinels; 0 is valid).
Public fields: `glm::vec3 boundsMin`, `boundsMax`; `MortonCode morton = MortonCode::root()`; `std::uint32_t layerId = 0`; `std::uint64_t workId = 0`; `double currentEdgeLength = 1.0`, `desiredEdgeLength = 1.0`; `CellReadiness readiness = CpuResident`; `double lodTargetScale = 1.0`; `std::uint32_t fairnessAgeBucket = 0`.

## Classes

### `CameraPrioritySnapshot` (`CameraPrioritySnapshot.hpp/.cpp`)
Immutable validated/quantized camera value; default construction is invalid. No pointers/references to camera/runtime state.
- Constants: `kBasisUnitTolerance = 1e-4`, `kBasisOrthogonalityTolerance = 1e-4`, `kProjectionStructureTolerance = 1e-4`, `kAspectTolerance = 1e-3`, `kMinFovYDegrees = 5.0`, `kMaxFovYDegrees = 170.0`, `kIdentityTolerance = 1e-6`, `kPositionQuantization = 1e-4`, `kBasisQuantization = 1e-6`, `kScalarQuantization = 1e-6`, `kFovQuantization = 1e-5`, `kAspectQuantization = 1e-6`, `kFocalQuantization = 1e-4`, `kLodPixelsQuantization = 1e-4`, `kFrustumTolerance = 1e-5`, `kFrustumPlaneCount = 6`.
- `static glm::mat4 vulkanPerspectiveMatrix(double fovYDegrees, double aspect, double nearPlane, double farPlane, bool yFlip = true)` — canonical right-handed Vulkan zero-to-one perspective matrix matching actual app `glm::perspective` + optional Y flip.
- `static glm::mat4 vulkanOrthographicMatrix(double width, double height, double nearPlane, double farPlane, bool yFlip = true)` — centered right-handed zero-to-one orthographic helper.
- `static CameraPriorityStatus validate(const CameraPrioritySnapshotParameters& params)`.
- `static bool tryCreate(const CameraPrioritySnapshotParameters& params, CameraPrioritySnapshot& out, CameraPriorityStatus* status = nullptr)` — on failure `out` untouched and status specific.
- Getters: `valid()`, `snapshotId()`, `position()/forward()/up()/right()` (`const glm::dvec3&`), `projectionType()`, `projectionMatrix()` (`const glm::dmat4&`), `isYAxisFlipped()`, `verticalFovDegrees()`, `horizontalFovDegrees()`, `nearPlane()`, `farPlane()`, `orthographicWidth()`, `orthographicHeight()`, `viewportWidth()`, `viewportHeight()`, `aspectRatio()`, `lodPixels()`, `focalPixelsX()`, `focalPixelsY()`, `maxProjectedPixels()`, `frustumPlanes()` (`const std::array<glm::dvec4,6>&`; indices left,right,bottom,top,near,far; inward normalized world planes with `n.point+d >= 0` inside).
- Validation rejects non-finite camera/basis/projection, zero/out-of-tolerance basis length, non-orthogonal/left-handed basis, zero viewport, unsupported projection enum, identity/default projection, unsupported matrix structure/signs, projection/viewport aspect mismatch, FOV outside 5..170 degrees, invalid near/far (`near<=0`, `far<=near`), degenerate planes, invalid focal scales, non-positive/non-finite LOD target.

### `CellPriority` (`CellPriority.hpp/.cpp`)
Immutable result values with getters: `valid()`, `status()`, `snapshotId()`, `mortonCode()`, `layerId()`, `workId()`, `frustumClassification()`, `squaredAabbDistance()`, `minCameraDepth()`, `maxCameraDepth()`, `projectedPixelFootprint()`, `currentEdgeLength()`, `desiredEdgeLength()`, `lodTargetScale()`, `targetPixelSize()`, `detailDeficitRatio()`, `screenSpaceErrorPixels()`, `readiness()`, `visibilityBand()`, `detailDeficitBand()`, `distanceBand()`, `depthBand()`, `readinessBand()`, `fairnessAgeBucket()`.
- `static std::strong_ordering comparePriority(const CellPriority& a, const CellPriority& b)` — ascending order where `less` means **higher priority**; valid precedes invalid. Valid fields in order: visibilityBand, detailDeficitBand, squaredAabbDistance (double), minCameraDepth (double), readinessBand, fairnessAgeBucket (descending), canonical Morton ancestor-first, layerId, workId, snapshotId. Invalid fields ordered by status, snapshotId, canonical Morton, layerId, workId.
- `static bool higherPriority(const CellPriority& a, const CellPriority& b)`, `operator<`/`operator>` (`a < b` means a has higher priority), defaulted full-value `operator==`/`operator!=`.

### `CameraPriorityEvaluator` (`CameraPriorityEvaluator.hpp/.cpp`)
Pure evaluator owning a snapshot copy; no allocation/state in `evaluate`.
- Constants: `kDetailBandMax = 4095`, `kDetailRatioSaturation = 17.0`, `kDetailBandStep = 1/256`.
- `explicit CameraPriorityEvaluator(const CameraPrioritySnapshot& snapshot)`; `const CameraPrioritySnapshot& snapshot() const`.
- `CellPriority evaluate(const CellPriorityInput& input) const`.
- Static pure helpers: `exactSquaredAabbDistance(const glm::dvec3& cameraPosition, const glm::vec3& boundsMin, const glm::vec3& boundsMax)`, `depthInterval(snapshot, min, max, double& minDepth, double& maxDepth)`, `classifyAabb(snapshot, min, max)`, `projectedPixelFootprint(snapshot, min, max, double minCameraDepth)`. Helpers expect a valid snapshot and finite bounds; invalid snapshot returns safe zero/Outside defaults.

## Behavior summary
- Exact squared AABB distance uses per-axis closest point in double; zero when camera inside/on box.
- Camera-space depth is positive along `forward`; complete AABB interval is `dot(center-camera, forward) ± (|fx|hx+|fy|hy+|fz|hz)`; negative/crossing intervals remain valid/evaluated.
- Frustum classification uses normalized inward planes and AABB support radius: `maxDist < -kFrustumTolerance` => Outside; otherwise if any `minDist <= kFrustumTolerance` => Intersecting; else Inside. Touching is Intersecting; Outside is priority-only.
- Perspective projected pixel footprint projects all 8 corners in front of near and takes max bounding extent, capped at viewport diagonal `maxProjectedPixels`; camera inside/behind/crossing camera or near plane returns `maxProjectedPixels` (conservative). Orthographic footprint = projected world extents × focal pixels/unit, capped.
- `targetPixelSize = snapshot.lodPixels() * lodTargetScale`; `deficitRatio = max(1, footprint/targetPixelSize, currentEdge/desiredEdge)` capped at 17.0; `level = floor((ratio-1)/step)` clamped 4095; `detailDeficitBand = 4095 - level` (more deficit -> smaller/better band). `screenSpaceErrorPixels = max(0, footprint - targetPixelSize)`.
- Invalid cells produce deterministic invalid lowest-priority results with specific `CameraPriorityStatus`; no NaN/exception; `evaluate` never mutates external state. `InvalidMorton` is a reserved defensive status: Task A `MortonCode` construction guarantees a valid canonical key and Task B does not duplicate Morton encoding.
