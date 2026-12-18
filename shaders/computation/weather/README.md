# `shaders/computation/weather/`

GPU fractal aurora generation for [`src/render/passes/sky/`](../../../vulkan/renderer/sky/). The two passes implement Inigo Quilez's IFS-fractal technique as a real accumulated density field rather than a per-pixel splat: `AuroraAccumulate.comp` plays the chaos game per thread into a density/address bin buffer, and `AuroraResolve.comp` turns the bins into the 3-layer `RGBA32F` texture array that the sky shaders sample at set 0 binding 33.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `AuroraAccumulate.comp` | `local_size_x = 64`. `width * height * AURORA_CHAINS` invocations (262144 threads = 4096 groups at 256x256, 4 chains per bin). Each invocation owns one deterministic orbit seeded from its unique global thread id, evolves four affine contractions (`../../includes/weather/AuroraIfs.glsl`) with determinant-weighted selection, animated twist and base-4 address, and atomically bins every post-burn-in point into the shared `width x height` `bins` buffer (set 0 binding 0). Dispatched by `SkyRenderer` before the sky pass. |
| `AuroraResolve.comp` | `local_size_x = 16, local_size_y = 16`. `256` groups at 256x256. Reads the bins (set 0 binding 0, readonly), normalises by `samples * AURORA_CHAINS`, blends a 3x3 [1,2,1]/4 raw-density smoothing (`0.4 * raw + 0.6 * smoothed`) with the raw centre, applies the coverage threshold and a 5x5 separable Gaussian glow of the shaped raw density, and writes `r = glow-filtered density`, `g = mean base-4 address`, `b = 0`, `a = 1` to the `rgba32f` `image2DArray` layer `frameLayer` (set 0 binding 1). |

## Notes

- The shared domain constants (`AURORA_EXTENT = 1.2`, `AURORA_AZ_SPAN = 2.4`, `AURORA_EL_SPAN = 0.45`, `AURORA_EL_CENTER = 0.5`, `AURORA_LAYERS = 3`, `AURORA_MAX_ITERATIONS = 48`, `AURORA_CHAINS = 4`), the four affine maps (scaled so `sum |det A| ≈ 0.4991 < 1`), the determinant-weighted selection thresholds and the address recurrence live in [`../../includes/weather/AuroraIfs.glsl`](../../includes/weather/AuroraIfs.glsl). The domain constants are duplicated in `SkyRenderer.cpp` when it sizes the 256x256 texture and fills the push constants; keep both copies in sync.
- Bins store `uint density` and `uint address`, where each hit adds `round(address * 255)` so the resolve pass recovers the mean address as `address / (density * 255)`. `AURORA_CHAINS = 4` threads accumulate into the same bins; densities are normalised by `max(iterations - burnIn, 1) * 4`. Worst-case `255 * width * height * AURORA_CHAINS` stays within `uint` at 256x256 (≈ 66.8M).
- The texture array is 256x256 `RGBA32F` with 3 layers (one per frame in flight). `frameLayer` selects the written layer; the sky shaders read it through `sky.auroraFrame`. `SkyRenderer` keeps the image in `VK_IMAGE_LAYOUT_GENERAL`; neither compute pass performs layout transitions.
- Resolve smoothing: `raw(q)` is `density / scale`; the core density is `d = 0.4 * raw(px) + 0.6 * sum(wx * wy * raw(clamp(px + offset)))` with 3x3 weights `[1, 2, 1] / 4` per axis, then shaped as `sqrt(max(d - threshold, 0) * invCov)`. The glow blur is a 5x5 separable Gaussian (weights `[0.0625, 0.25, 0.375, 0.25, 0.0625]` per axis, 25 clamped taps) of the shaped unsmoothed `raw(q)`.
- Neither pass uses `Perlin.glsl` directly: `AuroraIfs.glsl` pulls the PCG hash and uint-to-unit-float helpers it reuses.
- Host dispatch, barriers and image ownership: [`src/render/passes/sky/`](../../../vulkan/renderer/sky/README.md) and [`../../../docs/specs/weather.md`](../../../docs/specs/weather.md).
