# `shaders/computation/vegetation/`

Compute passes for the grass pipeline. Both passes are dispatched by [`vulkan/renderer/vegetation/VegetationRenderer.cpp`](../../../vulkan/renderer/vegetation/VegetationRenderer.cpp): placement turns the GPU-resident chunk mesh into blade-tuft instances, and the bake pass precomputes the time-independent per-instance values the vertex shaders would otherwise evaluate once per vertex per pass.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `VegetationPlacement.comp` | Reads the solid chunk's packed vertex pool and index span, expands grass-touching triangles into area-weighted slots with a deterministic per-triangle hash, places each slot (barycentric sample, dominant-vertex brush test, biome gate, variant/rotation) and writes 32-byte instance records into the chunk's device-local buffer. Only the resulting count is read back. |
| `VegetationRendererBake.comp` | Evaluates the time-independent per-instance scalars once per chunk version; currently bakes `vegetationHeightScale` from 2D Perlin. Wind, density hash and trigonometry stay in the shaders. |

## Notes

- `VegetationPlacement.comp` is the GPU counterpart of [`utils/GrassPlacement.hpp`](../../../utils/GrassPlacement.hpp) (`collectSlots`); it replaces the CPU `mt19937` with a deterministic hash.
- `VegetationRendererBake.comp` uses the same `Perlin2D.glsl` source and operation order as the vertex shaders that consume the baked value, so results match up to FMA-contraction ulps.
- The bake runs synchronously inside `consolidateChunks` before any draw can reference the data, keeping the auxiliary and concatenated instance buffers in lockstep.
- Instance layouts and constants are shared with [`../../includes/vegetation/`](../../includes/vegetation/); the blade geometry must match `RendererUtils::kBladeCount` and `kBladeIndicesPerTuft`.
