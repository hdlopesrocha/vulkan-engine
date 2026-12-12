# `vulkan/pipeline/` API

Shader-stage construction and the CPU-side push-constant blocks shared with compute shaders.

## Classes

### `ShaderStage` (`ShaderStage.hpp`)

`VkPipelineShaderStageCreateInfo` wrapper that fills `sType`, stage, module and entry point `"main"`.

- `ShaderStage() = default`.
- `ShaderStage(VkShaderModule module, VkShaderStageFlagBits stage)` — initializes `info` for the given module/stage.
- Public field: `VkPipelineShaderStageCreateInfo info{}`.

## Structs and enums

| Type | Header | Fields / values | Notes |
|---|---|---|---|
| `PerlinPushConstants` | `PerlinPushConstants.hpp` | `float scale` @0; `float octaves` @4; `float persistence` @8; `float lacunarity` @12; `uint32_t seed` @16; `float brightness` @20; `float contrast` @24; `uint32_t textureSize` @28; `float time` @32; `uint32_t debugOutput` @36 | 40-byte mirror of the push-constant block in `shaders/computation/TextureMixer.comp`; `debugOutput` is unused padding. |
| `VideoConvertPushConstants` | `VideoConvertPushConstants.hpp` | `int32_t lumaWidth = 0`, `lumaHeight = 0`, `chromaWidth = 0`, `chromaHeight = 0`, `dstWidth = 0`, `dstHeight = 0`, `padding0 = 0`, `padding1 = 0`; `float offset[3]`; `float padding2`; `float matrixRow0[3]`, `padding3`, `matrixRow1[3]`, `padding4`, `matrixRow2[3]`, `padding5` | 96-byte mirror of the YUV-to-RGBA block in `shaders/computation/video/VideoYuvToRgba.comp`; `rgb = matrix * (Y, U, V) + offset`. |
| `VideoTestShapePushConstants` | `VideoTestShapePushConstants.hpp` | `glm::vec4 viewport` @0 (xy target extent); `glm::vec4 sphere` @16 (xyz centre, w radius for spheres / half extent for cubes); `glm::ivec4 params` @32 (x video slot, y material index, zw reserved) | 48-byte mirror of the `VideoTestPush` blocks in `shaders/renderer/video/VideoTestShape.frag` and `VideoTestCube.frag`; `static_assert` fixes the size. |

## Free functions

This folder declares no free functions.

## Contracts

- Field order and padding are part of the shader contract; change the C++ struct and the matching `.comp`/`.frag` block together.
- All three push-constant blocks fit the 128-byte guaranteed Vulkan limit (`PerlinPushConstants` 40 B, `VideoConvertPushConstants` 96 B, `VideoTestShapePushConstants` 48 B).
- Pipelines are not created here; renderers call `VulkanApp::createGraphicsPipeline*` under `core/PipelineCompileLock.hpp`.
- Related APIs: [`../core/API.md`](../core/API.md) (`VulkanApp::createGraphicsPipeline*`), [`../../shaders/computation/TextureMixer.comp`](../../shaders/computation/TextureMixer.comp), [`../../shaders/computation/video/VideoYuvToRgba.comp`](../../shaders/computation/video/VideoYuvToRgba.comp).
