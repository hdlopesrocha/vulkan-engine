# `shaders/computation/octree/`

Compute passes that build and cache the GPU octree data. `OctreeTriangles` and `OctreeVirtualRefine` run during chunk consolidation to produce vertices and indices for the solid mesh, while `OctreeDerive` runs once per raymarch table revision to cache per-node material and Lipschitz values. The passes mirror CPU algorithms in [`space/`](../../../space/) and [`sdf/`](../../../sdf/) and are documented in [`docs/octree.tex`](../../../docs/octree.tex).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `OctreeTriangles.comp` | GPU port of the adaptive Surface-Nets topology walker (`Octree::iterateTriangles`): scans cell edges, subdivides against the flattened neighbourhood, rebuilds surface polygons with the owner/dedup/rotation/winding rules and writes vertices/indices into the solid packed pools. Dispatched by [`services/OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp). |
| `OctreeVirtualRefine.comp` | Refines the Dual-Contouring QEF vertex of each surface node in a bounded local work queue using trilinear virtual samples; writes `OutRefinedPos` without adding octree nodes. Dispatched before `OctreeTriangles.comp` by the same service. |
| `OctreeDerive.comp` | Once-per-revision node material/Lipschitz cache: classifies at the cell centre, stores the material and `1 / Lipschitz bound` in the record's dead bytes, and sets `RM_FLAG_PAYLOAD`. No QEF vertex is solved. Dispatched by [`vulkan/renderer/octree/OctreeRaymarchRenderer.cpp`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.cpp). |

## Notes

- Correctness relies on bit-exact cell math: `SdfCell.glsl` reproduces `SDF::eval`, `SDF::getPosition`, `SDF::getNormalFromPosition` and the Cramer solve in the same float order, so GPU triangles agree with the CPU walker.
- The node record consumed by `OctreeDerive` is declared once in [`../../includes/octree/RaymarchNodeRecord.glsl`](../../includes/octree/RaymarchNodeRecord.glsl).
- Nodes that predate the derive pass, or whose pipeline failed to build, keep the fragment-side centre classifier and the fixed `0.5 * |f|` step.
- See [`docs/gpu_octree_meshing.tex`](../../../docs/gpu_octree_meshing.tex), [the historical `../../../docs/qef_gpu.tex`](../../../docs/qef_gpu.tex), [`docs/virtual_refinement.md`](../../../docs/virtual_refinement.md) and [`docs/raymarch-octree.tex`](../../../docs/raymarch-octree.tex).
