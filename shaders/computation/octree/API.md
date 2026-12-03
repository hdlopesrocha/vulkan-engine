# `shaders/computation/octree/` API

GPU octree geometry interface: a per-node virtual-refinement pre-pass, a per-scan-cell Surface-Nets topology pass that writes the packed vertex/index pools, and a once-per-revision raymarch payload cache.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `OctreeVirtualRefine.comp` | `64 x 1 x 1` | [`OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp) | Reads set 0 bindings 0-3 (node SDF corners, cubes and metadata). Writes binding 12 `refinedPos` (`vec4[]`; `w = 1` only for a usable refined position) and binding 13 diagnostic `stats` (`uint[]`). Dispatching `ceil(nodeCount / 64)`; called only when virtual refinement is enabled, before `OctreeTriangles.comp`. |
| `OctreeTriangles.comp` | `64 x 1 x 1` | [`OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp) | Reads set 0 bindings 0-7 (node table and compacted `cellIds`), optionally binding 12 (`refinedPos` when `pc.refine = 1`). Writes binding 8 `Counters`, binding 9 `nodeWritten`, binding 10 packed vertex pool and binding 11 packed index pool. Dispatching `ceil(cellCount / 64)`. |
| `OctreeDerive.comp` | `64 x 1 x 1` | [`OctreeRaymarchRenderer.cpp`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.cpp) | Set 2: reads/writes `RaymarchNodes` (binding 0) and writes `RaymarchPayloads` (binding 2). The node record gains resolved material, Lipschitz bound and the `RM_FLAG_PAYLOAD`/`RM_FLAG_QEF` flags; the payload gains QEF position/normal. Dispatching `ceil(nodeCount / 64)` once per table revision. |

## Parameters

### Shared node-table record

`OctreeVirtualRefine.comp` and `OctreeTriangles.comp` consume the flattened node table mirrored by [`OctreeGpuNode`](../../../services/OctreeGpuNode.hpp): `sdf0`/`sdf1` (8 corner samples, may carry `INFINITY`), `cubeMinSize` (`xyz` min, `w` edge length), `meta` (`lod`, `type`, `brushIndex`, `flags`; `flags` bit 0 = leaf, bits 1+ = `(vertexSlot + 1) << 1`), `nodeHsv` (2 `vec4` per node), `child03`/`child47` (8 child indices, `-1` absent) and `cellIds` (compacted scan-cell node indices).

`OctreeDerive.comp` consumes the 96 B raymarch record from [`RaymarchNodeRecord.glsl`](../../includes/octree/RaymarchNodeRecord.glsl) and writes the 32 B [`RaymarchPayload`](../../includes/octree/RaymarchPayload.glsl): `vec4 qef` (`xyz` position, `w = 1`) and `vec4 normal` (`xyz`, `w = 0`). Material resolution and the Lipschitz bound come from [`RaymarchMaterial.glsl`](../../includes/octree/RaymarchMaterial.glsl) (`rmResolveMaterialAtCorners`, `rmLipBound`).

### `OctreeVirtualRefine.comp` — push constant `PC`, 32 B

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `nodeCount` | Node-table entries to process. |
| 4 | `uint` | `maxDepth` | Refinement depth, host-clamped to 1..3. |
| 8 | `uint` | `budget` | Cells selected per level, host-clamped to 1..8. |
| 12 | `float` | `minPriority` | Child-refinement threshold. |
| 16 | `float` | `featureSlope` | Edge-normal blend threshold in `[0, 1]`; `1` disables the blend. |
| 20 | `float` | `tolerance` | Normalized geometric-error tolerance. |
| 24 | `uint` | `flags` | Bit 0 = final gradient projection. |
| 28 | `uint` | `reserved` | Reserved; must be 0. |

`stats` is a 16 `uint` block; the host resets it before every dispatch. Counters: `ST_NODES`=0, `ST_REFINED`=1, `ST_VIRTUAL_CELLS`=2, `ST_SDF_EVALS`=3, `ST_INTERSECTIONS`=4, `ST_SELECTED`=5, `ST_MAX_DEPTH`=6, `ST_BASE_RESIDUAL`=7, `ST_REF_RESIDUAL`=8, `ST_BASE_SDF_DIST`=9, `ST_REF_SDF_DIST`=10, `ST_FINAL_ABS_SDF`=11, `ST_SKIPPED_ACCURATE`=12, `ST_SKIPPED_UNSUPPORTED`=13, `ST_OVERFLOW`=14. Fixed-point residual/distance entries use 1e-3 resolution.

### `OctreeTriangles.comp` — push constant `pc`, 64 B

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `cellCount` | Compacted scan cells to process. |
| 4 | `int` | `targetLod` | Target LoD of the chunk walk. |
| 8 | `int` | `fromId` | Anchor node id of the chunk. |
| 12 | `int` | `fromBrush` | Anchor-chunk brush, used only as the vertex-payload safety net. |
| 16 | `vec4` | `rootMinSize` | `xyz` = world root min, `w` = world root size. |
| 32 | `float` | `worldSize` | `Octree::getLengthX()`; edge-epsilon base. |
| 36 | `uint` | `vertexBase` | Span-relative base inside the bound vertex window. |
| 40 | `uint` | `vertexCapacity` | Pool elements reserved for this chunk. |
| 44 | `uint` | `indexBase` | Span-relative base inside the bound index window. |
| 48 | `uint` | `indexCapacity` | Index pool elements reserved for this chunk. |
| 52 | `uint` | `nodeCount` | Node-table entries; bounds `nodeWritten[]` and `refinedPos[]`. |
| 56 | `uint` | `diag` | `1` = accumulate `findCellCalls`/`reuseHits`. |
| 60 | `uint` | `refine` | `1` = read `OctreeVirtualRefine.comp` positions from binding 12. |

`Counters` is a 10 `uint` block, in order: `indexCount` (3 per attempted triangle, including dropped ones), `overflowCount`, `vertexExtent` (highest referenced slot + 1), `droppedCount`, `findCellCalls` (diag only), `reuseHits` (diag only), `indexOverflow`, `vertexOverflow`, `invalidSlotCount`, `vertexWriteCount`.

Packed pool element layout — 64 B `Vertex`, 4 x `vec4` ([`Vertex.hpp`](../../../math/geometry/Vertex.hpp)):

| `vec4` | Contents |
|--------|----------|
| 0 | `position.xyz`, `color.x` |
| 1 | `color.yz`, `texCoord.xy` |
| 2 | `normal.xyz`, brush index bits |
| 3 | `textureType` bits, `hsv` |

`nodeWritten` has one `uint` per node and is cleared by the host with `vkCmdFillBuffer` before the dispatch; `atomicExchange` elects one vertex-payload writer per referenced node. `refinedPos` has one `vec4` per node.

### `OctreeDerive.comp` — push constant `PC`, 8 B

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `nodeCount` | Records uploaded for this revision. |
| 4 | `uint` | `flags` | Reserved; must be 0. |

### Descriptor bindings

| Shader | Set | Binding | Declaration | Layout |
|--------|-----|---------|-------------|--------|
| `OctreeVirtualRefine.comp` | 0 | 0 | `InSdf0` | `vec4 sdf0[]` |
| `OctreeVirtualRefine.comp` | 0 | 1 | `InSdf1` | `vec4 sdf1[]` |
| `OctreeVirtualRefine.comp` | 0 | 2 | `InCube` | `vec4 cubeMinSize[]` |
| `OctreeVirtualRefine.comp` | 0 | 3 | `InMeta` | `ivec4 meta[]` |
| `OctreeVirtualRefine.comp` | 0 | 12 | `OutRefinedPos` | `vec4 refinedPos[]` (write) |
| `OctreeVirtualRefine.comp` | 0 | 13 | `RefineStats` | `uint stats[]` (read/write) |
| `OctreeTriangles.comp` | 0 | 0-3 | `InSdf0`, `InSdf1`, `InCube`, `InMeta` | Same node-table declarations as above. |
| `OctreeTriangles.comp` | 0 | 4 | `InHsv` | `vec4 nodeHsv[]`, 2 entries per node |
| `OctreeTriangles.comp` | 0 | 5 | `InChild03` | `ivec4 child03[]` |
| `OctreeTriangles.comp` | 0 | 6 | `InChild47` | `ivec4 child47[]` |
| `OctreeTriangles.comp` | 0 | 7 | `InCells` | `uint cellIds[]` (read) |
| `OctreeTriangles.comp` | 0 | 8 | `Counters` | `uint[10]` (read/write) |
| `OctreeTriangles.comp` | 0 | 9 | `NodeWritten` | `uint nodeWritten[]` (read/write) |
| `OctreeTriangles.comp` | 0 | 10 | `OutVerts` | `vec4 poolVerts[]` (write; 4 per vertex) |
| `OctreeTriangles.comp` | 0 | 11 | `OutIdx` | `uint poolIdx[]` (write) |
| `OctreeTriangles.comp` | 0 | 12 | `InRefinedPos` | `vec4 refinedPos[]` (read) |
| `OctreeDerive.comp` | 2 | 0 | `RaymarchNodes` | `RaymarchNode nodes[]` (read/write) |
| `OctreeDerive.comp` | 2 | 2 | `RaymarchPayloads` | `RaymarchPayload payloads[]` (write) |

## Contracts

- `OctreeVirtualRefine.comp` and `OctreeTriangles.comp` use set 0 and scalar block layout; `OctreeDerive.comp` uses set 2 and the raymarch node/payload declarations. The node-table binding numbers differ between the topology set (0-6) and the generic world-SDF set (4-9), but the records are identical; see [`WorldSdf.glsl`](../../includes/physics/WorldSdf.glsl).
- The refinement pass writes exactly one `vec4` per node: `w = 1` and a usable position when refinement succeeded, otherwise `vec4(0)` so the topology pass keeps the exact `sdfCellPosition()` fallback.
- `OctreeTriangles.comp` must run after the refinement dispatch with a compute-to-compute buffer barrier on `refinedPos`; it reads that buffer only when `pc.refine = 1`. `nodeWritten` must be filled to zero before the topology dispatch and published to the compute stage.
- The topology pass appends 3 indices per attempted triangle (even when the span is exhausted) so `indexCount` reports the exact retry size. Indices are written only when both `indexCapacity` and `vertexCapacity` fit; otherwise `indexOverflow`/`vertexOverflow` and `droppedCount` are incremented. `vertexExtent` is the high-water slot count.
- Cell math is bit-exact with the CPU walker: `sdfCellPosition`, `sdfCellNormal`, the edge tables and the Cramer solve in [`SdfCell.glsl`](../../includes/octree/SdfCell.glsl); terrain material classification uses [`LandBrush.glsl`](../../includes/octree/LandBrush.glsl). Do not reorder those float operations.
- `OctreeDerive.comp` is idempotent once per table revision and needs no atomics: it writes `meta.x` (resolved material), `hsv1.z` (`1 / Lipschitz bound`, floor `1e-3`), sets `meta.w |= RM_FLAG_PAYLOAD | RM_FLAG_QEF`, and writes the parallel payload. The 96 B node-record size is unchanged. Records that predate the pass keep the fragment-side QEF fallback.
- The derived payload is 32 B (`vec4 qef` + `vec4 normal`), one entry per node; `qef.w = 1` and `normal.w = 0` are the validity tags.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../includes/octree/README.md`](../../includes/octree/README.md), [`../../../services/OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp), [`../../../docs/gpu_octree_meshing.tex`](../../../docs/gpu_octree_meshing.tex), [`../../../docs/qef_gpu.tex`](../../../docs/qef_gpu.tex), [`../../../docs/virtual_refinement.md`](../../../docs/virtual_refinement.md), [`../../../docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex).
