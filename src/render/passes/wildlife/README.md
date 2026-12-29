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
| `WildlifeRenderer.hpp/.cpp` | `WildlifeRenderer`: culls snapshot animals against the camera frustum, computes distance/quality LOD (near full pose, mid simplified, far single-body/aggregate marker), sorts/stable-batches by non-aggregate/distance/id, builds procedural animal primitives (torso, head/neck, ears/antlers/horns, tail, limbs with deterministic gait phase only while moving, wings/flapping for flying species, resting/grazing/alert/flying/swimming poses), caches body vectors by stable animal id + pose signature, reuses unchanged poses, caps shared body records, and exposes per-frame stats. |

## Rendering path and batching

- **No new GPU resource/pass:** the renderer writes only `DynamicSdfBodyGpu`
  records into a reusable CPU vector owned by `MyApp`; the existing
  `OctreeRaymarchRenderer::uploadDynamicSdf()` uploads the shared body buffer.
  `MyApp` selects the wildlife override only when no brick-text or human
  character override is active.
- **Batching/caching:** visible animals are ordered non-aggregate first by
  distance then stable id; unchanged `(id, pose signature, LOD)` bodies are
  reused from a bounded pose cache; output is capped by
  `snapshot.maxRenderBodies()`.
- **LOD/quality:** `renderQuality = 2` uses near (full procedural appendages),
  mid (body/head/limbs without small appendages) and far (body+head) primitives;
  `renderQuality = 1` disables near-only detail; `renderQuality = 0` forces
  far-field single-body LOD. Distances come from
  `nearLodDistanceMeters`/`farLodDistanceMeters`.
- **Aggregates:** cohort/statistical snapshot entries render as one scaled
  ellipsoid marker sized by aggregate count (bounded), preserving stable
  high-bit ids; they are never authoritative simulation state.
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
