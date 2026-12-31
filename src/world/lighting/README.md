# `src/world/lighting/`

Scene-owned light types, collections and serialization. This folder is
Vulkan-free: a `Scene` owns a `LightCollection`, the editor mutates it in place,
and `src/render/gpu/ubo/LightingUpload.cpp` packs it into the scene UBO for rendering.
There is no application-global light collection and no shared mutable light
instance between scenes.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `LightType.hpp` | Stable `LightType` ids (`Directional`, `Point`), type count and UI label helper. New types append; ids are never renumbered. |
| `Light.hpp/.cpp` | Abstract base: stable id, name, enabled state, per-light shadow opt-in, deep-copy clone and serialization hooks. |
| `DirectionalLight.hpp/.cpp` | Infinite-distance light (sun/moon/key). Direction is stored **from the light toward the scene** (a sun above the horizon has negative Y); spherical helpers expose the author-facing elevation above the horizon and negate at the boundary. |
| `PointLight.hpp/.cpp` | World-space positional light: position, colour, intensity, `(kc, kl, kq)` attenuation, optional range and shadow opt-in. `attenuationAt()` mirrors the shader formula for the editor. |
| `LightCollection.hpp/.cpp` | Per-scene owner: create/remove/find/duplicate, stable ids, first-directional resolution, locked renderer traversal and binary serialization. |

## Ownership

- A `LightCollection` is a member of exactly one `Scene` (`LocalScene` and
  `RemoteScene` each own one). `Scene::lights()` exposes it to the renderer and
  the Light widget; the collection never merges scenes.
- The active scene's collection is the only one uploaded. The first enabled
  directional also fills the legacy single-sun UBO fields
  (`lightDirection`/`lightElevation`/`lightColor`) used by the sky, raster
  surfaces, water and diffuse GI, so those paths cannot fall back to another
  scene's sun.
- Scene switching rebinds the renderer, weather system and Light widget to the
  incoming scene's collection. Inactive scenes retain their own lights.
- The Light widget selects by id and re-resolves it every frame; a selection
  that does not exist in the incoming scene is cleared.

## Serialization

`.scene` V4 introduced the versioned light block after the layer list; V5 keeps
it and appends the complete scene weather document (see
[`../scenes/SceneEnvironment.hpp`](../scenes/SceneEnvironment.hpp)). The light
block is type-tagged and self-describing: type, id, name, enabled, shadow flag
and type properties. Unknown types or truncated blocks are rejected as a whole
and the live collection is kept, so a bad file cannot destroy the current
scene's lighting. V1-V3 bundles remain readable and receive the scene type's
preset (or the neutral default for a file) instead.

## Rendering

`fillLightingUniform()` (`vulkan/ubo/LightingUpload.*`) uploads only enabled
lights, up to 4 directional and 32 point lights. The shader loop bounds are
`ubo.lightCounts.x/y`; disabled lights cost nothing. The ray-marched solid
shading (`shaders/includes/solid/SolidSurface.glsl`) evaluates every directional
and point light, with per-light SDF shadows (finite-length for point lights)
and the shared material diffuse/specular/ambient response.

## Related documentation

- [../scenes/README.md](../scenes/README.md) — scene documents and lifecycle.
- [../weather/README.md](../weather/README.md) — the per-scene weather system.
- [../vulkan/ubo/README.md](../vulkan/ubo/README.md) — GPU light layout.
- [../widgets/weather/README.md](../widgets/weather/README.md) — the Lights tab.
- [../shaders/includes/README.md](../shaders/includes/README.md) — shared lighting helpers.

## Directional floodlight spot metadata

`DirectionalLight` carries an optional spot block (`setSpot(position,
beamAngleDeg, softness)` / `clearSpot()` / `isSpot()` /
`getSpotPosition()` / `getSpotBeamAngleDeg()` / `getSpotSoftness()`) used by
the Football Stadium floodlight banks. It preserves the fixed 48-byte
`DirectionalLightUniform` record: `directionEnabled.w = 1 + cos(beam/2)`
marks the spot, `params.yzw` stores the fixture world position and the inner
cone uses a fixed 35% softness ratio. Spot colour is uploaded at
`kSpotFlatCompatibilityScale = 0.08` of its live intensity so the flat
compatibility shader sees a legacy-scale directional fill; the live shading
path multiplies by the inverse 12.5 gain inside the spot cone. `DirectionalLight::writeProperties()`
appends the spot block after the legacy fields so older binary light streams
decode as non-spot lights. `fillLightingUniform()` packs the encoding and
scales spot colour by an optional daylight/night factor; the flat
compatibility shading path ignores the spot fields and treats them as ordinary
directional lights.
