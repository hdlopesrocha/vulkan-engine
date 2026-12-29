# `src/world/insects/`

Vulkan-free, deterministic CPU persistent insect, pollinator, decomposer,
soil-organism and mycorrhizal-network ecology layer (Phase 16). It owns
data-driven invertebrate profiles, flowering/pollination service coupled to the
existing `EcologicalWorld`, persistent individual insects, social colonies,
spatial aggregate populations, aggregated soil organism/fungal fields, a local
compatible-host mycorrhizal network graph, bounded herbivory/decomposition/
mineralization/organic-carbon feedback, explicit predator-prey and wildlife
food-web transfer, climate/season/disturbance response, hierarchical
detailed/aggregate region persistence, versioned serialization/checkpoints/
replay, cached metrics, immutable render snapshots and 14-channel CPU debug
maps. Simulation state is independent of rendering, unloaded regions and GPU
lifetime; no renderer owns authoritative insect/soil state.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/insect-ecology-pollination-soil-networks.md`](../../../docs/specs/insect-ecology-pollination-soil-networks.md)  
**Dated evidence:** [`docs/reports/insect_ecology_pollination_soil_networks.tex`](../../../docs/reports/insect_ecology_pollination_soil_networks.tex)

Default configuration is disabled so existing Open World/World Genesis
behaviour remains unchanged. No GPU resources, passes, bindings, textures or
per-insect GPU allocations are created by this module.

## Files

| File | Role |
|---|---|
| `InvertebrateCategory.hpp` | 12 ecological categories: pollinating insect, bee/bumblebee, butterfly/moth, beetle, ant, fly, herbivorous insect, predatory insect, decomposer insect, earthworm, soil microorganism, fungi/mycorrhiza; names/count. |
| `InvertebrateRepresentation.hpp` | Representation enum (`Individual`, `Colony`, `SpatialPopulation`, `SoilField`, `FungalNetwork`) and names. |
| `InvertebrateActivityPattern.hpp` | Activity pattern enum (`Diurnal`, `Nocturnal`, `Crepuscular`, `Cathemeral`) and names. |
| `InvertebrateBehavior.hpp` | Deterministic behaviour states (`Resting`, `Foraging`, `ReturningToNest`, `MovingBetweenPatches`, `Feeding`, `HuntingPrey`, `Scavenging`, `SeekingShelter`, `Swarming`, `ColonyForaging`) and names. |
| `InvertebrateSpeciesProfile.hpp/.cpp` | Data-driven immutable species traits: host/prey/wildlife-consumer ids, body/wing/visual/colour styles, activity/climate/moisture/drought/frost/snow tolerances, movement/forage/home ranges, pollination/herbivory/predation/decomposition/soil/mycorrhizal rates, population/life history, colony traits and fungal network traits; `sanitize()` repairs ranges, enums and ids. |
| `InvertebrateSpeciesCatalog.hpp/.cpp` | Representative extensible catalogue of 18 sanitized profiles covering bees/bumblebees, butterflies/moths, hoverflies, flower beetles, ants, aphids, grasshoppers, ladybirds, ground beetles, dung beetles, woodlice, carrion flies, earthworms, soil bacteria, saprotrophic fungi and mycorrhizal fungi; lookup by id. |
| `InsectEcologyConfig.hpp/.cpp` | Default-disabled scene-local config (`terrainConfiguration.insectEcology`): seed, resolution/region size, time step/warm-up/runtime scale/speed, process scales/toggles, population/network caps, flower/soil/network update intervals, hierarchy radii/focus, render quality/LOD/body cap, climate forcing, species mask and per-species scales; JSON codec and sanitize. |
| `InsectIndividual.hpp` | Persistent individual insect state: stable id/species/region/colony, position/elevation/normal/heading/velocity/altitude, age/health/energy/hydration/stress/timers, behaviour, home/target, carried pollen/last flower/visits/pollination/feeding pressure. |
| `InsectColony.hpp` | Persistent social bee/ant colony: stable id/species/region, nest/center/elevation, workers/reproductives/brood/nectar/pollen/food reserves/capacity, health/stress/age, foraging/territory radius, activity/alarm, cumulative collection/pollination/worker losses, swarm timer, behaviour/representation/dormant/active. |
| `InsectPopulation.hpp` | Spatial aggregate population state for small organisms or aggregated distant/unloaded individuals: stable id/species/region/cell/center/elevation, count/total biomass, mean age/health/energy/stress, feeding/pollination accumulators, reproduction accumulator, representation. |
| `SoilBiotaCell.hpp` | Aggregated per-cell soil/fungal state: environment, microbial/saprotrophic/mycorrhizal/earthworm biomass, activities, decomposition rate, mineralized nutrient, organic carbon, disturbance and last update year. |
| `MycorrhizalNetworkNode.hpp` | Spatial mycorrhizal network node associated with a compatible host-plant cell: stable id/cell/position/elevation/host species, colonization, fungal biomass, activity, compatibility, moisture, age, active. |
| `MycorrhizalNetworkEdge.hpp` | Local undirected spatial network connectivity edge: node ids, strength, age, active. |
| `InsectEnvironmentSample.hpp` | Cached environmental sample: elevation/normal/slope, temperature/moisture/precipitation/wind/snow/flood/water/wetland, season/day phase, flowering potential, habitat suitability and ecology/climate availability. |
| `InsectSample.hpp` | O(1) world-space aggregate sample: environment, flower/nectar/pollen availability, insect/colony/population counts/biomass, pollinator activity/visitation/pollination, herbivory, soil/fungal/earthworm/mycorrhizal biomass/activity/decomposition/carbon/turnover, connectivity/richness/reproductive success and representation. |
| `InsectInspection.hpp` | Nearest/individual/colony/location inspection readout: identity/species/region/position/elevation, age/health/energy/hydration/stress/behaviour, colony workers/brood/food, count/biomass, visits/pollination/feeding, soil/fungal/network and environment/role flags. |
| `InsectMetrics.hpp` | Cached ecosystem metrics: counts/biomass by guild/species, colony density/health/food, pollinator activity/visitation/pollination/plant reproductive success, flower availability, herbivory, soil/fungal/earthworm/mycorrhizal biomass/activity/decomposition/mineralization/organic carbon/turnover, network nodes/edges/connectivity, richness/diversity, food-web links/connectivity, wildlife/predation transfer, births/deaths/swarms and region representations. |
| `InsectRenderItem.hpp` | Compact renderer-facing individual/colony entrance/swarm/aggregate marker: stable id/species, position/previous/elevation/altitude/normal/heading/speed/wing phase, behaviour/kind/scale, body/wing dimensions and aggregate count. |
| `InsectRenderSnapshot.hpp/.cpp` | Immutable renderer snapshot: revision/seed/time/bounds/region grid, LOD/render-quality/body-cap controls, compact items and enabled species, memory accounting. |
| `InsectDebugChannel.hpp` | 14 CPU diagnostic channels: pollinator activity, flower visitation, pollination success, flower availability, insect population, colony density, soil organism activity, decomposition rate, fungal biomass, organic matter turnover, mycorrhizal connectivity, herbivory pressure, food-web activity and plant reproductive success. |
| `InsectDebugMap.hpp/.cpp` | CPU PPM/preview renderer over real `InsectEcologyWorld::sample` state for all 14 channels (heat maps plus colony/individual markers where useful). |
| `InsectDisturbanceRecord.hpp` | Compact persistent disturbance history record (type, time, center/radius, intensity, affected count, mortality biomass). |
| `InsectProgress.hpp` | Cooperative progress/cancellation/pause snapshot for accelerated simulation. |
| `InsectCheckpoint.hpp` | Named bounded checkpoint record with versioned serialized state, time and step. |
| `InsectEcologyWorld.hpp/.cpp` | Persistent deterministic simulation owner: initialization from existing environment/ecology/profiles, cached environment/flower/plant queries, deterministic individual foraging/feeding/predation/decomposer/shelter movement, social colony foraging/brood/recruitment/mortality/swarming, spatial population logistic growth/feeding/pollination/decomposition/predation, periodic soil decomposition/mineralization/organic carbon/soil disturbance, periodic mycorrhizal graph colonization/growth/decay/connectivity/exchange proxies, pollination service delivery into `EcologicalWorld`, herbivory/decomposition/mycorrhizal impacts via `EcologicalWorld::applyInvertebrateImpact`, hierarchical detailed/aggregate conversions preserving count/biomass, climate/disturbance response, cached metrics, samples/inspection, snapshots, versioned serialization/deserialization, checkpoints/reset/replay/pause/resume/cancel/progress, `WildlifeInsectFoodProvider` implementation and memory accounting. |

## Integration points

- **Existing ecology and vegetation:** extends `EcosystemSpeciesProfile` with
  flowering/pollination traits (strategy self/wind/insect/mixed, flowering
  season, nectar/pollen/attractiveness/size/fruit/dependence/colour), all 12
  default ecosystem profiles carry differentiated traits. `EcologicalWorld`
  gains `pollinationRequired` gating (default false), per-species/cell
  `pollinationService`, `soilOrganicCarbonKg`, `applyPollinationService()`,
  `pollinationServiceAt()`, `speciesBiomassAt()`, `soilOrganicCarbonAt()` and
  `applyInvertebrateImpact()` (bounded leaf/flower/fruit/root herbivory,
  litter/deadwood decomposition, mineralization, organic carbon, disturbance,
  mycorrhizal nutrient/health boost). `InsectEcologyWorld::initialize()` enables
  pollination gating when configured; self-pollinated and wind-pollinated
  strategies stay distinct from insect-pollinated and mixed strategies.
- **Existing environment/climate/hydrology:** samples `EnvironmentalField`
  (+ attached `ClimateField`/`HydrologyField`) with seasonal/day query mapping;
  no duplicate terrain/climate generator.
- **Wildlife food web:** implements `WildlifeInsectFoodProvider`
  (`availableInsectBiomassKg`, `consumeInsectBiomassKg`) over explicit
  `consumedByWildlifeSpeciesIds` relationships for individuals, colonies,
  populations and bounded soil/decomposer resources. `WildlifeWorld` optionally
  consumes actual biomass when `setInsectFoodProvider()` is set; null preserves
  exact Phase 15 behavior. Insects also consume prey populations/individuals and
  support pollination/plant reproduction.
- **Open World/World Genesis:** `OpenWorldTerrainSettings::insectEcology` is
  serialized under `terrainConfiguration.insectEcology` and forwarded to
  `WorldGenerationConfig`. World Genesis Stage G creates insects after the
  optional ecological world and before wildlife, derives independent stage seed
  stream 3, wires the food provider, stores
  `WorldGenerationData::insectEcologyWorld`/`insectRenderSnapshot`, and
  participates in stage config hash/invalidation/cache/reuse/cancellation/
  memory reporting. Legacy Open World runs the same order. `SceneContentBuilder`/
  `SceneDocumentScene` forward world and snapshot to `MyApp`/widget.
- **Renderer:** `src/render/passes/insects/InsectRenderer` batches near/mid/far
  procedural insect primitives, colony entrance markers and swarm/aggregate
  markers into the shared `DynamicSdfBodyGpu` override, with frustum culling,
  distance/quality LOD, stable-id pose caching and shared body cap. `MyApp`
  combines wildlife and insect records under the single 2048-body cap.
- **Open World widget:** `OpenWorldTerrainWidget` exposes enable/warm-up/runtime
  controls, pollinator/insect/colony/soil/decomposition/herbivory/fungal/
  mycorrhizal scales and toggles, caps/intervals, render quality/LOD/body cap,
  climate response/forcing, hierarchy radii/focus, species mask/scales, applied
  metrics, reset/pause/resume/step/advance 1/5 years/focus controls, location
  and nearest-entity inspection and all 14 debug map channels. `MyApp` steps
  the active world with a bounded accumulator and republishes immutable
  snapshots on revision changes.

## Determinism and numerical notes

- All stochastic choices use deterministic splitmix/hash streams seeded by
  world seed, cell/region, species, subsystem, attempt, entity id and step;
  mutable global RNG state is never shared. Stable iteration order and
  deterministic target tie-breaking make serial/concurrent worlds bit-identical.
- Simulation time is `double` years; per-step `dt` is `float` years. Local
  locomotion uses a documented coarse-step compression
  (`kInsectMotionSecondsPerYear = 120`) so monthly ecological steps advance
  meaningful distances inside forage/home ranges without teleporting. Flower,
  soil and mycorrhizal updates are configurable-interval periodic processes;
  soil/microorganism/fungus/earthworm state is always spatially aggregated (no
  individual microorganism simulation). Worlds above 1024 soil cells update a
  rotating bounded chunk per soil interval with per-cell elapsed time so one
  step stays bounded while aggregate decomposition demand is preserved.
- Pollination uses flower resource availability by cell/species, pollinator
  preferences/activity, flower constancy and same-species pollen carry before
  service is queued into `EcologicalWorld`; service decays in the ecological
  world and gates seed production for insect-pollinated/mixed strategies.
- Mycorrhizal nodes represent compatible host cells, with local spatial edges
  limited by radius/caps; nutrient/water exchange is a bounded plant
  health/nutrient proxy only. No plant-to-plant signalling or speculative
  communication is simulated; the network graph is an established colonization/
  connectivity model and diagnostic visualization.
- Serialization stores version, world id, config, all persistent
  individuals/colonies/populations/soil cells/soil species biomass/network
  nodes+edges/flower resources/disturbances/region representation+loaded flags,
  timers, counters and climate forcing; derived caches, metrics and render
  snapshots are excluded and rebuilt. Checkpoints/replay restore internal state;
  coupled ecology snapshot is stored at initialization so reset/replay is
  deterministic when the same ecology is coupled.

## Limitations

- Biological rates, climate responses, pollination efficiency, decomposition
  and mycorrhizal exchange are explicit deterministic approximations, not
  calibrated ecophysiology or a full biochemical simulator. The default
  catalogue has 18 representative European/temperate profiles, extensible by
  data.
- Flowering/activity season windows use the continuous-year seasonal model;
  insects are not continuously active year-round and dormant/winter states are
  simplified rather than lifecycle-stage resolved for every species.
- Small insects (aphids, woodlice, soil organisms) use aggregated per-cell
  populations/fields; distant individual-representation species convert to
  spatial populations with count/biomass preservation, not individual identity.
- Herbivory/decomposition/mycorrhizal impacts are bounded per ecological cell;
  vegetation placement is not re-run by insects directly. Soil/fungal processes
  are not a full microbial/biogeochemical model; mycorrhizal networks are local
  spatial graphs with bounded exchange proxies and no signalling claims.
- Phase 7 geological material formation remains absent and is not fabricated.
