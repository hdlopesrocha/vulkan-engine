# `shaders/computation/` API

Compute-pass index: the per-subsystem compute interfaces under `indirect/`, `octree/`, `physics/`, `src/world/vegetation/`, `video/`, `src/world/weather/`, `wind/` and `procedural/`.

## Subfolder APIs

| Folder | API | Interface summary |
|--------|-----|-------------------|
| `indirect/` | [indirect/API.md](indirect/API.md) | Solid/vegetation/SDF/bbox frustum culling and compaction into indirect `DrawCmd` streams. |
| `octree/` | [octree/API.md](octree/API.md) | GPU octree virtual refinement, Surface-Nets topology into packed pools and raymarch payload derivation. |
| `physics/` | [physics/API.md](physics/API.md) | Generic particle simulation: spawn/integrate, spatial hash, contacts and solve/finalize. |
| `src/world/vegetation/` | [src/world/vegetation/API.md](src/world/vegetation/API.md) | GPU grass placement from packed chunk geometry and the per-instance height bake. |
| `video/` | [video/API.md](video/API.md) | Packed NV12 frame to RGBA8 layer conversion plus a derived R8 roughness map. |
| `src/world/weather/` | [src/world/weather/API.md](src/world/weather/API.md) | Aurora IFS chaos-game density/address accumulation and resolve into the 3-layer RGBA32F sky texture (48 B push constants, set 0 bindings 0/1). |
| `wind/` | [wind/API.md](wind/API.md) | Persistent wind-trail particle advection in the shared `windSVF` field. |
| `procedural/` | [procedural/API.md](procedural/API.md) | GPU procedural material 3D SDF slice generator: surface/albedo pass, normal/height/roughness/AO pass and combined preview (8x8 workgroups, 8-binding set 0 layout; binding 0 profile SSBO, 1–7 storage images). |

## Contracts

- Subfolder contracts live in each subfolder API above. Shared byte layouts: [`../ubo/API.md`](../ubo/API.md), [`../ssbo/API.md`](../ssbo/API.md); include mirroring rule: [`../../AGENTS.md`](../../AGENTS.md). Folder overview: [`README.md`](README.md).

- `weather/SurfaceWaterGround.comp`, `weather/RainParticles.comp`, `weather/SurfaceWaterAccumulate.comp`, `weather/SurfaceWaterRedistribute.comp` — surface-water/GPU-rain compute passes (see `weather/API.md`).
