# Environmental field (Phase 1 CPU core + Phase 2 formation extension)

This specification defines the current environmental field contract for Open
World scenes, including the Phase 2 geological terrain formation and
multi-scale refinement extension (see
[`geological-terrain-formation.md`](geological-terrain-formation.md)). The
architecture investigation is
[`../reports/geological_environmental_fields.tex`](../reports/geological_environmental_fields.tex),
Phase 1 implementation evidence is
[`../reports/geological_environmental_fields_implementation.tex`](../reports/geological_environmental_fields_implementation.tex)
and Phase 2 evidence is
[`../reports/geological_terrain_formation.tex`](../reports/geological_terrain_formation.tex).
Source, tests and this specification are authoritative for current behavior;
the reports are dated design/evidence snapshots.

## Scope

The core provides:

- a scene-local, non-global CPU sampling object (`EnvironmentalField`) that
  reads heights from the existing selected `HeightFunction` (Classic fBM
  `OpenWorldSurface` or `FibonacciTerrainSurface`);
- selectable `EnvironmentProperty` queries with explicit units, ranges and
  unavailable-on-failure semantics;
- deterministic terrain-derived geometry, geological/soil classification,
  analytic strata/lithology, rock exposure and a static moisture baseline;
- Phase 2 optional geological formation metadata from a shared
  `GeologicalFormation` evaluator (formation class, layer id, influences,
  orientation, refinement band) without a second field system;
- an optional exact-point sample cache with region invalidation and clear
  (bounded 64-slot linear probing so a full cache never degrades into a
  full-table scan; cache entries never affect results);
- Open World terrain settings, embedded `.vkscene` codec, builder accessor,
  widget controls (formation and field) and a compact read-only diagnostic
  readout/debug preview;
- CPU contract tests, host-dependent benchmarks and diagnostic map fixtures.

Phase 3 environmental vegetation distribution consumes this field without
changing its contract; see
[`vegetation-density-fields.md`](vegetation-density-fields.md). Phase 4
terrain-aware linear features use the same field for route suitability
(selective elevation/slope/curvature/ridge-valley/geology/rock/formation/
moisture properties), geology-aware road surface choices, and the final
shared field after optional road terrain adaptation; see
[`terrain-aware-linear-features.md`](terrain-aware-linear-features.md). Phase 5
terrain-aware hydrology attaches a baked `HydrologyField` to the same
`EnvironmentalField` (`attachHydrologyField()`, cache invalidation) and extends
`EnvironmentFieldSample` with a POD `HydrologySample hydrology` plus
`hydrologyAvailable`; it adds zero terrain height calls, neutral defaults when
detached, and road/vegetation consumers reuse the same channels; see
[`terrain-aware-hydrology.md`](terrain-aware-hydrology.md). Phase 8
climate/weather/seasonal landscapes attach a baked `ClimateField` to the same
`EnvironmentalField` (`attachClimateField()`, cache invalidation) and extend
`EnvironmentFieldSample` with a POD `ClimateSample climate` plus
`climateAvailable`; it adds zero terrain height calls, neutral defaults when
detached, and hydrology/vegetation/material consumers reuse the same channels;
see [`climate-weather-seasonal-systems.md`](climate-weather-seasonal-systems.md).
All phases share one `EnvironmentalField` instance and add no second terrain
sampler.

The optional `GeologicalTerrainSurface` wrapper (enabled only when
`environmentField.geologicalFormation.enabled` is true) modifies the final
terrain heightfield before the shared `TerrainColumnGrid` conservative slope
envelope is computed; when disabled it forwards bit-exactly to the selected
generator. The field core does not replace either generator or the octree
SDF/ray-march contract, and neither layer adds full erosion/drainage/rivers,
folding/faulting simulation, planetary rendering, material mixers, biome
simulation, live weather or a packed GPU field/shader consumer. Phase 3
vegetation density fields consume this interface through the existing
vegetation seam; the field core itself still does not place vegetation or own
renderer state. Future phases consume the same data contracts through the
existing scene/material/vegetation/water/weather seams.

## Code layout and ownership

The new module lives under `src/world/environment/`, one public type per
header:

| File | Public type / role |
|---|---|
| `EnvironmentProperty.hpp` | `EnvironmentProperty` bitmask and inline operators; bits 0..16 Phase 1/2 channels, bits 17..24 Phase 5 hydrology (`FlowDirection`, `FlowAccumulation`, `Watershed`, `ChannelPotential`, `WaterProximity`, `HydrologyMoisture`, `FloodWetland`, `ErosionPotential`), bits 25..31 Phase 8 climate (`Temperature`, `Precipitation`, `ClimateMoisture`, `Wind`, `SolarExposure`, `Snow`, `RainShadow`), `All = 0xFFFFFFFF`. |
| `GeologicalClass.hpp/.cpp` | Semantic `GeologicalClass` enum, display names and stable material keys. |
| `SoilClass.hpp/.cpp` | Semantic `SoilClass` enum, display names and stable material keys. |
| `GeologicalFormationConfig.hpp/.cpp`, `GeologicalFormationClass.hpp/.cpp`, `GeologicalFormationSample.hpp`, `GeologicalFormation.hpp/.cpp` | Phase 2 formation configuration/codec, semantic formation class, sampled metadata and deterministic formation evaluator (shared with terrain wrapper). |
| `EnvironmentFieldSample.hpp` | `EnvironmentFieldSample` value (including `GeologicalFormationSample geologicalFormation`, POD `HydrologySample hydrology` + `bool hydrologyAvailable`, POD `ClimateSample climate` + `bool climateAvailable`) returned by queries. |
| `EnvironmentFieldConfig.hpp/.cpp` | Scene-local configuration (including nested `GeologicalFormationConfig formation`), clamping/sanitizing and JSON object codec. |
| `EnvironmentalField.hpp/.cpp` | Immutable-after-construction sampler, classification rules, optional shared formation evaluator, optional cache and statistics. |

`GeologicalTerrainSurface` (`src/world/terrain/GeologicalTerrainSurface.*`)
wraps the selected base generator and shares its `GeologicalFormation`
evaluator with `EnvironmentalField` when formation is enabled; see
[`geological-terrain-formation.md`](geological-terrain-formation.md).

`EnvironmentalField` owns:

- a `std::shared_ptr<const HeightFunction>` to the selected terrain surface;
- an optional shared `std::shared_ptr<const GeologicalFormation>` (provided by
  `GeologicalTerrainSurface` or constructed locally when enabled standalone);
- the `BoundingBox` terrain bounds (metadata and cache region; queries are not
  clamped to the box);
- a sanitized `EnvironmentFieldConfig` (including nested finite formation config);
- the selected terrain water level in metres;
- the precomputed unit bedding normal;
- the private optional cache (`std::vector<CacheEntry>`) and its mutex/statistics.

There is no singleton, static mutable cache, random device or global state.
A directly constructed `EnvironmentalField` is usable regardless of
`config.enabled`; `enabled` only gates whether `OpenWorldTerrain` builds and
publishes a field for a scene. Open World settings are owned by value in
`OpenWorldTerrainSettings::environment`, copied through `SceneTab` and
`LoadOptions`, and sanitized with the terrain blocks. `SceneContentBuilder`
exposes a virtual `std::shared_ptr<const EnvironmentalField> environmentField()
const` defaulting to null; `OpenWorldTerrain::loadScene()` builds the optional
field after constructing the selected surface and before mutating live octree
layers, wrapping the same final surface (including optional formation) and
selected water level used by terrain, water and forest.
`OpenWorldTerrain::createEnvironmentField(config, surface, mapBox,
waterLevelMeters, geologicalFormation = {})` returns null when both `enabled`
and `formation.enabled` are false or the surface is null; formation-only
settings still build the field for diagnostics and share the formation
evaluator.

The `.vkscene` codec stores the configuration as an optional
`environmentField` object inside the existing `terrainConfiguration` object.
Older documents without the member keep the disabled defaults. The writer
emits the deterministic default block as part of `writeConfiguration()`.

## Configuration defaults

`EnvironmentFieldConfig::sanitize()` is idempotent and replaces non-finite or
out-of-range values as follows (defaults shown):

| Field | Default | Sanitized range / rule |
|---|---:|---|
| `enabled` | `false` | boolean gate for Open World scene construction |
| `seed` | `0x5F1B0A21` | any `uint32_t` |
| `sampleStepMeters` | `16` m | finite, clamped to `[1, 128]` m |
| `exposedRockNormalY` | `0.84` | finite, clamped to `[0.05, 0.97]` |
| `soilNormalY` | `0.94` | finite, clamped to `[0.06, 0.999]`, and at least `exposedRockNormalY + 0.01` (capped at `0.999`) |
| `maxSoilDepthMeters` | `2.5` m | finite, clamped to `[0.1, 10]` m |
| `sandBandMeters` | `8` m | finite, clamped to `[0, 256]` m |
| `gravelBandMeters` | `3` m | finite, clamped to `[0, 256]` m |
| `alluvialBandMeters` | `14` m | finite, clamped to `[0, 256]` m |
| `curvatureReferencePerMeter` | `0.002` 1/m | finite, clamped to `[1e-5, 1]` 1/m |
| `beddingDipDegrees` | `0` deg | finite, clamped to `[-80, 80]` deg |
| `beddingAzimuthDegrees` | `0` deg | finite, wrapped to `[-180, 180]` deg; azimuth is measured from `+X` toward `+Z` |
| `strataThicknessMeters` | `24` m | finite, clamped to `[2, 256]` m |
| `cacheCapacity` | `0` | clamped to `[0, 65536]`; `0` disables the cache |
| `formation.enabled` | `false` | gates optional Phase 2 formation wrapper/metadata |
| `formation.intensity` | `1.0` | clamped to `[0, 2]` |
| `formation.regionalStructureScaleMeters` | `4096` m | clamped to `[512, 16384]` m |
| `formation.mountainFormationStrength` | `1.0` | clamped to `[0, 2]` |
| `formation.ridgeDefinition` | `0.65` | clamped to `[0, 1]` |
| `formation.valleyFormationStrength` | `0.85` | clamped to `[0, 2]` |
| `formation.geologicalLayerInfluence` | `0.7` | clamped to `[0, 1]` |
| `formation.fineDetailIntensity` | `0.4` | clamped to `[0, 1]` |
| `formation.refinementLevel` | `4` | clamped to `[1, 4]` active bands |
| `formation.lodDetailLimit` | `4` | clamped to `[1, 4]` max active band cap |
| `formation.horizontalDisplacementMeters` | `32` m | clamped to `[0, 128]` m; additionally bi-Lipschitz safety-limited in the evaluator |

`EnvironmentFieldConfig::fromJson()` reads present fields over current values
and sanitizes; `toJson()` emits exactly these fields plus the nested
`geologicalFormation` object in deterministic order. Older JSON without
`geologicalFormation` keeps formation disabled defaults.

## Sample fields, properties and units

`EnvironmentFieldSample` is a compact trivially copyable/standard-layout value
(108 bytes on the current 64-bit build after the Phase 2 formation extension;
the historical Phase 1 snapshot was 68 bytes). Unrequested fields stay
default-initialized and must not be read.

| Property bit | Sample field(s) | Units and range | Meaning |
|---|---|---|---|
| `Elevation` | `elevationMeters` | world metres, exact `HeightFunction::getHeightAt(x,z)` | selected terrain height |
| `Slope` | `slope` | dimensionless rise/run, `>= 0` | `sqrt(Hx^2 + Hz^2)` |
| `Orientation` | `normal`, `aspectRadians` | unit upward normal; radians in `[0, 2*pi)` | surface normal and steepest-descent azimuth from `+X` toward `+Z`; aspect `0` on flat terrain (`slope <= 1e-6`) |
| `Curvature` | `curvaturePerMeter` | 1/m, clamped to `[-10, 10]` | signed mean curvature; positive in concave-up valleys/bowls, negative on convex ridges |
| `RidgeValley` | `ridgeScore`, `valleyScore` | `[0, 1]` each | curvature normalized by `curvatureReferencePerMeter`; ridge = `clamp(-k/kref)`, valley = `clamp(k/kref)` |
| `GeologicalClass` | `geologicalClass` | `GeologicalClass` enum | deterministic initial surface classification |
| `RockExposure` | `rockExposure` | `[0, 1]` | slope/ridge/class exposure heuristic |
| `Lithology` | `lithologyId` | `0..7` | deterministic analytic bedding-layer id (not a material id) |
| `RockHardness` | `rockHardness` | `[0.25, 0.95]` | deterministic per-layer hardness, `1` = resistant |
| `SoilClass` | `soilClass` | `SoilClass` enum | soil class derived from geological class and depth |
| `SoilDepth` | `soilDepthMeters` | `[0, maxSoilDepthMeters]` m | deterministic soil-depth heuristic |
| `Moisture` | `moisture` | `[0, 1]` | static terrain/soil/water baseline, not live weather |
| `FormationClass` | `geologicalFormation.formation` | `GeologicalFormationClass` enum | dominant geological formation class (neutral `Unknown` when formation disabled) |
| `FormationStructure` | `geologicalFormation.formationInfluence`, `regionalInfluence`, `ridgeInfluence`, `valleyInfluence`, `erosionInfluence` | `[0, 1]` each | structural formation/region/ridge/valley/erosion-shaping influences |
| `GeologicalLayer` | `geologicalFormation.geologicalLayerId` | `0..15` | discrete analytic strata layer id |
| `GeologicalOrientation` | `geologicalFormation.geologicalOrientation` | unit vector | bedding/stratification surface normal |
| `RefinementLevel` | `geologicalFormation.refinementBand` | `0..4` | active spatial band (0 disabled, 1 regional .. 4 fine) |
| `FlowDirection`..`ErosionPotential` (bits 17..24) | `hydrology.*` + `hydrologyAvailable` | `HydrologySample` | attached Phase 5 hydrology channels: direction/accumulation, watershed/basin/river/lake ids, channel/width, water distance/proximity, hydrology moisture, wetland/flood, drainage/erosion/sediment; neutral defaults when detached; zero extra height calls |
| `Temperature`..`RainShadow` (bits 25..31) | `climate.*` + `climateAvailable` | `ClimateSample` | attached Phase 8 climate channels: temperature/snowline, precipitation, moisture/soil/humidity/wetness, wind direction/intensity/exposure, solar exposure, snow probability/accumulation/coverage/melt, windward/rain-shadow; neutral defaults when detached; zero extra height calls |
| `All` | all 32 bits | — | `0xFFFFFFFF` |
| `None` | none | — | `0`; returns `true` with zero height queries |

`sample(x, z, out)` requests `All`. `sample(x, z, properties, out)` masks
unknown bits with `All`, computes only requested outputs and their internal
dependencies, and sets `out.properties` to the implemented requested mask. On
an invalid field, non-finite `x`/`z`, or a non-finite required height or
derivative, it resets `out` to default values and returns `false`; no NaN or
Inf is returned as valid data. Sampling is `const` and does not mutate the
terrain, bounds or config. Outside the stored bounding box queries remain
valid whenever the underlying `HeightFunction` is defined (the existing
generator fallback applies).

## Mathematical definitions

Let `H(x,z) = heightFunction->getHeightAt(x,z)` and `d =
sampleStepMeters`. Central differences use:

- `Hx = (H(x+d,z) - H(x-d,z)) / (2d)`
- `Hz = (H(x,z+d) - H(x,z-d)) / (2d)`
- `Hxx = (H(x+d,z) - 2H(x,z) + H(x-d,z)) / d^2`
- `Hzz = (H(x,z+d) - 2H(x,z) + H(x,z-d)) / d^2`
- `Hxz = (H(x+d,z+d) - H(x+d,z-d) - H(x-d,z+d) + H(x-d,z-d)) / (4d^2)`

The upward unit normal, slope and signed mean curvature are:

- `normal = normalize(-Hx, 1, -Hz)`
- `slope = sqrt(Hx^2 + Hz^2)`
- `curvature = ((1 + Hz^2) Hxx - 2 Hx Hz Hxz + (1 + Hx^2) Hzz) / (2 (1 + Hx^2 + Hz^2)^(3/2))`, clamped to `[-10, 10]`

Aspect is `atan2(-Hz, -Hx)` wrapped to `[0, 2*pi)`, or `0` when
`slope <= 1e-6`. Ridge and valley scores are
`clamp(-curvature / curvatureReferencePerMeter, 0, 1)` and
`clamp(curvature / curvatureReferencePerMeter, 0, 1)`.

### Analytic strata, lithology and hardness

The unit bedding normal for dip `theta` and azimuth `phi` is
`nb = (sin(theta) cos(phi), cos(theta), sin(theta) sin(phi))`. With bedding
thickness `Tb` and surface point `p = (x, H(x,z), z)`, the layer index is
`floor((p dot nb) / Tb)`. The two's-complement layer index and `seed` are
hashed with a SplitMix64 cascade; the low 3 bits are `lithologyId` and the
next 24 bits form `u in [0,1)`, giving
`rockHardness = clamp(0.25 + 0.70 * u, 0.25, 0.95)`. Negative layers and large
coordinates are supported. Folds, faults, unconformities and deformation are
not modelled.

### Soil, classification, exposure and static moisture

Low-frequency seeded Perlin variation is clamped to `[0,1]` as
`p_lambda(x,z) = clamp(0.5 + 0.5 * Perlin2D((x/lambda + offsetX, z/lambda +
offsetZ)), 0, 1)`, with seed-derived channel offsets (`lambda = 180 m` for
soil, `140 m` for moisture). Let `ny` be the normal Y component, `h = H -
waterLevel`, `S = slope`, `R_h = rockHardness`, `R_ridge`/`R_valley` be the
scores, and `d_max = maxSoilDepthMeters`:

- `f_flat = smoothstep(soilNormalY, 0.992, ny)`
- `f_valley = 0.55 + 0.45 * R_valley`
- `f_weather = 0.55 + 0.45 * (1 - R_h)`
- `f_noise = 0.85 + 0.30 * p_180(x,z)`
- `soilDepthMeters = clamp(d_max * f_flat * f_valley * f_weather * f_noise,
  0, d_max)`

Geological classification applies this order:

1. `ny < exposedRockNormalY` -> `ExposedRock`
2. `ny < soilNormalY` -> `Sedimentary`
3. `h <= alluvialBandMeters` and `R_valley >= 0.15` -> `AlluvialDeposit`
4. `h <= gravelBandMeters` and (`R_ridge >= 0.20` or `ny < 0.985`) -> `Gravel`
5. `h <= sandBandMeters` -> `Sand`
6. `h <= alluvialBandMeters` and `S <= 0.05` -> `AlluvialDeposit`
7. `soilDepthMeters <= 0.18` or (`R_h > 0.82` and `soilDepthMeters < 0.35`) ->
   `Sedimentary`
8. otherwise -> `Soil`

Rock exposure is
`clamp((1 - smoothstep(exposedRockNormalY, soilNormalY, ny)) + 0.35 *
R_ridge * (1 - soilDepth/d_max) + classExposure, 0, 1)`, where
`classExposure` is `0.20` for `Sedimentary`, `0.25` for `ExposedRock`, and
`0` otherwise.

Soil class follows the geological class and depth: `Alluvial` for alluvial
deposits, `Sandy` for sand, `Gravelly` for gravel, `Bedrock` for exposed or
sedimentary rock, `ThinSoil` for `Soil` with `soilDepthMeters <
0.25 * d_max`, and `Loam` otherwise.

Static moisture is a terrain/soil/water-level baseline only:

- `w_p = 1` for `h <= 0`, else `exp(-h / max(3 * alluvialBandMeters, 1))`
- `soilCoverage = clamp(soilDepthMeters / d_max, 0, 1)`
- `moisture = clamp(0.18 + 0.35 * w_p + 0.18 * R_valley + 0.17 *
  soilCoverage - 0.22 * S / (1 + S) + 0.08 * p_140(x,z), 0, 1)`

Live weather, temperature, precipitation, evapotranspiration, sun/wind
exposure, runoff, erosion and full vegetation/biome simulation are not part of this
channel.

## Selective height-query dependencies

The implementation uses one shared evaluation path per query mask:

| Requested properties | `getHeightAt` calls | Stencil / internal dependencies |
|---|---:|---|
| `None` | 0 | none |
| `Elevation` | 1 | center |
| `Lithology`, `RockHardness` (alone or together) | 1 | center plus analytic strata hash |
| `Slope`, `Orientation` (alone or together) | 5 | center + four axial neighbours |
| `Curvature`, `RidgeValley` | 9 | center + 4 axial + 4 diagonal |
| `GeologicalClass`, `RockExposure`, `SoilClass`, `SoilDepth`, `Moisture` | 9 | required morphology/strata/soil dependencies; only requested outputs populated |
| `FormationClass`, `FormationStructure`, `GeologicalLayer`, `GeologicalOrientation`, `RefinementLevel` (alone or combined) | 1 | center height + shared formation evaluator metadata; no finite-difference stencil |
| `All` | 9 | shared maximum stencil (formation metadata reuses center height; hydrology and climate add zero height calls) |
| hydrology bits 17..24 only | 1 | center height + O(1) hydrology grid lookups; zero extra height calls beyond existing path |
| climate bits 25..31 only | 1 | center height + O(1) climate grid query; zero extra height calls beyond existing path |

## Geological and soil semantic mapping

Classification values are semantic data, independent of material/brush IDs
and of LandBrush, MaterialMix or SurfaceEffects. Stable renderer-independent
keys are the future material-mapping interface:

| `GeologicalClass` | `geologicalClassName()` | `geologicalMaterialKey()` |
|---|---|---|
| `Unknown` | Unknown | `unknown` |
| `ExposedRock` | Exposed rock | `rock.exposed` |
| `Sedimentary` | Sedimentary terrain | `rock.sedimentary` |
| `Soil` | Soil | `soil` |
| `Sand` | Sand | `sand` |
| `Gravel` | Gravel | `gravel` |
| `AlluvialDeposit` | Alluvial deposit | `alluvium` |

| `SoilClass` | `soilClassName()` | `soilMaterialKey()` |
|---|---|---|
| `Bedrock` | Bedrock | `bedrock` |
| `ThinSoil` | Thin soil | `soil.thin` |
| `Sandy` | Sandy | `sand` |
| `Gravelly` | Gravelly | `gravel` |
| `Alluvial` | Alluvial | `alluvium` |
| `Loam` | Loam | `loam` |

Mapping these keys to existing Terrain/Material Groups is intentionally left
to a later material phase.

## Optional cache and invalidation semantics

Caching is disabled by default (`cacheCapacity = 0`). When enabled, the field
allocates one fixed vector of cache entries at construction; sampling performs
no per-sample allocation. Keys are exact `(float x bits, float z bits,
implemented property mask)`; values are exact computed samples. The table uses
open addressing with linear probing over the fixed vector; a full table evicts
the home slot, which affects only future hit rate and never result values.

- `clearCache()` empties entries and resets hit/miss counters.
- `invalidateRegion(minX, minZ, maxX, maxZ)` swaps reversed bounds, ignores
  non-finite inputs, and invalidates occupied entries whose sample XZ lies
  inside the inclusive rectangle (marking tombstones that lookups skip and
  insertion reuses). Callers that mutate a terrain region must include a
  `sampleStepMeters` halo if cached finite-difference stencils touching that
  region should be refreshed.
- `cacheEntryCount()`, `cacheCapacity()`, `cacheHits()` and `cacheMisses()`
  report state under the cache mutex; `memoryBytes()` reports
  `sizeof(EnvironmentalField) + capacity * sizeof(CacheEntry)` (`CacheEntry` is
  84 bytes on the current build).
- A mutex guards lookup/insertion/invalidation so concurrent sampling is safe;
  cached results are bit-identical to direct results regardless of thread
  scheduling. Direct sampling with caching disabled is lock-free.
- Lookup and insertion probe at most 64 slots (or the table capacity when
  smaller); a full table evicts its home slot on insertion rather than
  scanning the entire capacity on every unique miss. This bounds worst-case
  unsuccessful lookup/insertion cost while preserving hit/miss result parity.
- The cache is a CPU performance optimization only and is not uploaded or
  shared with any GPU resource. It only accelerates repeated identical
  point/mask queries, not nearby distinct points.

## Open World and UI integration

- `OpenWorldTerrainSettings` owns the independent `environment` block;
  `sanitize()` sanitizes it alongside Classic fBM and Fibonacci settings.
  `readConfiguration()` reads optional `terrainConfiguration.environmentField`
  (including nested `geologicalFormation`); `writeConfiguration()` writes both
  deterministically.
- `OpenWorldTerrain` constructs the selected base surface, wraps it with
  `GeologicalTerrainSurface` only when `formation.enabled` (preserving exact
  base behavior when disabled), then builds the environmental field from the
  final surface and selected generator water level, shares the formation
  evaluator, logs construction, keeps it for the scene lifetime, and exposes it
  through `environmentField()`. Existing terrain, SDF, water, forest, material
  and rendering behavior is unchanged when both options are disabled (default).
- `OpenWorldTerrainWidget` adds the **Geological Formation (Phase 2)** section
  (enable/intensity/regional scale/mountain/ridge/valley/layer/fine/refinement/
  LOD limit/horizontal warp controls) and the **Environmental Field (CPU
  foundation)** section (enabled, seed, sample step, rock/soil thresholds, max
  soil depth, sand/gravel/alluvial bands, curvature reference, bedding
  dip/azimuth/thickness and cache entries), plus a read-only diagnostic sample
  readout with formation metadata and a cached CPU geological debug-map preview
  (formation class, regional/ridge/valley/erosion influence, layer id,
  refinement band). Both use the existing Apply / Regenerate Terrain flow and
  are shown only for active Open World scenes.
- `MyApp::syncOpenWorldTerrainWidget()` passes the active builder's field to
  the widget on the main thread and clears it outside Open World.
- Detailed Phase 2 formation mathematics, horizontal warp limits, terrain
  wrapper behavior, multi-scale/LOD integration and debug tools are specified
  in [`geological-terrain-formation.md`](geological-terrain-formation.md).

## Diagnostics, tests and measurements

- `tests/environment_field_test.cpp` (`scripts/test_environment_field.sh`):
  121 CPU checks covering config sanitize/JSON, property masks, enum keys,
  analytic slope/normal/aspect/curvature, exact query dependency counts, all
  geological/soil classes, seed/config determinism, boundaries and non-finite
  inputs, cache hit/miss/invalidation/capacity/memory behavior, evaluation
  order, concurrent cached sampling, settings/LoadOptions isolation and both
  Open World generators. Logs go under
  `logs/geological-environmental-field-phase1/tests/`.
- `tests/environment_field_benchmark.cpp`
  (`scripts/bench_environment_field.sh`): host-dependent CPU timings for direct
  selective/full sampling, optional cache warm-up/hit speedup and memory on both
  generators; writes `benchmark.txt`/`benchmark.json` under
  `logs/geological-environmental-field-phase1/measurement/` and fails on
  direct/cache parity or hit accounting mismatch.
- `tests/environment_field_debug_maps.cpp`
  (`scripts/generate_environment_field_maps.sh`): CPU diagnostic PPM/PNG maps
  (elevation, slope, curvature, geological class, soil class, static moisture)
  and class counts under
  `logs/geological-environmental-field-phase1/debug-maps/`.
- Phase 2 tools: `tests/geological_terrain_formation_test.cpp`
  (`scripts/test_geological_terrain_formation.sh`),
  `tests/geological_terrain_formation_benchmark.cpp`
  (`scripts/bench_geological_terrain_formation.sh`) and
  `tests/geological_formation_debug_maps.cpp`
  (`scripts/generate_geological_formation_maps.sh`); logs live under
  `logs/geological-terrain-formation/`.
- Folder README/API files under `src/` were intentionally not edited because
  documentation changes are limited to `docs/`.

## CPU/GPU boundary and future compatibility

The field and formation layers add no GPU resource, binding, descriptor,
shader or renderer pass. Future GPU compatibility is preserved by:

- POD/value `EnvironmentFieldConfig`, `GeologicalFormationConfig`,
  `GeologicalFormationSample`, `HydrologySample` and `EnvironmentFieldSample`
  (trivially copyable; sample is standard-layout) with explicit units/ranges;
  bits 17..24 are implemented hydrology channels and bits 25..31 remain
  reserved;
- deterministic, seed-driven, analytic formulas and exact same-source height
  sampling, suitable for later quantization into the design report's packed
  2D grid;
- semantic material keys decoupled from existing GPU brush/material indices.

A later phase must add the packed field upload, CPU/GPU parity sampling helper
and quantization/fixed-order CPU-GPU parity tests when a real renderer/material
or vegetation consumer exists. Same-host repeated/concurrent determinism is
verified; cross-platform transcendental functions (`Perlin2D`, `exp`, `pow`,
`atan2`) may differ by a few ULP until quantized.

## Known limitations

- Classification, soil depth, static moisture and Phase 2 geological formation
  are deterministic terrain heuristics, not calibrated geology/pedology/
  hydrology/climate models.
- Strata are planar layered hashes with Phase 2 terraced geometry; no folds,
  faults, unconformities or geological deformation simulation.
- Central differences at the configured step (default 16 m) approximate
  general terrain and can show cell-scale curvature/class patchiness on steep
  or high-frequency terrain; the 16 m final grid resolves features down to
  ~4 cells, and sub-grid features/overhangs are not represented.
- Phase 2 formation adds coherent regional/major/medium/fine geometry and
  bounded bake-time 2D horizontal warp, but no full hydraulic/thermal erosion,
  drainage/river simulation, material mixer changes, weather coupling,
  SurfaceEffect masks or GPU field exist yet. Phase 3 tree/grass placement and
  Phase 4 road/path route suitability, material adaptation and final terrain
  field, Phase 5 hydrology (watersheds/drainage/rivers/lakes/wetlands), road
  route penalties/vegetation riparian handling and Phase 8 climate
  (temperature/precipitation/moisture/wind/solar/snow) consume the CPU field;
  climate renders through the existing compact SkyUniform snow/wetness tail,
  but no packed GPU environmental grid, shader field sampler or dynamic
  erosion/fluid simulation exists yet.
- Cache invalidation is manual and point-keyed; callers that mutate terrain
  must include the finite-difference halo and invalidate/clear themselves.
- Runtime-applied Open World edits still do not automatically write back a tab's
  `.vkscene` document (pre-existing document-save behavior); the
  `environmentField`, `hydrology` and `climate` blocks round-trip through the
  codec.
- `attachHydrologyField()` and `attachClimateField()` clear the exact-point
  cache; callers must attach before sharing the field and rebuild/reattach on
  terrain changes. Hydrological/climate fields are static deterministic
  terrain-derived approximations, not fluid/groundwater/climate-change/erosion
  simulations.

## Phase 11 surface formation cross-link

Phase 11 adds `SurfaceFormationField` under `src/world/environment/` as Stage F, consuming this field plus hydrology/erosion/climate; it does not add new `EnvironmentProperty` bits. See [`integrated-world-generation.md`](integrated-world-generation.md).

## Phase 12 geological exposure provider

`EnvironmentalField` accepts an optional `const GeologicalExposureProvider*`
constructor argument (or `attachGeologicalExposureProvider()`); null
preserves exact Phase 1/2/10 analytic classification. Phase 12
`GeologicalState` implements the provider from actual exposed strata/layers,
overriding geological class/hardness/exposure/soil class/depth/layer id while
keeping all 32 `EnvironmentProperty` bits and the existing sample/cache
contract unchanged. `SurfaceFormationField` also accepts an optional
`const ErosionSampleProvider*` so it can read aggregate geological erosion
samples without depending on a concrete geotime type. See
[`geological-time-machine.md`](geological-time-machine.md).
