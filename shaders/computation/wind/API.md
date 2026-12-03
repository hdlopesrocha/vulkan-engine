# `shaders/computation/wind/` API

Persistent wind-trail particle interface: one set-0 dispatch advances every particle through the shared `windSVF` field, appends time-stamped trail samples and respawns particles outside the view frustum.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `WindParticles.comp` | `64 x 1 x 1` | [`WindRenderer.cpp`](../../../vulkan/renderer/wind/WindRenderer.cpp) | Reads set 0 binding 0 (`WindParticlesBlock`), binding 27 (`WindFieldBlock`), and bindings 1-3 (particle state, trail positions/times, trail speeds); writes bindings 1-3. No push constants. Dispatched `ceil(particleCount / 64) x 1 x 1`, with `particleCount = wp.timing.z`. |

## Parameters

### Uniform block — `WindParticlesBlock`, set 0 binding 0, `std140`

[`WindParticlesUBO`](../../ubo/WindParticlesUBO.glsl), 224 B (CPU twin [`WindParticlesUBO.hpp`](../../../vulkan/ubo/WindParticlesUBO.hpp)).

| Offset | Type | Field | Meaning |
|--------|------|-------|---------|
| 0 | `mat4` | `viewProjection` | World-to-clip matrix for the frustum/containment test. |
| 64 | `mat4` | `invViewProjection` | Clip-to-world matrix for respawning inside the view. |
| 128 | `vec4` | `timing` | `x` = wind clock (s), `y` = dt (s), `z` = particle count, `w` = spawn/frame seed. |
| 144 | `vec4` | `trail` | `x` = trail duration (s), `y` = fixed sample interval (s), `z` = ring capacity, `w` = width (px). |
| 160 | `vec4` | `style` | `x` = speed for full red (m/s), `y` = peak opacity, `zw` reserved. |
| 176 | `vec4` | `spawn` | `x` = spawn near (m), `y` = spawn far plane (m, clamped to the camera far plane), `z` = viewport width (px), `w` = height (px). |
| 192 | `vec4` | `cameraPosition` | `xyz` = camera world position (respawn ray origin and far-plane test); `w` unused. |
| 208 | `vec4` | `extra` | `x` = frustum margin, `y` = fade-in seconds, `z` = wind-enabled flag, `w` reserved. |

### Descriptor bindings — set 0

| Binding | Declaration | Access | Layout |
|---------|-------------|--------|--------|
| 0 | `WindParticlesBlock` | read | `WindParticlesUBO wp` (224 B, `std140`). |
| 1 | `Particles` | read/write | `WindParticle particles[]` (48 B stride; [`WindParticle.glsl`](../../includes/wind/WindParticle.glsl)). |
| 2 | `TrailSamples` | read/write | `vec4 trailSamples[]`; `xyz` = world position, `w` = absolute sample time (s). |
| 3 | `TrailSpeeds` | read/write | `float trailSpeeds[]`; wind speed (m/s) at each trail sample. |
| 27 | `WindFieldBlock` | read | `WindField windField` (320 B, `std140`; [`WindField.glsl`](../../includes/vegetation/WindField.glsl)). |

`WindParticle` is 48 B: `vec4 position` (`xyz` world position, `w` = seconds since last spawn), `uvec4 trail` (`x` = ring head, `y` = valid sample count, `z` = per-particle RNG seed, `w` = flags; bit 0 = initialised), `vec4 sampleTime` (`x` = clock time of the last appended sample, `yzw` reserved). `WIND_TRAIL_CAPACITY = 192`.

## Contracts

- The host dispatches `ceil(particleCount / 64) x 1 x 1`; the shader reads the count from `wp.timing.z` and returns invocations at or beyond it. `particleCount` must not exceed the state/trail buffer allocations.
- Trail sample `i` lives at `trailSamples[i * WIND_TRAIL_CAPACITY + head]` and `trailSpeeds[i * WIND_TRAIL_CAPACITY + head]`; both arrays must be sized for `particleCount * WIND_TRAIL_CAPACITY`. `WIND_TRAIL_CAPACITY` (192) must stay equal to `WindRenderer::kTrailCapacity` and the host value written into `wp.trail.z`.
- The state and trail buffers are device-local and persistent across frames: the host initialises them once and never touches particle data afterwards, so a trail survives the frame ring. The trail ring is cleared on respawn.
- `wp.trail.y` is the fixed sample interval; trail length in seconds is independent of the frame rate. `wp.timing.y` is clamped in-shader to `0.1` s so a hitch cannot teleport particles.
- Respawning uses `wp.invViewProjection` to unproject a point on the far plane, samples a distance in `[wp.spawn.x, wp.spawn.y]`, and clears the trail. `wp.extra.x` widens the lateral frustum test; `wp.extra.z < 0.5` holds particles in place (the vegetation wind-enabled gate).
- The dispatch requires a barrier before it: host UBO writes and the previous frame's compute writes must be visible to the compute stage, and previous trail-draw reads must complete before the write-after-read. After it, a compute-to-vertex/fragment barrier publishes the new state to the trail draw. See [`WindRenderer.cpp`](../../../vulkan/renderer/wind/WindRenderer.cpp).
- `windSVF` is the shared field contract in [`WindField.glsl`](../../includes/vegetation/WindField.glsl): the same function, binding 27 and field data are used by vegetation, fire, clouds and the wind isosurface renderer. The field block is 320 B and is not modified by this pass.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../includes/wind/README.md`](../../includes/wind/README.md), [`../../renderer/wind/README.md`](../../renderer/wind/README.md), [`../../../vulkan/renderer/wind/README.md`](../../../vulkan/renderer/wind/README.md).
