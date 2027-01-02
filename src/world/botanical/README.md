# `src/world/botanical/`

Botanical species identity and layer foundation for the procedural vegetation
stack. This module is CPU-first and Vulkan-free; it reuses the existing
`tree::TreeSpeciesProfile` registry for morphology, seasonal behaviour and
variation data instead of duplicating it.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `BotanicalLayerType.hpp/.cpp` | Stable layer identifiers and string keys for roots, structural system, bark/surface, foliage, reproductive structures and secondary vegetation. |
| `BotanicalChange.hpp` | Coarse change classes used by the invalidation matrix. |
| `BotanicalInvalidation.hpp/.cpp` | Explicit dependency/invalidation matrix and typed masks; separate geometry and material invalidation. |
| `BotanicalSeed.hpp/.cpp` | Stable hierarchical seeds from species/instance identity and per-layer streams. |
| `BotanicalLayerConfig.hpp/.cpp` | Persistent layer configuration, version, material profile reference, geometry/material parameter separation and JSON codec. |
| `BotanicalSpeciesDefinition.hpp/.cpp` | Reusable data-driven species definition linked to the existing species profile, with versioned JSON serialization. |
| `BotanicalSpeciesCatalog.hpp/.cpp` | Immutable built-in definitions for *Quercus suber*, *Quercus ilex*, *Olea europaea*, *Pinus pinaster*, *Pinus pinea*, *Arbutus unedo* and *Erica arborea*. |
| `BotanicalPlant.hpp/.cpp` | Persistent individual plant configuration: stable id, species id, seed, growth stage, variation parameters and independent layer configs. |
| `BotanicalLayerRuntime.hpp` | Generated per-layer revision/dirty stamp (kept out of saved configuration). |
| `BotanicalPlantRuntime.hpp/.cpp` | Runtime invalidation API: applies layer edits, seed/stage changes and marks generated geometry/material. |
| `BotanicalPlantBridge.hpp/.cpp` | Narrow migration seam to `tree::TreeParameters` preserving existing generation when default layers are used. |

## Architecture

- **Species data reuse:** `BotanicalSpeciesDefinition::legacySpecies` links to
  `tree::TreeSpeciesId`; `profile()` returns the immutable
  `tree::TreeSpeciesProfile` containing family, habit, morphology, seasonal
  foliage/feature behaviour and variation ranges.
- **Identity and seeds:** `BotanicalPlant::create` derives a deterministic seed
  from species + instance identity when none is supplied; `BotanicalSeed`
  derives distinct per-layer streams. Editing one plant or layer never shifts
  another plant or layer stream.
- **Independent layers:** each supported layer has its own enable state, seed,
  version, parameters, material reference and dependency list. Species are not
  forced to support every layer (secondary vegetation is limited to resprouting
  shrub/cork-oak definitions in the initial catalogue).
- **Invalidation:** material-only edits (`materialProfile`, `materialIndex`,
  `materialTint`, `materialParameters`) invalidate only the changed layer's
  material revision. Geometry edits invalidate geometry and material on the
  layer and its dependents. Seasonal edits are material-only for foliage and
  reproductive layers; maturity changes invalidate the reproductive layer.
- **Serialization:** species format `vulkan-botanical-species` and plant format
  `vulkan-botanical-plant` are version 1 JSON documents with stable string
  keys, full 64-bit decimal-string seeds, future-version rejection and tolerant
  loading of minimal v1 documents. Existing `.vktree`/`.vkscene` formats are
  untouched.
- **Migration:** `BotanicalPlantBridge::toTreeParameters` produces the existing
  `TreeParameters` snapshot (byte-for-byte equal to
  `tree::treeSpecimenParameters` for default layers), so the existing
  generator, SDF tree geometry, foliage cards and impostor pipeline remain the
  active renderer while new layers become authoritative incrementally.
- **Canonical semantic mapping (Task 24):** the bridge starts from the species
  preset's deterministic `TreeParameters::materials` default binding and maps
  only exact canonical layer profiles: `bark.<slug>` -> `trunkBark`/`branchBark`,
  `root.<slug>` -> canonical `root-bark.<slug>` and `root-bark.<slug>` ->
  `rootBark`, `wood.<slug>` -> `exposedRoot`/`deadwood`/`detailWood`.
  `leaf.<slug>`, `reproductive.<slug>` and `secondary.<slug>` remain layer
  concerns, and variant names such as `bark.quercus-suber.alt`,
  `.corked-aged` or `.peeling` are never stripped/guessed; legacy material
  indices and enable flags behave exactly as before. Known-but-unavailable
  canonical identities are preserved and validated as identities, not replaced.

## Bark and wood generation (Task 13)

- `BotanicalBarkModel.hpp/.cpp` selects distinct construction models:
  cork plates, dense holm fissures, twisted olive ridges/knots, layered
  maritime-pine plates, age-dependent stone-pine mosaic plates and irregular
  strawberry-tree peeling flakes.
- `BotanicalBarkProfile.hpp/.cpp` stores species parameters and a CPU
  reference evaluator (`sample(query, uv)`) with domain warping, Voronoi-like
  plates, ridged noise, macro/micro detail, age/diameter/moisture/damage/cork
  removal response, moss/lichen overlays and albedo/roughness/AO output.
- `BotanicalWoodProfile.hpp/.cpp` evaluates longitudinal grain, growth rings,
  knots, scars, decay, exposed/cut wood and moisture/damage response.
- `BotanicalBarkCatalog.hpp/.cpp` owns the seven profiles and wood profiles;
  `BotanicalBarkMaterial.hpp/.cpp` maps them into the existing
  `ProceduralTextureSettings` and `TreeParameters`. `applyAppearanceToTreeParameters()`
  (and the source-compatible `applyToTreeParameters()` wrapper) writes only bark
  material/appearance fields and never `trunkTwist`/`trunkKnotTendency`;
  `applyMorphologyToTreeParameters()` owns explicit geometry/profile
  contributions and is invoked once during species preset construction (the
  tree `BarkProfile` overload applies twist max while the authoritative trunk
  profile keeps its knot value).
- `shaders/includes/botanical/BotanicalBark.glsl` and
  `BotanicalWood.glsl` provide the shared GLSL filters invoked from the
  existing bark/wood `Recipe.glsl` builders for material bases 27, 28, 29, 30,
  31, 33 and 32/38. Large fissures remain in the SDF field; fine micro-detail
  stays in shading/displacement, preserving the existing Lipschitz-bounded
  march.

## Leaf morphology and distribution (Task 14)

- `BotanicalLeafShape.hpp`, `BotanicalLeafMargin.hpp` and
  `BotanicalPhyllotaxis.hpp` are the shared construction enums (elliptic,
  lanceolate, ovate, cordate, lobed, serrated, needle, scale, triangular,
  palmate; margin types; alternate/opposite/whorled/fascicle/scale
  arrangements).
- `BotanicalLeafProfile.hpp/.cpp` stores one compact profile (dimensions,
  outline/margin/vein parameters, petiole, curvature, thickness, surface
  properties, upper/lower/seasonal palette, seasonal windows) and evaluates
  `halfWidthAt`, `marginOffsetAt` and `colorAt`. It maps onto the existing
  `tree::FoliageParameters` only (`applyToFoliage`/`applyToTreeParameters`),
  leaving structural/root/bark/reproductive fields untouched.
- `BotanicalLeafCatalog.hpp/.cpp` defines 15 representative species profiles
  (the seven Task 12 species plus chestnut, birch, willow, beech, sycamore,
  linden, poplar, cypress and Madeira juniper), grounded in the existing tree
  species registry data for colours/seasonality.
- `BotanicalLeafPlacement.hpp` and `BotanicalLeafDistribution.hpp/.cpp`
  generate deterministic leaf placements on existing `FoliageCluster` frames:
  phyllotaxis-aware spiral/opposite/whorl/fascicle arrangement, petiole angle,
  droop, cluster frame orientation, stable leaf ids and deterministic
  LOD/cap subsets.
- `shaders/includes/botanical/BotanicalLeaf.glsl` provides the shared
  procedural leaf outline/margin/vein/surface SDF and colour helpers, included
  by `SdfVegetation.glsl`. `SdfVegetationSceneBuilder` encodes the species leaf
  shape in `LEAF_CLUSTER` `params1.w` (`100*shapeCode + crownShape`) for tree
  layers; legacy callers with shape 0 keep the ellipsoid fallback.

## Branch architecture and growth (Task 15)

- `BotanicalBranchModel.hpp/.cpp` selects distinct species structural rules
  (cork-oak broad irregular, holm-oak dense compact, olive twisted, stone-pine
  umbrella, maritime-pine whorled apical, silver-birch drooping fine,
  white-willow weeping, sweet-chestnut strong broad).
- `BotanicalBranchLevel.hpp` (trunk/primary/secondary/tertiary/fine),
  `BotanicalBranchLevelParameters.hpp`, `BotanicalBranchProfile.hpp/.cpp`
  (species parameters, biological rule flags, life-stage scaling, JSON and
  `applyToTreeParameters` mapping into existing branching/crown/trunk/growth
  blocks only) and `BotanicalBranchCatalog.hpp/.cpp` (eight species).
- `BotanicalBranchNode.hpp` compact hierarchy record; `BotanicalBranchEnvironment.hpp`
  bounded light/wind/competition/slope/space/water/damage/pruning inputs;
  `BotanicalBranchLod.hpp` close/medium/far detail levels.
- `BotanicalBranchHierarchy.hpp/.cpp` deterministically builds the hierarchy
  with stable path-derived node identities, parent-attached start points,
  tapered radii, curved bends, health/dead/broken states, species-specific
  branching/crown rules and environment response. It exposes
  `toSegments()` (existing SDF `TreeSegment` contract), foliage attachment
  ids/capacities and `prunedForLod()` preserving ids and positions.

## Root systems (Task 16)

- `BotanicalRootModel.hpp/.cpp` defines distinct models for cork oak
  (extensive lateral + anchors), holm oak (dual depth), olive (irregular
  exposed), stone pine (lateral + deeper), maritime pine (soil-adaptive),
  white willow (moisture-seeking) and black poplar (moisture-responsive
  lateral).
- `BotanicalRootProfile.hpp/.cpp` + `BotanicalRootCatalog.hpp/.cpp` provide
  species root parameters (spread/depth, shallow/deep fraction, hierarchy
  counts, radius ratio, taper, tortuosity, gravitropism/hydrotropism, soil
  resistance, obstacle avoidance, surface exposure, moisture seeking, fine
  root aggregation, material references), JSON serialization and mapping to
  the existing `TreeParameters` root block only.
- `BotanicalRootNode.hpp`, `BotanicalFineRootCluster.hpp`,
  `BotanicalRootEnvironment.hpp`, `BotanicalRootTerrain.hpp/.cpp` define the
  compact hierarchy, aggregate fine root record, bounded environmental
  modifiers and the terrain/soil/rock/water query seam (height, normal, soil
  depth, resistance, moisture, obstacle blocking).
- `BotanicalRootSystem.hpp/.cpp` generates deterministic structural roots
  (collar/primary/secondary/tertiary), separate surface roots and fine root
  clusters with stable ids, root-collar continuity, terrain-depth clamping,
  rock-obstacle deflection/avoidance, moisture-guided growth, independent
  surface-root visibility, LOD filtering (far = exposed surface only when
  visible) and `TreeSegment` SDF conversion.

## Reproductive structures (Task 17)

- `BotanicalReproductiveStage.hpp` defines the nine-stage developmental model
  (bud formation, flower emergence, flowering, pollinated, fruit formation,
  fruit development, maturation, seed maturity, drop/persistence).
- `BotanicalFlowerModel.hpp`, `BotanicalFruitModel.hpp` and
  `BotanicalSeedModel.hpp` select reusable procedural morphologies (five
  petal, hanging bell, small cluster, catkin, syconium, tiny greenish, spiny
  cluster; drupe, berry, acorn, nut, syconium, spiny bur, capsule, pome;
  acorn/nut/stone/berry/syconium/capsule/bur-nut seeds).
- `BotanicalReproductiveProfile.hpp/.cpp` stores petal/centre morphology,
  fruit size/aspect/hanging/spines/seeds, green/ripening/mature/decay colours,
  skin roughness/waxiness, seasonal calendar windows, persistence/overwintering
  and procedural material references; evaluates stage/scale/colour and maps
  onto the existing `TreeParameters` feature block only. JSON serialization
  and validation are included.
- `BotanicalReproductiveCatalog.hpp/.cpp` provides eight species profiles:
  *Prunus dulcis*, *Arbutus unedo*, *Olea europaea*, *Quercus suber*,
  *Quercus ilex*, *Castanea sativa*, *Ficus carica* and
  *Laurus novocanariensis*.
- `BotanicalReproductiveStructure.hpp` and
  `BotanicalReproductiveSystem.hpp/.cpp` generate deterministic persistent
  structure sites attached to `BotanicalBranchHierarchy` nodes (or crown
  fallback), update seasonal stages/scales without changing ids/positions,
  and convert visible structures into existing `tree::BotanicalFeature`
  proxy records for the SDF/impostor/export pipeline.
- `shaders/includes/botanical/BotanicalReproductive.glsl` provides pure
  procedural flower/petal/pollen, fruit skin/ripening/spine, and seed shading
  helpers compiled in isolation with `glslc`.

## Growth animation and life-cycle (Task 18)

- `BotanicalLifeStage.hpp/.cpp` defines Seedling/Sapling/Young/Mature/Old/Ancient
  and maps to existing tree age stages.
- `BotanicalGrowthCurve.hpp/.cpp` provides reusable linear/logistic/piecewise
  normalized curves; `BotanicalGrowthProfile.hpp/.cpp` and
  `BotanicalGrowthCatalog.hpp/.cpp` define eight species life-cycle profiles
  (stage boundaries, height/diameter/structure/root/foliage/reproductive/
  seasonal curves, environment sensitivity, preview duration and reference
  chronological year scale derived from existing species lifespan).
- `BotanicalGrowthEnvironment.hpp` holds bounded water/light/soil/slope/
  temperature/season/damage/pruning inputs; `BotanicalGrowthState.hpp` stores
  evaluated continuous layer factors.
- `BotanicalGrowthTimeline.hpp/.cpp` evaluates any timestamp directly
  (deterministic, no sequential simulation), classifies layer changes through
  the Task 12 invalidation matrix, preserves the individual seed, and maps
  growth state continuously into `TreeParameters` through the existing bridge
  (layer scale changes without changing unrelated bark configuration).
- `BotanicalGrowthPlayer.hpp/.cpp` implements play/pause/reset/seek/speed/loop
  with deterministic arbitrary-time evaluation and versioned JSON
  serialization. Existing shared branch/root/reproductive generators provide
  stable structure identities across life stages.

## Hierarchical wind and motion (Task 19)

- `BotanicalWindSettings.hpp/.cpp` + `BotanicalWindSample.hpp` define
  direction/speed/gust/turbulence/shelter/weather/season inputs and the
  spatial-temporal wind sample.
- `BotanicalWindField.hpp/.cpp` evaluates a deterministic world-space coherent
  wind field (traveling gust fronts + smooth turbulence + canopy/terrain
  shelter + weather damping); pure function of XZ/time, chunk-order
  independent and continuous across boundaries.
- `BotanicalWindProfile.hpp/.cpp` + `BotanicalWindCatalog.hpp/.cpp` define
  seven species wind-response profiles (trunk/primary/secondary/twig stiffness,
  damping, flexibility, leaf flexibility, needle stiffness, flutter and drag,
  shelter, mass proxies) and JSON serialization.
- `BotanicalWindDeformation.hpp`, `BotanicalWindNodeDeformation.hpp` and
  `BotanicalWindSolver.hpp/.cpp` compute hierarchical deformation: children
  inherit parent displacement and add stiffness/length/radius/drag-dependent
  local bend; foliage attachment nodes add coherent flutter; LOD suppresses
  fine/secondary local motion at further distances while keeping inherited
  structural motion.
- `shaders/includes/botanical/BotanicalWind.glsl` provides matching GLSL
  field/sway/flutter helpers, included by the existing
  `shaders/includes/foliage/Wind.glsl` and compiled in isolation with `glslc`.

## Ground cover and forest floor (Task 20)

- `BotanicalGroundCategory.hpp` (grasses, ferns, mosses, lichens, wildflowers,
  low shrubs, seedlings, litter), `BotanicalGroundEnvironment.hpp` and
  `BotanicalGroundSeasonState.hpp` define the shared ground-cover contract.
- `BotanicalGroundSpeciesProfile.hpp/.cpp` + `BotanicalGroundCatalog.hpp/.cpp`
  provide 13 Mediterranean/Iberian species profiles (Cistus ladanifer, Erica
  arborea, Erica australis, Lavandula stoechas, Salvia rosmarinus with
  Rosmarinus officinalis synonym, Thymus mastichina, Genista spp., Pteridium
  aquilinum, Asparagus acutifolius, Rubus ulmifolius, Dactylis glomerata,
  Brachypodium retusum, Sedum sediforme) with morphology, habitat ranges,
  continuous suitability, seasonal growth/dryness/flowering, wind parameters,
  material references, validation and JSON.
- `BotanicalGroundInstance.hpp` and `BotanicalGroundCover.hpp/.cpp` generate
  deterministic world-cell-hashed, habitat-weighted, clumped, terrain-
  conforming ground instances, with stable ids across chunk splits/order,
  seasonal updates and deterministic LOD subset filtering.
- `BotanicalForestLitter.hpp/.cpp` generates fallen broadleaf/needle/twig/bark
  fragment/cone debris deterministically over terrain with decay colours.
  Habitat suitability, clustering, chunk-boundary consistency, terrain
  conformity, seasonal state, LOD and CPU performance are covered by
  `tests/botanical_ground_cover_test.cpp`.
- `shaders/includes/botanical/BotanicalGroundCover.glsl` provides procedural
  grass/fern/moss/lichen/wildflower/litter colour helpers compiled in
  isolation with `glslc`.

## Ecological communities, biomes and succession (Task 21)

- `BotanicalBiome.hpp` (10 Mediterranean/forest/scrub/grassland/riparian/
  moist/rocky biomes), `BotanicalStratum.hpp` (canopy to litter),
  `BotanicalRegenerationStrategy.hpp`, `BotanicalSuccessionStage.hpp` and
  `BotanicalDisturbanceType.hpp` define the ecological vocabulary.
- `BotanicalHabitatSample.hpp` is the continuous environment input;
  `BotanicalEcologicalProfile.hpp/.cpp` stores habitat tolerances, life
  history, competition/shade/drought/fire/wind traits, growth/maturity and
  regeneration strategy for existing tree and ground species IDs (no
  duplicate morphology). `BotanicalEcologicalCatalog.hpp/.cpp` covers 11 tree
  species and 12 ground species. Profiles validate and serialize as JSON.
- `BotanicalSpeciesSuitability.hpp`, `BotanicalCommunitySample.hpp`,
  `BotanicalSuccessionState.hpp` and `BotanicalCommunityGenerator.hpp/.cpp`
  implement continuous normalized biome weights (no hard threshold), species
  suitability/stage gating, light/root competition and shelter facilitation,
  stratum densities, deterministic world-space sampling, site-dependent
  succession trajectories, disturbance resets (fire/clearing/drought/storm/
  trampling) and time-stepped recovery.
- Tests in `tests/botanical_community_test.cpp` cover habitat suitability,
  all nine reference biome scenarios, community composition/vertical layers,
  competition/facilitation, deterministic sampling, succession monotonicity/
  site differences, disturbance impact/recovery, serialization and a CPU
  benchmark.

## Multi-scale LOD and streaming (Task 22)

- `BotanicalLodLevel.hpp`, `BotanicalLodPolicy.hpp/.cpp`,
  `BotanicalLodSelection.hpp` and `BotanicalLodSelector.hpp/.cpp` implement
  screen-space-size + distance LOD selection with hysteresis, culling,
  cross-fade and density-conserving scales across Near/Intermediate/Far/
  VeryFar. Policy validates and serializes as JSON.
- `BotanicalCanopyDescriptor.hpp`, `BotanicalForestPatch.hpp` and
  `BotanicalCanopyBuilder.hpp/.cpp` construct species-aware procedural far
  canopies and aggregated community patches from the leaf/species/ecology
  catalogues (crown shape, conifer/scale identity, density, seasonal colour,
  opacity, stable content hash) without photographic atlases.
- `BotanicalChunkLodState.hpp` and `BotanicalVegetationStreamer.hpp/.cpp`
  manage deterministic chunk residency with camera updates, chunk budgets,
  multi-scale instance counts, memory tracking and content-identity stability
  across unload/reload and LOD changes.
- `shaders/includes/botanical/BotanicalCanopy.glsl` provides procedural
  canopy shading, opacity conservation, cross-fade and aggregated patch
  helpers (isolated `glslc` compile verified).

## Leaf optics and canopy lighting (Task 23)

- `BotanicalLeafOptics.hpp/.cpp`, `BotanicalLeafOpticsCatalog.hpp/.cpp` and
  `BotanicalLeafOpticsSample.hpp` define species-aware thickness,
  translucency, backlight/diffuse transmission, transmission colour,
  roughness/specular/wax, wet darkening/loss, seasonal senescence and
  needle/scale flag for all 15 leaf profiles, with JSON serialization and
  bounded evaluation (`evaluate(optics, lightDir, viewDir, lightColor,
  sunElevation01, wetness, seasonalProgress)`).
- `BotanicalCanopyLight.hpp/.cpp` and `BotanicalCanopyLightResult.hpp`
  implement layered interception/understory/ground light, shadow factor,
  canopy gaps, direct/diffuse split, wind-driven light variation and
  seasonal/LOD response.
- `shaders/includes/botanical/BotanicalLeafOptics.glsl` provides matching
  GLSL transmission/leaf shading/canopy light functions. `Foliage.frag`
  includes it and applies the transmission helper without replacing the
  existing lighting architecture (compiled with `glslc`).

## Forest atmosphere, fog and shafts (Task 24)

- `BotanicalAtmosphereSettings.hpp/.cpp` holds spatial fog/ground mist/valley
  fog/haze/scattering/anisotropy/shaft/particle/canopy/weather/time settings,
  validation and JSON serialization. `applyWeather` maps existing weather
  inputs into humidity/rain/cloud/fog/shaft response without a duplicate
  weather simulation.
- `BotanicalAtmosphereSample.hpp` and `BotanicalForestAtmosphere.hpp/.cpp`
  implement a deterministic world-space fog density field (height falloff,
  valley accumulation, lateral fog pockets, water-proximity boost, canopy
  attenuation/forest-edge variation, rain/humidity modulation), Beer-Lambert
  optical depth/transmittance, single-scattering in-scatter and canopy-gap
  sunlight shafts.
- `shaders/includes/botanical/BotanicalForestAtmosphere.glsl` provides
  matching GLSL fog density, Henyey-Greenstein phase, in-scatter, optical
  depth and shaft visibility helpers prepared for the existing atmospheric
  renderer/froxel pass (compiled in isolation with `glslc`). Existing shared
  cloud/weather shaders were deliberately not modified due concurrent work.

## Planetary-scale vegetation (Task 25)

- `BotanicalPlanetaryCoordinate.hpp/.cpp` provides double-precision spherical
  coordinates, ECEF conversion, tangent frames, great-circle distance,
  antimeridian-safe normalization, deterministic tile keys and local-origin
  rebasing for camera-relative float rendering. Its ECEF/tangent basis now
  delegates to the shared core `PlanetaryGeodeticCoordinate` model (extended
  with `tangentBasis`, `tangentOrientation`, `planetFixedFromTangent`,
  `tangentFromPlanetFixed`) so there is one spherical surface convention.
- `BotanicalPlanetaryClimate.hpp/.cpp` samples seamless spherical
  temperature/precipitation/moisture/soil/slope/elevation/water-proximity
  habitat fields using 3D unit-sphere trig (no longitude seam or polar
  discontinuity), feeding the shared `BotanicalHabitatSample`.
- `BotanicalPlanetaryTile.hpp` and `BotanicalPlanetaryVegetation.hpp/.cpp`
  deterministically describe planetary vegetation tiles (biome, dominant/
  secondary species, canopy/density/height/colour/seasonal state, content
  hash) from the ecology/canopy builders, wrap longitude tiles, select
  deterministic view-visible tiles and return camera-relative float positions.
  This is the planetary vegetation descriptor/streaming layer, not a complete
  spherical terrain/rendering engine; existing terrain/coordinate limits are
  documented in the implementation limitations.

## Integrated environmental foundation (Task 26)

- `BotanicalEnvironmentalSettings.hpp/.cpp` defines world size/seed/elevation,
  relief, water level, latitude, climate base/gradients/lapse/seasonal
  amplitudes, precipitation/orographic wind and regional relief distance,
  weather intensity, humidity/evaporation, base soil type, soil/rock/moisture
  diffusion, river thresholds and season controls with validation/JSON.
- `BotanicalEnvironmentalSample.hpp` is the single unified value model:
  elevation/slope/aspect, temperature/mean/seasonal offset, precipitation
  annual/intensity/seasonality/orographic/windward/rain-shadow, humidity,
  cloud, solar, wind speed/exposure, snow, lake/wetland/surface water, water
  proximity, runoff, flow accumulation, drainage direction, watershed id,
  stream order, river strength, soil type/depth/moisture/fertility/retention/
  drainage/infiltration/rock, seasonal moisture factor, vegetation
  suitability and bounded drought/flood/saturation/scarcity/wind/disturbance
  stresses. `toHabitatSample()` feeds Task 21 ecology and carries
  `disturbanceStress`.
- `BotanicalEnvironmentalField.hpp/.cpp` samples the field deterministically at
  world coordinates (`sample`, `sampleAtSeason`, `sampleAtTime` for day of
  year, `elevationAt`). It implements smooth multi-octave relief, analytic
  latitude/elevation/aspect temperature response, windward/leeward orographic
  lift and rain-shadow, humidity/evaporation/soil-moisture coupling, soil
  texture retention/drainage/infiltration, bounded runoff and a deterministic
  concavity/noise flow-accumulation, stream-order, river/lake/wetland and
  basin-partition proxy. Seasonal variation is evaluated directly from the
  requested phase (hemisphere-aware) without simulating previous days.
- `BotanicalClimateZone.hpp/.cpp`, `BotanicalClimateWeights.hpp/.cpp` score
  the nine continuous climate zones (Mediterranean, temperate, continental,
  oceanic, arid, semi-arid, tropical, alpine, boreal) as normalized smooth
  membership weights with transition regions, dominant zone and normalized
  entropy. `BotanicalSoilType.hpp/.cpp` defines seven configurable soil
  classes and their bounded retention/drainage/infiltration coefficients.
- `BotanicalEnvironmentalRegionSummary.hpp/.cpp` and
  `BotanicalEnvironmentalTileCache.hpp/.cpp` provide compact regional
  summaries (means, stress maxima, dominant climate/soil/watershed, JSON v1
  serialization) and a bounded tile cache with quantized seasonal buckets,
  inclusive shared world-space borders, hit/miss/eviction stats, memory
  accounting, incremental tile invalidation and settings replacement.
- Adapters (`fromEnvironmentField`, `fromClimateSample`, `fromWorldChunk`,
  `habitatFromEnvironmentField`, `habitatFromWorldChunk`) consume existing
  `EnvironmentFieldSample`, `ClimateSample`, `HydrologySample` and
  `WorldGenerationChunkSample` data without duplicating engine
  climate/hydrology/weather systems. Where the engine hydrology/climate is
  attached, its watershed id, flow accumulation, order, river/wetland/lake,
  humidity, orographic factors and stress fields are preserved; the
  standalone field's flow/watershed model is explicitly a lightweight
  deterministic approximation, not a CFD or full D8 hydrology solver.

## Tests

`scripts/test_botanical_core.sh` builds and runs
`tests/botanical_core_test.cpp` on CPU only (no Vulkan device, no `bin/app`).
It covers the seven species definitions, validation, identity/seeds, layer
independence, invalidation matrix, 64-bit serialization round trips, version
handling, backward-compatible minimal document loading and exact preservation
of existing `treeSpecimenParameters` output.

`scripts/test_botanical_bark_wood.sh` runs `tests/botanical_bark_wood_test.cpp`
covering species distinctness, age/diameter/moisture/damage/cork-removal
responses, wood structure, serialization, material/TreeParameters mapping and
a CPU sampling micro-benchmark. The shader filter is also compiled in
isolation with `glslc` during verification; full GPU validation/performance is
deferred until the shared app lock is released.

`scripts/test_botanical_leaves.sh` runs `tests/botanical_leaf_test.cpp` for the
15 leaf profiles, outline/margin/season/drying behaviour, foliage-only mapping,
deterministic distribution, stable IDs under LOD/caps and a CPU benchmark. The
leaf SDF shader was also compiled in isolation with `glslc`; GPU visual/perf
capture remains deferred.

`scripts/test_botanical_branches.sh` runs `tests/botanical_branch_test.cpp`
covering the eight species architectures, hierarchy validity, deterministic
generation, identity continuity across life stages, environment/damage
response, foliage attachment, LOD subsets, SDF segment compatibility, profile
serialization and a CPU benchmark. Visual silhouette/GPU validation is
deferred until the app lock is released.

`scripts/test_botanical_roots.sh` runs `tests/botanical_roots_test.cpp`
covering the seven root models, hierarchy validity/attachment, determinism,
growth-stage identity continuity, steep soil-depth constraints, rock obstacle
avoidance, wet/dry moisture response, resistance, surface-root visibility
independence, LOD, SDF segments, serialization and a CPU benchmark. GPU visual
validation remains deferred.

`scripts/test_botanical_reproductive.sh` runs
`tests/botanical_reproductive_test.cpp` covering the eight species
morphologies/calendars, full developmental sequence, stable seasonal
identities/positions, branch attachment, crown fallback, feature proxy
conversion, mapping isolation, serialization and a CPU benchmark. GPU visual
captures remain deferred.

`scripts/test_botanical_growth.sh` runs `tests/botanical_growth_test.cpp`
covering the eight species curves, arbitrary-time determinism/continuity,
environment and seasonal response, invalidation classification, stable
branch/root/reproductive identities, continuous seed-preserving
`TreeParameters`, playback controls/serialization and a CPU benchmark. Visual
growth sequence and octree/GPU update cost remain deferred until the app lock
is released.

`scripts/test_botanical_wind.sh` runs `tests/botanical_wind_test.cpp` covering
spatial/temporal field coherence, boundary consistency, shelter/canopy/storm
response, species profiles, parent-child deformation inheritance, zero-wind
stability, direction reversal, foliage flutter, LOD hierarchy and a CPU
benchmark. GPU rendering/visual capture and bandwidth measurements remain
deferred until the app lock is released.

`scripts/test_botanical_ground_cover.sh` runs
`tests/botanical_ground_cover_test.cpp` (13 species, suitability contrasts,
deterministic chunk-split consistency, terrain conformity, jitter, seasonal
change, LOD identity stability, forest-floor litter and a CPU benchmark). GPU
rendering/scene captures and real GPU cost remain deferred.

`scripts/test_botanical_community.sh` runs `tests/botanical_community_test.cpp`
(357 checks) for ecological profiles, nine habitat scenarios, community
composition, ecological relationships, succession, disturbance/recovery,
determinism and CPU performance. Visual ecological-region captures and GPU
overlays remain deferred until the app lock is released.

`scripts/test_botanical_lod.sh` runs `tests/botanical_lod_test.cpp` covering
LOD thresholds/screen-size projection/hysteresis/culling, species canopy
descriptors, seasonal colour, community patch aggregation, deterministic
streaming/residency/memory/content stability and CPU streaming performance.
GPU cost and visual LOD transition captures remain deferred.

`scripts/test_botanical_lighting.sh` runs `tests/botanical_lighting_test.cpp`
covering 15 species optical profiles, thickness/translucency ordering, wet and
seasonal response, dense vs open canopy light distribution, sun/cloud/wind
response, LOD density coherence, boundedness and a CPU benchmark. GPU visual
lighting/shadow captures and frame-time measurements remain deferred.

`scripts/test_botanical_atmosphere.sh` runs `tests/botanical_atmosphere_test.cpp`
covering settings/weather coupling, height/valley/water/canopy/edge density
variation, spatial coherence, shafts, optical depth/transmittance,
determinism/boundary independence and CPU performance. GPU froxel/ray-march
integration performance and visual captures are deferred (shader helper
compiled in isolation with `glslc`).

`scripts/test_botanical_planetary.sh` runs `tests/botanical_planetary_test.cpp`
covering double-precision/Ecef/origin rebasing, antimeridian and polar
continuity, global biome variety, deterministic planetary tiles, season/LOD
identity stability, visible-tile selection and CPU performance. Planetary GPU
rendering, chunk streaming integration and real-world planetary terrain
coordinates remain deferred/out of scope.

`scripts/test_botanical_environment_field.sh` runs
`tests/botanical_environment_field_test.cpp` covering settings/JSON
validation and round trips, determinism, bounds/spatial coherence, elevation
lapse, continuous climate-zone dominants/transitions, seasonal hemisphere and
day-of-year evaluation, orographic windward/leeward precipitation, downslope
drainage direction, flow accumulation/stream-order/watershed consistency,
tile boundary continuity and cache accounting, sand-vs-clay soil drainage and
runoff, weather intensity, seven reproducible landscape scenarios (mountain
windward/leeward, Mediterranean seasonal scarcity, river-valley riparian vs
dry, wetland vs surrounding dry ground, arid sparse vs moist temperate
woodland, soil-drainage contrast), bounded disturbances, adapters to existing
environment/climate/world chunk samples (including hydrology fields and
bare-field fallback), habitat/ecology seam, region-summary serialization and
CPU performance/memory benchmarks. Integration into the existing
world-generation coordinator, GPU environment fields and full hydrology
solver remains additive/deferred to avoid duplicating or rewriting existing
climate/hydrology systems. No GPU environment texture is claimed by this
CPU foundation.

## Semantic material catalog and typed resolution (Tasks 20/22)

- `BotanicalMaterialMode.hpp/.cpp`: explicit `Procedural` / `LegacyImage` mode
  keys; mode is derived from the typed domain rather than stored or inferred
  from integer sign/MSB.
- `BotanicalProceduralBase.hpp/.cpp` and
  `BotanicalLegacyImageLayer.hpp/.cpp`: separate strongly typed index domains.
  Procedural bases validate against `ProceduralTextureCatalog`; legacy layers
  validate against the actual loaded `assets/materials/scene.vktextures`
  catalogue (never `kProceduralTextureBaseCount`).
- `BotanicalMaterialDomain.hpp/.cpp`: discriminated
  `std::optional<std::variant<BotanicalProceduralBase,
  BotanicalLegacyImageLayer>>`; empty means known-but-unavailable. There is no
  generic integer accessor or implicit conversion.
- `BotanicalMaterialResolution.hpp`: stores semantic key, typed domain,
  profile species id, fallback reason and unavailable reason only; availability
  and mode derive from the domain.
- `BotanicalMaterialBinding.hpp/.cpp`: six identity-only organ slots
  (`trunkBark`, `branchBark`, `rootBark`, `exposedRoot`, `deadwood`,
  `detailWood`) holding canonical `organ.species-slug` keys.
- `BotanicalMaterialCatalog.hpp/.cpp`: explicit Latin slugs for all 30
  `TreeSpeciesId` values, default bindings, deterministic resolution,
  `verifiedLegacyFallbackLayer()` returning an optional typed layer, and the
  single validated `toOctreeBrush()` conversion boundary (procedural bases get
  `makeProceduralBrush()`, legacy layers keep MSB clear). Seven existing
  botanical profiles resolve procedurally; Eucalyptus bark uses verified legacy
  `Bark_005`, generic wood uses `Wood_015`, and missing beech/willow bark
  remains explicitly known-but-unavailable rather than substituting cork.
