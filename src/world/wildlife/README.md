# `src/world/wildlife/`

Vulkan-free, deterministic CPU persistent wildlife and animal ecosystem layer
(Phase 15). It owns data-driven species profiles, individual animals in
detailed regions, aggregate cohorts in distant/unloaded regions, persistent
social groups, carcasses, migration routes, disturbance history, needs and
utility/hierarchical behaviour, terrain-aware movement, predator-prey and
social interactions, bounded ecological feedback, reproduction and population
regulation, hierarchical region persistence, versioned serialization/
checkpoints/replay, cached metrics, immutable render snapshots and 12-channel
CPU debug maps. Simulation state is completely independent of rendering,
unloaded regions and GPU lifetime; no renderer owns authoritative animal state.

**API reference:** [API.md](API.md)  
**Specification:** [`docs/specs/wildlife-ecosystem-simulation.md`](../../../docs/specs/wildlife-ecosystem-simulation.md)  
**Dated evidence:** [`docs/reports/wildlife_ecosystem_simulation.tex`](../../../docs/reports/wildlife_ecosystem_simulation.tex)

Default configuration is disabled so existing Open World/World Genesis
behaviour remains unchanged. No GPU resources, passes, bindings, textures or
per-animal GPU allocations are created by this module.

## Files

| File | Role |
|---|---|
| `WildlifeSpeciesCategory.hpp` | Ecological category enum (`Herbivore`, `Carnivore`, `Omnivore`, `Insectivore`, `Bird`, `SmallMammal`, `LargeMammal`, `ReptileAmphibian`) and names. |
| `WildlifeDietClass.hpp` | Diet class enum (`Herbivore`, `Carnivore`, `Omnivore`, `Insectivore`, `Scavenger`). |
| `WildlifeActivityPattern.hpp` | Activity pattern enum (`Diurnal`, `Nocturnal`, `Crepuscular`, `Cathemeral`). |
| `WildlifeSocialStructure.hpp` | Social structure enum (`Solitary`, `Pair`, `Herd`, `Flock`, `Pack`, `Colony`). |
| `WildlifeBehavior.hpp` | 22 deterministic behaviours: idle, walking, running, grazing, browsing, hunting, stalking, drinking, resting, sleeping, feeding offspring, searching food, seeking shelter, escaping, following group, defending territory, courtship, mating, migrating, exploring, investigating, scavenging. |
| `WildlifeActivity.hpp` | Activity enum (`Idle`, `Moving`, `Feeding`, `Resting`, `Fleeing`, `Social`, `Reproduction`, `Migration`). |
| `WildlifeDevelopmentalStage.hpp` | Developmental stage enum (`Juvenile`, `Subadult`, `Adult`, `Senior`). |
| `WildlifeSex.hpp` | Sex enum (`Unknown`, `Female`, `Male`). |
| `WildlifeRepresentation.hpp` | Hierarchical region representation enum (`Detailed`, `Cohort`, `Statistical`). |
| `WildlifeDisturbanceRecord.hpp` | Compact persistent disturbance history record (type, time, center/radius, intensity, affected count, killed biomass). |
| `WildlifeProgress.hpp` | Cooperative progress/cancellation/pause snapshot for accelerated simulation. |
| `WildlifeCheckpoint.hpp` | Named bounded checkpoint record with versioned serialized state, time and step. |
| `WildlifePaletteSlot.hpp` | Semantic wildlife palette slots (`Body=0`, `Secondary=1`, `Accent=2`) and names; resolved RGB values plus stamped slot ids are carried in the shared dynamic-SDF record. |
| `WildlifeSpeciesProfile.hpp/.cpp` | Data-driven immutable species traits: body/lifespan/growth/maturity/gestation/offspring/cooldown, diet fractions/requirements, climate/moisture/elevation/slope/cover/water tolerances, locomotion/swim/climb/flight, perception ranges/interval, social/flocking/defence, predator/prey ids and hunt traits, home range/territory/dispersal/migration, seed dispersal/pollination/rooting/nutrient traits, density, explicit visual/anatomy flags (`hasWings` wing anatomy, `hasTail`, `hasEars`, mutually exclusive `hasAntlers`/`hasHorns`, separate `canFly` flight capability) and RGB palette (`bodyColor`, `secondaryColor`, `accentColor`; profile legacy style ids remain serialized fields but are not used as human style lookups for wildlife shading); `sanitize()` repairs ranges, enums, diet normalisation, invalid ids/values, sets `hasWings` when `canFly` is asserted and clears horns when antlers are present. |
| `WildlifeSpeciesCatalog.hpp/.cpp` | Representative extensible catalogue of 13 sanitized profiles covering all ecological categories (`red_deer`, `roe_deer`, `wild_boar`, `european_hare`, `gray_wolf`, `red_fox`, `pheasant`, `mallard_duck`, `common_hawk`, `hedgehog`, `common_lizard`, `common_frog`, `bumblebee`) and lookup by id. Every profile sets all five visual flags and `canFly` explicitly; no default-catalogue species carries horns (deer carry antlers, boar tusks are not modelled as horns). |
| `WildlifeConfig.hpp/.cpp` | Default-disabled scene-local config (`terrainConfiguration.wildlife`): seed, resolution/region size, time step/initial warm-up/runtime scale/speed, density/individual/cohort/group caps, hierarchy radii/focus, movement/reproduction/predator-prey/migration toggles, perception/render quality/LOD/body cap, climate forcing, species mask and per-species population scales; JSON codec and sanitize. |
| `WildlifeAnimal.hpp` | Persistent individual state: stable id/species/region, position/elevation/ground normal/heading/velocity/speed/altitude/locomotion phase, age/mass/stage/sex, health/energy/hydration/hunger/stress/fear/reproductive maturity/cooldown/gestation/pregnancy, mother/group/route/home range, behaviour/activity/timers/targets, gut seed load, waste, pollination timer, offspring fathered and kills. |
| `WildlifeCohort.hpp` | Aggregate population state for distant/unloaded regions: stable id/species/region/center/elevation, count/dead count, total biomass, four-bin age distribution, mean age/health/energy/hydration/hunger/stress, reproduction/migration state and representation. |
| `WildlifeGroup.hpp` | Persistent social group (herd/flock/pack/colony/pair): stable id/species/region, center/velocity/home, leader id, member count, alarm level, cohesion, activity and active flag. |
| `WildlifeCarcass.hpp` | Persistent carcass from predation/starvation/dehydration/disease/injury/hazard: id/species/region/position/elevation, initial/remaining mass, age, health at death and consumed flag. |
| `WildlifeMigrationRoute.hpp` | Persistent waypoint route for seasonal/resource/climate migration with stable id, species, creation step, stress reason and seasonal flag. |
| `WildlifeEnvironmentSample.hpp` | Cached environmental/resource sample from existing `EnvironmentalField`/`ClimateField`/`HydrologyField` and optional `EcologicalWorld`: terrain, slope/normal, climate/water/wetland/flood, grass/ground/shrub/canopy cover, actual layer biomass-derived forage (grass/browse/fruit/seed/insect/aquatic), water availability, shelter and habitat suitability. |
| `WildlifeSample.hpp` | O(1) world-space inspection sample: environment, resources, counts/cohorts/groups/carcasses, richness/dominant species/representation, mean needs/health, predator pressure/prey availability. |
| `WildlifeInspection.hpp` | Detailed individual/aggregate readout: identity/species/region/position/elevation, age/stage/sex/mass, health/energy/hunger/hydration/stress/fear, behaviour/activity, group/mother/home/migration, environment and resource context. |
| `WildlifeMetrics.hpp` | Cached population/community metrics: total/individual/cohort/group/carcass counts, species counts/biomass, biomass/richness/Shannon diversity, mean needs/health, predator-prey ratio, carrying pressure, births/deaths causes/matings/migrations and region representation counts. |
| `WildlifeRenderAnimal.hpp` | Compact renderer-facing animal/aggregate record: stable id/species, position/elevation/ground normal/heading/speed/altitude/locomotion phase, behaviour/activity/stage/age/health/energy, scale, aggregate count/flag. |
| `WildlifeRenderSnapshot.hpp/.cpp` | Immutable renderer snapshot: revision/seed/time/bounds/region grid, LOD/render-quality/body-cap controls, compact animals and enabled species, memory accounting. Renderers read it and never own simulation state. Diagnostic-only `createDiagnostic()` factory builds explicit animal snapshots for the isolated wildlife anatomy baseline scene without touching `WildlifeWorld`. |
| `WildlifeSpatialGrid.hpp/.cpp` | Uniform spatial hash/grid for bounded local perception, group and avoidance neighbourhood queries. |
| `WildlifeDebugChannel.hpp` | 12 CPU diagnostic channels: animal positions, movement directions, home ranges, herd/flock boundaries, migration routes, perception ranges, food availability, habitat suitability, predator-prey relationships, population density, health/energy and water availability. |
| `WildlifeDebugMap.hpp/.cpp` | CPU PPM/preview renderer over real persistent wildlife/environment state for all 12 channels. |
| `anatomy/` | Data-driven species-specific anatomy schema (Task 03) + explicit per-species gait profiles (Task 04): normalized body-plan/head/muzzle-beak-jaw-eyes-ears-antennae-tusks-antlers/horns/limb-topology/feet-wings/tail/spines/insect descriptors, bounded `WildlifeGaitProfile` modes/limits, `WildlifeSpeciesAnatomy::sanitize()`/explicit-field `contentHash()`, immutable 13-species explicit anatomy+gait catalogue and profile-flag/override resolver; no GPU emission (see [anatomy/README.md](anatomy/README.md) and [anatomy/API.md](anatomy/API.md)). |
| `pose/` | Hierarchical CPU procedural articulation and species gait layer (Task 04/05): `WildlifePoseInput` motion extraction from the immutable snapshot, `WildlifeGaitController` smooth species mode/flight selection, bounded `WildlifeArticulatedPose` joint hierarchy/limb/foot/wing/tail transforms and `WildlifePoseSolver` (terrain-aware or planar stance/swing foot cycles, bounded multi-segment limb chains, support adaptation, body/head/neck/tail/wing/antenna/spine secondary, LOD simplification, explicit effective `cacheHash()`); no skeletal mesh/physics/GPU resource. See [pose/README.md](pose/README.md) and [pose/API.md](pose/API.md). |
| `ground/` | Task 05 Vulkan-free read-only ground-query boundary and adapters (`WildlifeGroundProvider` + HeightFunction, TerrainColumnGrid, SDF octree, analytic diagnostic patches). See [ground/README.md](ground/README.md) and [ground/API.md](ground/API.md). |
| `WildlifeWorld.hpp/.cpp` | Persistent deterministic simulation owner: initialization from existing environment/ecology and profiles, cached environment/forage/habitat queries, needs-driven deterministic utility/hierarchical decisions with hysteresis, terrain-aware movement/traversability, groups/cohesion/separation/alignment/alarm/defence, predator-prey detection/stalking/pursuit/escape/kills/carcasses/scavenging, bounded per-cell ecological impacts (grazing/browsing/fruit/seed/insect/aquatic, seed dispersal/pollination/rooting/nutrients/litter), reproduction/gestation/birth/parental care/ageing/growth/starvation/dehydration/disease/injury/age mortality, density-dependent carrying regulation, migration/routes/region-boundary transfers, hierarchical detailed/cohort/statistical conversions preserving count/biomass/age distributions, climate/disturbance response, cached metrics, samples/inspection, snapshots, versioned serialization/deserialization, checkpoints/reset/replay/pause/resume/cancel/progress and memory accounting. `renderScaleForMass(bodyMassKg, adultReferenceMassKg)` computes the independent renderer growth scale as `clamp(cbrt(bodyMass / adultReferenceMass), 1e-3, 16)` with a finite adult reference mapping to 1.0 and no biological 0.02 kg floor. |

## Integration points

- **Existing environmental/ecological fields:** reuses
  `EnvironmentalField` (+ attached `ClimateField`/`HydrologyField`/
  `SurfaceFormationField`) for terrain/climate/water context and optional
  `EcologicalWorld` for actual local biomass and resource state through
  `EcologicalSample` layer-biomass fields and `EcologicalWorld::applyAnimalImpact()`.
  Feeding demands are aggregated per ecological cell and applied once per step
  (bounded updates; no terrain SDF mutation, no per-animal SDF mutation).
- **Open World/World Genesis:** `OpenWorldTerrainSettings::wildlife` is
  serialized under `terrainConfiguration.wildlife` and forwarded to
  `WorldGenerationConfig`. World Genesis Stage G creates wildlife after the
  optional ecological world, derives an independent stage seed stream, stores
  `WorldGenerationData::wildlifeWorld` and `wildlifeRenderSnapshot`, and
  participates in stage config hash/invalidation/cache/reuse/cancellation/
  memory reporting. Legacy Open World runs the same pass after the optional
  ecological world and before placement. `SceneContentBuilder`/
  `SceneDocumentScene` forward world and snapshot to `MyApp`/widget.
- **Renderer:** `src/render/passes/wildlife/WildlifeRenderer` batches near/mid/
  far species-specific procedural animal primitives and aggregate markers into
  the existing shared `DynamicSdfBodyGpu` override
  (`OctreeRaymarchRenderer`), with species/representation grouping, frustum
  culling, distance/quality LOD, stable-id pose caching (raw-input fast path +
  effective articulated pose hash including aggregate flag/count, world/profile
  inputs, resolved anatomy+gait `contentHash()` and foot/contact/joint state),
  shared body cap and wildlife-specific RGB palette resolution
  (body/secondary/accent slots encoded in the existing 192 B record). For each
  visible non-aggregate animal the renderer builds `WildlifePoseInput` ->
  `WildlifeGaitController` -> `WildlifePoseSolver` -> `WildlifeArticulatedPose`
  and hands it to `WildlifeAnatomyBuilder` from the separate
  `src/world/wildlife/anatomy/` schema catalogue (all 13 catalogue species
  explicit; unknown/custom profile ids use the sanitized generic fallback with
  profile flags applied). Idle/rest/sleep zero-speed poses are inactive and
  execute the exact Task 03 legacy builder path byte-identically. No new pass,
  pipeline, binding or per-animal GPU allocation; profile layout/persistence is
  unchanged (anatomy/gait is a separate stable-id catalogue, not serialized
  into world state).
- **Open World widget:** `OpenWorldTerrainWidget` exposes enable/seed warm-up,
  runtime time scale/speed, population density and caps, movement/reproduction/
  predator-prey/migration toggles, perception/render quality, LOD distances,
  body cap, climate response/forcing/drought, hierarchy radii/focus, species
  mask and per-species population scales, applied metrics, focus/reset/pause/
  resume/step/advance 1/5 years, location and nearest-animal inspection
  (species/age/health/energy/hunger/hydration/behaviour/group/environment) and
  12-channel CPU debug map. `MyApp` steps the active scene's persistent world
  with a bounded accumulator and republishes an immutable snapshot when its
  state revision changes.

## Determinism and numerical notes

- All stochastic choices use deterministic splitmix/hash streams seeded by
  world seed, animal/cohort id, region, species, subsystem and step; mutable
  global RNG state is never shared. Stable vector/region iteration order makes
  serial and concurrent worlds bit-identical.
- Simulation time is `double` years; per-step `dt` is `float` years. Movement
  uses a documented coarse-step motion compression (`kMotionSecondsPerYear =
  250`) so monthly ecological steps advance animals meaningful distances inside
  home ranges/routes without teleporting; terrain/slope/water checks run every
  substep. Hunger/energy metabolism scales with profile
  `foodRequirementKgPerKgDay`; ecological biomass is a coarse per-cell living
  biomass index and intake is converted to ecological removal units by a
  calibrated `kForageScale = 0.01` while hunger/energy ratios remain
  scale-invariant and actual ecological biomass is still removed/degraded.
- Reproduction is bounded by maturity/gestation/cooldown/energy/health plus
  global species carrying capacity; births are additionally capped to preserve
  carrying room. Detailed mortality is deterministic from needs/injury/
  disease/age hashes; aggregate cohort dynamics use bounded deterministic
  birth/death/predation/carrying equations and persistent carcass records.
- Serialization stores version, stable world id, config, all persistent
  individuals/cohorts/groups/carcasses/routes/disturbances/region
  representation/loaded flags, counters and climate forcing; derived caches,
  metrics and render snapshots are excluded and rebuilt. World id derives from
  seed, bounds, region size and resolution and is validated on restore.
- Replay/checkpoint restore wildlife state deterministically; the coupled
  `EcologicalWorld` substrate is external and is not rewound by a wildlife
  checkpoint (regenerate ecology for exact coupled bit replay).

## Limitations

- Species profiles, needs rates, foraging/energy ratios, habitat suitability,
  predation probability, group defence and disease/mortality hazards are
  explicit deterministic biological approximations, not calibrated
  eco-physiology or a validated wildlife population model.
- The default catalogue contains 13 representative European temperate species;
  profiles are data-driven and extensible, but no full taxonomic database or
  pathogen/parasite genetics is included.
- Terrain navigation samples the existing height/environment field locally;
  there is no polygonal navmesh, pathfinding flow field, or true volumetric
  obstacle/cliff collision beyond slope/normal/water/traversability sampling.
  Swimming/climbing/flying are gated by species flags and still use the same
  local terrain-aware movement model.
- Feeding/seed/nutrient impacts are bounded local cell approximations; root/
  burrow soil disturbance is a bounded cell disturbance value, not terrain SDF
  deformation. Vegetation placement is not re-run by wildlife itself; changes
  flow through existing ecological state and scene regeneration.
- Cohort dynamics are aggregate deterministic approximations; conversions
  preserve count, total biomass and four-bin age distribution/mean needs but
  reconstruct individual identities/positions stochastically when expanding.
- Rendering uses procedural dynamic-SDF primitive bodies (capsule/ellipsoid
  torso, limbs, head, ears/antlers/horns/tail/wings) with near/mid/far LOD and
  no skeletal/triangle meshes, skinning, muscle/physics or fur/feather/scale
  microtextures; Task 04 adds bounded hierarchical procedural articulation and
  species gaits (Task 05 adds optional read-only terrain ground providers and
  bounded multi-segment limb contact; provider-free scenes keep Task 04 planar
  fallback; snapshot lacks elapsed transition/explicit wing phase, so those use
  documented deterministic derivations; cliffs/walls/ceilings/climbing are not
  traversable). Visual detail is intentionally simplified.
- Phase 7 geological material formation remains absent and is not fabricated.


## Phase 16 food-web provider integration and regression fix

`WildlifeInsectFoodProvider.hpp` defines the read/consume interface
(`availableInsectBiomassKg`, `consumeInsectBiomassKg`) implemented by
`InsectEcologyWorld`. `WildlifeWorld::setInsectFoodProvider(provider)` optionally
uses bounded actual insect/soil-organism biomass for species with insect or
scavenge diet; a null provider preserves exact Phase 15 behavior. World Genesis
Stage G and legacy Open World wire the provider automatically when both systems
are enabled. During Phase 16 regression testing a latent newborn `deadMask`
out-of-bounds read in `WildlifeWorld::runStepImpl()` was found and fixed
(`i >= deadMask.size() || !deadMask[i]`), making coexistence deterministic
independent of heap layout. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.


Task 05 adds the Vulkan-free read-only `ground/` provider boundary (`WildlifeGroundProvider` + adapters) consumed by `WildlifePoseSolver`/`WildlifeRenderer` through explicit injection; without a provider the Task 04 planar support-plane fallback is preserved.
