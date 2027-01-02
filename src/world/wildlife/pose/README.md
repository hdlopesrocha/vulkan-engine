# `src/world/wildlife/pose/`

Vulkan-free, renderer-independent Task 04 CPU procedural articulation and
species gait layer between the immutable render snapshot and the analytic SDF
builder:

`WildlifeRenderAnimal → WildlifePoseInput → WildlifeGaitController → WildlifeArticulatedPose → WildlifeAnatomyBuilder → DynamicSdfBodyGpu`

It is a bounded hierarchical procedural pose solver, **not** a skeletal/
triangle mesh, skinning system, physics engine or renderer-side simulation. It
never owns mutable renderer/simulation state, never allocates GPU resources
per animal, never increases the 192 B `DynamicSdfBodyGpu` record or the shared
`kDynamicSdfMaxBodies=2048` budget, and never mutates the default species
anatomy catalogue.

**API reference:** [API.md](API.md)  
**Anatomy/gait schema:** [`src/world/wildlife/anatomy/README.md`](../anatomy/README.md)  
**Builder integration:** [`src/render/passes/wildlife/anatomy/README.md`](../../../../render/passes/wildlife/anatomy/README.md)

## Files

| File | Role |
|---|---|
| `WildlifePoseLimits.hpp` | Fixed bounds (`kWildlifePoseMaxJoints=80`, `kWildlifePoseMaxActiveModes=2`, wing/ear side counts). |
| `WildlifeTransform.hpp/.cpp` | Rigid local-metre transform (`rotation`, `translation`) with compose/inverse/around-pivot helpers. |
| `WildlifeJointRole.hpp` | Stable semantic joint roles (root, torso, neck, head, muzzle, jaw, beak, eye, ear, antenna, tusk, antler, horn, limb, foot, tail, wing, wing feather, spine, insect thorax/abdomen). |
| `WildlifeJoint.hpp` | Bounded joint: semantic role + limb id/pair/segment/side identity, parent index, rest pivot, local/world rotation-translation, per-axis Euler limits. |
| `WildlifeFootPose.hpp` | Per-foot stance/swing/contact state, stance fraction, swing progress, lift, stride, posed position, support-plane point and foot orientation. |
| `WildlifeLimbPose.hpp` | Posed limb node chain (length-preserving) with contact-solved flag and semantic pair/side. |
| `WildlifeWingPose.hpp` | Posed wing root/mid/tip points, extension 0..1, flap angle and rest-direction rotation for feather/membrane attachment. |
| `WildlifeTailPose.hpp` | Posed tail chain nodes, per-segment rotations and tip rigid transform (drives bushy lobes/tip/feather fan). |
| `WildlifePoseInput.hpp/.cpp` | Motion extraction from `WildlifeRenderAnimal` + profile + anatomy + LOD: sanitized dimensions/speeds/heading/ground normal, behaviour flags, speed normalization, smooth gait/flight weights, legacy Task 03 fallback inputs. |
| `WildlifeGaitSelection.hpp` | Result of gait selection: up to two active mode/family/weight entries, idle weight, flight mode/weight, normalized phase/cycle fraction. |
| `WildlifeGaitController.hpp/.cpp` | Deterministic smooth speed-range mode blending (`smoothstep`, normalized weights), explicit species family selection and flight selection. |
| `WildlifeArticulatedPose.hpp/.cpp` | Complete bounded pose value passed to the builder: posed group transforms, neck points, limb/foot/wing/tail/insect/spine data, joint array, diagnostic selection/transition metadata, explicit-field effective `cacheHash()`. |
| `WildlifePoseSolveStats.hpp` | Bounded per-solve diagnostics counters (ground queries/success/fail/duplicates, terrain/planar/mid-tangent contacts, invalid/unreachable targets, solver iterations, joint clamps/violations, max segment error). |
| `WildlifePoseSolver.hpp/.cpp` | Hierarchical solver: root/torso bob-pitch-roll-sway-shoulder, lateral undulation, neck/head stabilisation and grazing/alert posture, rigid head children, ear/antenna secondary, tail delayed/damped wave, stance/swing foot-cycle solver with optional read-only terrain ground provider (or Task 04 planar fallback), bounded multi-segment limb solver (analytic 2-bone for 3-node vertebrate chains; bounded FABRIK + joint-limit/bend-plane for 4/5-node and insect chains), support adaptation, wing fold/extend/flap/4-wing bee, joint hierarchy population, LOD simplification and pose blending with length re-projection. |

## Hierarchy and attachment

Every active pose contains a bounded joint array rooted at `Root` with parent
indexes and local/world transforms (`world = parent.world * local`). Torso
sections, neck chain, head, muzzle/jaw/beak/eyes/ears/antennae/tusks/antlers/
horns, limb segments/foot, tail chain/tip, wing root/mid/tip/feather group,
insect thorax/abdomen and hedgehog spine group are semantic children of their
anatomical parents. Head-attached features share the head rigid transform;
ears/antennae add local secondary rotations relative to the head; tail lobes,
tip and feathers derive from posed tail nodes; wing feathers/membranes attach
along posed wing arm points and rotate with the wing root; hedgehog spines are
a rigid group child of the nearest torso transform. Rest pose detection returns
`active=false`, so the builder executes the exact Task 03 legacy path and
idle/resting/sleeping geometry remains byte-identical.

## Gait, stance/swing and ground contact

Each species has an explicit `WildlifeGaitProfile` embedded in
`WildlifeSpeciesAnatomy::gait` (all 13 default species authored in the
catalogue; no species-category shortcut). Modes blend with normalized
smoothstep speed memberships and deterministic mode ordering; flight weight
derives deterministically from altitude/escaping and can blend against ground
modes and idle.

The reusable foot-cycle solver gives each limb a phase offset (per explicit
limb pair + side), stance fraction and stride. During stance the foot follows a
support trajectory opposite the body's world advance (`speed * cycleSeconds *
stanceFraction`) when within reach, keeping the world contact coordinate
constant; swing uses a smooth bounded `sin²(πs)` lift, smooth forward transfer,
species swing foot pitch and zero lift/pitch at boundaries. With no ground
provider this is the explicit Task 04 planar support-plane fallback (world
`groundNormal`/`heading`/`elevation` applied by the existing world transform).
With a read-only `WildlifeGroundProvider` injected (see
`../ground/README.md`), Near LOD queries actual world ground per foot, plants
stance at sampled world contact/normal, keeps swing non-contact until a valid
traversable landing is confirmed, and reports invalid/out-of-bounds/steep/
unreachable targets explicitly; Mid uses one shared real tangent sample per
solve. Bounded multi-segment solving replaces the Task 04 rigid distal
extension for all 4/5-node and insect chains (3-node vertebrate chains keep
analytic two-bone): segment lengths and hip/knee limits are enforced, bend
side is preserved by rest-plane reflection and unreachable/degenerate chains
clamp/fall back finitely without stretching.

## Body, head, tail, wings and transitions

Body bob/crouch/shoulder response, torso pitch/roll/lateral sway and lizard
per-torso-part lateral undulation are deterministic phase functions. Neck and
head add oscillation, head-stabilisation counter-rotation (pitch/yaw/roll) and
static grazing/alert posture; ear/antenna secondary rotations are restrained
and head-attached. The tail wave is delayed and damped per segment (lateral
pitch fraction per species), attached to the rear torso. Wings use Task 03
folded/extended geometry: folded on ordinary walking, extended and flapped in
flight with species amplitude/frequency, tip lag and bee fore/hind wing pair
phase/amplitude offsets preserving four distinct membrane wings. Wing phase is
derived deterministically from `locomotionPhase * wingFrequencyScale` because
the snapshot has no explicit wing phase field.

Continuous transitions (idle↔walk/fast gait, ground↔flight, landing wing
partial fold) are smooth deterministic functions of speed, altitude and
phase. Discrete grazing/alert posture uses static weights because the snapshot
contains no previous-behaviour/elapsed-transition state; no hidden mutable
renderer state is introduced. Documented as a deterministic approximation.

## LOD and cache

- **Near**: full articulated gait, stance/swing contact IK, torso/head/tail/
  wing/ear/antenna secondary and joint hierarchy.
- **Mid**: reduced secondary amplitudes (0.65×), same contact solve and
  species gait silhouette.
- **Far**: no per-foot contact solve; rigid bounded limb swing around the limb
  root, reduced secondary (0.35×), body/tail/wing silhouette retained.
- **Off-screen/capped**: renderer culls before pose extraction/solve; aggregate
  markers never evaluate a pose.

`WildlifeArticulatedPose::cacheHash()` hashes effective local/world group
transforms, joint transforms, limb nodes, foot support/contact state, wing/tail
transforms and legacy fallback flags explicitly (no padding bytes). The
renderer uses a raw-input fast-path signature for unchanged snapshot inputs and
re-solves the cheap pose to compare the effective hash when raw inputs change,
so stationary idle phase noise still reuses cached bodies while any effective
gait/contact/wing change invalidates.


## Task 05 terrain-conforming locomotion and full limb chains

`WildlifePoseSolver::solve(..., const WildlifeGroundProvider* groundProvider = nullptr, WildlifePoseSolveStats* stats = nullptr)`
adds optional read-only ground sampling without depending on Octree, LocalScene,
renderer or Vulkan. With `groundProvider == nullptr` the exact Task 04 planar
support-plane behavior is preserved (planar contacts, ≥2-segment analytic
distal approximation and idle/rest byte-identical legacy path). With a
provider and grounded Near/Mid LOD:

- each foot derives its desired stance/swing target from the explicit gait
  profile, transforms it to world via the animal root frame, queries the
  ground provider once per foot per accumulated pose mode (shared per-solve
  query cache deduplicates identical X/Z), transforms the real surface point
  and normal back local, orients the foot with the local ground normal plus
  species rest yaw and solves the limb to the confirmed contact; swing stays
  non-contact with a continuous take-off→landing path and only enters contact
  when a valid traversable surface is confirmed; invalid/out-of-bounds/steep
  samples remain explicit (no fabricated zero height/normal/contact);
- stance contact is planted at the sampled world contact (world X/Z locked
  while the body advances), independent feet can have different elevations
  and normals, and small surface changes update contacts continuously/bounded
  by limb reach; snapshots contain no previous-foot history, so temporal
  smoothing is a deterministic bounded reach clamp rather than hidden state;
- 4/5-node vertebrate chains (3/4 segments) and all insect legs use a bounded
  deterministic FABRIK + multi-pass joint-limit (hip/knee interior angle)
  and rest-bend-plane projection solver (fixed maximum iterations with
  deterministic convergence exit), preserving segment lengths exactly,
  rejecting unreachable targets without stretching, preserving the parent
  torso attachment and species knee bend side; 3-node vertebrate chains keep
  the analytic two-bone solve (regression); degenerate/near-collinear chains
  fall back finitely; no heap allocation per animal/limb;
- support adaptation gathers valid stance contacts (including Mid tangent
  samples) and derives bounded restrained torso pitch/roll/elevation plus
  head stabilisation through the existing profile limits; partial support
  (one missing/invalid sample) remains stable, zero contacts disables
  adaptation, and hop/flight mode uses existing gait/flight state instead of
  artificial four-foot support;
- LOD: Near direct per-foot queries (up to 2 blended poses × limb count);
  Mid one shared root tangent-plane query per pose solve applied to all feet
  (measured meaningful slope/cross-slope adaptation with reduced queries);
  Far, flight, culled and aggregate animals issue zero queries.
- Diagnostic counters in `WildlifePoseSolveStats`/`WildlifeRenderer::Stats`
  separate real terrain contacts (`terrainContact`, direct vs Mid tangent)
  from Task 04 planar contacts; verbose logging is gated by
  `VULKAN_WILDLIFE_GROUND_DIAGNOSTICS=1`.

## Limitations

No skeletal/triangle mesh, skinning, muscle/soft tissue or physics simulation.
Terrain contact is only active when a read-only provider is injected; scenes
without a valid provider keep documented Task 04 planar fallback. The snapshot
lacks previous-foot/elapsed-transition state, so no hidden temporal smoothing
or stateful planting is kept: identical inputs/samples give identical poses,
and a provider surface change updates contacts bounded by reach/limits. SDF
octree providers have resolution/scan-search limits and reject ceilings;
steep surfaces (>56.6° from vertical) are not claimed traversable and
cliffs/walls/climbing are not supported. Mid LOD uses one shared tangent-plane
sample, not per-foot detail. The Task 04 rigid distal extension is replaced by the bounded multi-segment
solver for all supported chains (terrain and planar fallback); provider-free
planar scenes still use the Task 04 support-plane targets. See Task 04 and Task
05 reports/evidence for measurements, captures and limitations.
