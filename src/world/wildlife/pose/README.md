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
| `WildlifePoseSolver.hpp/.cpp` | Hierarchical solver: root/torso bob-pitch-roll-sway-shoulder, lateral undulation, neck/head stabilisation and grazing/alert posture, rigid head children, ear/antenna secondary, tail delayed/damped wave, stance/swing foot-cycle solver with plane support, 2-bone analytic limb solver (distal rigid-chain approximation for >2 segments), wing fold/extend/flap/4-wing bee, joint hierarchy population, LOD simplification and pose blending with length re-projection. |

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
linear support-plane trajectory opposite the body's world advance
(`speed * cycleSeconds * stanceFraction`) when within reach, keeping the world
contact coordinate constant; swing uses a smooth bounded `sin²(πs)` lift,
smooth forward transfer, species swing foot pitch and zero lift/pitch at
boundaries. Support is a plane in animal-local ground coordinates (world
`groundNormal`/`heading`/`elevation` applied by the existing world transform);
there are **no per-foot terrain height queries** and this is plane-based foot
contact, not terrain-following IK. Stride is reach-clamped so the analytic
2-bone solver never singularizes; limb segment lengths and hip/knee limits are
enforced, and unreachable/degenerate chains fall back finitely. For limbs with
more than two segments, the first two segments are solved analytically and the
distal chain is a rigid length-preserving extension of the parent-rotated rest
chain (documented bounded multi-segment approximation).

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

## Limitations

No skeletal/triangle mesh, skinning, muscle/soft tissue, physics simulation or
terrain-following foot queries; plane-based support only; snapshot lacks
explicit elapsed-time transition state and explicit wing phase (deterministic
derivations documented); >2-segment distal chains use the bounded rigid
approximation; reach-clamped stride means an extreme speed/cycle combination
can under-travel the support plane; discrete posture changes are not eased over
elapsed time. See Task 04 report/evidence for measurements, captures and
limitations.
