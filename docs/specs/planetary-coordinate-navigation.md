# Multi-scale planetary coordinate frames and camera navigation

Foundation for a continuous camera journey from the Moon to a precise Earth
surface location. This specification covers the coordinate/navigation layer
only: it does not define a lunar octree, Earth terrain generator, planetary
chunks or a new animation engine.

## Reference frames

`src/core/planetary/` defines seven frames (`PlanetaryReferenceFrame`):

| Frame | Meaning | Transform to astronomical inertial |
|---|---|---|
| `AstronomicalInertial` | common physical inertial frame | identity |
| `EarthCentred` | axes parallel inertial, origin Earth centre | translation `earth.centre` |
| `EarthFixed` | Earth body-fixed axes | translation + `earth.bodyFixedToAstronomical` |
| `MoonCentred` | axes parallel inertial, origin Moon centre | translation `moon.centre` |
| `MoonFixed` | Moon body-fixed axes | translation + `moon.bodyFixedToAstronomical` |
| `LocalTangent` | anchor `(east, up, north)` frame | body transform * anchor tangent transform |
| `CameraRelative` | translation-only render frame | translation `PlanetaryRenderOrigin` origin |

Every frame conversion resolves explicitly through `frameToAstronomical` /
`astronomicalToFrame`; `PlanetaryFrameSystem::transformPosition`,
`transformOrientation` and `transformRigid` compose/invert double-precision
`PlanetaryRigidTransform` values. No incremental translation is accumulated
and changing frame never moves a physical object. `PlanetaryRigidTransform`
maps `p_parent = translation + rotation * p_local`; its inverse and composition
remain in double precision.

## Physical body state

- **Moon:** `PlanetaryBodyId::Moon`, radius `kMoonPhysicalRadiusMeters =
  1737400 m` (the existing `kMoonRadiusKm = 1737.4f`). Moon orbital position is
  taken from the existing `MoonSettings`/`MoonRuntime` source:
  `computeMoonRuntime()` now also fills double-precision
  `physicalDistanceMeters` and `relativeEarthCentredMeters` using the same
  sanitized azimuth/elevation/orbit-phase/distance/eccentricity equations; no
  independent lunar ephemeris is created. `MoonRuntime` float fields are
  unchanged for rendering. Body-fixed orientation is supplied explicitly by
  the scene/journey (`CelestialBodyState::bodyFixedToAstronomical`) rather than
  invented here.
- **Earth:** `PlanetaryBodyId::Earth`, initial spherical radius
  `kEarthPhysicalRadiusMeters = 6371000 m`. `CelestialBodyState` exposes body
  centre, body-fixed orientation, body-fixed/body-centred/geodetic conversions
  and astronomical transforms. No ellipsoid/geoid or complete ephemeris is
  implemented; the architecture is extensible.
- `CelestialBodyState::earth/moon` normalize valid input states; explicit
  manual states are validated by `isValid()` and `PlanetaryFrameSystem` stores
  them as supplied (invalid states fail `validate()` and transforms).

## Geodetic and tangent model

`PlanetaryGeodeticCoordinate` is a double-precision spherical coordinate
(latitude degrees `[-90, 90]`, longitude wrapped to `[-180, 180]`, elevation
above `planetRadiusMeters`). Body-fixed axes are `+Y` spin axis, `+X` longitude
0, `+Z` longitude +90 degrees; the local tangent basis columns are
`[east, up, north]` in metres. `normalize()` clamps/wraps and repairs
non-finite values; `isValid()` reports stored-field validity. `BotanicalPlanetaryCoordinate`
delegates its ECEF, tangent frame, great-circle and tile operations to this
core model (keeping its existing public API and extending it with
`tangentBasis`, `tangentOrientation`, `planetFixedFromTangent` and
`tangentFromPlanetFixed`).

## Local-origin rebasing

`PlanetaryRenderOrigin` keeps CPU physical coordinates authoritative in double
precision. `selectCellSizeMeters()` chooses a power-of-two grid cell from the
distance to the nearest Earth/Moon surface, clamped to `[256 m, 16384 m]` so
camera-local float magnitudes stay bounded (measured local float error
`<= 0.000311 m` across the six journey regimes; `~1e-5 m` on both surfaces).
`updateForCamera()` snaps the origin to the grid and only moves it when a
camera axis exceeds `0.75 * cell` (hysteresis). `toCameraRelativeDouble()`
subtracts the origin in double; `toCameraRelativeFloat()` converts only the
small local offset to `glm::vec3`; `transformVisiblePositions()` batches
visible objects. Changing the origin is a pure translation and preserves all
physical positions/orientations.

## Deterministic camera trajectory

`src/core/animation/PlanetaryCameraTrajectory.*` adds an optional
double-precision physical trajectory to `AnimationSequence`:

- `PlanetaryTrajectoryKey`: `timeSeconds`, explicit `frame`, optional
  `PlanetaryTangentAnchor`, double `position`, double quaternion
  `orientation` (camera local axes to frame axes; forward = local `-Z`), FOV
  degrees `[1, 179]`, movement speed, and interpolation mode
  (`Constant/Linear/Smoothstep/EaseIn/EaseOut/EaseInOut/Hermite/CatmullRom`).
  `fromLookAt()` builds a stable orthonormal look-at orientation with an
  explicit up vector and degenerate-input fallback.
- `PlanetaryCameraTrajectory`: sorted key list, validation, pure
  `evaluate(time, frames, pose, renderOrigin)` and rational
  `evaluateAtFrame(frame, fpsNum, fpsDen, ...)`. Keys are resolved to the
  common astronomical frame in double precision; same-frame and mixed-frame
  segments interpolate continuously in physical space, with quaternion slerp
  (shortest arc, normalized) and position/FOV/speed interpolation per key
  mode. Mixed-frame segments report `AstronomicalInertial`; exact key
  timestamps adopt the key's frame. No state accumulates over playback and no
  heap allocation occurs in the evaluation/transform/rebasing hot paths
  (measured 0 allocations over 2,000 mixed evaluations).
- `PlanetaryCameraPose`: valid flag, time, authoritative astronomical
  position/orientation, look direction, associated frame and frame-local
  position/orientation, FOV, speed, and optional local `glm::vec3`
  render-relative position for the active origin.

## Journey fixture

`src/world/planetary/MoonToEarthJourney` builds an explicit six-stage
continuous test scenario from a `weather::MoonRuntime` and configuration:
A Moon-fixed surface coordinate; B lunar climb retaining Moon-fixed; C
astronomical transit on the Moon->Earth line; D Earth-fixed approach above the
specified geodetic destination; E local tangent approach above the
destination; F explicit local surface position. Invalid stage times, altitudes,
radii, body orientations/centres and degenerate body centres are rejected with
diagnostics. The fixture proves the coordinate/navigation path only; it does
not claim a complete Moon-to-Earth animation or render lunar/Earth surfaces.

## Animation project (`.vkanim`) integration

`AnimationSequence::planetaryTrajectory` is serialized under
`"planetaryTrajectory"` only when it has keys or is explicitly disabled, so
existing `.vkanim` files remain byte-compatible and gain no field. The
section stores version 1, enabled, and keys (time, frame name, position,
[w,x,y,z] orientation, FOV, speed, interpolation, optional anchor body/
latitude/longitude/elevation/radius); it never serializes octree, topology,
terrain, GPU or cached geometry state. `AnimationProject::normalize()` sorts
keys, `validate()` rejects invalid/duplicate keys and missing local-tangent
anchors, and the serialized document participates in `contentHash()`.
`AnimationSequence::evaluatePlanetaryTrajectory(time, frames, pose,
renderOrigin)` evaluates the trajectory directly.

## Tests and tolerances

Runner: `scripts/test_planetary_coordinate_navigation.sh`; project integration
checks in `scripts/test_animation_studio.sh` (`animation_project_test.cpp`).
Key established tolerances: geodetic round-trip latitude/longitude `1e-11 deg`,
elevation `1e-7 m`; Earth/Moon surface frame round-trip `1e-7..1e-6 m`;
Earth-Moon frame graph round-trip `<= 1e-6 m` (measured `5.97e-8 m`);
orientation round-trip `1e-12 rad`; local float rebasing error
`<= 2e-3 m` in deep space and `<= 1e-4 m` on surfaces (measured maxima
`3.11e-4 m` and `3.9e-6 m`); 1 cm offset retention at 1 AU limited by double
spacing (`2e-5 m`); direct frame seek equals sequential playback bit-for-bit;
journey dense 30 FPS sampling has no teleport (`max_step 4.6e5 m`, bounded by
interplanetary segment speed; `max_angle_step 0.00524 rad`) and never
penetrates either body. Host-dependent CPU timing measured on the shared host
is ~0.4 µs per trajectory evaluation and ~0.2 µs per frame transform.

## Out of scope / limitations

No lunar or Earth surface geometry, octree, terrain chunks, atmospheric
descent, botanical destination, GPU render integration, complete orbital
mechanics/ephemeris, ellipsoidal Earth, time-varying orbit/orientation, or
cinematic UI. Visual Moon/Earth renderers are separate subsequent tasks.

## Downstream consumers

TASK 02 (`docs/specs/moon-persistent-octree.md`) and TASK 03
(`docs/specs/earth-global-planetary-representation.md`) consume these frames,
body states, geodetic coordinates, rigid transforms and
`PlanetaryCameraTrajectory` for the persistent lunar octree and the persistent
global Earth representation/terrain refinement respectively; the original
coordinate contract here is unchanged.
