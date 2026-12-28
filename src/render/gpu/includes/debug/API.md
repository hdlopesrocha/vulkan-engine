# `vulkan/includes/debug/` API

Host-side debug-view identifiers shared by the settings UI and the shader shading paths.

## Classes

This folder declares no classes.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `DebugMode` (`enum class DebugMode : int`) | `DebugMode.hpp` | See the value table below; `Count = 172` | Canonical debug view ID. `None = 0` is normal shading. Order and values must match `../../../shaders/includes/DebugModes.glsl`. |
| `kDebugModeNames` | `DebugMode.hpp` | `inline constexpr const char* kDebugModeNames[]` | One display string per view value `0..171`, in enum order. `static_assert` requires exactly `DebugMode::Count` entries. |

`DebugMode` enumerators:

| Value | Enumerator | View |
|---|---|---|
| 0 | `None` | Normal render. |
| 1 | `ShadingNormal` | Solid: material-perturbed world normal; water: displaced wave normal. |
| 2 | `GeometricNormal` | Solid: interpolated base normal; water: undisplaced base normal. |
| 3 | `FaceNormal` | Derivative face normal. |
| 4 | `Albedo` | Solid: blended albedo actually shaded. |
| 5 | `NormalMap` | Solid: raw normal-map samples. |
| 6 | `HeightMap` | Solid: final height/bump sample. |
| 7 | `Roughness` | Solid: roughness value times material factor. |
| 8 | `AmbientOcclusion` | Solid ambient occlusion. |
| 9 | `TriplanarWeights` | Solid: RGB projection blend weights. |
| 10 | `MaterialIndex` | Solid: brush/texture index palette; water: water layer id. |
| 11 | `UV` | Solid texture UVs. |
| 12 | `NdotL` | `max(dot(N, L), 0)`. |
| 13 | `LightVector` | Direction to the sun packed to RGB. |
| 14 | `Shadow` | Solid shadow term; water always 0 by design. |
| 15 | `ReflectionColor` | Solid: env reflection times Fresnel; water: reflection used. |
| 16 | `ReflectionVector` | View reflection direction packed to RGB. |
| 17 | `Fresnel` | Solid reflection mix factor; water Schlick Fresnel term. |
| 18 | `TessHeat` | Solid tessellation-level heatmap. |
| 19 | `SkyReflection` | Water: raw equirect sky sample. |
| 20 | `RefractionColor` | Water: refracted scene colour before aerial fade. |
| 21 | `WaterNoise` | Water refraction noise. |
| 22 | `Displacement` | Water wave displacement. |
| 23 | `Thickness` | Normalized water thickness. |
| 24 | `Absorption` | Beer-Lambert transmittance. |
| 25 | `Caustics` | Final caustic mask. |
| 26 | `DepthSource` | Which branch produced the water thickness. |
| 27 | `WaterCompose` | Water tint / mirror / thickness channels. |
| 28 | `WaterColor` | The single water tint (one region). |
| 29 | `WaterDepthSources` | R solid-scene depth drop, G water back-face drop, B final depth. |
| 30 | `SceneDepth` | Linear/far grayscale scene depth. |
| 31 | `ReflectionSource` | Which branch resolved the water reflection. |
| 32 | `WaterSlope` | Swell along-shore slope (R signed, G magnitude). |
| 33 | `WaterContact` | Swell profile (R) plus shoreline contact foam (G). |
| 34 | `WaterSwell` | Sine swell profile (R) and along-shore slope (G). |
| 35 | `WaterFoamMask` | Whitewater (R) and shoreline contact (G) coverage. |
| 36 | `WaterSpecularNoise` | Highlight perturbation (R), glitter (G), sun-lobe gate (B). |
| 37 | `ShoreDirection` | Direction of decreasing depth in RGB plus a measured/fallback flag. |
| 38 | `WaterGerstner` | R wave height, G analytic slope magnitude, B horizontal pinch. |
| 39 | `VegetationLod` | Red billboard fragment, blue impostor fragment. |
| 40 | `CloudSdf` | Cloud SDF sign: blue inside, white boundary, red outside. |
| 41 | `CloudBaseDensity` | Base shape-noise band, grayscale. |
| 42 | `CloudCoverage` | Coverage-remapped field, grayscale. |
| 43 | `CloudWarp` | Domain-warp magnitude, grayscale. |
| 44 | `CloudErosion` | Edge-erosion factor, grayscale. |
| 45 | `CloudFinalDensity` | Full evaluated density, grayscale. |
| 46 | `CloudLighting` | Sun transmittance at the probe, grayscale. |
| 47 | `CloudShadows` | `cloudShadowAt` at the probe point, grayscale. |
| 48 | `CloudSteps` | Ray-march density-evaluation heat (red). |
| 49 | `CloudSkip` | Fraction marched via SDF empty-space jumps (green). |
| 50 | `OctreeSdfRaymarch` | Per-layer colour plus leaf-cell grid/LoD and fallback flags; forces the octree raymarch path. |
| 51 | `OriginalSdfSurface` | Base isosurface with displacement bypassed. |
| 52 | `DisplacementMagnitude` | Signed offset divided by material bound (blue in, red out). |
| 53 | `DisplacementBounds` | Green inside the conservative band, red outside. |
| 54 | `DisplacedNormals` | `normal(grad(base - displacement))`. |
| 55 | `DisplacementIterations` | March iteration heat. |
| 56 | `DisplacementStep` | Accepted-hi step length heat. |
| 57 | `DisplacementResidual` | Absolute `F` at the refined hit divided by the hit epsilon. |
| 58 | `DisplacementShadow` | SDF shadow term plus shadow-ray step heat. |
| 59 | `PrimaryLod` | Effective primary-hit cell size, normalized per root. |
| 60 | `ShadowLod` | Inherited shadow cell size (must equal `PrimaryLod`). |
| 61 | `ShadowVisibility` | `1 - SDF shadow term` (green lit, red blocked). |
| 62 | `ShadowDistance` | Shadow-ray occluder distance heat. |
| 63 | `ShadowLodMissing` | Red where no exact inherited-LoD cell exists. |
| 64 | `PrimaryMarchIterations` | Primary camera-march step heat of the split trace record (`rmDebugIterations / 1024`, blue low → green mid → red high); runs the split pair, not the single-pass telemetry path. |
| 65 | `MaterialGroup` | Dominant Material Group id, stable hue. |
| 66 | `GroupMixerMask` | Level-1 variation weights of the primary group (RGB). |
| 67 | `TerrainMixerMask` | Level-2 group partition (RGB). |
| 68 | `FinalBlendWeights` | Final normalized group contributions (RGB). |
| 69 | `MaterialVariation` | Dominant texture variation id, palette colour. |
| 70 | `VegetationGrassDensity` | Grass tuft density from the terrain mix. |
| 71 | `VegetationBushDensity` | Bush/understory density. |
| 72 | `VegetationGroundDensity` | Ground-cover density. |
| 73 | `VegetationTreeDensity` | Tree density. |
| 74 | `VegetationCanopy` | Canopy coverage (understory attenuation). |
| 75 | `VegetationType` | Dominant vegetation kind (grass/bush/ground/tree). |
| 76 | `ForestCoverage` | Green where the hit material is the Forest Floor group (OSM woodland). |
| 77 | `HitLod` | Accepted raymarch hit cell level, one hue per level. |
| 78 | `VisibilityState` | Per-pixel visibility-map state: gray unresolved, yellow transparent, green opaque, red terminated; resolved class-mask bits tint blue. Runs on both split shading pipelines. |
| 80 | `SurfaceMappingCheckerboard` | World-metre checkerboard of generated mapping UV. |
| 81 | `SurfaceMappingUVDensity` | UV derivative density heatmap. |
| 82 | `SurfaceMappingTangent` | World-space parallel-transported / spline tangent. |
| 83 | `SurfaceMappingBitangent` | World-space bitangent (right-handed with normal). |
| 84 | `SurfaceMappingNormal` | Geometric normal basis of the mapping frame. |
| 85 | `SurfaceMappingSeeds` | Nearest seed id and seed positions (Implicit UVs). |
| 86 | `SurfaceMappingChartOrigins` | Chart origin positions (Smoothed Geodesic Splines). |
| 87 | `SurfaceMappingChartBoundaries` | Chart radius/validity boundary contour. |
| 88 | `SurfaceMappingChartOverlap` | Number of overlapping valid charts. |
| 89 | `SurfaceMappingChartIds` | Stable hash colour of the winning chart id. |
| 90 | `SurfaceMappingInvalid` | Red where the selected mapping has no valid patch. |
| 91 | `SurfaceMappingFallback` | Yellow where Triplanar fallback is active. |
| 92 | `SurfaceMappingSteps` | Geodesic walk / inverse iteration count heat. |
| 93 | `SurfaceMappingCurvature` | SDF directional curvature heat. |
| 94 | `SurfaceMappingDistortion` | UV Jacobian anisotropy heat. |
| 95 | `SdfCombined` | Final combined SDF geometry/material field. |
| 96 | `SdfLayers` | Solid/joint/accent/water layer provenance. |
| 97 | `SdfComponents` | Primary/secondary/joint/accent/water weights. |
| 98 | `SdfRepetitionCells` | Repetition-cell grid overlay on the SDF surface. |
| 99 | `SdfCellIds` | Per-cell hash colour + grid lines. |
| 100 | `SdfDistance` | Signed SDF distance (blue inside, red outside). |
| 101 | `SdfNormal` | Final composite SDF shading normal. |
| 102 | `SdfMaterialWeights` | Material transition/layer weights. |
| 103 | `SdfLayerThickness` | Snow/water layer thickness heat. |
| 104 | `SdfGeometricRelief` | Normalised geometric relief heat. |
| 105 | `SdfLipschitz` | Conservative Lipschitz bound heat. |
| 106 | `SdfIterations` | March iteration/evaluation heat (solid path). |
| 107 | `SdfEvaluationCount` | Field evaluation/cell hash heat. |
| 108 | `SdfEmptySkip` | Empty-space skip / cell occupancy indicator. |
| 109 | `SdfDetailLod` | Active quality/detail filter indicator. |
| 110 | `SdfShadowConsistency` | Secondary-ray/SDF consistency check. |
| 111 | `SdfWireframe` | SDF repetition wireframe + contour overlay. |
| 112 | `SdfSeam` | Seam/discontinuity diagnostic. |
| 113 | `SnowWetness` | Solid: melt-crust wetness (R) and snow coverage (G). |
| 114 | `SurfaceWetness` | Solid: snow melt wetness (R), procedural wet film (G), standing puddle (B). |
| 115 | `VegetationClump` | Solid: world-space vegetation clump field (0.55..1). |
| 116 | `MoonPhysicalDiameter` | Physical lunar angular diameter (degrees) heat. |
| 117 | `MoonApparentDiameter` | Apparent artistic angular diameter (degrees) heat. |
| 118 | `MoonMagnification` | Artistic Moon Illusion magnification factor heat. |
| 119 | `MoonElevation` | Physical Moon elevation heat. |
| 120 | `MoonRefraction` | Atmospheric refraction lift (arcminutes) heat. |
| 121 | `MoonCompression` | Vertical atmospheric compression amount heat. |
| 122 | `MoonTransmittance` | Atmospheric transmittance colour along the lunar path. |
| 123 | `MoonIllumination` | Illuminated fraction heat. |
| 124 | `MoonlightIntensity` | Derived Moonlight radiance/intensity heat. |
| 125 | `MoonlightDirection` | Physical unit direction toward the Moon (RGB). |
| 126 | `MoonShadowContribution` | Solid path: Moonlight shadow visibility (1 lit, 0 blocked). |
| 127 | `MoonHaloContribution` | Analytic atmospheric halo radiance. |
| 128 | `MoonBoundary` | Red physical ring vs green apparent Moon boundary. |
| 129 | `LabMetallic` | Blended metallic response of the active Procedural Texture Lab composition. |
| 130 | `LabMaterialDistribution` | Composition weights palette + explicit background coverage. |
| 131 | `LabSdfGeometry` | Composed 3D SDF relief contours + dominant entry cell provenance. |
| 132 | `LabNoiseVisualization` | Distribution noise field used for spatial transitions. |
| 133 | `LabHeightRelief` | Composed signed height/relief heatmap. |
| 134 | `TransportLayers` | Octree shading: transport layer count (R), remaining transmittance (G), 1 - transmittance (B). |
| 135 | `TransportContribution` | Octree shading: early terminations (R), visibility-opacity (G), rejected secondary rays / 8 (B). |
| 136 | `TransportMedium` | Post composite: adaptive medium used segments / budget (R), 1 - transmittance (G), transport flags / 15 (B); dark red when C/atmosphere inactive. |
| 137 | `TransportTraversal` | Octree shading: primary march iteration heat in R/G, active transport flags in B. |
| 138 | `VirtualSdfDepth` | Octree virtual trace: maximum virtual subdivision depth visited (heat). |
| 139 | `VirtualSdfBoundaries` | Octree virtual trace: virtual-cell lattice edges at the deepest visited depth. |
| 140 | `VirtualSdfOutside` | Octree virtual trace: cells conservatively classified entirely outside. |
| 141 | `VirtualSdfInside` | Octree virtual trace: cells conservatively classified entirely inside. |
| 142 | `VirtualSdfSubdivide` | Octree virtual trace: inconclusive/material-boundary cells subdivided. |
| 143 | `VirtualSdfCacheHits` | Octree virtual trace: shared-cache hits. |
| 144 | `VirtualSdfCacheMisses` | Octree virtual trace: shared-cache misses. |
| 145 | `VirtualSdfCacheCollisions` | Octree virtual trace: cache collisions or rejected publications. |
| 146 | `VirtualSdfFallback` | Octree virtual trace: unresolved leaves/budget/exact-march fallback. |
| 147 | `VirtualSdfBoundsUnavailable` | Octree virtual trace: invalid/unsupported conservative bounds or material-boundary leaves. |
| 148 | `SurfaceEffectStackOverview` | Surface-effect stack overview: active layers (R), evaluated layers (G), geometric displacement bound present (B). |
| 149 | `SurfaceEffectLayerMask` | Last layer coverage / mask output (grayscale). |
| 150 | `SurfaceEffectMaskDistance` | Raw signed mask distance remapped around 0.5. |
| 151 | `SurfaceEffectCoverage` | Final combined effect coverage. |
| 152 | `SurfaceEffectScratchField` | Scratch pattern coverage. |
| 153 | `SurfaceEffectErosionField` | Erosion pattern coverage. |
| 154 | `SurfaceEffectCrackField` | Crack pattern coverage. |
| 155 | `SurfaceEffectPolishMask` | Polish mask coverage. |
| 156 | `SurfaceEffectAdditionalMaterial` | Additional material / layer albedo contribution weighted by coverage. |
| 157 | `SurfaceEffectComposedAlbedo` | Composed surface albedo after all effects (unlit). |
| 158 | `SurfaceEffectComposedNormal` | Composed world normal packed to RGB. |
| 159 | `SurfaceEffectComposedRoughness` | Composed roughness. |
| 160 | `SurfaceEffectComposedHeight` | Composed visual height. |
| 161 | `SurfaceEffectComposedAO` | Combined material + SDF ambient occlusion. |
| 162 | `SurfaceEffectLodFiltering` | Layer evaluation ratio / coverage / active count. |
| 163 | `SurfaceEffectGeometricDisplacement` | Hit displacement bound / geometry-active flag / shadow bias. |
| 164 | `SurfaceEffectCombinedField` | Combined-field proxy: displacement bound, SDF AO and inverse AO. |
| 165 | `SurfaceEffectLipschitzBound` | Lipschitz proxy: bound heat, AO and shadow bias. |
| 166 | `SurfaceEffectClearance` | Clearance/bias proxy from the accepted hit record. |
| 167 | `SurfaceEffectRayConsistency` | Evaluation ratio / geometry-active / SDF AO ray-consistency check. |
| 168 | `AtmosphereScattering` | Post composite: atmospheric scattering chromaticity × view optical depth along the ray. |
| 169 | `AtmosphereFogDensity` | Post composite: R map fog potential, G terrain height heat, B normalized global + terrain-aware local fog density. |
| 170 | `AtmosphereExtinction` | Post composite: `1 - exp(-tau)` atmospheric extinction along the view ray. |
| 171 | `PrecipitationDensity` | Post composite: R rain, G snow, B particle density × quality scale. |
| 172 | `Count` | Number of values; also the `kDebugModeNames` array length. |

## Free functions

- `constexpr DebugMode debugModeFromInt(int value)` — returns `static_cast<DebugMode>(value)` when `0 < value < Count`, otherwise `DebugMode::None`.
- `constexpr bool isVirtualSdfDebugMode(int value)` — true for SVSO diagnostic IDs 138..147 (used by `MyApp`/the octree renderer to route the separate virtual trace pipeline).

## Contracts

- `DebugMode::None` is `0` and means normal shading. Views that have no meaning on a surface fall through to that surface's normal shading, so every pipeline can receive the same enum safely.
- `DebugMode::OctreeSdfRaymarch` is special: selecting it forces the octree SDF raymarch path.
- Order and values must match `../../../shaders/includes/DebugModes.glsl` exactly (SVSO IDs 138..147 live in `shaders/includes/octree/VirtualSdfDebugModes.glsl`); `kDebugModeNames` must stay one string per view value (`0..171`).
- New values are appended after every existing value so previously saved mode numbers keep their meaning. `PrimaryMarchIterations` (64) is not listed in `OctreeRaymarchRenderer::needsMarchTelemetry()`: the split trace persists the counter in the hit record instead of needing march-local telemetry in the shading pass. The five true-displacement march counters (52, 53, 55–57) use the small telemetry-only octree shader; the monolithic full-shading fallback no longer exists. The mixing/vegetation views (65–75) are produced by the solid shading path and documented in `docs/specs/material_mixing.md`. The two visibility views (78–79) read set 3 binding 3 directly in both split shading pipelines.
- Related APIs: [`../API.md`](../API.md), [`../shader/API.md`](../shader/API.md), [`../../core/API.md`](../../core/API.md), [`../../../shaders/includes/README.md`](../../../shaders/includes/README.md).
