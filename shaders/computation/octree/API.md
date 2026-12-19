# `shaders/computation/octree/` API

GPU octree geometry interface: a per-node virtual-refinement pre-pass, a per-scan-cell Surface-Nets topology pass that writes the packed vertex/index pools, and a once-per-revision raymarch material/Lipschitz cache.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `OctreeVirtualRefine.comp` | `64 x 1 x 1` | [`OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp) | Legacy no-op dispatch. Writes binding 12 `refinedPos` with `w = 0` for every node so `OctreeTriangles.comp` uses the Surface-Nets mass point. Dispatching `ceil(nodeCount / 64)` when the legacy flag is enabled. |
| `OctreeTriangles.comp` | `64 x 1 x 1` | [`OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp) | Reads set 0 bindings 0-7 (node table and compacted `cellIds`), optionally binding 12 (`refinedPos` when `pc.refine = 1`). Writes binding 8 `Counters`, binding 9 `nodeWritten`, binding 10 packed vertex pool and binding 11 packed index pool. Dispatching `ceil(cellCount / 64)`. |
| `OctreeDerive.comp` | `64 x 1 x 1` | [`OctreeRaymarchRenderer.cpp`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.cpp) | Set 2: reads/writes `RaymarchNodes` (binding 0). The node record gains resolved material, Lipschitz bound and the `RM_FLAG_PAYLOAD` flag. Dispatching `ceil(nodeCount / 64)` once per table revision. |

## Parameters

### Shared node-table record

`OctreeVirtualRefine.comp` and `OctreeTriangles.comp` consume the flattened node table mirrored by [`OctreeGpuNode`](../../../services/OctreeGpuNode.hpp): `sdf0`/`sdf1` (8 corner samples, may carry `INFINITY`), `cubeMinSize` (`xyz` min, `w` edge length), `meta` (`lod`, `type`, `brushIndex`, `flags`; `flags` bit 0 = leaf, bits 1+ = `(vertexSlot + 1) << 1`), `nodeHsv` (2 `vec4` per node), `child03`/`child47` (8 child indices, `-1` absent) and `cellIds` (compacted scan-cell node indices).

`OctreeDerive.comp` consumes the 96 B raymarch record from [`RaymarchNodeRecord.glsl`](../../includes/octree/RaymarchNodeRecord.glsl) and writes the resolved material and inverse Lipschitz bound back into its dead fields. The classifier samples the cell centre and its analytic gradient; no cell vertex is solved. Material resolution and the Lipschitz bound come from [`RaymarchMaterial.glsl`](../../includes/octree/RaymarchMaterial.glsl) (`rmResolveMaterialAtCorners`, `rmLipBound`). Sentinel checks use the brush base index and the resolved material keeps the procedural MSB, so the payload cache preserves procedural brush lookups. `OctreeTriangles.comp` uses the same base-index sentinel test in `nodeResolvedBrush()` (preserving the MSB on classified LAND/NORMAL results) and validates surface brushes with `brushIsValid()`, which accepts negative procedural indices while rejecting `DISCARD_BRUSH_INDEX`.

### `OctreeVirtualRefine.comp` — push constant `PC`, 32 B

The shader is a legacy no-op: it reads only `nodeCount` (offset 0) to bound the
dispatch and writes `refinedPos[i] = vec4(0)`. The remaining 28 B and the
diagnostic `stats` binding are retained only because the service still pushes
the old block and binds the old descriptors. The mesh position is the
Surface-Nets mass point from `SdfCell.glsl`.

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
| 60 | `uint` | `refine` | `1` = read the legacy `refinedPos` binding; the pass writes `w = 0`, so the mass point is used. |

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

## Contracts

- `OctreeTriangles.comp` uses set 0 and scalar block layout; `OctreeDerive.comp` uses set 2 and the raymarch node/root declarations. The node-table binding numbers differ between the topology set (0-6) and the generic world-SDF set (4-9), but the records are identical; see [`WorldSdf.glsl`](../../includes/physics/WorldSdf.glsl).
- The refinement pass writes exactly one `vec4` per node: `w = 1` and a usable position when refinement succeeded, otherwise `vec4(0)` so the topology pass keeps the exact `sdfCellPosition()` fallback.
- `OctreeTriangles.comp` must run after the refinement dispatch with a compute-to-compute buffer barrier on `refinedPos`; it reads that buffer only when `pc.refine = 1`. `nodeWritten` must be filled to zero before the topology dispatch and published to the compute stage.
- The topology pass appends 3 indices per attempted triangle (even when the span is exhausted) so `indexCount` reports the exact retry size. Indices are written only when both `indexCapacity` and `vertexCapacity` fit; otherwise `indexOverflow`/`vertexOverflow` and `droppedCount` are incremented. `vertexExtent` is the high-water slot count.
- Cell math is bit-exact with the CPU walker: `sdfCellPosition`, `sdfCellNormal`, the edge tables and the Cramer solve in [`SdfCell.glsl`](../../includes/octree/SdfCell.glsl); terrain material classification uses [`LandBrush.glsl`](../../includes/octree/LandBrush.glsl). Do not reorder those float operations.
- `OctreeDerive.comp` is idempotent once per table revision and needs no atomics: it writes `meta.x` (resolved material, procedural MSB preserved), `hsv1.z` (`1 / Lipschitz bound`, floor `1e-3`) and sets `meta.w |= RM_FLAG_PAYLOAD`. The 96 B node-record size is unchanged. Records that predate the pass keep the fragment-side centre classifier.
- Brush indices may be negative procedural values (MSB set). `OctreeTriangles.comp` checks top-level participation with `brushIsValid()` (negative procedural valid, DISCARD invalid), resolves LAND/NORMAL sentinels through `brushBaseIndex()` and re-applies the procedural MSB in `nodeResolvedBrush()` / `resolveLandBrush()`; the packed vertex payload stores the full `int` brush bits unchanged.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../includes/octree/README.md`](../../includes/octree/README.md), [`../../../services/OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp), [`../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex`](../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex), [`../../../docs/handbook/chapters/geometry/10-octree-raymarcher.tex`](../../../docs/handbook/chapters/geometry/10-octree-raymarcher.tex).

## `SdfCompressionProbe.comp`

Compile-level probe for the compressed-SDF GPU evaluation library
(`shaders/includes/octree/SdfCompression.glsl`): local size `64 x 1 x 1`,
set 0 binding 0 `writeonly buffer SdfCompressionProbeOut { float probeValues[]; }`
(one float per invocation), no push constant. Includes the library (which
reads the flat table at set 2 binding 2), evaluates one instance per
invocation (`idx % max(instanceCount, 1)` at `vec3(0.0)`) and writes
`scConservativeStep(distance, header.errorBounds.x, 1.0)`. Its SPIR-V artifact
is checked by `scripts/test_sdf_compression.sh`; it is not attached to the
shipped raymarch renderer.

## `SdfCompressionValidation.comp`

Headless GPU validation/benchmark probe for the packed compressed scene table
(including combined scene-root dispatch). Local size `64 x 1 x 1`.

Bindings and push constant:

| Item | Declaration |
|------|-------------|
| Set 0 binding 0 | `layout(std430, set = 0, binding = 0) writeonly buffer SdfCompressionProbeOut { float probeValues[]; };` — one output float for `gl_GlobalInvocationID.x` |
| Push constant (16 B) | `layout(push_constant) uniform SdfCompressionProbePush { uint instanceId; uint gridN; int lodLevel; uint mode; } pc;` (offsets 0, 4, 8, 12) |

Includes `octree/SdfCompression.glsl` (which declares set 2 binding 2
`SdfCompressionTable`; the probe itself binds only set 0 binding 0 output).

Modes:
- `pc.mode == 0`: deterministic grid samples of instance `pc.instanceId` at
  local points `(vec3(x,y,z) + 0.5) / max(gridN,1)` (x fastest, then y, then
  z), transformed to world via `scLocalToWorld()` and evaluated with
  `scEvaluateInstanceAtLod(pc.instanceId, world, pc.lodLevel)`.
- `pc.mode == 1`: hashed timing samples of the same instance at hashed
  `[0,1]^3` local points, evaluated with `scEvaluateInstanceAtLod(..., pc.lodLevel)`.
- `pc.mode == 2`: combined scene-root dispatch validation; `pc.instanceId`
  carries the renderer root index. Requires valid header and
  `rootIndex < scSceneRootCount()`; reads the root's scene-root record
  (`scSceneRootWordBase(header) + rootIndex * 4`), requires present flag bit 0,
  selects the structural `rootInstance` when flag bit 1 is set or
  `instanceBase` otherwise, maps the local sample through that instance, and
  evaluates the root via `scEvaluateSceneRoot(rootIndex, world, 1.0, value,
  lip, err, usedInst)`. Writes the returned value.

`pc.mode` 0/1 reject out-of-range `instanceId`; mode 2 rejects invalid
headers/roots/instances; every invalid case writes `SC_INF`
(`1.0e30`). The mode-0/1/2 outputs are compared against the CPU
`SdfCompressedOctree::evaluateInstance` reference by
`tests/sdf_compression_gpu_test.cpp` (run through
`scripts/test_sdf_compression_gpu.sh`); the GPU test also drives the optional
timestamp benchmark. The shader is not dispatched by the raymarch renderer.
