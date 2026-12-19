# `src/geometry/octree/`

The octree world representation and its CPU build machinery. `Octree` stores one
SDF sample per node corner, subdivides only where a shape crosses a cell, and
publishes chunk metadata; the runtime triangle stream is produced later on the
GPU from these nodes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `NodeID.hpp` | Shared `NodeID` (`uintptr_t`) identifier used by change handlers and per-node state keys. |
| `Octree.hpp` / `Octree.cpp` | Root `BoundingCube` plus `chunkSize`: `expand` grows the root around a shape, `apply`/`shape` run the recursive brush/SDF build, `intersect`/`getSdfAt` query the field, `heightRootToChunk` maps LoD levels to chunks. Owns the allocator, thread pool and `treeMutex`. |
| `OctreeNode.*`, `ChildBlock.*`, `OctreeAllocator.*`, `Allocator.*` | Node record (8 SDF corners, brush/HSV/texture data, stored `lod`/`chunkLod`, type bits, children block) and the pooled block allocator that recycles nodes by index. |
| `OctreeNodeFrame.*`, `OctreeNodeData.*`, `NodeOperationResult.hpp`, `SpaceType.hpp`, `BrushTally.hpp`, `SimplificationResult.hpp` | Per-recursion frame, traversal result, Empty/Surface/Solid classification, and the material aggregation results used when children collapse into a parent. |
| `ShapeArgs.hpp`, `ShapeSdfCache.hpp`, `OctreeThreadContext.hpp` | Inputs of one apply, the per-thread generation-tagged cache for lattice SDF values and heightfield columns, and the reusable thread-local context that owns it. |
| `Simplifier.*` | Decides whether eight children can collapse into their parent by re-interpolating the coarse field; tallies the parent's inherited brush/HSV/mapping. |
| `OctreeTriangleTessellator.*`, `EdgeCell.hpp`, `EdgeSpan.hpp`, `CellVertex.hpp`, `OctreeNodeTriangleHandler.hpp`, `Tesselator.*` | CPU adaptive Surface Nets topology walk: edge spans, LOD-aware cell lookup, triangle emission and the `Geometry` collector. Reference/offline path only (Blender export). |
| `IteratorHandler.*`, `ThreadPool.*`, `SmallFunction.hpp`, `OctreeSharedLock.hpp`, `UniqueChangeCollector.hpp` | Multithreaded traversal, cooperative fork-join thread pool, small-buffer task wrapper, recursive-read lock guard and deduplicated add/delete event collection. |
| `OctreeFile.*`, `OctreeNodeFile.*`, `OctreeNodeSerialized.hpp`, `OctreeSerialized.hpp` | Binary tree serialization: whole-tree streams plus per-node/chunk files, with a packed node record for disk. |
| `Model3DVersion.hpp` | Small `(meshId, version)` pair used to track a renderer mesh against its source node revision. |
| `compression/` | Adaptive SDF compression subsystem: structural DAG dedup, Symbol Dictionary, Fourier/Wavelet/LowRank, progressive residuals, hybrid optimizer, error/LOD, CoW/incremental editor, validated serialization, GPU table packer and benchmark; see [`compression/README.md`](compression/README.md) and [`docs/advanced_sdf_compression.tex`](../../../docs/advanced_sdf_compression.tex). |

## Notes

- Runtime chunk vertices are written by `shaders/computation/octree/OctreeTriangles.comp` through `src/render/passes/octree/OctreeTopologyCompute`; the CPU walker never runs per frame.
- `treeMutex` is shared for traversal and exclusive for `apply`. `OctreeSharedLock` only takes the shared lock at the outermost nesting depth because `std::shared_mutex` is not recursive.
- A node materialized from an existing/interpolated surface without recursing (`frame.node == NULL`, shape does not reach the cell, terminal below the apply's `minSize`) keeps the brush/material state inherited from its parent frame. The internal-cell brush/LoD aggregation only runs when `shapeChildren` actually populated the children in that apply, so a terminal interpolated surface node can never inherit `DISCARD_BRUSH_INDEX` and punch a raymarch hole.
- A terminal cell promoted from an Empty/Solid centre fast path to Surface (its corner `resultSDF` crosses zero even though the shape centre test missed the surface) is a new surface of the current apply and receives the painter's material. Its paint gate uses the shape's own corner classification (`SDF::eval(r.shapeSDF)`), not the centre-overwritten `r.shapeType`, so coarse terrain/cliff cells never render with the invalid `-1` brush.
- Workers must use their own `OctreeThreadContext`; the shape cache is generation-tagged so a new apply invalidates it without clearing storage.
- Node addresses are recycled, so change collectors key on address and replace entries rather than comparing node versions.
- See `docs/handbook/chapters/geometry/09-octree-and-meshing.tex`, `docs/specs/blender_export.md` and `docs/specs/sdf_compression.md`; the adaptive compression architecture/report lives in `docs/advanced_sdf_compression.tex`.

## Adaptive compression boundary

The compression subsystem under `compression/` consumes an immutable snapshot
(`SdfSourceTree`) and keeps the original octree/raymarch table untouched as the
exact fallback. Scene bundle V7 and the Blender sidecar v2 carry per-scene
compression selection and optional compressed layer documents; the primary
raymarch traversal remains the existing 96-byte node path (GPU compressed
representation/packer and GLSL evaluation library are compiled and
experimental; see the report limitations).
