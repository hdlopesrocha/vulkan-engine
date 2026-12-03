# `vulkan/ssbo/` API

CPU mirrors of the `std430` storage-buffer element structs that are uploaded as arrays.

## Classes

This folder declares no classes.

## Structs and enums

| Type | Header | Size / stride | Binding | GLSL twin |
|---|---|---|---|---|
| `Material` | `Material.hpp` | 256 B | set 0, binding 5 | `../../shaders/ssbo/Material.glsl` |
| `WaterParams` | `WaterParams.hpp` | 42 x `glm::vec4` = 672 B | set 0, binding 7 | `../../shaders/ssbo/WaterParams.glsl` |

### `Material` (256 B)

Every field is a `glm::vec4`; offsets are sequential from 0 in 16-byte steps.

| Field | Offset | Contents |
|---|---|---|
| `materialFlags` | 0 | x skipEnvMap, y geometric Voronoi cells, z ambientFactor, w secondary SDF operation. |
| `mappingParams` | 16 | x mappingEnabled (0/1), y tessLevel, z invertHeight (0/1), w tessHeightScale. |
| `specularParams` | 32 | x specularStrength, y shininess. |
| `normalParams` | 48 | x flipNormalY, y swapNormalXZ, z invertWidth (all 0/1). |
| `tessLevelParams` | 64 | x minLevel, y maxLevel, z reflectionStrength, w displacement bounds. |
| `roughnessAOParams` | 80 | x roughnessFactor, y aoFactor, z useAO (1.0/0.0). |
| `layerParams` | 96 | x MaterialKind, y textureIndex (-1 = own layer), z displacement texture layer (-1 = own), w MaterialBlendMode. |
| `mappingOrigin` | 112 | xyz sphere center, w radius. |
| `displacementParams` | 128 | x signed amplitude (world units), y frequency/UV scale, z signed height offset (0.5 neutral), w strength [0..1]. |
| `patternParams` | 144 | x pattern type (0 texture, 1 triangles, 2 hexagons, 3 Perlin, 4 Voronoi, 5..9 platonic solids, 10..12 sphere/cone/cylinder, 13 stellated icosahedron), y peak displacement, z world-unit repeat, w segment time. |
| `segmentParams` | 160 | xyz world-space velocity (m/s), w intensity [0..1]. |
| `patternShapeParams` | 176 | x radius, y height, z top radius, w per-cell variation [0..1] (world units for x..z). |
| `patternOrientationParams` | 192 | xyz axis, w mode (0 stroke velocity, 1 fixed). |
| `patternOptionsParams` | 208 | x capped-cylinder flag, y blend-ramp world offset, z blend-ramp world length (0 = one repeat), w reserved. |
| `patternBlendParams` | 224 | x target pattern id (0 none, 5..13 solid), y blend [0..1], z easing [0..1], w ramp [0..1]. |
| `patternTargetShapeParams` | 240 | x radius/circumradius, y height, z top radius, w reserved. |

`static_assert` pins the size to 256 bytes and every listed offset. Shaders read the struct through `MaterialNamed` (`shaders/types/MaterialNamed.glsl`).

### `WaterParams` (672 B)

42 x `glm::vec4`; `sizeof(WaterParams)` is the SSBO array stride. Offsets are 16-byte indices into the array.

| Fields (offset) | Contents |
|---|---|
| `params1` @0; `params2` @16; `params3` @32 | `params1 = refractionStrength, fresnelPower, transparency, reflectionStrength`; `params2 = waterTint, noise period, noiseOctaves, noisePersistence`; `params3 = noiseTimeSpeed, noiseLacunarity, specularIntensity, specularPower`. |
| `glitterParams` @48; `blurParams` @64 | `glitterParams.x = glitterIntensity`; `blurParams = enableBlur, max radius (px), radius per metre (px/m), unused`. |
| `waveParams` @80; `reserved1` @96; `reserved2` @112; `reserved3` @128 | `waveParams = tessNoiseInfluence, unused, waveAmplitude, depthFalloff`; `reserved1 = enableReflection, enableRefraction`; `reserved2 = reflection skip weight, unused, unused, uniformReflection`; `reserved3` unused. |
| `tessParams` @144; `causticColor` @160; `causticParams` @176; `causticExtraParams` @192 | `tessParams = tessNearDist, tessFarDist, tessMinLevel, tessMaxLevel`; `causticColor.rgb` focused sunlight colour; `causticParams = softness, intensity`; `causticExtraParams` reserved. |
| `absorptionParams` @208; `refractionParams` @224 | `absorptionParams.xyz` Beer-Lambert coefficients, w absorption scale; `refractionParams = IOR, max thickness cap, shore fade depth, unused`. |
| `waveToggles` @240; `waveZones` @256; `waveDirection` @272; `waveShape` @288; `waveShoal` @304 | `waveToggles = enableWaves, enableFoam, enableVolumetric`; `waveZones = deep depth, break depth, shallow depth`; `waveDirection.xy` shore direction fallback; `waveShape.y` waveCrestSharpness; `waveShoal.z` waveSteepness. |
| `waveComponent1` @320; `waveComponent2` @336; `waveBreaker` @352; `waveCurl` @368; `waveWarp` @384; `waveMask` @400 | `waveComponent1 = dominant swell period, dispersion scale, height scale`; `waveBreaker = wind response, reference speed, shallow-water blend depth`; `waveWarp.w` shore gradient step (texels); `waveMask.x` shoreWaveFade. |
| `foamParams` @416; `foamNoise` @432; `foamExtra` @448; `foamContact` @464; `foamShape` @480; `foamColor` @496 | `foamParams = crest threshold, trail phase, decay/m, colour amount`; `foamNoise = noise period, time speed, noise amount`; `foamExtra = mask floor, diffuse floor, ambient`; `foamContact = width, amount, alpha, pulse floor`; `foamShape = edge hardness, coverage`; `foamColor.rgb` foam colour. |
| `volumetricParams` @512; `volumetricColor` @528 | `volumetricParams = strength, density, Henyey-Greenstein g`; `volumetricColor.rgb` scatter tint. |
| `regionShoreColor` @544; `regionShallowColor` @560; `regionBreakerColor` @576; `regionShoalColor` @592; `regionDeepColor` @608; `regionTintParams` @624 | `regionShoreColor.rgb` is the single water colour; the other four region colours are reserved; `regionTintParams.y` is the tint shore fade depth (m). |
| `musicAudio1` @640; `musicAudio2` @656 | `musicAudio1 = audioAmplitude, bassEnergy, midEnergy, highEnergy`; `musicAudio2 = beatIntensity, musicReactive enabled, reserved, reserved`. |

`static_assert` pins the size to `42 * sizeof(glm::vec4)` and the two music offsets. Shaders read the struct through `WaterParamsNamed` (`shaders/types/WaterParamsNamed.glsl`).

## Free functions

This folder declares no free functions.

## Contracts

- Every element is a sequence of `glm::vec4` so CPU and GPU packing are identical; the C++ object is copied verbatim and `sizeof()` is the array stride.
- `MaterialManager` converts `MaterialProperties` to `Material` and uploads the palette; `WaterRenderer` updates one `WaterParams` element per layer and uploads the array.
- Adding a field means updating the C++ struct, the GLSL struct, the named accessor and every packer in the same change.
- `Material` is bound at set 0, binding 5; `WaterParams` at set 0, binding 7 (`shaders/includes/SceneBindings.glsl`).
- Related APIs: [`../ubo/API.md`](../ubo/API.md), [`../resources/API.md`](../resources/API.md), [`../../shaders/ssbo/README.md`](../../shaders/ssbo/README.md).
