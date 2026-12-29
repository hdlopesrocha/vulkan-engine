#pragma once

#include <cstddef>

// Canonical debug view IDs — single source of truth for the raster solid/water
// fragment paths and the SettingsWidget combo. Keep in sync with
// shaders/includes/DebugModes.glsl (same order, same values).
//
// Both surfaces dispatch on the same IDs. Views that have no meaning on a
// surface simply fall through to that surface's normal shading, so e.g.
// "Roughness" only tints terrain while water keeps rendering water, and
// "Water Noise" only tints water while terrain keeps rendering terrain.
// The OctreeSdfRaymarch view is special: it is produced only by the octree
// SDF raymarch pass and forces that path when selected.
enum class DebugMode : int {
    None = 0,             // normal render
    // Normals
    ShadingNormal,        // solid: material-perturbed world normal | water: displaced wave normal
    GeometricNormal,      // solid: interpolated base normal | water: undisplaced base normal
    FaceNormal,           // both: derivative face normal (rasterizer-visible facets)
    // Solid material
    Albedo,               // solid only: blended albedo actually shaded
    NormalMap,            // solid only: raw normal-map samples
    HeightMap,            // solid only: final height/bump sample (triplanar or UV)
    Roughness,            // solid only: roughness value * material factor
    AmbientOcclusion,     // solid only
    TriplanarWeights,     // solid only: RGB projection blend weights
    MaterialIndex,        // solid: brush/texture index palette | water: water layer id
    UV,                   // solid only: texture UVs
    // Lighting / shadow
    NdotL,                // both: max(dot(N, L), 0)
    LightVector,          // both: direction to the sun, packed to RGB
    Shadow,               // solid: CSM term | water: always 0 by design
    // Reflection
    ReflectionColor,      // solid: env reflection * Fresnel | water: RT/SSR/sky reflection used
    ReflectionVector,     // both: view reflection direction, packed to RGB
    Fresnel,              // solid: reflection mix factor | water: Schlick Fresnel term
    // Diagnostics (shared)
    TessHeat,             // solid only: tessellation-level heatmap
    // Water
    SkyReflection,        // water only: raw equirect sky sample
    RefractionColor,      // water only: refracted scene color (pre aerial fade)
    WaterNoise,           // water only: refraction noise
    Displacement,         // water only: wave displacement
    Thickness,            // water only: normalized water thickness
    Absorption,           // water only: Beer-Lambert transmittance
    Caustics,             // water only: final caustic mask
    DepthSource,          // water only: which branch produced the thickness (must stay budgeted)
    WaterCompose,         // water only: tint / mirror / thickness channels
    WaterColor,           // water only: the single water tint (one region)
    WaterDepthSources,    // water only: R=solid-scene depth drop, G=water back-face drop, B=final depth (all / zDeep)
    SceneDepth,           // both: scene depth (solid: own fragment depth; water: solid depth behind), linear/far grayscale
    ReflectionSource,     // water only: which branch resolved the reflection (solid/water/guard/SSR/sky/equirect)
    // Water wave-system components (one view per noise, so every term of the
    // wave field can be inspected while tuning its period/amplitude).
    WaterSlope,           // water only: swell along-shore slope (R signed, G = |slope|)
    WaterContact,         // water only: swell profile (R, signed) + shoreline contact foam (G)
    WaterSwell,           // water only: the sine swell profile (R) and its along-shore slope (G), signed
    WaterFoamMask,        // water only: whitewater (R) and shoreline contact (G) coverage
    WaterSpecularNoise,   // water only: highlight perturbation (R) + glitter (G) + sun-lobe gate (B) - shows
                          //            WHERE the lobe lets them run (gated since perf report 20 M10)
    ShoreDirection,       // water only: the shore direction (direction of DECREASING depth), which drives the
                          //            wave movement in every region, packed to RGB + a measured/fallback flag
    WaterGerstner,        // water only: the per-pixel Gerstner evaluation the shading normal is built from:
                          //            R = wave height (grey 0.5 = mean level), G = analytic slope magnitude,
                          //            B = horizontal pinch (the Gerstner crest sharpening)
    VegetationLod,        // vegetation only: RED = billboard fragment, BLUE = impostor fragment
                          //            (renders the raw surfaces, no shading, so the LOD
                          //            hand-off boundary is directly visible)
    // SDF cloud volume inspection (sky pass only; 0 = Final Cloud is the
    // default render). Other surfaces ignore these IDs (normal shading).
    CloudSdf,             // SDF sign: blue = inside domain, white = boundary, red = outside
    CloudBaseDensity,     // base shape-noise band, grayscale
    CloudCoverage,        // coverage-remapped field, grayscale
    CloudWarp,            // domain-warp magnitude, grayscale
    CloudErosion,         // edge-erosion factor, grayscale
    CloudFinalDensity,    // full evaluated density, grayscale
    CloudLighting,        // sun transmittance at the probe, grayscale
    CloudShadows,         // cloudShadowAt at the probe point, grayscale
    CloudSteps,           // ray-march density-evaluation heat (red)
    CloudSkip,            // fraction marched via SDF empty-space jumps (green)
    // Octree SDF raymarch inspection (solid raymarch path only). Tints each
    // solid layer with a stable hue and overlays the leaf-cell structure of
    // the cell that produced the hit, so the per-layer octree refinement is
    // visible directly on the raymarched isosurface.
    OctreeSdfRaymarch,    // per-layer color + leaf-cell grid/LOD + fallback flags
    // True raymarched displacement diagnostics (octree raymarch only).
    OriginalSdfSurface,      // base isosurface (displacement bypassed)
    DisplacementMagnitude,   // signed offset / material bound (blue = in, red = out)
    DisplacementBounds,      // green inside the conservative band, red outside
    DisplacedNormals,        // normal(grad(base - disp))
    DisplacementIterations,  // march iteration heat
    DisplacementStep,        // accepted-hi step length heat
    DisplacementResidual,    // |F| at the refined hit / hit epsilon
    DisplacementShadow,      // SDF shadow term + shadow-ray step heat
    // SDF shadow LOD contract diagnostics (octree raymarch only).
    PrimaryLod,              // effective primary-hit cell size, normalized per root
    ShadowLod,               // inherited shadow cell size (must equal PrimaryLod)
    ShadowVisibility,        // 1 - SDF shadow term (green = lit, red = blocked)
    ShadowDistance,          // shadow-ray occluder distance (heat)
    ShadowLodMissing,        // red where no exact inherited-LOD cell exists
    // Primary camera-ray march steps (T1). Heat of the accepted hit's march
    // iteration count, which the split traversal writes into the hit record's
    // meta.w; unlike the displacement counters above this view runs the split
    // pair, so the shipped record path is what gets measured.
    PrimaryMarchIterations,
    // ── Hierarchical material mixing (solid path) ──────────────────────
    MaterialGroup,        // dominant Material Group id per fragment (stable hue)
    GroupMixerMask,       // level-1 variation weights of the primary group (RGB)
    TerrainMixerMask,     // level-2 group partition (RGB)
    FinalBlendWeights,    // final normalized contributions (RGB)
    MaterialVariation,    // dominant texture variation id (palette)
    // ── Material-driven vegetation (solid path diagnostics) ────────────
    VegetationGrassDensity,  // grass tuft density from the terrain mix
    VegetationBushDensity,   // bush/understory density
    VegetationGroundDensity, // ground-cover density
    VegetationTreeDensity,   // tree density
    VegetationCanopy,        // canopy coverage (understory attenuation)
    VegetationType,          // dominant vegetation kind (grass/bush/ground/tree)
    // ── Forest / LOD inspection ────────────────────────────────────────
    ForestCoverage,  // green = hit material is the Forest Floor group (OSM woodland)
    HitLod,          // accepted raymarch hit cell level, one hue per level
    VisibilityState, // visibility-map state: unresolved/opaque/transparent/terminated
    VisibilityOpacity, // accumulated front-to-back opacity Q16, grayscale
    // ── Surface texture mapping diagnostics (solid path) ────────────────
    SurfaceMappingCheckerboard, // world-metre checkerboard of generated mapping UV
    SurfaceMappingUVDensity,    // UV derivative density heatmap (du/dv per pixel)
    SurfaceMappingTangent,      // world-space parallel-transported / spline tangent
    SurfaceMappingBitangent,    // world-space bitangent (right-handed with normal)
    SurfaceMappingNormal,       // geometric normal basis of the mapping frame
    SurfaceMappingSeeds,        // nearest seed id + seed positions (Implicit UVs)
    SurfaceMappingChartOrigins, // chart origin positions (Smoothed Geodesic Splines)
    SurfaceMappingChartBoundaries, // chart r/validityRadius contour
    SurfaceMappingChartOverlap, // number of overlapping valid charts
    SurfaceMappingChartIds,     // stable hash color of the winning chart id
    SurfaceMappingInvalid,      // red where selected mapping has no valid patch
    SurfaceMappingFallback,     // yellow where Triplanar fallback is active
    SurfaceMappingSteps,        // geodesic walk / inverse iteration count heat
    SurfaceMappingCurvature,    // SDF directional curvature heat
    SurfaceMappingDistortion,   // UV Jacobian anisotropy heat
    // ── Universal procedural SDF material diagnostics ────────────────────
    SdfCombined,           // final combined SDF geometry / material field
    SdfLayers,             // solid / joint / accent / water layer provenance
    SdfComponents,         // primary/secondary/joint/accent/water weights
    SdfRepetitionCells,    // repetition-cell grid overlay on the SDF surface
    SdfCellIds,            // per-cell hash colour + grid lines
    SdfDistance,           // signed SDF distance (blue inside, red outside)
    SdfNormal,             // final composite SDF shading normal
    SdfMaterialWeights,    // material transition/layer weights
    SdfLayerThickness,     // snow/water layer thickness heat
    SdfGeometricRelief,    // normalized geometric relief heat
    SdfLipschitz,          // conservative Lipschitz bound heat
    SdfIterations,         // march iteration/evaluation heat (solid path)
    SdfEvaluationCount,    // field evaluation/cell hash heat
    SdfEmptySkip,          // empty-space skip / cell occupancy indicator
    SdfDetailLod,          // active quality/detail filter indicator
    SdfShadowConsistency,  // secondary-ray/SDF consistency check
    SdfWireframe,          // SDF repetition wireframe + contour overlay
    SdfSeam,               // seam/discontinuity diagnostic
    // ── Visual realism diagnostics (solid/water paths) ──────────────────
    SnowWetness,           // R=melt-crust wetness, G=snow coverage, B/D=0
    SurfaceWetness,        // R=snow wetness, G=procedural wet film, B=standing puddle
    VegetationClump,       // world-space grass clump density field (0.45..1)
    // ── Moon rendering / Moon Illusion / Moonlight diagnostics ───────────
    MoonPhysicalDiameter,  // physical angular diameter (degrees) heat
    MoonApparentDiameter,  // apparent artistic angular diameter (degrees) heat
    MoonMagnification,     // artistic Moon Illusion magnification factor heat
    MoonElevation,         // physical Moon elevation heat
    MoonRefraction,        // atmospheric refraction lift (arcmin) heat
    MoonCompression,       // vertical atmospheric compression amount heat
    MoonTransmittance,     // atmospheric transmittance colour along lunar path
    MoonIllumination,      // illuminated fraction heat
    MoonlightIntensity,    // derived Moonlight radiance/intensity heat
    MoonlightDirection,    // physical unit direction toward the Moon (RGB)
    MoonShadowContribution,// solid: Moonlight shadow visibility (1 lit, 0 blocked)
    MoonHaloContribution,  // analytic atmospheric halo radiance
    MoonBoundary,          // red physical ring vs green apparent Moon boundary
    // Procedural Texture Lab preview modes (shader-evaluated composition).
    LabMetallic,           // blended metallic response of the active composition
    LabMaterialDistribution, // composition weights palette + background coverage
    LabSdfGeometry,        // composed 3D SDF relief contours and cell provenance
    LabNoiseVisualization, // distribution noise field used for transitions
    LabHeightRelief,       // composed signed height/relief heatmap
    // Unified ray transport diagnostics (appended; keep in sync with DebugModes.glsl).
    TransportLayers,       // front-to-back layer count / remaining transmittance
    TransportContribution, // secondary rejection + early-termination indicator
    TransportMedium,       // adaptive bounded-medium integration steps/tau
    TransportTraversal,    // traversal events/flags heat
    // Shared Virtual SDF Octree diagnostics (experimental SVSO trace variant).
    VirtualSdfDepth,       // maximum virtual subdivision depth visited
    VirtualSdfBoundaries,  // virtual-cell lattice edges at the deepest depth
    VirtualSdfOutside,     // cells conservatively classified entirely outside
    VirtualSdfInside,      // cells conservatively classified entirely inside
    VirtualSdfSubdivide,   // inconclusive/material-boundary cells subdivided
    VirtualSdfCacheHits,   // shared virtual-cell cache hits
    VirtualSdfCacheMisses, // shared virtual-cell cache misses
    VirtualSdfCacheCollisions, // cache collisions or rejected publications
    VirtualSdfFallback,    // unresolved cells using the exact march fallback
    VirtualSdfBoundsUnavailable, // invalid/unsupported conservative bounds
    // Surface Effects System diagnostics (appended; keep in sync with DebugModes.glsl).
    SurfaceEffectStackOverview = 148,
    SurfaceEffectLayerMask,
    SurfaceEffectMaskDistance,
    SurfaceEffectCoverage,
    SurfaceEffectScratchField,
    SurfaceEffectErosionField,
    SurfaceEffectCrackField,
    SurfaceEffectPolishMask,
    SurfaceEffectAdditionalMaterial,
    SurfaceEffectComposedAlbedo,
    SurfaceEffectComposedNormal,
    SurfaceEffectComposedRoughness,
    SurfaceEffectComposedHeight,
    SurfaceEffectComposedAO,
    SurfaceEffectLodFiltering,
    SurfaceEffectGeometricDisplacement,
    SurfaceEffectCombinedField,
    SurfaceEffectLipschitzBound,
    SurfaceEffectClearance,
    SurfaceEffectRayConsistency,
    // Phase 9 atmosphere / weather diagnostic views (post composite).
    AtmosphereScattering,      // Rayleigh/Mie/absorption chromaticity + optical depth
    AtmosphereFogDensity,      // global vs terrain-aware local fog density
    AtmosphereExtinction,      // 1 - atmospheric transmittance along the view ray
    PrecipitationDensity,      // rain/snow/particle density channel view
    // Phase 1 cloud morphology diagnostics (sky pass).
    CloudMorphComponents,      // R=base mass, G=growth lobes/protrusions, B=anvil
    CloudMorphProfile,         // morphology profile identity palette
    CloudSdfDistance,          // continuous conservative SDF distance + contours
    CloudDensityStructure,     // R=edge, G=core depth, B=core/periphery density factor
    CloudSdfConsistency,       // R=violation outside SDF, G=full density, B=cheap density
    // Phase 2 cloud lighting/light-transport diagnostics (sky pass).
    CloudLightOpticalDepth,    // direct light-march optical depth heat
    CloudLightDirect,          // direct sun scattering contribution (RGB)
    CloudLightMultipleScatter, // multi-order diffusion contribution (RGB)
    CloudLightAmbient,         // height/sky ambient contribution (RGB)
    CloudLightPhase,           // HG phase contribution (direct + diffuse heat)
    CloudLightSilver,          // structural silver-lining contribution (RGB)
    CloudLightMoonLightning,   // R=Moonlight, G=lightning, B=combined
    CloudLightFinal,           // combined sample light source (RGB)
    // Phase 4 planetary atmosphere diagnostics (sky pass).
    AtmospherePlanetBoundary,      // planet ground / atmosphere / space classification
    AtmospherePlanetTransmittance, // view transmittance RGB through the atmosphere
    AtmospherePlanetHorizon,       // R presence, G ground hit, B atmosphere hit
    AtmospherePlanetSpaceBlend,    // R space reveal, G presence, B ground hit
    // Phase 5 multi-scale cloud LOD diagnostics (sky pass).
    CloudLodFactors,           // R meso, G micro, B fine LOD factors at probe
    CloudLodProjectedPixels,   // projected formation pixels heat
    CloudLodTransitions,       // white where a LOD factor is mid-transition
    CloudLodHierarchy,         // hierarchy component weights modulated by LOD
    // Phase 6 environmental interaction diagnostics (sky pass).
    CloudShadowOpticalDepth,   // projected cloud shadow optical depth heat
    CloudSpatialPrecipitation, // local spatial precipitation distribution heat
    Count
};

inline constexpr const char* kDebugModeNames[] = {
    "Default Render",
    "Shading Normal",
    "Geometric Normal",
    "Face Normal",
    "Albedo",
    "Normal Map (raw)",
    "Height/Bump Map",
    "Roughness",
    "Ambient Occlusion",
    "Triplanar Weights",
    "Material/Brush Index",
    "UV Coordinates",
    "N·L (sun diffuse)",
    "Light Vector",
    "Shadow (CSM/RT/combined)",
    "Reflection Color",
    "Reflection Vector",
    "Fresnel",
    "Tessellation Level Heat",
    "Sky Reflection",
    "RT Refraction Color",
    "Water Noise",
    "Water Displacement",
    "Water Thickness",
    "Absorption (Beer-Lambert)",
    "Caustics",
    "Water Depth Source",
    "Water Compose",
    "Water Color",
    "Water Depth Sources",
    "Scene Depth",
    "Reflection Source",
    "Water Slope (swell)",
    "Water Contact Foam",
    "Water Swell",
    "Water Foam / Contact",
    "Water Specular/Glitter Noise",
    "Water Shore Direction",
    "Water Gerstner",
    "Vegetation LOD (red=billboard, blue=impostor)",
    "Cloud SDF (blue=in, white=edge, red=out)",
    "Cloud Base Density",
    "Cloud Coverage",
    "Cloud Domain Warp",
    "Cloud Erosion",
    "Cloud Final Density",
    "Cloud Lighting Transmittance",
    "Cloud Shadows",
    "Cloud Ray Steps",
    "Cloud Empty-Space Skip",
    "Octree SDF Raymarch (per layer)",
    "Original SDF Surface (no displacement)",
    "Displacement Magnitude",
    "Displacement Bounds",
    "Displaced Normals",
    "Displacement March Iterations",
    "Displacement Conservative Step",
    "Displacement Intersection Residual",
    "Displacement Shadow Ray",
    "Primary Ray Effective LOD",
    "Shadow Ray Inherited LOD",
    "SDF Shadow Visibility",
    "SDF Shadow Ray Distance",
    "Shadow Missing-LOD Regions",
    "Primary March Iterations (split)",
    "Material Group (dominant)",
    "Group Mixer Mask (variations)",
    "Terrain Group Mixer Mask",
    "Final Blend Weights",
    "Material Variation (dominant)",
    "Vegetation Grass Density",
    "Vegetation Bush Density",
    "Vegetation Ground Density",
    "Vegetation Tree Density",
    "Vegetation Canopy Coverage",
    "Vegetation Type",
    "Forest Coverage (green = Forest Floor group)",
    "Raymarch Hit LOD (hue per cell level)",
    "Visibility State (gray/yellow/green/red)",
    "Visibility Opacity (Q16)",
    "Mapping Checkerboard (UV)",
    "Mapping UV Density",
    "Mapping Tangent (world)",
    "Mapping Bitangent (world)",
    "Mapping Normal (world)",
    "Mapping Seeds",
    "Mapping Chart Origins",
    "Mapping Chart Boundaries",
    "Mapping Chart Overlap",
    "Mapping Chart IDs",
    "Mapping Invalid Regions",
    "Mapping Fallback Regions",
    "Mapping Step Count",
    "Mapping Curvature",
    "Mapping UV Distortion",
    "SDF Combined Geometry",
    "SDF Layers (solid/joint/accent/water)",
    "SDF Components (primary/secondary/joint/accent)",
    "SDF Repetition Cells",
    "SDF Cell IDs",
    "SDF Distance",
    "SDF Composite Normal",
    "SDF Material Weights",
    "SDF Layer Thickness (snow/water)",
    "SDF Geometric Relief",
    "SDF Lipschitz Bound",
    "SDF March Iterations",
    "SDF Field Evaluation Count",
    "SDF Empty-Space Skip",
    "SDF Detail / LOD Filter",
    "SDF Shadow Consistency",
    "SDF Wireframe Overlay",
    "SDF Seam Diagnostic",
    "Snow Wetness (melt crust)",
    "Surface Wetness (snow + procedural)",
    "Vegetation Clump Field",
    "Moon Physical Diameter",
    "Moon Apparent Diameter",
    "Moon Illusion Magnification",
    "Moon Elevation",
    "Moon Atmospheric Refraction",
    "Moon Vertical Compression",
    "Moon Atmospheric Transmittance",
    "Moon Illumination Fraction",
    "Moonlight Intensity",
    "Moonlight Direction",
    "Moonlight Shadow Contribution",
    "Moon Halo Contribution",
    "Moon Physical vs Apparent Boundary",
    "Lab Metallic",
    "Lab Material Distribution",
    "Lab SDF Geometry",
    "Lab Noise Visualization",
    "Lab Height / Relief",
    "Transport Layers / Transmittance",
    "Transport Contribution / Rejection",
    "Transport Medium Integration",
    "Transport Traversal",
    "Virtual SDF Depth",
    "Virtual SDF Cell Boundaries",
    "Virtual SDF Outside Cells",
    "Virtual SDF Inside Cells",
    "Virtual SDF Subdivided Cells",
    "Virtual SDF Cache Hits",
    "Virtual SDF Cache Misses",
    "Virtual SDF Cache Collisions",
    "Virtual SDF Fallback Regions",
    "Virtual SDF Bounds Unavailable",
    "Surface Effect Stack Overview",
    "Surface Effect Layer Mask",
    "Surface Effect Raw Mask Distance",
    "Surface Effect Coverage",
    "Surface Effect Scratch Field",
    "Surface Effect Erosion Field",
    "Surface Effect Crack Field",
    "Surface Effect Polish Mask",
    "Surface Effect Additional Material",
    "Surface Effect Composed Albedo",
    "Surface Effect Composed Normal",
    "Surface Effect Composed Roughness",
    "Surface Effect Composed Height",
    "Surface Effect Composed AO",
    "Surface Effect LOD Filtering",
    "Surface Effect Geometric Displacement",
    "Surface Effect Combined Field",
    "Surface Effect Lipschitz Bound",
    "Surface Effect Clearance",
    "Surface Effect Ray Consistency",
    "Atmosphere Scattering",
    "Fog Density (global + terrain)",
    "Atmospheric Extinction",
    "Precipitation Density",
    "Cloud Morphology Components",
    "Cloud Morphology Profile",
    "Cloud SDF Distance Estimate",
    "Cloud Density Structure",
    "Cloud SDF/Density Consistency",
    "Cloud Light Optical Depth",
    "Cloud Direct Sunlight",
    "Cloud Multiple Scattering",
    "Cloud Ambient Sky",
    "Cloud Phase Contribution",
    "Cloud Silver Lining",
    "Cloud Moonlight / Lightning",
    "Cloud Final Light Source",
    "Atmosphere Planet Boundary",
    "Atmosphere Planet Transmittance",
    "Atmosphere Planet Horizon Geometry",
    "Atmosphere Planet Space Blend",
    "Cloud LOD Factors (R meso, G micro, B fine)",
    "Cloud LOD Projected Feature Pixels",
    "Cloud LOD Transition Bands",
    "Cloud LOD Hierarchy Components",
    "Cloud Shadow Optical Depth",
    "Cloud Spatial Precipitation Field",
};

static_assert(sizeof(kDebugModeNames) / sizeof(kDebugModeNames[0])
    == static_cast<std::size_t>(DebugMode::Count));

constexpr DebugMode debugModeFromInt(int value) {
    return (value > 0 && value < static_cast<int>(DebugMode::Count))
        ? static_cast<DebugMode>(value)
        : DebugMode::None;
}

constexpr bool isVirtualSdfDebugMode(int value) {
    return value >= static_cast<int>(DebugMode::VirtualSdfDepth) &&
           value <= static_cast<int>(DebugMode::VirtualSdfBoundsUnavailable);
}

