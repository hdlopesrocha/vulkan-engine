#include "src/render/gpu/pipeline/GraphicsPipelineDesc.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

#include <algorithm>

namespace {
void appendStage(std::vector<uint8_t>& out, const ShaderStageKey& stage) {
    const std::vector<uint8_t> bytes = stage.serialize();
    PipelineHash::appendU32(out, static_cast<uint32_t>(bytes.size()));
    PipelineHash::appendBytes(out, bytes.data(), bytes.size());
}

void appendStencil(std::vector<uint8_t>& out,
                   const GraphicsPipelineDesc::StencilOpState& state) {
    PipelineHash::appendEnum(out, state.failOp);
    PipelineHash::appendEnum(out, state.passOp);
    PipelineHash::appendEnum(out, state.depthFailOp);
    PipelineHash::appendEnum(out, state.compareOp);
    PipelineHash::appendU32(out, state.compareMask);
    PipelineHash::appendU32(out, state.writeMask);
    PipelineHash::appendU32(out, state.reference);
}
} // namespace

std::vector<uint8_t> GraphicsPipelineDesc::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendU32(out, static_cast<uint32_t>(flags));
    PipelineHash::appendU32(out, libraryFlags);

    PipelineHash::appendU32(out, static_cast<uint32_t>(layoutKey.size()));
    PipelineHash::appendBytes(out, layoutKey.data(), layoutKey.size());

    // Sort stages by stage flag so declaration order does not affect identity.
    std::vector<const ShaderStageKey*> sortedStages;
    sortedStages.reserve(stages.size());
    for (const ShaderStageKey& stage : stages) sortedStages.push_back(&stage);
    std::sort(sortedStages.begin(), sortedStages.end(),
              [](const ShaderStageKey* a, const ShaderStageKey* b) {
                  if (a->stage != b->stage)
                      return static_cast<uint32_t>(a->stage) <
                             static_cast<uint32_t>(b->stage);
                  return a->entryPoint < b->entryPoint;
              });
    PipelineHash::appendU32(out, static_cast<uint32_t>(sortedStages.size()));
    for (const ShaderStageKey* stage : sortedStages) appendStage(out, *stage);

    std::vector<const VertexBinding*> sortedBindings;
    sortedBindings.reserve(vertexBindings.size());
    for (const VertexBinding& b : vertexBindings) sortedBindings.push_back(&b);
    std::sort(sortedBindings.begin(), sortedBindings.end(),
              [](const VertexBinding* a, const VertexBinding* b) {
                  return a->binding < b->binding;
              });
    PipelineHash::appendU32(out,
                            static_cast<uint32_t>(sortedBindings.size()));
    for (const VertexBinding* b : sortedBindings) {
        PipelineHash::appendU32(out, b->binding);
        PipelineHash::appendU32(out, b->stride);
        PipelineHash::appendEnum(out, b->inputRate);
    }

    std::vector<const VertexAttribute*> sortedAttributes;
    sortedAttributes.reserve(vertexAttributes.size());
    for (const VertexAttribute& a : vertexAttributes)
        sortedAttributes.push_back(&a);
    std::sort(sortedAttributes.begin(), sortedAttributes.end(),
              [](const VertexAttribute* a, const VertexAttribute* b) {
                  if (a->location != b->location)
                      return a->location < b->location;
                  return a->binding < b->binding;
              });
    PipelineHash::appendU32(
        out, static_cast<uint32_t>(sortedAttributes.size()));
    for (const VertexAttribute* a : sortedAttributes) {
        PipelineHash::appendU32(out, a->location);
        PipelineHash::appendU32(out, a->binding);
        PipelineHash::appendEnum(out, a->format);
        PipelineHash::appendU32(out, a->offset);
    }

    PipelineHash::appendEnum(out, topology);
    PipelineHash::appendU32(out, primitiveRestartEnable);
    PipelineHash::appendU32(out, patchControlPoints);

    PipelineHash::appendU32(out, viewportCount);
    PipelineHash::appendU32(out, scissorCount);
    PipelineHash::appendU32(out, static_cast<uint32_t>(staticViewports.size()));
    for (const auto& viewport : staticViewports) {
        for (float value : viewport) PipelineHash::appendF32(out, value);
    }
    PipelineHash::appendU32(out, static_cast<uint32_t>(staticScissors.size()));
    for (const auto& scissor : staticScissors) {
        for (int32_t value : scissor) PipelineHash::appendI32(out, value);
    }

    std::vector<VkDynamicState> dyn = dynamicStates;
    std::sort(dyn.begin(), dyn.end());
    dyn.erase(std::unique(dyn.begin(), dyn.end()), dyn.end());
    PipelineHash::appendU32(out, static_cast<uint32_t>(dyn.size()));
    for (VkDynamicState state : dyn) PipelineHash::appendEnum(out, state);

    PipelineHash::appendU32(out, depthClampEnable);
    PipelineHash::appendU32(out, rasterizerDiscardEnable);
    PipelineHash::appendEnum(out, polygonMode);
    PipelineHash::appendU32(out, static_cast<uint32_t>(cullMode));
    PipelineHash::appendEnum(out, frontFace);
    PipelineHash::appendU32(out, depthBiasEnable);
    PipelineHash::appendF32(out, lineWidth);

    PipelineHash::appendEnum(out, rasterizationSamples);
    PipelineHash::appendU32(out, sampleShadingEnable);
    PipelineHash::appendF32(out, minSampleShading);
    PipelineHash::appendU32(out, static_cast<uint32_t>(sampleMask.size()));
    for (VkSampleMask mask : sampleMask) PipelineHash::appendU32(out, mask);
    PipelineHash::appendU32(out, alphaToCoverageEnable);
    PipelineHash::appendU32(out, alphaToOneEnable);

    PipelineHash::appendU32(out, depthTestEnable);
    PipelineHash::appendU32(out, depthWriteEnable);
    PipelineHash::appendEnum(out, depthCompareOp);
    PipelineHash::appendU32(out, depthBoundsTestEnable);
    PipelineHash::appendF32(out, minDepthBounds);
    PipelineHash::appendF32(out, maxDepthBounds);
    PipelineHash::appendU32(out, stencilTestEnable);
    appendStencil(out, frontStencil);
    appendStencil(out, backStencil);

    PipelineHash::appendU32(out, logicOpEnable);
    PipelineHash::appendEnum(out, logicOp);
    for (float value : blendConstants) PipelineHash::appendF32(out, value);
    PipelineHash::appendU32(out,
                            static_cast<uint32_t>(colorAttachments.size()));
    for (const ColorBlendAttachment& attachment : colorAttachments) {
        PipelineHash::appendU32(out, attachment.blendEnable);
        PipelineHash::appendEnum(out, attachment.srcColorBlendFactor);
        PipelineHash::appendEnum(out, attachment.dstColorBlendFactor);
        PipelineHash::appendEnum(out, attachment.colorBlendOp);
        PipelineHash::appendEnum(out, attachment.srcAlphaBlendFactor);
        PipelineHash::appendEnum(out, attachment.dstAlphaBlendFactor);
        PipelineHash::appendEnum(out, attachment.alphaBlendOp);
        PipelineHash::appendU32(out,
                                static_cast<uint32_t>(attachment.colorWriteMask));
    }

    PipelineHash::appendU32(out, static_cast<uint32_t>(colorFormats.size()));
    for (VkFormat format : colorFormats)
        PipelineHash::appendEnum(out, format);
    PipelineHash::appendEnum(out, depthFormat);
    PipelineHash::appendEnum(out, stencilFormat);
    PipelineHash::appendU32(out, viewMask);
    PipelineHash::appendU32(out, renderingLayerCount);

    return out;
}
