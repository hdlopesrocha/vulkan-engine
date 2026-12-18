#pragma once

#include "src/render/gpu/pipeline/ShaderStageKey.hpp"

#include <vulkan/vulkan.h>

#include <array>
#include <cstdint>
#include <vector>

// Canonical, address-independent description of a graphics pipeline. Every
// field that affects compilation or Vulkan pipeline compatibility is included;
// the VkPipelineLayout is represented by its canonical layout key so two
// equal layouts resolve to the same pipeline description.
struct GraphicsPipelineDesc {
    struct VertexBinding {
        uint32_t binding = 0;
        uint32_t stride = 0;
        VkVertexInputRate inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        bool operator==(const VertexBinding& other) const = default;
    };

    struct VertexAttribute {
        uint32_t location = 0;
        uint32_t binding = 0;
        VkFormat format = VK_FORMAT_UNDEFINED;
        uint32_t offset = 0;
        bool operator==(const VertexAttribute& other) const = default;
    };

    struct StencilOpState {
        VkStencilOp failOp = VK_STENCIL_OP_KEEP;
        VkStencilOp passOp = VK_STENCIL_OP_KEEP;
        VkStencilOp depthFailOp = VK_STENCIL_OP_KEEP;
        VkCompareOp compareOp = VK_COMPARE_OP_NEVER;
        uint32_t compareMask = 0;
        uint32_t writeMask = 0;
        uint32_t reference = 0;
        bool operator==(const StencilOpState& other) const = default;
    };

    struct ColorBlendAttachment {
        VkBool32 blendEnable = VK_FALSE;
        VkBlendFactor srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        VkBlendFactor dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
        VkBlendOp colorBlendOp = VK_BLEND_OP_ADD;
        VkBlendFactor srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        VkBlendFactor dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        VkBlendOp alphaBlendOp = VK_BLEND_OP_ADD;
        VkColorComponentFlags colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        bool operator==(const ColorBlendAttachment& other) const = default;
    };

    // Pipeline creation flags and graphics-pipeline-library flags (when used).
    VkPipelineCreateFlags flags = 0;
    uint32_t libraryFlags = 0;

    // Canonical key of the pipeline layout (PipelineLayoutDesc::serialize).
    std::vector<uint8_t> layoutKey;

    std::vector<ShaderStageKey> stages;

    std::vector<VertexBinding> vertexBindings;
    std::vector<VertexAttribute> vertexAttributes;

    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkBool32 primitiveRestartEnable = VK_FALSE;
    // Zero when the pipeline has no tessellation stages.
    uint32_t patchControlPoints = 0;

    uint32_t viewportCount = 1;
    uint32_t scissorCount = 1;
    // Static values (6 floats per viewport / 4 ints per scissor). Ignored and
    // stored empty when the corresponding dynamic state is enabled.
    std::vector<std::array<float, 6>> staticViewports;
    std::vector<std::array<int32_t, 4>> staticScissors;

    std::vector<VkDynamicState> dynamicStates;

    VkBool32 depthClampEnable = VK_FALSE;
    VkBool32 rasterizerDiscardEnable = VK_FALSE;
    VkPolygonMode polygonMode = VK_POLYGON_MODE_FILL;
    VkCullModeFlags cullMode = VK_CULL_MODE_BACK_BIT;
    VkFrontFace frontFace = VK_FRONT_FACE_CLOCKWISE;
    VkBool32 depthBiasEnable = VK_FALSE;
    float lineWidth = 1.0f;

    VkSampleCountFlagBits rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkBool32 sampleShadingEnable = VK_FALSE;
    float minSampleShading = 0.0f;
    std::vector<VkSampleMask> sampleMask;
    VkBool32 alphaToCoverageEnable = VK_FALSE;
    VkBool32 alphaToOneEnable = VK_FALSE;

    VkBool32 depthTestEnable = VK_FALSE;
    VkBool32 depthWriteEnable = VK_FALSE;
    VkCompareOp depthCompareOp = VK_COMPARE_OP_LESS;
    VkBool32 depthBoundsTestEnable = VK_FALSE;
    float minDepthBounds = 0.0f;
    float maxDepthBounds = 1.0f;
    VkBool32 stencilTestEnable = VK_FALSE;
    StencilOpState frontStencil;
    StencilOpState backStencil;

    VkBool32 logicOpEnable = VK_FALSE;
    VkLogicOp logicOp = VK_LOGIC_OP_COPY;
    std::array<float, 4> blendConstants{0.0f, 0.0f, 0.0f, 0.0f};
    std::vector<ColorBlendAttachment> colorAttachments;

    // Dynamic rendering attachment formats.
    std::vector<VkFormat> colorFormats;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    VkFormat stencilFormat = VK_FORMAT_UNDEFINED;
    uint32_t viewMask = 0;
    uint32_t renderingLayerCount = 1;

    std::vector<uint8_t> serialize() const;
    bool operator==(const GraphicsPipelineDesc& other) const = default;
};
