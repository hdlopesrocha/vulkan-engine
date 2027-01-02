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
| `WildlifeRenderer.hpp/.cpp` | `WildlifeRenderer`: culls snapshot animals against the camera frustum, computes distance/quality LOD (near full pose, mid simplified, far single-body/aggregate marker), sorts/stable-batches by non-aggregate/distance/id, builds procedural animal primitives (torso, head/neck, ears/antlers/horns, tail, limbs with deterministic gait phase only while moving, wings/flapping when `hasWings`/`canFly`, resting/grazing/alert/flying/swimming poses), resolves per-part RGB palette slots (`resolvePaletteColor`), sizes all parts relative to species body scale with only numerical SDF epsilon, caches body vectors by stable animal id + complete pose/material/anatomy/aggregate signature, reuses unchanged poses, caps shared body records, and exposes per-frame stats. |

## Rendering path and batching

- **No new GPU resource/pass:** the renderer writes only `DynamicSdfBodyGpu`
  records into a reusable CPU vector owned by `MyApp`; the existing
  `OctreeRaymarchRenderer::uploadDynamicSdf()` uploads the shared body buffer.
  `MyApp` selects the wildlife override only when no brick-text or human
  character override is active.
- **Wildlife material palette:** profile `bodyColor`/`secondaryColor`/
  `accentColor` resolve to `WildlifePaletteSlot::Body/Secondary/Accent`
  (`WildlifePaletteSlot.hpp`): body torso/neck/legs, secondary head/tail/
  wings, accent ears/antlers/horns, and aggregate body colour. The existing
  192 B `DynamicSdfBodyGpu` record carries the resolved RGB in `home.xyz`,
  marker `home.w = 1.0`, slot in `meta.y` and neutral wildlife style `63` in `meta.z` for
  `kCapsule`/`kEllipsoid`; human/insect records keep `home.w = 0` and their
  existing region/style semantics (`DynamicSdfRecord.hpp`,
  `RaymarchDynamicSdf.glsl`; the full albedo path uses branchless
  `mix(styleAlbedo, home.xyz, home.w)` and the compact water path checks the
  marker). No new GPU
  allocation, pass or pipeline is created; the palette flows through the same
  dynamic shading, shadow, GI and water albedo paths.
- **Batching/caching:** visible animals are ordered non-aggregate first by
  distance then stable id; unchanged `(id, pose signature, LOD)` bodies are
  reused from a bounded pose cache; the signature includes aggregate
  flag/count and profile material/anatomy inputs so count or palette edits
  rebuild markers/bodies; output is capped by `snapshot.maxRenderBodies()`.
- **LOD/quality:** `renderQuality = 2` uses near (full procedural appendages),
  mid (body/head/limbs without small appendages) and far (body+head) primitives;
  `renderQuality = 1` disables near-only detail; `renderQuality = 0` forces
  far-field single-body LOD. Distances come from
  `nearLodDistanceMeters`/`farLodDistanceMeters`.
- **Aggregates:** cohort/statistical snapshot entries render as one scaled
  ellipsoid marker sized monotonically by aggregate count
  (`0.8 + 0.35*(sqrt(count)-1)` relative factor, no absolute-metre floor),
  preserving stable high-bit ids; they are never authoritative simulation
  state.
- **Geometry scale:** all anatomical dimensions derive from species body
  length/height/scale; only the `1e-4` numerical SDF guard bounds radii and
  limb lengths (no absolute body/leg/wing minimums). This fixes bumblebee,
  frog and lizard proportions while preserving large-mammal/bird dimensions;
  primitive AABBs conservatively contain the analytic geometry.
- **Simulation-driven animation:** locomotion phase advances only while the
  simulation reports non-zero speed; stationary/resting/sleeping animals do not
  run a gait cycle; grazing/browsing/drinking lower the head; escaping/hunting
  raise alert posture; flying species use altitude/wings; ground normal aligns
  the body to terrain.

## Limitations

Procedural primitive bodies are a compact visual approximation, not skeletal
skinned meshes: no fur/feather textures, exact anatomy, IK or per-vertex
deformation; far LOD is intentionally simple; aggregate markers are single
representative bodies; AMD Radeon 680M integration uses the existing shared
body budget (max 2048 records) rather than a dedicated instanced mesh pipeline.
