# `vulkan/pipeline/`

Small shader-side contract helpers shared by renderers and compute services. `ShaderStage` turns a cached `VkShaderModule` into a pipeline stage create-info; the push-constant structs are CPU mirrors of GLSL blocks so a `memcpy` or `vkCmdPushConstants` call lays the bytes out exactly as the shader expects.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `ShaderStage.hpp`, `ShaderStage.cpp` | `VkPipelineShaderStageCreateInfo` wrapper: sets `sType`, stage flag, module and entry point `"main"`. |
| `PerlinPushConstants.hpp` | 40-byte CPU mirror of the push-constant block in `shaders/computation/TextureMixer.comp`. |
| `VideoConvertPushConstants.hpp` | 96-byte CPU mirror of the YUV-to-RGBA block in `shaders/computation/video/VideoYuvToRgba.comp`: luma/chroma and destination sizes, colour matrix and offset. |
| `VideoTestShapePushConstants.hpp` | 64-byte CPU mirror of the `VideoTestPush` block in `shaders/renderer/video/VideoTestShape.frag`: viewport, sphere centre/radius, video slot/material index and triplanar colour scale. |

## Notes

- All three push-constant blocks stay within the 128-byte guaranteed Vulkan limit; `VideoConvertPushConstants` is 96 bytes, `VideoTestShapePushConstants` 64 bytes and `PerlinPushConstants` 40 bytes.
- Field order and padding are part of the shader contract: change the C++ struct and the matching `.comp`/`.frag` block together.
- Pipeline objects themselves are not created here; renderers call `VulkanApp::createGraphicsPipeline*` and compile under `core/PipelineCompileLock.hpp`.
