# `src/render/passes/`

Per-subsystem render passes (water, solid, video, sdf, sky, tree, vegetation, octree, volumetric, matrix, debug, post, sceneview, indirect, brush, wind, foliage), each in its own folder with its README/API.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `brush/` | Submodule. |
| `debug/` | Submodule. |
| `foliage/` | Submodule. |
| `indirect/` | Submodule. |
| `octree/` | Submodule. |
| `matrix/` | [Matrix Digital Rain Sphere scene renderer](matrix/README.md): analytic sphere shell, GPU glyph rain, alpha-tested glyph shadow maps and source mask. |
| `post/` | Submodule. |
| `sceneview/` | Submodule. |
| `sdf/` | Submodule. |
| `sky/` | Submodule. |
| `solid/` | Submodule. |
| `tree/` | Submodule. |
| `vegetation/` | Submodule. |
| `video/` | Submodule. |
| `volumetric/` | [Shadow-aware volumetric sunlight / crepuscular-ray pass](volumetric/README.md). |
| `weather/` | Sparse world-space surface-water + GPU-rain compute service (`SurfaceWaterSim`: persistent SSBOs, four compute pipelines, Synchronization2 barriers). See [`weather/README.md`](weather/README.md). |
| `water/` | Submodule. |
| `wildlife/` | [CPU wildlife renderer/batcher](wildlife/README.md): procedural capsule/ellipsoid animal poses, species/representation batching, distance/quality LOD, frustum culling, stable-id pose cache and shared dynamic-SDF body cap; no new GPU pass/resources. |
| `wind/` | Submodule. |


## Phase 16 insect renderer

`src/render/passes/insects/` adds `InsectRenderer`, a CPU-side batcher for
individual insects, colony entrance mounds and count-scaled swarm/aggregate
markers into the shared `DynamicSdfBodyGpu` stream, with LOD/frustum culling/
pose-cache reuse/shared body cap and no new GPU resource. See
`src/render/passes/insects/README.md`.
