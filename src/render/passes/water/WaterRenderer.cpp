#include "src/render/passes/water/WaterRenderer.hpp"

#include "src/render/passes/water/WaterParamsPacking.hpp"
#include "src/render/scene/RendererUtils.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <glm/glm.hpp>


WaterRenderer::WaterRenderer() = default;
WaterRenderer::~WaterRenderer() = default;

void WaterRenderer::init(VulkanApp* app, Buffer& paramsBuffer,
                         const std::vector<WaterSettings>& waterParams,
                         uint32_t layerCount) {
    waterParamsBuffer = paramsBuffer;
    waterParamsCount = layerCount;

    if (waterParamsBuffer.buffer != VK_NULL_HANDLE) {
        for (uint32_t i = 0; i < waterParams.size() && i < waterParamsCount; ++i)
            updateGPUParamsForLayer(i, waterParams[i]);
    }
    ensureDummyView(app);
}

void WaterRenderer::ensureDummyView(VulkanApp* app) {
    if (!app || dummyWaterView_ != VK_NULL_HANDLE) return;
    RendererUtils::createImage2DWithVma(app->getDevice(), app, 1, 1,
        VK_FORMAT_R8G8B8A8_UNORM,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, "WaterRenderer: dummyWater",
        dummyWaterImage_, dummyWaterAlloc_, dummyWaterMem_, dummyWaterView_);
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        app->recordTransitionImageLayoutLayer(cmd, dummyWaterImage_, VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 0, 1);
        VkClearColorValue clear{};
        VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        vkCmdClearColorImage(cmd, dummyWaterImage_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                             &clear, 1, &range);
        app->recordTransitionImageLayoutLayer(cmd, dummyWaterImage_, VK_FORMAT_R8G8B8A8_UNORM,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    });
    app->setImageLayoutTracked(dummyWaterImage_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
}

void WaterRenderer::updateGPUParamsForLayer(uint32_t layer, const WaterSettings& params) {
    if (layer >= waterParamsCount || waterParamsBuffer.buffer == VK_NULL_HANDLE) return;
    WaterParams gpu = WaterParamsPacking::pack(params);
    WaterParamsPacking::convertPeriodsToScales(gpu);
    void* data = waterParamsBuffer.map(static_cast<VkDeviceSize>(layer) * sizeof(WaterParams));
    if (data) std::memcpy(data, &gpu, sizeof(WaterParams));
}

void WaterRenderer::updateMusicAudio(float amplitude, float bass, float mid, float high,
                                     float beat, bool enabled) {
    if (waterParamsBuffer.buffer == VK_NULL_HANDLE ||
        waterParamsBuffer.mappedData == nullptr || waterParamsCount == 0)
        return;

    const glm::vec4 audio1(enabled ? std::clamp(amplitude, 0.0f, 1.0f) : 0.0f,
                           enabled ? std::clamp(bass, 0.0f, 1.0f) : 0.0f,
                           enabled ? std::clamp(mid, 0.0f, 1.0f) : 0.0f,
                           enabled ? std::clamp(high, 0.0f, 1.0f) : 0.0f);
    const glm::vec4 audio2(enabled ? std::clamp(beat, 0.0f, 1.0f) : 0.0f,
                           enabled ? 1.0f : 0.0f, 0.0f, 0.0f);
    const size_t off1 = offsetof(WaterParams, musicAudio1);
    const size_t off2 = offsetof(WaterParams, musicAudio2);
    for (uint32_t layer = 0; layer < waterParamsCount; ++layer) {
        char* base = static_cast<char*>(waterParamsBuffer.mappedData) +
                     static_cast<size_t>(layer) * sizeof(WaterParams);
        std::memcpy(base + off1, &audio1, sizeof(audio1));
        std::memcpy(base + off2, &audio2, sizeof(audio2));
    }
}

void WaterRenderer::cleanup(VulkanApp* app) {
    if (app) {
        VkDevice device = app->getDevice();
        if (dummyWaterView_ != VK_NULL_HANDLE) {
            if (app->resources.removeImageView(dummyWaterView_))
                vkDestroyImageView(device, dummyWaterView_, nullptr);
            dummyWaterView_ = VK_NULL_HANDLE;
        }
        if (dummyWaterImage_ != VK_NULL_HANDLE) {
            app->destroyImageWithVma(dummyWaterImage_, dummyWaterAlloc_, dummyWaterMem_);
            dummyWaterImage_ = VK_NULL_HANDLE;
        }
    }
}
