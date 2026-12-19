# `shaders/computation/octree/`

Compute passes that build and cache the GPU octree data. `OctreeTriangles` and `OctreeVirtualRefine` run during chunk consolidation to produce vertices and indices for the solid mesh, while `OctreeDerive` runs once per raymarch table revision to cache per-node material and Lipschitz values. The passes mirror CPU algorithms in [`src/geometry/octree/`](../../../space/) and [`src/geometry/sdf/`](../../../sdf/) and are documented in [`docs/handbook/chapters/geometry/09-octree-and-meshing.tex`](../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `OctreeTriangles.comp` | GPU port of the adaptive Surface-Nets topology walker (`Octree::iterateTriangles`): scans cell edges, subdivides against the flattened neighbourhood, rebuilds surface polygons with the owner/dedup/rotation/winding rules and writes vertices/indices into the solid packed pools. `nodeResolvedBrush()` masks the brush base index for LAND/NORMAL sentinel checks and preserves the procedural MSB on the resolved material; `nodeTopologyAllowed()` accepts negative procedural brushes through `brushIsValid()`. Dispatched by [`src/render/passes/octree/OctreeTopologyCompute.cpp`](../../../services/OctreeTopologyCompute.cpp). |
| `OctreeVirtualRefine.comp` | Legacy no-op refinement dispatch. It writes an invalid marker for every node so `OctreeTriangles.comp` falls through to the Surface-Nets mass point; retained only until the service dispatch is removed. |
| `SdfCompressionProbe.comp` | Compile-level GPU validation probe for `shaders/includes/octree/SdfCompression.glsl`: evaluates one compressed instance from the flat table and emits a conservative step; proves the compressed GPU evaluation library compiles to Vulkan 1.3 SPIR-V. |
| `OctreeDerive.comp` | Once-per-revision node material/Lipschitz cache: classifies at the cell centre through `rmResolveMaterialAtCorners()`, stores the resolved material (procedural MSB preserved) and `1 / Lipschitz bound` in the record's dead bytes, and sets `RM_FLAG_PAYLOAD`. No cell vertex is solved. Dispatched by [`src/render/passes/octree/OctreeRaymarchRenderer.cpp`](../../../vulkan/renderer/octree/OctreeRaymarchRenderer.cpp). |

## Notes

- Correctness relies on bit-exact cell math: `SdfCell.glsl` reproduces `SDF::eval`, `SDF::getPosition`, `SDF::getNormalFromPosition` and the Cramer solve in the same float order, so GPU triangles agree with the CPU walker.
- The node record consumed by `OctreeDerive` is declared once in [`../../includes/octree/RaymarchNodeRecord.glsl`](../../includes/octree/RaymarchNodeRecord.glsl).
- Nodes that predate the derive pass, or whose pipeline failed to build, keep the fragment-side centre classifier and the fixed `0.5 * |f|` step.
- The octree still stores one `int` brush index per node; the MSB marks a procedural texture lookup. `LandBrush.resolveLandBrush()`, `RaymarchMaterial.rmResolveMaterialAtCorners()` and `OctreeDerive.comp` inspect `brushBaseIndex()` for the LAND/NORMAL sentinels and re-apply the MSB to the classified material, while `OctreeTriangles.nodeResolvedBrush()` and `nodeTopologyAllowed()` preserve/validate the full (possibly negative procedural) brush index.
- See [`docs/handbook/chapters/geometry/09-octree-and-meshing.tex`](../../../docs/handbook/chapters/geometry/09-octree-and-meshing.tex) and [`docs/handbook/chapters/geometry/10-octree-raymarcher.tex`](../../../docs/handbook/chapters/geometry/10-octree-raymarcher.tex).
