#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include <glm/glm.hpp>

#include "../vulkan/core/VulkanApp.hpp"

// Compute-side evaluator for the flattened brush program. It shares the
// descriptor set layout and buffers used by the brush preview / solid shaders,
// so the compiled representation is uploaded once and consumed by both paths.
// Intended for synchronous tools/tests (not for per-frame rendering).
class CompositeBrushCompute {
public:
    static constexpr uint32_t kMaxSamples = 4096;

    void init(VulkanApp* app, VkDescriptorSetLayout brushSetLayout, VkDescriptorSet brushSet);
    void destroy(VulkanApp* app);
    bool ready() const { return pipeline_ != VK_NULL_HANDLE && set_ != VK_NULL_HANDLE; }

    // Evaluate the program bound in `brushSet` at each position. Returns an
    // empty vector when the service is not ready or the input is too large.
    std::vector<float> evaluate(std::span<const glm::vec4> positions);

private:
    void createPipeline(VulkanApp* app, VkDescriptorSetLayout brushSetLayout);

    VulkanApp* app_ = nullptr;
    VkDescriptorSetLayout descLayout_ = VK_NULL_HANDLE;
    VkDescriptorPool descPool_ = VK_NULL_HANDLE;
    VkDescriptorSet set_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    Buffer positionBuffer_{};
    Buffer distanceBuffer_{};
    VkDescriptorSet brushSet_ = VK_NULL_HANDLE;
};
