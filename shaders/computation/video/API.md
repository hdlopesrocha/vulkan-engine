# `shaders/computation/video/` API

Video-frame conversion interface: one set-0 dispatch converts a packed 4:2:0 frame into the RGBA8 albedo layer and writes the derived R8 roughness layer.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `VideoYuvToRgba.comp` | `16 x 16 x 1` | [`VideoTextureService.cpp`](../../../services/VideoTextureService.cpp) | Reads set 0 binding 0 (`sampler2D yuvPlane`, packed R8); writes binding 1 (`image2D targetLayer`, RGBA8 albedo) and binding 2 (`image2D derivedLayer`, R8 roughness). Push constant `pc` (96 B). Dispatched `ceil(dstW / 16) x ceil(dstH / 16) x 1`, once per uploaded frame. |

## Parameters

### Push constants — `layout(push_constant) VideoConvert`, 96 B

CPU twin: [`VideoConvertPushConstants`](../../../vulkan/pipeline/VideoConvertPushConstants.hpp).

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `ivec4` | `lumaSize` | `x` = luma width, `y` = luma height, `z` = chroma width, `w` = chroma height (chroma samples). |
| 16 | `ivec4` | `dstSize` | `x` = target-layer width, `y` = target-layer height; `zw` unused. |
| 32 | `vec4` | `yuvOffset` | `xyz` = colour-matrix offset; `w` unused. |
| 48 | `vec4` | `matrixRow0` | Row 0 of the 3x3 YUV-to-RGB matrix; `xyz` used. |
| 64 | `vec4` | `matrixRow1` | Row 1; `xyz` used. |
| 80 | `vec4` | `matrixRow2` | Row 2; `xyz` used. |

### Descriptor bindings — set 0

| Binding | Declaration | Access | Layout / role |
|---------|-------------|--------|---------------|
| 0 | `yuvPlane` | read | `sampler2D`, `R8_UNORM`; packed luma rows followed by interleaved U/V rows. |
| 1 | `targetLayer` | write | `image2D`, `rgba8`; single-layer view of the video albedo array, stored as linear values. |
| 2 | `derivedLayer` | write | `image2D`, `r8`; single-layer view of the derived `R8_UNORM` roughness array, no mips. |

## Contracts

- `yuvPlane` is one R8 image with width `lumaSize.x` and height `lumaSize.y + lumaSize.y / 2`. Rows `[0, lumaSize.y)` hold luma; rows `[lumaSize.y, ...)` hold interleaved chroma pairs, so chroma sample `(cx, cy)` is U at texel `(2 * cx, lumaSize.y + cy)` and V at `(2 * cx + 1, lumaSize.y + cy)`. Planar `yuv420p` frames are interleaved into this NV12 byte layout by the uploader; decoded dimensions must be even.
- `pc.lumaSize.zw` are chroma dimensions in samples; `pc.dstSize.xy` is the target layer size. `dstSize.zw` is unused. Sampling is `texelFetch` plus manual bilinear, because the packed plane cannot use hardware filtering across the luma/chroma boundary.
- The output `rgb = matrix * (Y, U, V) + yuvOffset.xyz` is clamped to `[0, 1]`, converted sRGB to linear, and stored in `targetLayer` with alpha `1.0`. The CPU supplies BT.601/709/2020 and limited/full-range coefficients in the matrix and offset.
- `derivedLayer` stores one scalar roughness value (`R`; the other components are written as 0 and ignored) derived from luma contrast. The sampled array view remaps `(R,R,R,R)`, so the video layer and shape shaders keep reading `.a` for roughness. The Albedo-derived bump/carving height field remains the only source of surface relief.
- Dispatch dimensions come from `dstSize.xy`, not the decoded frame size; invocations outside `dstSize.xy` return.
- The host transitions `targetLayer`/`derivedLayer` to `GENERAL` for the dispatch, then `derivedLayer` directly to `SHADER_READ_ONLY_OPTIMAL` and `targetLayer` through `TRANSFER_DST_OPTIMAL`, regenerates the albedo mip chain (capped at 8 levels) and ends in `SHADER_READ_ONLY_OPTIMAL`. The packed `yuvPlane` is `SHADER_READ_ONLY_OPTIMAL`.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../../services/VideoTextureService.hpp`](../../../services/VideoTextureService.hpp), [`../../../docs/specs/videos.md`](../../../docs/specs/videos.md), [`../../../vulkan/renderer/video/API.md`](../../../vulkan/renderer/video/API.md).
