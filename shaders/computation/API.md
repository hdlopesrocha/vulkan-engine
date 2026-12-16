# `shaders/computation/` API

Compute-pass index: the root texture-array layer generator plus the per-subsystem compute interfaces under `brush/`, `indirect/`, `octree/`, `physics/`, `vegetation/`, `video/`, `weather/` and `wind/`.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `TextureMixer.comp` | `16 x 16 x 1` | [`services/TextureMixer.cpp`](../../services/TextureMixer.cpp) | Inputs: set 0 bindings 1-3 and 6-7 (primary albedo/normal/bump/roughness/AO single-layer views), bindings 10-14 (the same five maps from the secondary layer), all `sampler2D`; push constant `params` (40 B). Outputs: set 0 bindings 0, 4, 5, 8, 9, the target layer's albedo/normal/bump/roughness/AO single-layer `rgba8` `image2D` views. |

### Subfolder APIs

| Folder | API | Interface summary |
|--------|-----|-------------------|
| `brush/` | [brush/API.md](brush/API.md) | Evaluate a compiled recursive brush program at an array of world positions. |
| `indirect/` | [indirect/API.md](indirect/API.md) | Solid/vegetation/SDF/bbox frustum culling and compaction into indirect `DrawCmd` streams. |
| `octree/` | [octree/API.md](octree/API.md) | GPU octree virtual refinement, Surface-Nets topology into packed pools and raymarch payload derivation. |
| `physics/` | [physics/API.md](physics/API.md) | Generic particle simulation: spawn/integrate, spatial hash, contacts and solve/finalize. |
| `vegetation/` | [vegetation/API.md](vegetation/API.md) | GPU grass placement from packed chunk geometry and the per-instance height bake. |
| `video/` | [video/API.md](video/API.md) | Packed NV12 frame to RGBA8 layer conversion plus a derived R8 roughness map. |
| `weather/` | [weather/API.md](weather/API.md) | Aurora IFS chaos-game density/address accumulation and resolve into the 3-layer RGBA32F sky texture (48 B push constants, set 0 bindings 0/1). |
| `wind/` | [wind/API.md](wind/API.md) | Persistent wind-trail particle advection in the shared `windSVF` field. |
| `procedural/` | [procedural/API.md](procedural/API.md) | GPU procedural material 3D SDF slice generator: surface/albedo pass, normal/height/roughness/AO pass and combined preview (8x8 workgroups, 8-binding set 0 layout; binding 0 profile SSBO, 1–7 storage images). |

## Parameters

`TextureMixer.comp` declares one push-constant block and one set-0 descriptor set; the subfolder API files list their own.

Push constant `params` — 40 B, CPU twin [`PerlinPushConstants`](../../vulkan/pipeline/PerlinPushConstants.hpp):

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `float` | `scale` | Noise scale and seamless XY period. |
| 4 | `float` | `octaves` | fBm octave count. |
| 8 | `float` | `persistence` | Per-octave amplitude multiplier. |
| 12 | `float` | `lacunarity` | Per-octave frequency multiplier. |
| 16 | `uint` | `seed` | Hash seed. |
| 20 | `float` | `brightness` | Additive blend bias. |
| 24 | `float` | `contrast` | Blend contrast around 0.5. |
| 28 | `uint` | `textureSize` | Size for seamless wrapping. |
| 32 | `float` | `time` | Noise-evolution Z coordinate. |
| 36 | `uint` | `debugOutput` | Unused; keeps the 40 B layout. |

Descriptor set 0 — every view is a single-layer 2D view selected by the CPU descriptor set:

| Binding | Declaration | Access | Role |
|---------|-------------|--------|------|
| 0 | `image2D albedoResultImage` (`rgba8`) | write | Target albedo layer. |
| 1 | `sampler2D albedoArray` | read, LOD 0 | Primary albedo layer. |
| 2 | `sampler2D normalArray` | read, LOD 0 | Primary normal layer. |
| 3 | `sampler2D bumpArray` | read, LOD 0 | Primary bump layer. |
| 4 | `image2D normalResultImage` (`rgba8`) | write | Target normal layer. |
| 5 | `image2D bumpResultImage` (`rgba8`) | write | Target bump layer. |
| 6 | `sampler2D roughnessArray` | read, LOD 0 | Primary roughness layer. |
| 7 | `sampler2D aoArray` | read, LOD 0 | Primary AO layer. |
| 8 | `image2D roughnessResultImage` (`rgba8`) | write | Target roughness layer. |
| 9 | `image2D aoResultImage` (`rgba8`) | write | Target AO layer. |
| 10 | `sampler2D albedoArraySecondary` | read, LOD 0 | Secondary albedo layer. |
| 11 | `sampler2D normalArraySecondary` | read, LOD 0 | Secondary normal layer. |
| 12 | `sampler2D bumpArraySecondary` | read, LOD 0 | Secondary bump layer. |
| 13 | `sampler2D roughnessArraySecondary` | read, LOD 0 | Secondary roughness layer. |
| 14 | `sampler2D aoArraySecondary` | read, LOD 0 | Secondary AO layer. |

## Contracts

- `TextureMixer.comp` dispatches `ceil(texW / 16) x ceil(texH / 16) x 1`; invocations outside `imageSize(albedoResultImage)` return.
- Bindings 1-3 and 6-7 (primary) and 10-14 (secondary) are sampled at LOD 0 and stay in `SHADER_READ_ONLY_OPTIMAL`; only the target layer moves to `GENERAL` for the dispatch, then through `TRANSFER_DST_OPTIMAL` for its mip chain back to `SHADER_READ_ONLY_OPTIMAL`.
- All five destination images are `rgba8` and receive linear UNORM values; the pass performs no sRGB encode.
- The dispatch is recorded synchronously inside `runSingleTimeCommands`; no in-flight frame references the descriptor set or the target layer while it is in `GENERAL`.
- Subfolder contracts live in each subfolder API above. Shared byte layouts: [`../ubo/API.md`](../ubo/API.md), [`../ssbo/API.md`](../ssbo/API.md); include mirroring rule: [`../../AGENTS.md`](../../AGENTS.md). Folder overview: [`README.md`](README.md).
