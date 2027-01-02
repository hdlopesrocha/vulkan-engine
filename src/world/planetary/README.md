# `src/world/planetary/`

Vulkan-free deterministic Moon-to-Earth coordinate-navigation fixture built on
the tier-0 planetary frame system and the existing Animation Lab trajectory
model. It is a navigation/coordinate test scenario, not a lunar or Earth
renderer: no terrain, octree, GPU buffer or scene is generated.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `MoonToEarthJourney.hpp/.cpp` | `MoonToEarthJourney::Configuration` (explicit lunar start/geodetic destination, body orientations/centres, six stage times, liftoff/cruise/approach/local altitudes, local surface point, base FOV) and static helpers `moonBodyState`, `earthBodyState`, `configureFrameSystem`, `buildTrajectory`. |

## Behaviour

- **Body state from existing lunar source:** `moonBodyState` uses
  `weather::MoonRuntime::relativeEarthCentredMeters` and
  `physicalDistanceMeters` (the double-precision twin of the existing
  `MoonSettings` orbital direction/distance equations) and the existing
  `kMoonRadiusKm = 1737.4 km` radius; `earthBodyState` uses the initial 6,371 km
  spherical Earth radius. No independent lunar ephemeris is invented.
- **Six deterministic stages:** A camera on a Moon-fixed surface coordinate;
  B climb away from the lunar surface retaining `MoonFixed`; C cruise position
  in `AstronomicalInertial` on the Moon->Earth line; D approach the specified
  Earth-fixed geodetic destination at the configured altitude; E enter the
  destination `LocalTangent` frame above the surface; F reach the explicit
  local surface position. Every key is double precision with quaternion
  orientation, FOV, speed and explicit frame/anchor association.
- **Physical continuity:** frame switches are interpolated in astronomical
  double coordinates, so there is no camera teleport or scene switch. The
  trajectory is a pure function of time and can be exported through the
  `.vkanim` trajectory codec without serializing terrain/GPU/octree state.
- **Validation:** stage times must be finite, non-negative and strictly
  increasing; altitudes/distances must be finite and positive; body state and
  local surface position must be finite; lunar start and Earth destination
  must use their body's physical radius; degenerate coincident body centres are
  rejected with a diagnostic and an empty trajectory.
- **Limits:** the Moon/Earth bodies are static over the trajectory duration
  (no time-dependent orbital motion or body rotation in this foundation); Earth
  is spherical (no ellipsoid/geoid yet); no lunar/Earth surface geometry is
  rendered or owned here. See
  `docs/specs/planetary-coordinate-navigation.md` and
  `docs/reports/moon_to_earth_coordinate_navigation_task01.tex`.
