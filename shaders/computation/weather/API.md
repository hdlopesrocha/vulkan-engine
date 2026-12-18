# `shaders/computation/weather/` API

Fractal aurora compute passes: accumulate a deterministic chaos-game density/address histogram and resolve it into a 3-layer `RGBA32F` texture array consumed by the sky renderer.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `AuroraAccumulate.comp` | `64 x 1 x 1` | [`src/render/passes/sky/SkyRenderer.cpp`](../../../vulkan/renderer/sky/SkyRenderer.cpp) (`recordAuroraCompute()`) | Inputs: push constant `AuroraPush` (48 B); set 0 binding 0 `AuroraBins` read/write storage buffer. Dispatched `ceil(width * height * AURORA_CHAINS / 64) x 1 x 1` — 4096 groups / 262144 threads at 256x256 with `AURORA_CHAINS = 4`. |
| `AuroraResolve.comp` | `16 x 16 x 1` | [`src/render/passes/sky/SkyRenderer.cpp`](../../../vulkan/renderer/sky/SkyRenderer.cpp) (`recordAuroraCompute()`) | Inputs: push constant `AuroraPush` (48 B); set 0 binding 0 readonly `AuroraBins`; output: set 0 binding 1 `image2DArray` (`rgba32f`, writeonly). Dispatched `ceil(width / 16) x ceil(height / 16) x 1` — 256 groups at 256x256. |

## Parameters

### Push constant — `AuroraPush`, 48 B

Both passes declare the identical block:

```glsl
layout(push_constant) uniform AuroraPush {
    uint width;
    uint height;
    uint iterations;
    uint burnIn;
    float twist;
    float time;
    float coverage;
    float glow;
    uint frameLayer;
    uint pad0;
    uint pad1;
    uint pad2;
} pc;
```

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `uint` | `width` | Bins/texture width (256 on the host). |
| 4 | `uint` | `height` | Bins/texture height (256 on the host). |
| 8 | `uint` | `iterations` | Total chaos-game steps per orbit, clamped by the host to `<= 48` (`AURORA_MAX_ITERATIONS`). |
| 12 | `uint` | `burnIn` | Initial orbit steps discarded before binning. |
| 16 | `float` | `twist` | IFS twist angle scale (radians). |
| 20 | `float` | `time` | Aurora clock (s) driving the per-step twist phase `sin(time * 0.7 + i * 0.9)`. |
| 24 | `float` | `coverage` | 0..1 density threshold remap in the resolve pass. |
| 28 | `float` | `glow` | 0..1 weight of the 5x5 Gaussian neighbour blur added to the core. |
| 32 | `uint` | `frameLayer` | Destination layer of the 3-layer texture array; unused by the accumulate pass. |
| 36 | `uint` | `pad0` | Padding; keeps the 48 B layout. |
| 40 | `uint` | `pad1` | Padding. |
| 44 | `uint` | `pad2` | Padding. |

### Storage buffer — `AuroraBin`, set 0 binding 0

| Member | Type | Meaning |
|--------|------|---------|
| `density` | `uint` | Number of post-burn-in orbit points binned into this cell. Accumulated with `atomicAdd(..., 1u)`. |
| `address` | `uint` | Sum of quantized addresses `uint(clamp(address, 0, 1) * 255 + 0.5)` over the binned points. |

`layout(std430)`: 8 B stride, `width * height` elements. The resolve pass declares the same block `readonly`.

### Texture output — set 0 binding 1 (`AuroraResolve.comp` only)

`layout(rgba32f, set = 0, binding = 1) writeonly uniform image2DArray auroraOut;`

- `r` = glow-filtered density × `0.22` display gain.
- `g` = mean base-4 address in `[0, 1]` (`0` for empty bins).
- `b` = `0`, `a` = `1`.
- Layer index is `int(pc.frameLayer)`; the image is held in `VK_IMAGE_LAYOUT_GENERAL` by the host and performs no layout transitions.

## Contracts

- `AuroraAccumulate.comp` returns invocations whose global thread id is `>= pc.width * pc.height * uint(AURORA_CHAINS)`; each invocation runs ONE chain and bins into the shared `width x height` grid. The RNG is seeded from the unique thread id only (`pcgHash(thread + 0x9E3779B9u)`), so every frame replays the same orbits. The loop has a compile-time bound of `48` (`AURORA_MAX_ITERATIONS`) and breaks at `pc.iterations`; its start point is `(vec2(rand, rand) * 2 - 1) * 0.85` and `address` starts at `0`.
- Orbit mapping: pick `k` with `auroraIfsPick(rand)` (thresholds `0.255277`, `0.524694`, `0.784001` proportional to the `|det A|` of the four maps in `AuroraIfs.glsl`), apply `auroraIfsMap(k, p)`, then `auroraIfsTwist(p, pc.twist, sin(pc.time * 0.7 + i * 0.9))`, then `address = auroraIfsAddress(address, k)` (base-4: `fract((address + k) * 0.25)`). Points before `burnIn` are discarded. Points outside the unit uv square are skipped.
- Bin index: `u = (p.x + AURORA_EXTENT) / (2 * AURORA_EXTENT)`, `v = (p.y + AURORA_EXTENT) / (2 * AURORA_EXTENT)`, pixel clamped to `[0, width-1] x [0, height-1]`, `idx = y * width + x`. Quantized address adds `round(address * 255)`; worst case `255 * width * height * AURORA_CHAINS` stays inside `uint` at 256x256 (≈ 66.8M).
- `AuroraResolve.comp` returns invocations outside `width`/`height`. `samples = max(float(int(iterations) - int(burnIn)), 1.0)`, `scale = samples * float(AURORA_CHAINS)`, `coverage = clamp(pc.coverage, 0, 1)`, `threshold = (1 - coverage) * 2.5`, `invCov = 1 / max(coverage, 0.05)`. `raw(q) = float(density(q)) / scale` with `q` clamped to the grid.
- Core density: `smoothed = sum_{dx,dy in -1..1} wx * wy * raw(clamp(px + (dx,dy)))` with `w = [0.25, 0.5, 0.25]` (the 3x3 separable `[1, 2, 1] / 4` Gaussian), `d = 0.4 * raw(px) + 0.6 * smoothed`, `centerVal = sqrt(max(d - threshold, 0) * invCov)`.
- Glow: `blurred` is the 5x5 separable Gaussian convolution of `val(q) = sqrt(max(raw(q) - threshold, 0) * invCov)` (unsmoothed raw, `q` clamped) with weights `[0.0625, 0.25, 0.375, 0.25, 0.0625]` in both axes (25 constant-bound taps). `bright = 0.22 * (centerVal + 0.5 * clamp(pc.glow, 0, 1) * blurred)`. `avgAddr = density > 0 ? clamp(address / density / 255, 0, 1) : 0` from the centre bin.
- The passes share one descriptor set layout (binding 0 storage buffer, binding 1 storage image) and one push constant range (48 B). The host records them before the sky/solid passes while `aurora.enabled && intensity > 0`, with a storage-buffer/image barrier between the two dispatches and a compute→fragment barrier before the sky pass. Host resolution is 256x256 with 3 layers: 262144 accumulate threads (4096 groups of 64) and 256 resolve groups (16x16).
- Domain constants and maps: [`../../includes/weather/AuroraIfs.glsl`](../../includes/weather/AuroraIfs.glsl) / [`../../includes/weather/API.md`](../../includes/weather/API.md); sampler side: [`../../includes/weather/Aurora.glsl`](../../includes/weather/Aurora.glsl); related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../../docs/specs/weather.md`](../../../docs/specs/weather.md).
