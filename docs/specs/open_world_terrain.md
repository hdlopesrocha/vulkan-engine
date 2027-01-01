# Open World terrain generation

This specification defines the live Open World terrain contract: the preserved
Classic fBM generator, the independent Fibonacci Curves generator, their shared
height/SDF pipeline and the scene-local selector/UI/regeneration ownership.
The full geometric design and measured report is
[`../reports/open_world_fibonacci_terrain.tex`](../reports/open_world_fibonacci_terrain.tex),
which is a dated engineering report; the source, tests and this specification
are authoritative for current behavior. The optional Phase 1 CPU environmental
field contract is [`environmental-field.md`](environmental-field.md) with the
dated implementation evidence in
[`../reports/geological_environmental_fields_implementation.tex`](../reports/geological_environmental_fields_implementation.tex).

## Generators

`OpenWorldTerrainAlgorithm` (`src/world/terrain/OpenWorldTerrainAlgorithm.hpp`)
has two values:

- **`ClassicFbm` (default)** — the existing `OpenWorldSurface` class
  (`src/world/terrain/OpenWorldSurface.*`): Inigo Quilez fBM SDF with
  `BaseShape::CappedCylinder` map-bounded columns, IQ fBM layer controls,
  biome-gated open-field flattening and ridged erosion-mimic mountains. Its
  public API, mathematical construction, parameters and defaults are unchanged;
  the default Open World configuration remains
  `OpenWorldTerrainConfig::terrainParameters()` (8,192 m square, 16 m columns,
  512 m nominal relief, 4,096 m base wavelength, 160 m ridges, water 0 m).
- **`FibonacciCurves`** — `FibonacciTerrainSurface`
  (`src/world/terrain/FibonacciTerrainSurface.*`) wrapping one immutable
  `FibonacciCurveNetwork` (`FibonacciCurveNetwork.*`, `FibonacciTerrainCurve.*`)
  built from `FibonacciTerrainParameters` (`FibonacciTerrainParameters.*`,
  `FibonacciRidgeProfile.hpp`). It uses Golden Angle sunflower anchors mapped
  to the rectangular map, Fibonacci-normalized hierarchy ratios, deterministic
  recursive parent-child branches, a 2D uniform-bin spatial index, bounded
  smooth-max composition of curve ridge profiles and a curve-distance valley
  carve. It never evaluates fBM; the only shared Perlin mask is the optional
  open-field biome flattening post-process (`biomeInfluence`, shared flattening
  controls, defaults tuned for the same 8,192 m map). Defaults are in
  `OpenWorldTerrainConfig::fibonacciParameters()`.

Both generators implement `HeightFunction` and `SignedDistanceFunction`.
`src/world/terrain/TerrainColumnGrid.*` is the shared bounded heightfield grid:
parallel column sampling, a conservative per-node slope envelope over a
four-cell probe disk, bilinear height/slope lookup and conservative SDF
distance (`gap / sqrt(1 + slopeBound^2)`, probe-radius clamped, negative below,
positive above). The map box clips the infinite heightfield with
`IntersectedDistanceFunction`; this is a conservative lower bound on the true
3D distance, not an exact Euclidean SDF.

## Scene integration

`OpenWorldTerrainSettings` (`src/world/scenes/OpenWorldTerrainSettings.*`) is a
value-type snapshot with `algorithm`, an independent `classicFbm`
(`OpenWorldSurface::Parameters`) block, an independent `fibonacci`
(`FibonacciTerrainParameters`) block, an independent, default-disabled
`environment` (`EnvironmentFieldConfig`) block containing the nested `formation`
(`GeologicalFormationConfig`) controls, an independent, default-disabled
`vegetationDensity` (`VegetationDensityConfig`) block for Phase 3 environmental
vegetation distribution, an independent, default-disabled `linearFeatures`
(`LinearFeatureConfig`) block for Phase 4 terrain-aware roads/paths, and an
independent, default-disabled `hydrology` (`HydrologyConfig`) block for Phase 5
terrain-aware hydrology. Default
construction chooses Classic fBM and initializes both terrain blocks from
`OpenWorldTerrainConfig`. Editing one block never changes the others;
`sanitize()` clamps/repairs invalid values, including the environment/formation,
vegetation density, linear feature, climate, erosion and Phase 10
`ecosystem` (`EcosystemConfig`) blocks. The `.vkscene`
`terrainConfiguration` codec reads optional `environmentField` (with optional
`geologicalFormation` nested object), `vegetationDensity`, `linearFeatures`,
`hydrology`, `climate`, `erosion`, `ecosystem`, `worldGenesis` and
`surfaceFormation` objects and writes them deterministically; documents without
them keep the disabled defaults. The vegetation density contract is
[`vegetation-density-fields.md`](vegetation-density-fields.md); the Phase 4
linear feature contract, curve/profile/route/terrain-grid/material/clearance
rules and open-load order are
[`terrain-aware-linear-features.md`](terrain-aware-linear-features.md); the
Phase 5 hydrology contract is
[`terrain-aware-hydrology.md`](terrain-aware-hydrology.md); the Phase 8
climate/weather/seasonal contract is
[`climate-weather-seasonal-systems.md`](climate-weather-seasonal-systems.md);
the Phase 6 landscape evolution/erosion contract is
[`landscape-evolution-erosion.md`](landscape-evolution-erosion.md); the
Phase 10 ecosystem/emergent-biome contract is
[`advanced-ecosystems-emergent-biomes.md`](advanced-ecosystems-emergent-biomes.md).

Per-tab ownership and build flow:

1. `SceneTab` owns `OpenWorldTerrainSettings` (`openWorldTerrain()`,
   `setOpenWorldTerrain()`), independent per tab for the tab lifetime.
2. `LoadOptions::openWorldTerrain` carries a value copy on the main thread into
   the deferred `SceneManager` build snapshot.
3. `SceneManager::setActiveOpenWorldTerrain()` sanitizes and stores the
   snapshot only when the active type is exactly `scene::kOpenWorldType`;
   `createTab()` copies `LoadOptions::openWorldTerrain`; `startLoad()` uses the
   tab's snapshot for an Open World build so menu/programmatic regeneration
   cannot reset it.
4. `SceneTypeRegistry`'s `open-world` factory calls
   `OpenWorldTerrain::setTerrainSettings(options.openWorldTerrain)`.
5. `OpenWorldTerrain::loadScene()` sanitizes its stored settings and constructs
   the selected surface over the same map box/column step **before** clearing
   layer octrees. If `settings.environment.formation.enabled` is true (Phase 2,
   default off), `OpenWorldTerrain::createGeologicalSurface()` wraps that
   surface in a `GeologicalTerrainSurface` that applies bounded bake-time
   horizontal warp + four-band formation offsets and bakes one final
   conservative `TerrainColumnGrid`; the wrapper is used for terrain stamping,
   water clipping, the scene-local forest `heightFunction` and all height/SDF
   queries. When disabled, no wrapper/grid is allocated and the exact base
   surface is used. When `settings.linearFeatures.enabled` is true (Phase 4,
   default off), route requests are resolved against a pre-road
   `EnvironmentalField`, a `LinearFeatureNetwork` is built from authored +
   resolved features, and when `terrainModificationEnabled` is true the
   selected/geological surface is wrapped by `RoadModifiedTerrainSurface` (one
   final conservative `TerrainColumnGrid`/SDF; disabled bypasses it exactly).
   The same step builds the optional read-only `EnvironmentalField` from the
   selected/final surface, map box and selected generator water level through
   `OpenWorldTerrain::createEnvironmentField()` when `environment.enabled`,
   `formation.enabled`, `vegetationDensity.enabled`,
   `linearFeatures.enabled`, `hydrology.enabled`, `climate.enabled`,
   `erosion.enabled` or `ecosystem.enabled` is active
   (sharing the formation evaluator, auto-building for vegetation/linear
   features/hydrology/erosion/ecosystem even when the standalone field is off, and adding
   an 8192-entry exact-point cache if the caller left capacity at zero); it is
   exposed by `SceneContentBuilder::environmentField()` and the field itself
   never mutates terrain/SDF. When `climate.enabled` is true, a pre-road
   `ClimateField` is built with the route-resolution field (and pre-road
   hydrology runoff input when hydrology is enabled); after the final
   road-modified surface a final climate field is baked, optionally rebuilt
   with final hydrology water proximity, attached to the final environmental
   field (cache cleared) and exposed by `SceneContentBuilder::climateField()`.
   When `hydrology.enabled` is true, pre-road/final hydrology fields are baked
   and attached as before and receive the optional climate runoff grid
   (`rainRunoff`/`snowmeltRunoff`/`soilMoisture`); generated river markers are
   painted into the opaque terrain after road paint and generated lake prisms
   are stamped into the transparent water layer after the sea slab. When
   `vegetationDensity.enabled` is true,
   `OpenWorldTerrain::createVegetationDensityField()` constructs the shared
   `VegetationDensityField` evaluated from that same field and exposes it via
   `SceneContentBuilder::vegetationDensityField()`; the scene forest build
   receives it by shared pointer and the raymarch grass sampling job attaches
   it for that build. When `ecosystem.enabled` is true, after the final
   environmental/climate/hydrology state is built, `OpenWorldTerrain`
   constructs one shared read-only `EcosystemField` from that field
   (`createEcosystemField()`), exposes it via
   `SceneContentBuilder::ecosystemField()`/`SceneDocumentScene`, logs cells,
   grid step, profiles, preset, simulation steps, mean canopy/diversity,
   disturbed cells, memory and build time, and maps the preset's three
   renderer tree families through `useSpeciesProfiles`/`familySpecies`; the
   existing tree placement multiplies Phase 3/8 density by ecosystem tree
   family placement/spacing/generation/scale guidance and the raymarch grass
   sampling job multiplies ground-cover density by the ecosystem field.
   When `worldGenesis.enabled` is true, Phase 11 instead builds one complete
   `WorldGenerationConfig` from the per-tab settings and runs
   `WorldGenerationCoordinator` with the app-owned `WorldGenerationCache` as
   optional previous data before any live octree mutation. The coordinator
   derives independent stage seeds/resolutions, validates the A--I dependency
   graph (Foundation -> Geological Structure -> Climate -> Hydrology ->
   Landscape Evolution -> Surface Formation -> Ecosystems -> Linear Features ->
   Environment Preparation), produces `WorldGenerationData` (base/geological/
   eroded/road/final terrain, environment/climate/hydrology/pre-erosion
   hydrology/erosion/surface-formation/ecosystem/vegetation-density fields,
   linear network, environment prep and compact manifest) and logs world
   identity plus per-stage statuses/timings. `OpenWorldTerrain` assigns these
   outputs to its existing stamping/water/forest pipeline and exposes
   `surfaceFormationField()`, `worldGenerationManifest()` and
   `worldGenerationProgress()` through `SceneDocumentScene`; failed/cancelled
   generation throws before layer mutation and leaves the cached active world
   unchanged. Legacy blocks remain the exact path when World Genesis is
   disabled. The same network is exposed by
   `SceneContentBuilder::linearFeatureNetwork()`, passed to the grass job and
   `BuildSettings::linearFeatures`, used for curved vegetation clearance, and
   painted onto the opaque terrain via `PaintSignedDistanceOperation` +
   `RoadPaintBrush` at `min(paintTileMeters, terrainTile)` after terrain
   stamping (stored SDF values unchanged). Disabled vegetation density/linear
   features allocate nothing and keep the original material/heightmap and
   surface/SDF behavior. The water layer is
   stamped by `OpenWorldTerrain::stampWater()` as a two-tile-inset sea slab
   (top exactly at the selected config water level, default 0; bottom at half
   the map-box `kMinY`; four-tile / 64 m leaves). Opaque terrain above the
   plane occludes the slab naturally and supplies the shoreline and refracted
   depth; the slab does not subtract the terrain tree, because the shallow
   Classic fBM ocean (minimum about -15.6 m) leaves a zero-bias difference
   field with no negative corner on the aligned 16 m lattice (zero at `y = 0`,
   terrain-excluded positive at `y = -16`) and collapses to an empty root.
   Materials/biomes/scene-layer setup are unchanged.
6. `OpenWorldTerrain` derives from `OpenWorldTerrain` but explicitly uses
   `defaultTerrainSettings()` (Classic fBM) and never exposes/consumes the
   Fibonacci selector; SceneTypeRegistry's `dynamic-materials` factory does not
   forward `LoadOptions::openWorldTerrain`.

## Real-world texture coordinates (1 m cycle)

All built-in scenes except Main now use real-world metre texture units; Main
keeps the historical 0.01 painter scale (100 m cycle) as an explicit exception:

- `OpenWorldTerrainConfig::kTextureCycleMeters = 1.0f` and `kTextureUvScale =
  1.0f / kTextureCycleMeters = 1.0f` (mirrored by `OpenWorldTerrain` aliases).
- `OpenWorldTerrain` constructs the terrain and water `TriplanarMappingPainter`
  with `glm::vec2(kTextureUvScale)`, so per-vertex triplanar UVs, SDF
  surface-following mapping and 2D texture lookups span one metre per cycle in
  X/Y/Z; height-map displacement with frequency 1 and the live 3D procedural
  coordinate `q = worldPos * uvScale` likewise use a 1 m tile/period.
- The scene-local forest build sets `sceneforest::BuildSettings::treeUvScale =
  glm::vec2(kTextureUvScale)`; `BiomeForestBuilder` forwards it through
  `TreeHandler::applyToOctree(..., glm::vec2 uvScale)`. Tree branch SDF nodes
  therefore also carry 1 m texture coordinates in Open World; Lisbon and
  Madeira pass the same `1.0` scale, while Main's `GlobalTrees` explicitly
  overrides `treeUvScale` to `0.01` for its historical 100 m cycle.
- `LisbonTerrain`, `MadeiraTerrain`, `DesertBiome`, `InlandWaterStamp`,
  generic `SceneDocumentScene` objects/views and `ModelDocument::stamp` use the
  same `1.0` scale; `TriplanarMappingPainter` itself still defaults to `0.01`
  for legacy callers, and Main's `HeightmapIslandTerrain`,
  `InfiniteTerrainListener` and inherited catalogue stamp explicitly at `0.01`.
- The snow overlay keeps its own fixed shader scale.

## Scene-specific UI and safe regeneration

`OpenWorldTerrainWidget` (`src/ui/widgets/OpenWorldTerrainWidget.*`) is a
Widget in the World category titled **Open World Terrain**. `Widget` carries an
availability flag (`isAvailable()`/`setAvailable()`) separate from user
visibility; `WidgetManager` skips unavailable widgets in rendering and the
Panels menu. `MyApp::syncOpenWorldTerrainWidget()` checks the actual active
type every frame and makes the panel available/scene-active only for
`scene::kOpenWorldType` (and loads the active tab's settings when the tab
changes). It is absent in Main, Test, Dynamic Materials, SDF Materials and all
other scenes.

The panel exposes **Terrain Generation Algorithm** (`Classic fBM` default,
`Fibonacci Curves`), shows Classic fBM parameters when selected, and organized
Fibonacci sections General, Curve Structure, Fibonacci Hierarchy, Branching,
Ridge and Valley, Performance and Terrain Adaptation. All controls map to
implemented parameters and are tooltipped. The panel also contains the
**Geological Formation (Phase 2)** section (enable, overall intensity,
regional structure scale, mountain formation strength, ridge definition,
valley formation strength, geological layer influence, fine-detail intensity,
refinement level 1--4, LOD detail limit 1--4 and horizontal displacement),
**Environmental Field (CPU foundation)** section (enabled, seed, sample step,
rock/soil thresholds, soil depth, elevation bands, curvature reference,
bedding dip/azimuth/thickness and optional exact-point cache entries), an
**Environmental Vegetation Density (Phase 3)** section (enable toggle, global/
forest/grass density, clustering, patch scale, environmental/geological/slope/
moisture/elevation influence, minimum spacing override, scene-local LOD
distance, profile selection and a seven-mode debug preview: environmental
suitability, density, geological influence, moisture influence, profile
suitability, final placement distribution and 512 m chunk ownership/
boundaries), a **Terrain-Aware Roads and Paths (Phase 4)** section (enable,
terrain-modification and vegetation-clearance toggles, terrain grid/paint tile,
add/delete road or path, feature/type/surface/width/shoulder/max grade/cut/fill/
camber/adaptation controls, per-feature modify/clear toggles and clearance/
falloff, control-point XZ/width/elevation editing with append/insert/remove,
procedural route start/end/grid-step/hard-slope generation appending editable
generated features, and a seven-mode CPU debug preview: road layout/frames/
widths/shoulders/control points, route suitability cost, hard route constraints,
terrain grade, cut/fill, vegetation clearance and 512 m affected chunks, plus a
vertical profile comparison plot), a **Terrain-Aware Hydrology (Phase 5)**
section (enabled, resolution, D8/MFD + exponent, depression mode, minimum
channel contributing area, headwater threshold, river width scale/growth/
headwater/min/max/confluence widening, lake/wetland sensitivity, moisture
distance, geological/erosion influence, river-paint/lake-stamp toggles and
budgets, 13-mode cached CPU debug preview with explicit river centerline/lake
shoreline overlays, world X/Z readout and downstream/upstream trace status), a
**Climate, Weather and Seasonal Landscape (Phase 8)** section (enabled, six
procedural presets, season + continuous transition, nine weather states +
transition seconds, temperature offset, precipitation intensity, prevailing
wind direction/intensity, cloud coverage, snow accumulation/melting,
deterministic weather seed, latitude/base temperature/seasonal amplitude/lapse,
annual precipitation/orographic/rain-shadow/elevation-gain strengths, regional
moisture/humidity, wind shelter/gust, solar strength, snowline offset,
hydrology influence, 10-channel cached CPU debug preview with world X/Z sample
readout and applied field summary), an **Ecosystems, Ecological Niches and
Emergent Biomes (Phase 10)** section (enable, nine presets, simulation/
regeneration/diversity/competition/forest-density/canopy/disturbance/seasonal/
root-soil/grid-step controls, natural or forced succession stage, disturbance
type/fire mortality mode, root/soil feedback toggle, seed, per-species profile
toggles, 12-channel cached CPU preview with resolution/profile selection,
world X/Z sample readout and applied summary), a **World Genesis -
Integrated Procedural World Formation (Phase 11)** section (enable, world seed,
Draft/Standard/High quality, resolution scale, chunk size, preserve authored
linear features, allow regional generation, A--I stage enable toggles,
regeneration stage selection, Generate World, Regenerate Selected Stages,
Rebuild Invalidated Stages, Reset to Original Generated Terrain, Restore Saved
Configuration, Cancel Generation, progress/manifest readout and a 13-channel
cached CPU debug preview), and a read-only diagnostic sample readout
at an entered world X/Z plus a cached CPU geological debug-map preview
(formation class, regional/ridge/valley/erosion influence, layer distribution,
refinement band); the applied field, vegetation density field, linear-feature
network, hydrology field, climate field, ecosystem field and surface-formation field
pointers plus world-generation manifest/progress/cancel state are passed on the
main thread by `MyApp::syncOpenWorldTerrainWidget()` and cleared outside Open World.
`MyApp::applyOpenWorldTerrain()` clears cancellation and attaches the shared
world-generation cache to the deferred rebuild; `MyApp::saveActiveSceneDocument()`
writes the active Open World `terrainConfiguration` back into saved `.vkscene`
recipes.
`MyApp::syncActiveClimate()` applies the active Open World climate config once
per applied field to the active scene WeatherSystem (existing presets/
precipitation/transition/cloud/wind/temperature overrides) and publishes
compact `ClimateRenderSettings` to the sky renderer each frame.
The scene-local `vegetationDensity.lodDistanceMeters` is used by
`MyApp::effectiveVegetationLodDistance()` for the existing renderer's impostor/
card hand-off while enabled; it never changes placement.

The widget owns a local draft; **Apply / Regenerate Terrain** is enabled only
when dirty and the scene is not loading/streaming. Applying snapshots the
sanitized settings on the main thread, stores them on the active Open World tab,
sets `keepCamera = true`, and queues
`SceneManager::requestGenerate(scene::kOpenWorldType, options)`. The existing
deferred `SceneManager::poll()`/build-thread/host finalize path rebuilds the
tab; render/UI code never constructs terrain or mutates octrees. **Reset to
Defaults** resets only the draft; switching tabs preserves each tab's applied
settings; a failed build surfaces the error and keeps the tab unready rather
than claiming ready content. Parameter changes require Apply; no rebuild occurs
from tab switching or mere draft edits.

## Tests

- `scripts/test_fibonacci_terrain.sh` (`tests/fibonacci_terrain_test.cpp`,
  322 checks): Golden Angle/Fibonacci-scale/normalization and anchor bounds,
  parameter validation, curve determinism/hierarchy/parent-child/scales/bounds,
  spatial-bin coverage and seam continuity, heightfield determinism/bounds/
  coverage/seed/depth sensitivity/transitions/concurrency, SDF signs/roots/
  conservative Lipschitz/column continuity/map-box clipping/unbounded fallback,
  per-tab settings/LoadOptions independence, Dynamic Materials Classic fBM
  default and fBM regression checks.
- `scripts/test_open_world_sdf.sh` (`tests/open_world_sdf_test.cpp`, 73
  checks): preserved Classic fBM/BaseShape/config regression suite, including
  deep negative ocean altitudes.
- `scripts/test_open_world_water.sh` (`tests/open_world_water_test.cpp`, 14
  checks): tight `BoxDistanceFunction` root containment and the Open World
  water slab on the aligned lattice (non-empty Surface root, plane signs,
  custom water level, two-tile inset); no app or GPU.
- `scripts/bench_fibonacci_terrain.sh`
  (`tests/fibonacci_terrain_benchmark.cpp`): CPU timings/memory for network
  generation, spatial index, split column/slope baking, surface construction,
  baked/raw height queries.
- `scripts/test_environment_field.sh` (`tests/environment_field_test.cpp`, 121
  checks): Phase 1 CPU environmental field config/codec, selective query
  dependencies, analytic geometry, classification/soil/seed determinism,
  boundaries/invalid inputs, cache/invalidation/concurrency, settings isolation
  and Classic fBM + Fibonacci field integration. Companion
  `scripts/bench_environment_field.sh` and
  `scripts/generate_environment_field_maps.sh` record measured CPU timings and
  diagnostic classification maps; see
  [`../reports/geological_environmental_fields_implementation.tex`](../reports/geological_environmental_fields_implementation.tex).
- `scripts/test_geological_terrain_formation.sh`
  (`tests/geological_terrain_formation_test.cpp`, 66 checks): Phase 2
  formation config/codec, deterministic formation sampling and ranges,
  bi-Lipschitz horizontal warp bound, disabled exact parity with both
  generators, formation metadata integration/selective queries, multi-scale
  refinement/LOD cap equivalence, continuity/coarse-scale identity, conservative
  SDF/vertical sphere-trace safety and Classic + Fibonacci default-map wrapper
  integration. Companion `scripts/bench_geological_terrain_formation.sh` and
  `scripts/generate_geological_formation_maps.sh` record measured CPU
  construction/sampling/refinement/memory results and diagnostic maps under
  `logs/geological-terrain-formation/`; see
  [`../reports/geological_terrain_formation.tex`](../reports/geological_terrain_formation.tex).
- `scripts/test_vegetation_density_fields.sh`
  (`tests/vegetation_density_field_test.cpp`, 76 checks): Phase 3 density
  config/codec, built-in profile catalog, continuous environmental/geological
  suitability behavior, moisture/water/elevation/slope constraints,
  deterministic density evaluation, multi-scale coherence/clearings/patch
  scale, cache invalidation, deterministic world-cell sampler with negative/large
  coordinates, no-overlap/minimum spacing, independent tile partition
  equality/no duplicates/no gaps, LOD placement stability and scene-local
  settings isolation. Companion `scripts/bench_vegetation_density_fields.sh` and
  `scripts/generate_vegetation_density_maps.sh` write CPU benchmark/maps under
  `logs/vegetation-density-fields/`; Maximum-mode Open World runtime evidence
  (Classic enabled/disabled and Fibonacci enabled) is in the same log task
  folder; see [`../reports/vegetation_density_fields.tex`](../reports/vegetation_density_fields.tex).
- `scripts/test_linear_features.sh` (`tests/linear_feature_test.cpp`, 136
  checks): Phase 4 config/style/request codec and scene-local settings,
  data-driven types, variable-width Hermite curves/arc-length/degenerate/
  sharp-turn/explicit-up frames/closest point, vertical grade/cut-fill profile
  and feasibility reporting, route hard/soft suitability and bounded
  deterministic A* generation/editability, network hits/camber-banking/
  continuity/bounds/modification disables, existing material resolver/road
  paint brush delegation, curved natural vegetation clearance and density-field
  integration, conservative modified terrain wrapper/SDF/disabled parity,
  incremental height/slope equivalence, order/duplicate overlap, negative/large
  coordinates and chunk/query-order independence. Companion
  `scripts/bench_linear_features.sh` and
  `scripts/generate_linear_feature_maps.sh` write CPU benchmark/maps under
  `logs/terrain-aware-linear-features/`; Maximum-mode Open World Classic and
  Fibonacci enabled/disabled runtime logs/scenes/screenshots are in the same
  task folder; see
  [`../reports/terrain_aware_linear_features.tex`](../reports/terrain_aware_linear_features.tex).
- `scripts/test_hydrology_field.sh` (`tests/hydrology_field_test.cpp`, 135
  checks + `tests/hydrology_water_stamp_test.cpp`, 15 checks): Phase 5
  hydrology config/codec/disabled parity, EnvironmentalField attach/cache/zero
  extra height calls, priority-flood/raw/D8/MFD/flat robustness, plane/
  mountain/valley/closed-basin/twin-tributary/flat-outlet/multiple-watershed
  fixtures, lake surfaces/shorelines, channel/river network/widths/monotonic
  elevation, negative/large coordinates/determinism/rebuild invalidation,
  geological/wetland/flood/moisture/erosion response, road route weights/
  crossing diagnostics, vegetation wetland boost/channel/open-water suppression
  and actual opaque river-paint/transparent lake-stamp reuse/gates/caps.
  Companion `scripts/bench_hydrology.sh` and
  `scripts/generate_hydrology_maps.sh` write benchmark and both-generator
  13-map fixtures under `logs/terrain-aware-hydrology/`; Maximum-mode Classic/
  Fibonacci enabled/disabled runtime logs/scenes/screenshots are in the same
  task folder; see
  [`../reports/terrain_aware_hydrology.tex`](../reports/terrain_aware_hydrology.tex).
- `scripts/test_climate_field.sh` (`tests/climate_field_test.cpp`, 157 checks):
  Phase 8 climate config/preset/sanitize/JSON/OpenWorld settings round-trip and
  scene-local independence, disabled parity, EnvironmentalField bits 25..31
  attach/cache/zero extra height calls, determinism/query-order/chunk-seam/
  negative-large coordinate/finite boundary tests, flat/isolated-mountain/
  mountain-range/deep-valley/sheltered-basin/coastal fixtures, temperature/
  lapse/season/hemisphere/solar orientation, orographic windward/leeward/rain
  shadow/wind reversal/elevation gain, wind direction/shelter/gust/weather
  modifiers, snowline/offset/snow accumulation/melting/slope/orientation,
  moisture/weather wetness, climate runoff grid (rain/snowmelt/clear vs rain/
  invalid/disabled) into hydrology, hydrology response/rebuild determinism,
  vegetation climate suitability/seasonal/species diagnostics and climate
  renderSettings packing. Companion `scripts/bench_climate.sh` and
  `scripts/generate_climate_maps.sh` write benchmark JSON and both-generator
  10-map fixtures under `logs/climate-weather-seasonal/`; Maximum-mode runtime
  evidence is under the same task folder; see
  [`../reports/climate_weather_seasonal_systems.tex`](../reports/climate_weather_seasonal_systems.tex).
- `scripts/test_erosion_field.sh` (`tests/erosion_field_test.cpp`, 84 checks):
  Phase 6 erosion config/codec/scene isolation, disabled exact parity,
  deterministic rebuild/original preservation/accounting, synthetic inclined
  plane/isolated mountain/mountain range/V-valley/river channel/closed basin/
  alluvial fan/steep cliff fixtures, geological resistance/layer metadata,
  independent process toggles, multi-scale/iterations, regional bounds,
  negative/large coordinates, cache invalidation, evolved env/vegetation/
  linear-feature/hydrology recalculation, conservative eroded SDF/sign/probe
  contract and both Classic/Fibonacci generators. Companion
  `scripts/bench_erosion.sh` and `scripts/generate_erosion_maps.sh` write
  benchmark JSON and both-generator 14-map fixtures under
  `logs/landscape-evolution-erosion/`; see
  [`../reports/landscape_evolution_erosion.tex`](../reports/landscape_evolution_erosion.tex).
- When `erosion.enabled` is true, Open World builds an internal initial
  environment field/hydrology on the selected/geological terrain, runs
  `ErosionField` iterations, wraps the surface with `ErodedTerrainSurface`
  before linear routes/road surface/final fields/hydrology/vegetation and
  stamps the evolved conservative terrain; `recalculateHydrology` selects
  rebuilt final hydrology vs explicit reuse, existing road features are
  preserved/re-evaluated, and original terrain is restored when disabled.

- `scripts/test_ecosystem_field.sh` (`tests/ecosystem_field_test.cpp`, 312
  checks): Phase 10 ecosystem config/preset/sanitize/JSON/OpenWorld
  `terrainConfiguration.ecosystem` codec and scene isolation, disabled/invalid
  fields, 12 species profiles and sanitize, synthetic dry hillside/humid
  valley/riverbank/alpine/grassland/shrubland/dense-forest fixtures, continuous
  niches and biome weights, competition/canopy/shade/forest floor, bounded
  root/soil outputs and source immutability, succession/disturbance/recovery,
  seasonal no-rebake/no-regeneration, spatial coherence/clearings, large/
  translated coordinates, non-finite/clamping, chunk boundaries, incremental
  `rebuildRegion` and placement helpers. Companion `scripts/bench_ecosystem.sh`
  and `scripts/generate_ecosystem_maps.sh` write fresh benchmark JSON and
  12-channel both-generator maps under `logs/advanced-ecosystems-emergent-biomes/`;
  Maximum-mode runtime evidence is under the same task folder; see
  [`../reports/advanced_ecosystems_emergent_biomes.tex`](../reports/advanced_ecosystems_emergent_biomes.tex).
- `scripts/test_world_generation.sh` (`tests/world_generation_test.cpp`, 229
  checks): Phase 11 stage/graph ordering, missing prerequisites, cycle/self
  detection, transitive invalidation, config/sanitize/codec/conversion/scene
  isolation, world identity/independent stage streams/effective seeds and
  quality resolution scaling, surface formation field weights/regional rebuild,
  chunk grid/boundary continuity/order determinism, full staged generation
  with real climate/hydrology/erosion/surface/ecosystem/vegetation/linear data
  exchange, manifest round-trip/compactness/compatibility, deterministic
  parallel generation, erosion/original terrain policy, climate->hydrology,
  surface->ecosystem, authored/route/road linear integration, cache
  cancellation/failure retention and failed-stage recovery.
  Companion `scripts/bench_world_generation.sh` and
  `scripts/generate_world_generation_maps.sh` write fresh benchmark JSON and
  13-channel both-generator maps/manifests under
  `logs/integrated-world-generation/`; see
  [`../reports/integrated_world_generation.tex`](../reports/integrated_world_generation.tex).
- Maximum-mode Open World land-hole screenshots were fixed by restricting the
  global material-displacement activation scan in `MyApp::preRenderPass()` to
  materials referenced by the published raymarch table; SDF octree compression
  is disabled by default and was not the cause. Fresh enabled/disabled captures
  show complete terrain.

## Phase 12 geological time codec and loader

`OpenWorldTerrainSettings` adds default-disabled `geologicalTime`
(`GeologicalTimelineConfig`, `terrainConfiguration.geologicalTime`). When
World Genesis is enabled, Stage E owns the timeline and evolved surface. When
World Genesis is disabled and `geologicalTime.enabled` is true, the legacy
Open World loader runs the same `GeologicalTimeMachine` before its final
environment/hydrology/water/forest build, skips the separate direct Phase 6
erosion pass, updates the selected water level to the final simulated sea
level, exposes `geologicalEvolution()`/`geologicalState()`, and attaches the
final `GeologicalState` exposure provider to `EnvironmentalField`. The widget
adds timeline/event editing, preview/checkpoint navigation, cross-section,
location history and 25-channel CPU debug controls (including Task 29 river
incision/soil depth/drainage channels). Setting `VULKAN_GEOLOGY_VALIDATION_VIEW`
at scene load builds Task 29 `GeologicalHistoryDiagnostics` and opens the
compact validation overlay used by the runtime closure captures. The Open World
layer octrees and `GeologicalTimeMachine` share the app-wide Task 27
`MemoryBudgetController` passed through `LoadOptions::memoryBudgetController`.
See [`geological-time-machine.md`](geological-time-machine.md).


## Phase 13 dynamic hydrological evolution block

`OpenWorldTerrainSettings::hydrologicalEvolution` (`HydrologyEvolutionConfig`,
default disabled) is serialized under
`terrainConfiguration.hydrologicalEvolution` and forwarded by
`toWorldGenerationConfig()`. World Genesis Stage E or the legacy Open World
loader runs the deterministic hydrological landscape evolution pass (optional
after Phase 12 geological time) before final environment/hydrology/water/forest
and exposes the result through `OpenWorldTerrain`/`SceneContentBuilder`/
`SceneDocumentScene`/widget/MyApp. See
[`dynamic-hydrological-landscapes.md`](dynamic-hydrological-landscapes.md).

## Phase 14 persistent living worlds block

`OpenWorldTerrainSettings::ecologicalEvolution` (`EcologicalEvolutionConfig`,
default disabled) is serialized under `terrainConfiguration.ecologicalEvolution`
and forwarded by `toWorldGenerationConfig()`. World Genesis Stage G or the
legacy Open World loader initializes/simulates the persistent
`EcologicalWorld` after final environment/climate/hydrology/ecosystem state and
before forest/grass placement, publishes an immutable
`EcologicalRenderSnapshot`, forwards it to `BiomeForestBuildSettings` and
exposes `ecologicalWorld()`/`ecologicalRenderSnapshot()` through
`OpenWorldTerrain`/`SceneContentBuilder`/`SceneDocumentScene`/widget/MyApp. See
[`persistent-living-worlds.md`](persistent-living-worlds.md).
