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
- `struct Proc3Fields` (geometry-only reduced subset under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`: `sdSolid`, `sdAccent`, `macro`, `accentBias`; full adds `sdWater`, `accentMask`, `gapEstimate`, `bump`, `cellHash`, `secondaryMix`, `jointMask`, `strata`, `motif`, `waterMask`, `wetMask`).
- `struct Proc3Sample { height, relief, albedo, roughness, metallic, ao, primaryWeight, secondaryWeight, jointWeight, accentWeight, water, wet }`.

### `Proc3Math.glsl`
- `proc3NormalizedPct`, `proc3Technique`, `proc3SurfaceShift`, `proc3Wave`, `proc3Wave1`, `proc3Fbm`, `proc3FbmLod`, `proc3DetailLod01`, `proc3Warp`.

### `Proc3Lattice.glsl`
- `proc3Cell`, `proc3Count`, `proc3CellLattice`, `proc3CellBoundaryDistanceFields`, `proc3CellBoundaryDistance`, `proc3CellFor`.

### `Proc3Components.glsl`
- `struct Proc3Accent { float mask; float sd; }`, `Proc3Accent proc3BuildAccent(...)`.
- `struct Proc3Water { float sd; float mask; float film; }`, `Proc3Water proc3BuildWater(...)`.

### `Proc3Block.glsl`
- `float proc3ImperfectBlock(vec3 local, vec3 halfExtent, float bevelR, float hash1, float hash2, float jointWidth, float erosion, out vec3 outLocal)`.

### `Proc3Composition.glsl`
- `proc3ReliefOfFields`, `proc3ReliefField`, `proc3ComponentWeights`, `proc3LipschitzBound`, `proc3FamilySd`, `procMaterial3DSolidWorld`, `procMaterial3DSolidLipschitzWorld`, `procMaterial3DShiftWorld`, `procMaterial3DShiftLipschitzWorld`, `procMaterial3DShiftField`, `procMaterial3DField`, `procMaterial3DHeight`, `proc3EvaluateFieldsLod`, `procEvaluateMaterial3DLod`, `procEvaluateMaterial3D`.
