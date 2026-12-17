# `shaders/computation/indirect/` API

Solid/vegetation/SDF/bounding-box culling interface: one set-0 dispatch compacts per-entry candidates into `DrawCmd` streams, chosen-LoD stamps and shadow-cascade streams for the current view.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `IndirectRenderer.comp` | `64 x 1 x 1` | [`IndirectRenderer.cpp`](../../../vulkan/renderer/indirect/IndirectRenderer.cpp) | Reads set 0 bindings 0, 2, 4, 9, 12-14, 17 and 24; writes bindings 1, 3-8, 10-11, 15-16 and 18-36. Push constant `pc` (160 B). The same dispatch can emit the main-view streams and both cascade streams; a dedicated vegetation-only dispatch reads the flat chunk table when `doVegMain = 1`. |

## Parameters

### Push constants — `layout(push_constant) PC`, 160 B

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `mat4` | `viewProj` | World-to-clip matrix used for the six frustum planes. |
| 64 | `uint` | `targetLayer` | `0` = opaque, `1` = transparent/water; water pins LoD entries to `entryLevel == 0`. |
| 68 | `uint` | `numCmds` | Total solid + SDF + bbox draw-command entries. |
| 72 | `uint[2]` | padding | Aligns `camPos` to offset 80. |
| 80 | `vec3` | `camPos` | Camera position for the hierarchical LoD rung selection. |
| 92 | `float` | padding | Aligns `lodBias` to offset 96. |
| 96 | `float` | `lodBias` | World distance per LoD rung. |
| 100 | `uint` | `maxTargetLod` | Coarsest selectable LoD rung. |
| 104 | `uint` | `numCmdsVeg` | Legacy/unused; retained for layout compatibility. |
| 108 | `uint` | `terrainCount` | Number of solid draw entries at the front of the input range. |
| 112 | `uint` | `sdfCount` | Number of SDF debug-cube entries after the solid entries. |
| 116 | `uint` | `bboxCount` | Number of bounding-box entries after the SDF entries. |
| 120 | `uint` | `doCascade` | `1` = emit the three shadow-cascade streams. |
| 124 | `uint` | `cascadeEntryCount` | Number of entries to cascade-cull. |
| 128 | `uint` | `doMain` | `1` = emit the main-view streams. |
| 132 | `uint` | `doVegCascade` | `1` = emit the vegetation cascade streams. |
| 136 | `uint` | `vegChunkCount` | Number of vegetation chunks to cull. |
| 140 | `uint` | `doVegMain` | `1` = emit main-view vegetation from the flat chunk table. |
| 144 | `vec3` | `lodRootMin` | Tree-root minimum corner; dyadic parent-cell lattice origin. |

### Descriptor bindings — set 0, `std430`

`DrawCmd` is the canonical 20 B record from [`../../ssbo/DrawCmd.glsl`](../../ssbo/DrawCmd.glsl): `indexCount`, `instanceCount`, `firstIndex`, `vertexOffset`, `firstInstance`.

| Binding | Buffer | Layout | Access / role |
|---------|--------|--------|---------------|
| 0 | `InCmds` | `DrawCmd[]` | Read; solid input commands, indexed by the draw entry `s`. |
| 1 | `OutCmds` | `DrawCmd[]` | Write; compacted solid commands. |
| 2 | `Bounds` | `vec4[]` | Read; 4 `vec4` per solid entry: min, max, `{cellSize, level, maxLevel, unused}`, base. |
| 3 | `VisibleCount` | `uint` | Read/write; compacted solid count. |
| 4 | `VisibleLods` | `uvec2[]` | Read/write; `{firstInstance, stamp}` per solid entry. |
| 5 | `OutVegImpCmds` | `DrawCmd[]` | Write; vegetation impostor commands. |
| 6 | `VegImpCount` | `uint` | Read/write; impostor command count. |
| 7 | `OutVegBbCmds` | `DrawCmd[]` | Write; blade-tuft commands. |
| 8 | `VegBbCount` | `uint` | Read/write; blade-tuft command count. |
| 9 | `VegChunkInfo` | `vec4[]` | Read; one `vec4` per solid entry: `{instanceCount, firstInstance, pad, pad}`. |
| 10 | `OutSdfCmds` | `DrawCmd[]` | Write; SDF debug-cube commands. |
| 11 | `OutSdfCount` | `uint` | Read/write; SDF command count. |
| 12 | `InSdfCmds` | `DrawCmd[]` | Read; SDF input commands. |
| 13 | `BoundsSdf` | `vec4[]` | Read; 4 `vec4` per SDF cube: min, max, `{cellSize, level, maxLevel, unused}`, base. |
| 14 | `BoundsBbox` | `vec4[]` | Read; 4 `vec4` per bounding box: min, max, `{cellSize, level, maxLevel, unused}`, base. |
| 15 | `OutBboxCmds` | `DrawCmd[]` | Write; bounding-box commands. |
| 16 | `OutBboxCount` | `uint` | Read/write; bounding-box command count. |
| 17 | `CascadeMatrices` | `mat4 viewProj[3]` | Read; three cascade view-projection matrices. |
| 18 | `OutCascade0` | `DrawCmd[]` | Write; cascade 0 solid commands. |
| 19 | `CascadeCount0` | `uint` | Read/write; cascade 0 count. |
| 20 | `OutCascade1` | `DrawCmd[]` | Write; cascade 1 solid commands. |
| 21 | `CascadeCount1` | `uint` | Read/write; cascade 1 count. |
| 22 | `OutCascade2` | `DrawCmd[]` | Write; cascade 2 solid commands. |
| 23 | `CascadeCount2` | `uint` | Read/write; cascade 2 count. |
| 24 | `VegCascadeChunkInfo` | `vec4[]` | Read; 3 `vec4` per vegetation chunk: AABB min, AABB max, `{instanceCount, firstInstance, unused, unused}`. |
| 25 | `VegBbCascade0` | `DrawCmd[]` | Write; cascade 0 blade-tuft commands. |
| 26 | `VegBbCascadeCount0` | `uint` | Read/write; cascade 0 blade-tuft count. |
| 27 | `VegBbCascade1` | `DrawCmd[]` | Write; cascade 1 blade-tuft commands. |
| 28 | `VegBbCascadeCount1` | `uint` | Read/write; cascade 1 blade-tuft count. |
| 29 | `VegBbCascade2` | `DrawCmd[]` | Write; cascade 2 blade-tuft commands. |
| 30 | `VegBbCascadeCount2` | `uint` | Read/write; cascade 2 blade-tuft count. |
| 31 | `VegImpCascade0` | `DrawCmd[]` | Write; cascade 0 impostor commands. |
| 32 | `VegImpCascadeCount0` | `uint` | Read/write; cascade 0 impostor count. |
| 33 | `VegImpCascade1` | `DrawCmd[]` | Write; cascade 1 impostor commands. |
| 34 | `VegImpCascadeCount1` | `uint` | Read/write; cascade 1 impostor count. |
| 35 | `VegImpCascade2` | `DrawCmd[]` | Write; cascade 2 impostor commands. |
| 36 | `VegImpCascadeCount2` | `uint` | Read/write; cascade 2 impostor count. |

## Contracts

- All bindings are set 0 and `std430`; `DrawCmd` is 20 B and must stay identical on both sides of [`../../ssbo/DrawCmd.glsl`](../../ssbo/DrawCmd.glsl).
- The output counters are zeroed by the host before the dispatch. Every append is an `atomicAdd` followed by a bounds check against the destination array length, so counters can exceed the compacted buffer capacity and must be clamped/consumed accordingly.
- Input routing: solid entries occupy `[0, terrainCount)`, SDF entries `[terrainCount, terrainCount + sdfCount)`, bounding boxes `terrainCount + sdfCount .. terrainCount + sdfCount + bboxCount`. Main-view vegetation chunks are addressed at `numCmds + sdfCount + bboxCount` in the dispatch index space; cascade-only vegetation uses `vegChunkCount` entries.
- `VisibleLods` stamps are `entryLevel` for the selected rung, `0xFFFFFFFE` when the hierarchical gate rejected the entry, and `0xFFFFFFFF` for entries without LoD data. The cascade branch reads the stamp the main branch wrote, so `visibleLods` is read-write and the main decision must run in the same dispatch.
- Stream record shapes: solid and cascade commands copy the input `DrawCmd` and set `firstInstance = s`; SDF commands use `indexCount = 36`, bbox commands `indexCount = 24`, blade tufts `VEG_BLADE_INDEX_COUNT = 36`, impostors `indexCount = 6`. Vegetation commands carry the chunk's `instanceCount` and `firstInstance` from the chunk table.
- The host dispatches `ceil(dispatchCount / 64) x 1 x 1`, where `dispatchCount` covers the enabled streams (main entries plus main vegetation chunks, cascade entries, or vegetation cascade chunks). A zero count skips the dispatch.
- The dispatch writes must be published to `DRAW_INDIRECT`, the vertex shader and any follow-up compute reader with buffer barriers; the host must not reuse an output stream while this dispatch is in flight.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../../vulkan/renderer/indirect/README.md`](../../../vulkan/renderer/indirect/README.md), [`../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex`](../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex).
