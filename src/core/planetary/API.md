# `src/core/planetary/` API

All types are in the global namespace (no project namespaces). Coordinates are
metres, angles in the public geodetic API are degrees.

## Headers and signatures

### `PlanetaryBodyId.hpp`

```cpp
enum class PlanetaryBodyId { Earth = 0, Moon = 1 };
inline constexpr double kEarthPhysicalRadiusMeters = 6371000.0;
inline constexpr double kMoonPhysicalRadiusMeters = 1737400.0;
const char* planetaryBodyIdName(PlanetaryBodyId id);
bool planetaryBodyIdFromName(const char* name, PlanetaryBodyId& out);
```

### `PlanetaryReferenceFrame.hpp`

```cpp
enum class PlanetaryReferenceFrame {
    AstronomicalInertial = 0,
    EarthCentred = 1,
    EarthFixed = 2,
    MoonCentred = 3,
    MoonFixed = 4,
    LocalTangent = 5,
    CameraRelative = 6,
};
const char* planetaryReferenceFrameName(PlanetaryReferenceFrame frame);
bool planetaryReferenceFrameFromName(const char* name,
                                     PlanetaryReferenceFrame& out);
```

Names: `astronomical-inertial`, `earth-centred`, `earth-fixed`,
`moon-centred`, `moon-fixed`, `local-tangent`, `camera-relative`; parser also
accepts `astronomical`/`inertial`, `earth-centered`/`earth-centre`,
`moon-centered`/`moon-centre`, `surface-local` and `render`.

### `PlanetaryRigidTransform.hpp`

```cpp
class PlanetaryRigidTransform {
public:
    glm::dvec3 translation{0.0};
    glm::dquat rotation{1.0, 0.0, 0.0, 0.0};
    static PlanetaryRigidTransform identity();
    static PlanetaryRigidTransform fromPositionRotation(
        const glm::dvec3& translation, const glm::dquat& rotation);
    bool isValid(double scaleTolerance = 1e-12) const;
    PlanetaryRigidTransform normalized() const;
    PlanetaryRigidTransform inverse() const;
    PlanetaryRigidTransform operator*(const PlanetaryRigidTransform& rhs) const;
    glm::dvec3 transformPoint(const glm::dvec3& point) const;
    glm::dvec3 transformDirection(const glm::dvec3& direction) const;
    glm::dquat transformOrientation(const glm::dquat& orientation) const;
    glm::dquat inverseTransformOrientation(const glm::dquat& orientation) const;
};
```

`fromPositionRotation` normalizes finite non-zero quaternions and leaves
degenerate quaternions untouched so `isValid()` reports false.

### `PlanetaryGeodeticCoordinate.hpp`

```cpp
class PlanetaryGeodeticCoordinate {
public:
    double latitudeDeg = 0.0;
    double longitudeDeg = 0.0;
    double elevationMeters = 0.0;
    double planetRadiusMeters = kEarthPhysicalRadiusMeters;
    PlanetaryGeodeticCoordinate() = default;
    PlanetaryGeodeticCoordinate(double latitude, double longitude,
                                double elevation = 0.0,
                                double planetRadius = kEarthPhysicalRadiusMeters);
    void normalize();
    bool isValid() const;
    glm::dvec3 toPlanetFixed() const;
    static PlanetaryGeodeticCoordinate fromPlanetFixed(
        const glm::dvec3& planetFixed, double planetRadius);
    glm::dmat3 tangentBasis() const;
    glm::dquat tangentOrientation() const;
    glm::dvec3 planetFixedFromTangent(const glm::dvec3& tangentOffset) const;
    glm::dvec3 tangentFromPlanetFixed(const glm::dvec3& planetFixed) const;
};
```

`normalize()` repairs non-finite values, clamps latitude to `[-90, 90]`,
wraps longitude to `[-180, 180]` (exact `180` becomes `-180`) and defaults an
invalid radius to Earth's. `isValid()` checks the stored fields without
modifying them. `toPlanetFixed()` uses
`(R+h) * (cos(lat)cos(lon), sin(lat), cos(lat)sin(lon))`. `tangentBasis()`
returns columns `[east, up, north]` in planet-fixed axes, right-handed.

### `PlanetaryTangentAnchor.hpp`

```cpp
class PlanetaryTangentAnchor {
public:
    PlanetaryBodyId body = PlanetaryBodyId::Earth;
    PlanetaryGeodeticCoordinate coordinate;
    PlanetaryTangentAnchor() = default;
    PlanetaryTangentAnchor(PlanetaryBodyId bodyId,
                           const PlanetaryGeodeticCoordinate& geodetic);
    bool isValid() const;
    bool operator==(const PlanetaryTangentAnchor& other) const;
};
```

### `CelestialBodyState.hpp`

```cpp
class CelestialBodyState {
public:
    PlanetaryBodyId id = PlanetaryBodyId::Earth;
    double radiusMeters = kEarthPhysicalRadiusMeters;
    glm::dvec3 centreAstronomical{0.0};
    glm::dquat bodyFixedToAstronomical{1.0, 0.0, 0.0, 0.0};
    static CelestialBodyState earth(const glm::dvec3& centre,
                                    const glm::dquat& orientation = {1.0, 0.0, 0.0, 0.0});
    static CelestialBodyState moon(const glm::dvec3& centre,
                                   const glm::dquat& orientation = {1.0, 0.0, 0.0, 0.0});
    bool isValid() const;
    CelestialBodyState normalized() const;
    glm::dquat astronomicalFromBodyFixedRotation() const;
    glm::dquat bodyFixedFromAstronomicalRotation() const;
    glm::dvec3 astronomicalFromBodyCentred(const glm::dvec3& bodyCentred) const;
    glm::dvec3 bodyCentredFromAstronomical(const glm::dvec3& astronomical) const;
    glm::dvec3 astronomicalFromBodyFixedPoint(const glm::dvec3& bodyFixedPoint) const;
    glm::dvec3 bodyFixedPointFromAstronomical(const glm::dvec3& astronomicalPoint) const;
    glm::dvec3 bodyCentredFromBodyFixedDirection(const glm::dvec3& bodyFixedDirection) const;
    glm::dvec3 bodyFixedFromBodyCentredDirection(const glm::dvec3& bodyCentredDirection) const;
    glm::dquat astronomicalFromBodyFixedOrientation(const glm::dquat& orientation) const;
    glm::dquat bodyFixedFromAstronomicalOrientation(const glm::dquat& orientation) const;
    glm::dvec3 astronomicalFromGeodetic(const PlanetaryGeodeticCoordinate& coordinate) const;
    PlanetaryGeodeticCoordinate geodeticFromAstronomical(
        const glm::dvec3& astronomicalPoint) const;
};
```

### `PlanetaryFrameSystem.hpp`

```cpp
class PlanetaryFrameSystem {
public:
    static constexpr double kOrientationTolerance = 1e-9;
    PlanetaryFrameSystem();
    void setEarth(const CelestialBodyState& state);
    void setMoon(const CelestialBodyState& state);
    const CelestialBodyState& earth() const;
    const CelestialBodyState& moon() const;
    const CelestialBodyState& body(PlanetaryBodyId id) const;
    void setLocalTangentAnchor(const PlanetaryTangentAnchor& anchor);
    const PlanetaryTangentAnchor& localTangentAnchor() const;
    bool validate(std::string* error = nullptr) const;
    bool frameToAstronomical(PlanetaryReferenceFrame frame,
                             const PlanetaryTangentAnchor* anchorOverride = nullptr,
                             const PlanetaryRenderOrigin* renderOrigin = nullptr,
                             PlanetaryRigidTransform* out = nullptr) const;
    bool astronomicalToFrame(PlanetaryReferenceFrame frame,
                             const PlanetaryTangentAnchor* anchorOverride = nullptr,
                             const PlanetaryRenderOrigin* renderOrigin = nullptr,
                             PlanetaryRigidTransform* out = nullptr) const;
    bool framePositionToAstronomical(
        PlanetaryReferenceFrame frame, const glm::dvec3& position,
        glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride = nullptr,
        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool astronomicalPositionToFrame(
        PlanetaryReferenceFrame frame, const glm::dvec3& astronomicalPosition,
        glm::dvec3& out, const PlanetaryTangentAnchor* anchorOverride = nullptr,
        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool frameOrientationToAstronomical(
        PlanetaryReferenceFrame frame, const glm::dquat& orientation,
        glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride = nullptr) const;
    bool astronomicalOrientationToFrame(
        PlanetaryReferenceFrame frame, const glm::dquat& orientation,
        glm::dquat& out, const PlanetaryTangentAnchor* anchorOverride = nullptr) const;
    bool transformPosition(PlanetaryReferenceFrame from, const glm::dvec3& fromPosition,
                           PlanetaryReferenceFrame to, glm::dvec3& out,
                           const PlanetaryTangentAnchor* fromAnchor = nullptr,
                           const PlanetaryTangentAnchor* toAnchor = nullptr,
                           const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool transformOrientation(PlanetaryReferenceFrame from, const glm::dquat& fromOrientation,
                              PlanetaryReferenceFrame to, glm::dquat& out,
                              const PlanetaryTangentAnchor* fromAnchor = nullptr,
                              const PlanetaryTangentAnchor* toAnchor = nullptr) const;
    bool transformRigid(PlanetaryReferenceFrame from,
                        const PlanetaryRigidTransform& fromTransform,
                        PlanetaryReferenceFrame to,
                        PlanetaryRigidTransform& out,
                        const PlanetaryTangentAnchor* fromAnchor = nullptr,
                        const PlanetaryTangentAnchor* toAnchor = nullptr,
                        const PlanetaryRenderOrigin* renderOrigin = nullptr) const;
    bool tangentFrameToAstronomical(const PlanetaryTangentAnchor& anchor,
                                    PlanetaryRigidTransform* out) const;
    bool bodyFixedOriginAstronomical(PlanetaryBodyId body, glm::dvec3& out) const;
};
```

`CameraRelative` resolves through `renderOrigin` (required for position/frame
transforms; its rotation is identity). `LocalTangent` uses the override anchor
when provided, otherwise the configured local tangent anchor. `setEarth` and
`setMoon` store states without normalizing; `validate()` rejects non-unit or
zero body quaternions, non-finite/non-positive radii/centres and invalid local
anchor coordinates.

### `PlanetaryRenderOrigin.hpp`

```cpp
class PlanetaryRenderOrigin {
public:
    static constexpr double kBaseCellSizeMeters = 256.0;
    static constexpr double kMaxCellSizeMeters = kBaseCellSizeMeters * 64.0;
    PlanetaryRenderOrigin() = default;
    void reset();
    void setOriginAstronomical(const glm::dvec3& origin);
    bool hasValidOrigin() const;
    const glm::dvec3& originAstronomical() const;
    double cellSizeMeters() const;
    double selectCellSizeMeters(const glm::dvec3& cameraAstronomical,
                                const PlanetaryFrameSystem& frames) const;
    glm::dvec3 selectOriginForCamera(const glm::dvec3& cameraAstronomical,
                                     const PlanetaryFrameSystem& frames) const;
    bool updateForCamera(const glm::dvec3& cameraAstronomical,
                         const PlanetaryFrameSystem& frames);
    glm::dvec3 toCameraRelativeDouble(const glm::dvec3& astronomicalPosition) const;
    glm::vec3 toCameraRelativeFloat(const glm::dvec3& astronomicalPosition) const;
    glm::dvec3 fromCameraRelativeDouble(const glm::dvec3& localPosition) const;
    void transformVisiblePositions(std::span<const glm::dvec3> astronomicalPositions,
                                   std::span<glm::vec3> localPositionsOut) const;
};
```

`selectCellSizeMeters` uses the nearest body-surface altitude, clamps the
power-of-two exponent to `[0, 6]` (256 m .. 16,384 m) and returns the base
size for non-finite cameras. `updateForCamera` snaps the origin to the nearest
cell and only moves it when a camera axis exceeds `0.75 * cellSizeMeters()` of
the current origin. `toCameraRelativeDouble` subtracts the origin in double;
`toCameraRelativeFloat` casts the difference to local float.
