#pragma once

#include <vulkan/vulkan.h>

// Scene resources the post-process atmospheric SDF surface shading reads.
//
// The post-process pass owns its own descriptor set (set 0); it cannot bind
// the scene set because the post layout may be descriptor-buffer capable while
// the scene set is classic (VUID-VkPipelineLayoutCreateInfo-pSetLayouts-08008
// requires all sets in one layout to agree). These handles are written into
// dedicated post-process bindings instead, so the pass keeps one layout and
// one descriptor path in both the classic and descriptor-buffer variants.
//
// Buffers use exact byte sizes: vkGetDescriptorEXT forbids VK_WHOLE_SIZE.
// Texture arrays are all sampled in VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL.
struct PostProcessSurfaceResources {
    VkBuffer sceneUbo = VK_NULL_HANDLE;
    VkDeviceSize sceneUboSize = 0;

    VkBuffer materials = VK_NULL_HANDLE;
    VkDeviceSize materialsSize = 0;

    VkBuffer brushMap = VK_NULL_HANDLE;
    VkDeviceSize brushMapSize = 0;

    VkBuffer waterParams = VK_NULL_HANDLE;
    VkDeviceSize waterParamsSize = 0;

    VkSampler albedoSampler = VK_NULL_HANDLE;
    VkImageView albedoView = VK_NULL_HANDLE;
    VkSampler normalSampler = VK_NULL_HANDLE;
    VkImageView normalView = VK_NULL_HANDLE;
    VkSampler roughnessSampler = VK_NULL_HANDLE;
    VkImageView roughnessView = VK_NULL_HANDLE;
    VkSampler aoSampler = VK_NULL_HANDLE;
    VkImageView aoView = VK_NULL_HANDLE;
};
