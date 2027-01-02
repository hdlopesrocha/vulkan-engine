# Persistent Wildlife and Animal Ecosystem Simulation (Phase 15)

## Goal and scope

Phase 15 adds a production-quality, deterministic, persistent wildlife and
animal ecosystem simulation over the existing terrain, environmental, climate,
hydrology, surface-formation, ecosystem, ecological-evolution, World Genesis,
Open World and dynamic-SDF rendering architecture. Simulation state is
independent of rendering, persists outside loaded/visible regions and GPU
lifetime, and is exposed to existing systems through immutable snapshots,
versioned serialization, cached metrics, inspection samples and CPU debug maps.

The new Vulkan-free simulation module lives in `src/world/wildlife/`; the
renderer-side batcher lives in `src/render/passes/wildlife/` to preserve the
world→render layer boundary. No existing terrain, environmental, climate,
hydrology, ecosystem, vegetation-placement or dynamic-SDF pipeline is replaced.

## Existing repository audit and reuse

Audited before implementation (Phase 15 introduced no duplicate systems):

- `EnvironmentalField` with attached `ClimateField`, `HydrologyField` and
  `SurfaceFormationField` supplies elevation, normal/slope, climate,
  water/wetland/flood and substrate context.
- `EcologicalWorld` supplies actual local ecological state; `EcologicalSample`
  is extended with per-layer living biomass (`grassBiomassKg`,
  `groundCoverBiomassKg`, `shrubBiomassKg`, `canopyBiomassKg`) and bounded
  `soilDisturbance`, and `EcologicalWorld::applyAnimalImpact()` accepts bounded
  per-cell grazing/browsing, seed/pollination, nutrient/litter and soil
  disturbance impacts. A regional-rebuild bug that could zero cells outside a
  local edit when derived arrays were uninitialized was fixed.
- `DynamicSdfBodyGpu` (`kCapsule`, `kEllipsoid`) and
  `OctreeRaymarchRenderer::setDynamicSdfBodiesOverride()` provide the existing
  shared dynamic-SDF body stream and upload path.
- `WorldGenerationCoordinator`/`WorldGenerationConfig`/`WorldGenerationData`/
  manifest/cache, legacy `OpenWorldTerrain`, `OpenWorldTerrainSettings`,
  `SceneContentBuilder`, `SceneDocumentScene`, `OpenWorldTerrainWidget` and
  `MyApp` provide configuration, Stage G, scene, widget and runtime plumbing.
- `EcosystemSpeciesProfile`/`EcosystemSpeciesCatalog` informed species-trait
  concepts but wildlife owns its separate, richer data-driven profile type
  because animals require movement, senses, social, hunting and life-history
  traits distinct from plant species.

Phase 7 geological material formation remains absent and is not fabricated.

## Module separation

- **Species definitions:** `WildlifeSpeciesProfile` + `WildlifeSpeciesCatalog`
  (13 representative profiles covering every `WildlifeSpeciesCategory`:
  herbivore, carnivore, omnivore, insectivore, bird, small mammal, large
  mammal and reptile/amphibian). Profiles are data-driven and sanitized;
  callers may pass any profile vector to `WildlifeWorld::initialize()`.
- **Persistent animal state:** `WildlifeAnimal` (individuals in detailed
  regions) and `WildlifeCohort` (aggregate populations in distant/unloaded
  regions), plus `WildlifeGroup`, `WildlifeCarcass`, `WildlifeMigrationRoute`
  and `WildlifeDisturbanceRecord`. Stable 64-bit IDs and region indices are
  authoritative; renderers never own simulation state.
- **Decision-making:** deterministic utility/hierarchical behavior selection
  with hysteresis and persistent behavior state; no mutable global RNG and no
  random per-frame switching.
- **Movement/navigation:** local terrain-aware sampling and traversal checks
  (elevation, slope, normal, water/river/lake/wetland, habitat, resource
  targets, local group avoidance) without a mandatory polygonal navmesh or
  cached global pathfinding.
- **Interactions:** predator-prey detection/stalking/pursuit/escape/defence/
  attack/abandonment/consumption/recovery, scavenging, social cohesion/
  separation/alignment/leader/alarm, parental care.
- **Population dynamics:** maturity/gestation/birth/cooldown, juvenile growth,
  starvation/dehydration/disease/injury/age mortality, carrying-capacity
  regulation and recovery.
- **Environmental integration:** seasonal/climate forcing, drought/water
  scarcity/temperature/snow/wind/flood stress, common disturbance events and
  bounded ecological-resource feedback.
- **Visual representation:** immutable `WildlifeRenderSnapshot` consumed by
  `WildlifeRenderer`; species-specific declarative anatomy schema
  (`src/world/wildlife/anatomy/`) + reusable CPU analytic SDF builders
  (`src/render/passes/wildlife/anatomy/`) emitting normalized capsule/ellipsoid
  primitives with per-descriptor LOD/palette/pose into the existing dynamic-SDF
  body override. Schema/catalogue is separate from simulation profiles and
  persistence; unknown/custom profiles resolve a sanitized generic fallback
  honoring explicit visual flags.

## Diagnostic isolated anatomy baseline capture (Task 01)

The `wildlife-anatomy-baseline` scene (`assets/scenes/wildlife-anatomy-baseline.vkscene`)
is a diagnostic-only capture harness, not a simulation feature. Its
`sceneConfiguration.wildlifeBaseline` block is detected by
`MyApp::updateWildlifeRuntime()`, which delegates to the app-owned
`WildlifeBaselineRuntime` instead of stepping `WildlifeWorld`.
`WildlifeBaselineRuntime` builds explicit `WildlifeRenderAnimal` entries from
the real default catalogue (one species at origin or the complete 13-species
overview) and passes a `WildlifeRenderSnapshot::createDiagnostic()` snapshot to
the unmodified `WildlifeRenderer`, preserving its production primitive geometry,
LOD rules, pose cache, material styles and shared `DynamicSdfBodyGpu` override.
It never mutates Wildlife simulation, population, ecology, profile or renderer
geometry code. Task 03 keeps the same frozen scene/runtime/camera manifest for
BEFORE/AFTER comparison and adds a separate supplementary manifest and
`scripts/capture_wildlife_anatomy_task03_supplementary.py` for dedicated
front/rear/dorsal/low-side anatomical inspection (Task 03 assets only). Task
04 adds a separate animation camera manifest/script
(`generate_wildlife_anatomy_task04_cameras.py`,
`capture_wildlife_anatomy_task04.py`) and diagnostic-only
`/render?wbehavior=..&wphase=..&wspeed=..&waltitude=..` pose overrides consumed
by `WildlifeBaselineRuntime`; the frozen Task 01/03 scene/script/protocol is
unchanged and re-run as Task 04 regression evidence into a separate assets
directory. Environment overrides (`VULKAN_WILDLIFE_BASELINE_LAYOUT`,
`_SPECIES`, `_BEHAVIOR`, `_SCALE`, `_SPEED`, `_PHASE`, `_ALTITUDE`,
`_RENDER_QUALITY`, `_NEAR_LOD`, `_FAR_LOD`, `_MAX_BODIES`) and the frozen
camera manifest are consumed by `scripts/capture_wildlife_anatomy_baseline.py`;
the baseline evidence lives under
`docs/reports/wildlife_anatomy_biomechanics_baseline_assets/` and the audit
report at `docs/reports/wildlife_anatomy_biomechanics_baseline_audit.tex`.

## Task 02 material and numerical correctness foundation

- **WILD-02 wildlife material palette.** `WildlifePaletteSlot` (`Body`,
  `Secondary`, `Accent`) resolves the profile `bodyColor`/`secondaryColor`/
  `accentColor` (sanitized finite `[0,1]`) into every generated primitive:
  torso/neck/legs -> body, head/tail/wings -> secondary, ears/antlers/horns ->
  accent, aggregate markers -> body. The existing 192 B
  `DynamicSdfBodyGpu` record is unchanged: wildlife `kCapsule`/`kEllipsoid`
  records store RGB in `home.xyz`, marker `home.w = 1.0`, palette slot in
  `meta.y` and neutral wildlife style `DynamicSdfBodyGpu::kWildlifePaletteStyle`
  (63, unmatched by human style branches) in `meta.z`. Human character and
  insect records keep `home.w = 0`, `meta.y = region`, `meta.z =
  CharacterMaterialStyle`; the full `rmDynamicAlbedoAt()` path uses branchless
  `mix(rmCharacterStyleAlbedo(style), home.xyz, home.w)` (with the redundant
  skin branch removed because it duplicated the default exactly) and the
  compact water path checks the marker; human styles, GI/shadows/water
  secondary albedo are preserved and no per-animal GPU allocation, pass or
  pipeline is added.
- **WILD-05 species-aware growth scale.** `WildlifeWorld::renderScaleForMass(
  bodyMassKg, adultReferenceMassKg)` computes
  `clamp(cbrt(bodyMassKg / adultReferenceMassKg), 1e-3, 16)` in double
  intermediate precision with finite positive fallbacks; the old universal
  0.02 kg mass floor and 0.25/1.35 clamps are removed. Adult reference mass
  maps exactly to 1.0; bumblebee adult 0.0002 kg and 10% juvenile
  (scale 0.4642) remain representable; simulation mass is unchanged and
  conceptually separate from renderer scale.
- **WILD-07 scale-relative geometry.** All absolute anatomical minimums
  (body radius 0.025 m, leg length 0.03 m, leg radius 0.012 m, wing radius
  0.015 m, neck radii 0.02/0.018 m, antler/tail/wing minima, 0.03 m foot
  height, 0.02 m bounds pad, aggregate 0.2/0.15 m floors) are replaced by
  species body-length/height-relative dimensions plus a shader-matched
  `1e-4 m` numerical SDF epsilon. Bumblebee/frog/lizard proportions are
  corrected; large deer/bird proportions remain; primitive AABBs conservatively
  contain the analytic SDF geometry.
- **WILD-09 aggregate pose-cache correctness.** `poseSignature()` now hashes
  aggregate identity/flag/count, every geometry-affecting snapshot field and
  profile material/anatomy inputs (dimensions, mass, category, visual flags,
  styles, RGB palette). Aggregate count changes rebuild/resize the marker
  monotonically; unchanged animals reuse cached bodies.
- **WILD-10 visual flag consistency.** Explicit semantics: `hasWings` is
  anatomical wing geometry (independent of flight), `canFly` is simulation
  flight capability (requires wings; flight pose/flap requires both and
  altitude/escape), `hasTail`/`hasEars` are external anatomy, `hasAntlers` and
  `hasHorns` are mutually exclusive (antlers win in `sanitize()`). All 13
  catalogue profiles assign every flag explicitly and pass consistency tests;
  serialization/profile fields remain unchanged.

See `docs/reports/wildlife_anatomy_biomechanics_task02_material_correctness.tex`
and committed evidence under
`docs/reports/wildlife_anatomy_biomechanics_task02_assets/`.

## Task 03 species-specific anatomy schema and analytic SDF builders

- **Data-driven schema separate from emission.** `src/world/wildlife/anatomy/`
  defines fixed-capacity declarative descriptors (`WildlifeSpeciesAnatomy`)
  covering body plan (torso ellipsoids, neck chain, head parts, COM metadata),
  head anatomy (parametric muzzle, typed beak `Tapered`/`FlatBill`/`Hooked`,
  jaw, mirrored eyes/ears/antennae, jaw-anchored tusks, branching antlers with
  beam/tines and near/mid/far tine counts, curved horns), explicit limb
  topology (`WildlifeLimbPairSpec` array with stable `Fore`/`Mid`/`Hind`/
  `Fourth` identities, per-limb node chains/radii/splay, joint spheres, gait
  phase/swing, flight tuck and foot kind `Paw`/`Hoof`/`Clawed`/`Webbed`/
  `Talon` with toes/claws/webbing), folded/extended wing pairs (`BirdFeathered`
  or `InsectMembrane`, 1--2 pairs), multi-segment tails (oriented bushy lobes,
  distinct tip, bounded feather fan), bounded deterministic dorsal spiral
  spine arrays, and three-region insect bodies with geometric stripe
  segmentation. Descriptors carry normalized `(L,H,L)` coordinates and radii,
  explicit `WildlifePaletteSlot`, and per-part `lodMask`; array capacities and
  repeated-feature counts are bounded in `WildlifeAnatomyLimits.hpp`.
  `sanitize()` clamps/repairs dimensions, counts, palette/LOD masks and invalid
  topology (disabling malformed chains/limbs); `contentHash()` explicitly
  hashes every active geometry/material/LOD field without padding bytes.
- **Explicit 13-species catalogue.** `defaultWildlifeSpeciesAnatomies()` has
  concrete definitions for every default catalogue id: red/roe deer (branched
  antlers with 4 vs 2 tines and non-uniform compact roe proportions, narrow
  muzzle, leaf ears, hooves, short tails), wild boar (low barrel torso/strong
  shoulder, wedge snout/nose disc/jaw, two curved ivory jaw tusks distinct from
  horns, pointed ears, stout hooved legs, short tufted tail), European hare
  (long ears, enlarged powerful hind thighs/long hind feet, short bob tail),
  wolf/fox (canid proportions, long narrow vs pointed muzzles, pointed ears,
  paws, bushy tail with fox white tip and fuller lobes), pheasant (tapered beak,
  wattle patch, clawed legs, folded feathered wings, long layered tail fan),
  mallard (flat broad bill, webbed set-back feet, feathered wings, short
  upcurled tail), hawk (hooked beak/cere, yellow eyes, talons, broad feathered
  wings, fanned tail), hedgehog (compact body, pale pointed snout, short legs,
  bounded dorsal quill array 52/20/6 near/mid/far clipped forward of eyes/
  snout/feet), lizard (elongated multi-ellipsoid trunk/dorsal stripe, four
  laterally splayed clawed limbs, long continuous multi-segment tail), frog
  (compact broad tailless body, broad head/jaw/mouth line, dorsal eyes, short
  forelimbs, powerful folded hind limbs with large webbed rear feet), and
  bumblebee (three tagmata with black abdominal stripes over yellow body/
  thorax, compound eyes, two 2-segment antennae, three explicit leg pairs =
  six legs, two membrane wing pairs = four wings, folded/extended configs, no
  tail/ears). `resolveWildlifeSpeciesAnatomy(profile, override)` looks up by
  stable id, applies explicit profile flags (`hasEars`/`hasTail`/`hasAntlers`/
  `hasHorns`/`hasWings`, adding generic flagged structures when needed),
  sanitizes, and returns the effective definition; unknown/custom ids use a
  sanitized generic fallback. No anatomy is serialized into world state and no
  profile fields/persistence schema changed; custom anatomy overrides are
  in-memory only.
- **Reusable builder layer.** `WildlifeAnatomyBuilder` in
  `src/render/passes/wildlife/anatomy/` emits only unchanged 192 B
  `DynamicSdfBodyGpu` `kCapsule`/`kEllipsoid` records with wildlife palette
  markers/slots/style 63, deterministic order/seeds, tight conservative AABBs,
  finite positive dimensions with only the shader-matched `1e-4 m` floor, and
  defensive skipping of malformed descriptors. Operations include ellipsoid
  parts, tapered capsules/chains, mirrored pairs, muzzles/beaks/jaws, eyes/
  ears/antennae/tusks, multi-segment branching antlers/horns, explicit limb
  pairs with feet/extremities, folded/extended feathered and membrane wings,
  multi-segment/bushy/feathered-fan tails, bounded spines and insect bodies.
  Pose inputs preserve resting/grazing/alert/flying leg tuck/wing extension/
  flap and locomotion-phase gait only while moving; no new animation/IK system
  is added.
- **Pose cache and LOD.** Renderer builds/resolves effective anatomy per
  species per build, includes `anatomy.contentHash()` in `poseSignature()`
  alongside all pose/profile/LOD/aggregate inputs, and reuses unchanged bodies
  byte-identically; anatomy/palette/LOD/pose/profile edits invalidate cached
  entries (optional override pointer tested without changing animal identity).
  Near/mid/far LOD policies reduce repeated feathers/spines/stripes/tines/feet/
  joints while preserving body-plan/beak/tusk/antler/wing/hind-limb/tail
  silhouettes; far LOD remains a compact species-specific multi-part silhouette,
  never a generic two-primitive animal. Budgets measured for all 13 species
  (near 28--91, mid 22--48, far 9--18 bodies/animal; 13-species near overview
  749 bodies = 143,808 B, 36.6% of the unchanged 2048/393,216 B cap; hedgehog
  worst-case 91 near bodies -> 22 animals within the shared cap).
- **Frozen and supplementary validation evidence.** The exact Task 01 frozen
  scene/script/camera manifest was reused unchanged for Task 03 AFTER captures
  (15 Maximum runs/34 views, 1280x720), stored separately under
  `docs/reports/wildlife_anatomy_biomechanics_task03_assets/` (Task 01/02
  evidence untouched). A separate supplementary manifest
  (`supplementary_camera_config.json`, 13 species x front/rear/dorsal/low-side
  = 52 views) and capture script inspect structures hidden in tiny frozen
  frames (e.g. bumblebee stripes/antennae/6 legs/4 wings at 25 mm scale).

See `docs/reports/wildlife_anatomy_biomechanics_task03_species_anatomy.tex`,
`src/world/wildlife/anatomy/README.md`/`API.md` and
`src/render/passes/wildlife/anatomy/README.md`/`API.md`.

## Task 04 hierarchical procedural articulation, species gaits and ground contact

Task 04 adds a dedicated Vulkan-free CPU pose layer between the immutable
render snapshot and the Task 03 SDF builder:
`WildlifeRenderAnimal -> WildlifePoseInput -> WildlifeGaitController ->
WildlifeArticulatedPose -> WildlifeAnatomyBuilder -> DynamicSdfBodyGpu`.
`src/world/wildlife/pose/` owns motion extraction, smooth gait selection,
bounded hierarchical joints/transforms, foot stance/swing support-plane
contact, analytic two-bone limb solving (rigid distal-chain approximation for
more than two segments), body/neck/head/tail/wing/antenna/insect/spine
secondary articulation, LOD simplification and effective pose cache hashing.
It is not a skeletal/triangle mesh, skinning, muscle/soft-tissue or physics
system; it creates no GPU buffer/descriptor/pipeline/pass and does not change
the 192 B `DynamicSdfBodyGpu` record, `kDynamicSdfMaxBodies=2048`, palette
encoding or shader primitives. Simulation profiles, population/ecology,
persistence and the immutable snapshot contract are unchanged.

- **Anatomy rest pose + explicit gait profiles.** `WildlifeSpeciesAnatomy`
  keeps its Task 03 rest descriptors unchanged and embeds a bounded
  `WildlifeGaitProfile gait` (up to 4 modes, transition width, per-species
  body/hip/knee/ankle/neck/head/tail/wing/antenna limits, `sanitize()`,
  explicit-field content hash included in anatomy `contentHash()`). Every one
  of the 13 default species has explicit profile modes and parameters:
  red/roe deer quadruped walk/trot (deer adds gallop at high speed; distinct
  front/hind timing, torso pitch, head/neck stabilisation, tail, rigid antlers;
  roe lighter/shorter/restrained); wild boar low heavy walk/trot with small
  vertical bob/crouch, stronger shoulder response and no floating; European
  hare compact walk then `HareBound` with hind propulsion, larger hind
  stride/lift, torso pitch and vertical bound, near-synchronous sides,
  restrained ear/tail; gray wolf canid diagonal walk/trot and gallop/bound
  distinct from deer; red fox lighter agile walk/trot/gallop with smaller
  displacement and stronger bushy-tail response; pheasant alternating bird
  walk with folded wings independent of flight, extended feathered flight and
  attached tail fan; mallard `DuckWaddle` with body roll/lateral sway, webbed
  foot placement, attached head/neck and folded walking wings plus flight;
  common hawk `RaptorWalk` with no waddle, talon placement and articulated
  flight wings/tail; hedgehog low restrained short-limb walk/trot with dorsal
  spine group following torso; common lizard splayed `ReptileUndulation` with
  lateral torso wave, stable head and delayed damped lateral tail wave;
  common frog crouch/short forelimb support and `FrogHop` powered by hind-limb
  extension with torso compression/landing pulse and no tail; bumblebee
  six-leg alternating `InsectTripod` (pair phases 0/pi/0 + side pi, stance
  fraction 0.5 -> opposite tripods alternate 3 support/3 swing) with stable
  body/restrained antennae and four-wing flight driven from the thorax with
  fore/hind pair phase/amplitude offsets and faster wing frequency.
- **Hierarchy and rest preservation.** Poses contain up to 80 bounded semantic
  joints (`Root`, torso sections, neck, head, muzzle/jaw/beak/eyes/ears/
  antennae/tusks/antlers/horns, limb segments/feet, tail chain/tip, wing
  root/mid/tip/feather group, insect thorax/abdomen, spine group) with
  parent-relative local transforms, world propagation, rest pivots and
  per-axis limits. Head children share the head rigid transform; ears/antennae
  add local secondary rotations; tail lobes/tip/feathers derive from posed
  tail nodes; wing feathers/membranes attach along posed wing points and wing
  rotation; hedgehog quills are a rigid group child of the nearest torso
  transform. Idle/resting/sleeping zero-speed poses are inactive and the
  builder runs the exact Task 03 legacy path, preserving idle/rest geometry
  byte-identically (grazing/alert now use articulated neck/head posture and
  are a documented Task 04 pose change). The default catalogue is never
  mutated.
- **Foot stance/swing and plane-based ground contact.** Each limb uses a
  deterministic phase offset, stance fraction (>st 0.22..0.88), reach-clamped
  stride, linear stance support-plane trajectory opposite body advance
  (`speed * cycleSeconds * stanceFraction`, keeping world contact constant
  when unclamped), smooth zero-boundary `sin^2(pi s)` bounded swing lift and
  species foot swing pitch. Support is the animal-local ground plane derived
  from snapshot `groundNormal`/`elevation` through the existing world
  transform; there are **no per-foot terrain-height queries** and this is
  plane-based foot contact, not terrain-following IK. Two-bone analytic limb
  solving preserves segment lengths, clamps reachable distance, hip swing and
  knee interior limits, keeps the rest bend pole and avoids singularities;
  degenerate/unreachable chains fall back finitely; chains with >2 segments
  use a documented rigid length-preserving distal extension. Limb root
  position follows the nearest posed torso transform; foot orientation stays
  ground-aligned in stance and pitches in swing.
- **Body/head/tail/wing secondary and transitions.** Deterministic phase
  functions drive torso bob/crouch/pitch/roll/lateral sway, boar shoulder
  mass response, per-torso-part lizard lateral undulation, neck swing, head
  pitch/yaw/roll counter-stabilisation and grazing/alert posture, restrained
  ear/antenna secondary, delayed/damped tail wave, insect abdomen secondary,
  and folded/extended flapping wings. Wing flap phase is deterministically
  `locomotionPhase * wingFrequencyScale` (snapshot has no explicit wing phase
  field). Continuous idle<->walk/fast and ground<->flight/landing transitions
  use smooth normalized weights from speed/altitude/phase; discrete
  grazing/alert posture uses static weights because the snapshot lacks
  previous-behaviour/elapsed-transition state (documented deterministic
  approximation; no hidden mutable renderer state). `hasWings` vs `canFly`
  semantics and flight ownership in `WildlifeWorld` are unchanged.
- **LOD and effective cache.** Near: full gait/contact/joint/secondary.
  Mid: reduced secondary amplitudes (0.65x), same contact solve and species
  gait silhouette. Far: no per-foot contact solve, bounded rigid limb swing,
  reduced secondary (0.35x), species multi-part silhouette retained. Off-screen
  and aggregate entries skip pose solve. `WildlifeArticulatedPose::cacheHash()`
  hashes explicit effective transforms/joint/foot-support/body/wing/tail/
  legacy fallback fields (no padding); the renderer adds a raw-input fast-path
  signature and on raw changes re-solves the cheap pose to compare the
  effective hash, so unchanged raw inputs reuse without solving, stationary
  idle phase noise still reuses, and effective gait/contact/wing/anatomy/LOD/
  profile changes invalidate.
- **Diagnostics.** Frozen Task 01/03 cameras/scene evidence remain untouched.
  Task 04 adds its own animation camera manifest/script, deterministic
  animation stills (idle/walk/fast/resting/grazing/alert/flying/landing) and
  temporal full-cycle phase sequences (representative quadruped walk/trot/
  gallop, hare bound, frog hop, bird/duck/raptor walk, hawk/bee wingbeats, bee
  tripod, lizard undulation, hedgehog walk), plus a reproduction of the 34
  frozen views at Maximum for regression. The diagnostic-only
  `WildlifeBaselineRuntime` exposes a thread-safe per-capture pose override
  (`wbehavior/wphase/wspeed/waltitude` `/render` query) so one process can
  capture phases without touching simulation/profile/renderer geometry.

See `docs/reports/wildlife_anatomy_biomechanics_task04_articulation_gaits.tex`,
`src/world/wildlife/pose/README.md`/`API.md` and evidence under
`docs/reports/wildlife_anatomy_biomechanics_task04_assets/`.

## Task 05 terrain-conforming locomotion and full limb-chain contact

`src/world/wildlife/ground/` defines the Vulkan-free read-only
`WildlifeGroundProvider` boundary (`sampleGround(worldX, worldZ) -> position,
normal, valid/status`, `revision()`, `surfaceIdentity()`, provider kind/name).
Failures are explicit invalid statuses; no zero height/normal valid samples
are fabricated. Shipped adapters: `WildlifeHeightFunctionGroundProvider` over
the authoritative `HeightFunction` (OpenWorld final terrain surface exposed by
`SceneContentBuilder::terrainHeightSurface()`, with map bounds and finite
difference normals), `WildlifeColumnGridGroundProvider` over the shared
bilinear `TerrainColumnGrid`, `WildlifeSdfOctreeGroundProvider` for arbitrary
SDF layers (negative inside solid, positive outside, downward root-bounded
scan, bounded bisection/gradient refinement, per-query shared tree lock,
ceiling/underside rejection, steep normals returned for pose classification),
and `WildlifeTerrainPatchProvider`/`WildlifeAnalyticTerrain` for the Task 05
diagnostic six-patch scene. No provider mutates terrain/octree/simulation or
reads unrelated scene layers.

`WildlifePoseSolver::solve(..., const WildlifeGroundProvider* = nullptr,
WildlifePoseSolveStats* = nullptr)` keeps the Task 04 planar support-plane
fallback when the provider is null. With a grounded Near/Mid provider sample,
each foot derives its desired target from the explicit gait profile, transforms
to world, queries actual ground once per foot per accumulated pose mode with a
per-solve duplicate-query cache, transforms back local, orients the foot to the
local ground normal plus rest yaw and solves the limb. Stance is planted at
sampled world contact, swing stays non-contact with confirmed landing validity
before contact, invalid/steep/unreachable targets are explicit, and support
adaptation derives bounded restrained pitch/roll/elevation plus head
stabilisation from valid contacts (one missing sample stays partial without
destabilising; zero contacts disables adaptation; flight/hop uses existing
gait state). Four/five-node and insect chains use a bounded deterministic
FABRIK + joint-limit/rest-bend-plane solver with exact segment lengths and no
stretching on both terrain and planar fallback targets; three-node vertebrate
chains keep analytic two-bone solve.
Near queries per foot, Mid uses one shared root tangent-plane sample per pose
solve, Far/flight/culled/aggregate issue zero queries. Renderer cache
signatures include provider identity/revision and effective pose/terrain
contact state; idle/rest inactive poses stay query-free and byte-identical to
Task 03. `DynamicSdfBodyGpu` remains 192 B, caps 2048/8192 unchanged, no GPU
primitive/pipeline/buffer or simulation/ecology change.
Diagnostic-only scene `assets/scenes/wildlife-terrain-validation.vkscene`
renders the analytic patches through the existing `HeightMapDistanceFunction`
SDF and captures all 13 species on flat/uphill/downhill/cross-slope/uneven/step
plus temporal sequences and Task 04 before/after comparisons at Maximum
quality. See `docs/reports/wildlife_anatomy_biomechanics_task05_terrain_contact.tex`,
`docs/reports/wildlife_anatomy_biomechanics_task05_assets/`,
`src/world/wildlife/ground/README.md`/`API.md`, `src/world/wildlife/pose/README.md`/`API.md`,
`tests/wildlife_terrain_contact_test.cpp` and
`scripts/test_wildlife_terrain_contact.sh`.

## Species profiles

`WildlifeSpeciesProfile` carries identity (`id`, names), ecological category,
diet class, activity pattern and social structure; body dimensions/mass/
lifespan/growth/maturity/gestation/offspring/cooldown/juvenile mortality; diet
fractions (`plantDiet`, `meatDiet`, `insectDiet`, `fruitDiet`, `scavengeDiet`)
normalised to 1 with food/water/energy/hydration requirements; temperature/
precipitation/moisture/elevation/slope/grass/shrub/canopy/shelter/water/
wetland tolerances and swim/climb/fly flags; locomotion speeds/acceleration/
turn rate; perception ranges (vision/hearing/smell/threat/food/group) and
configurable perception interval; social sizes/cohesion/separation/alignment/
alarm/defence/flee distance; predator/prey species-id lists, hunt success/
energy threshold/timeout/escape bonus/injury risk; home range/territory/
dispersal/migration season/distance/stress trigger; seed dispersal/
pollination/rooting/nutrient/aquatic-forage/base-density traits; visual
flags/styles/colours. `sanitize()` clamps ranges, repairs enums and normalises
diet fractions; unknown prey ids are retained for caller validation/relationship
resolution and unresolved ids are ignored at world initialization.

Default catalogue: `red_deer`, `roe_deer`, `wild_boar`, `european_hare`,
`gray_wolf`, `red_fox`, `pheasant`, `mallard_duck`, `common_hawk`, `hedgehog`,
`common_lizard`, `common_frog`, `bumblebee`.

## Needs, behavior and survival

Each animal tracks health, energy, hydration, hunger, stress, fear,
reproductive maturity/cooldown/gestation/pregnancy, age, body mass and
developmental stage. Need rates scale with profile food requirement
(`metabolicFactor = clamp(foodRequirementKgPerKgDay / 0.06, 0.35, 2.5)`),
activity and life stage. Feeding restores energy/hunger, drinking restores
hydration, resting recovers energy, stress responds to hunger/thirst/weather/
fear/activity. Starvation, dehydration, disease (deterministic hash hazard),
hunting injury and age mortality reduce health and create persistent carcasses;
health recovers slowly when needs are satisfied. These are explicit configurable
biological approximations, not calibrated physiology.

`WildlifeBehavior` covers idle, walking, running, grazing, browsing, hunting,
stalking, drinking, resting, sleeping, feeding offspring, searching food,
seeking shelter, escaping, following group, defending territory, courtship,
mating, migrating, exploring, investigating and scavenging. Priority order:
threat/defence/escape, active-hunt continuation (bounded by hydration/energy),
group alarm, hydration, predator/prey perception, hunger/foraging, route
resumption, reproduction/courtship/mating, weather/flood shelter, migration
trigger, group following/cohesion/separation/alignment, sleep window,
hysteresis, then deterministic idle/explore/rest/investigate/run/walk selection.
Urgent escape persists while fear is high and is suppressed when exhausted so
prey can recover; stationary behaviors normalize speed/velocity to zero.

## Terrain-aware movement

Animals move continuously from their current position toward targets/route
waypoints using speed/acceleration/turn rate, with a documented coarse-step
motion compression (`kMotionSecondsPerYear = 250`) and bounded per-step
distance (max 160 m; substeps of <= 8 m, max 16). Each substep samples the
existing `EnvironmentalField` and rejects candidates that exceed species
`maxSlope` (multiplied by 1.8 for climbing species), violate non-climber normal
limits, enter water bodies when the species cannot swim, or enter deep/
flooded water. Flying species ignore ground slope and use flight speed/altitude;
climbing/swimming species traverse where profile flags allow. Positions clamp
to world bounds; elevation and ground normal track sampled terrain; movement
never teleports across a barrier. Resource/habitat targets are chosen by
sampling local candidate directions; migration routes use persistent waypoint
lists; region index updates when crossing region boundaries.

## Social groups

Social species (pair/herd/flock/pack/colony) form persistent groups through
local spatial-grid neighbourhood queries only. Groups keep stable ids, leader
(member with best age/health score), member count, center/velocity/home,
cohesion, alarm level and activity. Members follow group center with
separation from close neighbours and velocity alignment, join/leave bounded by
`groupMinSize`/`groupMaxSize`, and respond to group alarm/collective escape.
Parent-offspring identity (`motherId`) is persistent; dependent juveniles stay
near mothers unless feeding/drinking/fleeing/hunting and inherit group
membership.

## Predator-prey and scavenging

Predators perceive prey within species-specific vision/food ranges scaled by
configurable `perceptionQuality` (local grid queries, not global scans).
Stalking approaches stealthily when prey is calm and near; hunting pursues at
run/flight speed; abandonment occurs on low hunger/energy/hunt timeout. Attacks
resolve deterministically from predator/prey capabilities, distance, energy,
prey health/age/condition, terrain cover/slope, group defence/defending
behavior, speed edge, escape bonus and base hunt success; outcomes include
prey kill with persistent carcass and predator meal/recovery, prey escape and
group alarm, or predator injury. Prey detect threats within threat/vision
range, accumulate fear, escape toward cover away from predators when not
exhausted, and can defend territory in groups/species with defence capability.
Scavengers/omnivores locate carcasses within food detection range, consume
remaining mass and mark consumed carcasses; carcasses decay over simulated time
and deposit nutrients/litter through bounded ecological impacts.

## Feeding, seed dispersal and ecological feedback

Local resource availability is derived from the existing `EcologicalWorld`
sample (per-layer living biomass) or a bounded environmental fallback when no
ecological world is supplied. Diets combine plant (grazing/browsing), fruit,
seed, insect, meat and scavenging fractions; aquatic forage uses wetland/water
context. Feeding demands are converted to the coarse per-cell ecological
biomass scale by `kForageScale = 0.01` (hunger/energy ratios are
scale-invariant) and aggregated per ecological cell in a per-step pending-impact
map, then applied once through `EcologicalWorld::applyAnimalImpact()`. Impacts
include bounded grazing/browsing removal, fruit/seed gut loading and deposition,
pollination seed-bank boosts, nutrient/litter deposition, rooting/burrowing
soil disturbance and litter from consumed biomass. No terrain SDF is mutated
and no per-animal SDF/GPU update occurs.

## Reproduction and population regulation

Mature, healthy, sufficiently fed/hydrated animals with no cooldown seek
opposite-sex mates by local query; courtship approaches and mating starts
gestation (female) and cooldown (both) deterministically. Gestation completes
into offspring (offspring per birth with deterministic rounding, bounded 1–12)
that inherit species/mother/group/home and start as juveniles; births are
capped by species global carrying room. Offspring follow mothers and grow
toward adult mass with age; developmental stage transitions Juvenile/Subadult/
Adult/Senior. Reproduction is suppressed near carrying capacity
(`max(2, baseDensity * worldAreaKm2 * density * scale * 2 * habitat)`);
juvenile/adult mortality, starvation/dehydration/disease/injury/age deaths and
aggregate cohort density-dependent birth/death/predation equations regulate
populations and allow recovery after disturbance.

## Migration and hierarchical persistence

`WildlifeMigrationRoute` stores persistent waypoints for seasonal/resource/
climate migration; animals move continuously through waypoints across region
boundaries without teleporting, preserving stable identity/state. Detailed
regions simulate individuals; cohort/statistical regions simulate aggregate
counts, total biomass, four-bin age distribution, mean needs/health and
bounded reproduction/mortality/predation/migration drift. Region conversions
preserve count and total biomass (and age-distribution mass when merging);
detailed→cohort merges dissolve detailed groups, cohort→individual expansion
reconstructs deterministic individuals within the region. `setDetailFocus()`
and `setRegionLoaded()` convert regions while preserving population/biomass;
unloaded regions continue evolving deterministically without rendering.

## Climate, weather and hazard response

`sampleEnvironment()` queries attached `ClimateField` (season/temperature/
precipitation/wind/snow/soil moisture), `HydrologyField` and optional
ecological state, with runtime climate forcing (`setClimateForcing()`:
temperature offset, precipitation/moisture scale, extra drought stress) and
seasonal temperature cycles. Animals respond with lower hydration/higher
stress, drinking/foraging shifts, seeking shelter, migration and mortality
under heat/cold/snow/drought/water scarcity/flood stress. Common
`EcologicalDisturbanceEvent` types (`Drought`, `Mortality`, `Windthrow`,
`Fire`, generic) apply bounded stress/injury/mortality or climate stress to
nearby animals/cohorts, create persistent carcasses/history records, and are
deterministic from event seed/id. Auto-disturbance events are not invented by
wildlife; callers/scenarios supply them.

## Rendering path

`WildlifeWorld::createRenderSnapshot()` publishes an immutable
`WildlifeRenderSnapshot` containing detailed individuals and aggregate markers
with stable IDs, positions/elevation/normals/headings/speed/altitude/locomotion
phase, behavior/activity/stage/age/health/energy, scale and aggregate count,
plus LOD/render-quality/body-cap settings. `WildlifeRenderer::build()` performs
frustum culling, distance/quality LOD selection, stable ordering (detailed
before aggregate, distance, id), data-driven species anatomy resolution
(`WildlifeSpeciesAnatomy`), reusable `WildlifeAnatomyBuilder` capsule/ellipsoid
pose construction (explicit body plan/head/beak/muzzle/ears/antlers/tusks/
wings/feet/tail/spines/insects with folded/extended wing configs, gait only
while moving, resting/grazing/alert/flying poses), aggregate ellipsoid markers,
stable-id pose caching/reuse keyed by pose/profile/effective-anatomy
`contentHash()`/LOD and shared body-cap enforcement into
`std::vector<DynamicSdfBodyGpu>`. `MyApp` passes this vector to the
existing `OctreeRaymarchRenderer::setDynamicSdfBodiesOverride()` when no brick
text/human character override is active; `uploadDynamicSdf()` reuses the
existing shared body buffer. No new pass, pipeline, binding, texture or
per-animal GPU allocation is added. Visual limitations: procedural primitives,
not skinned meshes; simplified far LOD; aggregate markers are single bodies.

## Open World, World Genesis and runtime integration

- `OpenWorldTerrainSettings::wildlife` serialized under
  `terrainConfiguration.wildlife`; sanitize/JSON codec and forwarding to
  `WorldGenerationConfig::wildlife`.
- World Genesis Stage G creates `WildlifeWorld` after the optional
  `EcologicalWorld` when enabled, using independent stage seed stream 2,
  quality-scaled resolution 8–256 m, optional `initialSimulationYears` warm-up
  with cancellation, stage config hash/invalidation/cache/reuse and memory
  accounting in `WorldGenerationData::wildlifeWorld`/
  `wildlifeRenderSnapshot`.
- Legacy `OpenWorldTerrain` runs the same wildlife initialization after the
  optional ecological world and before forest/grass placement, exposes
  `wildlifeWorld()`/`wildlifeRenderSnapshot()` and forwards through
  `SceneContentBuilder`/`SceneDocumentScene`.
- `OpenWorldTerrainWidget` provides enable/warm-up/runtime scale/speed,
  density/caps, movement/reproduction/predator-prey/migration toggles,
  perception/render quality, LOD/body cap, climate response/forcing/drought,
  hierarchy radii/focus, species mask + per-species population scales, applied
  metrics, focus/reset/pause/resume/step/advance 1/5 years, sample and
  nearest-animal inspection and 12-channel CPU debug map.
- `MyApp::updateWildlifeRuntime()` advances the active scene's world with a
  bounded accumulator (`deltaTime * simulationSpeed * runtimeTimeScale`, at most
  2 steps/frame), recreates the immutable snapshot when `stateRevision()`
  changes, and rebuilds shared dynamic-SDF bodies. `syncOpenWorldTerrainWidget()`
  publishes the active world to the widget and clears it for other scenes.

## Determinism, serialization and checkpoints

All stochastic decisions derive from splitmix/hash streams keyed by world seed,
animal/cohort id, region, species, subsystem and step; no mutable RNG is shared.
Deterministic iteration/order yields bit-identical serialization across
independent and concurrent runs. Versioned JSON serialization (`version: 1`)
stores config, world id, time/step, counters, climate forcing, region
representation/loaded flags, all animals/cohorts/groups/carcasses/routes/
disturbances; derived caches/metrics/snapshots are excluded. `deserialize()`
validates version, environment and world id. Checkpoints store named bounded
serialized state; `reset()`/`replay()` restore deterministic initial state and
replay trajectory; `pause()`/`resume()` and cooperative cancellation/progress
are supported. Coupled `EcologicalWorld` state is external and is not rewound
by a wildlife checkpoint; regenerate ecology for exact coupled replay.

## Verification and evidence

`tests/wildlife_ecosystem_test.cpp` + `scripts/test_wildlife_ecosystem.sh`
cover 239 checks (197 Phase 15 plus 42 Task 02/Task 03 foundation checks;
Task 03 updates the small-species/flag expectations to the new explicit
anatomy); `tests/wildlife_anatomy_test.cpp` + `scripts/test_wildlife_anatomy.sh`
add 67 focused Task 03 checks: config/profile sanitize/JSON/Open World/World Genesis
integration; deterministic init/concurrent equality; serialization/checkpoint/
replay; needs/growth/behavior transitions (22/22 behaviors exercised);
terrain cliff ramp/lake water traversability (walk/climb/fly/swim); group
formation/cohesion/leader invariants; predator detection/hunting/escape/kills/
group defense/scavenging; feeding/resource depletion/seed dispersal/nutrient/
rooting; reproduction/offspring identity/parental care/carrying regulation;
migration/routes/boundary identity/teleport checks; hierarchical region
representation/conversions/unloaded persistence/focus; renderer snapshot/LOD/
frustum/cache/cap/aggregate batching; all 12 debug maps; climate/drought/
seasonal/disturbance response; herbivore carrying-capacity and predator-prey
coexistence scenarios; runtime pause/reset/accelerated progress/cancel; and
Task 02 palette/encoding, growth scale, small-species geometry/bounds,
aggregate cache signature and visual-flag consistency checks; and Task 03
schema validity/sanitize/contentHash, per-species semantic topology, palette
slot/RGB correctness, rotated/repeated conservative AABBs, near/mid/far count
budgets/repeated-feature reduction, bee 6-leg/4-wing and hedgehog bounded-spine
checks, cache invalidation/reuse and determinism.

Benchmark `tests/wildlife_anatomy_benchmark.cpp` +
`scripts/measure_wildlife_anatomy_task03.sh` emit deterministic Task 03
schema/LOD/primitive/bounds/occupancy/timing JSON used by the Task 03 report
and evidence. Capture scripts: frozen
`scripts/capture_wildlife_anatomy_baseline.py` (unchanged Task 01 manifest) and
supplementary `scripts/capture_wildlife_anatomy_task03_supplementary.py`
(Task 03 manifest), both Maximum-quality genuine Vulkan captures.

Task 04 adds `tests/wildlife_articulation_test.cpp` +
`scripts/test_wildlife_articulation.sh` (hierarchy/attachment, all 13 gait
profiles, species-specific families/flight, stance/swing support plane,
segment lengths/limits/degenerate handling, LOD/cache determinism, numerical
safety) and `tests/wildlife_articulation_benchmark.cpp` +
`scripts/measure_wildlife_articulation_task04.sh` (per-species pose/SDF
timing, motion build costs, cache hit/memory, overview/repeated/hedgehog-heavy
occupancy). `scripts/capture_wildlife_anatomy_task04.py` writes genuine
Maximum Task 04 animation stills/temporal sequences with metadata/hashes;
the unchanged frozen baseline script is re-run into Task 04 assets for
idle/rest regression. No Task 01/02/03 evidence is overwritten.

Benchmark `tests/wildlife_ecosystem_benchmark.cpp` writes
`logs/wildlife-ecosystem/measurement/wildlife_ecosystem_benchmark.json`;
debug maps `tests/wildlife_ecosystem_debug_maps.cpp` write 12 PPM/PNG maps and
`summary.json` under `logs/wildlife-ecosystem/maps/`; Maximum-quality runtime
scenes/parity evidence live under `logs/wildlife-ecosystem/runtime/`. Full
tables and limitations are in
`docs/reports/wildlife_ecosystem_simulation.tex`.

## Limitations and future work

- Biological rates/probabilities/habitat responses are deterministic
  approximations; no calibration against field datasets, genetics, pathogens,
  parasites or detailed physiology.
- 13 representative profiles; extensible catalogue only.
- Local terrain sampling, not navmesh/flow-field pathfinding or full
  volumetric cliff/obstacle collision; movement time compression documented.
- Task 04 articulation is bounded CPU-side procedural hierarchical posing, not
  a skeletal/triangle mesh, skinning, muscle/soft-tissue or physics system;
  foot support is plane-based from snapshot ground normal/elevation with no
  per-foot terrain queries/terrain-following IK; `>2`-segment distal limb
  chains use a documented rigid approximation; snapshot lacks elapsed
  transition/wing-phase fields so those use deterministic approximations;
  discrete posture changes are not time-eased.
- Bounded per-cell aggregated ecological impacts; no per-animal terrain/SDF
  deformation; vegetation placement is updated on scene regeneration, not by
  wildlife directly.
- Aggregate cohorts preserve count/biomass/age distribution/mean needs but
  reconstruct individual identity/position deterministically on expansion.
- Procedural analytic-SDF capsule/ellipsoid rendering (no skeletal meshes/
  skinning/muscle/fur-feather microtextures); far LOD and aggregate markers
  are compact approximations. Task 02 corrects material palettes, growth
  scale, small-species dimensional distortion, cache signatures and flag
  semantics; Task 03 adds explicit species anatomy schemas and reusable
  analytic SDF builders for all 13 catalogue species (branching antlers,
  boar tusks/wedge snout, hare hind limbs/feet, bird beaks/feathers/talons/
  webbed feet, hedgehog bounded spines, splayed lizard/long tail, frog compact
  body/hind limbs/webbing, six-legged/four-winged bumblebee with yellow/black
  segmentation). Articulated gait/IK/skeletal animation, muscle/soft-tissue
  dynamics, growth morphology, microtexture patterns, new species and
  persistent custom anatomy overrides remain future work; custom profile ids
  use the sanitized generic fallback honoring explicit visual flags.
- Phase 7 geological material formation remains absent.
- Future: richer species/catalogue editing, seasonal vegetation regrowth
  feedback tuning, multi-region migration routing over real hydrology/roads,
  GPU-instanced skinned animals when a dedicated renderer budget exists, and
  calibrated ecological scenario presets.
