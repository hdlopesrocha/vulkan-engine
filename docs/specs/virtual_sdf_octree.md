# Shared Virtual SDF Octree (SVSO, experimental)

`Shared Virtual SDF Octree` is an opt-in acceleration research path for the
procedural 3D SDF materials in the octree raymarcher. It builds a temporary,
bounded spatial hierarchy of conservative SDF intervals over the **current real
octree node** so rays can reuse expensive procedural evaluations and prune
regions that cannot contain the surface. The real octree, terrain geometry,
branch-and-bound traversal, conservative stepping, and transparency system are
unchanged, and the default feature state remains **off**.

The implementation lives in these files:

| File | Role |
|---|---|
| `shaders/includes/octree/VirtualSdfOctree.glsl` | Virtual cell encoding, conservative interval sampling, local stack traversal, shared-cache protocol, per-ray counters and debug colours. |
| `shaders/includes/octree/VirtualSdfDebugModes.glsl` | Diagnostic view IDs 138..147 (kept separate so normal trace/telemetry SPIR-V is unchanged). |
| `shaders/renderer/octree/OctreeRaymarchVirtualTrace.frag` | Separate experimental trace pipeline. It compiles the normal traversal plus the SVSO module and writes the identical three-attachment hit record. |
| `shaders/renderer/octree/OctreeRaymarchVirtualDebug.frag` | Tiny fullscreen passthrough that displays the diagnostic colour written by the virtual trace (views 138–147) without changing the normal solid/water shading modules. |
| `vulkan/renderer/octree/OctreeRaymarchRenderer.{hpp,cpp}` | Runtime controls, asynchronous pipeline request, set-3 cache/statistics bindings, per-frame cache clear and lifetime, optional `[SVSO]` statistics readback. |
| `src/render/gpu/ssbo/VirtualSdfCacheGpu.hpp` | CPU mirror of the 40-byte cache entry and flags (`static_assert`ed). |

The normal flat/procedural trace and telemetry modules do not include the SVSO
module and their SPIR-V modules stay within the 600,000 B / 740,000 B guards
(current trace sizes 554,388 B flat / 616,156 B procedural, virtual trace
649,716 B). SVSO is compiled lazily as a separate pipeline only when requested; the
normal trace remains the fallback until it is ready. The shared procedural
geometry bridge (`procProceduralBrushGeometry`/`procEntryGeometrySd`) and the
`procGraphEvaluateGeometrySdf` interpreter read the binding-46 studio table
directly by `(useEntryGraphs, graphIndex, paramsSeed)` rather than copying
1,760-byte graph/288-byte profile records per sample; the same table-direct
refactor, per-material displaced-child skip bound (`rmDisplacementBoundForMaterial`)
and root-box clamp to the root node cube (the expanded solid rejection box must
not extend past the cube the march descends, or every miss ray exhausts its
step budget nudging in place) removed the long-frame device-loss cause in the
Lab and SDF Materials procedural trace paths without changing the structural
field arithmetic.

## 1. Audit of the existing path

The baseline implementation already had these exact-reuse and conservative
mechanisms:

- Flat octree node table (set 2 bindings 0/1) with adaptive descent, child
  presence masks, Empty/Solid child skipping, `rmNodeLipBound()` payload
  Lipschitz bounds (`OctreeDerive.comp`) and distance/screen-space LOD.
- Carry-forward sample reuse in `rmMarchRoot` (the same node at the same `t`
  reuses the previous `dNext`).
- `rmFieldExLip()` returning the combined field, base, displacement bound,
  CSG flag, conservative Lipschitz bound and guaranteed clearance; sphere steps
  use `RM_STEP_ETA = 0.98` times `clearance / lip`.
- Conservative procedural Lipschitz metadata packed on the CPU
  (`procMaterial3DSolidWorld` normalized to 1-Lipschitz, true-displacement
  `proc3ShiftLipschitzWorld`/`proc3DetailLipschitzWorld` with independent
  positive/negative gains, strength, multi-scale/subtype detail and coordinate
  frequency, legacy SurfaceShift bound `procMaterial3DShiftLipschitzWorld`, Lab
  weighted bound `procLabGeometryLipschitzWorld`). Effective displacement
  maxima also include the new controls via `proc3BrushDisplacementMaxAbs()`.
- Material-cell discontinuity clamping (`proc3CellBoundaryDistanceFields`/`proc3CellBoundaryDistance`
  with per-axis forward-face distance; graph-backed Lab entries skip the legacy
  profile cell lattice) and cylindrical branch cuts.
- Split trace/shade/water-shade modules, geometry-only trace variants and lazy
  asynchronous procedural pipeline compilation.
- Accepted geometric-normal reuse from the trace record in the shading pass
  and hit-cell-start descent in `rmResolveHitShading` / `rmBlendAtHit`.

The audit identified one missing **exact** intra-ray reuse in the shipped path:
`rmShadowMarchRoot()` evaluated `rmFieldExLip()` at `t` and then at `tNext`,
and on the next iteration re-evaluated the same node at `tNext` again. This was
fixed independently (Phase 2 below) with an exact `(node, t)` carry-forward
cache identical in semantics to the primary march cache; it is bit-identical
and is not gated on SVSO.

The split-shading pass still reconstructs the hit ring from the hit cell/root
because the traversal's invocation-local ancestor stack does not cross the
record attachment; ancestor-start reuse (`rmFindNodeFromStack`) is used where
the sample is proven inside a containing node and falls back to the root
otherwise. Extending the hit record with a compact ancestor chain is recorded
as a future improvement rather than folded into this experimental path.

## 2. Virtual cell representation

A virtual cell is a temporary sub-cube of a real octree node. It is encoded by:

```text
real node index (23 bits) | visual subdivision depth (4 bits) | octant path (18 bits)
```

The spatial AABB is derived from `rmNodeMin(node)` / `rmNodeSize(node)` and the
octant path whenever needed; no AABB, geometry, triangles or CPU uploads are
stored. A cell is valid only for the current node's material and the current
field revision. Local traversal uses a fixed `VSO_STACK_CAP = 32` stack of
compact `(code, inheritedLower, inheritedUpper)` entries and a per-ray node
visit budget; no dynamic allocation is performed.

Each cell carries only the information needed by consumers:

- conservative interval `[lower, upper]` (cached in the shared table);
- depth/path (spatial key, used to derive bounds and debug lattice);
- classification derived from the interval (`outside`, `inside`,
  `inconclusive`);
- implicit material/profile identity from the node table/material tables and
  the cache key revision;
- parent interval inheritance (optional strategy bit), which is valid over
  every child because it was proven over the parent cell.

## 3. Conservative interval evaluation

For a Lipschitz-continuous field `F` with a regional bound `L` over a virtual
cell `B` and a sample `F(s)` at `s ∈ B`:

```text
F(s) - L * r <= F(x) <= F(s) + L * r,   r = max_{x ∈ B} |x - s|
```

with `r = sqrt(3)/2 * cellSize` for the centre sample and
`r = sqrt(3) * cellSize` for a corner sample. The implementation intersects
the intervals from multiple samples:

```text
lower = max_i (F(s_i) - L_i * r_i)
upper = min_i (F(s_i) + L_i * r_i)
```

`rmFieldExLip()` returns a **regional** bound only for procedural shift/CSG
branches: the base trilinear bound is constant over the node and the procedural
metadata is material-global. When `rmFieldExLip()` returns the outside-band
base surrogate (`early`), only the sign is proven; the interval is one-sided:
positive samples contribute `[clearance - L*r, +inf)` and negative samples
contribute `(-inf, -clearance + L*r]`. This still proves outside/inside with a
strict positive margin. Non-finite values, non-positive bounds, invalid
interval intersections, or unsupported fields (snow or legacy height
displacement, whose bounds are point-local through a normal-derivative term)
disable pruning and increment the `bounds_unavailable` / `fallback` counters.

A small per-cell inflation (`L * 1.0005 + 1e-6`, `r * 1.0005 + 1e-6`) and a
positive margin (`max(cellSize * 1e-5, 1e-6)`) ensure a boundary tie or float
round-off can never prune a cell.

### Sampling strategies

`Settings::proceduralVirtualStrategy` / `pc.virtualStrategy` selects:

| Mode | Value | Samples |
|---|---|---|
| Centre | `0` | one centre sample |
| Centre + 8 corners | `1` | centre and all eight corners |
| Adaptive corners | `2` | centre, then corners only while the interval is inconclusive (stops as soon as resolved) |
| Parent interval reuse bit | `+4` (`4`, `6`) | children inherit the parent's proven interval and intersect new samples with it |

All strategies share one cache key field (strategy bits are part of the key)
so different strategies do not mix bounds in a benchmark.

### Pruning and subdivision

1. Intersect the current virtual cell with the remaining ray interval
   (`rmRayBoxInv`), clamped to the current real cell exit.
2. If the interval is valid and `lower > margin`, the cell is entirely outside:
   advance past it without an exact field sample.
3. If `upper < -margin`, the cell is entirely inside: advance past it **only
   when the ray is already proven inside** (`prevInside` from the last exact
   sample or an earlier inside skip). Entering an inside cell from
   outside/unknown returns to the exact march at the cell entry so front
   crossings are never skipped. Geometry-inside classification is independent
   of material opacity and accumulated transmittance.
4. Inconclusive cells subdivide into the ray-intersecting children only,
   inserted near-to-far (at most eight child codes sorted by entry `t`). No
   children are generated for the other octants.
5. Subdivision stops at `virtualMaxDepth` (1..6) or `virtualMinCellSize`
   (world metres). A material-cell discontinuity that cannot be proven inside
   one lattice cell also stops subdividing at the leaf.
6. Unresolved leaves, invalid bounds, material-boundary leaves and exhausted
   node budgets return to the existing exact `rmMarchRoot` sample loop. The
   unresolved leaf is remembered for the current ray (`vsoHoldValid`) so the
   exact march does not re-traverse the same leaf for every exact step.
   The visit budget is per ray across all real nodes; a ray that exhausts it
   stops issuing virtual work and continues through the exact march only.

### Procedural material discontinuities

`rmVsoMaterialCellSafe()` proves that the whole virtual cell lies inside one
`proc3Cell` integer lattice cell for each active procedural profile/Lab entry,
using the conservative warp Jacobian operator bound
`Jw = procLipWarpJacobian(amount)` and the same bond-row rules as
`proc3CellBoundaryDistanceFields()` (which uses the tighter per-axis
`2*pi*amount` velocity bound and forward-face distance for the ray-march step),
with fractional margins `> delta`. If a cell crosses a lattice face, no continuous Lipschitz
interval is used; it subdivides (or falls back at a leaf) exactly as required
by the material-cell discontinuity contract. Lab compositions check every
active entry in its own mapping scale, and Lab object-space mapping scale is
included in the cache revision. For lattice-based recipes (masonry, tiles,
some rock/soil patterns) the lattice cell can be much smaller than a coarse
virtual cell, so `materialSafe` fails on coarse cells and they subdivide or
fall back instead of pruning; continuous recipes (for example `Sand_007`,
family 3 subtype 0) can be proven and pruned immediately.

## 4. Shared cache architecture

Three sharing approaches were evaluated:

- **Per-ray local hierarchy** — reference implementation and correctness
  baseline; zero cross-invocation synchronization, bounded stack/budget.
- **Subgroup-cooperative reuse** — rejected for the first implementation:
  neighbouring lanes frequently have different real nodes/octants, exact key
  matching needs ballots/shuffles plus divergent reps, and this engine's
  procedural evaluation cost is high enough that the matching/sync overhead
  and register pressure are not justified without evidence. Local hierarchy
  plus a frame-wide cache captures reuse across arbitrary pixels and roots
  without subgroup assumptions.
- **Demand-driven shared GPU hash cache** — selected. A compute preprocessing
  pass would need to guess which nodes/regions rays will enter (the node table
  has millions of entries across several terrain layers) and would evaluate
  nodes no visible ray touches, adding a dispatch and upload/barrier cost.
  The demand-driven cache fills only cells actually visited by primary rays and
  shares them across every camera ray in the same frame dispatch.

### Cache entry and protocol

Set 3 binding 5 is a per-frame-slot direct-mapped table of 40-byte entries
(default 16,384 entries, overridable with
`VULKAN_PROCEDURAL_VIRTUAL_CACHE_ENTRIES`, clamp 1024..262144):

```text
key0..key5 (6 x uint) | state (1 = writing, 2 = ready) | lower | upper | flags
```

Cache key (192 bits total, full comparison required for a hit; a tag mismatch
is a miss and never a hit):

| Key words | Bits and inputs |
|---|---|
| `key0` | real node index (23 bits), virtual depth (4 bits), sampling strategy (3 bits) |
| `key1` | octant path (18 bits), material code (10 bits: base index + procedural/lab flags) |
| `key2`, `key3` | low/high 32 bits of the real octree table revision (`OctreeRaymarchTable::version`) |
| `key4`, `key5` | low/high 32 bits of the SVSO material/lab/transform revision, bumped whenever the packed 288-byte procedural profile table (`ProceduralMaterialGenerator::sceneParamsRevision()`) or the Lab GPU table revision (`ProceduralTextureLabGpu::lastUploadedRevision()`, which includes live composition edits and object mapping/rotation changes) changes |

The real node index plus table revision identifies the node record, UV scale
and resolved material payload; `OctreeNode::version` is never used as a cache
generation id. Material profile edits and Lab edits/transforms are covered by
the 64-bit host-maintained material revision. Temporal reuse across frames is
deliberately not enabled: each buffer is cleared at the start of every frame
slot use.

Publication protocol (per frame slot, no waiting):

- Before the traversal draw, `vkCmdFillBuffer` clears the slot's cache buffer
  to zero, followed by a `TRANSFER -> FRAGMENT_SHADER` barrier with
  `SHADER_STORAGE_READ/WRITE` destination access. The slot fence wait in
  `VulkanApp::drawFrame()` guarantees the previous frame using this slot has
  completed.
- A lookup reads `state` with an atomic operation. `state == 2` is the only
  readable state; the reader checks the full key and `flags`, then reads
  `lower`/`upper` after a `memoryBarrierBuffer()`.
- On a miss, a writer claims `state` with `atomicCompSwap(state, 0, 1)`. It
  computes the interval, writes the six key words and bounds, calls
  `memoryBarrierBuffer()`, then publishes `state = 2` with an atomic exchange.
  If the slot is already ready with another key, or another invocation is
  writing it, the slot is treated as a collision/rejected publication: the
  invocation computes its own interval locally and never overwrites a ready
  entry or waits. If its own evaluation fails validation, it resets the slot to
  empty.
- Entries are therefore immutable once ready for that frame; no reader can
  observe a partially written entry or a previous frame's bounds. A key
  mismatch is always a miss and recomputes locally.

## 5. Integration and shader variants

- The separate `OctreeRaymarchVirtualTrace.frag` module is compiled only on
  request (`VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1` with active procedural SDF, or a
  virtual debug view selected) through the existing asynchronous pipeline
  compiler. While it is requested/ready it supersedes the procedural trace
  compile (same hit-record contract plus SVSO), so a cold SVSO start does not
  compile two large trace modules; if the SVSO compile fails the next frame
  requests the normal procedural trace fallback. `proceduralPipelinesPending()`
  waits for the virtual trace while it supersedes the procedural trace (instead
  of waiting forever for a procedural trace job that was intentionally not
  queued), and falls back to the normal pending gate if the virtual compile
  fails. It uses `OCTREE_VIRTUAL_SDF_OCTREE` and includes `VirtualSdfOctree.glsl`;
  normal flat/procedural trace and telemetry modules remain independent of the
  experiment (apart from the shared shadow carry-forward exact fix and the
  debug passthrough branch in the shading modules).
- The virtual trace writes the same hit-record attachments as the normal trace
  and is consumed by the existing solid/water shading pipelines unchanged.
  SVSO diagnostic views use a tiny dedicated `OctreeRaymarchVirtualDebug.frag`
  passthrough pipeline over the same record attachments (meta.z = 2, colour in
  the position attachment), binding only set 3 (`hitRecordSets_[fi]` at
  `firstSet=3, setCount=1`; it reads `hitRecordPosT` and `hitRecordMeta` and
  the removed `hitRecordNormalNode` declaration is gone), so the normal
  solid/water shading modules and their pipeline cache entries remain
  independent of the experiment.
- Push constants grow from 72 B to 104 B only in the isolated SVSO pipeline
  layout/module (normal pipeline layouts keep their 72 B range and original set
  3 layout; the SVSO pipeline has its own set-3 layout and descriptor sets
  containing only bindings 3..6, so normal pipeline cache identity is
  unchanged): `virtualFlags` (bit 0 local, bit 1 shared cache, bit 2 detailed
  stats), `virtualMaxDepth`, `virtualMaxNodes`, `virtualMinCellSize`,
  `virtualStrategy`, `virtualTableRevHi`, `virtualMaterialRevLo`,
  `virtualMaterialRevHi`.
- The SVSO-specific set-3 layout declares only binding 3 (visibility buffer),
  binding 4 (visibility stats), binding 5 (`VsoCacheBuffer`, per-slot storage
  buffer) and binding 6 (`VsoStatsBuffer`, 32 host-visible `uint` counters) in
  its private descriptor sets; the unused 0..2 hit-record samplers are removed.
  Its pipeline layout keeps slot 1 as a shared empty descriptor-set layout (set
  1 is statically unused and left unbound, binding set 0 plus the set 2/3 tail).
  Existing set-2 layouts, normal set-3 bindings and hot shader specialization
  (`OCTREE_NO_PROCEDURAL_SDF`, `OCTREE_PROCEDURAL_GEOMETRY_ONLY`) are unchanged.
- Water roots, snow, legacy height displacement, secondary (non-procedural)
  patterns and non-procedural frames never enter virtual pruning; they continue
  through the existing exact march and transparency/ray-visibility paths.
  Procedural CSG, SurfaceShift, all procedural families/Lab entries and thin
  surfaces are sampled through the same `rmFieldExLip()` field and guarded by
  the same conservative bounds and material-cell proof.

### Phase 2 exact intra-ray reuse (independent of SVSO)

`rmShadowMarchRoot()` now carries the last positive step's `(node, t)` sample
(`d`, `base`, `maxDisp`, `lip`, `clearance`, `csg`) forward to the next
iteration and reuses it only when both node and `t` are exactly equal. This
removes the duplicate `rmFieldExLip()` evaluation of every positive shadow
step with no image change.

## 6. Runtime controls and debugging

Widget (`RaymarchWidget` → Terrain Octree Path → Virtual SDF Octree) and
environment overrides (all default off/disabled):

| Setting | Env override | Range/default |
|---|---|---|
| `proceduralVirtualOctreeEnabled` | `VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1` | false |
| `proceduralVirtualSharedCache` | `VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1` | false (requires local) |
| `proceduralVirtualMaxDepth` | `VULKAN_PROCEDURAL_VIRTUAL_DEPTH` | 1..6, default 3 |
| `proceduralVirtualMaxNodes` | `VULKAN_PROCEDURAL_VIRTUAL_MAX_NODES` | 1..1024, default 64 |
| `proceduralVirtualMinCellSize` | `VULKAN_PROCEDURAL_VIRTUAL_MIN_CELL` | 0..100000 m, default 0.1 m |
| `proceduralVirtualStrategy` | `VULKAN_PROCEDURAL_VIRTUAL_STRATEGY` | `0` centre, `1` corners, `2` adaptive, `4/6` + parent reuse; default 0 |
| `proceduralVirtualStats` | `VULKAN_PROCEDURAL_VIRTUAL_STATS=1` | false |
| cache entries | `VULKAN_PROCEDURAL_VIRTUAL_CACHE_ENTRIES` | 1024..262144, default 16384 |

Debug views appended to `DebugMode` / `VirtualSdfDebugModes.glsl` and available
in the Settings Debug Mode list and the Procedural Texture Lab:

| ID | Name | Meaning |
|---|---|---|
| 138 | Virtual SDF Depth | max virtual depth visited (heat) |
| 139 | Virtual SDF Cell Boundaries | virtual lattice edges at the deepest visited depth |
| 140 | Virtual SDF Outside Cells | cells pruned as entirely outside |
| 141 | Virtual SDF Inside Cells | cells pruned as entirely inside |
| 142 | Virtual SDF Subdivided Cells | inconclusive/material-boundary subdivisions |
| 143 | Virtual SDF Cache Hits | shared-cache hits |
| 144 | Virtual SDF Cache Misses | shared-cache misses |
| 145 | Virtual SDF Cache Collisions | collisions/rejected publications |
| 146 | Virtual SDF Fallback Regions | unresolved leaves/budget/exact fallback |
| 147 | Virtual SDF Bounds Unavailable | invalid/unsupported bounds or material-boundary leaves |

The debug views use the separate virtual trace pipeline and are full-screen
(including miss pixels), so coverage over the whole ray can be inspected; a
tiny `OctreeRaymarchVirtualDebug.frag` passthrough pipeline binds only set 3
(`hitRecordSets_[fi]`) and copies the trace-provided colour to the solid
colour target instead of running normal solid/water shading (and the virtual
debug path therefore does not request the heavy procedural shading pipeline). An explicit `VULKAN_DEBUG_MODE` override is
preserved by `ProceduralTextureLabWidget::applyPreviewDebugMode()` so Lab scene
activation cannot replace a requested SVSO diagnostic view.

## 7. Instrumentation

With `VULKAN_PROCEDURAL_VIRTUAL_STATS=1` (or the widget checkbox), the trace
accumulates per-ray counters in registers and flushes them once per camera ray
with atomics to set-3 binding 6; without the flag no atomics are issued. At
shutdown the renderer prints one line:

```text
[SVSO] stats: total_sdf_evals=... exact_sdf_evals=... virtual_sample_evals=...
proc_geom_evals=... virtual_node_visits=... virtual_subdivisions=...
pruned_outside=... pruned_inside=... cache_hits=... cache_misses=...
cache_collisions=... cache_writes=... fallback=... bounds_unavailable=...
avg_subdiv_depth=... max_subdiv_depth=... field_evals_saved=...
rays_with_visits=... cache_entries=...
```

`total_sdf_evals` = exact march field evaluations recorded in `rmMarchRoot`
(initial and `dNext` samples; refinement/helper calls are not counted) plus
virtual sample evaluations. `proc_geom_evals` = procedural-material exact
evaluations plus virtual samples (all virtual samples are procedural eligible).
`field_evals_saved` is a conservative reuse estimate: one per cache hit plus
one per pruned cell (each pruned cell avoids at least one exact sample; its
true saving is typically several sphere-trace steps). It does not account for
the cost of the virtual samples themselves, so compare it together with
`virtual_sample_evals` and `total_sdf_evals` for the net work. GPU pass timing is
measured by the engine's existing GPU profiler and reported by
`VULKAN_BENCH_REPORT=1` as `gpu=`, `traversal=`, `solid=`, `gpu_median=` and
`gpu_p95=`; SVSO diagnostics deliberately rely on those probes rather than
adding production timing queries.

## 8. Validation and benchmarks

Correctness, validation, benchmark and image-comparison evidence is recorded
here after the implementation runs on the reference environment:

- `scripts/test_virtual_sdf_octree.sh` — baseline vs local vs local+shared
  headless image/validation checks (Procedural Texture Lab, SDF Materials,
  Visibility Test, all ten SVSO debug views), plus the existing GPU Lipschitz
  validation and CPU suites.
- `scripts/bench_virtual_sdf_octree.sh` — deterministic A/B timing matrix for
  baseline, local strategies, shared strategies and active-material counts.
- Existing suites exercised unchanged: `scripts/test_procedural_texture_lab.sh`,
  `scripts/test_universal_sdf.sh`, `scripts/test_ray_visibility.sh`,
  `scripts/bench_procedural_texture_lab.sh`,
  `scripts/bench_procedural_testshape.sh`.

### Measured results

The test/benchmark harnesses default to a 320x180 headless viewport and 256px
texture arrays on the reference integrated GPU (`VULKAN_TEXTURE_ARRAY_SIZE=256`)
because procedural shading and the sandboxed Lab scenes are expensive at
1280x720; both are overridable with `WIDTH`/`HEIGHT`/`TEXTURE_ARRAY_SIZE`.
Validation and benchmark evidence is written under `logs/virtual-sdf-octree/`.

Observed SVSO smoke results on the reference RADV Radeon 680M debug build
(`Shader variant trace=virtual-svso`, `debugMode=138`, 320x180, 2-4 frames,
shared cache enabled, strategy 6 adaptive+parent reuse, `Sand_007` base 8
continuous procedural material, `VULKAN_DISPLACEMENT=1`):

| Mode | Capture | exact SDF evals | virtual sample evals | pruned outside | cache hits/misses/collisions | GPU traversal |
|---|---|---:|---:|---:|---:|---:|
| Baseline (SVSO off) | 3 ready frames | 1,348,140 | 0 | 0 | 0/0/0 | ~104 ms mean (median ~127 ms) |
| SVSO on (depth 6, 64 nodes/ray) | 3 ready frames | 162,665 | 9,956,012 | 1,159,330 | 1,166,214 / 1,784,516 / 1,703,303 | ~105 ms mean (median ~128 ms) |

The pruning proof is active and conservative (outside cells were skipped and
exact evaluations dropped by ~8.3x), but the virtual sampling and cache
collision/work cost increased total SDF evaluations to ~7.5x the baseline, so
the frame time was **not** improved in this configuration; it is slightly
slower. On the ladder of `Rock + Moss` Lab (2 active entries, 320x180, debug
138, depth 3/nodes 16) the material-cell lattice proof rejected coarse cells
and `pruned_outside`/`pruned_inside` stayed zero, with ~1.94 s traversal time
versus ~1.66 s for the same virtual trace with SVSO disabled. The feature
therefore remains **default off** and optional; no acceleration is claimed
until a configuration shows a net win on a workload.

The 13 march-telemetry views continue to use the telemetry-only pipeline; SVSO
debug views 138..147 use the virtual trace + tiny passthrough display pipeline.
All ten virtual views were exercised with validation layers enabled and no
validation/sync errors were reported for the validated smoke run.

## 9. Limitations and future work

- The researched hierarchy accelerates **procedural** fields only; base
  terrain, water, legacy height displacement and snow keep the existing exact
  path. Snow is excluded because its current Lipschitz term uses a point-local
  normal-derivative bound; a regional snow bound would make virtual pruning
  safe there too.
- The expanded 48 subtype materials and true-displacement controls enlarge
  conservative procedural bounds (`proc3ShiftLipschitzWorld`/detail terms,
  coordinate frequency up to 32) and can add up to four detail layers; any
  frequency/detail setting that increases the Lipschitz bound makes virtual
  `materialSafe` fail more often and fall back to the exact march, never
  under-bound it. No new cache/binding layout was needed for the coordinate
  (signed `lipParams.z` + `cellOffset`) or displacement (24-bit `lipParams.w`)
  controls.
- Virtual cells are aligned to real octree nodes and octant paths. A cell that
  straddles a procedural material-cell lattice face is subdivided/fallback
  rather than clipped analytically to the lattice cell; adding a material-cell
  aligned virtual root or exact face splitting could improve high-frequency
  masonry/tile cases. Measured behavior confirms that coarse lattice cells can
  consume the per-ray budget without pruning anything for masonry/tile/rock
  recipes.
- The shared cache is direct-mapped and per-frame cleared (no temporal reuse).
  Coarse first-writer races across SIMD lanes and direct-map collisions make
  many invocations recompute locally (`cache_collisions` was 1,703,303 against
  only 81,213 `cache_writes` in the measured smoke run). Temporal reuse across static frames, a
  set-associative table, warp-cooperative publication, or compact compute-
  prebuilt cells would need additional invalidation and synchronization proof
  and are intentionally deferred.
- Sampling strategies multiply virtual field evaluations (adaptive corners can
  evaluate up to nine samples per cell, centre-only uses one one-sided sample).
  The measured net evaluation count and frame time are worse than baseline on
  the tested continuous sand case despite large exact-eval and pruned-cell
  reductions; profiling/tuning a cheaper sampling/proof schedule is future work.
- Hit-ring ancestor-chain transport across the split passes remains a separate
  optimization; the ring keeps its safe containing-node/root descent.
- Subgroup-cooperative sampling and compute-preprocessing were evaluated and
  rejected for the first implementation for the divergence/overhead and
  speculative-work reasons above; they remain valid research directions if a
  higher-reuse scene profile emerges.
