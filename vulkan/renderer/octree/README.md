# `vulkan/renderer/octree/`

Octree SDF raymarch terrain path and the only solid/water terrain renderer. `OctreeRaymarchRenderer` owns the set-2 node-table descriptors, the revision-shared node/root/payload buffers and the fullscreen raymarch pipelines. The CPU builds an `OctreeRaymarchTable`; `upload()` stages it into device-local node/root buffers for a frame slot only when its revision differs, and the fragment pass marches every terrain layer, keeping the nearest solid or water hit.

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
- `upload()` must run after the frame-slot fence wait; `recordDerive()` and the host-to-GPU publish barrier are recorded before `vkCmdBeginRendering`.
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
