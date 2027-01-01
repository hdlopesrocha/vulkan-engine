# `shaders/types/` API

Shared GLSL value types: canonical SDF/smoke/water structs and their named views, plus the enum ids consumed by the SDF dispatchers.

## Entry points / bindings

None. These headers are include-only; they declare no stage entry point, descriptor set, binding or push constant. Include the specific header you need (each is guarded) before the code that uses the type.

Canonical layout headers require no other include:

- `SdfContainer.glsl`, `SdfDefinition.glsl`, `SdfInstance.glsl`, `SdfMaterial.glsl`, `SdfGridCell.glsl`, `SdfGlyphRecord.glsl`, `SdfModel.glsl`, `Bullet.glsl`, `Smoke.glsl`, `SmokeFragBullet.glsl`
- `SdfPrimitiveType.glsl`, `SdfOpType.glsl`, `SdfDeformFlags.glsl`, `SdfMaterialType.glsl`

`SmokeFragBullet.glsl` includes `Bullet.glsl` and `Smoke.glsl` itself. `SmokeFragBullet` must remain the only declaration of that block's layout in a module.

## Functions

`waterParamsNamed(WaterParams p)` is declared in `WaterParamsNamed.glsl` (so shaders that do not include `SceneBindings.glsl` can decode the packed water block). The packed `Material` is decoded by the five split named views and their inline `materialMappingNamed()` / `materialSurfaceNamed()` / `materialDisplacementNamed()` / `materialPatternNamed()` / `materialVideoBumpNamed()` builders in the corresponding `Material*Named.glsl` headers (included by `SceneBindings.glsl`), and the helpers (`sdfModelFromInstance()`, etc.) live in [`../includes/sdf/SdfModel.glsl`](../includes/sdf/SdfModel.glsl).

## Types

### Canonical packed records

| Type | Fields (offset in bytes) | Size / contract |
|------|--------------------------|-----------------|
| `Bullet` | `vec3 start` (0, smoke-local), `float radiusStart` (12), `vec3 velocity` (16, smoke-local m/s), `float pathLength` (28), `float radiusEnd` (32), `float loopDuration` (36), `float intensity` (40), `float phase` (44) | std430, 48 B. CPU twin `src/geometry/sdf/types/Bullet.hpp`. |
| `SdfContainer` | `vec3 boundsMin` (0), `vec3 boundsMax` (16), `uint resX` (28), `uint resY` (32), `uint resZ` (36), `uint cellStart` (40), `uint flags` (44) | std430, 48 B. `boundsMax` starts at 16 because of `vec3` alignment. `flags` bit `SDF_CONTAINER_TEXT` marks opaque text glyphs (skip the smoke march dither). CPU twin `src/geometry/sdf/types/SdfContainer.hpp`. |
| `SdfGlyphRecord` | `vec4 atlasRect` (0), `vec4 localBounds` (16), `vec4 params` (32) | std430, 48 B. `atlasRect = (u0,v0,u1,v1)`, `localBounds = (minX,minY,maxX,maxY)` in em including SDF padding, `params.x = rangeEm`, `params.yz = tight outline half extents`. CPU twin `src/geometry/sdf/types/SdfGlyphRecord.hpp`. |
| `SdfDefinition` | `vec4 params0` (0), `vec4 params1` (16), `uint prim` (32), `uint op` (36), `uint deformFlags` (40), `float smoothK` (44) | std430, 48 B. `prim`/`op`/`deformFlags` ids from the matching enum headers. CPU twin `src/geometry/sdf/types/SdfDefinition.hpp`. |
| `SdfGridCell` | `uint offset` (0), `uint count` (4) | std430, 8 B, no padding. CPU twin `src/geometry/sdf/types/SdfGridCell.hpp`. |
| `SdfInstance` | `vec3 position` (0), `float scale` (12), `vec3 rotation` (16, euler radians), `float heightScale` (28), `float radiusScale` (32), `float intensity` (36), `float seed` (40), `uint defIdx` (44), `uint matIdx` (48), `uint containerIdx` (52), `uint glyphIdx` (56), `vec3 boundsMin` (64), `vec3 boundsMax` (80) | std430, 96 B; `glyphIdx` fills the old 56..64 gap and selects a `SdfGlyphRecord` for `SDF_PRIM_TEXT_GLYPH`; 60..64, 76..80, 92..96 are implicit padding. CPU twin `src/geometry/sdf/types/SdfInstance.hpp`. |
| `SdfMaterial` | `vec4 baseColor` (0), `float roughness` (16), `float metallic` (20), `float opacity` (24), `uint mode` (28), `vec3 emission` (32), `float emissionIntensity` (44), `float density` (48), `float absorption` (52), `float scattering` (56), `float tempScale` (60), `float noiseScale` (64), `float turbulence` (68), `float riseSpeed` (72), `float textureLayer` (76), `float textureTiling` (80) | std430, 96 B; 84..96 padding. `mode` ids from `SdfMaterialType.glsl`. CPU twin `src/geometry/sdf/types/SdfMaterial.hpp`. |
| `SdfModel` | `vec3 translation`, `vec3 rotation` (XYZ euler radians, `R = Rx*Ry*Rz`), `vec3 scale` (per-axis local→world) | Local value type (36 B unpacked; not an SSBO record). No CPU twin header; helpers in [`../includes/sdf/SdfModel.glsl`](../includes/sdf/SdfModel.glsl). |
| `Smoke` | `growthDuration` (0), `loopDuration` (4), `dissipation` (8), `noiseScale` (12), `noiseStrength` (16), `noiseWarp` (20), `vec2 wind` (24, local frame), `densityScale` (32), `tunnelStrength` (36), `tunnelFalloff` (40), `wakeStrength` (44), `wakeDissipation` (48), `wakeRadius` (52), `wakeExpansion` (56), `wakeLength` (60), `pressureRadius` (64), `pressureStrength` (68), `rippleAmp` (72), `rippleFreq` (76), `turbScale` (80), `turbStrength` (84), `turbSpeed` (88), `uint shadowSamples` (92), `shadowStrength` (96), `heatStrength` (100), `uint shape` (104), `vec3 smokeColor` (112), `vec3 goldDeep` (128), `goldSpecPower` (140), `vec3 goldBright` (144), `goldPatternScale` (156), `goldSpecStrength` (160), `goldFresnelBoost` (164), `goldWarmFloor` (168), `goldNormalDistort` (172) | std430, 176 B; 108..112 and 124..128 padding. CPU twin `src/geometry/sdf/types/Smoke.hpp`. |
| `SmokeFragBullet` | `Smoke tuning` (0), `Bullet bullets[8]` (176, stride 48), `vec3 worldPos` (560), `float worldScale` (572), `vec3 rotCol0` (576), `vec3 rotCol1` (592), `vec3 rotCol2` (608), `float tracerActive` (620), `vec4 tracerSphere` (624), `vec4 tracerMeta` (640) | std430, 656 B. CPU twin `src/geometry/sdf/types/SmokeFragBullet.hpp`. |
| `DebugCubeInstanceData` | `mat4 model` (0), `vec4 color` (64) | Instance payload, 80 B. Debug cube renderer only; no shared CPU header. |
| `DebugSdfInstanceData` | `mat4 model` (0), `vec4 sdf0` (64), `vec4 sdf1` (80), `vec4 meta` (96; `meta.x` = brush index as float) | Instance payload, 112 B. Debug SDF renderer only; no shared CPU header. |

### Named views (same bytes, descriptive fields)

| Type | Fields | Contract |
|------|--------|----------|
| `MaterialMappingNamed` (`materialMappingNamed()`) | `mappingEnabled`, `tessLevel`, `invertHeight`, `tessHeightScale`, `flipNormalY`, `swapNormalXZ`, `invertWidth`, `surfaceMappingMode` (0 Triplanar, 1 SDF, 2 Spline), `vec4 mappingOrigin`, `minLevel`, `maxLevel` | Decoded view over [`../ssbo/Material.glsl`](../ssbo/Material.glsl) (`mappingParams`, `normalParams`, `mappingOrigin`, `tessLevelParams.xy`) in `MaterialMappingNamed.glsl`. Pass by value; unread fields are dropped. |
| `MaterialSurfaceNamed` (`materialSurfaceNamed()`) | `skipEnvMap`, `ambientFactor`, `specularStrength`, `shininess`, `bumpMixScale`, `bumpMixBias`, `bumpMixTransition`, `reflectionStrength`, `roughnessFactor`, `aoFactor`, `useAO`, `kind`, `textureIndex`, `blendMode` | Decoded view over [`../ssbo/Material.glsl`](../ssbo/Material.glsl) (`materialFlags`, `specularParams`, `roughnessAOParams`, `tessLevelParams.z`, `layerParams`) in `MaterialSurfaceNamed.glsl`. |
| `MaterialDisplacementNamed` (`materialDisplacementNamed()`) | `displacementAmplitude`, `displacementFrequency`, `displacementOffset`, `displacementStrength`, `displacementBounds`, `displacementTexture` | Decoded view over [`../ssbo/Material.glsl`](../ssbo/Material.glsl) (`displacementParams` plus reserved `tessLevelParams.w` bounds and `layerParams.z` texture layer) in `MaterialDisplacementNamed.glsl`. |
| `MaterialPatternNamed` (`materialPatternNamed()`) | `displacementPattern`, `voronoiGeometric`, `displacementPatternOperation`, `displacementPatternDisplacement`, `displacementPatternRepeat`, `displacementSegmentTime`, `vec3 displacementSegmentVelocity`, `displacementSegmentIntensity`, `displacementPatternRadius`, `displacementPatternHeight`, `displacementPatternTopRadius`, `displacementPatternVariation`, `vec3 displacementPatternAxis`, `displacementPatternAxisMode`, `displacementPatternCaps`, `displacementPatternTarget`, `displacementPatternBlend`, `displacementPatternBlendEasing`, `displacementPatternBlendRamp`, `displacementPatternBlendRampOffset`, `displacementPatternBlendRampLength`, `displacementPatternTargetRadius`, `displacementPatternTargetHeight`, `displacementPatternTargetTopRadius`, `secondaryCsgLip`, `patternDisplacementLip` | Decoded view over [`../ssbo/Material.glsl`](../ssbo/Material.glsl) pattern/segment/blend blocks in `MaterialPatternNamed.glsl`. `secondaryCsgLip`/`patternDisplacementLip` are the CPU-precomputed conservative secondary-SDF and scalar-pattern-offset Lipschitz bounds from `patternTargetShapeParams.w`/`patternOptionsParams.w` (`MaterialManager::toGPU`). |
| `MaterialVideoBumpNamed` (`materialVideoBumpNamed()`) | `videoBumpEnabled`, `videoBumpExtraction`, `videoBumpTransform`, `videoBumpPower`, `videoBumpSmoothstepEdge0`, `videoBumpSmoothstepEdge1`, `videoBumpThreshold`, `videoBumpHeightOffset`, `videoBumpLevelsMin`, `videoBumpLevelsMax`, `videoBumpContrast`, `videoBumpStrength`, `videoBumpWorldHeightScale`, `videoBumpSpatialScale` | Decoded view over [`../ssbo/Material.glsl`](../ssbo/Material.glsl) `videoBumpParams0..3` in `MaterialVideoBumpNamed.glsl`; edited by the Video Textures widget. |
| `WaterParamsNamed` (`waterParamsNamed()`) | `refractionStrength`, `fresnelPower`, `transparency`, `reflectionStrength`, `waterTint`, `noiseScale`, `noiseOctaves`, `noisePersistence`, `noiseTimeSpeed`, `noiseLacunarity`, `specularIntensity`, `specularPower`, `glitterIntensity`, `enableBlur`, `blurRadius`, `blurDepthScale`, `tessNoiseInfluence`, `bumpAmplitude`, `depthFalloff`, `enableReflection`, `enableRefraction`, `uniformReflection`, `reflectionSkipWeight`, `tessNearDist`, `tessFarDist`, `tessMinLevel`, `tessMaxLevel`, `vec3 causticColor`, `causticSoftness`, `causticIntensity`, `vec3 absorption`, `absorptionScale`, `waterIor`, `maxThickness`, `shoreFadeDepth`, `enableWaves`, `enableFoam`, `enableVolumetric`, `vec2 waveDirection`, `breakerWidth`, `wavePeriodScale`, `shoreWaveFade`, `shoreWaveSlope`, `waveSteepness`, `waveCrestSharpness`, `rippleHeight`, `windWaveResponse`, `windWaveReference`, `windWaveShallow`, `vec3 waterColor`, `waveSpeed`, `waveAmplitude`, `shoreGradientStep`, `foamCrestThreshold`, `foamTrailPhase`, `foamDecay`, `foamColorAmount`, `foamNoisePeriodScale`, `foamNoiseSpeed`, `foamNoiseAmount`, `foamMaskFloor`, `foamDiffuseFloor`, `foamAmbient`, `foamContactWidth`, `foamContactAmount`, `foamContactAlpha`, `foamContactFloor`, `foamEdge`, `foamCoverage`, `vec3 foamColor`, `volumetricStrength`, `volumetricDensity`, `volumetricPhaseG`, `vec3 volumetricColor`, `tintShoreFadeDepth`, `audioAmplitude`, `bassEnergy`, `midEnergy`, `highEnergy`, `beatIntensity`, `musicReactive` | Decoded view over [`../ssbo/WaterParams.glsl`](../ssbo/WaterParams.glsl); built by `waterParamsNamed()`. Fields ending in `Scale` are 1/period. |
| `DebugCubeInstanceDataNamed` | `mat4 model`, `vec3 color` | Named view over `DebugCubeInstanceData`; no packed layout. |
| `DebugSdfInstanceDataNamed` | `mat4 model`, `sdfCorner0..sdfCorner7`, `int brushIndex` | Named view over `DebugSdfInstanceData`; unpacks `sdf0.xyzw`/`sdf1.xyzw` and `meta.x`. |

### Shader-internal value types (no CPU mirror)

| Type | Fields | Contract |
|------|--------|----------|
| `SmokeBulletFX` | `float thin`, `vec3 displace`, `float wave`, `float wake`, `float turb`, `float compress`, `float heat` | 9 floats (36 B unpacked). Returned by `smokeBulletFX()`. |
| `SmokeBulletState` | `bool live`, `bool headOnPath`, `float traveled`, `float age` | Per-bullet runtime state from `smokeBulletState()`. |
| `SmokeSample` | `float density`, `sdf`, `bullet`, `tunnel`, `pressure`, `wave`, `turb`, `wake`, `finalD`, `heat` | 10 floats (40 B unpacked). Returned by `smokeSampleDensity()`. |
| `WaterWaveField` | `float height`, `vec3 grad` (y = 0), `float foam`, `float contact`, `float calmMask`, `float swell`, `float swellSlope`, `float breaking`, `float steepness`, `vec2 disp` | 52 B unpacked. `foam`/`contact` are returned as 0 by the Gerstner train; `breaking`/`steepness` are unused diagnostics. |

### Enums and flags

| Type | Values | Contract |
|------|--------|----------|
| `SDF_PRIM_*` (`SdfPrimitiveType.glsl`) | `SPHERE 0`, `BOX 1`, `ROUNDED_BOX 2`, `CAPSULE 3`, `CYLINDER 4`, `CONE 5`, `TORUS 6`, `PLANE 7`, `FLAME 8`, `SMOKE 9`, `GRASS 11`, `TEXT_GLYPH 12`, `LEAF_CLUSTER 13` | Stable ids; 10 was the retired rock primitive and stays a gap. `GRASS` is the wind-reactive SDF-repetition grass/flower/small-plant patch and `LEAF_CLUSTER` the wind-reactive 3D repeated leaf-cluster crown (both evaluated via `includes/sdf/SdfVegetation.glsl` directly from `SdfRenderer.frag`); `TEXT_GLYPH` samples set=1 binding=12 through `SdfInstance.glyphIdx` and extrudes along local Z. CPU twin `src/geometry/sdf/types/SdfPrimitiveType.hpp`. |
| `SDF_OP_*` (`SdfOpType.glsl`) | `UNION 0`, `INTERSECTION 1`, `SUBTRACTION 2`, `SMOOTH_UNION 3`, `SMOOTH_INTERSECTION 4`, `SMOOTH_SUBTRACTION 5`, `INTERPOLATION 6` | Dispatch ids for `sdfCombine()`. CPU twin `src/geometry/sdf/types/SdfOpType.hpp`. |
| `SDF_DEFORM_*` (`SdfDeformFlags.glsl`) | `NOISE (1u << 0)`, `TWIST (1u << 1)`, `BEND (1u << 2)`, `TAPER (1u << 3)`, `REPEAT (1u << 4)` | Bit flags in `SdfDefinition.deformFlags`. CPU twin `src/geometry/sdf/types/SdfDeformFlags.hpp`. |
| `SDF_MAT_*` (`SdfMaterialType.glsl`) | `SURFACE 0u`, `EMISSIVE 1u`, `VOLUME 2u`, `TRANSPARENT 3u` | Material shading mode (`SdfMaterial.mode`). CPU twin `src/geometry/sdf/types/SdfMaterialType.hpp`. |

## Procedural material record (`ProceduralTextureParamsGpu.glsl`)

288-byte std430 profile (`header`, `colorA-D`, `shapeA-D`, `surfaceA-B`, `extraA`, `componentA`, `componentB`, `qualityParams`, `lipParams`, `cellParams`, `cellOffset`) shared by the generator adapter and the scene profile table at set 0 binding 45; CPU twin `src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp`.

## Contracts

- The canonical records are byte-for-byte twins of the named CPU headers; the C++ side enforces size and offset with `static_assert`. Change both sides together.
- std430 rules apply: `vec3`/`vec4` align to 16 B, struct size rounds up to a multiple of 16, and the documented padding is implicit (no pad members).
- `*Named` views reinterpret the same bytes through the one builder (the owning `*Named.glsl` decoder, the split `material*Named()` builders or the debug renderer's local builder). The packed array stays untouched; the view is passed by value.
- Primitive and operation ids are append-only/stable; retired ids remain gaps.
- `SdfModel` maps local SDF space to world (`translate * rotate * scale`); primitives never transform points themselves. Rotation is intrinsic XYZ (`sdfEulerMat`).
- `SmokeFragBullet` owns the only declaration of the smoke state block (set 1 binding 8) when included by the SDF renderer.
- Related API: [`../ubo/API.md`](../ubo/API.md), [`../ssbo/API.md`](../ssbo/API.md), [`../includes/sdf/API.md`](../includes/sdf/API.md), [`../includes/weather/API.md`](../includes/weather/API.md). Design notes: [`../../docs/`](../../docs/).


## Procedural Texture Lab structs (`ProceduralLabGpu.glsl`)

- `struct ProceduralLabEntryGpu { ProceduralTextureParamsGpu params; vec4 coverage; vec4 identity; vec4 region; };` — 336 B: `coverage = (normalized relative weight, mapping scale, blend intensity, blend softness)`, `identity = (instance id, base material, random variation, enabled)`, `region = (biome start, biome end, biome intensity, biome edge softness)`.
- `struct ProceduralLabGpuTable { uvec4 header; vec4 background; vec4 backgroundResponse; vec4 noiseA; vec4 noiseB; vec4 mapping; vec4 objectInvRotation; vec4 biome; ProceduralLabEntryGpu entries[8]; ProceduralSdfGraphGpu definitionGraphs[113]; ProceduralSdfGraphGpu entryGraphs[8]; };` — 215776 B (2816 B base + graph pools); `header = (activeCount, style, noiseAlgorithm, distributionSeed)`, `background = (rgb, backgroundCoverage)`, `backgroundResponse = (roughness, metallic, materialCoverage, mappingScale)`, `noiseA = (noiseScale, frequency, octaves, persistence)`, `noiseB = (domainWarp, cellJitter, contrast, transitionSoftness)`, `mapping = (space, inverseObjectScale, maxBoundLq, maxLiveRelief)`, `biome = (testPlaneHalfSpan, organicBoundaryWarp, 0, 0)`. CPU twins in `src/render/gpu/ssbo/ProceduralLabEntryGpu.hpp` / `ProceduralLabGpuTable.hpp`.


## Procedural SDF graph and studio table (`ProceduralSdfGraphGpu.glsl`, `ProceduralLabGpu.glsl`)

- `ProceduralSdfGraphNodeGpu` (64 B): `uvec4 code` (op, flags bit0 enabled, inputA, inputB), `vec4 paramsA`, `vec4 paramsB`, `uvec4 meta` (material slot, scale level 0/1/2, seed, reserved).
- `ProceduralSdfGraphMaterialGpu` (32 B): `vec4 albedo` (rgb + roughness), `vec4 response` (metallic, wetness, relief scale, AO strength).
- `ProceduralSdfGraphGpu` (1760 B): `uvec4 header` (node count, base id, version, output node), `vec4 params` (macro/medium/micro scale, flags), `ProceduralSdfGraphMaterialGpu materials[6]`, `ProceduralSdfGraphNodeGpu nodes[24]`.
- `ProceduralLabEntryGpu` (336 B): 288 B `ProceduralTextureParamsGpu params`, `coverage` (normalized weight, mapping scale, intensity, softness), `identity` (instance id, base, variation, enabled), `region` (biome start/end/intensity/softness).
- `ProceduralLabGpuTable` (215776 B): 128 B header+biome block, `entries[8]`, `definitionGraphs[113]`, `entryGraphs[8]` (offsets 0/128/2816/201696).

## Compressed SDF GPU table (`SdfCompressionGpu.glsl`)

Binding-free mirrors of the flat v2 compressed-SDF GPU table (no includes). CPU twins live in `src/geometry/octree/compression/gpu_types/`; the table buffer layout is declared in [`../ssbo/SdfCompressionTable.glsl`](../ssbo/SdfCompressionTable.glsl) and decoded by [`../includes/octree/SdfCompression.glsl`](../includes/octree/SdfCompression.glsl).

| Type | Size | Fields / contract |
|------|------|-------------------|
| `SdfCompressedGpuHeader` | 64 B | `magic` (`0x53434750` "SCGP"), `version` (2 for scene tables), `templateCount`, `instanceCount`, `lodCount`, `payloadWordCount`, `payloadOffsetWords`, `flags` (bit 0 active, bit 1 explicit LOD, bit 2 automatic LOD, bit 3 LOD hysteresis, bits 8..15 debug view); template `flags` bit0 Morton dense order, bit1 predecoded dense, `errorBounds` (max/rms/surface displacement/normal degrees), `reserved` (x/y = scene-root count and explicit LOD level as float bit patterns, z = max screen-space error, w = hysteresis band). |
| `SdfCompressedGpuTemplate` | 96 B | `kind`, `encoding` (`SdfCompressedGpuEncoding` 0..12), `payloadOffsetWords` (relative to `header.payloadOffsetWords`), `payloadWordCount`, `lodOffset`, `lodCount`, `resolution`, `flags`, `errorBounds` (max/rms/surface displacement/conservative error in `w`), `evalInfo` (`x` = GPU eval cost, `y` = Lipschitz estimate), `extra` (`xyz` = localMax, `w` reserved), `localBounds` (`xyz` = localMin, `w` reserved). |
| `SdfCompressedGpuLod` | 32 B | `level`, `kind` (`SdfCompressedGpuEncoding`), `payloadOffsetWords`, `payloadWordCount`, `maxSdfError`, `rmsSdfError`, `surfaceErrorEstimate`, `gpuEvalCost`. |
| `SdfCompressedGpuInstance` | 96 B | `templateId`, `lodLevel`, `brushIndex`, `textureType`, `position` (`xyz` world min, `w` = sourceNode), `scale` (`xyz` world-axis extent, `w` = hasMaterialOverride 1/0), `rotation` (normalized `w,x,y,z` quaternion), `materialData` (`data.xy`, `shapeScale.xy`), `hsv` (`rgb`, `w` = `shapeScale.z`). |

Constants: `SC_HEADER_WORDS = 16`, `SC_TEMPLATE_WORDS = 24`, `SC_LOD_WORDS = 8`, `SC_INSTANCE_WORDS = 24`; encodings `SC_ENCODING_DENSE = 0`, `SC_ENCODING_STRUCTURAL = 1`, `SC_ENCODING_FOURIER = 2`, `SC_ENCODING_LOWRANK = 3`, `SC_ENCODING_DECODED_DENSE = 4`, `SC_ENCODING_WAVELET = 5`, `SC_ENCODING_PROGRESSIVE = 6`, `SC_ENCODING_ORIGINAL_TREE = 7`, `SC_ENCODING_LORENZO = 8`, `SC_ENCODING_BLOCK_FLOAT = 9`, `SC_ENCODING_ADAPTIVE_QUANT = 10`, `SC_ENCODING_COMPACT_STRUCTURAL = 11`, `SC_ENCODING_PREDECODED_DENSE = 12`; template flags `SC_TEMPLATE_FLAG_MORTON = 1`, `SC_TEMPLATE_FLAG_PREDECODED = 2`.

Flat table order: header, templates (24 words each), instances (24 words each), LODs (8 words each), optional scene-root records (4 words / 16 B each, appended after the LODs; not declared as a GLSL struct — `SdfCompression.glsl` decodes them with `scWord`), then payload at `header.payloadOffsetWords`.

`AutomotiveMaterialNamed.glsl`: constants `AUTOMOTIVE_MATERIAL_BASE = 287`, `AUTOMOTIVE_MATERIAL_END = 548`, `isAutomotiveMaterialBase()`, `AutomotiveMaterial` and `decodeAutomotiveMaterial(Material)` for the reserved automotive material slots.
