# `shaders/includes/procedural/graph/` — shared GPU SDF graph interpreter code

Common building blocks of `ProceduralSdfGraph.glsl` (the bounded 24-node
sequential DAG interpreter).

| File | Purpose |
|---|---|
| `ProcGraphCommon.glsl` | Graph op-id constants mirroring `ProceduralSdfNodeOp.hpp`, table bounds constants (`PROC_GRAPH_DEFINITION_COUNT=113`, `PROC_GRAPH_ENTRY_COUNT=8`, `procGraphIndexValid`), `ProcGraphDomain` state, `procGraphResetDomain`, `procGraphRotateEuler`, periodic cell-local mapping `procGraphLocalPoint`. |
| `ProcGraphPrimitives.glsl` | `procGraphPrimitive` dispatch over 16 graph primitive/adapter ops reading the shared `ProcSd*` library. |
| `ProcGraphNoise.glsl` | Periodic graph noise dispatch (`procGraphTileNoise`) and distance-filtered `procGraphTileNoiseLod`. |
| `ProcGraphValue.glsl` | `ProcGraphValue`/`ProcGraphSample` records (geometry-only reduced value under `OCTREE_PROCEDURAL_GEOMETRY_ONLY`), material slot weights/value and `procGraphBlendMaterial`/`procGraphBlendValue`. |
| `ProcGraphMaterialTint.glsl` | `procGraphApplyMaterialTint` material-assignment operator. |

Realism effects live one-per-file in `../effects/`; structural displacement
effects live one-per-file in `../effects/` with the shared
`ProcGraphDisplacement.glsl` dispatcher.
