# `src/core/planetary/`

Tier-0, Vulkan-free multi-scale planetary coordinate and reference-frame
foundation for the Moon-to-Earth journey. Every physical position, translation
and rigid transform is computed in `double` precision; only the final
camera-relative render position is converted to local `float` for the GPU.
The folder follows the one-type-per-header rule and the weather folder's
reference style.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `PlanetaryBodyId.hpp/.cpp` | Stable `PlanetaryBodyId` (`Earth`, `Moon`), physical reference radii (`kEarthPhysicalRadiusMeters = 6371000`, `kMoonPhysicalRadiusMeters = 1737400`), name/parse helpers. |
| `PlanetaryReferenceFrame.hpp/.cpp` | The seven minimum frames: `AstronomicalInertial`, `EarthCentred`, `EarthFixed`, `MoonCentred`, `MoonFixed`, `LocalTangent`, `CameraRelative`; stable names and tolerant parser aliases. |
| `PlanetaryRigidTransform.hpp/.cpp` | Double-precision rigid transform `p_parent = translation + rotation * p_local`; identity/from-position-rotation, validation/normalization, inverse, composition, point/direction/orientation transforms. |
| `PlanetaryGeodeticCoordinate.hpp/.cpp` | Spherical geodetic coordinate (latitude/longitude degrees, elevation and planet radius metres): planet-fixed conversion, right-handed local tangent basis `[east, up, north]`, tangent orientation, tangent <-> planet-fixed conversions. Shared by `BotanicalPlanetaryCoordinate` so there is one spherical surface model. |
| `PlanetaryTangentAnchor.hpp` | Body id + geodetic surface coordinate identifying the origin/basis of the `LocalTangent` frame. |
| `CelestialBodyState.hpp/.cpp` | Persistent physical state of one body in the common astronomical frame: identity, physical radius, double centre and body-fixed-to-astronomical unit quaternion; body-centred/body-fixed/geodetic conversions and orientation transforms. |
| `PlanetaryFrameSystem.hpp/.cpp` | Complete Earth/Moon frame graph. Resolves every physical frame through explicit frame<->astronomical rigid transforms, composes/inverts them and transforms positions, orientations and rigid poses without moving objects. |
| `PlanetaryRenderOrigin.hpp/.cpp` | Camera-relative rendering frame and local-origin rebasing: adaptive power-of-two origin selection with 0.75-cell hysteresis, double translation to/from the selected origin, local `glm::vec3` conversion for visible objects and batch transform. |

## Conventions

- **Units and axes:** metres and Y-up right-handed axes. Body-fixed frames use
  `+Y` as the spin axis, `+X` as longitude 0 and `+Z` as longitude +90 degrees,
  matching `BotanicalPlanetaryCoordinate`. Local tangent axes are
  `(x, y, z) = (east, up, north)` metres.
- **Orientation:** quaternions map local/body-fixed axes to their parent
  frame; camera forward is local `-Z` (`lookDirection` in the trajectory
  layer). `CelestialBodyState::bodyFixedToAstronomical` maps body-fixed axes to
  the common astronomical inertial frame.
- **Frames:** `EarthCentred`/`MoonCentred` are translations of the inertial
  orientation; `EarthFixed`/`MoonFixed` add the body orientation;
  `LocalTangent` is the body transform composed with the anchor's tangent
  frame; `CameraRelative` is a translation-only render frame whose origin is
  the active `PlanetaryRenderOrigin`.
- **Precision:** no float conversion occurs inside composition, inversion or
  point transforms. `PlanetaryRenderOrigin` snaps the render origin to a
  power-of-two grid sized from the distance to the nearest body surface (256 m
  base, capped at 16,384 m to bound local float magnitude below ~1 mm even in
  deep space). Changing the origin translates the render frame and never
  changes CPU physical positions or orientations.
- **Validation:** all transforms reject non-finite inputs, zero/degenerate
  quaternions, invalid anchors and missing render origins. Body states are
  stored as supplied by `PlanetaryFrameSystem::setEarth/setMoon`; validation
  and transforms reject degenerate manual states rather than silently
  repairing them (use `CelestialBodyState::normalized()` explicitly).
- **Dependencies:** only GLM and the standard library. No Vulkan, scene,
  terrain, octree or GPU resource is owned here. The lunar physical parameters
  reuse `MoonSettings`/`MoonRuntime` via `src/world/planetary/`; Earth starts
  as a 6,371 km sphere.
- **Verification:** `scripts/test_planetary_coordinate_navigation.sh`
  (`tests/planetary_coordinate_navigation_test.cpp`). See the implementation
  report `docs/reports/moon_to_earth_coordinate_navigation_task01.tex` and
  specification `docs/specs/planetary-coordinate-navigation.md`.
