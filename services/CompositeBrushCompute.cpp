#include "vulkan/core/PipelineCompileLock.hpp"
#include "CompositeBrushCompute.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "vulkan/renderer/DescriptorWriter.hpp"

namespace {

struct EvaluatePC {
    uint32_t count = 0;
    uint32_t reserved0 = 0;
    uint32_t reserved1 = 0;
    uint32_t reserved2 = 0;
};
static_assert(sizeof(EvaluatePC) == 16, "EvaluatePC must match the compute push block");

} // namespace

void CompositeBrushCompute::init(VulkanApp* app, VkDescriptorSetLayout brushSetLayout,
                                 VkDescriptorSet brushSet) {
    if (!app || brushSetLayout == VK_NULL_HANDLE || brushSet == VK_NULL_HANDLE) return;
    app_ = app;
    brushSet_ = brushSet;
    createPipeline(app, brushSetLayout);

    const VkDeviceSize bytes = kMaxSamples * sizeof(glm::vec4);
    const VkBufferUsageFlags storage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    const VkMemoryPropertyFlags host =
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    positionBuffer_ = app->createBuffer(bytes, storage, host);
    distanceBuffer_ = app->createBuffer(kMaxSamples * sizeof(float), storage, host);

    DescriptorWriter(app->getDevice())
        .writeBuffer(set_, 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     positionBuffer_.buffer, 0, bytes)
        .writeBuffer(set_, 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     distanceBuffer_.buffer, 0, kMaxSamples * sizeof(float))
        .flush();
}

void CompositeBrushCompute::createPipeline(VulkanApp* app, VkDescriptorSetLayout brushSetLayout) {
    VkDevice device = app->getDevice();
    VkDescriptorSetLayoutBinding bindings[2]{};
    for (uint32_t i = 0; i < 2; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dli{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dli.bindingCount = 2;
    dli.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(device, &dli, nullptr, &descLayout_) != VK_SUCCESS)
        throw std::runtime_error("CompositeBrushCompute: descriptor set layout");
    app->resources.addDescriptorSetLayout(descLayout_, "CompositeBrushCompute: descLayout");

    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(EvaluatePC);
    VkDescriptorSetLayout setLayouts[2] = {descLayout_, brushSetLayout};
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pli.setLayoutCount = 2;
    pli.pSetLayouts = setLayouts;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
    if (vkCreatePipelineLayout(device, &pli, nullptr, &layout_) != VK_SUCCESS)
        throw std::runtime_error("CompositeBrushCompute: pipeline layout");
    app->resources.addPipelineLayout(layout_, "CompositeBrushCompute: layout");

    VkShaderModule sm = app->getOrCreateShaderModule(
        "shaders/computation/brush/CompositeBrushEvaluate.comp.spv");
    VkPipelineShaderStageCreateInfo stage{
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = sm;
    stage.pName = "main";
    VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cpi.stage = stage;
    cpi.layout = layout_;
    if (withPipelineCompileLock([&] {
            return vkCreateComputePipelines(device, app->getPipelineCache(), 1, &cpi,
                                            nullptr, &pipeline_);
        }) != VK_SUCCESS)
        throw std::runtime_error("CompositeBrushCompute: compute pipeline");
    app->resources.addPipeline(pipeline_, "CompositeBrushCompute: pipeline");

    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.poolSizeCount = 1;
    dpi.pPoolSizes = &ps;
    dpi.maxSets = 1;
    if (vkCreateDescriptorPool(device, &dpi, nullptr, &descPool_) != VK_SUCCESS)
        throw std::runtime_error("CompositeBrushCompute: descriptor pool");
    app->resources.addDescriptorPool(descPool_, "CompositeBrushCompute: descPool");

    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = descPool_;
    ai.descriptorSetCount = 1;
    ai.pSetLayouts = &descLayout_;
    if (vkAllocateDescriptorSets(device, &ai, &set_) != VK_SUCCESS)
        throw std::runtime_error("CompositeBrushCompute: descriptor set");
    app->resources.addDescriptorSet(set_, "CompositeBrushCompute: descSet");
}

std::vector<float> CompositeBrushCompute::evaluate(std::span<const glm::vec4> positions) {
    if (!ready() || !app_ || positions.empty() || positions.size() > kMaxSamples) return {};
    const uint32_t count = static_cast<uint32_t>(positions.size());
    std::memcpy(positionBuffer_.mappedData, positions.data(), count * sizeof(glm::vec4));

    EvaluatePC pc(count);
    app_->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkMemoryBarrier2 barriers[2]{};
        barriers[0].sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        barriers[0].srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barriers[0].srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        barriers[0].dstStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barriers[0].dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo before{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        before.memoryBarrierCount = 1;
        before.pMemoryBarriers = &barriers[0];
        vkCmdPipelineBarrier2(cmd, &before);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_,
                                0, 1, &set_, 0, nullptr);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_,
                                1, 1, &brushSet_, 0, nullptr);
        vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, (count + 63u) / 64u, 1, 1);

        // Why: publish shader writes before the host reads the distances back.
        barriers[1].sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        barriers[1].srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        barriers[1].srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        barriers[1].dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barriers[1].dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo after{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        after.memoryBarrierCount = 1;
        after.pMemoryBarriers = &barriers[1];
        vkCmdPipelineBarrier2(cmd, &after);
    });

    const float* data = static_cast<const float*>(distanceBuffer_.mappedData);
    return std::vector<float>(data, data + count);
}

void CompositeBrushCompute::destroy(VulkanApp* app) {
    if (!app) return;
    app->destroyBuffer(positionBuffer_);
    app->destroyBuffer(distanceBuffer_);
    pipeline_ = VK_NULL_HANDLE;
    layout_ = VK_NULL_HANDLE;
    descLayout_ = VK_NULL_HANDLE;
    descPool_ = VK_NULL_HANDLE;
    set_ = VK_NULL_HANDLE;
    app_ = nullptr;
}
