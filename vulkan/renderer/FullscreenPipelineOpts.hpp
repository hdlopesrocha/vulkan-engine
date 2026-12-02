#pragma once

#include <cstdint>
#include <vector>
#include <vulkan/vulkan.h>

namespace RendererUtils {

// Options for buildFullscreenPipeline. All defaults match a standard
// fullscreen-triangle pass: fill, no cull, CCW, depth disabled, no blend.
struct FullscreenPipelineOpts {
    VkPolygonMode  polygonMode     = VK_POLYGON_MODE_FILL;
    VkCullModeFlags cullMode       = VK_CULL_MODE_NONE;
    VkFrontFace    frontFace       = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    bool           depthTestEnable  = false;
    bool           depthWriteEnable = false;
    VkCompareOp    depthCompareOp   = VK_COMPARE_OP_LESS_OR_EQUAL;
    uint32_t       colorAttachmentCount = 1;
    // Per-attachment colour formats for a multi-target pass (R1 hit record:
    // three RGBA32F attachments). When non-empty this is the authoritative
    // list: colorAttachmentCount is taken from it and the single
    // `colorFormat` argument of buildFullscreenPipeline is ignored. Both the
    // pipeline-rendering format array and the per-attachment colour-blend
    // array are sized from it (a pipeline with N attachments needs N entries
    // in both).
    std::vector<VkFormat> colorFormats = {};
    bool           blendEnable      = false;
    // VK_EXT_descriptor_buffer: when true the pipeline is created with
    // VK_PIPELINE_CREATE_DESCRIPTOR_BUFFER_BIT_EXT (VUID-vkCmdDraw-None-08117
    // requires it for vkCmdSetDescriptorBufferOffsetsEXT binds).
    bool           descriptorBuffer = false;
};

} // namespace RendererUtils
