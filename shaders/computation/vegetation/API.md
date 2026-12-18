# `shaders/computation/vegetation/` API

Grass-pipeline compute interface: placement expands a packed chunk mesh into 32 B blade-tuft instances, and the bake pass writes the time-independent per-instance height scale into the auxiliary buffer.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `VegetationPlacement.comp` | `64 x 1 x 1` | [`VegetationRenderer.cpp`](../../../vulkan/renderer/vegetation/VegetationRenderer.cpp) | Reads set 0 bindings 0-1 (chunk-span vertices and indices) and 14–17 (material-mixing noise + tables, via `MaterialMixCore.glsl`); writes binding 2 (2 x `vec4` per instance) and binding 3 (`uint` emission counter). Push constant `PC` (48 B). One dispatch per chunk, `ceil(triangleCount / 64)`; only the counter is read back. Retained path: `useGpuPlacement` is forced off, so this dispatch does not run in the live pipeline. |
| `VegetationRendererBake.comp` | `64 x 1 x 1` | [`VegetationRenderer.cpp`](../../../vulkan/renderer/vegetation/VegetationRenderer.cpp) | Reads set 0 binding 0 (`vec4 instances[]`, 2 entries per instance) and writes binding 1 (`float heights[]`). Push constant `instanceCount` (4 B). Dispatched once for the live concatenated prefix, `ceil(instanceCount / 64)`, during consolidation before any draw. |

## Parameters

### `VegetationPlacement.comp` — push constant `PC`, 48 B (scalar)

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `triangleCount` | Triangles in the chunk span. |
| 4 | `uint` | `seed` | Chunk placement seed. |
| 8 | `uint` | `billboardCount` | Number of palette variants; host guarantees `>= 1`. |
| 12 | `uint` | `grassMaskLo` | Grass-material mask bits 0-31. |
| 16 | `uint` | `grassMaskHi` | Grass-material mask bits 32-63. |
| 20 | `uint` | `vertexCount` | Vertex slots in the bound window. |
| 24 | `uint` | `relVertexBase` | First pool element inside the bound vertex window. |
| 28 | `uint` | `relIndexBase` | First index inside the bound index window. |
| 32 | `uint` | `instanceCapacity` | Maximum instance records reserved for this chunk. |
| 36 | `float` | `density` | Instances per world-space unit of triangle area. |
| 40 | `uint` | `grassMaskLo2` | Grass-material mask bits 64-95. |
| 44 | `uint` | `grassMaskHi2` | Grass-material mask bits 96-127. |

Bindings:

| Binding | Declaration | Access | Layout |
|---------|-------------|--------|--------|
| 0 | `InVerts` | read | `vec4 verts[]`; 4 `vec4` = one 64 B `Vertex`. |
| 1 | `InIdx` | read | `uint indices[]`; chunk-local vertex slots (the shader adds `relVertexBase` when reading vertices). |
| 2 | `OutInst` | write | `vec4 instances[]`; 2 `vec4` per instance. |
| 3 | `Counter` | read/write | `uint count`; `atomicAdd` emission counter. |
| 14 | `mixNoiseArray` | read | `sampler2DArray`; precomputed seamless R8 mixing noise (declared through `MaterialMixCore.glsl` → `../noise/MixNoise.glsl`). The placement pipeline binds a combined image sampler here. |
| 15 | `MaterialGroups` | read | `MaterialGroupGpu materialGroups[]`; level-1 mixers, variations and vegetation density/tint. |
| 16 | `TerrainMixers` | read | `TerrainMixerGpu terrainMixers[]`; level-2 mixers and their group entries. |
| 17 | `MaterialMixRefs` | read | `MaterialMixRefGpu materialMixRefs[]`; one 16 B record per brush index. |

Packed vertex element (64 B, [`Vertex.hpp`](../../../math/geometry/Vertex.hpp)): `vec4[0]` = `position.xyz | color.x`, `vec4[1]` = `color.yz | texCoord.xy`, `vec4[2]` = `normal.xyz | brushIndex bits`, `vec4[3]` = `textureType | hsv`.

Instance record (32 B): `vec4[0]` = `vec4(position.xyz, float(billboardIndex) + rotationFraction)`, `vec4[1]` = `vec4(normal.xyz, float(dominantBrush))` — the normal's `.w` carries the dominant terrain material for the blade tint.

### `VegetationRendererBake.comp` — push constant `PC`, 4 B

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `instanceCount` | Live concatenated instances to bake. |

Bindings:

| Binding | Declaration | Access | Layout |
|---------|-------------|--------|--------|
| 0 | `Instances` | read | `vec4 instances[]`; instance `i` is `instances[i * 2]` and `instances[i * 2 + 1]`. |
| 1 | `Aux` | write | `float heights[]`; one baked height scale per instance. |

## Contracts

- Placement processes one chunk per dispatch: `ceil(triangleCount / 64)` groups. The vertex window is `relVertexBase .. relVertexBase + vertexCount`; indices are chunk-local vertex slots and are read from `relIndexBase .. relIndexBase + 3 * triangleCount`. Out-of-range indices are ignored.
- `Counter.count` is incremented with `atomicAdd` before the capacity check, so it reports attempted emissions and can exceed `instanceCapacity`; the host clamps it when publishing the chunk. Instance records beyond capacity are not written.
- `grassMaskLo`/`grassMaskHi`/`grassMaskLo2`/`grassMaskHi2` are the four 32-bit words of `sceneGrassBrushMask` (material indices 0-127); a brush is blade-bearing when its bit is set. The dominant-vertex test and the biome gate are part of this interface and must match [`GrassPlacement.hpp`](../../../utils/GrassPlacement.hpp).
- Placement is the GPU counterpart of `grass::collectSlots`/`placeInstances`: same area-weighted slot rule, per-triangle hash, barycentric sample, dominant-vertex brush test, biome gate and variant/rotation. The CPU uses `mt19937`, so the exact slot set may differ; the placement rule must not.
- Material-driven density: after the biome gate, `emitInstance()` calls `mixVegetationDensity(dominantBrush, pos, nrm, pos.y).x` and rejects the slot when `randFloat(rng) > clamp(density, 0, 1)`. That is the same two-level evaluation the terrain shader runs against the same bindings (14–17), so grass thins across a grass→rock transition instead of ending at a hard material boundary. The live CPU path applies the identical rule through `MaterialVegetationContext` and evaluates it once per surface node.
- Bindings 14–17 use the shared `MaterialMixManager` resources; the placement descriptor set is a **separate layout** (`VegetationRenderer::ensurePlacementPipeline()`, bindings 0–3 plus 14–17 in one set), not the scene set 0. They take the same records the solid pass reads, so both paths must be refreshed together when the library revision changes.
- The bake value is `0.6 + 0.8 * (perlin2(worldXZ * 0.008) * 0.5 + 0.5)`, matching `vegetationHeightScale()` in [`VegetationCommon.glsl`](../../includes/vegetation/VegetationCommon.glsl) with the same [`Perlin2D.glsl`](../../includes/noise/Perlin2D.glsl) source and operation order. Wind, density hash and trigonometry stay in the renderer shaders and are not baked.
- The bake runs synchronously inside `consolidateChunks` after the concatenated instance copy and before any draw reads the data; the auxiliary `heights[]` array and the concatenated instance buffer are written in lockstep and must keep identical indexing (`firstInstance`-compatible).
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../includes/solid/API.md`](../../includes/solid/API.md), [`../../includes/vegetation/README.md`](../../includes/vegetation/README.md), [`../../../vulkan/renderer/vegetation/API.md`](../../../vulkan/renderer/vegetation/API.md), [`../../../utils/GrassPlacement.hpp`](../../../utils/GrassPlacement.hpp), [`../../../docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).
