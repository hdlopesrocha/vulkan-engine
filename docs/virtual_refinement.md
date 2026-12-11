# Virtual vertex refinement (legacy)

`shaders/computation/octree/OctreeVirtualRefine.comp` is a **legacy no-op**.
The mesher places every cell vertex with the Surface-Nets mass point in
`shaders/includes/octree/SdfCell.glsl` (`sdfCellPosition`). The refinement pass
writes `refinedPos[i] = vec4(0)` for every node, so `OctreeTriangles.comp`
falls through to that mass point.

The pass, its `OutRefinedPos` buffer and its diagnostic `stats` binding are
retained only because `OctreeTopologyCompute` still dispatches them. Remove the
dispatch, the buffer and the shader together when the service is next touched.
The push constant keeps its 32 B layout (`nodeCount` plus padding) so the old
dispatch remains valid; only `nodeCount` is read.

Related: [`shaders/computation/octree/README.md`](../shaders/computation/octree/README.md),
[`shaders/includes/octree/API.md`](../shaders/includes/octree/API.md).
