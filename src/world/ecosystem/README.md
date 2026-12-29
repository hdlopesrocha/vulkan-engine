# `src/world/ecosystem/`

Vulkan-free, deterministic CPU ecosystem and emergent-biome layer (Phase 10).
It samples the existing scene-local `EnvironmentalField` (with attached
climate and hydrology state when present) once over a world-space hierarchical
grid, simulates continuous ecological niches, competition, succession,
lightweight disturbance/recovery, forest structure, forest floor and bounded
one-way root/soil feedback, and exposes O(1) world-space queries to the
existing tree and grass/SDF placement pipelines.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/advanced-ecosystems-emergent-biomes.md`](../../../docs/specs/advanced-ecosystems-emergent-biomes.md)  
**Dated evidence:** [`docs/reports/advanced_ecosystems_emergent_biomes.tex`](../../../docs/reports/advanced_ecosystems_emergent_biomes.tex)

The module creates **no GPU resources, render passes, descriptor bindings,
textures or per-frame global simulation**. Default configuration is disabled so
all existing Open World and other scenes retain exact previous placement and
rendering behavior.

## Files

| File | Public type / role |
|---|---|
| `EcosystemBiome.hpp` | `EcosystemBiome` (Mediterranean woodland, temperate mixed forest, coniferous forest, alpine, grassland, shrubland, riparian woodland, wetland, semi-arid), count, names. |
| `EcosystemStructuralLayer.hpp` | `EcosystemStructuralLayer` (emergent, canopy, sub-canopy, understory, shrub, ground, forest floor), count, names. |
| `EcosystemSuccessionStage.hpp` | `EcosystemSuccessionStage` reporting labels, progress-to-stage mapping and names. |
| `EcosystemDisturbanceType.hpp` | `EcosystemDisturbanceType` (none, mortality, windthrow, drought, optional future-extensible fire mortality mode) and names. |
| `EcosystemDebugChannel.hpp` | `EcosystemDebugChannel` CPU preview/offline map channel enum, count and names. |
| `EcosystemPreset.hpp/.cpp` | `EcosystemPreset` (nine ecological configuration bundles), names/parser, `applyEcosystemPreset`, existing `TreeSpeciesId` family mapping (`ecosystemPresetTreeSpeciesId`). |
| `EcosystemPollinationStrategy.hpp` | Plant pollination strategy enum (`SelfPollinated`, `WindPollinated`, `InsectPollinated`, `Mixed`), count, display names and JSON/string keys. |
| `EcosystemSpeciesProfile.hpp/.cpp` | `EcosystemSpeciesProfile`: ecological niche ranges, structural/visual/colour description, root/soil attributes, competition/growth/reproduction parameters, biome/geological/soil/formation affinities, tree-family mapping, Phase 14 life-history traits (`maxAgeYears`, `maturityAgeYears`, `heightGrowthExponent`, water/nutrient requirements, litter/wood fractions, decomposition/base mortality/stress threshold, resprout, dispersal mode, seasonal amplitude) and `sanitize()`. |
| `EcosystemSpeciesCatalog.hpp/.cpp` | Immutable 12-profile representative species catalogue (`defaultEcosystemSpeciesProfiles()`) spanning tree, small-tree, shrub, grass and ground-cover/forest-floor layers, plus `ecosystemSpeciesIndexById()`. |
| `EcosystemConfig.hpp/.cpp` | Default-disabled scene-local configuration, `sanitize()`, `terrainConfiguration.ecosystem` JSON codec. |
| `EcosystemSpeciesSample.hpp` | Per-species world sample POD: niche/suitability, succession/competition/canopy/disturbance/seasonal factors, density, placement multiplier, scale/generation guidance, foliage tint. |
| `EcosystemSample.hpp` | Aggregated community sample POD: environment inputs, structure/canopy/light, succession/disturbance/diversity, continuous biome weights, forest floor/clearing cover, bounded root/soil outputs and seasonal response. |
| `EcosystemField.hpp/.cpp` | Deterministic CPU world-space grid, ecological evaluation, damped multi-step succession/competition simulation, disturbance/recovery, aggregate per-cell state, O(1) bilinear sampling, seasonal query without rebake, incremental region rebuild and summaries/memory accounting. |

## Integration points

- **Configuration/Open World:** `OpenWorldTerrainSettings::ecosystem` is
  serialized as `terrainConfiguration.ecosystem` (`OpenWorldTerrainSettings.hpp/.cpp`).
  `OpenWorldTerrain` builds the field after the final environmental/climate/
  hydrology state, logs its summary and exposes it through
  `SceneContentBuilder::ecosystemField()` / `SceneDocumentScene`.
- **Existing tree pipeline:** `sceneforest::BuildSettings::ecosystem` is
  forwarded by `BiomeForestBuilder` into `tree::findBiomeForests`. Each
  candidate multiplies its existing Phase 3/8 density by the ecosystem family
  placement multiplier, respects ecosystem spacing and uses recommended
  generation/scale guidance. With an active ecosystem field the preset also
  sets `BuildSettings::useSpeciesProfiles` and the three existing renderer tree
  families to mapped `TreeSpeciesId` profiles; the nine-layer asset/impostor
  architecture is unchanged.
- **Existing grass/SDF placement:** `app::buildVegetationSamples` accepts an
  optional shared `const EcosystemField*` and multiplies ground-cover/place-
  ment density and spatial/clump gating by the ecosystem ground-cover sample.
  `PendingRaymarchSamples` / `MyApp` share the scene field with background
  sampling. World-space placement seeds avoid chunk/iteration-order dependence.
- **Open World widget / MyApp:** `OpenWorldTerrainWidget` exposes enable,
  preset, offline simulation/competition/density/canopy/disturbance/seasonal/
  root-soil/grid/initial-stage/disturbance-type/seed controls, per-species
  toggles and a 12-channel cached CPU diagnostic map/readout (with profile
  selection). `MyApp::syncOpenWorldTerrainWidget()` publishes the active
  builder's field.
- **Phase 11 surface input:** `EcosystemField` accepts an optional
  `const SurfaceFormationField*` (`nullptr` default) in its constructor; when
  valid, bounded Stage F substrate/soil/forest-soil/moisture outputs modestly
  adjust cell fertility/moisture before niche/succession evaluation. Legacy
  callers passing no surface pointer preserve Phase 10 behavior exactly.
- **Levels/scenes:** The field is scene-local and immutable after construction;
  seasonal/weather changes use analytic query modifiers and never trigger
  forest regeneration or a field rebake. Source terrain, environmental,
  climate, hydrology and erosion fields are read-only and never mutated.

## Determinism and performance notes

- The hierarchy is the configured world-space grid step (sanitized `[8, 512]`
  m); sampling is bilinear and independent of call order. `rebuildRegion()`
  recomputes derived per-cell state from final species densities over an
  inclusive world XZ rectangle and matches a full build in that region.
- Simulation uses at most 64 deterministic steps; each step computes local
  neighbourhood competition from the current aggregate arrays (bounded
  `competitionRadiusMeters` clamped to at most three cells), then updates
  species densities with damped fixed-point relaxation, succession, and a
  staged one-way effective soil moisture/fertility feedback. No global
  simulation runs per frame.
- Disturbance is a deterministic, spatially coherent noise/type potential with
  mortality/windthrow/drought/fire-mode damage applied at one mid-simulation
  step and a deterministic recovery factor/age afterwards. `Fire` is only a
  simple mortality mode (no ignition/spread/fuel model).
- CPU-only queries cost sub-microsecond for community samples and sub-
  millisecond incremental region rebuilds; memory is linear in grid cells and
  enabled profiles (see `memoryBytes()` and the Phase 10 report for measured
  numbers).

## Limitations

This is an ecological approximation for landscape structure/appearance, not a
validated ecosystem/ecophysiology model. Species are 12 representative profiles
(not a botanical database); competition and succession are grid-level aggregate
relaxations rather than individual-tree growth/mortality; season changes do not
regenerate structure; root/soil feedback is bounded, one-way and staged; fire is
an optional mortality mode only; no new renderer or per-frame GPU ecosystem
simulation is introduced. Phase 7 geological material formation remains
unimplemented and is not claimed or consumed.

## Phase 14 life-history extension

`EcosystemSpeciesProfile` carries default-preserving Phase 14 traits
(`maxAgeYears`, `maturityAgeYears`, `heightGrowthExponent`,
`waterRequirement`, `nutrientRequirement`, `litterFraction`, `woodFraction`,
`decompositionRate`, `baseMortalityRate`, `stressMortalityThreshold`,
`resproutProbability`, `dispersalMode`, `seasonalGrowthAmplitude`) with
sanitize bounds; all 12 catalogue profiles carry differentiated values. The
Phase 10 aggregate `EcosystemField` is unchanged; the new persistent
individual/cohort simulator lives in `src/world/ecology/`.


## Phase 16 flowering and pollination traits

`EcosystemSpeciesProfile` adds default-preserving flowering/pollination fields:
`EcosystemPollinationStrategy pollinationStrategy = SelfPollinated` (self,
wind, insect, mixed), `floweringSeasonStart/End` (continuous year; start==end
means no flowers), `flowerNectarProduction`, `flowerPollenProduction`,
`flowerAttractiveness`, `flowerSizeMeters`, `fruitProduction`,
`pollinationDependence` (mixed strategy) and `flowerColor`, plus `hasFlowers()`.
`sanitize()` clamps finite ranges, repairs invalid strategies and orders the
season window. All 12 default ecosystem profiles carry differentiated values
(self/wind/insect/mixed strategies, spring/summer flowering windows, nectar/
pollen/attractiveness/size/fruit/dependence/colour). The traits are consumed by
Phase 16 `InsectEcologyWorld` and `EcologicalWorld` pollination-service gating.
See `docs/specs/insect-ecology-pollination-soil-networks.md`.
