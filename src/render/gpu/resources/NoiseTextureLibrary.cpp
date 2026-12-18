#include "src/render/gpu/resources/NoiseTextureLibrary.hpp"

#include <algorithm>
#include <cstring>
#include <stdexcept>

#include "src/render/gpu/core/VulkanApp.hpp"

void NoiseTextureLibrary::init(VulkanApp* app, uint32_t resolution,
                               uint32_t sliceCount, uint32_t seed) {
    if (!app) throw std::runtime_error("NoiseTextureLibrary::init: app is null");
    if (resolution < 2u) resolution = 2u;
    if (sliceCount < 1u) sliceCount = 1u;

    release(app);

    resolution_ = resolution;
    sliceCount_ = sliceCount;
    slices_.clear();

    // Slice family: broad patches, mid breakup, fine detail. Every slice is a
    // seamless fBm tile; the mixers pick one and shape it with scale, contrast
    // and width. Seeds stay deterministic across runs.
    TileablePerlinNoiseSettings base;
    base.resolution = resolution;
    base.baseFrequency = 4;
    base.octaves = 4;
    base.persistence = 0.5f;
    base.lacunarity = 2.0f;
    base.seed = seed;
    slices_ = TileablePerlinNoise::generateSlices(base, sliceCount);

    sliceSettings_.clear();
    sliceSettings_.reserve(sliceCount);
    for (uint32_t i = 0; i < sliceCount; ++i)
        sliceSettings_.push_back(TileablePerlinNoise::sliceSettings(base, i));

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent = {resolution, resolution, 1};
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = sliceCount;
    imageInfo.format = VK_FORMAT_R8_UNORM;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    app->createImageWithVma(imageInfo, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                            image_.image, image_.allocation, image_.memory,
                            "NoiseTextureLibrary: noise array");
    app->resources.setImageArrayLayers(image_.image, sliceCount);

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image_.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    viewInfo.format = VK_FORMAT_R8_UNORM;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = sliceCount;
    if (vkCreateImageView(app->getDevice(), &viewInfo, nullptr, &image_.view) != VK_SUCCESS)
        throw std::runtime_error("NoiseTextureLibrary: failed to create image view");
    app->resources.addImageView(image_.view, "NoiseTextureLibrary view");

    sampler_ = app->createTextureSampler(1);

    // Upload every slice through one staging buffer and one submit.
    const VkDeviceSize sliceBytes = static_cast<VkDeviceSize>(resolution) * resolution;
    const VkDeviceSize totalBytes = sliceBytes * sliceCount;
    Buffer staging = app->createBuffer(totalBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                                       false);
    uint8_t* dst = static_cast<uint8_t*>(staging.mappedData);
    for (uint32_t i = 0; i < sliceCount; ++i) {
        const std::vector<uint8_t>& src = slices_[i];
        if (src.size() == static_cast<size_t>(sliceBytes))
            std::memcpy(dst + sliceBytes * i, src.data(), static_cast<size_t>(sliceBytes));
        else
            std::memset(dst + sliceBytes * i, 128, static_cast<size_t>(sliceBytes));
    }

    app->transitionImageLayout(image_.image, VK_FORMAT_R8_UNORM,
                               VK_IMAGE_LAYOUT_UNDEFINED,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, sliceCount);

    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = sliceCount;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {resolution, resolution, 1};
        vkCmdCopyBufferToImage(cmd, staging.buffer, image_.image,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    });

    app->transitionImageLayout(image_.image, VK_FORMAT_R8_UNORM,
                               VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, sliceCount);

    app->destroyBuffer(staging);
}

void NoiseTextureLibrary::release(VulkanApp* app) {
    if (!app) return;
    if (sampler_ != VK_NULL_HANDLE) {
        app->resources.removeSampler(sampler_);
        sampler_ = VK_NULL_HANDLE;
    }
    if (image_.view != VK_NULL_HANDLE) {
        app->resources.removeImageView(image_.view);
        image_.view = VK_NULL_HANDLE;
    }
    if (image_.image != VK_NULL_HANDLE) {
        app->resources.removeImage(image_.image);
        app->destroyImageWithVma(image_.image, image_.allocation, image_.memory);
        image_ = TextureImage{};
    }
    resolution_ = 0;
    sliceCount_ = 0;
}
