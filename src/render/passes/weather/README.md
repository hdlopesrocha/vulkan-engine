# `src/render/passes/weather/`

GPU compute service for the thunderstorm rainfall and sparse world-space surface-water simulation. Owns persistent buffers (main sparse tile pool, scratch Jacobi copy, rain particles, quantised impacts, stats, flattened world-SDF region tables) and four compute pipelines (`SurfaceWaterGround`, `RainParticles`, `SurfaceWaterAccumulate`, `SurfaceWaterRedistribute`). No per-frame allocations; params/tile headers are updated on the GPU timeline with `vkCmdUpdateBuffer`, impacts are cleared with `vkCmdFillBuffer`, and Synchronization2 barriers connect transfer -> compute -> compute -> fragment shading.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SurfaceWaterSim.hpp` | `SurfaceWaterSim` service: `init/destroy`, `configure(poolTilesX,poolTilesZ,tileCells)`, `uploadRegion(nodes)`, `dispatch(cmd, FrameConfig)` with optional `TimestampRecorder` callback sink; exposes persistent buffer handles and cell layout. |
| `SurfaceWaterSim.cpp` | Vulkan descriptor layout (bindings 0..10, 27), pipeline creation, buffer lifecycle with safe descriptor rebinding/wait-idle on resize, region/SDF uploads, pass dispatch, Synchronization2 barriers. |

## Related

- GPU records: [`../../gpu/ssbo/SurfaceWaterGpu.hpp`](../../gpu/ssbo/SurfaceWaterGpu.hpp)
- Compute shaders: [`../../../../shaders/computation/weather/`](../../../../shaders/computation/weather/README.md)
- App coordinator: [`../../../app/controllers/SurfaceWaterController.hpp`](../../../app/controllers/SurfaceWaterController.hpp)
- Specification: [`../../../../docs/specs/surface_water_thunderstorm.md`](../../../../docs/specs/surface_water_thunderstorm.md)
