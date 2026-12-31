# `shaders/includes/procedural/common/` API

### `ProceduralSdfNoise.glsl`
- `uint procSdfHashU(uvec3)`, `uvec3 procSdfSeedVector(float)`, `float procSdfHash3Seeded(vec3, uvec3)`, `float procSdfHash3(vec3, float)`, `vec3 procSdfGradientFromHash(uint)`, `vec3 procSdfGradient3(vec3, float)`, `float procSdfGradientCornerDot(uvec3, uvec3, vec3)`, `vec3 procSdfFade(vec3)`.
- `float procTilePerlin3(vec3, vec3, float)`, `float procNoiseOctaveBudget(float, float)`, `float procOctaveWeight(int, float)`, `float procTileFbm3(...)`, `float procTileFbm3Lod(...)`, `float procSliceFbm(...)`.
- `struct ProcVoronoi3`, `ProcVoronoi3 procTileVoronoi3(vec3, vec3, float, float)`.

### `ProceduralSdfPrimitives.glsl`
- `procSdRoundBox`, `procSdSphere`, `procSdEllipsoid`, `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`, `procSdTorus`, `procSdHexPrism`, `procSdHexagon2`.
- `procOpUnion`, `procOpSmoothUnion`, `procOpSmoothSubtraction`, `procOpSmoothIntersection`.
- `procRoundBoxTop`, `procSphereTop`, `procEllipsoidTop`, `procDomeTop`, `procBarrelTop`, `procHexTop`, `procJointAO`, `procGapAO`, `procSdfOcclusion`.

### `ProceduralSdfExtendedPrimitives.glsl`
- `procSdBox`, `procSdRoundedBox`, `procSdTaperedCapsule`, `procSdTruncatedCone`, `procSdCone`, `procSdRegularPolygon2`, `procSdRegularPolygonPrism`, `procSdRoundedPebble`, `procSdCrystal`, `procSdCurvedBlade`, `procSdFracturedSolid`, `procSdOrganicShell`.
- `procSdLayerShell`, `procSdLayerUnion`, `procSdLayerSmoothUnion`, `procSdLayerIntersection`, `procSdLayerSubtract`, `procSdLayerSmoothSubtract`, `ProcSdfLayer`, `procSdfMakeLayer`, `procSdfLayerWeight`, `procSdfBlendLayers`.

### `ProceduralSdfLipschitz.glsl`
- `procLipSmoothstep`, `procLipWavePartial`, `procLipWaveScaled`, `procLipWave3`, `procLipWave1`, `procLipWarpJacobian`, `procLipschitzByWarp`, `procLipTileFbm3`, `procLipFbm3`, `procLipTileRidged3`, `procLipTileTurbulence3`, `procLipDirectional3`, `procLipAnisoFbm3`, `procLipAnalyticRipple`, `procConservativeStep`, `procLipWaveStatic`.

### `ProceduralSdfRepeat.glsl`
- `proc3WaveStatic`, `procTileRidged3/Lod`, `procTileTurbulence3/Lod`, `procTileWorley3`, `procTileDirectional3`, `procAnisoFbm3`, `procAnalyticRipple`.
- `ProcRepeat`/`procRepeat3`, `procRepeatAniso`, `ProcHexRepeat`/`procRepeatHex2`, `ProcRadial`/`procRepeatRadial2`, `procRepeatHash`, `ProcPebbleField`/`procRepeatedPebble3`, `procPebbleCellSdf`.

### `Proc3Types.glsl`
- `PROC3_TECH_UNION=0`, `PROC3_TECH_INTERSECTION=1`, `PROC3_TECH_SURFACE_SHIFT=2`.
- `struct Proc3Cell { vec3 local; vec3 cell; float hash; float hash2; float edge; }`.
- `struct Proc3Fields` (geometry-only reduced subset under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`: `sdSolid`, `sdAccent`, `macro`, `accentBias`; full adds `sdWater`, `accentMask`, `gapEstimate`, `bump`, `cellHash`, `secondaryMix`, `jointMask`, `strata`, `motif`, `waterMask`, `wetMask`, `materialStyle` = `(roughnessBias, aoBias, emissiveBias, contrastBias)`).
- `struct Proc3Sample { height, relief, albedo, roughness, metallic, ao, primaryWeight, secondaryWeight, jointWeight, accentWeight, water, wet, vec3 emissive }`.

### `Proc3Math.glsl`
- `proc3NormalizedPct`, `proc3Technique`, `proc3SurfaceShift`, `proc3Wave`, `proc3Wave1`, `proc3Fbm`, `proc3FbmLod`, `proc3DetailLod01`, `proc3Warp`; stadium material-base mapping constants/functions `PROC3_STADIUM_MATERIAL_BASE=199`, `PROC3_STADIUM_MATERIAL_LAST=252`, `PROC3_STADIUM_PROFILE_BASE=113`, `PROC3_STADIUM_PROFILE_LAST=166`, `proc3StadiumMaterialSlot(p)`, `proc3StadiumProfileId(p)`; includes `Proc3Displacement.glsl`, `Proc3Stadium.glsl` (outside geometry-only/flat) and `Proc3Appearance.glsl`.

### `Proc3Displacement.glsl` / `Proc3SubtypeDetail.glsl`
- `struct Proc3CoordinateControls { float frequency; bool local; vec3 origin; float yaw; }`, `proc3DecodeCoordinate(ProceduralTextureParamsGpu)`, `proc3CoordinateFrequency`, `proc3CoordinateWorldScale`, `proc3RotateY`.
- `proc3CoordinateTransformFields(float signedZ, vec3 origin, float yaw, vec3 worldPos, float baseWorldScale)`, `proc3CoordinateDirectionFields(float signedZ, float yaw, vec3 worldDir, float baseWorldScale)`, `proc3CoordinateWorldScaleField(float signedZ, float baseWorldScale)`, `proc3CoordinateTransform(ProceduralTextureParamsGpu, vec3 worldPos, float baseWorldScale)`, `proc3CoordinateDirection(ProceduralTextureParamsGpu, vec3 worldDir, float baseWorldScale)`. Positive `lipParams.z` = world, negative = local rigid frame (origin `cellOffset.xyz`, yaw `cellOffset.w` radians).
- `struct Proc3DisplacementControlsGpu { float positiveGain; float negativeGain; float strength; float detailScale; float noiseIntensity; float influence; int scales; }`, `proc3DecodeDisplacement(ProceduralTextureParamsGpu)` (24-bit word in `lipParams.w`: 4-bit positive gain, 4-bit negative gain, 4-bit strength, 4-bit log2 detail scale, 4-bit noise intensity, 2-bit scales-1, 2-bit influence; zero word = legacy defaults), `proc3DisplacementInfluence`, `proc3AsymmetricGain`.
- `proc3DetailFreq`, `proc3DetailWeight`, `proc3DetailHeight`, `proc3DetailHeightLipschitzQ`, `proc3DetailDisplacementMeters`, `proc3ShiftFromSignedRelief`, `proc3ShiftLipschitzWorld`, `proc3ShiftMaxAbs`, `proc3DetailMaxAbs`, `proc3DetailLipschitzWorld`.
- `proc3SubtypeFeatureParams(ProceduralTextureParamsGpu, out vec3 freqA, out vec3 freqB, out vec3 freqC, out vec3 weights)`, `proc3SubtypeDetailHeight`, `proc3SubtypeDetailLipschitzQ` — bounded integer-periodic anisotropic 3D detail per family/subtype (16 ground, 7 grass, 10 organic, etc.).

### `Proc3Appearance.glsl`
- `Proc3Sample proc3ApplyProfileAppearance(ProceduralTextureParamsGpu p, Proc3Sample s, vec3 q, float qPixel)` — full-shading-only (empty under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`) refinement shared by legacy and Graph samples: profile-role albedo palette/spatial variation, spatially varying roughness, metallic/glaze response, cavity AO, porous puddle/thin wet film response and lava/crystal emissive accents; fades periodic detail via `procNoiseOctaveBudget`.

### `Proc3Lattice.glsl`
- `proc3Cell`, `proc3Count`, `proc3CellLattice` (bit 4 of `cellParams.w` reconstructs the constant gravel offset `(0.37, 0.61, 0.19)`), `proc3CellBoundaryDistanceFields`, `proc3CellBoundaryDistance`, `proc3CellFor`.

### `Proc3Components.glsl`
- `struct Proc3Accent { float mask; float sd; }`, `Proc3Accent proc3BuildAccent(...)`.
- `struct Proc3Water { float sd; float mask; float film; }`, `Proc3Water proc3BuildWater(...)`.

### `Proc3Block.glsl`
- `float proc3ImperfectBlock(vec3 local, vec3 halfExtent, float bevelR, float hash1, float hash2, float jointWidth, float erosion, out vec3 outLocal)`.

### `Proc3Composition.glsl`
- `proc3ReliefOfFields`, `proc3ReliefField`, `proc3ComponentWeights`, `proc3LipschitzBound`, `proc3FamilySd`, `procMaterial3DSolidWorld`, `procMaterial3DSolidLipschitzWorld`, `procMaterial3DShiftWorld`, `procMaterial3DShiftLipschitzWorld`, `procMaterial3DShiftField`, `procMaterial3DField`, `procMaterial3DHeight`, `proc3ApplyProfileAppearance` composition in `proc3EvaluateFieldsLod` (applies `f.materialStyle` roughness/AO/contrast/emissive modulation and returns `Proc3Sample.emissive`), `procEvaluateMaterial3DLod`, `procEvaluateMaterial3D`.


### `Proc3StadiumCompact.glsl` (compact live-stadium variant only; included when `OCTREE_STADIUM_COMPACT_SHADE` is defined)

Included by `Proc3Math.glsl` in place of `Proc3Stadium.glsl` for the
`OctreeRaymarchShadeStadium.frag.spv` module; the full procedural module and
flat compatibility module still include the original `Proc3Stadium.glsl` so
their SPIR-V stays byte-identical.

- `float proc3StadiumDetailFade(float frequency, float qPixel)` — strict
  Nyquist detail filter: 1.0 through `0.20` cycles/pixel, smooth fade to 0.0 at
  `0.50` cycles/pixel (`qPixel <= 1e-7` keeps full detail); replaces the shared
  log2 octave budget's 0.707..1.414 above-Nyquist passband for stadium micro,
  weathering and LED pixel-grid waves.
- `void proc3StadiumCompactAcrylicOptical(const ProceduralTextureParamsGpu p, inout vec3 albedo, inout float opacity, inout float reflectionStrength)` —
  translucent acrylic roof (profile 127): `albedo *= mix(1.0, 0.18, glaze)`,
  `opacity *= mix(1.0, 0.34, glaze)`, `reflectionStrength = max(reflectionStrength, mix(0.52, 0.84, glaze))` where `glaze = clamp(p.surfaceB.w,0,1)`;
  preserves tint/panel detail and day transparency/reflection while preventing
  opaque diffuse washout under night floodlighting, without global exposure or
  light changes.
- `float proc3StadiumCompactMetallic(const ProceduralTextureParamsGpu p)` —
  `clamp(p.surfaceA.z,0,1) * (1 - 0.35*clamp(p.surfaceA.w,0,1))`, mirrors
  `Proc3Appearance.glsl` for compact live metal profiles because the flat cache
  has no metallic texture channel.
- Compact `proc3StadiumMicroHeight`, `proc3StadiumApplyWeathering` and
  `proc3StadiumLedEmission` use `proc3StadiumDetailFade` for every wave
  including soil/rock/interior/LED terms and LED pixel grid/cell emission
  (no `procNoiseOctaveBudget` above-Nyquist passband).
