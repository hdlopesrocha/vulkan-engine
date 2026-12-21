# `src/geometry/materials/gpu_types/`

Packed std430 GPU mirrors for the material library. These records are the CPU
half of the shader declarations in
[`shaders/ssbo/SurfaceEffectStack.glsl`](../../../shaders/ssbo/README.md) and
use `static_assert` on every size and offset.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SurfaceEffectStackGpu.hpp` | 32-byte per-material stack directory for set 0 binding 47: `header` `(layerOffset, layerCount, geometryLayerCount, flags)` and `geometryBounds` `(maxBound, lipschitz, minWavelength, geometryActive)`, plus the 4096-stack / 1024-layer capacity constants and preview flag bits. |
| `SurfaceEffectLayerGpu.hpp` | 352-byte flat layer record for set 0 binding 48 (22 `vec4`/`uvec4` fields): info/type/mode/seed/flags, spatial/frequency, params, direction/orientation, mask shape/params/extra, sources, geometry depth/bound/wavelength/Lipschitz, smoothness/heightScale, channel intensities/coverage/scales/blends/material overrides, tint and emissive colour. Indices encode `-1` as `0xFFFFFFFF`. |

Related: [`src/geometry/materials/`](../README.md) owns the packer
(`SurfaceEffectGpuPack`) and validation; `src/render/gpu/resources/MaterialManager`
owns the GPU buffers and changed-range uploads.
