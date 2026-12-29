# Advanced ecosystems, ecological niches and emergent biomes (Phase 10)

Status: live implementation (29 December 2026). Dated evidence, measured
benchmarks and validation captures are in
[`../reports/advanced_ecosystems_emergent_biomes.tex`](../reports/advanced_ecosystems_emergent_biomes.tex);
source, tests, scripts, this specification and the handbook are authoritative
for live behaviour.

## Prerequisite verification and missing dependency

Verified present and implemented before Phase 10:

- Phase 1/2 environmental/geological fields and terrain formation
  (`src/world/environment/`, `EnvironmentalField`, `GeologicalTerrainSurface`).
- Phase 3 environmental vegetation density fields
  (`src/world/vegetation/VegetationDensityField.*`) and existing tree/grass/
  SDF placement/impostor/LOD pipelines.
- Phase 4 terrain-aware linear features (`src/world/linear/`).
- Phase 5 terrain-aware hydrology (`src/world/hydrology/`).
- Phase 6 landscape evolution/erosion (`src/world/erosion/`).
- Phase 8 spatial climate, weather and seasonal systems
  (`src/world/climate/`, `docs/reports/climate_weather_seasonal_systems.tex`).
- Phase 9 physically based atmosphere, sky and volumetric weather
  (`docs/reports/physical_atmosphere_sky_volumetrics.tex`).
- Existing `OpenWorldTerrain`, `OpenWorldTerrainSettings`/widget, tree/forest
  `BuildSettings`/impostor placement, `VegetationSampler` raymarch grass
  sampling and material/climate shading architecture.

**Missing prerequisite (documented, not fabricated):** Phase 7 geological
material formation remains unimplemented. There is no
`docs/reports/geological_material_formation.tex`, Phase 7 specification or
geological-material runtime. Phase 10 therefore consumes the existing
`EnvironmentalField` geological/soil classes, rock exposure/hardness and
formation metadata that already exist from Phases 1–2; it does not invent or
claim a Phase 7 material layer.

## Scope and explicit exclusions

Implemented:

- a reusable, one-public-type-per-header, Vulkan-free CPU module under
  `src/world/ecosystem/` with a deterministic scene-local `EcosystemField`
  sampled once from the final shared `EnvironmentalField` (including attached
  climate/hydrology state);
- a representative immutable 12-species catalogue spanning tree, small-tree,
  shrub, grass and ground-cover/forest-floor layers with continuous ecological
  niche ranges, structural/visual attributes, root/soil parameters, reproduction
  parameters, succession ranges, sensitivities and biome/geological/soil/
  formation affinities; nine ecological configuration presets mapping the three
  existing renderer tree families to existing `TreeSpeciesId` profiles;
- continuous niche suitability (temperature, precipitation, moisture,
  elevation, slope, solar exposure, wind exposure, water proximity, soil
  fertility, rock exposure/hardness, geological/soil/formation class
  compatibility, flooding tolerance, understory light, snow/drought response)
  rather than hard biome masks;
- deterministic damped multi-step ecological simulation with local
  neighbourhood competition, succession progress/stages, spatially coherent
  lightweight disturbance and recovery, forest vertical structure/canopy/
  understory light, forest floor (leaf litter, deadwood, moss, fern, exposed
  soil, rock, openings/clearings), species diversity and continuous blended
  biome composition;
- explicit staged, bounded, one-way root/soil feedback: vegetation-derived
  root cohesion, moisture retention, organic soil, runoff/erosion resistance,
  effective soil moisture/fertility and drainage/retention modifiers used in
  subsequent ecological suitability and placement outputs, without mutating
  terrain/climate/hydrology/erosion/source environmental fields;
- optional lightweight disturbance/recovery: deterministic spatially coherent
  mortality/windthrow/drought and future-extensible fire mortality mode (no
  ignition/spread/fuel simulation); recovery follows succession/time;
- continuous seasonal/climate coupling through analytic query overloads that
  update deciduous leaf loss, foliage tint, snow/ground response and drought
  stress without rebaking/regenerating forest structure;
- existing pipeline integration: tree family placement multiplies existing
  Phase 3/8 density, respects ecosystem tree spacing/generation/scale guidance
  across the existing nine-layer tree asset/impostor/LOD architecture; grass/
  SDF placement multiplies existing ground-cover density by ecosystem placement
  multipliers and spatial gates with world-space seeding; configured renderer
  tree families use the preset's species profiles when ecosystem is enabled;
- Open World integration: `OpenWorldTerrainSettings::ecosystem` serialized as
  `terrainConfiguration.ecosystem`; `SceneContentBuilder::ecosystemField()` and
  `SceneDocumentScene` forwarding; load order/logging/forest species mapping;
  `OpenWorldTerrainWidget` controls/presets/species toggles and 12-channel
  cached CPU diagnostic preview/readout; `MyApp` shares the field with
  background grass sampling;
- default-off exact parity: disabled configuration builds no field, allocates
  no GPU resources, and leaves every existing placement/rendering path
  unchanged.

Explicitly excluded: full individual-based/agent forest or physiological
ecosystem simulation, validated botany/ecophysiology/soil chemistry, global or
per-frame simulation, new GPU ecosystem renderer/pass/buffer/binding/texture,
wildfire spread/fuel/ignition simulation, Phase 7 material formation and any
replacement of existing terrain/vegetation/hydrology/climate renderers.

## Module and ownership

| File | Public type / role |
|---|---|
| `EcosystemBiome.hpp` | `EcosystemBiome` (nine continuous community classes), count, names. |
| `EcosystemStructuralLayer.hpp` | `EcosystemStructuralLayer` (emergent/canopy/sub-canopy/understory/shrub/ground/forest floor), count, names. |
| `EcosystemSuccessionStage.hpp` | `EcosystemSuccessionStage` reporting labels, progress mapping, names. |
| `EcosystemDisturbanceType.hpp` | `EcosystemDisturbanceType` (none/mortality/windthrow/drought/fire), names. |
| `EcosystemDebugChannel.hpp` | `EcosystemDebugChannel` (12 CPU diagnostic channels), count, names. |
| `EcosystemPreset.hpp/.cpp` | `EcosystemPreset` (nine presets), names/parser, `applyEcosystemPreset`, `ecosystemPresetTreeSpeciesId`. |
| `EcosystemSpeciesProfile.hpp/.cpp` | `EcosystemSpeciesProfile` ranges, structural/visual/reproduction/root/soil fields, compatibility arrays, `sanitize()`. |
| `EcosystemSpeciesCatalog.hpp/.cpp` | Immutable 12-profile built-in catalogue and id lookup. |
| `EcosystemConfig.hpp/.cpp` | Default-disabled configuration, `sanitize()`, JSON codec. |
| `EcosystemSpeciesSample.hpp` | Per-species sample: niche/factors/density/placement multiplier/scale/generation/tint. |
| `EcosystemSample.hpp` | Aggregated community/forest-floor/root-soil/seasonal sample. |
| `EcosystemField.hpp/.cpp` | CPU world-space grid, niche/competition/succession/disturbance simulation, derived fields, O(1) sampling, seasonal query, incremental region rebuild, summaries/memory. |

## Configuration defaults and sanitized ranges

`EcosystemConfig::sanitize()` is idempotent:

| Field | Default | Range / rule |
|---|---|---|
| `enabled` | `false` | gate for build/integration; disabled preserves legacy exactly |
| `seed` | `0xEC0523A1` | any uint32; deterministic disturbance/noise |
| `preset` | `TemperateMixedForest` | invalid -> `TemperateMixedForest` |
| `resolutionMeters` | `64` m | `[8, 512]` m world-space grid step |
| `simulationYears` | `80` yr | `[0, 1000]` offline deterministic succession duration |
| `regenerationSpeed` | `1.0` | `[0.05, 4]` growth/step rate multiplier |
| `speciesDiversity` | `0.70` | `[0, 1]` reduces preset species skew |
| `competitionIntensity` | `0.65` | `[0, 1]` local crowding/water competition strength |
| `competitionRadiusMeters` | `128` m | `[0, 2048]` m, clamped empirically to at most 3 grid cells |
| `forestDensity` | `1.0` | `[0, 2]` woody layer density scale |
| `canopyCoverage` | `0.85` | `[0, 1]` upper canopy coverage target |
| `disturbanceIntensity` | `0.15` | `[0, 1]` lightweight damage strength |
| `seasonalResponse` | `1.0` | `[0, 1]` analytic seasonal modulation |
| `rootSoilInfluence` | `0.50` | `[0, 1]` bounded staged root/soil feedback |
| `initialSuccessionStage` | `-1` | `[-1, 5]`; `-1` starts bare and progresses, `0..5` overrides |
| `disturbanceType` | `Windthrow` | invalid -> `Windthrow`; Fire requires `fireEnabled` |
| `fireEnabled` | `false` | enables the optional simple fire mortality mode |
| `rootSoilFeedback` | `true` | enable staged one-way effective moisture/fertility outputs |
| `enabledSpeciesMask` | `0xFFFFFFFF` | bit `i` selects catalogue profile `i` (`i < 32`) |

Nine preset bundles adjust simulation years, regeneration, diversity,
competition, forest density, canopy target, disturbance and root/soil
influence while preserving enabled/seed/resolution: Mediterranean woodland,
temperate mixed forest, coniferous forest, alpine, grassland, shrubland,
riparian woodland, wetland and semi-arid.

## Ecological model

### Species catalogue and continuous niches

The built-in catalogue has 12 representative profiles: cork oak, temperate
broadleaf oak, montane conifer, riparian willow, alpine juniper, holm oak,
Mediterranean scrub, grassland meadow, wetland sedge, forest fern, forest moss
and alpine heath. `EcosystemSpeciesProfile` carries explicit ecological,
structural, visual, reproduction and root/soil parameters; each profile is
sanitized.

For each cell/species the field computes a geometric-mean niche response from
independent continuous range responses (linear ramp to preferred plateau, smooth
ramp down to a maximum), plus drought/water/flood penalties. Factor apply
includes class compatibility weights, solar/understory light (shade-tolerant
profiles relax open-sky solar dependence but respond to canopy light),
wind/water/soil/rock/snow and geological/soil/formation class. No hard biome
step or single-threshold mask is used.

### Deterministic offline simulation

The world-space hierarchical grid step is `resolutionMeters`; grid dimensions
are `ceil(extent/step)+1` (at least 2). Environment inputs are sampled once:
elevation/water height, slope/aspect, geological/soil classes, rock
exposure/hardness, soil depth/fertility prior, static moisture, climate
temperature/precipitation/wind/solar/snow/seasonal factor (or deterministic
fallbacks without attached climate), hydrology water proximity/wetland/flood/
channel state and weather water-body flags.

Simulation uses at most 64 deterministic steps (`nominalStep = 5 /
regenerationSpeed`): each step computes canopy/light/crowding/root aggregate
arrays, then bounded local-neighbourhood competition (centre plus up to
$\pm 3$ cells weighted by inverse squared distance), damped fixed-point density
relaxation (`alpha=0.35` for multi-step updates), succession progress toward a
soil/climate-dependent cap, disturbance application at one mid-simulation step
and recovery age, and a staged one-way effective soil moisture/fertility update
for the next step. After the final step, aggregate arrays are recomputed and
all final derived per-cell fields (canopy, light, competition, structure,
diversity, forest floor, root/soil outputs, seasonal response, continuous biome
weights) are finalized. Disturbance damage is a deterministic spatially
coherent blend of rotated and world-space value noise modulated by disturbance
type (windthrow uses wind exposure, drought/fire favour dry areas, mortality is
type-neutral), intensity and optional fire gate; recovery decays the damage
with a deterministic regeneration-dependent time constant.

### Emergent structure and biomes

- **Competition/forest structure:** canopy coverage is a saturating function of
  woody layer density/crown density; understory light is exponential in canopy;
  structural layer coverage sums enabled profile densities; canopy height is
  maturity-weighted woody height; species diversity is the effective Shannon
  participation ratio; effective species count is reported.
- **Emergent patterns:** continuous niche gradients plus deterministic local
  competition, spatial noise/disturbance and profile clustering produce
  coherent patches, edges, clearings and open/closed contrasts (verified by
  synthetic dry/humid/riparian/alpine/grassland/shrubland/forest fixtures and
  spatial-coherence checks). No hard cell mask or per-instance global
  simulation is used.
- **Forest floor:** leaf litter, deadwood, moss, fern, exposed soil, rock,
  shrub/grass/ground cover and clearing fractions derive from final canopy,
  species layer composition, decay/disturbance and effective moisture.
- **Continuous biomes:** every cell stores normalized weights for all nine
  biomes, blending a continuous environmental prior (temperature,
  precipitation, moisture, elevation, water proximity/wetland, solar, rock,
  slope, wind) with a normalized species-affinity composition; the dominant
  biome is only the largest component. Adjacent climates transition smoothly.
- **Root/soil interactions:** root cohesion, moisture retention, organic soil,
  canopy shade, runoff reduction, erosion resistance modifier and staged
  effective soil moisture/fertility are explicit outputs. Feedback is bounded,
  staged, one-way and never writes into source climate/hydrology/erosion or
  environmental fields.
- **Succession/disturbance:** continuous succession progress and reporting
  stages progress over simulation time, respect `initialSuccessionStage`, and
  recovery after disturbance; fire is only an optional mortality mode.
- **Seasonal/climate coupling:** analytic query overloads evaluate seasonal
  leaf loss, tint, ground/foliage response, snow and drought stress from
  `ClimateQueryState` without changing densities, canopy, succession, root
  cohesion or memory. Season changes never regenerate forest structure.

Phase 11 world generation optionally supplies a Stage F `SurfaceFormationField` to `EcosystemField` (bounded fertility/moisture adjustment) and orchestrates the existing field through the A--I dependency graph; see [`integrated-world-generation.md`](integrated-world-generation.md).

## Placement and rendering integration

- **Existing tree forest:** `sceneforest::BuildSettings::ecosystem` is forwarded
  into `tree::findBiomeForests`. Candidate acceptance multiplies the existing
  Phase 3/8 density by `sampleTreeFamily(...).placementMultiplier` (or
  ecosystem `density` when no Phase 3 field), requires a non-zero ecosystem
  placement, applies ecosystem tree/small-tree profile minimum spacing and
  cross-family spacing, and sets deterministic generation/scale guidance with
  profile age variation. When ecosystem is enabled, Open World sets existing
  `BuildSettings::useSpeciesProfiles=true` and maps the three renderer families
  through `ecosystemPresetTreeSpeciesId` to existing `TreeSpeciesId` values;
  the nine-layer asset/impostor/LOD pipeline is unchanged. No separate tree
  placement/render pipeline is created.
- **Existing grass/SDF placement:** `app::buildVegetationSamples` accepts an
  optional shared `const EcosystemField*`. Candidate density multiplies the
  existing Phase 3/8 density by the ecosystem ground-cover placement
  multiplier/density; world-space seed, spatial/clump gating, stochastic
  rounding and `bucket.densities` use the ecosystem response when active.
  `PendingRaymarchSamples`/`MyApp` share the scene field with background
  sampling; the SDF grass scene builder and renderer are unchanged.
- **No new GPU resources:** ecosystem is CPU-only; the widget/offline 12
  channels are CPU-resampled diagnostic maps, not new GPU `DebugMode` views,
  textures, SSBOs or passes. Material/shader paths remain the existing
  Phase 8/9 snow/wetness/foliage/tree/impostor pipeline.

## Open World load order, controls and diagnostics

Load order with ecosystem enabled: terrain surface/geological+road wrappers →
pre-ecosystem environmental field, optional climate/hydrology/erosion state
(forced field cache capacity if none configured) → optional vegetation density
→ Phase 10 `EcosystemField` build over the final shared field → optional forest
species-profile mapping and placement → grass/raymarch sampling shares the
field. The log line prints cells, grid step, enabled species count, preset,
steps, mean canopy, diversity, disturbed cell count, memory bytes and build
time; disabled builds no field and logs nothing.

`OpenWorldTerrainWidget` exposes enable; nine presets; simulation years,
regeneration speed, species diversity, competition intensity/radius, forest
density, canopy limit, disturbance intensity, seasonal response, root/soil
influence and grid step; natural/forced initial succession stage; disturbance
type and fire mortality toggle; one-way root/soil feedback; seed; per-species
profile toggles; 12-channel diagnostic selection, resolution, profile selector,
refresh, cached CPU map, world X/Z sample readout (canopy/height/light/
competition/succession stage/diversity/dominant biome/disturbance/recovery/
litter/deadwood/moss/fern/shrub/grass/soil moisture/root/runoff/organic/
seasonal/leaf loss/drought) and applied summary.

## Tests, benchmark and debug maps

- `scripts/test_ecosystem_field.sh` (`tests/ecosystem_field_test.cpp`, **312
  checks, 0 failures**): config/preset/codec/scene isolation, disabled/invalid
  fields, species catalogue/sanitize, synthetic dry hillside/humid
  valley/riverbank/alpine/grassland/shrubland/dense forest, continuous niches/
  biome weights, competition/canopy/shade/forest floor, root-soil outputs and
  source-field immutability, succession, deterministic disturbance
  types/recovery, seasonal no-rebake/no-regeneration, spatial coherence/
  clearings, translated large coordinates, finite/clamping/non-finite checks,
  chunk-boundary continuity, incremental `rebuildRegion` and placement helpers.
- `scripts/bench_ecosystem.sh` (`tests/ecosystem_benchmark.cpp`) writes fresh
  JSON under `logs/advanced-ecosystems-emergent-biomes/measurement/`: sweep
  16/32/64/128 m, nine presets, query/seasonal latencies, incremental rebuild,
  disabled field cost and both Open World generators (Classic/Fibonacci).
- `scripts/generate_ecosystem_maps.sh` (`tests/ecosystem_debug_maps.cpp`) writes
  12 channel PPM/PNG maps + `summary.json` for both generators under
  `logs/advanced-ecosystems-emergent-biomes/debug-maps/`.
- Affected standalone CPU scripts that link `OpenWorldTerrainSettings.cpp` were
  updated with `EcosystemConfig.cpp`/`EcosystemPreset.cpp` (and full ecosystem
  sources where a field/benchmark/map binary links them) so all existing
  regression runners remain linkable.
- Maximum-quality runtime verification under
  `logs/advanced-ecosystems-emergent-biomes/runtime/` covers disabled parity,
  Temperate Mixed Forest (trees/grass/shared field), Grassland, Alpine and
  Fibonacci Curves Open World scenes with validation-clean logs; all claims
  are 1280×720 host-dependent evidence as documented in the report.

## Limitations

Procedural ecological approximation, not validated ecosystem science:
12 built-in profiles (not a botanical database); grid aggregate competition,
damped fixed-point succession and deterministic heuristic noise, not individual
tree growth/mortality; no fire spread/fuel/ignition; root/soil feedback is
bounded, staged and one-way (no soil chemistry/erosion feedback loop); seasonal
queries do not regenerate structure or run time-dependent phenology; debug maps
are CPU preview/offline maps; no per-frame GPU ecosystem simulation or new
renderer; Phase 7 geological material formation remains unimplemented. Host
performance is documented for 1280×720 only; 1920×1080 headless runs hang on
the reference host and are not claimed here.

## Phase 14 life-history extension

`EcosystemSpeciesProfile` gains default-preserving life-history fields used by
the persistent individual/cohort simulator in
[`persistent-living-worlds.md`](persistent-living-worlds.md); the Phase 10
`EcosystemField` aggregate model and its defaults are unchanged. The catalogue
supplies differentiated max age/maturity/growth exponent/water/nutrient
requirements/litter/wood/decomposition/mortality/stress threshold/resprout/
dispersal/seasonal amplitude for all 12 profiles.
