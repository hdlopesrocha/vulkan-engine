# Persistent living worlds and long-term ecological evolution (Phase 14)

**Status:** implemented 29 December 2026.  
**Code:** `src/world/ecology/`, extensions to
`src/world/ecosystem/EcosystemSpeciesProfile.*`,
`src/world/trees/TreeImpostor.*`, `src/app/controllers/VegetationSampler.*`,
`src/world/worldgen/WorldGeneration*`, `src/world/scenes/OpenWorldTerrainSettings.*`,
`src/world/scenes/components/OpenWorldTerrain.hpp`,
`src/ui/widgets/OpenWorldTerrainWidget.*` and `src/app/MyApp.cpp`.  
**Evidence:** dedicated tests/benchmark/maps/runtime logs under
`logs/persistent-living-worlds/`, summarised in
[`../reports/persistent_living_worlds.tex`](../reports/persistent_living_worlds.tex).

## 1. Audit and boundaries

Phase 14 extends the existing Phase 1--13 stack rather than adding a parallel
world or renderer:

- `EnvironmentalField`, attached `ClimateField`/`HydrologyField` and optional
  `SurfaceFormationField` supply immutable per-cell environment samples.
- `EcosystemSpeciesProfile`/`defaultEcosystemSpeciesProfiles()` supply the
  immutable 12-species trait catalogue; Phase 14 adds life-history traits with
  default-preserving sanitize.
- `EcosystemField` remains the fast Phase 10 aggregate ecological/biome layer
  and optional source of initial/placement guidance.
- `OpenWorldTerrain` legacy and World Genesis Stage G own scene construction;
  Phase 14 runs after final environment/climate/hydrology/ecosystem state and
  before tree/grass placement.
- Existing `TreeImpostor`/`BiomeForestBuilder` nine-layer family/generation
  forest assets and `VegetationSampler`/`SDF` grass placement consume an
  immutable render snapshot; no new renderer, GPU pass, binding, texture or
  per-organism GPU allocation is added.
- **Known missing prerequisite:** Phase 7 geological material formation remains
  absent (no specification/report/runtime). Phase 14 consumes the existing
  semantic geological/soil/formation classes and does not fabricate mineral
  formation.

Default `EcologicalEvolutionConfig::enabled` is `false`; disabled builds
allocate nothing and preserve prior placement/runtime behavior. A disabled
classic World Genesis scene reproduces the previous 78-instance forest
placement exactly (see runtime parity log).

## 2. Data model and ownership

### 2.1 Immutable species traits

`EcosystemSpeciesProfile` gains:

- `maxAgeYears`, `maturityAgeYears`, `heightGrowthExponent`
- `waterRequirement`, `nutrientRequirement`
- `litterFraction`, `woodFraction`, `decompositionRate`
- `baseMortalityRate`, `stressMortalityThreshold`, `resproutProbability`
- `dispersalMode` (`EcologicalDispersalMode`)
- `seasonalGrowthAmplitude`

Existing Phase 10 niche ranges, structural/visual fields, reproduction and
sensitivity traits remain. All 12 catalogue profiles carry differentiated
life-history values (e.g. temperate oak 300 years/wood 0.60/litter 0.25 vs
grassland meadow 7 years/wood 0.12/litter 0.55). `sanitize()` repairs invalid
values idempotently; `dispersalMode` is validated against `Count`.

### 2.2 Persistent mutable state

`EcologicalWorld` owns `StateData` independent of rendering:

- `organisms`: individual trees/shrubs in Detailed cells with stable ID,
  species index, position/elevation, age, height, canopy radius, biomass,
  health, growth potential, reproductive maturity, water/nutrient/temperature/
  competition/flood/total stress, mortality risk, disturbance impact, dead flag/
  age/deadwood and birth step. Carbon is derived (`0.47 * biomassKg`).
- `cohorts`: aggregated per-cell/species populations for grass/ground cover
  and Cohort/Statistical cells with count/dead count, age/height spreads, mean
  canopy/height, total/dead biomass, health/stress components, mortality,
  disturbance, dead age/deadwood and birth step.
- `seedBank` (species-major per-cell), `litterKg`, `deadwoodKg`,
  `soilNutrient`, `disturbanceHistory`, `disturbanceAge`, `representation`,
  `disturbanceRecords`, ID counters, revision, ecological time, completed/total
  steps, auto-disturbance flag and climate forcing values.
- Derived caches (`env_`, niche grid, per-cell aggregate arrays, local 3×3
  crowding/root pressure, peaks, metrics cache) are reconstructed from state +
  environment and excluded from serialization.

Stable `worldId` derives deterministically from seed, bounds, resolution and
grid dimensions; `regionId()` identifies the grid and `regionId(col,row)`/
`regionIdAt(x,z)` identify cells. Both are persisted and validated on restore.

## 3. Configuration and time

`EcologicalEvolutionConfig` is serialized under
`terrainConfiguration.ecologicalEvolution` and carried through
`WorldGenerationConfig::ecologicalEvolution`. Controls: enable, seed, ecosystem
preset, initial condition (BareGround/PioneerGrassland/Shrubland/YoungWoodland/
MatureForest/DisturbedForest), disturbance type/fire gate/auto event,
resolution `[8,256] m`, simulation span `[1 day,10000] years`, requested step
`[1 day, span]`, max steps `[1,64]`, process speed, growth, regeneration,
environmental stress, population density, disturbance intensity/year fraction,
decomposition, climate response/seasonal amplitude/nutrient recycling, static
temperature/precipitation/moisture forcing and temperature drift per century,
hierarchical simulation/radii/focus center, organism/cohort budgets and enabled
species mask.

`effectiveTimeStepYears()` enlarges the requested interval so
`effectiveStepCount() <= maxSteps`; the clock stores simulated `double` years
(`stepNumber * stepYears`) while per-step process `dt` is `float` years scaled
by `simulationSpeed`. Step/season/year/day intervals and long spans are
supported without per-frame simulation. Simulation exposes
`simulate(cancel, progress)`, `step`, `simulateToStep`, `pause`/`resume`,
`reset`, `replay`, `createCheckpoint`/`restoreCheckpoint`/`removeCheckpoint`
(bounded 12) and cooperative cancellation.

## 4. Growth, stress and spatial competition

Each step first rebuilds derived aggregates and niche grid for the current
state/season. Niche suitability multiplies bounded range responses for
temperature, precipitation, moisture, elevation, slope, solar/understory
light, wind, water proximity, soil fertility, rock exposure/hardness,
geological/soil/formation class, preset affinity, flooding, drought and snow.
For organisms and cohorts:

```
targetHealth = 1 - 0.90 * stress.total
health += (targetHealth - health) * clamp(dt * 0.35 * climateResponse)
maxHeight = matureHeight * (0.52 + 0.48 * sqrt(niche))
growthLimit = (1 - clamp(height / maxHeight)) ^ heightGrowthExponent
growth = species.growthRate * growthRate * growthSeason * niche
       * (0.35 + 0.65 * health)
       * (1 - 0.55 * competition) * (1 - 0.70 * water)
       * (1 - 0.55 * nutrient) * growthLimit * dt * 0.095 * maxHeight
```

Height is clamped to `[0.02, maxHeight]`; biomass/canopy are allometric
(`4.5 * h^2.10 * (0.55+0.45*crownDensity)` trees, `1.8 * h^1.75` for other
woody/cohort forms). Stress components are bounded:

- water: low moisture/drought × drought tolerance + extra climate drought;
- nutrient: fertility deficit vs `nutrientRequirement`;
- temperature: cold/heat outside preferred range with snow/drought tolerance;
- competition: 3×3 local canopy crowd + local root pressure + understory light
  deficit, reduced by `competitiveAbility`;
- flood: flood susceptibility/wetland vs `floodingTolerance`;
- wind: exposure above preferred max × windthrow risk;
- snow: snow cover × (1 - snowTolerance).

`totalStress` is a weighted clamped sum scaled by `environmentalStress`.
Seasonal growth/temperature/moisture use analytic season position and
`seasonalGrowthAmplitude`; no season-dependent rebake/regeneration is needed.
All neighbourhood interactions use the fixed 3×3 cell grid (no all-to-all
comparisons). Soil uptake per step reduces `soilNutrient`; nutrient recycling
from decomposition and leaf turnover replenishes it with clamps.

## 5. Reproduction, dispersal and regeneration

Reproductive organisms/cohorts (maturity smoothstep × health, above 0.18 and
health > 0.12) produce seed rain scaled by `seedProduction`,
`regenerationIntensity`, maturity/health, seasonal growth factor and process
`dt`. `disperseSeeds` writes bounded amounts into neighboring cell seed banks
using deterministic hash streams including world seed, source cell, species,
subsystem/attempt, owner ID and step; kernels are mode-specific:

- Wind: stable global wind bearing + local exposure-dependent jitter/spread.
- Animal: shorter clustered isotropic kernel.
- Gravity: downhill central-difference elevation bias with short kernel and
  uphill weight reduction.
- Water: downhill/wetness-biased kernel with target water-proximity boost and
  uphill reduction.

Every cell starts with seed rain from niche/preset/pioneer/climax affinity
(scaled by regeneration intensity; disturbed starts richer). Germination
requires seed > 0.015, niche > 0.04, germination moisture/temperature range,
and scales establishment/regeneration by light/shade, fertility/canopy/shrub/
ground habitat, pioneer/climax affinities, crowding suppression, disturbance
gap boost and `dt`. Recruits enter as individual organisms in Detailed cells
when organism cap permits, otherwise as cohorts under cohort caps; initial
conditions and disturbance events also seed bare/disturbed ground. Seeds are
consumed deterministically with hash-based stochastic rounding. Recruitment
feeds the existing placement path only through the render snapshot.

## 6. Mortality, deadwood, litter and decomposition

Age and stress drive deterministic mortality probability (hash roll per
organism/cohort, not mutable RNG order):

```
ageRisk = baseMortalityRate * dt * (0.55 + 2.6 * age/maxAge)
stressRisk = smoothstep(0.55*threshold, threshold, stress)
           * (0.20 + 1.8*stress) * dt * 0.30
mortality = clamp(ageRisk + stressRisk + max(0, stress-0.92)*dt*0.5)
```

Dead organisms/cohorts remain as persistent dead vegetation with deadwood
(`0.75 * biomass` in organism/cohort deadwood, `0.25 * biomass` in cell
deadwood pool, `0.08–0.10 * biomass` litter). Dead state ages and decays with
exponential rate from species `decompositionRate` × config
`decompositionRate`; dead individuals persist until dead age ≥ 40 years or
deadwood ≤ 0.02 kg. Dead cohorts persist while deadwood > 0.02 kg and dead
age < 40. Cell litter/deadwood pools decay exponentially; when
`recycleNutrients` is enabled decomposed mass transfers a bounded fraction to
litter/soil nutrient (clamped `[0,1]`). Living biomass also produces bounded
leaf turnover litter. Decomposition/recycling is reflected in metrics,
samples, debug maps and subsequent growth/establishment.

## 7. Disturbance and climate response

`EcologicalDisturbanceEvent` is a common interface over existing
`EcosystemDisturbanceType` (`Mortality`, `Windthrow`, `Drought`, optional
`Fire`): center/radius/intensity/seed drive deterministic spatial falloff and
species sensitivity (fire/windthrow/drought/resprout/tolerance) affecting
organism death/health/stress and cohort mortality, depositing deadwood/litter,
releasing seed bank and writing bounded `EcologicalDisturbanceRecord` history
(≤64 records) with affected counts and killed biomass. Auto-disturbance is
scheduled once by `disturbanceYearFraction`/intensity/type when enabled; Fire
is gated by explicit `fireEnabled` and remains a simple mortality/stress event
(no ignition/spread/fuel model; no storm simulation).

Climate forcing (static offset, precipitation/moisture scale, extra drought,
temperature drift per century) is stored in persistent state and reflected in
`sample`, niche/effective temperature/moisture, stress, growth, mortality,
regeneration and succession. Drought/heat/cold/excess moisture/flood/snow/wind
stress are all bounded and observable per organism/cohort/sample.

## 8. Emergent succession and metrics

Succession is derived per cell from actual living structure (biomass, ground/
shrub/tree biomass, canopy height/cover), never from biome-ID switching; initial
conditions are only starting points. The structural progress spans bare,
pioneer/grass, shrub, young woodland, developing/mature forest (0..5), and
recruitment/competition/mortality/disturbance drive changes over long spans.

`EcologicalMetrics` reports richness, abundance/species relative abundance,
Shannon diversity/evenness, biomass/carbon, canopy density, age distribution,
biomass age/layer distributions, canopy/understory biomass fractions,
deadwood/litter, regeneration density, mortality rate/ratio, habitat
diversity, structural complexity and bounded stability indicator. Metrics are
cached by state revision and query region (`computeMetrics(regionSize)` or
`computeMetricsInRegion`); unchanged queries increment cache hits without
recomputation. `EcologicalSample` provides O(1) cell inspection.

## 9. Hierarchical simulation and renderer snapshot

Representation is per cell: `Detailed` (individual trees/shrubs),
`Cohort` (aggregate cohorts) and `Statistical` (distant aggregate populations).
`setDetailFocus(center, detailedRadius, cohortRadius)` and per-cell
`convertCellRepresentation` transition deterministically:

- Detailed → Cohort/Statistical merges individuals into per-cell/species
  cohorts preserving count, total biomass, species, age/height means, health/
  stress and deadwood.
- Cohort/Statistical → Detailed expands cohorts into deterministic organism
  positions/ages/heights with exact total biomass remainder adjustment,
  respecting `maxOrganisms`; capped cells keep cohorts rather than lying.
- Statistical cells use a deterministic two-step macro cadence with aggregate
  cohorts only (ground cover/distant/unloaded regions), while detailed/cohort
  cells update each step; transitions preserve properties at the boundary.

`createRenderSnapshot()` creates an immutable compact snapshot with revision,
seed, world time, bounds/grid, bilinear tree-family density/height/health,
ground-cover density/tint/species/understory light, species mask, compact tree
list (organism instances plus deterministic representatives for cohort trees,
capped per cohort) and memory accounting. Renderer/placement consumers use the
snapshot and never mutate or own the simulation.

## 10. Renderer and Open World integration

- **Tree placement:** `TreeImpostor::findBiomeForests`/`findFamilyForest`
  accept optional `const EcologicalRenderSnapshot*`. When valid, exact
  snapshot tree instances are filtered by family/map volume/forest mask/slope/
  material/road clearance, deterministically capped by hash/ID and emitted as
  existing family/generation `Spot` assets; null keeps prior placement
  bit-compatible. `BiomeForestBuilder` forwards
  `BuildSettings::ecologicalSnapshot`.
- **Grass/SDF placement:** `VegetationSampler::buildVegetationSamples` accepts
  optional snapshot; `PendingRaymarchSamples`/`MyApp` propagate the active
  scene snapshot through the background job. Snapshot ground-cover density/
  placement multiplier/tint/species/seed feed existing bucket/SDF grass
  generation with deterministic world-space seeds; `VegetationPlacement.comp`
  and `OctreeRaymarchTable`/buckets are reused unchanged. No new GPU allocation
  per organism and no new renderer/pass/binding.
- **Open World/World Genesis:** `OpenWorldTerrainSettings` serializes
  `ecologicalEvolution`; World Genesis Stage G creates/simulates the world and
  snapshot in `WorldGenerationData` (stage seed stream 1, stage config hash,
  reuse/invalidation/cancellation/memory); legacy Open World runs the same pass
  after final fields and before forest/grass. `OpenWorldTerrain` exposes
  `ecologicalWorld()`/`ecologicalRenderSnapshot()`; `SceneContentBuilder`/
  `SceneDocumentScene` forward them; `MyApp` syncs the widget and sampling job.
- **UI:** `OpenWorldTerrainWidget` provides enable/disable, preset/initial
  condition, time/speed/steps/resolution, growth/regeneration/stress/population
  density, disturbance type/intensity/auto/fire, decomposition, climate
  response/forcing, species mask, hierarchy radii/focus center, applied metrics,
  pause/resume/step/reset/focus controls, location/organism inspection and a
  12-channel CPU debug map (species distribution, age, biomass, health/stress,
  canopy, regeneration, mortality, succession, biodiversity, deadwood/litter,
  seed bank, representation). No new GPU debug pass/texture.

## 11. Persistence, determinism and incremental regions

- `serialize()` writes `version: 1`, config, bounds, `worldId`, `regionId`,
  `speciesIds` and persistent state only; derived arrays/niche/metrics/snapshot
  are excluded. `deserialize` validates version, environment bounds, world/
  region identity and species catalogue order/IDs, and restores exact state.
- Checkpoints store named versioned serialized states; restore pauses and
  reproduces exact state; reset/replay reproduce deterministic initial/final
  states; malformed/future/mismatched-catalogue restores are rejected.
- Randomness is a pure function of seed, region/cell, species, subsystem/
  attempt, owner ID and step; fixed iteration order and sorted render tree
  output make concurrent runs bit-identical and independent of execution order.
- `rebuildRegion(minX,minZ,maxX,maxZ)` resamples only the inclusive region's
  environment cells and recomputes only affected derived cells plus the 3×3
  pressure ring, preserving persistent state outside; it matches a full rebuild
  in the region and across chunk boundaries. No per-frame full-world work runs;
  unchanged metrics are cached.
- `EcologicalRenderSnapshot` survives renderer/GPU recreation because it is a
  plain CPU immutable value independent of Vulkan resources; serialized state
  likewise has no GPU handles.

## 12. Tests, benchmark and acceptance

- `tests/persistent_living_worlds_test.cpp` +
  `scripts/test_persistent_living_worlds.sh`: 149 checks covering config/
  sanitize/bounded steps/codec/Open World codec, species life-history validity/
  sanitization, deterministic init/growth/limits, concurrent thread equality,
  stress/health/mortality, decomposition/recycling, all initial conditions,
  seed production/dispersal modes/germination gating, competition, emergent
  succession, disturbance types/recovery/fire gate, climate forcing/drift,
  spatial-scale metrics/cache/biomass distributions, all 12 debug channels,
  hierarchy detailed↔cohort/statistical transitions and macro cadence,
  serialization/world-region IDs/species mismatch rejection/derived exclusion,
  checkpoints/reset/replay/pause/cancel/progress, regional refresh equivalence
  and chunk seams, render snapshot queries, Open World settings and World
  Genesis Stage G integration/cache/invalidation/hash.
- `tests/persistent_living_worlds_benchmark.cpp` +
  `scripts/bench_persistent_living_worlds.sh`: scaling across world size,
  resolution, population density, hierarchy, initial conditions, query/
  snapshot/region/checkpoint latency, deterministic repeats and World Genesis
  Stage G Classic/Fibonacci; writes
  `logs/persistent-living-worlds/measurement/persistent_living_worlds_benchmark.json`.
- `tests/persistent_living_worlds_debug_maps.cpp` +
  `scripts/generate_persistent_living_worlds_maps.sh`: mature-forest fixture
  with windthrow disturbance writes 12 PPM/PNG maps + manifest JSON under
  `logs/persistent-living-worlds/debug-maps/`.
- Maximum-quality headless runtime evidence (1280×720, debug build,
  `VULKAN_GRAPHICS_QUALITY=maximum`) for Classic fBM, Fibonacci Curves and
  legacy Open World scenes with ecology enabled, plus disabled-parity Classic
  scene, under `logs/persistent-living-worlds/runtime/`; validation-clean.
- Regressions: ecosystem 312, hydrological landscapes 178, World Genesis 229
  checks pass; `make -j8 debug` builds with zero warnings.

## 13. Limitations and future extensions

Bounded deterministic approximations, not calibrated ecophysiology: 12
representative species profiles; local 3×3 competition; allometric proxies;
seeded anisotropic dispersal proxies; instantaneous bounded disturbances (no
wildfire/storm physics); statistical macro cadence rather than exact
sub-stepping; snapshot cohort tree representatives capped per cohort; no
explicit seed/animal agents or full soil nutrient chemistry; Phase 7 geological
material formation remains absent. Natural extensions include per-cell organism
lists for larger individual budgets, calibrated trait sets, spatially explicit
seed/animal movement, full dead-tree render variants, and optional persistent
project-level save bundles.

## Phase 15 extensions

Phase 15 adds `EcologicalAnimalImpact` and
`EcologicalWorld::applyAnimalImpact(x, z, impact)` for bounded per-cell animal
grazing/browsing removal from actual local biomass, seed/pollination seed-bank
deposits, nutrient/litter additions and soil disturbance, plus per-layer living
biomass (`grassBiomassKg`, `groundCoverBiomassKg`, `shrubBiomassKg`,
`canopyBiomassKg`) and `soilDisturbance` in `EcologicalSample`. A regional
derived-rebuild bug was fixed so an uninitialized-array reset recomputes the
whole grid rather than leaving cells outside the local edit region zeroed.
Wildlife consumes these fields through `docs/specs/wildlife-ecosystem-simulation.md`.
