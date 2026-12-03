# `shaders/includes/wind/`

Shared record layout for the wind-trail system. The particle simulation writes the trail ring and the trail renderer reads it, so the per-particle state and ring stride are defined once here rather than duplicated in the two stages.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `WindParticle.glsl` | std430 `WindParticle` record (48 bytes: `position` with age in `.w`, `trail` ring head/count/seed/flags and the last sample time) plus `WIND_TRAIL_CAPACITY` (192). Trail samples themselves are stored in the ring buffer declared by the consumer shaders. |

## Notes

- Consumers: [`computation/wind/WindParticles.comp`](../../computation/wind/WindParticles.comp) (writes) and [`renderer/wind/WindTrail.vert`](../../renderer/wind/WindTrail.vert) (reads).
- `WIND_TRAIL_CAPACITY` must stay in sync with `WindRenderer::kTrailCapacity` in `vulkan/renderer/wind/WindRenderer.hpp` and with `WindParticlesUBO.trail.z`, which repeats it at dispatch time.
- Timing, spawn range and trail duration live in [`../../ubo/WindParticlesUBO.glsl`](../../ubo/WindParticlesUBO.glsl); the wind field itself is sampled through [`../vegetation/WindField.glsl`](../vegetation/WindField.glsl).
