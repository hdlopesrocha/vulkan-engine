# `shaders/includes/lighting/`

Small shared GLSL helpers for the scene-owned light records in the scene UBO.
The records themselves (`DirectionalLightData`, `PointLightData`) and the counts
live in [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl); this
folder owns only the light math that multiple passes can share.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SceneLighting.glsl` | `sceneLightAttenuation()`: the `1 / (kc + kl*d + kq*d²)` point-light falloff with a finite epsilon at zero distance; `sceneDirectionalSpotFactor()`/`sceneDirectionalSpotLiveGain()` (directional floodlight cone encoding/softness and 12.5 live gain compensating the 0.08 flat-compatibility UBO scale, live path only) and `sceneReflectionMix()` (energy-bounded roughness/Fresnel reflection weight, live path only). Declares no bindings; included by the solid/raymarch shading body and the leaf/impostor fragment shaders. The two stadium helpers are compiled out under `OCTREE_NO_PROCEDURAL_SDF` to keep the cached flat module byte-compatible. |

## Related documentation

- [`../../ubo/README.md`](../../ubo/README.md) — scene UBO layout and light arrays.
- [`../solid/README.md`](../solid/README.md) — the shading body that loops the lights.
- [`../../../lighting/README.md`](../../../lighting/README.md) — CPU light types and collection.
- [`../../../docs/specs/scene-lighting.md`](../../../docs/specs/scene-lighting.md) — architecture and test scene.
