# `src/render/passes/wildlife/anatomy/`

Reusable CPU analytic SDF construction layer for the Task 03 wildlife anatomy
schema and Task 04 articulated pose output. It consumes declarative
`WildlifeSpeciesAnatomy` data (see
[`src/world/wildlife/anatomy/README.md`](../../../../world/wildlife/anatomy/README.md))
plus an optional bounded `WildlifeArticulatedPose` (see
[`src/world/wildlife/pose/README.md`](../../../../world/wildlife/pose/README.md))
and emits the existing unchanged 192 B `DynamicSdfBodyGpu` `kCapsule`/
`kEllipsoid` records. It adds no GPU resource, pass, pipeline, binding, buffer,
shader primitive or per-animal allocation, and contains no per-species switch:
all species-specific construction is data-driven from schema descriptors. When
the pose pointer is null/inactive the builder executes the exact Task 03
legacy rest/static path (byte-identical idle/rest/resting geometry).

**API reference:** [API.md](API.md)  
**Schema:** [`src/world/wildlife/anatomy/README.md`](../../../../world/wildlife/anatomy/README.md)  
**Renderer:** [`src/render/passes/wildlife/README.md`](../README.md)

## Files

| File | Role |
|---|---|
| `WildlifeAnatomyBuildContext.hpp` | World transform, scaled `L`/`H`, seed, sanitized palette, LOD, legacy pose inputs (`resting`, `grazing`, `alert`, `flying`, `locomotionPhase`, `gaitAmplitude`) and optional `const WildlifeArticulatedPose* articulatedPose` for one build pass. |
| `WildlifeAnatomyBuildStats.hpp` | Per-build primitive accounting: total/ellipsoid/capsule, semantic category counts (torso/neck/head/muzzle/beak/jaw/eyes/ears/antennae/tusks/antlers/horns/limbs/feet/wings/wing feathers/tail/tail feathers/spines/insect), palette slot counts and skipped invalid count. |
| `WildlifeAnatomyBuilder.hpp/.cpp` | `WildlifeAnatomyBuilder`: reusable static operations (`build`, `addEllipsoid`, `addTaperedCapsule`, `buildEllipsoidParts`, `buildTaperedChain`, `buildMuzzle`, `buildBeak`, `buildJaw`, `buildEyes`, `buildEars`, `buildAntennae`, `buildTusks`, `buildLimbPair`, `buildFoot`, `buildAntlers`, `buildHorns`, `buildWingPair`, `buildTail`, `buildSpines`, `buildInsectBody`) with deterministic primitive ordering/seeds, numerical safety (`1e-4 m` SDF floor), tight conservative world AABBs, mirrored pairs, joint spheres, folded/extended wing configs, gait/rest/graze/alert/flight pose adjustments and bounded repeats. |

## Builder operations and invariants

- **Primitive emission:** all ellipsoid/capsule records carry the wildlife
  palette marker `home=(rgb,1)`, `meta.y=slot`, `meta.z=63` and
  `meta.w=kEllipsoid/kCapsule`; positions/rotations are finite normalized
  world transforms, radii/dimensions positive with only the `1e-4 m` numerical
  floor, and non-finite/degenerate input is skipped (`skippedInvalid`).
- **Conservative AABBs:** ellipsoid bounds use exact rotated support half
  extents per world axis plus 2% relative/`1e-5 m` pad; capsule bounds use the
  union of endpoint spheres per axis plus 2%/`1e-5 m` pad. Both conservatively
  contain the actual transformed analytic primitive and stay much tighter than
  a generic bounding sphere. Chains/antlers/wings/tails/extremities are
  emitted through these same emitters.
- **Mirrored pairs/chains:** ears, eyes, antennae, tusks, horns, antlers,
  limbs, wings and limb bones are emitted for both ±Z sides deterministically
  with mirrored positions/rotations and stable seeds. Multi-segment chains
  emit one tapered capsule per consecutive node (far LOD uses a compact
  single capsule). Antlers emit a polyline beam plus tines attached by arc
  fraction with per-LOD tine counts; horns/tusks are distinct chain builders.
- **Feet/extremities:** paw (pad + near toes), hoof (cloven near ellipsoids /
  single mid hoof), clawed (pad + toes + claws), webbed (broad flattened web +
  near toe/ridge dots), talon (pad + toes + curved claw capsules); far LOD
  omits feet and uses a single tapered limb capsule.
- **Beaks/muzzles:** tapered capsules/ellipsoids for muzzles with optional
  tip/jaw/nose; `Tapered` galliform beak (upper/lower capsules), `FlatBill`
  (flattened upper/lower ellipsoids), `Hooked` (curved upper chain + lower
  capsule).
- **Tails/appendages:** continuous chain capsules, oriented bushy ellipsoid
  lobes overlapping along the chain with bounded count, optional distinct tip
  ellipsoid, and multi-feather fan with bounded near/mid/far counts and
  layered palette/tip colors.
- **Wings:** `BirdFeathered` emits leading-edge arm capsules plus fan-spread
  flattened feather ellipsoids with explicit folded and extended geometries
  and feather count per LOD; `InsectMembrane` emits one oblique flattened
  membrane ellipsoid per wing (two pairs = four distinct wings). Only flight
  capability plus altitude/escape (`flying`) switches extended config and flap;
  wing presence itself follows `hasWings` via resolved schema.
- **Spines/insect segmentation:** dorsal spine arrays use deterministic
  golden-angle upper-hemisphere distribution over a bounded ellipsoid region
  with forward cutoff (eyes/snout clear), deterministic length variation and
  bounded near/mid/far counts; insect bodies emit head/thorax/abdomen plus
  bounded stripe ellipsoids alternating palette slots for yellow/black
  segmentation.
- **Determinism/pose:** primitive order and seeds depend only on schema
  descriptor order and `context.seed`; no allocation occurs beyond the reusable
  output vector. With an active `articulatedPose`, torso parts use posed
  per-section transforms, neck/head and all head-attached features (muzzle/
  beak/jaw/eyes/ears/antennae/tusks/antlers/horns) follow the posed head/neck
  hierarchy, limbs use posed node chains and foot support orientation, wings
  use posed root/mid/tip points and wing rotation for attached feathers/
  membranes, tail chain/lobes/tip/feathers follow posed tail nodes, insects
  use posed tagmata/stripes, and hedgehog quills follow the torso spine
  transform. With a null/inactive pose the exact Task 03 legacy path runs
  (resting lowers body/upper limbs, grazing/alert offset the head group/neck,
  walking applies deterministic phase/swing only while moving, flight tucks
  optional bird legs and extends/flaps wings).

## Verification

`tests/wildlife_anatomy_test.cpp` (runner
`scripts/test_wildlife_anatomy.sh`) covers schema validity/sanitize/hash,
semantic topology for all 13 species, bee 6-leg/4-wing emission, intentional
palette slots, rotated/repeated conservative AABBs, per-species LOD counts,
cache invalidation/reuse/determinism, and combined with
`tests/wildlife_ecosystem_test.cpp` and the Maximum frozen + supplementary
captures in the Task 03 report/evidence.
