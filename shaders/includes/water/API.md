# `shaders/includes/water/` API

Gerstner wave geometry and the shared per-pixel ripple normal for the water surface.

## Entry points / bindings

None. `Gerstner.glsl` is a pure function include with no descriptor bindings; it includes `WaterParamsNamed.glsl`, `WaterWaveField.glsl` and `Perlin.glsl`. The caller must supply the wind-blended wave direction and amplitude, normally from [`../vegetation/WindField.glsl`](../vegetation/WindField.glsl).

## Functions

- `WaterWaveField waterWaveField(vec3 xyz, float time, float depth, float amp, vec2 waveDirIn, WaterParamsNamed wp, bool withFoam, int octBudget, vec2 dPosdx, vec2 dPosdy)` — one wind-driven Gerstner swell: height, analytic gradient, horizontal displacement and shore-swell profile. Early-outs with a zero field when `!wp.enableWaves`, `amp <= 0` or `octBudget <= 0`.
- `vec3 waterRippleNormal(vec3 normal, vec3 baseN, vec3 basePos, vec2 waveDir, float time, WaterParamsNamed wp, float detail)` — fBm normal perturbation for the fragment stage, built in the tangent frame of the undisplaced base normal.

## Types

| Type | Fields | Contract |
|------|--------|----------|
| `WaterWaveField` | `float height`, `vec3 grad` (y = 0), `float foam`, `float contact`, `float calmMask`, `float swell`, `float swellSlope`, `float breaking`, `float steepness`, `vec2 disp` | Returned by `waterWaveField()`, declared in [`../../types/WaterWaveField.glsl`](../../types/WaterWaveField.glsl). `foam`/`contact` are 0 from this train; `breaking`/`steepness` are unused diagnostics. |

Constants: `WAVE_BANDS = 1`; `WAVE_BAND_K`, `WAVE_BAND_AMP`, `WAVE_BAND_STEEP`, `WAVE_BAND_PHASE` are the single-band arrays.

## Contracts

- Wave direction and amplitude are caller-supplied and already wind-blended; the train adds no direction of its own.
- The normal is the inverse-transpose Jacobian of the Gerstner sum (not finite differences), so the raster and raymarched paths agree. `waterRippleNormal()` uses the undisplaced base normal for its tangent frame.
- Parameters come through `WaterParamsNamed` (decoded from `WaterParams` in [`../../ssbo/WaterParams.glsl`](../../ssbo/WaterParams.glsl)); fields ending in `Scale` are 1/period and are converted at the upload boundary.
- Do not treat `foam`/`contact` as produced here; wind/pressure growth is the caller's responsibility.
- Consumer: [`../octree/RaymarchPrelude.glsl`](../octree/RaymarchPrelude.glsl) (`rmWaterSurface`) and the raster water vertex/TES stages. Related API: [`../API.md`](../API.md), [`../../types/API.md`](../../types/API.md), [`../../ssbo/API.md`](../../ssbo/API.md), [`../vegetation/API.md`](../vegetation/API.md).
