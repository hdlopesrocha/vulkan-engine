# `shaders/includes/wind/` API

Shared wind-trail record layout: the per-particle state and trail-ring metadata written by the simulation and read by the trail renderer.

## Entry points / bindings

None. `WindParticle.glsl` declares no stage entry point and no descriptor binding; the consumer owns the buffers. It is included by [`../../computation/wind/WindParticles.comp`](../../computation/wind/WindParticles.comp) (writer) and [`../../renderer/wind/WindTrail.vert`](../../renderer/wind/WindTrail.vert) (reader).

## Functions

None.

## Types

| Type | Fields | Layout |
|------|--------|--------|
| `WindParticle` | `vec4 position` (xyz world position, w = seconds since last spawn), `uvec4 trail` (x = ring head/newest sample, y = valid sample count, z = RNG seed, w = flags, bit 0 = initialised/spawned), `vec4 sampleTime` (x = clock time of the last appended sample, yzw reserved) | std430, 48 B per particle |

`WIND_TRAIL_CAPACITY` = `192` valid trail samples per particle.

## Contracts

- The 48 B record is shared by the writer and reader; do not reorder or repack it.
- `WIND_TRAIL_CAPACITY` must stay in sync with `WindRenderer::kTrailCapacity` (`src/render/passes/wind/WindRenderer.hpp`) and with `WindParticlesUBO.trail.z`, which repeats it at dispatch time.
- The trail samples themselves live in the consumer's ring buffers (`trailSamples`, `trailSpeeds`), not in this struct.
- Timing, spawn range and trail duration live in [`../../ubo/WindParticlesUBO.glsl`](../../ubo/WindParticlesUBO.glsl); the wind velocity comes from [`../weather/WindField.glsl`](../weather/WindField.glsl).
- Related API: [`../API.md`](../API.md), [`../../ubo/API.md`](../../ubo/API.md), [`../weather/API.md`](../weather/API.md), [`../vegetation/API.md`](../vegetation/API.md).
