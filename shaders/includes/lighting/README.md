# `shaders/includes/lighting/`

Small shared GLSL helpers for the scene-owned light records in the scene UBO.
The records themselves (`DirectionalLightData`, `PointLightData`) and the counts
live in [`../../ubo/UniformObject.glsl`](../../ubo/UniformObject.glsl); this
folder owns only the light math that multiple passes can share.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SceneLighting.glsl` | `sceneLightAttenuation()`: the `1 / (kc + kl*d + kq*d²)` point-light falloff with a finite epsilon at zero distance. It declares no bindings and is included by the solid/raymarch shading body, the leaf-card fragment shader and the tree-impostor fragment shader. |

## Related documentation

- [`../../ubo/README.md`](../../ubo/README.md) — scene UBO layout and light arrays.
- [`../solid/README.md`](../solid/README.md) — the shading body that loops the lights.
- [`../../../lighting/README.md`](../../../lighting/README.md) — CPU light types and collection.
- [`../../../docs/specs/scene-lighting.md`](../../../docs/specs/scene-lighting.md) — architecture and test scene.
