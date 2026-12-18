# `shaders/computation/vegetation/`

Compute passes for the grass pipeline. Both passes are dispatched by [`src/render/passes/vegetation/VegetationRenderer.cpp`](../../../vulkan/renderer/vegetation/VegetationRenderer.cpp): placement turns the GPU-resident chunk mesh into blade-tuft instances, and the bake pass precomputes the time-independent per-instance values the vertex shaders would otherwise evaluate once per vertex per pass.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `VegetationPlacement.comp` | Reads the solid chunk's packed vertex pool and index span, expands grass-touching triangles into area-weighted slots with a deterministic per-triangle hash, places each slot (barycentric sample, dominant-vertex brush test, biome gate, material-driven density, variant/rotation) and writes 32-byte instance records into the chunk's device-local buffer. Only the resulting count is read back. |
| `VegetationRendererBake.comp` | Evaluates the time-independent per-instance scalars once per chunk version; currently bakes `vegetationHeightScale` from 2D Perlin. Wind, density hash and trigonometry stay in the shaders. |

## Notes

- `VegetationPlacement.comp` is the GPU counterpart of [`src/world/vegetation/GrassPlacement.hpp`](../../../utils/GrassPlacement.hpp) (`collectSlots`); it replaces the CPU `mt19937` with a deterministic hash.
- `VegetationRendererBake.comp` uses the same `Perlin2D.glsl` source and operation order as the vertex shaders that consume the baked value, so results match up to FMA-contraction ulps.
- The bake runs synchronously inside `consolidateChunks` before any draw can reference the data, keeping the auxiliary and concatenated instance buffers in lockstep.
- Instance layouts and constants are shared with [`../../includes/vegetation/`](../../includes/vegetation/); the blade geometry must match `RendererUtils::kBladeCount` and `kBladeIndicesPerTuft`.
- **Retained path, not the live one.** `VegetationRenderer::init()` forces `useGpuPlacement = false` because terrain no longer has a GPU chunk mesh (the packed solid pools the dispatch reads carry no terrain). Live grass is placed on the CPU by `app::VegetationSampler::buildVegetationSamples()` through `MaterialVegetationContext` and `grass::placeInstances()`. The compute path is kept because it is the reference implementation of the density rule and already has the material bindings wired.
- `VegetationPlacement.comp` includes [`../../includes/solid/MaterialMixCore.glsl`](../../includes/solid/MaterialMixCore.glsl), so it declares material-mixing bindings 14–17 — the same numbers and the same records the scene set 0 carries — and applies `mixVegetationDensity()`. Terrain shading and vegetation distribution therefore consume the exact same two-level blend weights (the placement pipeline's own set-0 layout is `0–3` plus `14–17`). Design note: [`docs/specs/material_mixing.md`](../../../docs/specs/material_mixing.md).
- The instance record is unchanged at 32 bytes: `vec4(position, variant + rotationFraction)` then `vec4(normal, float(dominantBrush))`, where the normal's `.w` carries the dominant terrain material for the blade tint.
