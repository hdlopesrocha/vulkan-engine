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

### `SceneLighting.glsl` stadium helpers (live procedural path only, guarded by `OCTREE_NO_PROCEDURAL_SDF`)

```glsl
float sceneDirectionalSpotLiveGain(DirectionalLightData light);
float sceneDirectionalSpotFactor(DirectionalLightData light, vec3 worldPos,
                                 out vec3 L);
float sceneReflectionMix(float reflectionStrength, float metallic,
                         float roughness, float cosTheta, float ao);
```

`sceneDirectionalSpotLiveGain` returns `12.5` for spot directional records and
`1` otherwise, compensating the `kSpotFlatCompatibilityScale = 0.08` UBO colour
scale used by the flat compatibility path. `sceneDirectionalSpotFactor` returns
`1` for ordinary directional lights
(`directionEnabled.w <= 1.001`); for spots it reads outer cosine
`w - 1`, inner cosine `mix(outer, 1, 0.35)`, returns `smoothstep(outer, inner,
cosAngle)` using fixture position `light.params.yzw` and writes the fixture
direction `L`. `sceneReflectionMix` mirrors `proceduralLighting::reflectionMix()`
with `f0 = mix(0.04, 0.90, metallic)`, Schlick Fresnel, continuous roughness
filter `mix(1, 0.55, rough)`, metallic/strength blend and AO clamp.
