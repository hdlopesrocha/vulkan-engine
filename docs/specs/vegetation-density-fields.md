# Environmental vegetation density fields (Phase 3)

This specification defines the Phase 3 environmental vegetation distribution
contract for Open World scenes, built on the Phase 1/2 geological and
environmental field architecture and integrated with the existing tree and
grass placement pipelines. The design/implementation evidence is
[`../reports/vegetation_density_fields.tex`](../reports/vegetation_density_fields.tex).
Source, tests and this specification are authoritative; the report is dated
evidence.

## Scope

Implemented:

- a deterministic, scene-local CPU `VegetationDensityField` evaluated from the
  existing `EnvironmentalField` (no second terrain height sampler and no
  duplicate geological model);
- a data-driven `VegetationProfile` model with eight built-in profiles across
  tree, shrub, grass, ground-cover and rock layers;
- continuous environmental suitability functions for elevation, slope,
  curvature-derived ridge/valley position, soil depth/class, geological class,
  rock exposure/hardness, formation class, moisture, derived water proximity and
  optional aspect preference;
- coherent multi-scale patch/clearing spatial variation with deterministic
  seeds and scene-local density/clustering/scale/influence controls;
- a deterministic world-cell `VegetationSpatialSampler` with floor ownership,
  density occupancy, minimum-spacing mutual exclusion, negative/large
  coordinate support and order-independent tile queries;
- integration with the existing Open World scene forest
  (`OpenWorldTerrain::buildForest()` → `BiomeForestBuilder` →
  `findBiomeForests()`) and the existing CPU raymarch grass sampling pipeline
  (`app::buildVegetationSamples()` → bladed `VegetationRenderer` and
  `SdfVegetationSceneBuilder`), preserving the original behavior when disabled;
- scene-local Open World controls, seven-mode CPU debug-map preview, offline
  diagnostic maps for both terrain generators, CPU benchmarks and tests.

Explicitly excluded: full ecological/growth/aging/mortality/competition
simulation, dynamic soil or climate simulation, hydraulic erosion, river or
drainage generation, a new terrain formation model, a replacement vegetation
renderer, a new procedural tree geometry system, planetary-scale distribution,
new GPU density textures/SSBOs or shader/material-sampler bindings. No
temperature/sun/wind simulation exists in the Phase 1/2 fields and none is
invented here; the profile aspect preference is an optional derived
orientation factor, disabled on built-ins by default.

## Module and ownership

New files follow the one-public-type-per-header rule under
`src/world/vegetation/`:

| File | Public type / role |
|---|---|
| `VegetationLayer.hpp/.cpp` | `VegetationLayer` enum and display names (`Tree`, `SmallTree`, `Shrub`, `Grass`, `GroundCover`, `Rock`). |
| `VegetationProfile.hpp/.cpp` | Data-driven `VegetationProfile` with continuous preference fields, categorical compatibility weights, density/spacing/clustering/scale controls and idempotent `sanitize()`. |
| `VegetationProfileCatalog.hpp/.cpp` | Immutable built-in profile catalog (`defaultVegetationProfiles()`) and id lookup. |
| `VegetationDensityConfig.hpp/.cpp` | Scene-local config, sanitize and `terrainConfiguration.vegetationDensity` JSON codec. |
| `VegetationDensitySample.hpp` | Per-profile result (density, intrinsic density, separate suitability factors, spatial variation, debug inputs). |
| `VegetationDensityField.hpp/.cpp` | Immutable-after-construction evaluator shared by placement/debug consumers; profile selection, layer maximum, tree-family maximum, cheap spatial variation and memory accounting. |
| `VegetationPlacementPoint.hpp` | Stable placed point record (`position`, `density`, owned cell coordinates, 64-bit cell id, profile/layer). |
| `VegetationSpatialSampler.hpp/.cpp` | Deterministic world-cell sampler with density-dependent occupancy and spacing mutual exclusion. |

`VegetationDensityConfig vegetationDensity` is embedded in
`OpenWorldTerrainSettings`, copied with the per-tab terrain snapshot and
serialized under the existing `terrainConfiguration` object. Older documents
without the member keep `enabled=false` defaults. `OpenWorldTerrain` builds the
field only when enabled, after constructing the selected terrain surface and
`EnvironmentalField` (auto-building the field even if the standalone
field/formation gates are off, with an 8192-entry exact-point cache when the
caller left `cacheCapacity=0`). The builder exposes
`SceneContentBuilder::vegetationDensityField()`; `MyApp` passes the shared field
into the raymarch grass sampling job and `BiomeForestBuilder` receives it by
shared pointer in `BuildSettings::vegetationDensity`, so background workers keep
it alive independently of the loader.

## Configuration defaults and ranges

`VegetationDensityConfig::sanitize()` is idempotent:

| Field | Default | Sanitized range / rule |
|---|---:|---|
| `enabled` | `false` | gate for building/applying the field; disabled bypasses the density field |
| `seed` | `0x5EEDBEEF` | any `uint32_t` |
| `globalDensity` | `1.0` | `[0, 2]` |
| `forestDensity` | `1.0` | `[0, 2]`; tree/small-tree/shrub layers |
| `grassDensity` | `1.0` | `[0, 2]`; grass/ground-cover layers |
| `clustering` | `0.55` | `[0, 1]` |
| `forestPatchScaleMeters` | `256` m | `[16, 20000]` m |
| `environmentalInfluence` | `1.0` | `[0, 1]`; 0 neutralizes environmental suitability |
| `geologicalInfluence` | `1.0` | `[0, 1]` |
| `slopeInfluence` | `1.0` | `[0, 1]` |
| `moistureInfluence` | `1.0` | `[0, 1]` |
| `elevationInfluence` | `1.0` | `[0, 1]` |
| `minimumSpacingMeters` | `0` | `[0, 500]` m; 0 means profile spacing |
| `lodDistanceMeters` | `512` m | `[0, 10000]` m; renderer LOD hand-off only, never changes density or placement |
| `enabledProfileMask` | `0xFFFFFFFF` | 32-bit bitmask selecting catalog profiles; bit `i` controls profile `i` |

`VegetationDensityConfig::fromJson()` reads present members over defaults and
sanitizes; `toJson()` emits the members in deterministic order.

## Environmental fields used and derivations

`VegetationDensityField` requests the existing `EnvironmentalField` property
mask:

`Elevation | Slope | Orientation | RidgeValley | GeologicalClass |
RockExposure | RockHardness | SoilClass | SoilDepth | Moisture |
FormationClass | FormationStructure`.

It never evaluates terrain heights itself. The field's static moisture,
geological/soil classification, rock exposure and formation metadata are used
as sampled/procedural approximations already documented in
[`environmental-field.md`](environmental-field.md); they are not live weather
or a calibrated soil/geology simulation.

Additional derived inputs:

- `heightAboveWaterMeters = elevationMeters - field.waterLevelMeters()`;
- `waterProximity = 1` below the water level, otherwise
  `exp(-max(heightAboveWater, 0) / max(3 * alluvialBandMeters, 1))`;
- `morphology = ridgeScore - valleyScore` in `[-1, 1]` (valley to ridge).

Temperature, live sun exposure and wind exposure are not present in the Phase
1/2 field and are not fabricated. `VegetationProfile` exposes an optional
aspect preference (`aspectWeight`, default 0) using the sampled aspect for
future use; built-in profiles leave it disabled.

## Suitability functions

All continuous profile factors use smooth compact-support bells or smoothstep
ramps, with no hard density cutoffs inside the supported range:

- elevation ramp: 0 at `minElevationMeters`, smoothstep to 1 at
  `preferredMinElevationMeters`, 1 through `preferredMaxElevationMeters`,
  smoothstep down to 0 at `maxElevationMeters` (elevations are relative to the
  scene water level for portability across generators);
- bell for value `v`, preference `p`, tolerance `t`:
  `B(v,p,t) = 0.5 + 0.5*cos(pi*|v-p|/t)` for `|v-p| < t`, else 0;
- slope factor `B(slope, preferredSlope, slopeTolerance)`;
- moisture factor `B(moisture, moisturePreference, moistureTolerance) *
  B(waterProximity, waterProximityPreference, waterProximityTolerance)`;
- rock-exposure factor `B(rockExposure, rockExposurePreference,
  rockExposureTolerance)`;
- soil factor `B(soilDepth, soilDepthPreference, soilDepthTolerance) *
  soilClassWeights[soilClass]`;
- topography factor `B(morphology, ridgeValleyPreference,
  ridgeValleyTolerance)`;
- optional aspect factor blends `1` with a bell around
  `preferredAspectRadians` by `aspectWeight`;
- geological factor `cbrt(geologicalClassWeights[geologicalClass] *
  formationWeight * B(rockHardness, rockHardnessPreference,
  rockHardnessTolerance))`, where `formationWeight` is
  `formationClassWeights[formation]` when formation metadata is enabled and
  `1` otherwise.

Configuration influences blend each factor toward neutral 1:
`elevationSuit = mix(1, elevation, elevationInfluence)`, similarly slope and
moisture, then the seven environmental factors (elevation, slope, moisture,
rock exposure, soil, topography, aspect) are combined by a geometric mean
(any zero factor forces zero) and blended toward 1 by
`environmentalInfluence`. Geological suitability is the geometric mean of its
three factors blended toward 1 by `geologicalInfluence`.

## Density field and geological influence

`spatialVariationAt(x,z,profile)` builds one coherent potential from a seeded
domain warp and three summed Perlin octaves at scales derived from
`forestPatchScaleMeters` and the profile's `preferredScaleMeters`; it is not a
product of unrelated noises. The potential is mapped through a smoothstep whose
transition width narrows with the combined `clustering` value
(`config.clustering * (0.55 + 0.45 * profile.clustering)`), producing broad
forest interiors, gradual edges, irregular clearings and isolated candidates.

For each profile:

```
layerScale = forestDensity for Tree/SmallTree/Shrub,
             grassDensity for Grass/GroundCover,
             1 for Rock
intrinsicDensity = clamp(baseDensity * environmentalSuitability *
                         geologicalSuitability * globalDensity * layerScale,
                         0, maxDensity)
density = clamp(intrinsicDensity * spatialVariationAt(...), 0, maxDensity)
```

A disabled profile always yields zero density. `sampleProfile()` returns all
separate suitability factors for diagnostics; `selectProfile()` deterministically
chooses an enabled profile in a layer weighted by density using a caller pick;
`sampleLayerMaximum()` chooses the highest-density enabled profile in a layer;
`sampleTreeFamilyMaximum()` does the same for one existing tree family.

Geological influence therefore reaches vegetation through rock exposure,
geological class, formation class, rock hardness, soil class/depth, moisture
and topography; the formation classes and structural metadata are only
available when the Phase 2 formation layer is enabled (otherwise the formation
weight is neutral).

## Built-in vegetation profiles

All profiles are data in `VegetationProfileCatalog.cpp`; no renderer knows a
profile or material name. Compatibility weight arrays are in `[0, 1]`.

| Profile id | Layer | Tree family | Base density | Spacing | Clustering | Scale | Ecological role |
|---|---|---|---:|---:|---:|---:|---|
| `cork_oak` | Tree | 0 Cork | 0.78 | 8 m | 0.55 | 220 m | Lowland/valley moist loam and alluvial woodland |
| `eucalyptus` | Tree | 1 Eucalyptus | 0.72 | 7 m | 0.45 | 180 m | Broad lowland/foothill woodland, tolerant of mixed soil |
| `pine` | Tree | 2 Pine | 0.65 | 9 m | 0.50 | 240 m | Higher, drier, rockier ridges/strata benches |
| `shrub_scrub` | Shrub | — | 0.50 | 3 m | 0.60 | 80 m | Exposed/transitional scrub across steep and rocky ground |
| `grass_meadow` | Grass | — | 0.90 | 0.7 m | 0.35 | 28 m | Open lowland/valley grassland, strongly reduced on rock |
| `wetland_sedge` | Grass | — | 0.95 | 0.8 m | 0.30 | 20 m | Low-elevation high-moisture/water-proximate wet margins |
| `ground_cover` | GroundCover | — | 0.65 | 1.2 m | 0.40 | 36 m | Low herbs/ground cover across soils and formations |
| `rock_lichen` | Rock | — | 0.28 | 4 m | 0.65 | 70 m | Exposed rock, steep slopes and resistant strata |

Actual renderer consumers in this phase:

- trees: Open World `findBiomeForests()` reads `sampleTreeFamilyMaximum()` per
  existing family pass, thins lattice/procedural candidates with a deterministic
  world-cell hash threshold against `density`, applies profile spacing (plus
  `minimumSpacingMeters` and cross-family spacing in environmental mode), and
  retains existing height/slope/water/material gates;
- grass: `app::buildVegetationSamples()` samples the highest-density Grass
  profile once per SDF surface node, scales node sample counts and per-sample
  acceptance by intrinsic density and local spatial variation, and stores
  optional per-sample density weights for the SDF grass builder's existing
  density tiers;
- shrub, ground-cover and rock profiles are fully evaluated/selectable in the
  density field, profiles API, debug maps and tests, and provide future
  renderer integration seams; no new shrub/rock geometry or renderer was added.

## Spatial distribution and deterministic world-cell ownership

`VegetationSpatialSampler` implements the distribution kernel:

- effective spacing `S = max(config.minimumSpacingMeters, profile.minSpacing)`;
- cell edge `C = S / sqrt(2)`; owner cell is
  `(floor(x/C), floor(z/C))` (floor division, correct for negative/large
  coordinates);
- each cell `(ix,iz)` owns one deterministic jittered candidate in the central
  80% of the cell using a seeded 64-bit hash of the cell key; its density is
  sampled through the density field and it passes a deterministic occupancy
  hash threshold `threshold < density`;
- a passing candidate is rejected if any passing candidate in the fixed
  neighbour radius `ceil(S/C)=2` is closer than `S` with higher deterministic
  priority (tie-break by cell key); the accepted set therefore has no pair
  closer than `S` and no duplicate cell identity;
- region queries filter half-open `[min,max)` bounds and compute acceptance
  from all neighbour cells, including outside the requested region. Adjacent
  tiles generated independently, in any order or thread, concatenate to the
  exact full-region point set with no duplicate, gap or boundary seam;
- point `id` packs `(uint32_t)cellX` high and `(uint32_t)cellZ` low; profile,
  layer, density and world position are carried explicitly.

`generateRegion(..., maxPoints > 0)` deterministically strides the sorted
result for previews; actual placement/tests use `maxPoints=0`. The sampler is
used directly by tests, benchmark and the offline diagnostics tile; the
existing tree pipeline keeps its 32 m world-cell lattice and the existing grass
pipeline keeps its SDF-node sampler, with world-coordinate-seeded hashes,
density thresholds and existing spacing/patch gates when the field is enabled.

Grass environmental mode seeds the per-node RNG from the node cube's world
position/size and configuration seed instead of node index/time; scoped/full
buckets remain deterministic and preserve the existing region-scoped merge and
32-byte bladed instance stride.

## LOD and renderer integration

- Existing tree impostor/card hand-off and bladed grass impostor rendering are
  unchanged. `MyApp::effectiveVegetationLodDistance()` uses the active Open
  World density field's `lodDistanceMeters` for `VegetationRenderer` impostor
  distance, foliage card cull bound, SDF tree root hand-off and vegetation pass
  snapshot while environmental vegetation is enabled; otherwise it keeps the
  global `Settings::impostorDistance`. `lodDistanceMeters` never enters
  density/placement math (tested).
- SDF grass patches from weighted buckets use up to four existing
  `SdfDefinition` density tiers (`settings.density * {0.25,0.5,0.75,1.0}`)
  selected from the patch's mean environmental weight. No new shader, GPU
  buffer or instance stride is added; when no bucket carries weights the
  historical single-definition path is bit-for-bit unchanged.
- Remote forests/impostors remain distant coverage; no new LOD system or
  procedural LOD band switching is introduced.

## Open World controls and debug visualization

`OpenWorldTerrainWidget` adds **Environmental Vegetation Density (Phase 3)**
with: enable toggle, global/forest/grass density, clustering, forest patch
scale, environmental/geological/slope/moisture/elevation influence,
minimum-spacing override, scene-local LOD distance, per-profile enable
checkboxes, debug-profile selector, debug-channel selector and cached CPU
preview. Seven debug modes: environmental suitability, vegetation density,
geological influence, moisture influence, profile suitability, final placement
distribution (deterministic preview lattice) and 512 m chunk
ownership/boundaries. `tests/vegetation_density_debug_maps.cpp`
(`scripts/generate_vegetation_density_maps.sh`) writes 512×512 PPM/PNG maps for
both generators plus a 512 m real-sampler pine tile and JSON summaries under
`logs/vegetation-density-fields/debug-maps/`.

### Phase 4 road/path clearance extension

Phase 4 linear features extend this same density path without changing the
profile/sampling contract: `VegetationDensityField` accepts an optional shared
`LinearFeatureNetwork` (default null keeps all existing callers), multiplies
`spatialVariationAt()` and `computeProfile()` by its curved natural-edge
clearance factor and exposes `featureClearance` on
`VegetationDensitySample`. The existing tree/grass placement seams consume
this factor as before; when the density field is disabled, the tree and grass
samplers fall back to the same network clearance gate directly. See
[`terrain-aware-linear-features.md`](terrain-aware-linear-features.md) for
the Phase 4 contract, controls and evidence.

## CPU/GPU responsibilities and memory

The density/profile/sampler code is pure CPU and Vulkan-free. User-facing
density preview runs on the widget; runtime placement runs in the existing
background raymarch-sampling worker and scene-forest worker. New GPU resources:
zero bytes, zero textures/SSBOs/shaders/bindings; existing bladed instance
stride (32 B) and SDF scene/definitions are reused. CPU structure sizes from
the current benchmark build (Phase 4 adds the optional `featureClearance`
field/network pointer, growing the sample/field by 4/16 B): `VegetationProfile`
264 B, `VegetationDensitySample` 96 B, `VegetationPlacementPoint` 40 B,
density field owned ~2,544 B plus shared
`EnvironmentalField` (1,016,080 B including the 8,192-entry cache in the
benchmark), process RSS 5,240 KiB. Optional per-bucket density weights are
4 B per emitted grass sample only while environmental vegetation is enabled.
The exact-point cache in `EnvironmentalField` uses bounded linear probing (max
64 slots) so a full cache cannot turn every unique miss into a full-table scan;
correctness never depends on cache entries.

## Tests, benchmarks and reproduction

- `scripts/test_vegetation_density_fields.sh` — 76 checks (config/codec,
  profiles/catalog, continuous factor behavior, elevation/slope/moisture/water
  constraints, profile independence, geological/formation integration,
  determinism, spatial continuity/clearings/scale, cache invalidation,
  negative/large coordinates, deterministic sampler, no overlap, tile
  partition equality/no duplicates/no gaps, LOD placement stability, terrain
  height validity, scene-local settings isolation).
- Existing suites re-run green: Phase 1 121 checks, Phase 2 66 checks,
  Fibonacci 322, scene documents 426, Open World water 14, tree documents and
  botanical suites; `make -j8 debug` succeeds with zero warnings.
- Maximum-mode Open World runtime (`VULKAN_GRAPHICS_QUALITY=maximum`,
  formation refinement 2): Classic enabled vs disabled baseline and Fibonacci
  enabled logs under `logs/vegetation-density-fields/runtime/`; both exit 0
  with no validation errors; enabled Classic thins grass samples 69,221→33,640,
  SDF grass patches 60,000(cap)→28,164 and trees 750→353.
- `scripts/bench_vegetation_density_fields.sh` — CPU benchmark under
  `logs/vegetation-density-fields/measurement/` (host-dependent).
- `scripts/generate_vegetation_density_maps.sh` — offline maps/summaries under
  `logs/vegetation-density-fields/debug-maps/`.

## Phase 8 climate and seasonal coupling

When a Phase 8 `ClimateField` is attached to the shared `EnvironmentalField`,
`EnvironmentalField` bits 25..31 and `EnvironmentFieldSample::climate` become
available with zero additional terrain height calls. `VegetationProfile` adds
continuous `temperaturePreferenceC`/`temperatureToleranceC`,
`precipitationPreference`/`precipitationTolerance`,
`windExposurePreference`/`windExposureTolerance`, `snowTolerance` and
`climateInfluence`; built-in species encode distinct preferences (e.g. lichen
cold/dry/windy tolerance, wetland moisture preference/snow sensitivity, pine
cold/snow tolerance). `VegetationDensityField` combines temperature,
precipitation-normalized, moisture and wind-exposure suitability by geometric
mean, applies a snow suppression factor and layer-specific seasonal density
factor (ground cover/grass stronger than woody species), and blends them into
existing environmental suitability. `VegetationDensitySample` exposes
`climateSuitability`, per-factor suitability, snow suppression, seasonal
factor, temperature/precipitation/snow/moisture inputs and `climateActive`.
Existing placement, spatial variation, forest/LOD/impostor rendering remain
unchanged; seasonal foliage appearance uses existing `WeatherSystem` foliage
tint/`Foliage.glsl`. When climate is detached/disabled the legacy density
calculation is exact. See `climate-weather-seasonal-systems.md`.

## Limitations

No full ecological simulation, growth/aging/mortality/competition, dynamic
soil/climate history, erosion or river/drainage simulation is implemented.
Static climate/temperature/precipitation/wind/snow/season suitability is
available only when a Phase 8 `ClimateField` is attached; it is a
deterministic heuristic modifier, not a biological phenology model or live
climate-change simulation. The existing three tree families and grass/SDF renderers are the
only live geometry consumers; shrub/ground-cover/rock profiles are evaluated
and debugged but have no new dedicated renderer. Bedding/formation and soil/
moisture fields are deterministic heuristics from Phase 1/2. The world-cell
sampler is a deterministic blue-noise-like kernel, not a biological dispersal
model; grass/tree integration uses existing pipelines with world-seeded
environmental gating rather than replacing their renderers. SDF grass density
tiers are quantized; no new GPU density field, material sampler, water
coupling or runtime LOD band switching exists. Disabled mode preserves the
legacy behavior.

## Phase 10 ecosystem consumption

The optional Phase 10 `EcosystemField`
([`advanced-ecosystems-emergent-biomes.md`](advanced-ecosystems-emergent-biomes.md))
consumes this field read-only and multiplies its existing tree/ground-cover
density by continuous ecosystem placement/spacing/generation guidance in the
existing `TreeImpostor` placement and `VegetationSampler` grass sampling path;
Phase 3 profiles, density formulas and default-off parity are unchanged.

## Phase 14 persistent snapshot consumption

The optional Phase 14 `EcologicalRenderSnapshot`
([`persistent-living-worlds.md`](persistent-living-worlds.md)) is consumed by
the same existing placement pipelines: `TreeImpostor` places exact snapshot
tree instances and `VegetationSampler`/SDF grass uses snapshot ground-cover
density/tint/species/seed. When the snapshot is null the Phase 3/8/10 behavior
is unchanged; no new renderer or density field is created.
