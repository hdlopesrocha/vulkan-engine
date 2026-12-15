# `shaders/includes/lighting/` API

## Functions

### `SceneLighting.glsl`

```glsl
float sceneLightAttenuation(vec3 coefficients, float distanceToLight);
```

- `coefficients` = `(kc, kl, kq)` from `PointLightData::attenuation.xyz`.
- `distanceToLight` = world-space distance from the shaded surface to the light.
- Returns `1 / max(kc + kl*d + kq*d*d, 1e-4)`. Negative distances clamp to 0;
  zero coefficients are handled by the epsilon and stay finite.
- Declares no bindings. The caller loops `ubo.pointLights[0..lightCounts.y-1]`
  and applies the optional `positionRange.w` range cutoff before calling this.

## Related API

- [`../../ubo/API.md`](../../ubo/API.md) — `UniformObject` light records.
- [`../solid/API.md`](../solid/API.md) — `shadeSolidSurface()` light loop.
- [`../../renderer/foliage/API.md`](../../renderer/foliage/API.md) — leaf-card point-light loop (unshadowed).
- [`../../renderer/tree/API.md`](../../renderer/tree/API.md) — tree-impostor point-light loop (unshadowed).
