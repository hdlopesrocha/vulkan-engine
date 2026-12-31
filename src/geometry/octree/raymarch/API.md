# `src/geometry/octree/raymarch/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `OctreeRaymarchNode.hpp` | `OctreeRaymarchNode` |
| `OctreeRaymarchRoot.hpp` | `OctreeRaymarchRoot` |
| `OctreeRaymarchTable.hpp` | `OctreeRaymarchTable` |
| `RaymarchBuildMode.hpp` | `RaymarchBuildMode` |
| `RaymarchDirtyRegion.hpp` | `RaymarchDirtyRegion` |

## Progressive Task D submodule (`progressive/API.md`)

The nested `progressive/` module owns the CPU-only Phase 6B Task D model:
`ProgressiveNodeSet`, `NodeSetDelta`, `RefinementReadiness`,
`ParentFallbackPolicy`, `ProgressiveRepresentationController`,
`ProgressiveOctreeCapture`, `ProgressiveTableBuilder` and
`ProgressiveTableParity`. Full signature-level API is in
[`progressive/API.md`](progressive/API.md). It uses the existing
`OctreeRaymarchNode`/`OctreeRaymarchRoot`/`OctreeRaymarchTable` layouts without
changing the shader record contract.
