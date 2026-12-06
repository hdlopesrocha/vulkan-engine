# `vulkan/renderer/octree/`

Octree SDF raymarch terrain path and the only solid/water terrain renderer. `OctreeRaymarchRenderer` owns the set-2 node-table descriptors, the revision-shared node/root/payload buffers and the fullscreen raymarch pipelines. The CPU builds an `OctreeRaymarchTable`; `upload()` publishes it into immutable device-local node/root buffers for a frame slot only when its revision differs, gathering only changed node ranges from a persistent host mirror and device-copying the rest, and the fragment pass marches every terrain layer, keeping the nearest solid or water hit.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `OctreeRaymarchRenderer.hpp`, `.cpp` | Table upload and revision tracking, set-2 layout/descriptors, traversal/shading split (plus single-pass fallback), derive compute dispatch and the raymarch draws. |

## Notes

- Shipped path is two passes: `OctreeRaymarchTrace.frag` marches and writes `gl_FragDepth` plus a per-pixel hit record; `OctreeRaymarchShade.frag` reads that record and runs the shared shading body. A single-pass `OctreeRaymarch.frag` remains for debug views that need march telemetry.
- The primary camera-march budget is a push constant (`PushConstants::primarySteps`), read once from `VULKAN_PRIMARY_STEPS` in `init()` and clamped to `[kPrimaryStepsMin, kPrimaryStepsMax]` = `[64, 1024]`. The default `kPrimaryStepsDefault = 1024` equals the shader's `RM_MAX_STEPS`, so an unset run is byte-identical to the historical march; the displaced band keeps its 512 cap and the shadow budget is separate. This is the T1 step-budget A/B knob: it needs no shader edit, so the RADV pipeline cache stays warm.
- The record's `meta.w` carries the accepted primary march iteration count. Debug view 64 (`DebugMode::PrimaryMarchIterations`) is the only march-telemetry view that runs this split pair; the displacement counters still force the single-pass pipeline through `needsMarchTelemetry()`.
- The two passes use separate dynamic-rendering scopes because the hit-record layout transition needs a pipeline barrier, which is illegal inside a rendering instance.
- `init()` logs each raymarch pipeline compile *before* the `vkCreateGraphicsPipelines` call and the elapsed time afterwards. The single-pass and split modules are the engine's largest, and RADV can spend minutes in the compiler after a shader edit; without the leading line a run log stops at the previous stage and looks like a hang.
- `upload()` must run after the frame-slot fence wait; the publish transfer and its barriers are submitted by `upload()`, and `recordDerive()` is recorded before `vkCmdBeginRendering`.
- **T7 budget gate.** Every published revision logs one line
  `budget revision=<v> roots=<r>/16 (<pct>%) nodes=<n>/<NODE_CAP> (<pct>%)`, plus
  `budget WARNING revision=<v> roots ...` / `... nodes ...` whenever that metric
  is at or above 80%. `SHADER_MAX_ROOTS = 16` mirrors `RM_MAX_ROOTS` in
  `shaders/includes/octree/RaymarchPrelude.glsl` (the shader's root-interval
  arrays are fixed at compile time). Lisbon reaches 16/16, so its budget line
  always warns that the root table is at 100% of its hard limit. A table with
  more than 16 roots, more than `NODE_CAP`, or more than the device's
  `maxNodes()` is **refused**: one `REFUSED revision=...` error line on stderr
  and the frame slot keeps the revision it already displays. The old silent
  `std::min()` truncation of roots and nodes is gone, so an over-budget scene is
  a logged failure instead of a missing tail. `init()` also logs the effective
  `NODE_CAP`/`maxNodes()` device-range cap once per run.
- **T8 partial publish.** The renderer keeps one persistent host-visible,
  `HOST_COHERENT`, persistently mapped staging arena (`UploadStaging`) that
  mirrors the last published revision's host bytes: node records at offset 0
  and root entries at `nodeBytes`. On the next revision it compares the new
  table against that mirror in 64 KiB node pages, writes only the changed pages
  (plus every root entry, ~48 B each) into the staging arena, and submits one
  transfer command buffer that
  1. device-copies the unchanged node ranges from the previous revision's node
     buffer (created with `TRANSFER_SRC` for exactly this),
  2. copies the changed node ranges and all roots from the staging arena,
  3. barriers the results `TRANSFER_WRITE -> SHADER_READ` for the fragment
     march and the derive compute pass.
  The publish log then reads
  `upload=partial <ms> ms (scan <ms> ms, submit <ms> ms, node gather <MB> MB in <n> range(s), root <KB> KB, copy <MB> MB from revision <v>)`.
  A `upload=full` line means the whole node table was gathered from the host;
  `upload=adopt` means node and root bytes were byte-identical, so the existing
  revision was re-keyed to the new version with no transfer. `upload=full-legacy`
  is the fallback when no host staging arena can be mapped (the old
  `createDeviceLocalBuffer()` path).
  The full host path is used for the first revision, a grown/reallocated
  staging arena, a base revision that is no longer displayed (its buffers were
  released), a base whose one-time `OctreeDerive.comp` dispatch has not yet been
  confirmed complete by the next fence-waited `upload()` for its frame slot, a
  changed set above 75% of the node bytes or 256 ranges, and any staging
  allocation failure. Records copied from the previous revision are re-derived
  by `OctreeDerive.comp`, so the rendered result is the same as a full upload;
  the adopted path skips the derive because its bytes did not change. A splice
  that changes the node count shifts every later record's `meta.y`, so the page
  diff marks the tail and the publish falls back to the full gather; per-record
  field uploads would need a shader/copy path the current revision format does
  not have.
  `VULKAN_OCTREE_PARTIAL_UPLOAD=0` keeps the staging arena but always takes the
  full gather, which is the pixel/A-B reference for the partial path. When a
  staging allocation, revision-buffer allocation or transfer fails, the error
  is logged once, the slot keeps its previous revision, and that table version
  is skipped until a new revision arrives (a per-frame retry would re-allocate
  the whole revision).
- **Staging memory.** The arena grows to the largest table this renderer ever
  publishes (tens to hundreds of MB per scene; `NODE_CAP * 96 B` ≈ 384 MiB at
  the cap) and is released when a cleared
  table ends the revision lineage and in `cleanup()`. It replaces the transient
  full-size staging buffer the old upload allocated per revision, so the
  publish peak is unchanged; between publishes it is one extra host allocation.
  Every `OctreeRaymarchRenderer` instance (one per scene-view pane) owns its own
  arena, so tiled panes each hold one mirror.
- Shaders: `../../../shaders/renderer/octree/`, with the march/shading body in `../../../shaders/includes/octree/`. Design notes: `../../../docs/raymarch-octree.tex`, `../../../docs/gpu_octree_meshing.tex` and `../../../docs/qef_gpu.tex`.

## SDF raymarched shadows

Directional-sun visibility is evaluated per surface hit by raymarching the same
octree representation that produced the primary hit. There are no shadow maps,
cascade matrices, EVSM moments or PCF taps.

- **Exact inherited LOD** — the accepted primary hit stores its effective cell
  size (`rmInheritedLodSize`). Every shadow ray descends the octree only while a
  cell is coarser than that size, then samples that representation. Ray
  distance, screen-space error, camera distance and traversal heuristics cannot
  change it.
- **Missing-LOD policy** — a region without a stored cell at the inherited size
  is sampled with the only representation available and raises the
  `rmShadowDebugMissingLod` diagnostic; it is never silently replaced by a
  different LOD.
- **Displacement** — shadow rays use the same `F(p) = d(p) - h(p)` field,
  material resolver and conservative stepping as the camera ray, so a displaced
  surface casts against its actual visible geometry.
- **Bias** — the ray origin is lifted by a fraction of the inherited cell size
  plus the hit material's displacement bound, scaling with the representation
  instead of a fixed world offset.
- **Soft shadows** — an SDF penumbra estimate
  `visibility = min(visibility, k * fieldDistance / rayDistance)` is applied when
  `k > 0`; `k = 0` is the hard-shadow path.
- **Cost controls** — configurable maximum distance and step budget, early exit
  on the first occluder, and solid roots only (water does not cast an opaque
  shadow).
- **Debug views** — primary effective LOD, inherited shadow LOD (green = exact
  equality, red = mismatch), SDF shadow visibility, shadow-ray distance and
  missing-LOD regions.

`VULKAN_WATER_DISTANCE_CAPS=1` sets the `kFlagsWaterDistanceCaps` push bit; without it the water shading body runs the pre-T2 secondary lobes.
