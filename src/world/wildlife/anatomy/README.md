# `src/world/wildlife/anatomy/`

Vulkan-free, renderer-independent data schema for species-specific wildlife
anatomy (Task 03) and explicit per-species gait profiles (Task 04). Definitions
are declarative normalized data; they never emit GPU primitives directly. The renderer-side
[`WildlifeAnatomyBuilder`](../../../render/passes/wildlife/anatomy/README.md)
consumes a `WildlifeSpeciesAnatomy` and emits existing 192 B
`DynamicSdfBodyGpu` capsule/ellipsoid records. Schema and simulation profiles
remain separate (`WildlifeSpeciesProfile` is untouched; persistence does not
serialize anatomy).

**API reference:** [API.md](API.md)  
**Builder:** [`src/render/passes/wildlife/anatomy/README.md`](../../../render/passes/wildlife/anatomy/README.md)  
**Parent module:** [`src/world/wildlife/README.md`](../README.md)

## Coordinate and material conventions

- Positions/centers use normalized anatomical coordinates: `x` forward in body
  lengths `L`, `y` up in body heights `H`, `z` lateral in body lengths `L`.
  Radii/radii components are normalized `(L, H, L)` ellipsoid semi-axes;
  capsule radii and lengths are normalized to `L`. The builder multiplies by
  sanitized scaled `bodyLengthMeters`/`bodyHeightMeters` and applies the
  animal world transform.
- Every emitted part names an explicit `WildlifePaletteSlot`
  (`Body=0`/`Secondary=1`/`Accent=2`). No human `CharacterMaterialStyle` is
  interpreted for wildlife.
- `lodMask` bits (`kWildlifeLodNearBit=1`, `kWildlifeLodMidBit=2`,
  `kWildlifeLodFarBit=4`) select per-part LOD visibility; repeated features
  carry bounded near/mid/far counts. Array capacities live in
  `WildlifeAnatomyLimits.hpp` (torso/head parts, chains, limb pairs/nodes, wing
  pairs/feathers, antler tines, tail feathers/lobes, spine arrays, antenna
  segments, tusk nodes, insect stripes, foot toes).
- `WildlifeSpeciesAnatomy::sanitize()` clamps/repairs dimensions, counts,
  palette slots, LOD masks and topology (invalid chains/limbs disabled, never
  malformed); `contentHash()` explicitly hashes every active geometry/material/
  LOD field for deterministic pose-cache invalidation.

## Files

| File | Role |
|---|---|
| `WildlifeAnatomyLimits.hpp` | Fixed-capacity array limits and LOD mask bit constants. |
| `WildlifeBeakKind.hpp` | Reusable beak recipe kind (`Tapered`, `FlatBill`, `Hooked`). |
| `WildlifeFootKind.hpp` | Reusable extremity kind (`None`, `Paw`, `Hoof`, `Clawed`, `Webbed`, `Talon`). |
| `WildlifeLimbPairId.hpp` | Stable semantic limb pair identity (`Fore`, `Mid`, `Hind`, `Fourth`). |
| `WildlifeWingKind.hpp` | Wing construction kind (`BirdFeathered`, `InsectMembrane`). |
| `WildlifeEllipsoidPart.hpp` | Normalized ellipsoid body/head part descriptor (center, radii, Euler degrees, palette slot, LOD mask). |
| `WildlifeTaperedNode.hpp` | Tapered capsule-chain control point (position, radius). |
| `WildlifeTaperedChain.hpp` | Connected tapered capsule chain (fixed node array, palette, LOD mask, optional joint spheres). |
| `WildlifeMuzzleSpec.hpp` | Parametric snout/muzzle (base/tip taper, rounded tip, optional jaw/nose). |
| `WildlifeBeakSpec.hpp` | Parametric bird beak (kind, base/direction/dimensions, hook drop, upper/lower/tip slots). |
| `WildlifeJawSpec.hpp` | Lower jaw / mouth placement ellipsoid descriptor. |
| `WildlifeEyeSpec.hpp` | Mirrored eye pair descriptor (normalized center/radii, palette, compound flag). |
| `WildlifeEarSpec.hpp` | Mirrored pinna descriptor (base, length/width/thickness, outward/sweep/pointed, inner detail). |
| `WildlifeAntennaSpec.hpp` | Mirrored multi-segment antenna descriptor (angles, length/radii, palette). |
| `WildlifeTuskSpec.hpp` | Mirrored jaw/muzzle tusk chain descriptor (never cranial top-of-skull). |
| `WildlifeAntlerTine.hpp` | Antler tine attach fraction, tip point and base radius. |
| `WildlifeAntlerSpec.hpp` | Mirrored branching antler recipe (beam chain, bounded tines, near/mid/far tine counts). |
| `WildlifeHornSpec.hpp` | Mirrored curved horn chain descriptor. |
| `WildlifeFootSpec.hpp` | Foot/extremity descriptor (kind, dimensions, toes, claws, webbing, yaw, palette, LOD). |
| `WildlifeLimbPairSpec.hpp` | Explicit mirrored limb pair (semantic id, node chain, palette, LOD, joints, flight tuck, gait phase/swing, foot). |
| `WildlifeWingSpec.hpp` | Mirrored wing pair with explicit folded/extended geometry, feather/membrane counts and palette slots. |
| `WildlifeTailSpec.hpp` | Multi-segment tail chain plus bushy lobes, tip and feathered fan descriptor. |
| `WildlifeSpineSpec.hpp` | Bounded deterministic dorsal spine array descriptor (region ellipsoid, forward cutoff, near/mid/far counts, spine dimensions). |
| `WildlifeInsectBodySpec.hpp` | Three-region insect head/thorax/abdomen plus bounded geometric stripe segmentation. |
| `WildlifeGaitFamily.hpp` | Explicit Task 04 procedural gait-family enum (`Idle`, `QuadrupedWalk/Trot/Gallop`, `HareBound`, `FrogHop`, `BirdWalk`, `DuckWaddle`, `RaptorWalk`, `ReptileUndulation`, `InsectTripod`, `Flight`) and names. |
| `WildlifeGaitMode.hpp` | One bounded species gait mode: speed range, cycle seconds, per-limb-pair phase/stance/stride/lift, body bob/pitch/roll/sway/crouch/shoulder response, lateral undulation, neck/head stabilisation, tail wave response, ear/antenna/abdomen secondary and wing flap/frequency/lag/4-wing pair offsets. |
| `WildlifeGaitProfile.hpp/.cpp` | Species gait profile: bounded `modes` array (capacity `kWildlifeMaxGaitModes=4`), transition width, per-species body/hip/knee/ankle/neck/head/tail/wing/antenna rotation limits, `sanitize()` repair and explicit-field `contentHash()`. Embedded in `WildlifeSpeciesAnatomy::gait`; never mutates rest descriptors. |
| `WildlifeSpeciesAnatomy.hpp/.cpp` | Complete species anatomy schema (rest pose) plus embedded `WildlifeGaitProfile gait`, `sanitize()` validation/repair and deterministic explicit-field `contentHash()` (includes gait). |
| `WildlifeSpeciesAnatomyCatalog.hpp/.cpp` | Immutable 13-species explicit anatomy + gait-profile catalogue (`red_deer` … `bumblebee`), id lookup, generic custom-profile fallback (with a default generic quadruped + flight gait), profile flag overlay and `resolveWildlifeSpeciesAnatomy()`. |

## Species catalogue and profile integration

`defaultWildlifeSpeciesAnatomies()` owns one explicit sanitized definition per
default catalogue species; `defaultWildlifeSpeciesAnatomyById()` is the stable
id lookup. `resolveWildlifeSpeciesAnatomy(profile, override)` resolves the
definition, applies the profile's explicit presence flags (`hasEars`,
`hasTail`, `hasAntlers`, `hasHorns`, `hasWings`) without changing profile
dimensions/traits/palette/simulation, injects generic flagged structures only
when a custom/overridden profile enables a feature its base definition lacks,
sanitizes, and returns a value whose `contentHash()` feeds the renderer pose
cache. An optional explicit `WildlifeSpeciesAnatomy` override pointer supports
tests/tools (anatomy edits invalidate cached animals without changing animal
identity). Unknown/custom profile ids receive a generic fallback schema built
from the same descriptor vocabulary; no species-category biped/quadruped
shortcut is used.

## Per-species explicit anatomy summary

| Species | Explicit structures |
|---|---|
| `red_deer` | Multi-part torso/neck/deer head, narrow muzzle/jaw/nose, eyes, leaf ears, 4-tine branching antlers (mirrored beam + tines), 4 jointed legs with cloven hooves, short tail with dark tip. |
| `roe_deer` | Compact deer proportions (not uniform red deer scale), shorter/fewer-tine antlers (2 tines), large ears, slender muzzle, hooves, short tail. |
| `wild_boar` | Low barrel torso + shoulder hump/belly/rump, thick neck, wedge snout with flat nose disc and lower jaw, two upward-curving ivory tusks at jaw/muzzle, upright pointed ears, stout legs and hooves, short tufted tail. |
| `european_hare` | Compact rounded torso, long upright leaf ears, lagomorph muzzle/nose, powerful enlarged hind thighs and long hind feet, smaller forelegs/feet, short bob tail. |
| `gray_wolf` | Canid chest/barrel/rump/shoulder, long tapered muzzle/jaw/nose, upright pointed ears, eyes, 4 jointed paws with toes, bushy multi-segment tail with dark tip. |
| `red_fox` | Slender torso/chest, narrow pointed muzzle, large triangular ears, slender limbs/small paws, long fuller bushy tail with white accent tip. |
| `pheasant` | Bird chest/body, arched green neck/head, tapered beak with wattle patch, eyes, one pair of clawed legs/toes, folded feathered wings, long layered tail feather fan. |
| `mallard_duck` | Broad duck body, upright neck/green head, broad flat bill, one pair set-back webbed feet, feathered wings with accent tips, short upcurled tail feathers. |
| `common_hawk` | Raptor chest/back/breast, head, hooked beak with cere, yellow eyes, one pair talon legs with claws, broad feathered wings, fanned tail feathers. |
| `hedgehog` | Compact rounded body, pale head/pointed snout, eyes/small ears, four short legs/small feet, and a bounded deterministic dorsal array (52 near / 20 mid / 6 far) of tapered quills clipped ahead of eyes/snout/feet. |
| `common_lizard` | Elongated multi-segment trunk/dorsal stripe, wedge snout/jaw, eyes, four laterally splayed clawed limbs with splayed toes/claws, long continuous multi-segment tapering reptilian tail. |
| `common_frog` | Compact broad tailless body, broad head/snout, lower jaw/mouth line, prominent dorsal eyes, short forelimbs and powerful folded hind limbs with large webbed rear feet. |
| `bumblebee` | Three tagmata (head/thorax/abdomen) with three black abdominal stripe bands over yellow body, compound eyes, two antennae, six legs in three explicit semantic pairs, four membrane wings in two distinct anatomical pairs (folded/extended configs). |

## Task 04 explicit gait profiles

Each catalogue anatomy embeds a sanitized `WildlifeGaitProfile gait` with
explicit modes and per-species limits:
- `red_deer`: `QuadrupedWalk` (lateral sequence), `QuadrupedTrot` (diagonal),
  `QuadrupedGallop` (asymmetric rotary); `roe_deer`: lighter/shorter
  `QuadrupedWalk`/`QuadrupedTrot` with restrained tail/head;
- `wild_boar`: low/heavy `QuadrupedWalk`/`QuadrupedTrot` with strong shoulder
  dip and short vertical bob/lift; `european_hare`: compact `QuadrupedWalk` →
  hind-powered `HareBound`; `gray_wolf`: diagonal canid
  `QuadrupedWalk`/`QuadrupedTrot` + `QuadrupedGallop`; `red_fox`: lighter,
  smaller-stride diagonal/gallop gait with stronger bushy-tail response;
- `pheasant`: `BirdWalk` + independent folded/extended feathered `Flight`;
  `mallard_duck`: `DuckWaddle` (body roll/lateral sway, webbed foot) +
  `Flight`; `common_hawk`: `RaptorWalk` (zero waddle roll) + `Flight`;
- `hedgehog`: restrained short-limb `QuadrupedWalk`/`QuadrupedTrot`;
  `common_lizard`: splayed `ReptileUndulation` with lateral torso wave,
  stable head and delayed damped tail; `common_frog`: crouch/short forelimb
  `FrogHop` + hind-powered hop with torso compression and no tail;
  `bumblebee`: alternating three-pair `InsectTripod` (opposite tripods) +
  faster four-wing `Flight` with distinct fore/hind phase/amplitude.

The procedural pose solver in `src/world/wildlife/pose/` consumes these
profiles; `WildlifeGaitProfile::sanitize()` repairs malformed fields and
`contentHash()` participates in anatomy `contentHash()`.

## LOD, budgets and numerical notes

Near/mid/far counts are bounded per descriptor: torso/neck/head/muzzle,
appendages, explicit limb segments/joints/feet (near full feet/toes/claws,
mid simplified feet, far single tapered limb capsule), feathers (near/mid/far
counts; far retains minimal fan/flight silhouette), antler tines
(`tineCount`/`midTines`/`farTines`), spines (`countNear/Mid/Far`), insect
stripes (`stripeCountNear/Mid/Far`). No per-primitive heap allocation occurs
during a build; all schema arrays are fixed capacity and builder output is the
reused CPU body vector. Record size (`192 B`), primitive types
(`kCapsule=8`/`kEllipsoid=9`) and `kDynamicSdfMaxBodies=2048` are unchanged.
See the Task 03 report/evidence for measured per-species/LOD counts, bytes,
worst-case occupancy, timing and captures.
