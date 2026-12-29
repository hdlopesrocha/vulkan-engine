# Insect Ecology, Pollination, Soil Organisms and Mycorrhizal Networks

Phase 16 specification for the persistent, deterministic, rendering-independent
ecological subsystem in `src/world/insects/` and its shared dynamic-SDF
renderer in `src/render/passes/insects/`.

## 1. Scope and architecture

The subsystem models the small-organism and soil/fungal layer that complements
the existing Phase 14 vegetation ecology and Phase 15 wildlife simulation:

- Data-driven invertebrate/soil/fungal species profiles (12 categories, 18
  representative catalogue profiles): pollinating insects, bees/bumblebees,
  butterflies/moths, beetles, ants, flies/other pollinators, herbivorous
  insects, predatory insects, decomposer insects, earthworms, soil
  microorganisms, saprophytic fungi and mycorrhizal fungi.
- Four representation strategies selected per profile: **individual** for
  visible/behaviourally important insects; **colony** for social bees/ants;
  **spatial population** for small organisms (aphids, woodlice) or distant
  aggregate individuals; **soil field** for earthworms/microorganisms/
  saprotrophic fungi (aggregated biomass/activity, no microorganism-level
  simulation); **fungal network** for mycorrhizal fungi (spatial graph nodes/
  edges over compatible host-plant cells).
- Flowering/pollination integration with the existing `EcologicalWorld`:
  flowering seasons, species flower traits, nectar/pollen/flower resources,
  pollinator preferences/activity, flower visitation, same-species pollen
  carry, compatibility, pollination service, seed/fruit production gating and
  seasonal variation. Self-pollinated and wind-pollinated strategies remain
  distinct from insect-pollinated and mixed strategies.
- Bounded herbivory (leaf/flower/fruit/seed/root), decomposition of litter and
  deadwood, microbial/fungal/earthworm activity, mineralization, organic carbon
  accumulation and soil disturbance.
- Local mycorrhizal network graph with compatible host cells, colonization,
  moisture-dependent activity, growth/decay, connectivity and bounded
  nutrient/health exchange proxies. No plant-to-plant signalling or speculative
  communication is simulated; the graph represents established colonization/
  connectivity processes and a diagnostic visualization.
- Explicit predator-prey interactions (predatory insects consume herbivorous/
  decomposer prey) and wildlife food-web transfer through
  `WildlifeInsectFoodProvider`: birds/amphibians/small mammals/scavengers
  consume bounded actual insect/soil-organism biomass, and insects support
  pollination/plant reproduction.
- Climate/season response: temperature, humidity/moisture, precipitation, wind,
  flowering seasons, drought/frost/snow, day phase and activity season windows;
  insects are not continuously active year-round.
- Persistence/hierarchy: stable IDs, region ownership, checkpoints,
  deterministic stepping, serialization/restoration, spatial aggregation,
  region streaming and detailed↔aggregate transitions preserving population and
  biomass.
- Rendering: species-specific scale/appearance, flight paths, flower visitation
  (state/snapshot), ground movement, colony entrances, swarms where appropriate,
  distance/quality LOD, GPU instancing via the existing shared dynamic-SDF body
  stream, batched updates and bounded body budget for AMD Radeon 680M.
- Open World tools: controls and 14 spatial visualization channels for
  pollinator activity, flower visitation, pollination success, flower
  availability, insect population, colony density, soil organism activity,
  decomposition rate, fungal biomass, organic matter turnover, mycorrhizal
  connectivity, herbivory pressure, food-web activity and plant reproductive
  success, plus location/entity inspection.

The simulation is CPU-only and Vulkan-free; it owns no GPU resources, passes,
bindings or per-insect buffers. The renderer consumes an immutable snapshot.

## 2. Data model and representation hierarchy

`InvertebrateSpeciesProfile` is the data-driven species definition: category,
representation, activity pattern, host/prey/wildlife-consumer id lists, body/
wing/visual styles, climate/moisture/drought/frost/snow tolerances, movement
and forage/home ranges, pollination/herbivory/predation/decomposition/soil/
mycorrhizal rates, life-history and density parameters, colony traits and
network traits. `sanitize()` clamps finite ranges, repairs enums and deduplicates
ids. The catalogue can be replaced by any caller-supplied profile vector.

`InsectEcologyWorld` keeps:

- Persistent `InsectIndividual` state (visible/behaviourally important insects)
  with stable id, species/region/colony, position/elevation/normal/heading/
  velocity/altitude, age/health/energy/hydration/stress/timers, behaviour,
  home/target, carried pollen, last flower, visits, pollination and feeding
  pressure.
- Persistent `InsectColony` state (social bees/ants) with workers,
  reproductives, brood, nectar/pollen/food reserves/capacity, health/stress/age,
  nest position/elevation, foraging/territory radius, activity/alarm, cumulative
  collection/pollination/worker-loss and swarm timer.
- Persistent `InsectPopulation` aggregates (small organisms and distant
  individuals) with cell ownership, count/total biomass, mean age/health/energy/
  stress, feeding/pollination accumulators and reproduction accumulator.
- Aggregated `SoilBiotaCell` per grid cell and per-species soil biomass for
  soil fields; `MycorrhizalNetworkNode`/`MycorrhizalNetworkEdge` for the local
  spatial graph.
- Per-cell/per-flowering-species flower resource and cached environment,
  plant biomass, flower potential, pollination service/success, herbivory,
  soil activity, decomposition, organic carbon, fungal biomass, network
  connectivity, food-web and plant reproductive-success fields.
- Region representation/loaded flags and derived metrics/render snapshots.

Hierarchy: regions (configurable `regionSizeMeters`) are represented as
detailed (`Individual`) or aggregate (`SpatialPopulation`). Individual-
representation species convert to spatial populations when a region is
unloaded or outside `detailedRadiusMeters` around the detail focus, and back
when detailed; conversions preserve total count and biomass exactly (new
individuals receive deterministic positions/ids, and partial conversions leave
remaining population counts in aggregate form). Colony, soil-field and fungal-
network models remain their own bounded aggregate/graph representations in all
regions. Region IDs are stable (`worldId:col:row`) and validated on restore.

## 3. Models and algorithms

### 3.1 Environment, season and activity

Each cell samples the existing `EnvironmentalField` (+ attached `ClimateField`/
`HydrologyField`) for elevation/normal/slope, moisture, temperature,
precipitation, wind, snow, water/wetland/flood context, and optional coupled
`EcologicalWorld` sample/plant data. The continuous year maps to the seasonal
flowering/activity model and is converted to the climate field's four-season
coordinate (spring/summer/autumn/winter). `activityFactor(profile, env)` combines
bounded temperature range response, moisture/drought range, wind, precipitation,
snow, activity-season window and diurnal/nocturnal/crepuscular/cathemeral day
response, scaled by the configured climate response. `habitatSuitability()`
combines climate, moisture, wind, slope, snow, water and season; initial
colonization uses broad climate/habitat suitability so overwintering colonies/
populations/soil organisms exist even at winter start and then respond
seasonally during simulation.

### 3.2 Flower resources and pollination

`EcosystemSpeciesProfile` carries `EcosystemPollinationStrategy` (self, wind,
insect, mixed), flowering season start/end, nectar/pollen production,
attractiveness, size, fruit production, pollination dependence and colour.
`EcologicalWorld` gains per-species/cell `pollinationService` (decays
exponentially), `soilOrganicCarbonKg`, `applyPollinationService()`,
`pollinationServiceAt()`, `speciesBiomassAt()`, `soilOrganicCarbonAt()` and a
`pollinationRequired` config flag (default false for Phase 10/14/15 parity).
When enabled, seed production is gated by strategy: self = 1, wind = 0.85,
insect = service, mixed = `(1-dep) + dep*service`.

`InsectEcologyWorld::initialize()` enables gating when
`pollinationGating` is true. Flower resource per cell/species is updated at
`flowerUpdateIntervalYears` from seasonal flowering window, plant biomass,
attractiveness and climate/habitat factors, and is consumed by visitation/
herbivory. Pollinators select the best local flowering cell within forage range
by resource × attractiveness × seasonal potential × proximity. On arrival they
consume nectar/resource, gain energy, increment visitation, and if they carry
pollen from the same plant species deposit bounded pollination service
(weighted by pollination efficiency/flower constancy) into the coupled ecology.
Changing plant species does not cross-pollinate; the pollinator carries the new
species' pollen. Colonies and aggregated pollinator populations deposit
bounded service proportionally to foraging activity and worker/individual count.

### 3.3 Individuals, colonies and populations

**Individuals** (`updateIndividuals`): deterministic hash-based mortality/aging,
metabolism, stress/hydration, shelter response under adverse weather/season/
night, and behaviour state machines:
- Pollinators: forage flower patches, visit/deposit pollen, return to home/
  nest after several visits or when carrying pollen, then resume foraging;
  butterflies move between patches; flight/ground movement uses profile speed
  and coarse-step motion compression (`kInsectMotionSecondsPerYear = 120`).
- Herbivores: choose host-plant cells, move, feed with bounded leaf/flower/
  fruit/root demand queued per ecological cell; stay/feed for a timer before
  moving.
- Predators: locate nearest prey individual/population within forage range,
  pursue and consume bounded prey biomass (health damage then death, or a
  bounded fraction of an aggregate population).
- Decomposers: choose litter/deadwood/organic/soil-activity-rich cells and
  feed decomposition/mineralization/organic-carbon demand.
- Others wander within home range/rest.

**Colonies** (`updateColonies`): social bees/ants aggregate workers, brood,
reserves, health/stress and territory. Foraging searches flowers/prey/
decomposer resources within colony radius; bees collect food and deposit
pollination; ants prey on nearby aggregate prey and scavenge decomposer
resources; food reserves support brood growth, worker recruitment and colony
health; mortality/stress respond to weather/food shortage; overwintering
dormancy reduces activity and slowly consumes reserves; colonies swarm/fission
when workers exceed `colonyMaxWorkers * colonySwarmThreshold` with sufficient
food and colony capacity, creating a daughter colony with split workers/brood/
reserves.

**Spatial populations** (`updatePopulations`): logistic growth bounded by a
carrying capacity derived from profile density, cell area, host/litter factor
and habitat, with deterministic births/deaths, bounded energy/health/stress,
feeding/pollination/decomposition/predation effects, and count/biomass
preservation. They represent aphids/woodlice and aggregated distant
individual-representation species.

### 3.4 Soil, decomposition, mineralization and organic carbon

Soil fields update periodically (`soilUpdateIntervalYears`): per-cell biomass
for soil microorganisms, saprotrophic fungi and earthworms follows bounded
logistic growth/mortality toward a climate/habitat/organic-matter carrying
capacity. Activity drives decomposition demand proportional to biomass,
profile decomposition rate/efficiency and activity; litter/deadwood removal,
mineralized nutrient, organic carbon deposit and soil disturbance are queued
per cell and applied through `EcologicalWorld::applyInvertebrateImpact()` so
actual removal is clamped against real local pools. Derived caches expose
microbial/fungal/earthworm/mycorrhizal biomass, soil activity, decomposition
rate, organic carbon and turnover; no full biochemical simulator is attempted.
Worlds with more than 1024 soil cells process a rotating bounded chunk per
interval using per-cell elapsed time, keeping a single step bounded while
preserving aggregate decomposition demand.

### 3.5 Mycorrhizal network

One node per compatible host-plant cell (up to `maxNetworkNodes`), linked by
local undirected edges within `networkEdgeRadiusMeters` (up to
`maxNetworkEdges`, at most three nearest local neighbours per node per update).
Nodes track host species, colonization, fungal biomass, activity,
compatibility, moisture and age. Updates at `networkUpdateIntervalYears` grow
colonization/biomass with host biomass, moisture/activity and compatibility,
decay under stress/drought/frost/disturbance, and connect/strengthen nearby
active nodes. Established nutrient/health exchange is approximated by bounded
`mycorrhizalNutrientBoost`/`plantHealthBoost` impacts to the host cell.
Connectivity is the fraction of active nodes with at least one edge/active
strength, aggregated per cell for samples/metrics/debug maps. No plant
signalling is simulated.

### 3.6 Herbivory and plant feedback

Herbivore feeding, predation and decomposition queue bounded
`EcologicalInvertebrateImpact` records per cell and flush once per step:
leaf/flower/fruit/root demands remove actual local living biomass/seed bank,
stress plants, return litter; litter/deadwood decomposition adds mineralized
nutrient and soil organic carbon; mycorrhiza adds bounded nutrient/health
benefit; soil disturbance updates cell history. The existing ecology refreshes
only the affected 3×3 derived region per impact.

### 3.7 Food-web integration

Predatory insects consume herbivorous/decomposer prey individuals/populations
and ant colonies scavenge/prey within territory. `InsectEcologyWorld`
implements `WildlifeInsectFoodProvider`:
- `availableInsectBiomassKg(x,z,wildlifeId)` reports local edible individuals/
  populations/colony foragers (10% worker fraction) and bounded 5% soil
  decomposer biomass based on explicit `consumedByWildlifeSpeciesIds`.
- `consumeInsectBiomassKg(x,z,wildlifeId,demand)` removes bounded actual
  individuals/population counts/workers/soil biomass and records
  `wildlifeConsumedTotal`/`foodWebTransfers`.
`WildlifeWorld::setInsectFoodProvider()` optionally uses the provider in its
feeding loop for species with insect/scavenge diet; when null, Phase 15
behaviour is exact. The provider is wired automatically in World Genesis
Stage G and legacy Open World when both systems are enabled.

### 3.8 Disturbance and climate forcing

`applyDisturbance(event)` handles drought (climate drought stress, hydration/
health/soil/network stress), lethal windthrow/fire/mortality (deterministic
probability by seed/id/falloff, biomass removal) and generic stress/shelter,
applies to individuals/colonies/populations/soil/network, records bounded
history and refreshes derived caches. `setClimateForcing()` applies offsets to
temperature/precipitation/moisture/drought, refreshes cell caches immediately
and affects activity/habitat/soil/network response.

## 4. Persistence, determinism and hierarchy

- **Determinism:** all stochastic choices use splitmix/hash streams seeded by
  world seed, cell/region, species, subsystem, attempt, entity id and step;
  there is no mutable global RNG. Stable iteration order and deterministic
  target tie-breaking make independent worlds with the same inputs bit-identical
  (verified by serialized-state equality in tests).
- **Serialization:** version 1 JSON stores world id, config, time/step/revision,
  timers, climate forcing, totals/counters, individuals, colonies, populations,
  soil cells/species biomass, network nodes/edges, flower resources,
  disturbances and region representation/loaded flags. Derived caches, metrics
  and snapshots are excluded and rebuilt. World id derives from seed, bounds,
  region size and resolution and is validated on restore. IDs are advanced past
  restored maxima.
- **Checkpoints/reset/replay:** named bounded checkpoints store serialized state
  and restore step/time/revision/populations; reset/replay restore internal
  state and the coupled ecology snapshot captured at initialization so
  deterministic replay is preserved when the same ecology is coupled.
- **Hierarchy:** detailed↔aggregate conversions preserve total insect count and
  biomass; region loaded/unloaded and detail focus transitions follow
  `hierarchicalSimulation`, `detailedRadiusMeters`, `cohortRadiusMeters` and
  detail center. Soil/network/colony/population aggregates are spatially owned
  and survive streaming/restoration.

## 5. Integration

- `OpenWorldTerrainSettings::insectEcology` (`terrainConfiguration.insectEcology`
  JSON codec) forwards to `WorldGenerationConfig::insectEcology`; Stage G
  creates insects after ecology and before wildlife, uses independent stage seed
  stream 3, wires the wildlife food provider, publishes
  `WorldGenerationData::insectEcologyWorld`/`insectRenderSnapshot`, and
  participates in hash/invalidation/cache/reuse/cancel/memory reporting. Legacy
  Open World runs the same order. `SceneContentBuilder`/`SceneDocumentScene`/
  `OpenWorldTerrain` forward the world and snapshot.
- `src/render/passes/insects/InsectRenderer` converts the immutable snapshot
  into near/mid/far procedural `DynamicSdfBodyGpu` primitives (kEllipsoid/
  kCapsule) for individuals, colony entrance mounds and count-scaled swarm/
  aggregate markers, with frustum culling, distance/quality LOD, stable-id pose
  cache reuse and shared body cap. `MyApp::updateInsectEcologyRuntime()` steps
  the active world with a bounded accumulator, republishes snapshots on
  revision change, and combines wildlife + insect bodies under the existing
  2048-record shared dynamic-SDF override (no new pass/binding/GPU resource).
- `OpenWorldTerrainWidget` exposes enable/warm-up/runtime, pollinator/insect/
  colony/soil/decomposition/herbivory/fungal/mycorrhizal controls and toggles,
  caps/intervals, render quality/LOD/body cap, climate forcing, hierarchy,
  species mask/scales, applied metrics, reset/pause/resume/step/advance 1/5 yr/
  focus detail, sample/inspection readouts and all 14 CPU debug map channels.

## 6. Verification and measured evidence

- Acceptance suite `tests/insect_ecology_test.cpp` (`scripts/test_insect_ecology.sh`):
  126 checks covering config/profile/catalogue/JSON/WorldGenesis integration,
  flowering/pollination/ecology feedback, seasonal activity, colonies/foraging/
  swarming, herbivory, predator-prey, soil decomposition/mineralization/organic
  carbon, mycorrhizal network updates, drought/disturbance, climate forcing,
  wildlife provider runtime consumption, hierarchy count/biomass preservation,
  serialization/checkpoints/replay/reset, renderer snapshot/batching/LOD/cache/
  culling/cap and all 14 debug map channels. The pollinator-removal scenario
  runs two identical coupled Grassland ecologies for 7 years (1-year initial
  establishment + 7-year scenario at 1/8-year steps): with pollinators
  917 flower visits, pollination success 0.0462 vs 0.0379, seed bank 74.26 vs
  72.23 and plant reproductive success higher; without pollinators visits = 0.
- Benchmark `tests/insect_ecology_benchmark.cpp`
  (`scripts/bench_insect_ecology.sh`, `logs/insect-ecology/benchmark/`):
  AMD Ryzen 9 6900HX host, peak RSS ~43 MiB. 512 m world with population scale
  0.5×→4×: step ~1.77–2.22 ms, individuals 55→852, total population
  7,717→26,494, memory 0.54→0.85 MB, serialized 0.78→1.39 MB; renderer build
  0.02–0.04 ms with pose-cache reuse 0.009–0.017 ms. Interval 1/24→1/2 year
  at fixed 8 steps: step ~1.66–2.23 ms; coarse 1/2-year interval reduced
  individuals to 0 after 4 simulated years (activity/metabolism compression
  limitation documented). 2048 m hierarchical vs flat: init ~71.3–72.3 ms,
  step ~14.1–14.3 ms, total population 180,584, snapshot 0.081–0.082 ms,
  renderer 0.055–0.058 ms; coupled 512 m ecology case init 28.4 ms, step
  6.83 ms, memory 0.61 MB.
- Diagnostic maps `tests/insect_ecology_debug_maps.cpp`
  (`scripts/generate_insect_ecology_maps.sh`, `logs/insect-ecology/maps/`):
  14 channels at 128² over real persistent state.
- Regressions: Phase 14 persistent living worlds (149 checks) and Phase 10
  ecosystem field (312 checks) pass; Phase 15 wildlife (197 checks) passes after
  fixing a newborn `deadMask` out-of-bounds read discovered during regression
  testing. Maximum-quality runtime scenes are recorded under
  `logs/insect-ecology/runtime/` with zero validation errors and disabled
  parity comparison.

## 7. Assumptions and limitations

- Biological rates, climate responses, pollination efficiency, decomposition
  and mycorrhizal exchange are deterministic bounded approximations, not
  calibrated ecophysiology or a full biogeochemical simulator.
- The default catalogue has 18 representative profiles; profiles are
  data-driven/extensible. Flowering/activity windows use a simplified
  continuous-year seasonal model; lifecycle stages/overwintering are simplified.
- Small organisms and soil microbes/fungi/earthworms are aggregated per cell;
  distant individual species convert to spatial populations without individual
  identity. Coarse simulation intervals intentionally reduce locomotion/
  metabolism resolution and can extinguish short-lived individuals.
- Mycorrhizal networks are local spatial graphs with bounded exchange proxies;
  no plant-to-plant signalling, common-mycorrhizal-network communication claims
  or speculative visualization is implemented. The debug map visualizes
  colonization/connectivity only.
- Invertebrate impacts are bounded per ecological cell; vegetation placement is
  not re-run by insects directly. Food-web transfer is bounded local biomass
  exchange, not an energetic/physiological wildlife model.
- Renderer primitives are compact procedural approximations with intentional
  visual exaggeration for tiny insects; aggregated swarms use count-scaled
  markers, not one body per simulated organism. AMD Radeon 680M shares the
  existing 2048-body dynamic-SDF budget.
- Phase 7 geological material formation remains absent and is not fabricated.
