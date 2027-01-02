# `src/render/passes/wildlife/`

CPU-side wildlife renderer/batcher (Phase 15) integrated with the existing
shared dynamic-SDF body override (`OctreeRaymarchRenderer::
setDynamicSdfBodiesOverride`) and the existing `DynamicSdfBodyGpu` primitive
stream (`kCapsule`, `kEllipsoid`). It consumes an immutable
`WildlifeRenderSnapshot` and never owns or mutates simulation state.

**API reference:** [API.md](API.md)  
**Simulation module:** [`src/world/wildlife/README.md`](../../../world/wildlife/README.md)  
**Specification:** [`docs/specs/wildlife-ecosystem-simulation.md`](../../../../docs/specs/wildlife-ecosystem-simulation.md)

## Files

| File | Role |
|---|---|
| `WildlifeRenderer.hpp/.cpp` | `WildlifeRenderer`: culls snapshot animals against the camera frustum, computes distance/quality LOD (near full species anatomy, mid reduced appendage/feet/feather repeats, far compact species-specific multi-part silhouette; aggregate marker), sorts/stable-batches by non-aggregate/distance/id, resolves effective anatomy via `resolveWildlifeSpeciesAnatomy()` (optional per-species override pointer for tests/tools), extracts `WildlifePoseInput` and calls `WildlifeGaitController::select`/`WildlifePoseSolver::solve` for each visible non-aggregate animal before passing the bounded `WildlifeArticulatedPose` to `WildlifeAnatomyBuilder`, resolves per-part RGB palette slots (`resolvePaletteColor`), sizes all parts relative to species body scale with only the `1e-4 m` numerical SDF floor, caches body vectors by stable animal id + raw pose-input fast path/effective pose hash/profile/anatomy-content-hash/LOD/aggregate signature, reuses unchanged poses byte-identically, caps shared body records, and exposes per-frame stats including `poseSolves` and cache-memory diagnostics. |
| `anatomy/WildlifeAnatomyBuilder.hpp/.cpp` | Dedicated reusable CPU analytic SDF builder layer (Task 03+04): ellipsoid parts, tapered capsule segments/chains, mirrored pairs, muzzles/beaks/jaws, eyes/ears/antennae/tusks, multi-segment branching antlers/horns, explicit limb sets with feet/toes/claws/hooves/webbing/talons, folded/extended feathered and membrane wing pairs, multi-segment/bushy/feathered-fan tails, deterministic bounded dorsal spines, three-region/striped insect bodies, context/stats structs; applies an optional `WildlifeArticulatedPose` (posed head/torso/limb/foot/wing/tail/insect/spine transforms) or exact Task 03 legacy rest fallback; emits only existing 192 B `DynamicSdfBodyGpu` capsule/ellipsoid records with conservative tight AABBs. See `anatomy/README.md`/`anatomy/API.md`. |

## Rendering path and batching

- **No new GPU resource/pass:** the renderer writes only `DynamicSdfBodyGpu`
  records into a reusable CPU vector owned by `MyApp`; the existing
  `OctreeRaymarchRenderer::uploadDynamicSdf()` uploads the shared body buffer.
  `MyApp` selects the wildlife override only when no brick-text or human
  character override is active.
- **Wildlife material palette:** profile `bodyColor`/`secondaryColor`/
  `accentColor` resolve to `WildlifePaletteSlot::Body/Secondary/Accent`
  (`WildlifePaletteSlot.hpp`) per descriptor: torso/limb/feather/insect/bird
  body regions choose Body/Secondary/Accent intentionally (for example deer
  body brown/neck+head cream/ears+antlers+hooves accent, boar tusks accent
  ivory, bee yellow body with black head/stripes/legs and cream membrane
  wings, birds beaks/webbed feet/talons accent or body-distinct, lizard dorsal
  stripe secondary, frog jaw secondary/eyes accent), and aggregate markers use
  body colour. The existing
  192 B `DynamicSdfBodyGpu` record carries the resolved RGB in `home.xyz`,
  marker `home.w = 1.0`, slot in `meta.y` and neutral wildlife style `63` in `meta.z` for
  `kCapsule`/`kEllipsoid`; human/insect records keep `home.w = 0` and their
  existing region/style semantics (`DynamicSdfRecord.hpp`,
  `RaymarchDynamicSdf.glsl`; the full albedo path uses branchless
  `mix(styleAlbedo, home.xyz, home.w)` and the compact water path checks the
  marker). No new GPU
  allocation, pass or pipeline is created; the palette flows through the same
  dynamic shading, shadow, GI and water albedo paths.
- **Task 04 articulation path:** each visible non-aggregate animal extracts a
  `WildlifePoseInput` from the immutable snapshot/profile/anatomy (no simulation
  state), selects explicit species gait modes/flight blend through
  `WildlifeGaitController` and solves a bounded `WildlifeArticulatedPose`
  (`WildlifePoseSolver`) consumed by `WildlifeAnatomyBuilder`. Culled,
  capped and aggregate animals skip pose solving; idle/rest/sleep zero-speed
  poses are inactive and execute the exact Task 03 legacy builder path
  byte-identically. Near solves full contact/secondary, mid reduces secondary
  amplitudes while preserving species gait/contact, far skips per-foot contact
  solve for a bounded rigid swing silhouette.
- **Batching/caching:** visible animals are ordered non-aggregate first by
  distance then stable id; unchanged `(id, raw pose-input signature, effective
  pose signature, LOD)` bodies are reused from a bounded pose cache. The
  effective signature includes aggregate flag/count, world placement inputs,
  all profile geometry/material/flag/run-speed inputs, resolved anatomy
  deterministic `contentHash()` (including explicit gait profile) and
  `WildlifeArticulatedPose::cacheHash()` covering gait selection/phase/
  transitions, joint transforms, foot support/contact states, body/head/tail/
  wing/antenna transforms and legacy rest flags (no padding hashes). Unchanged
  raw inputs reuse without re-solving; changed raw inputs re-solve the cheap
  pose and compare the effective hash so irrelevant stationary phase noise
  still reuses, while effective gait/contact/wing/anatomy/LOD/profile edits
  rebuild affected bodies; output is capped by `snapshot.maxRenderBodies()`.
- **LOD/quality:** `renderQuality = 2` uses near (full explicit species
  anatomy: all appendages, feet/toes/claws/hooves/webbing, feathers/spines/
  tines), mid (reduced repeated feathers/spines/stripes/antler tines, simplified
  feet/joints, preserved body plan/beaks/main appendages) and far (compact
  species-specific multi-part silhouette preserving body-plan differences,
  minimal wings/beaks/tusks/antlers/spines/tails; never a generic 2-primitive
  animal); `renderQuality = 1` disables near-only detail; `renderQuality = 0`
  forces far-field LOD. Distances come from
  `nearLodDistanceMeters`/`farLodDistanceMeters`. Per-species counts near/mid/
  far are measured in the Task 03 report/evidence (near 28--91, mid 22--48,
  far 9--18 primitives; 13-species near overview 749 bodies = 143,808 B,
  36.6% of the unchanged 2048-record/393,216 B shared cap).
- **Aggregates:** cohort/statistical snapshot entries render as one scaled
  ellipsoid marker sized monotonically by aggregate count
  (`0.8 + 0.35*(sqrt(count)-1)` relative factor, no absolute-metre floor),
  preserving stable high-bit ids; they are never authoritative simulation
  state.
- **Geometry scale/bounds:** schema coordinates/radii are normalized to
  species body length/height/scale; only the `1e-4` numerical SDF guard bounds
  radii/limb lengths (no absolute minimums). Ellipsoid/capsule AABBs use tight
  rotated support/endpoint-sphere extents plus 2% relative/`1e-5 m` numerical
  pad, conservatively containing the actual transformed analytic geometry
  (tested for rotated ellipsoids, tapered capsules, chains/antlers/wings/tails/
  extremities).
- **Simulation-driven animation (Task 04):** locomotion phase advances only
  while the simulation reports non-zero speed; stationary/resting/sleeping
  animals do not run a gait cycle; species gait profiles drive foot
  stance/swing support-plane contact, joint-limited 2-bone leg IK, body/torso
  pitch-roll-bob-shoulder response, head/neck stabilisation, delayed/damped
  tail waves, ear/antenna secondary, hedgehog spine group following torso, and
  folded/extended articulated wingbeats (four wings for bee). Grazing/browsing/
  drinking and alert behaviours drive articulated neck/head posture; flying
  species use altitude/wings; ground normal aligns the body to terrain. All
  articulation is CPU-side and rendered through the unchanged 192 B
  capsule/ellipsoid record path.

## Limitations

Procedural primitive bodies are a stylized analytic-SDF approximation, not
skeletal skinned meshes: Task 04 articulation is a bounded hierarchical
procedural pose layer (no skeletal/triangle mesh, skinning, muscle/soft-tissue
or physics); footprint support is plane-based (snapshot `groundNormal`/
`elevation`, no per-foot terrain height queries or terrain-following IK);
snapshot lacks elapsed transition state and explicit wing phase, so those use
documented deterministic derivations; `>2`-segment distal limb chains use a
bounded rigid extension approximation; beaks/tusks/feathers/spines remain
capsule/ellipsoid constructions; far LOD is a compact silhouette with rigid
limb swing (no foot contact solve); aggregate markers are single representative
bodies; camera LOD/frustum is unchanged from Task 01/02; AMD Radeon 680M
integration uses the existing shared body budget (max 2048 records). See the
Task 03/04 reports for per-species budget/perf measurements and limitations.


Task 05 additions: `WildlifeRenderer::build(..., const std::vector<WildlifeSpeciesAnatomy>* anatomyOverrides = nullptr, const WildlifeGroundProvider* groundProvider = nullptr)` injects an optional read-only ground provider into the pose solver and includes provider surface identity/revision plus terrain contact state in raw/effective cache signatures; cache reuse/invalidation, per-LOD query counts, real terrain vs planar contacts, invalid/unreachable targets, solver iterations/limit diagnostics and segment-length errors are exposed in `Stats`. Provider-free builds preserve the Task 04 planar behavior and idle/rest byte-identical output.
