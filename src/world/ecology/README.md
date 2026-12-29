# `src/world/ecology/`

Vulkan-free, deterministic CPU persistent living-world and long-term ecological
evolution layer (Phase 14). It keeps an ecological state independent of
rendering: individual trees/shrubs and aggregated ground-cover/distant cohorts
grow, compete for local light/water/nutrients, reproduce and disperse seeds,
die into persistent deadwood/litter pools, decompose and recycle nutrients,
respond to climate and common disturbance events, and pass through emergent
structural succession. The existing `EcosystemSpeciesProfile` catalogue owns
immutable life-history traits; this module owns mutable organism, cohort, pool,
disturbance, representation and checkpoint state.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/persistent-living-worlds.md`](../../../docs/specs/persistent-living-worlds.md)  
**Dated evidence:** [`docs/reports/persistent_living_worlds.tex`](../../../docs/reports/persistent_living_worlds.tex)

No GPU resources, render passes, descriptor bindings, textures or per-frame
full-world simulation are created. The default configuration is disabled so
existing Open World/World Genesis behavior remains unchanged.

## Files

| File | Role |
|---|---|
| `EcologicalDispersalMode.hpp` | `EcologicalDispersalMode` (`Wind`, `Animal`, `Gravity`, `Water`), count/names/parser. |
| `EcologicalInitialCondition.hpp` | `EcologicalInitialCondition` (`BareGround`, `PioneerGrassland`, `Shrubland`, `YoungWoodland`, `MatureForest`, `DisturbedForest`), names/keys/parser. |
| `EcologicalRepresentation.hpp` | `EcologicalRepresentation` (`Detailed`, `Cohort`, `Statistical`) and names. |
| `EcologicalEnvironmentSample.hpp` | Cached per-cell immutable environmental inputs sampled once from existing `EnvironmentalField`/`ClimateField`/`HydrologyField`/`SurfaceFormationField` (no duplicate source field). |
| `EcologicalOrganism.hpp` | Persistent individual state: stable ID, species index, position/elevation, age, height, canopy, biomass, health/growth/reproductive maturity, stress components, mortality/disturbance, death age and deadwood; derived `carbonKg()`. |
| `EcologicalCohort.hpp` | Aggregated cohort state for ground cover/distant cells: stable ID, species, cell, count/dead count, age/height spreads, mean canopy/biomass, health/stress/mortality/disturbance and deadwood pools. |
| `EcologicalDisturbanceEvent.hpp` | Common deterministic disturbance event interface (type, center/radius, intensity, start/duration, seed, applied) over existing `EcosystemDisturbanceType` (mortality/windthrow/drought/optional fire). |
| `EcologicalDisturbanceRecord.hpp` | Compact persistent history record (event ID/type/time/center/radius/intensity, affected organisms/cohorts, killed biomass). |
| `EcologicalSample.hpp` | O(1) inspection sample: environment, biomass/carbon/canopy/height/mean age, health/stress, deadwood/litter/seed bank/regeneration/mortality/richness/biodiversity/structure/succession, counts, representation, species abundance, structural coverage, per-layer living biomass (`grassBiomassKg`, `groundCoverBiomassKg`, `shrubBiomassKg`, `canopyBiomassKg`; Phase 15 wildlife resource queries) and bounded `soilDisturbance`; Phase 16 adds `soilOrganicCarbonKg` and `pollinationService`. |
| `EcologicalAnimalImpact.hpp` | Phase 15 bounded animal-impact record (graze/browse demand, seed deposit/species, nutrient/litter deposit, soil disturbance, pollination boost) consumed by `EcologicalWorld::applyAnimalImpact()`. |
| `EcologicalInvertebrateImpact.hpp` | Phase 16 bounded invertebrate/soil-biota impact record (leaf/flower/fruit/root herbivory, litter/deadwood decomposition, mineralized nutrient, organic carbon deposit, soil disturbance, mycorrhizal nutrient/plant health boost) consumed by `EcologicalWorld::applyInvertebrateImpact()`. |
| `EcologicalMetrics.hpp` | Spatial-scale metrics: species counts/relative abundance, richness/Shannon/evenness, biomass/carbon/canopy, age and biomass-age distributions, structural-layer biomass distribution, canopy/understory biomass fractions, deadwood/litter, regeneration/mortality/ratio, habitat diversity, structural complexity and stability. |
| `EcologicalProgress.hpp` | Cooperative progress/cancellation/pause snapshot. |
| `EcologicalCheckpoint.hpp` | Named bounded checkpoint record storing versioned serialized state, time and step. |
| `EcologicalRenderTree.hpp` | Compact renderer-facing tree instance (stable organism ID, position/elevation, species/family/generation, scale, health, age, height). |
| `EcologicalRenderSnapshot.hpp/.cpp` | Immutable renderer snapshot with revision/seed/time/bounds/grid, bilinear tree-family/ground-cover sampling, compact tree list, species mask and memory accounting. Renderer/placement code reads it and never owns the simulation. |
| `EcologicalEvolutionConfig.hpp/.cpp` | Default-disabled scene-local configuration (`terrainConfiguration.ecologicalEvolution`), sanitize/clamps, bounded effective step count/time-step calculation and JSON codec; presets/initial conditions/time/speed/growth/regeneration/stress/population/disturbance/decomposition/climate/hierarchy/species-mask budgets. |
| `EcologicalDebugChannel.hpp` | 12 CPU diagnostic channels: species distribution, vegetation age, biomass, health/stress, canopy density, regeneration, mortality, succession, biodiversity, deadwood/litter, seed bank and spatial representation. |
| `EcologicalDebugMap.hpp/.cpp` | CPU PPM/preview renderer over real `EcologicalWorld::sample` state for the 12 channels. |
| `EcologicalWorld.hpp/.cpp` | Persistent deterministic simulation owner: initialization, cached environment/niche grids, growth/competition/stress, individual/cohort updates, seed production/dispersal/germination/establishment, mortality/deadwood/litter/decomposition/recycling, common disturbance history, emergent succession, hierarchical representation transitions, incremental region refresh, metrics cache, renderer snapshot, versioned serialization/deserialization with world/region/species identity validation, checkpoints/reset/replay/pause/resume/cancel/progress and memory accounting. |

## Integration points

- **Existing species catalogue:** `EcosystemSpeciesProfile` gains Phase 14
  life-history fields (`maxAgeYears`, `maturityAgeYears`,
  `heightGrowthExponent`, `waterRequirement`, `nutrientRequirement`,
  `litterFraction`, `woodFraction`, `decompositionRate`, `baseMortalityRate`,
  `stressMortalityThreshold`, `resproutProbability`, `dispersalMode`,
  `seasonalGrowthAmplitude`) with defaults preserving Phase 10; all 12
  catalogue profiles carry differentiated values.
- **Open World/World Genesis:** `OpenWorldTerrainSettings::ecologicalEvolution`
  is serialized under `terrainConfiguration.ecologicalEvolution` and forwarded
  to `WorldGenerationConfig`. World Genesis Stage G creates/simulates the
  `EcologicalWorld`, stores `WorldGenerationData::ecologicalWorld` and
  `ecologicalRenderSnapshot`, participates in stage seed/hash/cache/reuse/
  invalidation/cancellation/memory reporting. Legacy Open World runs the same
  pass after final environment/climate/hydrology/ecosystem fields and before
  tree/grass placement. `SceneContentBuilder`/`SceneDocumentScene` forward the
  persistent world and snapshot to `MyApp`/widget.
- **Existing tree placement:** `sceneforest::BuildSettings::ecologicalSnapshot`
  is forwarded by `BiomeForestBuilder` to `tree::findBiomeForests`. When valid,
  `TreeImpostor` consumes the exact snapshot tree instances through the
  existing nine-layer family/generation assets, height/slope/material/road/
  forest-mask gates and deterministic caps; null preserves prior behavior.
- **Existing grass/SDF placement:** `app::buildVegetationSamples` accepts an
  optional `const EcologicalRenderSnapshot*`; `PendingRaymarchSamples` and
  `MyApp` carry the active scene snapshot through the async sampling job. The
  snapshot ground-cover density/placement multiplier, tint, species and seed
  feed the existing bucket/SDF grass path; no new renderer or per-organism GPU
  allocation is introduced.
- **Phase 15 wildlife coupling:** `EcologicalWorld::applyAnimalImpact(x, z,
  impact)` applies bounded local grazing/browsing removal to actual living
  ground/woody organisms and cohorts, seed/pollination seed-bank additions,
  nutrient/litter deposits and soil disturbance in one ecological cell, then
  refreshes only the affected 3x3 derived region. `EcologicalSample` exposes
  per-layer living biomass and soil disturbance so `WildlifeWorld` samples
  actual local resources. A regional derived-rebuild bug where an
  uninitialized-array reset could zero cells outside the requested local region
  was fixed so full resets always recompute the whole grid.
- **Open World widget:** `OpenWorldTerrainWidget` exposes enable, preset,
  initial condition, time span/step/max steps, resolution, speed, growth,
  regeneration, environmental stress, population density, disturbance type/
  intensity/auto event/fire gate, decomposition, climate response/forcing,
  species mask, hierarchy radii/focus center, applied metrics, pause/resume/
  step/reset/focus controls, location/organism inspection and 12-channel CPU
  debug map. `MyApp::syncOpenWorldTerrainWidget()` publishes the active
  builder's persistent world.

## Determinism and numerical notes

- All stochastic choices use deterministic hash streams seeded by world seed,
  grid cell, species, subsystem/attempt, organism/cohort ID and step; mutable
  RNG call order is never shared. Fixed cell/state iteration order and sorted
  snapshot output make independent/concurrent runs bit-identical.
- Time is represented as `double` years with bounded effective steps (`maxSteps`
  ≤ 64, minimum ~1 day); per-step process `dt` is `float` years multiplied by
  `simulationSpeed`. Growth uses nonlinear diminishing factors
  `(1 - h/h_max)^exponent`, bounded stress and mortality probabilities, and
  clamped health/stress/pools; decomposition uses exponential decay with
  bounded soil nutrient clamp. Regional refresh recomputes only affected cells
  and their 3×3 pressure ring, matching a full rebuild in that region.
- Serialization stores persistent state/config/identity/species IDs and excludes
  derived caches, niche arrays, metrics and renderer snapshots; checkpoints are
  named session state. World/region IDs derive from seed, bounds and grid
  resolution and are validated on restore.

## Limitations

Ecological processes are deterministic bounded approximations for landscape
structure and long-term behaviour, not calibrated ecophysiology or a validated
forest simulator. Individuals are tracked for trees/shrubs in detailed cells;
ground cover and distant regions use aggregate cohorts (statistical cells use
a deterministic two-step macro cadence). Dispersal kernels are seeded
anisotropic proxies (wind/animal/gravity/water) rather than meteorological or
animal-movement models. Disturbances are instantaneous bounded mortality/stress
events, not wildfire spread or atmospheric storms. Phase 7 geological material
formation remains absent and is not fabricated.


## Phase 16 pollination service, soil carbon and invertebrate impacts

`EcologicalWorld` adds default-off `EcologicalEvolutionConfig::pollinationRequired`
gating (self=1, wind=0.85, insect=service, mixed=`(1-dep)+dep*service`),
per-species/cell `pollinationService` state (decays exponentially), per-cell
`soilOrganicCarbonKg`, and public APIs `applyInvertebrateImpact()`,
`pollinationRequired()`/`setPollinationRequired()`, `speciesBiomassAt()`,
`pollinationServiceAt()`, `applyPollinationService()` and
`soilOrganicCarbonAt()`. `EcologicalSample` adds `soilOrganicCarbonKg` and
`pollinationService`. `EcologicalInvertebrateImpact` carries bounded
leaf/flower/fruit/root herbivory, litter/deadwood decomposition, mineralized
nutrient, organic carbon deposit, soil disturbance, mycorrhizal nutrient boost
and plant health boost. Impacts clamp against actual local biomass/seed bank/
pools and refresh only the affected 3x3 derived region. Default
`pollinationRequired=false` preserves Phase 10/14/15 autonomous reproduction;
`InsectEcologyWorld::initialize()` enables gating when configured. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.
