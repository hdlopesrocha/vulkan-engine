# `src/render/gpu/ssbo/` API

CPU mirrors of the `std430` storage-buffer element structs that are uploaded as arrays.

## Classes

This folder declares no classes.

## Structs and enums

| Type | Header | Size / stride | Binding | GLSL twin |
|---|---|---|---|---|
| `Material` | `Material.hpp` | 320 B | set 0, binding 5 | `../../shaders/ssbo/Material.glsl` |
| `SurfaceWaterParams` | `SurfaceWaterGpu.hpp` | 208 B (13 x vec4) | compute set 0 binding 0 / octree set 2 binding 6 | `../../shaders/includes/weather/SurfaceWaterCommon.glsl` |
| `SurfaceWaterTile` | `SurfaceWaterGpu.hpp` | 16 B | embedded in main SSBO header region | `SurfaceWaterCommon.glsl` |
| `SurfaceWaterCell` | `SurfaceWaterGpu.hpp` | 48 B | embedded cell array | `SurfaceWaterCommon.glsl` |
| `RainParticle` | `SurfaceWaterGpu.hpp` | 32 B | compute set 0 binding 2 | `SurfaceWaterCommon.glsl` |
| `SurfaceWaterImpact` | `SurfaceWaterGpu.hpp` | 8 B (`uvec2`) | compute set 0 binding 3 | `SurfaceWaterCommon.glsl` |
| `WaterParams` | `WaterParams.hpp` | 69 x `glm::vec4` = 1104 B | set 0, binding 7 | `../../shaders/ssbo/WaterParams.glsl` |
| `MaterialGroupGpu` | `MaterialGroupGpu.hpp` | 224 B | set 0, binding 15 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `TerrainMixerGpu` | `TerrainMixerGpu.hpp` | 176 B | set 0, binding 16 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `MaterialMixRefGpu` | `MaterialMixRefGpu.hpp` | 16 B | set 0, binding 17 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `GroupMixerGpu` | `GroupMixerGpu.hpp` | 96 B | embedded (15/16) | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `MaterialVariationGpu` | `MaterialVariationGpu.hpp` | 16 B | embedded in 15 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `TerrainGroupEntryGpu` | `TerrainGroupEntryGpu.hpp` | 16 B | embedded in 16 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `TextureMixerEntryGpu` | `TextureMixerGpu.hpp` | 48 B | embedded in 18 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `TextureMixerGpu` | `TextureMixerGpu.hpp` | 208 B | set 0, binding 18 | `../../shaders/includes/solid/MaterialMixCore.glsl` |
| `ProceduralTextureParamsGpu` | `ProceduralTextureParamsGpu.hpp` | 288 B | compute set 0 binding 0 (single record) / scene set 0 binding 45 (253-record array) | `../../shaders/ssbo/ProceduralTextureParams.glsl`, `../../shaders/ssbo/ProceduralMaterialTable.glsl` |
| `ProceduralLabEntryGpu` | `ProceduralLabEntryGpu.hpp` | 336 B | embedded in binding 46 entries | `../../shaders/types/ProceduralLabGpu.glsl` |
| `ProceduralLabGpuTable` | `ProceduralLabGpuTable.hpp` | 215776 B | scene set 0 binding 46 | `../../shaders/ssbo/ProceduralLabTable.glsl` |
| `CompositeOpcode` | `CompositeOpcode.hpp` | enum | set 1, binding 1 | `../../shaders/ssbo/CompositeInstruction.glsl` |
| `CompositeInstruction` | `CompositeInstruction.hpp` | 20 B | set 1, binding 1 | `../../shaders/ssbo/CompositeInstruction.glsl` |
| `CompositePrimitiveGpu` | `CompositePrimitiveGpu.hpp` | 160 B | set 1, binding 3 | `../../shaders/ssbo/CompositePrimitiveGpu.glsl` |
| `VirtualSdfCacheEntryGpu` | `VirtualSdfCacheGpu.hpp` | 40 B | set 3, binding 5 (experimental SVSO cache) | `../../shaders/includes/octree/VirtualSdfOctree.glsl` |

### Composite brush records

```cpp
enum class CompositeOpcode : uint32_t {
    Primitive = 0, Union = 1, Intersection = 2, Subtraction = 3,
    SmoothUnion = 4, SmoothIntersection = 5, SmoothSubtraction = 6,
    Blend = 7,
};
struct CompositeInstruction {
    uint32_t opcode, operandStart, operandCount, destination, parameterIndex;
}; // 20 B, std430 stride 20
struct CompositePrimitiveGpu {
    glm::vec4 translate, scale, rotation, params0, params1, effect0, effect1,
               sweepStart, bevel;
    glm::uvec4 flags; // x sdfType (0..12), y effect+1, z material, w sweep
}; // 160 B
```

`params0` follows the same per-`sdfType` packing as `BrushSdfUBO::params0`
(capsule A/radius, torus radii, tapered radii, or for prism `sdfType` 12
`x = sides, y = circumradius, z = half depth along local Z, w = 0`); `params1`
holds capsule B / r2.

Smooth-operation parameters are a separate array of `glm::vec4` bound at set 1,
binding 2 (`.x` = smoothing radius). See `docs/specs/composite_brush.md`.

### `VirtualSdfCacheEntryGpu` (40 B)

Experimental Shared Virtual SDF Octree cache record: `uint32_t key0..key5`
(full 192-bit field/spatial revision key), `uint32_t state` (0 empty, 1 writing,
2 ready), `float lower`, `float upper` (conservative interval bounds),
`uint32_t flags` (bit 0 valid finite bounds). Constants:
`kVirtualSdfCacheEntryBytes = 40`, `kVirtualSdfStatsCount = 32`,
`kVirtualSdfFlagLocal = 1`, `kVirtualSdfFlagShared = 2`,
`kVirtualSdfFlagStats = 4`, `kVirtualSdfMaxDepthLimit = 6`,
`kVirtualSdfStackCap = 32`. Corners/virtual AABBs are not stored; a cell is
keyed by real node, depth/octant path and material/revision in the shader.
See `docs/specs/virtual_sdf_octree.md`.

### `Material` (320 B)

Every field is a `glm::vec4`; offsets are sequential from 0 in 16-byte steps.

| Field | Offset | Contents |
|---|---|---|
| `materialFlags` | 0 | x skipEnvMap, y geometric Voronoi cells, z ambientFactor, w secondary SDF operation. |
| `mappingParams` | 16 | x mappingEnabled (0/1), y tessLevel, z invertHeight (0/1), w tessHeightScale. |
| `specularParams` | 32 | x specularStrength, y shininess. |
| `normalParams` | 48 | x flipNormalY, y swapNormalXZ, z invertWidth (all 0/1), w per-material surface mapping selector (0 Triplanar, 1 SDF Surface-Following, 2 Smoothed Geodesic Splines). |
| `tessLevelParams` | 64 | x minLevel, y maxLevel, z reflectionStrength, w displacement bounds. |
| `roughnessAOParams` | 80 | x roughnessFactor, y aoFactor, z useAO (1.0/0.0). |
| `layerParams` | 96 | x MaterialKind, y textureIndex (-1 = own layer), z displacement texture layer (-1 = own), w MaterialBlendMode. |
| `mappingOrigin` | 112 | xyz sphere center, w radius. |
| `displacementParams` | 128 | x signed amplitude (world units), y frequency/UV scale, z signed height offset (0.5 neutral), w strength [0..1]. |
| `patternParams` | 144 | x pattern type (0 texture, 1 triangles, 2 hexagons, 3 Perlin, 4 Voronoi, 5..9 platonic solids, 10..12 sphere/cone/cylinder, 13 stellated icosahedron, 14 ridged noise), y peak displacement, z world-unit repeat, w segment time. |
| `segmentParams` | 160 | xyz world-space velocity (m/s), w intensity [0..1]. |
| `patternShapeParams` | 176 | x radius, y height, z top radius, w per-cell variation [0..1] (world units for x..z). |
| `patternOrientationParams` | 192 | xyz axis, w mode (0 stroke velocity, 1 fixed). |
| `patternOptionsParams` | 208 | x capped-cylinder flag, y blend-ramp world offset, z blend-ramp world length (0 = one repeat), w CPU-precomputed conservative Lipschitz bound of the scalar pattern displacement (`MaterialPatternNamed::patternDisplacementLip`). |
| `patternBlendParams` | 224 | x target pattern id (0 none, 5..13 solid), y blend [0..1], z easing [0..1], w ramp [0..1]. |
| `patternTargetShapeParams` | 240 | x radius/circumradius, y height, z top radius, w CPU-precomputed conservative Lipschitz bound of the raw secondary SDF (`MaterialPatternNamed::secondaryCsgLip`). |
| `videoBumpParams0` | 256 | Legacy: x enabled (0/1), y `VideoBumpExtractionMode`, z `VideoBumpTransform`, w power exponent. Automotive slots (`automotive.active`): rgb linear albedo, a metallic. |
| `videoBumpParams1` | 272 | Legacy: x smoothstep edge 0, y smoothstep edge 1, z threshold, w normalized height offset. Automotive: x roughness, y clearcoat weight, z clearcoat roughness, w dielectric F0 from IOR. |
| `videoBumpParams2` | 288 | Legacy: x levels minimum, y levels maximum, z contrast multiplier, w bump strength. Automotive: x transmission, y layer opacity (transparent SDF continuation), z authored thickness (m), w micro variation. |
| `videoBumpParams3` | 304 | Legacy: x signed world height scale (metres), y world-space spatial scale (metres), z/w reserved. Automotive: rgb linear emission, a emission intensity. |

`static_assert` pins the size to 320 bytes and every listed offset. Shaders decode the struct through the split named views (`MaterialMappingNamed`, `MaterialSurfaceNamed`, `MaterialDisplacementNamed`, `MaterialPatternNamed`, `MaterialVideoBumpNamed` under `shaders/types/`). The four `videoBump*` blocks are edited by the Video Textures widget; the shader clamps them to the widget ranges. `MaterialManager::toGPU()` overwrites this block only when `MaterialProperties::automotive.active` is set (reserved studio/vehicle slots 287..547), so the legacy 320-byte record and all non-automotive materials remain byte-identical; `AutomotiveMaterialNamed.glsl` decodes the same four vec4s for those slots.

### `WaterParams` (1104 B)

69 x `glm::vec4`; `sizeof(WaterParams)` is the SSBO array stride. Legacy offsets 0..41 are unchanged; the overhaul appends `profileInfo` @672, `flowParams` @688, `flowParams2` @704, `waveProfile` @720, `waveProfile2` @736, `waveProfile3` @752, `waveBandsA[4]` @768..816, `waveBandsB[4]` @832..880, `shoreParams` @896, `shoreParams2` @912, `shoreParams3` @928, `surfaceParams` @944, `foamProfile` @960, `foamProfile2` @976, `opticsParams` @992, `opticsColor` @1008, `opticsScatter` @1024, `opticsRoughness` @1040, `opticsTurbidityColor` @1056, `weatherResponse` @1072 and `qualityParams` @1088.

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

`static_assert` pins the size to `69 * sizeof(glm::vec4)`, `alignof(WaterParams) == alignof(glm::vec4)`, the two music offsets and every appended block offset. Overhaul blocks: `profileInfo = (environmentProfile, subProfile, flowMode, simulationQuality)`; `flowParams = (dirX, dirZ, speed, turbulence)`; `flowParams2 = (obstacleInteraction, sediment, verticalDrop, deriveFlow)`; `waveProfile = (spectrumModel, componentCount, directionalSpread, crossSwellRatio)`; `waveProfile2 = (crossSwellAngleRad, grouping, phaseVariation, waveLodDistance)`; `waveProfile3 = (waveLodFade, windDirectionInfluence, windSpreadInfluence, authoredWaveHeightM)`; `waveBandsA[i] = (wavelength, amplitudeWeight, speed, steepness)`; `waveBandsB[i] = (directionOffsetRad, spread, phase, weight)`; `shoreParams = (shoaling, breakingDepth, breakingSteepness, refractionStrength)`; `shoreParams2 = (runup, backwash, swashPeriod, secondaryWave)`; `shoreParams3 = (wetSandFoam, shoreFoamStrength, 0, 0)`; `surfaceParams = (rippleScale, rippleIntensity, roughness, smallWaveDetail)`; `foamProfile = (whitecapThreshold, whitecapStrength, breakingStrength, turbulenceStrength)`; `foamProfile2 = (spread, splashStrength, 0, 0)`; `opticsParams = (turbidity, suspendedParticleDensity, underwaterVisibility, scatteringScale)`; `opticsColor = (shallowColor.rgb, shallowColorDepth)`; `opticsScatter = (scatteringColor.rgb, fresnelF0)`; `opticsRoughness = (reflectionRoughness, refractionRoughness, causticDepthScale, causticSpeed)`; `opticsTurbidityColor = (turbidityColor.rgb, 0)`; `weatherResponse = (rainResponse, rainSplashStrength, windRoughnessResponse, windWhitecapResponse)`; `qualityParams = (reflectionQuality, refractionQuality, 0, 0)`. `waveMask.x` is now kept in metres (`shoreWaveFade`); `WaterParamsPacking` converts periods exactly once at upload. Shaders read the struct through `WaterParamsNamed` (`shaders/types/WaterParamsNamed.glsl`).

### Material-mixing records (bindings 15–17)

Six structs mirror the hierarchical material-mixing tables. One `GroupMixerGpu` record configures either level; level 1 is a `MaterialGroupGpu`, level 2 a `TerrainMixerGpu`, and `MaterialMixRefGpu` resolves one brush index.

| Type | Size | Fields |
|---|---|---|
| `GroupMixerGpu` | 96 B | `glm::vec4 noise` (layer, scale, offsetX, offsetY); `glm::vec4 blend` (intensity, contrast, width, octaves); `glm::vec4 height` (influence, min, max, persistence); `glm::uvec4 flags` (x enabled, y noiseType, z blendMode); `glm::vec4 voronoi` (cellScale, jitter, border, metric); `glm::vec4 region` (center, width, bumpInfluence) |
| `MaterialVariationGpu` | 16 B | `uint32_t materialIndex`; `float weight`; `float bias`; `uint32_t flags` |
| `MaterialGroupGpu` | 224 B | `GroupMixerGpu mixer`; `MaterialVariationGpu variations[4]`; `glm::uvec4 counts` (x variation count); `glm::vec4 params` (x variationInfluence, y textureScale); `glm::vec4 vegetation` (grass, bush, ground, tree); `glm::vec4 vegetationTint` (rgb tint, w canopy) |
| `TerrainGroupEntryGpu` | 16 B | `uint32_t group`; `uint32_t primaryMaterial`; `float weight`; `uint32_t flags` |
| `TerrainMixerGpu` | 176 B | `GroupMixerGpu mixer`; `TerrainGroupEntryGpu groups[4]`; `glm::uvec4 counts` (x group count) |
| `MaterialMixRefGpu` | 16 B | `uint32_t mode`; `uint32_t index`; `uint32_t primary`; `uint32_t flags` |

`MaterialMixManager` packs all four tables; `MaterialMixRefGpu::mode` uses the `MaterialMixMode` numeric values (0 direct, 1 group, 2 terrain mix, 3 texture mix). The octree keeps one `int` per vertex; this table is the only per-brush indirection.

### Procedural texture record

`ProceduralTextureParamsGpu` (288 B) is the procedural material profile record. `qualityParams` (offset 224) packs geometry/shading detail multipliers, fBm octaves and pebble candidate radius; `lipParams` (offset 240) packs the conservative Lipschitz bound `L_q` and `1/L_q`; `cellParams` (offset 256) packs precomputed geometry cell counts + flags; `cellOffset` (offset 272) holds the constant gravel lattice offset. The pure type lives in `shaders/types/ProceduralTextureParamsGpu.glsl`; the generator binds one record at compute binding 0 (`ProceduralTextureParams.glsl`) and scene shaders read the 253-record table at set 0 binding 45 (`ProceduralMaterialTable.glsl`, included by `SceneBindings.glsl`).

| Field | Offset | Contents |
|---|---|---|
| `header` | 0 | `uvec4`: x baseMaterialIndex, y family, z subtype, w seed |
| `colorA` | 16 | rgb primaryColor, w colorVariation |
| `colorB` | 32 | rgb secondaryColor, w secondaryMix |
| `colorC` | 48 | rgb jointColor, w jointTint |
| `colorD` | 64 | rgb accentColor, w accentAmount |
| `shapeA` | 80 | x patternScale, y patternAspect, z jointWidth, w jointDepth |
| `shapeB` | 96 | x detailScale, y warp, z erosion, w bumpAmplitude |
| `shapeC` | 112 | x grainScale, y porosity, z crackAmount, w mossAmount |
| `shapeD` | 128 | x strataScale, y bevel, z edgeWear, w relief |
| `surfaceA` | 144 | x roughness, y shininess, z metallic, w wetness |
| `surfaceB` | 160 | x aoStrength, y microDetail, z roughnessVariation, w glaze |
| `extraA` | 176 | x macroScale, y fiberScale, z cellJitter, w hueJitter |
| `componentA` | 192 | x primary %, y secondary %, z joint %, w accent % (0..100) |
| `componentB` | 208 | x organicBlend [0..1], y 3D SDF relief depth (m), z reserved, w 3D SDF enabled (0/1) |

`static_assert` pins `sizeof(ProceduralTextureParamsGpu) == 288` and the header/colorA/extraA/componentA/componentB/qualityParams/lipParams/cellParams/cellOffset offsets. The generator's compute descriptor set additionally binds `STORAGE_IMAGE` `surfaceTex` (binding 1, RGBA32F), five output layer views (bindings 2–6: albedo/normal/height/roughness/AO) and one shared preview output image (binding 7). See [`../../docs/specs/procedural_materials.md`](../../docs/specs/procedural_materials.md).

## Free functions

This folder declares no free functions.

## Contracts

- Every element is 16-byte aligned and a multiple of 16 bytes, so CPU and GPU packing are identical; the C++ object is copied verbatim and `sizeof()` is the array stride. `Material`/`WaterParams` are all-`vec4`; the material-mixing records pack scalar fields into 16-byte blocks as mirrored by `MaterialMixCore.glsl`.
- `MaterialManager` converts `MaterialProperties` to `Material` and uploads the palette; `WaterRenderer` updates one `WaterParams` element per layer and uploads the array.
- Adding a field means updating the C++ struct, the GLSL struct, the named accessor and every packer in the same change.
- `Material` is bound at set 0, binding 5; `WaterParams` at set 0, binding 7 (`shaders/includes/SceneBindings.glsl`).
- The material-mixing records are bound at set 0 bindings 15 (`MaterialGroupGpu`), 16 (`TerrainMixerGpu`) and 17 (`MaterialMixRefGpu`); `GroupMixerGpu`, `MaterialVariationGpu` and `TerrainGroupEntryGpu` are embedded and have no binding of their own. Sizes are pinned by `static_assert` in every header and by `tests/material_mix_test.cpp`.
- The procedural material record is `static_assert`-pinned in its header and checked by `tests/procedural_material_test.cpp`; the generator binds one record at its private compute binding 0 and the scene binds the 253-record array at set 0 binding 45 (`ProceduralMaterialTable.glsl`).
- Related APIs: [`../ubo/API.md`](../ubo/API.md), [`../resources/API.md`](../resources/API.md), [`../../shaders/ssbo/README.md`](../../shaders/ssbo/README.md).


### Procedural SDF graph record (`ProceduralSdfGraphGpu.hpp`)

`ProceduralSdfGraphNodeGpu` (64 B; `code` 0: op/flags/inputA/inputB, `paramsA` 16, `paramsB` 32, `meta` 48: material/scaleLevel/seed/reserved), `ProceduralSdfGraphMaterialGpu` (32 B; `albedo` rgba = rgb+roughness at 0, `response` 16 = metallic/wetness/reliefScale/aoStrength) and `ProceduralSdfGraphGpu` (1760 B; `header` 0: nodeCount/base/version/outputNode, `params` 16: macro/medium/micro scales/flags, `materials[6]` 32, `nodes[24]` 224). Bound inside `ProceduralLabGpuTable.definitionGraphs[113]`/`entryGraphs[8]` at set 0 binding 46 and mirrored by `shaders/types/ProceduralSdfGraphGpu.glsl`.

### Procedural Texture Lab / Studio table (`ProceduralLabGpuTable.hpp` / `ProceduralLabEntryGpu.hpp`)

`ProceduralLabEntryGpu` (336 B; offsets: `params` 0, `coverage` 288, `identity` 304, `region` 320) embeds a 288 B `ProceduralTextureParamsGpu` profile plus `coverage = (normalized relative weight, mapping scale, blend intensity, blend softness)`, `identity = (instance id, base material, random variation, enabled)` and `region = (biome start, biome end, biome intensity, biome edge softness)` normalized along the test plane X axis.

`ProceduralLabGpuTable` (215776 B; offsets: `header` 0, `background` 16, `backgroundResponse` 32, `noiseA` 48, `noiseB` 64, `mapping` 80, `objectInvRotation` 96, `biome` 112, `entries[8]` 128, `definitionGraphs[113]` 2816, `entryGraphs[8]` 201696) is the fixed-size Procedural SDF Texture Studio table owned by `app::ProceduralTextureLabGpu` and bound at set 0 binding 46 (`shaders/ssbo/ProceduralLabTable.glsl`). All structs are `static_assert`-pinned and checked by `tests/procedural_texture_lab_test.cpp`.
