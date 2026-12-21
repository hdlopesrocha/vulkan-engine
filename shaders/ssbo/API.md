# `shaders/ssbo/` API

Canonical std430 storage-buffer element structs uploaded from the host: the material record, the water-material record, the indirect draw command and the generator's procedural texture parameter record.

## Entry points / bindings

No stage entry points or functions. The array declarations live in [`../includes/SceneBindings.glsl`](../includes/SceneBindings.glsl):

| Type | Binding | Declaration |
|------|---------|-------------|
| `Material` | set 0 binding 5 | `readonly buffer Materials { Material materials[]; }` |
| `WaterParams` | set 0 binding 7 | `readonly buffer WaterParamsBlock { WaterParams waterParams[]; }` |
| `DrawCmd` | consumer-owned | no shared block; the indirect cull pass writes it and the draw stream reads it |
| `SurfaceEffectStackGpu` | set 0 binding 47 | `readonly buffer SurfaceEffectStacks { SurfaceEffectStackGpu surfaceEffectStacks[]; }` (32 B: header `uvec4`, geometryBounds `vec4`) |
| `SurfaceEffectLayerGpu` | set 0 binding 48 | `readonly buffer SurfaceEffectLayers { SurfaceEffectLayerGpu surfaceEffectLayers[]; }` (352 B: 22 `vec4`/`uvec4` records) |

`Material` is decoded by the split `materialMappingNamed()` / `materialSurfaceNamed()` / `materialDisplacementNamed()` / `materialPatternNamed()` / `materialVideoBumpNamed()` decoders in [`../types/`](../types/) (re-exported through `SceneBindings.glsl`); `WaterParams` is decoded by `waterParamsNamed()` in [`../types/WaterParamsNamed.glsl`](../types/WaterParamsNamed.glsl) (so non-scene-bound shaders can decode it without `SceneBindings.glsl`). Include those headers rather than declaring the arrays again.

## Functions

None. Decoders and layout helpers live in `SceneBindings.glsl` and [`../types/`](../types/).

## Types

### `ProceduralTextureParamsGpu` — 288 B, std430, CPU twin `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`

Mirrored in [`../types/ProceduralTextureParamsGpu.glsl`](../types/ProceduralTextureParamsGpu.glsl). `componentB` = `(organicBlend, sdfReliefMetres, compositionTechnique, sdfEnabled)`; `componentB.z` is 0 union, 1 intersection, 2 surface shift; `surfaceA.w` is wetness (drives water film/puddles in the 3D evaluator); the appended `qualityParams` = `(geometryDetail, shadingDetail, noiseOctaves, pebbleCandidateRadius)` (offset 224), `lipParams` = `(L_q, 1/L_q, 0, 0)` (offset 240; conservative Lipschitz bound computed by `src/geometry/procedural/ProceduralSdfBounds`), `cellParams` = `(counts.xyz, flags)` (offset 256; bit0-1 bond, bit2 useWarp, bit3 valid), `cellOffset` = `(offset.xyz, 0)` (offset 272; total 288 B). The scene-wide 113-record table is bound at set 0 binding 45 (`ProceduralMaterialTable.glsl`). The 215776-byte studio composition table at set 0 binding 46 (`ProceduralLabTable.glsl`, `ProceduralLabGpuTable` in `../types/ProceduralLabGpu.glsl`) additionally embeds `ProceduralSdfGraphGpu definitionGraphs[113]` and `entryGraphs[8]` (`../types/ProceduralSdfGraphGpu.glsl`).

### `Material` — 320 B, std430, CPU twin `src/render/gpu/ssbo/Material.hpp`

Every field is a `vec4`; offsets are `index * 16`.

| Field (offset) | Components |
|----------------|------------|
| `materialFlags` (0) | x = `skipEnvMap`, y = geometric Voronoi cells, z = `ambientFactor`, w = `SecondarySdfOperation` |
| `mappingParams` (16) | x = `mappingEnabled`, y = `tessLevel`, z = `invertHeight`, w = `tessHeightScale` |
| `specularParams` (32) | x = `specularStrength`, y = `shininess` |
| `normalParams` (48) | x = `flipNormalY`, y = `swapNormalXZ`, z = `invertWidth`, w = per-material surface mapping selector (0 Triplanar, 1 SDF Surface-Following, 2 Smoothed Geodesic Splines) |
| `tessLevelParams` (64) | x = `minLevel`, y = `maxLevel`, z = `reflectionStrength`, w = displacement bounds (0 = auto) |
| `roughnessAOParams` (80) | x = `roughnessFactor`, y = `aoFactor`, z = `useAO` |
| `layerParams` (96) | x = `MaterialKind`, y = `textureIndex` (-1 = own), z = displacement texture layer (-1 = own), w = `MaterialBlendMode` |
| `mappingOrigin` (112) | xyz = Angular sphere center, w = radius |
| `displacementParams` (128) | x = signed amplitude (world), y = frequency/UV multiplier, z = normalized height offset, w = strength [0,1] |
| `patternParams` (144) | x = pattern type, y = peak displacement, z = world-unit repeat, w = segment time |
| `segmentParams` (160) | xyz = world-space velocity (m/s), w = intensity [0,1] |
| `patternShapeParams` (176) | x = radius, y = height, z = top radius, w = per-cell variation [0,1] |
| `patternOrientationParams` (192) | xyz = axis, w = mode (0 stroke velocity, 1 fixed) |
| `patternOptionsParams` (208) | x = capped-cylinder flag, y = blend-ramp world offset, z = blend-ramp world length, w = CPU-precomputed conservative Lipschitz bound of the scalar pattern displacement (`MaterialPatternNamed::patternDisplacementLip`) |
| `patternBlendParams` (224) | x = target pattern id, y = blend [0,1], z = easing [0,1], w = ramp [0,1] |
| `patternTargetShapeParams` (240) | x = radius/circumradius, y = height, z = top radius, w = CPU-precomputed conservative Lipschitz bound of the raw secondary SDF (`MaterialPatternNamed::secondaryCsgLip`) |
| `videoBumpParams0` (256) | x = enabled (0/1), y = `VideoBumpExtractionMode`, z = `VideoBumpTransform`, w = power exponent |
| `videoBumpParams1` (272) | x = smoothstep edge 0, y = smoothstep edge 1, z = threshold, w = normalized height offset |
| `videoBumpParams2` (288) | x = levels minimum, y = levels maximum, z = contrast multiplier, w = bump strength |
| `videoBumpParams3` (304) | x = signed world height scale (metres), y = world-space spatial scale (metres), z/w reserved |

Decoded field names and booleans are in the split `Material*Named` views ([`../types/API.md`](../types/API.md)).

### `WaterParams` — 672 B (42 × `vec4`), std430, CPU twin `src/render/gpu/ssbo/WaterParams.hpp`

| Field (offset) | Components |
|----------------|------------|
| `params1` (0) | x = refractionStrength, y = fresnelPower, z = transparency, w = reflectionStrength |
| `params2` (16) | x = waterTint, y = noiseScale, z = noiseOctaves, w = noisePersistence |
| `params3` (32) | x = noiseTimeSpeed, y = noiseLacunarity, z = specularIntensity, w = specularPower |
| `glitterParams` (48) | x = glitterIntensity |
| `blurParams` (64) | x = enableBlur, y = max radius (px), z = radius per metre (px/m) |
| `waveParams` (80) | x = tessNoiseInfluence, z = waveAmplitude, w = depthFalloff |
| `reserved1` (96) | x = enableReflection, y = enableRefraction |
| `reserved2` (112) | x = reflection skip weight, w = uniformReflection |
| `reserved3` (128) | x = cube360Available |
| `tessParams` (144) | x = tessNearDist, y = tessFarDist, z = tessMinLevel, w = tessMaxLevel |
| `causticColor` (160) | rgb = caustic tint |
| `causticParams` (176) | x = softness (|J| floor), y = intensity |
| `causticExtraParams` (192) | reserved |
| `absorptionParams` (208) | xyz = Beer-Lambert coefficients, w = absorption scale |
| `refractionParams` (224) | x = IOR, y = max thickness cap, z = shore fade depth |
| `waveToggles` (240) | x = enableWaves, y = enableFoam, z = enableVolumetric |
| `waveZones` (256) | x = deep depth, y = break depth, z = shallow depth |
| `waveDirection` (272) | xy = shore direction (unit, world XZ) |
| `waveShape` (288) | reserved |
| `waveShoal` (304) | w = breaker tint band half-width |
| `waveComponent1` (320) | x = crest scale (1/period), y = speed (m/s), z = amplitude |
| `waveComponent2` (336) | reserved |
| `waveBreaker` (352) | x = wind-wave response 0..1, y = reference speed (m/s), z = shallow-water direction blend depth (m) |
| `waveCurl` (368) | reserved |
| `waveWarp` (384) | w = shore gradient step (texels) |
| `waveMask` (400) | x = scale, y = threshold, z = softness, w = time speed |
| `foamParams` (416) | x = crest threshold, y = trail phase, z = decay/m, w = color amount |
| `foamNoise` (432) | x = scale, y = time speed, z = noise amount |
| `foamExtra` (448) | x = mask floor, y = diffuse floor, z = ambient |
| `foamContact` (464) | x = contact width (world), y = contact amount, z = contact alpha, w = contact pulse floor |
| `foamShape` (480) | x = edge hardness, y = coverage |
| `foamColor` (496) | rgb = foam color |
| `volumetricParams` (512) | x = strength, y = density, z = Henyey-Greenstein g |
| `volumetricColor` (528) | rgb = volumetric scatter tint |
| `regionShoreColor` (544) | rgb = the single water colour (one region) |
| `regionShallowColor` (560) | reserved |
| `regionBreakerColor` (576) | reserved |
| `regionShoalColor` (592) | reserved |
| `regionDeepColor` (608) | reserved |
| `regionTintParams` (624) | y = tint shore fade depth (m) |
| `musicAudio1` (640) | x = audioAmplitude, y = bassEnergy, z = midEnergy, w = highEnergy |
| `musicAudio2` (656) | x = beatIntensity, y = musicReactive | 

### `DrawCmd` — 20 B, CPU mirror `VkDrawIndexedIndirectCommand`

| Field | Type | Offset |
|-------|------|--------|
| `indexCount` | `uint` | 0 |
| `instanceCount` | `uint` | 4 |
| `firstIndex` | `uint` | 8 |
| `vertexOffset` | `int` | 12 |
| `firstInstance` | `uint` | 16 |

## Contracts

- `Material` and `WaterParams` must not change without updating the CPU header, the decoder and the C++ `static_assert` offset/size checks. The arrays are read-only in shaders.

### `ProceduralTextureParams.glsl` — generator compute binding 0 / scene binding 45

`ProceduralTextureParamsGpu` (288 B) is defined binding-free in
`shaders/types/ProceduralTextureParamsGpu.glsl` and mirrored by
`src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`. Two bindings expose it:

* Generator compute pipelines: `ProceduralTextureParams.glsl` declares
  `layout(std430, set = 0, binding = 0) readonly buffer ProceduralTextureParamsBlock { ProceduralTextureParamsGpu procTex; };`.
* Scene shaders: `ProceduralMaterialTable.glsl` (included by
  `SceneBindings.glsl`) declares
  `layout(std430, set = 0, binding = 45) readonly buffer ProceduralMaterialParamsTable { ProceduralTextureParamsGpu proceduralMaterialParams[]; };`
  with one record per source base material (113 slots) for live 3D SDF
  ray-march displacement and world-space shading.

| Field (offset) | Components |
|---|---|
| `header` (0) | `uvec4`: x base material, y family, z subtype, w seed |
| `colorA` (16) | rgb primary colour, w colorVariation |
| `colorB` (32) | rgb secondary colour, w secondaryMix |
| `colorC` (48) | rgb joint/crevice colour, w jointTint |
| `colorD` (64) | rgb accent colour, w accentAmount |
| `shapeA` (80) | x patternScale, y patternAspect, z jointWidth, w jointDepth |
| `shapeB` (96) | x detailScale, y warp, z erosion, w bumpAmplitude |
| `shapeC` (112) | x grainScale, y porosity, z crackAmount, w mossAmount |
| `shapeD` (128) | x strataScale, y bevel, z edgeWear, w relief |
| `surfaceA` (144) | x roughness, y shininess, z metallic, w wetness |
| `surfaceB` (160) | x aoStrength, y microDetail, z roughnessVariation, w glaze |
| `extraA` (176) | x macroScale, y fiberScale, z cellJitter, w hueJitter |
| `componentA` (192) | x primary %, y secondary %, z joint %, w accent % (0..100) |
| `componentB` (208) | x organicBlend [0..1], y 3D SDF relief depth (m), z reserved, w 3D SDF enabled (0/1) |

The generator's descriptor set additionally binds storage images at 1–7 (RGBA32F `surfaceTex`; RGBA8 albedo/normal/height/roughness/AO output layers; shared RGBA8 preview); see [`../computation/procedural/API.md`](../computation/procedural/API.md) and [`../../docs/specs/procedural_materials.md`](../../docs/specs/procedural_materials.md).
### `SurfaceEffectStackGpu` / `SurfaceEffectLayerGpu` — set 0 bindings 47/48

`SurfaceEffectStack.glsl` (included by `SceneBindings.glsl`) declares the Surface Effects sidecar; CPU twins are `src/geometry/materials/gpu_types/SurfaceEffectStackGpu.hpp` and `SurfaceEffectLayerGpu.hpp` with size/offset `static_assert`s.

`SurfaceEffectStackGpu` (32 B): `header` = `(layerOffset, layerCount, geometryLayerCount, flags)` where flags bit0 active, bit1 mask-only preview, bit2 preview-bypass; `geometryBounds` = `(maxBound, lipschitz, minWavelength, geometryActive)`.
`SurfaceEffectLayerGpu` (352 B): `info` = `(type, mode, seed, flags mask|blend<<8|geoOp<<12|space<<16|entry<<17)`; `spatial` = `(x/y/z scale, frequency)`; `params` = `(intensity, threshold, edgeWidth, blendAmount)`; `direction`, `orientation`; `maskShape`, `maskParams`, `maskExtra`; `sources` = `(materialIndex, graphIndex, maskGraphIndex, reserved)`; `geometry` = `(depth, maxBound, wavelength, lipschitz)`; `geometry2` = `(smoothness, heightScale, 0, 0)`; `channelsA/B` = intensities for albedo/normal/roughness/metallic and ao/height/emissive/wetness; `coverageA/B`, `scaleA/B`; `channelBlend` = `(enableMask, packed 4-bit blend modes, 0, 0)`; `channelMatA/B` = per-channel material override indices (`-1` = `0xFFFFFFFF`); `tint` and `emissiveColor` (rgb, w reserved). The 320 B `Material` layout is untouched.

- `Material` stays at a 320 B/20-vec4 stride and `WaterParams` at a 672 B/42-vec4 stride; packing fields tighter would break the std430 array stride.
- `DrawCmd` must keep the exact `VkDrawIndexedIndirectCommand` layout; the indirect cull pass and every indirect draw stream share this one 20 B record.
- `MaterialKind` is 0 texture, 1 video, 2 water, 3 foliage; `MaterialBlendMode` indices are 0 normal and 1..19 for the shader blend modes in [`../includes/BlendModes.glsl`](../includes/BlendModes.glsl).
- Procedural material layout fields are listed in `src/render/gpu/ssbo/API.md` (`ProceduralTextureParamsGpu`). The generator compute shaders read the `procTex` binding from `ProceduralTextureParams.glsl`; scene shaders read the 113-record table at set 0 binding 45 from `ProceduralMaterialTable.glsl` via `SceneBindings.glsl`.
- Related API: [`../types/API.md`](../types/API.md), [`../ubo/API.md`](../ubo/API.md), [`../includes/API.md`](../includes/API.md).


### Procedural Texture Lab table (`ProceduralLabTable.glsl`)

- `layout(std430, set = 0, binding = 46) readonly buffer ProceduralLabTable { ProceduralLabGpuTable proceduralLab; };`
- `ProceduralLabGpuTable` (`shaders/types/ProceduralLabGpu.glsl`, CPU twin `src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp`, 215776 B): `uvec4 header`, `vec4 background`, `vec4 backgroundResponse`, `vec4 noiseA`, `vec4 noiseB`, `vec4 mapping`, `vec4 objectInvRotation`, `vec4 biome`, `ProceduralLabEntryGpu entries[8]` (each 336 B), `ProceduralSdfGraphGpu definitionGraphs[113]` (1760 B each) and `entryGraphs[8]` (1760 B each). All fields are read-only in shaders; the host updates modified header/entry slices into the persistent mapping.

### `SdfCompressionTable.glsl` (set 2 binding 2)

`layout(std430, set = 2, binding = 2) readonly buffer SdfCompressionTable { uint scWords[]; };`
Shares set 2 with the octree `RaymarchTable.glsl` bindings 0/1. Flat word buffer packed by `SdfCompressedGpuPacker` / `SdfCompressedSceneGpuPacker` (`SdfCompressedGpuTable::serializeWords()`): 64-byte header (16 words), 96-byte templates (24 words each), 96-byte instances (24 words each), 32-byte LOD descriptors (8 words each), optional scene-root records (4 words / 16 B each, appended after the LODs), then payload words at `header.payloadOffsetWords`. Scene-root records are not a GLSL struct here; `SdfCompression.glsl` decodes them with `scWord` (`instanceBase`, `instanceCount`, `rootInstance`, `flags` bit0 present / bit1 structural). Mirrors `shaders/types/SdfCompressionGpu.glsl`. `OctreeRaymarchRenderer` binds the table at set 2 binding 2 on every octree pipeline (real compressed revision or a zeroed 64-byte dummy header so `scHeaderValid()` rejects it); the original node/root table remains the acceleration/material/exact-fallback path.
