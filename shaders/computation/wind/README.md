# `shaders/computation/wind/`

GPU wind-trail particle simulation for [`src/render/passes/wind/`](../../../vulkan/renderer/wind/). One invocation per particle samples the shared 3D fBm wind field, advances the particle with an RK2 midpoint step, appends the new position to a time-stamped trail ring and respawns particles that leave the camera frustum. The same buffers feed the trail draw, so the simulation is a single persistent state rather than a per-frame copy.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `WindParticles.comp` | `local_size_x = 64`; samples `windSVF` (set 0 binding 27, the field shared with vegetation, fire, clouds and the wind isosurface renderer), integrates, writes the trail ring at the fixed `trail.y` sample interval, and respawns outside the frustum or beyond the particle far plane while clearing the trail. Dispatched by [`src/render/passes/wind/WindRenderer.cpp`](../../../vulkan/renderer/wind/WindRenderer.cpp). |

## Notes

- Particle state and trail samples use the record layout in [`../../includes/wind/WindParticle.glsl`](../../includes/wind/WindParticle.glsl); it is shared with `renderer/wind/WindTrail.vert`.
- `WIND_TRAIL_CAPACITY` (192) must stay in sync with `WindRenderer::kTrailCapacity` and the value the host writes into `WindParticlesUBO.trail.z` at dispatch time.
- Buffers are device-local and persist across frames: the host never touches particle data after initialization, so a trail survives the frame ring.
- Timing, spawn range and trail duration come from [`../../ubo/WindParticlesUBO.glsl`](../../ubo/WindParticlesUBO.glsl).
