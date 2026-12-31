# Progressive GPU ray-marching integration contract (Phase 6B Task G)

Status: **Task G integration implemented and validated**; Task H final
stress/acceptance remains separate. Task G consumes the immutable progressive
representations and GPU revisions owned by Tasks D/E/F without changing Morton,
camera priority, hierarchical scheduling, progressive node-set/delta/version/
fallback semantics, residency/page-in ownership, or Task F upload planning/
staging/frame-slot/retirement ownership.

## Ownership and audited production data flow

`OctreeRaymarchRenderer` remains the sole owner of GPU tables and frame slots:

- One immutable `SharedRevision` owns each published revision's solid
  `OctreeRaymarchNode` buffer (96 B records), `OctreeRaymarchRoot` buffer
  (48 B records), CPU root bounds, user count and progressive metadata.
- `bindSlotRevision()` rewrites both set-2 bindings 0 (`RaymarchNodes`) and 1
  (`RaymarchRoots`) together from one revision before binding the slot; it
  updates `slotRevision_` and per-revision `users` only after the update.
  Other slots keep their own complete revision until their fence-safe rebind;
  a revision is destroyed only when its last slot releases it.
- `buildPushConstants()` takes `rootCount`, `tableVersion` and `nodeCount`
  from the same bound `SharedRevision`, so primary, shading, water, reflection/
  refraction, shadow, compact continuation/GI/AO, telemetry, virtual trace and
  derive stages cannot mix root metadata with node data from another revision.
- Task F's opt-in `uploadProgressive()` path plans/validates the target table,
  executes the existing immutable revision transfer/barriers, publishes the
  coordinator metadata, then binds the slot and frame-use token. Ordinary
  full-table `upload()` remains default/fallback and is suppressed only while
  a progressive representation owns the renderer.

Task G does not add a second upload/staging/revision/slot/retirement system,
does not call `vkDeviceWaitIdle`/`vkQueueWaitIdle`, and does not change the
96 B/48 B/16 B GPU ABI or canonical BFS/root ordering.

## Shader-visible table validation

Before `publishRevision()` allocates GPU buffers for a progressive revision,
it requires `ProgressiveRaymarchTableValidator::validate(table, SHADER_MAX_ROOTS,
24)` to succeed and checks the Task F metadata ABI version, node/root counts
and exact `octreeRaymarchTableHash(table)`. Validation covers:
`ProgressiveRaymarchShaderContract` bindings/limits/bit layout; every root's
node index, kind (solid/water) and finite surface AABB; exact finite node
SDF/cube values; a unique, reachable, acyclic root/BFS node graph; child mask
integrality and 8-slot range; child base/count and absolute child bounds;
exact dyadic child cubes matching the parent slot; stored surface children not
simultaneously marked pruned; pruned fallback slots not carrying invalid type
bits; absent non-pruned slots only Empty/Solid; no leaf with stored children;
and depth within the shader traversal stack. Host brush provenance counts must
match roots. Invalid tables are refused with a diagnostic and never exposed.

## Progressive traversal and parent-fallback semantics

The existing table encoding is preserved and consumed by all shader consumers:

- **Stored surface child**: `rmNodeChild` resolves `childBase + popcount(mask &
  lowerSlots)`; traversal descends while within the published node table. The
  primary march checks `uint(child) < pc.nodeCount`; an out-of-range stored
  index stays on the parent's trilinear field, never reads past the table and
  is not mistaken for an exact Empty/Solid child.
- **Unavailable / pruned surface child**: `rmNodeChildPruned` marks the slot;
  the primary march and `RaymarchShadow.glsl` keep sampling the parent's valid
  trilinear field (with `rmShadowDebugMissingLod` for explicit diagnosis);
  `RaymarchHitRing.glsl` keeps the parent field rather than treating the slot
  as an Empty/Solid non-surface stop. `ProgressiveTableBuilder` emits this bit
  only for `KnownUnavailableSurface`, never for `Loading`/`Unknown`/stale/
  invalid readiness, and never as Empty/Solid.
- **Absent by design / exact non-surface child**: child type bits encode
  Empty (0) or Solid (2); primary/shadow/ring skip by existing conservative
  classification rules and displacement-bump gating. Solid shadow occlusion
  and Empty skip remain distinct.
- **Exact stored surface**: child node record is from the same immutable
  revision as its parent/root; no child/parent cross-revision mixing exists.
- **Root boundaries / LOD**: shared root schedule/AABB tests and child-slot/
  LOD transitions are unchanged; root and child cubes are validated before
  publication. Empty, solid, surface, unavailable, pruned, absent and invalid
  states remain distinguishable; invalid/stale metadata is refused at
  publication/coordinator boundaries or falls back to parent field safely.

## Consumer integration audit

All production octree consumers share the same set-2 immutable revision and
common traversal/field/shadow modules:

- Primary trace (`OctreeRaymarchTrace.frag` -> `RaymarchPrimary.glsl`), solid
  shade (`RaymarchShadeBody.glsl`), water shade
  (`OctreeRaymarchWaterShade.frag` + `RaymarchWaterSurface.glsl` +
  `RaymarchSolidRoots.glsl`), telemetry (`OctreeRaymarchTelemetry.frag`),
  virtual trace/debug (`OctreeRaymarchVirtualTrace.frag`).
- Exact-shadow LOD: `RaymarchShadow.glsl` shared by solid shading, GI/compact
  shading and `VolumetricSunlight.frag`; the progressive pruned surface path
  falls back to parent field with the existing missing-LOD flag, and exact
  shadow flags `RM_FLAG_SHADOW_EXACT` are untouched.
- Water reflection/refraction/underwater: `RaymarchWaterReflection.glsl`,
  `RaymarchWaterRefraction.glsl` and `RaymarchShadeBody.glsl` issue the shared
  `rmMarchSolidRoots`/`rmShadeSolidHit` secondary march and water surface
  shadow using the bound revision; no separate water-only table exists.
- Secondary visibility/continuation/GI/AO: `RaymarchCompactTrace.glsl`,
  `RaymarchGI.glsl`, `RaymarchAO.glsl`, `RaymarchHitResolve.glsl` reuse the
  same root/node table and helpers.
- Compute payload derive: `OctreeDerive.comp` declares the identical 96 B
  `RaymarchNode` record on set 2 binding 0 and runs on the same revision
  descriptor set before fragment shading.

HitRing/Shadow keep their audited parent-fallback code shape to avoid
triggering the known RADV ACO cold-compile limit observed in Task G; the
complete CPU table validation gate guarantees invalid child references cannot
be published, while primary traversal additionally bounds-checks
`pc.nodeCount`.

## Frame lifecycle, invalidation and full-table compatibility

Task F's frame-slot rebinding/token/retirement behavior is preserved. Task G
fixes the `MyApp` update short-circuit that skipped `pumpProgressiveGpuStreaming`
after the first published revision (preventing later refinements and other-frame-slot
pump progression), adds binding diagnostics (`Task G frame slot=...
publicationSeq=...`) and an opt-in headless validation driver in `MyApp`:

- `VULKAN_PROGRESSIVE_GPU_STREAMING=1` remains default-off and opt-in.
- `VULKAN_PROGRESSIVE_GPU_STREAMING_TEST=1` (only when no Task E coordinator
  owns the scene) captures real octree roots/direct children through Task D,
  stages/commits successive refinements through `ProgressiveRepresentationController`,
  and publishes through Task F `OctreeRaymarchRenderer::uploadProgressive`.
  Multi-layer validation captures each actual tree with its own
  `structureGeneration` check and combines immutable roots/nodes under a
  deterministic aggregate source token when generations differ; production
  Task E multi-tree source capture remains a documented limitation.
  `..._STAGE=initial|first|intermediate|further|converged` selects the target
  boundary; each boundary is published as a separate complete immutable
  revision. `..._MAX_STEPS` bounds deterministic BFS capture; `..._INVALIDATE`
  invalidates the source epoch through Task F, publishes a fresh base, and
  refines from it.
- `..._BENCH_FRAMES` / `..._BENCH_WARMUP` gate a steady-state Task G
  benchmark after the target stage is published and warmup frames have let all
  frame slots rebind; it reports production `GpuProfiler` timestamp means/
  medians/p95 in `[Task G Bench]` and exits cleanly.
- Default disabled mode uses the unchanged full-table `upload()` path; scene
  switch/unbind/table clear resets progressive ownership and returns to the
  full-table path. `resetProgressiveGpuStreaming()`/renderer cleanup release
  coordinator and revision resources; no default paging/streaming activates.

## Tests, validation and exclusions

- CPU: `scripts/test_progressive_raymarch_integration.sh` ->
  `tests/progressive_raymarch_integration_test.cpp` + support header; covers
  ABI/bindings, validator rejection classes, CPU parent-fallback reference
  traversal, full-table baseline compatibility, immutable/unpublished/slot/
  retirement/fresh-base/invalidation coherence, and consumer binding contracts.
  Normal + ASan/UBSan pass; TSan runtime is unavailable in this container
  (`unexpected memory mapping`, exit 66).
- Production GPU validation: `scripts/validate_progressive_raymarching_gpu.py`
  runs headless Maximum-quality app with real Task D/E/F successive stages,
  captures fixed-camera frames/JSON/log metadata, compares converged
  progressive vs full-table reference, exercises multiple roots/water/shadows/
  invalidation and measures production GPU timestamps after slot warmup.
- Exclusions: no second upload/publisher/retirement, no new shader/table ABI,
  no QEF/MC/Surface Nets/triangle replacement, no Morton/Hilbert/camera-priority
  changes, no default-on streaming/paging, no validation suppression and no
  blocking device/queue waits.

Detailed measured results, captures, performance tables and limitations are in
`docs/camera_prioritized_morton_task_g_implementation.tex`.


## Minimal prerequisite correction

Real successive production refinement exposed that
`ProgressiveTableParity::normalize` rejected an integer child mask of 255
because `hsv1.w + 0.5 = 255.5 > 255.0`; the bound now accepts the full 0..255
mask range. A Task G CPU regression covers validator plus parity normalization
with all eight child slots stored. Task F coordinator diagnostics now report
exact-byte versus semantic mirror parity mismatch details without changing
transactional failure behavior.
