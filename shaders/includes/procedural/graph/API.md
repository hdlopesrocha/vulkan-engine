# `shaders/includes/procedural/graph/` API

- `ProcGraphCommon.glsl`: `PROC_GRAPH_MAX_NODES=24`, `PROC_GRAPH_NO_INPUT=0xFFFFFFFFu`, op constants `PROC_GRAPH_OP_*` 0..56; `struct ProcGraphDomain`; `procGraphResetDomain()`, `procGraphRotateEuler(vec3, vec3)`, `procGraphLocalPoint(ProcGraphDomain, vec3, out float)`.
- `ProcGraphPrimitives.glsl`: `float procGraphPrimitive(uint op, vec3 p, vec4 a, vec4 b, float seed)`.
- `ProcGraphNoise.glsl`: `float procGraphTileNoise(uint op, vec3 q, vec3 freq, float octaves, float jitter, float seed)`, `float procGraphTileNoiseLod(..., float qPixel)`.
- `ProcGraphValue.glsl`: geometry-only `ProcGraphValue { sd, mask }`; full `ProcGraphValue { sd, mask, height, albedo, roughness, metallic, wetness, ao, water, wet, weights }`; `ProcGraphSample`; `procGraphMaterialWeights`, `procGraphMaterialValue`, `procGraphBlendMaterial`, `procGraphBlendValue`.
- `ProcGraphMaterialTint.glsl`: `void procGraphApplyMaterialTint(inout ProcGraphValue v, bool useEntryGraphs, int graphIndex, uint mat, float strength, float freq, float noise)`.

## Bounds helpers (`ProcGraphCommon.glsl`)

- `PROC_GRAPH_DEFINITION_COUNT = 113`, `PROC_GRAPH_ENTRY_COUNT = 8`.
- `bool procGraphIndexValid(bool useEntryGraphs, int graphIndex)` — true only for an index inside the fixed `definitionGraphs[113]` or `entryGraphs[8]` table. `ProceduralMaterialScene.glsl` guards every graph lookup with this helper; graph-less material bases (including dedicated stadium bases 199--252) never read past the 113-entry definition table.
