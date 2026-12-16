#include "PipelineCompileLock.hpp"
#include "../../app/ImGuiTheme.hpp"
#include "../resources/Buffer.hpp"
#include "VulkanApp.hpp"
#include "../renderer/RendererUtils.hpp"
#include "../renderer/SceneDescriptorLayout.hpp"
#include "../renderer/SceneQueues.hpp"
#include "../sync/SubmissionTracker.hpp"
#include "../pipeline/PipelineCacheIdentity.hpp"
#include "../pipeline/PipelineCacheStore.hpp"
#include "../pipeline/PipelineHash.hpp"
#include "../pipeline/PipelineManager.hpp"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <execinfo.h>
#include <cxxabi.h>
#include <fstream>
#include <exception>

// VK_KHR_pipeline_binary may not be in older Vulkan headers (pre-1.4).
// Define the extension name so we can check for runtime support.
#ifndef VK_KHR_PIPELINE_BINARY_EXTENSION_NAME
#define VK_KHR_PIPELINE_BINARY_EXTENSION_NAME "VK_KHR_pipeline_binary"
#endif

// VK_KHR_maintenance5 is required by VK_KHR_pipeline_binary but may not be
// defined in older Vulkan headers (pre-1.4).
#ifndef VK_KHR_MAINTENANCE5_EXTENSION_NAME
#define VK_KHR_MAINTENANCE5_EXTENSION_NAME "VK_KHR_maintenance5"
#endif

// VK_EXT_descriptor_buffer may not be in older Vulkan headers (pre-1.3.235).
// Define the extension name so we can check for runtime support.
#ifndef VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME
#define VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME "VK_EXT_descriptor_buffer"
#endif

// Vulkan 1.4 features exposed here via their KHR extension structs so the same
// code path works on both 1.3 and 1.4 runtimes (the 1.3 loader/validation
// layers do not recognize the monolithic VkPhysicalDeviceVulkan14Features).
#ifndef VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME
#define VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME "VK_KHR_dynamic_rendering_local_read"
#endif
#ifndef VK_KHR_MAINTENANCE6_EXTENSION_NAME
#define VK_KHR_MAINTENANCE6_EXTENSION_NAME "VK_KHR_maintenance6"
#endif




static std::string buildTimestamp;

static void loadBuildTimestamp() {
    std::ifstream file("build_timestamp.txt");
    if (file.is_open()) {
        std::getline(file, buildTimestamp);
    } else {
        buildTimestamp = "unknown";
    }
}

Buffer VulkanApp::createDeviceLocalBufferAsync(const void* data, VkDeviceSize size, VkBufferUsageFlags usage, VkFence* outFence) {
    // RAII guard: calls destroyBuffer on scope exit unless released.
    // Ensures no leak if a later allocation or queue submission throws.
    struct BufGuard {
        VulkanApp* app;
        Buffer buf;
        bool owned = true;
        BufGuard(VulkanApp* a, const Buffer& b) : app(a), buf(b) {}
        ~BufGuard() noexcept { if (owned) app->destroyBuffer(buf); }
        void release() noexcept { owned = false; }
        BufGuard(const BufGuard&) = delete;
        BufGuard& operator=(const BufGuard&) = delete;
    };

    auto stagingAlloc = stagingRing.allocate(size);
    if (!stagingAlloc.mappedPtr) {
        // Ring buffer exhausted or fragmented — fall back to dedicated staging buffer
        Buffer stagingBuffer = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        BufGuard stagingGuard{this, stagingBuffer};
        memcpy(stagingBuffer.mappedData, data, (size_t)size);

        Buffer gpuBuffer = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        BufGuard gpuGuard{this, gpuBuffer};

        VkFence fence = runSingleTimeCommandsAsyncOnTransfer([&](VkCommandBuffer cmd) {
            VkBufferCopy copyRegion{};
            copyRegion.size = size;
            vkCmdCopyBuffer(cmd, stagingBuffer.buffer, gpuBuffer.buffer, 1, &copyRegion);
        });

        deferDestroyUntilFence(fence, [dev = device, sb = stagingBuffer, this]() {
            if (sb.allocation && vma.allocator) {
                vmaDestroyBuffer(vma.allocator, sb.buffer, sb.allocation);
            } else {
                if (sb.buffer != VK_NULL_HANDLE) {
                    if (resources.removeBuffer(sb.buffer)) vkDestroyBuffer(dev, sb.buffer, nullptr);
                }
                if (sb.memory != VK_NULL_HANDLE) {
                    if (resources.removeDeviceMemory(sb.memory)) vkFreeMemory(dev, sb.memory, nullptr);
                }
            }
        });

        stagingGuard.release();
        gpuGuard.release();

        if (outFence) *outFence = fence;
        return gpuBuffer;
    }

    memcpy(stagingAlloc.mappedPtr, data, (size_t)size);

    Buffer gpuBuffer = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
    BufGuard gpuGuard{this, gpuBuffer};

    VkBuffer stagingBuf = stagingRing.buffer();
    VkFence fence = runSingleTimeCommandsAsyncOnTransfer([&](VkCommandBuffer cmd) {
        VkBufferCopy copyRegion{};
        copyRegion.srcOffset = stagingAlloc.offset;
        copyRegion.size = size;
        vkCmdCopyBuffer(cmd, stagingBuf, gpuBuffer.buffer, 1, &copyRegion);
    });

    // Schedule ring buffer region release via deferred destruction
    deferDestroyUntilFence(fence, [this, alloc = stagingAlloc]() mutable {
        stagingRing.release(alloc);
    });

    gpuGuard.release();

    if (outFence) *outFence = fence;
    return gpuBuffer;
}
#include <cstdint>
#include <atomic>

#include <vulkan/vulkan.h>
#include <vector>
#include <stdexcept>
#include <unordered_set>
#include <cstdio>
#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>
// Declaration-only: the implementation lives in the system libstb (linked via
// -lstb, same as the ImGui backend's stbi_write_png call).
#include <stb/stb_image_write.h>
#include <mutex>
#include <functional>
#include <vector>
#include <limits>

// Async submission bookkeeping migrated to VulkanApp members (m_submissionMutex guards all).
#include "VulkanApp.hpp"
#include "../../utils/FileReader.hpp"
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_vulkan.h"
#include <cmath>
#include "VulkanResourceManager.hpp"
#include <ctime>

// Wall-clock string ("HH:MM:SS") for stall diagnostics so they can be
// correlated with the kernel log (journalctl -k / dmesg) around a GPU reset.
static std::string wallClockNow() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tmv{};
    localtime_r(&t, &tmv);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
    return std::string(buf);
}

void VulkanApp::initVulkan() {
    startupTime_ = std::chrono::steady_clock::now();
    loadBuildTimestamp();
    createInstance();
    setupDebugMessenger();
    createSurface();
    pickPhysicalDevice();
    createLogicalDevice();
    createPipelineCache();
    vma.init(instance, physicalDevice, device);
    resources.setAllocator(vma.allocator);
    stagingRing.init(vma.allocator);
    createSwapchain();
    createImageViews();
    createCommandPool();
    createAsyncCmdPoolRing();
    createSingleTimeCmdRing();
    createDepthResources();
    commandBuffers = createCommandBuffers();
    createSyncObjects();
    initImGui();
    logStartupMilestone("init_vulkan_done");
}

void VulkanApp::logStartupMilestone(const char* milestone) const {
    const double elapsedMs =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - startupTime_)
            .count();
    printf("[PipelineTiming] %s=%.2f ms\n", milestone ? milestone : "milestone",
           elapsedMs);
    fflush(stdout);
}

void VulkanApp::noteScenePipelinesReady() {
    scenePipelinesReady_.store(true, std::memory_order_release);
    logStartupMilestone("scene_pipelines_ready");
}


void VulkanApp::createPipelineCache() {
    pipelineCacheStore_ = std::make_unique<PipelineCacheStore>(
        PipelineCacheIdentity::fromVulkan(physicalDevice), "cache/pipelines",
        "pipeline_cache.bin");

    const auto loadStart = std::chrono::steady_clock::now();
    PipelineCacheStore::LoadResult loaded = pipelineCacheStore_->load();
    const double loadMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - loadStart)
                              .count();
    std::vector<char> cacheData;
    if (loaded.found && loaded.valid) {
        cacheData = std::move(loaded.data);
        if (loaded.loadedLegacy) {
            printf("[VulkanApp] Loaded legacy pipeline cache (%zu bytes from %s)\n",
                   cacheData.size(), loaded.path.c_str());
        } else {
            printf("[VulkanApp] Loaded device pipeline cache (%zu bytes from %s)\n",
                   cacheData.size(), loaded.path.c_str());
        }
    } else if (loaded.found && !loaded.valid) {
        std::cerr << "[VulkanApp] Warning: discarding invalid pipeline cache "
                  << loaded.path << ": " << loaded.error << std::endl;
    } else {
        printf("[VulkanApp] No pipeline cache for %s; starting cold\n",
               pipelineCacheStore_->identity().toString().c_str());
    }

    VkPipelineCacheCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    if (!cacheData.empty()) {
        ci.initialDataSize = cacheData.size();
        ci.pInitialData = cacheData.data();
    }

    VkResult cacheResult = vkCreatePipelineCache(device, &ci, nullptr, &pipelineCache);
    if (cacheResult != VK_SUCCESS && !cacheData.empty()) {
        // A corrupted or incompatible blob must never prevent startup: retry
        // with an empty cache and discard the invalid initial data.
        std::cerr << "[VulkanApp] Warning: pipeline cache data rejected ("
                  << cacheResult << "), retrying with empty cache" << std::endl;
        cacheData.clear();
        ci.initialDataSize = 0;
        ci.pInitialData = nullptr;
        cacheResult = vkCreatePipelineCache(device, &ci, nullptr, &pipelineCache);
    }
    if (cacheResult != VK_SUCCESS) {
        std::cerr << "[VulkanApp] Warning: Failed to create pipeline cache, proceeding without" << std::endl;
        pipelineCache = VK_NULL_HANDLE;
    } else {
        printf("[VulkanApp] Created pipeline cache (%zu bytes loaded from disk, %.2f ms)%s\n",
               cacheData.size(), loadMs,
               pipelineBinarySupported ? " [VK_KHR_pipeline_binary available]" : "");
    }

    createPipelineManager();
    if (pipelineManager_) {
        pipelineManager_->noteCacheLoad(cacheData.size(), loadMs,
                                        !cacheData.empty());
    }
}

void VulkanApp::createPipelineManager() {
    if (pipelineManager_) return;
    PipelineManager::Hooks hooks;
    hooks.createShaderModule = [this](const std::vector<char>& code) -> VkShaderModule {
        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = code.size();
        createInfo.pCode = reinterpret_cast<const uint32_t*>(code.data());
        VkShaderModule module = VK_NULL_HANDLE;
        if (vkCreateShaderModule(device, &createInfo, nullptr, &module) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        resources.addShaderModule(module, "PipelineManager: shaderModule");
        return module;
    };
    hooks.destroyShaderModule = [this](VkShaderModule module) {
        resources.removeShaderModule(module);
        vkDestroyShaderModule(device, module, nullptr);
    };
    hooks.readShaderFile = [](const std::string& path) {
        return FileReader::readFile(path);
    };
    hooks.createDescriptorSetLayout =
        [this](const DescriptorSetLayoutDesc& desc) -> VkDescriptorSetLayout {
        std::vector<VkDescriptorSetLayoutBinding> bindings;
        bindings.reserve(desc.bindings.size());
        std::vector<std::vector<VkSampler>> immutableStorage;
        immutableStorage.reserve(desc.bindings.size());
        std::vector<VkDescriptorBindingFlags> bindingFlags;
        bindingFlags.reserve(desc.bindings.size());
        bool anyBindingFlags = false;
        for (const auto& b : desc.bindings) {
            VkDescriptorSetLayoutBinding out{};
            out.binding = b.binding;
            out.descriptorType = b.descriptorType;
            out.descriptorCount = b.descriptorCount;
            out.stageFlags = b.stageFlags;
            if (!b.immutableSamplers.empty()) {
                immutableStorage.push_back(b.immutableSamplers);
                out.pImmutableSamplers = immutableStorage.back().data();
            }
            bindings.push_back(out);
            bindingFlags.push_back(b.bindingFlags);
            if (b.bindingFlags != 0) anyBindingFlags = true;
        }
        VkDescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{};
        flagsInfo.sType =
            VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO;
        flagsInfo.bindingCount = static_cast<uint32_t>(bindingFlags.size());
        flagsInfo.pBindingFlags = bindingFlags.data();
        VkDescriptorSetLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        info.flags = desc.flags;
        info.bindingCount = static_cast<uint32_t>(bindings.size());
        info.pBindings = bindings.data();
        if (anyBindingFlags) info.pNext = &flagsInfo;
        VkDescriptorSetLayout layout = VK_NULL_HANDLE;
        if (vkCreateDescriptorSetLayout(device, &info, nullptr, &layout) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        resources.addDescriptorSetLayout(layout, "PipelineManager: descriptorSetLayout");
        return layout;
    };
    hooks.destroyDescriptorSetLayout = [this](VkDescriptorSetLayout layout) {
        resources.removeDescriptorSetLayout(layout);
        vkDestroyDescriptorSetLayout(device, layout, nullptr);
    };
    hooks.createPipelineLayout =
        [this](const PipelineLayoutDesc& desc) -> VkPipelineLayout {
        VkPipelineLayoutCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        info.flags = desc.flags;
        info.setLayoutCount = static_cast<uint32_t>(desc.setLayouts.size());
        info.pSetLayouts =
            desc.setLayouts.empty() ? nullptr : desc.setLayouts.data();
        info.pushConstantRangeCount =
            static_cast<uint32_t>(desc.pushConstantRanges.size());
        info.pPushConstantRanges = desc.pushConstantRanges.empty()
                                       ? nullptr
                                       : desc.pushConstantRanges.data();
        VkPipelineLayout layout = VK_NULL_HANDLE;
        if (vkCreatePipelineLayout(device, &info, nullptr, &layout) != VK_SUCCESS)
            return VK_NULL_HANDLE;
        resources.addPipelineLayout(layout, "PipelineManager: pipelineLayout");
        return layout;
    };
    hooks.destroyPipelineLayout = [this](VkPipelineLayout layout) {
        resources.removePipelineLayout(layout);
        vkDestroyPipelineLayout(device, layout, nullptr);
    };
    hooks.destroyPipeline = [this](VkPipeline pipeline) {
        resources.removePipeline(pipeline);
        vkDestroyPipeline(device, pipeline, nullptr);
    };
    unsigned workers = 1;
    if (const char* env = std::getenv("VULKAN_PIPELINE_WORKERS")) {
        const int parsed = std::atoi(env);
        if (parsed > 0 && parsed <= 16) workers = static_cast<unsigned>(parsed);
    }
    unsigned concurrency = 1;
    if (const char* env = std::getenv("VULKAN_PIPELINE_COMPILE_CONCURRENCY")) {
        const int parsed = std::atoi(env);
        if (parsed > 0 && parsed <= 16)
            concurrency = static_cast<unsigned>(parsed);
    }
    hooks.asyncWorkers = workers;
    hooks.maxConcurrentCompiles = concurrency;
    hooks.registryDeduplication = true;
    if (const char* env = std::getenv("VULKAN_PIPELINE_REGISTRY")) {
        hooks.registryDeduplication = std::atoi(env) != 0;
        if (!hooks.registryDeduplication) {
            printf("[VulkanApp] Pipeline registry deduplication disabled by "
                   "VULKAN_PIPELINE_REGISTRY=0 (benchmark baseline)\n");
        }
    }
    hooks.pipelineLibrariesSupported = graphicsPipelineLibrarySupported;
    hooks.pipelineLibrariesEnabled = graphicsPipelineLibraryEnabled;
    hooks.pipelineBinariesSupported = pipelineBinarySupported;
    pipelineManager_ = std::make_unique<PipelineManager>(std::move(hooks));

    if (pipelineBinarySupported) {
        const char* binEnv = std::getenv("VULKAN_PIPELINE_BINARIES");
        if (binEnv && strcmp(binEnv, "1") == 0) {
            const PipelineCacheIdentity identity =
                pipelineCacheStore_
                    ? pipelineCacheStore_->identity()
                    : PipelineCacheIdentity::fromVulkan(physicalDevice);
            pipelineBinaryCache_ = std::make_unique<PipelineBinaryCache>(
                device, identity, true, "cache/pipeline_binaries");
            printf("[VulkanApp] Pipeline binary persistence %s\n",
                   pipelineBinaryCache_->available() ? "enabled"
                                                     : "entry points unavailable");
        }
    }
}

void VulkanApp::savePipelineCache() {
    if (pipelineCache == VK_NULL_HANDLE) {
        printf("[VulkanApp] Pipeline cache not available, skipping save\n");
        return;
    }

    size_t dataSize = 0;
    VkResult res = vkGetPipelineCacheData(device, pipelineCache, &dataSize, nullptr);
    if (res != VK_SUCCESS || dataSize == 0) {
        std::cerr << "[VulkanApp] Warning: Failed to get pipeline cache size" << std::endl;
        return;
    }

    std::vector<char> cacheData(dataSize);
    res = vkGetPipelineCacheData(device, pipelineCache, &dataSize, cacheData.data());
    if (res != VK_SUCCESS) {
        std::cerr << "[VulkanApp] Warning: Failed to read pipeline cache data" << std::endl;
        return;
    }

    const auto saveStart = std::chrono::steady_clock::now();
    bool saved = false;
    if (pipelineCacheStore_) {
        std::string error;
        saved = pipelineCacheStore_->save(cacheData, &error);
        if (!saved) {
            std::cerr << "[VulkanApp] Warning: Failed to save pipeline cache: "
                      << error << std::endl;
        }
    } else {
        std::ofstream file("pipeline_cache.bin", std::ios::binary);
        if (file.is_open()) {
            file.write(cacheData.data(), static_cast<std::streamsize>(cacheData.size()));
            file.close();
            saved = true;
        }
    }
    const double saveMs = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - saveStart)
                              .count();
    if (pipelineManager_) {
        pipelineManager_->noteCacheSave(saved ? cacheData.size() : 0, saveMs);
    }
    if (saved) {
        printf("[VulkanApp] Saved pipeline cache (%zu bytes, %.2f ms)\n",
               cacheData.size(), saveMs);
    }
}

void VulkanApp::requestClose() {
    if (window) {
        glfwSetWindowShouldClose(window, GLFW_TRUE);
    }
}


void VulkanApp::createImageViews() {
    swapchainImageViews.resize(swapchainImages.size());
    for (size_t i = 0; i < swapchainImages.size(); i++) {
        VkImageViewCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        createInfo.image = swapchainImages[i];
        createInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        createInfo.format = swapchainImageFormat;
        createInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        createInfo.subresourceRange.baseMipLevel = 0;
        createInfo.subresourceRange.levelCount = 1;
        createInfo.subresourceRange.baseArrayLayer = 0;
        createInfo.subresourceRange.layerCount = 1;
        if (vkCreateImageView(device, &createInfo, nullptr, &swapchainImageViews[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create image views!");
        }
        resources.addImageView(swapchainImageViews[i], "VulkanApp: swapchainImageView");
    }
}

const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
    VkDebugUtilsMessageTypeFlagsEXT messageType,
    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
    void* pUserData) {
    const char* sev = "UNKNOWN";
    if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) sev = "ERROR";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) sev = "WARNING";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT) sev = "INFO";
    else if (messageSeverity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT) sev = "VERBOSE";

    const char* tstr = "";
    if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT) tstr = "GENERAL";
    if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) tstr = (strlen(tstr) ? ",VALIDATION" : "VALIDATION");
    if (messageType & VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT) tstr = (strlen(tstr) ? ",PERFORMANCE" : "PERFORMANCE");

    // Suppress BestPractices messages — they come from third-party code
    // (ImGui) and SPIR-V tooling (WorkgroupSize deprecation) and cannot
    // be fixed without modifying external components.
    // Also suppress VK_ERROR_DEVICE_LOST echoes — the call sites handle
    // device loss gracefully, and aborting on the validation layer's
    // post-submit error report prevents that recovery from running.
    {
        const char* msg = (pCallbackData && pCallbackData->pMessage) ? pCallbackData->pMessage : "";
        if (strstr(msg, "BestPractices") != nullptr) return VK_FALSE;
        if (strstr(msg, "VK_ERROR_DEVICE_LOST") != nullptr) return VK_FALSE;
        // The validation layer emits "Internal Warning" settings notices while
        // setting up GPU-assisted validation (forcing shaderInt64 /
        // vulkanMemoryModel, disabling unsupported ray-query checks). They are
        // layer-configuration notices, not problems in our pipelines, so do
        // not turn the warning-as-abort policy into a false GPU-AV failure.
        // Real shader/descriptor errors still fall through to the abort path.
        if (strstr(msg, "Internal Warning:") != nullptr) return VK_FALSE;
    }

    // Only print WARNING and ERROR — suppress INFO/VERBOSE noise
    bool isWarningOrError = (messageSeverity & (VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT |
                                                 VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)) != 0;
    if (isWarningOrError) {
        std::cerr << "validation(" << sev << ":" << tstr << ") [build: " << buildTimestamp << "] " << (pCallbackData && pCallbackData->pMessage ? pCallbackData->pMessage : "") << std::endl;
    }

    // Trap on any real ERROR or WARNING so we can fix it.
    // abort() generates a core dump (if ulimit permits) and allows
    // signal handlers / debuggers to catch the fault, unlike _exit().
    if (isWarningOrError) {
        abort();
    }
    return VK_FALSE;
}


void VulkanApp::initWindow() {
    if (!glfwInit()) {
        throw std::runtime_error("Failed to initialize GLFW");
    }

    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    // explicit allow window resizing
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
    // Optional startup window resolution override (benchmarks / headless
    // captures); default remains the fixed 1280x720 window.
    auto envDimension = [](const char* name, uint32_t fallback) -> uint32_t {
        const char* text = std::getenv(name);
        if (!text || !*text) return fallback;
        char* end = nullptr;
        const long parsed = std::strtol(text, &end, 10);
        if (end == text || *end != '\0' || parsed < 64 || parsed > 8192)
            return fallback;
        return static_cast<uint32_t>(parsed);
    };
    const uint32_t initialWidth =
        envDimension("VULKAN_WINDOW_WIDTH", WIDTH);
    const uint32_t initialHeight =
        envDimension("VULKAN_WINDOW_HEIGHT", HEIGHT);
    windowedWidth = static_cast<int>(initialWidth);
    windowedHeight = static_cast<int>(initialHeight);
    GLFWmonitor* startupMonitor = nullptr;
    if (const char* full = std::getenv("VULKAN_WINDOW_FULLSCREEN")) {
        if (full[0] != '\0' && full[0] != '0') {
            startupMonitor = glfwGetPrimaryMonitor();
            if (startupMonitor) glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
        }
    }
    window = glfwCreateWindow(static_cast<int>(initialWidth),
                              static_cast<int>(initialHeight),
                              "Vulkan Engine", startupMonitor, nullptr);
    // Headless verification: keep the real GPU surface (unlike a virtual X
    // server, which forces software Vulkan) but never map the window on the
    // user's desktop. Rendering/presentation still target the hidden window.
    if (const char* hide = std::getenv("VULKAN_HIDE_WINDOW")) {
        if (hide[0] != '0') glfwHideWindow(window);
    }
    // register resize callback so we can recreate the swapchain when user resizes window
    glfwSetWindowUserPointer(window, this);
    glfwSetFramebufferSizeCallback(window, framebufferResizeCallback);
    // keyboard input is handled by the event system (KeyboardPublisher)
    // do not register a direct key callback here to avoid duplicate handling
}

void VulkanApp::toggleFullscreen() {
    if (!window) return;

    if (!isFullscreen) {
        // store windowed position and size
        glfwGetWindowPos(window, &windowedPosX, &windowedPosY);
        glfwGetWindowSize(window, &windowedWidth, &windowedHeight);

        GLFWmonitor* monitor = glfwGetPrimaryMonitor();
        if (!monitor) return;
        const GLFWvidmode* mode = glfwGetVideoMode(monitor);
        if (!mode) return;

        glfwSetWindowMonitor(window, monitor, 0, 0, mode->width, mode->height, mode->refreshRate);
        isFullscreen = true;
        return;
    }

    // restore windowed mode
    glfwSetWindowMonitor(window, nullptr, windowedPosX, windowedPosY, windowedWidth, windowedHeight, 0);
    isFullscreen = false;
}

void VulkanApp::mainLoop() {
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        drawFrame();
    }
}

void VulkanApp::cleanup() {
    printf("[VulkanApp] cleanup start - device=%p\n", (void*)device);
    // Wake any web thread blocked on /render; the render loop has stopped, so
    // no further frame can fill a pending readback buffer.
    cancelFrameCapture("engine is shutting down");
    if (frameCaptureActive_) failFrameCaptureForCurrentFrame("engine is shutting down");
    // Stop CPU workers before the first device-wide wait/teardown. They can
    // still submit topology/upload/placement command buffers, which races
    // vkDeviceWaitIdle and then the destroy calls below. stopBackgroundThreads
    // is CPU-only (no Vulkan), so it is safe on both the normal and the
    // device-lost path.
    stopBackgroundThreads();
    // Stop unified pipeline compiler workers before the device wait/teardown:
    // a worker must not be inside vkCreate*Pipelines while resources are
    // destroyed. Running jobs finish; queued jobs are dropped.
    if (pipelineManager_) pipelineManager_->stopWorkers();
    bool isDeviceLost = false;
    if (device != VK_NULL_HANDLE) {
        VkResult waitRes = deviceWaitIdle();
        if (waitRes == VK_ERROR_DEVICE_LOST) {
            isDeviceLost = true;
            fprintf(stderr, "[VulkanApp] cleanup: device lost detected during vkDeviceWaitIdle, "
                            "continuing with degraded cleanup (skipping Vulkan destroy calls)\n");
        }
    }

    if (isDeviceLost) {
        // Device-lost teardown: every object may still be referenced by
        // cancelled-but-unfinished queue work, and the validation layer keeps
        // tracking such objects as in use, so ANY vkDestroy* would emit an
        // in-use VUID (e.g. VUID-vkDestroySemaphore-semaphore-05149,
        // VUID-vkDestroyFence-fence-01120). Destroying the device while objects
        // are outstanding would emit VUID-vkDestroyDevice-device-05137 instead.
        // The only validation-clean option is to destroy NOTHING: the process
        // is exiting and the OS/driver reclaim all resources at process
        // teardown. This includes skipping clean() (manager teardown) — any
        // non-Vulkan resources it would free are reclaimed by the OS too.
        deviceLost.store(true);
        // Deliberately leak Vulkan-managed pipeline objects on device loss
        // instead of issuing destroy calls against a lost device.
        if (pipelineManager_) pipelineManager_.release();
        pipelineBinaryCache_.reset();
        pipelineCacheStore_.reset();
        // Threads were already stopped above (CPU-only, no Vulkan).
        glfwTerminate();
        return;
    }

    // The final frame recorded a swapchain→buffer copy when the close request
    // was observed (see drawFrame). deviceWaitIdle() above guarantees the copy
    // has completed, so the host-visible buffer can be read back and saved now,
    // while the device/VMA are still alive.
    writeExitScreenshot();

    // Drain pending command buffers and run all deferred destroys BEFORE tearing
    // down the renderers. Deferred lambdas (e.g. VegetationRenderer::
    // destroyInstanceBuffer, registered via deferDestroyUntilFence) capture
    // `this` and access renderer-owned containers (e.g. chunkBuffers). If we ran
    // them AFTER clean() destroyed the renderers, the lambdas would read already
    // freed state -> use-after-free / heap corruption ("malloc(): invalid size").
    // deviceWaitIdle() above guarantees every registered fence has signalled, so
    // processPendingCommandBuffers() will actually execute the callbacks here.
    processPendingCommandBuffers();
    {
        std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
        for (auto &p : m_deferredDestroys) {
            p.second();
        }
        m_deferredDestroys.clear();
    }

    // Allow the derived app to release manager-owned Vulkan resources now while
    // the device, descriptor pools and command pool are still valid. This
    // ensures per-manager destructors can call Vulkan destroy functions (or
    // ImGui removal) before we tear down common objects below.
    clean();

    // Tear down the staging ring buffer while the device is still valid
    stagingRing.cleanup();

    // Do not destroy objects that are tracked by VulkanResourceManager here.
    // Let the centralized manager perform destruction while the device is still valid.
    // Process pending command buffers and run deferred destroys one more time,
    // then invoke the resource manager to cleanup tracked Vulkan objects.
    processPendingCommandBuffers();
    {
        std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
        for (auto &p : m_deferredDestroys) {
            if (!isDeviceLost) p.second();
        }
        m_deferredDestroys.clear();

        // Destroy any binary semaphores still outstanding at shutdown. These are
        // async-transfer signal semaphores that a final drawFrame never consumed
        // (m_extraWaitSemaphores). The frame-signal semaphores are now released
        // via deferDestroyUntilFence on the binary frame fence, which fires during
        // processPendingCommandBuffers() above. deviceWaitIdle() earlier guarantees
        // the GPU has FINISHED the signal operations — but that alone does not
        // make destruction legal: a binary semaphore whose signal was never
        // consumed by a wait must not be destroyed
        // (VUID-vkDestroySemaphore-semaphore-05149). A binary semaphore's
        // signaled state can only be consumed by a QUEUE wait — vkWaitSemaphores()
        // is illegal for binary semaphores, accepting only timeline semaphores
        // (VUID-VkSemaphoreWaitInfo-pSemaphores-03256) — so submit ONE empty
        // drain batch on the graphics queue that waits on every leftover
        // semaphore, then idle the queue. Because the signal operations have
        // already completed, the drain completes instantly. Each semaphore may
        // appear at most once in a single submit's wait list
        // (VUID-VkSubmitInfo2-pWaitSemaphores-02637), so dedupe first.
        if (!isDeviceLost && device != VK_NULL_HANDLE) {
            bool drainOk = true;
            std::vector<VkSemaphoreSubmitInfo> drainWaits;
            drainWaits.reserve(m_extraWaitSemaphores.size());
            for (auto &e : m_extraWaitSemaphores) {
                if (e.first == VK_NULL_HANDLE) continue;
                bool seen = false;
                for (auto &w : drainWaits)
                    if (w.semaphore == e.first) { seen = true; break; }
                if (seen) continue;
                VkSemaphoreSubmitInfo w{};
                w.sType     = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
                w.semaphore = e.first;
                w.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
                drainWaits.push_back(w);
            }
            if (!drainWaits.empty() && graphicsQueue != VK_NULL_HANDLE) {
                VkSubmitInfo2 si{};
                si.sType                   = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
                si.waitSemaphoreInfoCount  = (uint32_t)drainWaits.size();
                si.pWaitSemaphoreInfos     = drainWaits.data();
                VkResult drainRes = VK_SUCCESS;
                {
                    std::lock_guard<std::mutex> qlock(getQueueSubmitMutex(graphicsQueue));
                    drainRes = vkQueueSubmit2(graphicsQueue, 1, &si, VK_NULL_HANDLE);
                }
                if (drainRes != VK_SUCCESS) {
                    std::cerr << "[VulkanApp] cleanup: drain submit on leftover extra semaphores failed; skipping destroys (degraded shutdown)" << std::endl;
                    drainOk = false;
                } else {
                    VkResult drainIdleRes = VK_SUCCESS;
                    {
                        std::lock_guard<std::mutex> qlock(getQueueSubmitMutex(graphicsQueue));
                        drainIdleRes = vkQueueWaitIdle(graphicsQueue);
                    }
                    if (drainIdleRes != VK_SUCCESS) {
                        std::cerr << "[VulkanApp] cleanup: vkQueueWaitIdle (drain) failed: " << drainIdleRes << std::endl;
                    }
                }
            }
            for (auto &e : m_extraWaitSemaphores) {
                if (e.first == VK_NULL_HANDLE) continue;
                resources.removeSemaphore(e.first);
                if (drainOk) vkDestroySemaphore(device, e.first, nullptr);
            }
        }
        m_extraWaitSemaphores.clear();
    }
    // Persistent frame-graph timeline semaphores are owned by the application and
    // tracked by ResourceManager; just drop our references (the semaphores are
    // destroyed during device teardown, not here).
    m_compositeTimelineWaits.clear();
    // Destroy the frame timeline semaphore — kept alive until after the deferred
    // frame-fence destroys (which no longer query it) have run above.
    if (frameTimeline != VK_NULL_HANDLE) {
        resources.removeSemaphore(frameTimeline);
        vkDestroySemaphore(device, frameTimeline, nullptr);
        frameTimeline = VK_NULL_HANDLE;
    }
    // ImGui cleanup (must happen before destroying descriptor pools and device)
    printf("[VulkanApp] calling cleanupImGui() - imguiDescriptorPool=%p\n", (void*)imguiDescriptorPool);
    cleanupImGui();
    printf("[VulkanApp] cleanupImGui() returned\n");

    // Clear local semaphore handles now that ResourceManager destroyed tracked semaphores
    for (auto &s : imageAvailableSemaphores) s = VK_NULL_HANDLE;
    for (auto &s : renderFinishedSemaphores) s = VK_NULL_HANDLE;
    imageAvailableSemaphores.clear();
    renderFinishedSemaphores.clear();

    // Swapchain and surface teardown (not owned by resource manager)
    if (swapchain != VK_NULL_HANDLE) {
        auto fp = (PFN_vkDestroySwapchainKHR)vkGetInstanceProcAddr(instance, "vkDestroySwapchainKHR");
        if (fp) fp(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }
    if (surface != VK_NULL_HANDLE) {
        auto fp = (PFN_vkDestroySurfaceKHR)vkGetInstanceProcAddr(instance, "vkDestroySurfaceKHR");
        if (fp) fp(instance, surface, nullptr);
        surface = VK_NULL_HANDLE;
    }

    // Destroy window and terminate GLFW BEFORE destroying Vulkan instance
    if (window) {
        glfwDestroyWindow(window);
        window = nullptr;
    }
    glfwTerminate();

    // Ensure any pending command buffers have been processed and deferred destruction callbacks
    // have been executed before destroying the device to avoid object-tracking warnings.
    // Wait for all pending command buffers (blocks until fences signal) so deferred destroys
    // that were enqueued with VK_NULL_HANDLE can run safely.
    waitForAllPendingCommandBuffers();
    // Process pending command buffers and deferred destroys once more to flush callbacks.
    processPendingCommandBuffers();
    // As a final safety measure, run any remaining deferred destroy callbacks now while
    // the device and related objects are still valid. This prevents vkDestroyDevice
    // object-tracking warnings for things that were missed.
    {
        std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
        for (auto &p : m_deferredDestroys) {
            if (!deviceLost) p.second();
        }
        m_deferredDestroys.clear();
    }
    // Final sweep of pending callbacks before destroying device
    processPendingCommandBuffers();
    {
        std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
        for (auto &p : m_deferredDestroys) {
            if (!deviceLost) p.second();
        }
        m_deferredDestroys.clear();
    }
    // Save the persistent pipeline cache while all compiled data is still
    // resident (before manager/resource teardown) so diagnostics include the
    // measured save time.
    savePipelineCache();
    // Diagnostics and unified pipeline teardown happen after all renderers
    // have released their handles and before ResourceManager sweeps remaining
    // resources. Registry destroy callbacks remove each handle from the
    // resource manager, preventing double destroys.
    printPipelineStatsIfRequested();
    if (pipelineManager_) {
        pipelineManager_->shutdown();
        pipelineManager_.reset();
    }
    printf("[VulkanApp] about to vkDestroyDevice(device=%p)\n", (void*)device);
        resources.cleanup(device);
        vma.destroy();
        if (pipelineCache != VK_NULL_HANDLE) {
            vkDestroyPipelineCache(device, pipelineCache, nullptr);
            pipelineCache = VK_NULL_HANDLE;
        }
        if (device != VK_NULL_HANDLE) {
        // Ensure the device is idle and no further commands are executing
        VkResult finalIdleRes = deviceWaitIdle();
        if (finalIdleRes != VK_SUCCESS) {
            std::cerr << "[VulkanApp] cleanup: final vkDeviceWaitIdle failed: " << finalIdleRes << std::endl;
        }
        // Final sweep of pending callbacks
        processPendingCommandBuffers();
        vkDestroyDevice(device, nullptr);
        device = VK_NULL_HANDLE;
    }
    printf("[VulkanApp] vkDestroyDevice returned\n");

    if (debugMessenger != VK_NULL_HANDLE) {
        auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
        if (func) func(instance, debugMessenger, nullptr);
        debugMessenger = VK_NULL_HANDLE;
    }

    if (instance != VK_NULL_HANDLE) {
        vkDestroyInstance(instance, nullptr);
        instance = VK_NULL_HANDLE;
    }
    printf("[VulkanApp] vkDestroyInstance returned\n");
}

VkDescriptorPool VulkanApp::createImGuiDescriptorPool() {
    // Descriptor types the ImGui Vulkan backend may allocate from its pool.
    static constexpr VkDescriptorPoolSize pool_sizes[] = {
        { VK_DESCRIPTOR_TYPE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1000 },
        { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1000 },
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER_DYNAMIC, 1000 },
        { VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT, 1000 }
    };

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 1000 * (uint32_t)std::size(pool_sizes);
    pool_info.poolSizeCount = static_cast<uint32_t>(std::size(pool_sizes));
    pool_info.pPoolSizes = pool_sizes;

    VkDescriptorPool pool = VK_NULL_HANDLE;
    if (vkCreateDescriptorPool(device, &pool_info, nullptr, &pool) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return pool;
}

void VulkanApp::fillImGuiInitInfo(ImGui_ImplVulkan_InitInfo& init_info) {
    init_info = {};
    init_info.Instance = instance;
    init_info.PhysicalDevice = physicalDevice;
    init_info.Device = device;
    init_info.QueueFamily = findQueueFamilies(physicalDevice).graphicsFamily.value();
    init_info.Queue = graphicsQueue;
    init_info.PipelineCache = pipelineCache;
    init_info.DescriptorPool = imguiDescriptorPool;
    init_info.MinImageCount = 2;
    init_info.ImageCount = static_cast<uint32_t>(swapchainImages.size());
    init_info.Allocator = nullptr;
    init_info.MinAllocationSize = 1024 * 1024; // Pad to 1MB to suppress validation small-allocation warnings
    init_info.CheckVkResultFn = [](VkResult err) {
        if (err != VK_SUCCESS) {
            std::cerr << "[ImGui] Vulkan error: " << err << std::endl;
            abort();
        }
    };
    VkPipelineRenderingCreateInfo imguiPipelineRenderingInfo{};
    imguiPipelineRenderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    imguiPipelineRenderingInfo.colorAttachmentCount = 1;
    imguiPipelineRenderingInfo.pColorAttachmentFormats = &swapchainImageFormat;
    imguiPipelineRenderingInfo.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    imguiPipelineRenderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;
    init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    init_info.PipelineInfoMain.PipelineRenderingCreateInfo = imguiPipelineRenderingInfo;
    init_info.UseDynamicRendering = true;
}

void VulkanApp::initImGui() {
    // Create descriptor pool for ImGui
    imguiDescriptorPool = createImGuiDescriptorPool();
    if (imguiDescriptorPool == VK_NULL_HANDLE) {
        throw std::runtime_error("failed to create ImGui descriptor pool!");
    }
    // Register ImGui descriptor pool
    resources.addDescriptorPool(imguiDescriptorPool, "VulkanApp: imguiDescriptorPool");

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO(); (void)io;
    ImGui::StyleColorsDark();

    // Theme fonts: the stock ImGui family for Classic and Rajdhani for the
    // default Futuristic theme. Font Awesome is merged into every family so
    // the radial menu and widget icons survive a live theme switch.
    app::loadImGuiThemeFonts();

    ImGui_ImplGlfw_InitForVulkan(window, true);

    ImGui_ImplVulkan_InitInfo init_info{};
    fillImGuiInitInfo(init_info);

    bool imguiInitOk = ImGui_ImplVulkan_Init(&init_info);
    printf("[ImGui] ImGui_ImplVulkan_Init returned %s\n", imguiInitOk ? "true" : "false");

    // Fonts are uploaded automatically by the backend on first NewFrame()
    if (!imguiInitOk) {
        printf("[ImGui] ERROR: ImGui_ImplVulkan_Init failed!\n");
        return;
    }

    // Upload the dynamic font atlas now, before setup starts any worker
    // submissions. The backend creates/uploads textures inside
    // RenderDrawData with its own vkQueueSubmit/vkQueueWaitIdle; doing it
    // during init keeps that internal submit from racing the frame/upload
    // submissions (VVL THREADING ERROR on the first frame otherwise). The
    // recorded command buffer carries no draws (no windows yet) and is never
    // submitted.
    {
        if (io.DisplaySize.x <= 0.0f || io.DisplaySize.y <= 0.0f)
            io.DisplaySize = ImVec2(static_cast<float>(WIDTH), static_cast<float>(HEIGHT));
        ImGui_ImplVulkan_NewFrame();
        ImGui::NewFrame();
        ImGui::EndFrame();
        if (ImDrawData* drawData = ImGui::GetDrawData()) {
            VkCommandBuffer cmd = VK_NULL_HANDLE;
            VkCommandBufferAllocateInfo allocInfo{};
            allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
            allocInfo.commandPool = transientCommandPool;
            allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
            allocInfo.commandBufferCount = 1;
            if (vkAllocateCommandBuffers(device, &allocInfo, &cmd) == VK_SUCCESS) {
                VkCommandBufferBeginInfo beginInfo{};
                beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
                beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
                vkBeginCommandBuffer(cmd, &beginInfo);
                ImGui_ImplVulkan_RenderDrawData(drawData, cmd);
                vkEndCommandBuffer(cmd);
                vkFreeCommandBuffers(device, transientCommandPool, 1, &cmd);
            }
        }
    }
}

void VulkanApp::cleanupImGui() {
    if (imguiDescriptorPool != VK_NULL_HANDLE) {
        printf("[VulkanApp] cleanupImGui start - imguiDescriptorPool=%p device=%p\n", (void*)imguiDescriptorPool, (void*)device);
        deviceWaitIdle();
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        // Unregister and destroy descriptor pool immediately to avoid leaks
        resources.removeDescriptorPool(imguiDescriptorPool);
        vkDestroyDescriptorPool(device, imguiDescriptorPool, nullptr);
        imguiDescriptorPool = VK_NULL_HANDLE;
        printf("[VulkanApp] cleanupImGui done\n");
    }
}

// Default empty implementations for overridable hooks declared in the header.
void VulkanApp::renderImGui() {
    // No-op default
}

void VulkanApp::postSubmit() {
    // No-op default
}




VkSurfaceFormatKHR VulkanApp::chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR>& availableFormats) {
    for (const auto& availableFormat : availableFormats) {
        if (availableFormat.format == VK_FORMAT_B8G8R8A8_SRGB && availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            return availableFormat;
        }
    }
    throw std::runtime_error("chooseSwapSurfaceFormat: required surface format VK_FORMAT_B8G8R8A8_SRGB/VK_COLOR_SPACE_SRGB_NONLINEAR_KHR not available");
}

VkPresentModeKHR VulkanApp::chooseSwapPresentMode(const std::vector<VkPresentModeKHR>& availablePresentModes) {
    // If V-Sync is disabled, prefer IMMEDIATE mode for uncapped FPS (lowest latency, may tear)
    if (!vsyncEnabled) {
        for (const auto& availablePresentMode : availablePresentModes) {
            if (availablePresentMode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
                return availablePresentMode;
            }
        }
    }
    // With V-Sync enabled, prefer MAILBOX (triple-buffering, low latency, no tearing)
    for (const auto& availablePresentMode : availablePresentModes) {
        if (availablePresentMode == VK_PRESENT_MODE_MAILBOX_KHR) return availablePresentMode;
    }
    throw std::runtime_error("chooseSwapPresentMode: preferred present mode not available (no fallback allowed)");
}

VkExtent2D VulkanApp::chooseSwapExtent(const VkSurfaceCapabilitiesKHR& capabilities) {
    if (capabilities.currentExtent.width != UINT32_MAX) {
        return capabilities.currentExtent;
    } else {
        int fbWidth = static_cast<int>(WIDTH);
        int fbHeight = static_cast<int>(HEIGHT);
        if (window) glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        VkExtent2D actualExtent = {
            static_cast<uint32_t>(std::max(fbWidth, 1)),
            static_cast<uint32_t>(std::max(fbHeight, 1))};
        actualExtent.width = std::max(capabilities.minImageExtent.width, std::min(capabilities.maxImageExtent.width, actualExtent.width));
        actualExtent.height = std::max(capabilities.minImageExtent.height, std::min(capabilities.maxImageExtent.height, actualExtent.height));
        return actualExtent;
    }
}

void VulkanApp::createSwapchain() {
    // query support
    VkSurfaceCapabilitiesKHR capabilities;
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physicalDevice, surface, &capabilities);

    uint32_t formatCount;
    vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(formatCount);
    if (formatCount != 0) vkGetPhysicalDeviceSurfaceFormatsKHR(physicalDevice, surface, &formatCount, formats.data());

    uint32_t presentModeCount;
    vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    if (presentModeCount != 0) vkGetPhysicalDeviceSurfacePresentModesKHR(physicalDevice, surface, &presentModeCount, presentModes.data());

    VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(formats);
    VkPresentModeKHR presentMode = chooseSwapPresentMode(presentModes);
    VkExtent2D extent = chooseSwapExtent(capabilities);

    uint32_t imageCount = capabilities.minImageCount + 1;
    if (capabilities.maxImageCount > 0 && imageCount > capabilities.maxImageCount) {
        imageCount = capabilities.maxImageCount;
    }

    VkSwapchainCreateInfoKHR createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    createInfo.surface = surface;
    createInfo.minImageCount = imageCount;
    createInfo.imageFormat = surfaceFormat.format;
    createInfo.imageColorSpace = surfaceFormat.colorSpace;
    createInfo.imageExtent = extent;
    createInfo.imageArrayLayers = 1;
    createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    // Feature-detect swapchain readback for the exit screenshot: only request
    // TRANSFER_SRC when the surface reports it (some surfaces do not).
    screenshotSupportsTransferSrc = (capabilities.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
    if (screenshotSupportsTransferSrc) {
        createInfo.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    }

    QueueFamilyIndices indices = findQueueFamilies(physicalDevice);
    uint32_t queueFamilyIndices[] = {indices.graphicsFamily.value(), indices.presentFamily.value()};

    if (indices.graphicsFamily != indices.presentFamily) {
        createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
        createInfo.queueFamilyIndexCount = 2;
        createInfo.pQueueFamilyIndices = queueFamilyIndices;
    } else {
        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.queueFamilyIndexCount = 0;
        createInfo.pQueueFamilyIndices = nullptr;
    }

    createInfo.preTransform = capabilities.currentTransform;
    createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    createInfo.presentMode = presentMode;
    createInfo.clipped = VK_TRUE;
    createInfo.oldSwapchain = VK_NULL_HANDLE;

    auto fpCreateSwapchain = (PFN_vkCreateSwapchainKHR)vkGetInstanceProcAddr(instance, "vkCreateSwapchainKHR");
    if (fpCreateSwapchain == nullptr || fpCreateSwapchain(device, &createInfo, nullptr, &swapchain) != VK_SUCCESS) {
        // try using device-level create
        if (vkCreateSwapchainKHR(device, &createInfo, nullptr, &swapchain) != VK_SUCCESS) {
            throw std::runtime_error("failed to create swap chain!");
        }
    }

    uint32_t actualImageCount = 0;
    VkResult imgCountRes = vkGetSwapchainImagesKHR(device, swapchain, &actualImageCount, nullptr);
    if (imgCountRes != VK_SUCCESS) {
        std::cerr << "vkGetSwapchainImagesKHR (count) failed: " << imgCountRes << std::endl;
        throw std::runtime_error("failed to get swapchain image count!");
    }
    swapchainImages.resize(actualImageCount);
    VkResult imgQueryRes = vkGetSwapchainImagesKHR(device, swapchain, &actualImageCount, swapchainImages.data());
    if (imgQueryRes != VK_SUCCESS) {
        std::cerr << "vkGetSwapchainImagesKHR (images) failed: " << imgQueryRes << std::endl;
        throw std::runtime_error("failed to get swapchain images!");
    }
    swapchainImageFormat = surfaceFormat.format;
    swapchainExtent = extent;
}

void VulkanApp::createCommandPool() {
    // destroy existing pools (if any)
    if (commandPool != VK_NULL_HANDLE) {
        resources.removeCommandPool(commandPool);
        vkDestroyCommandPool(device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
    }
    // Destroy per-frame pools
    for (VkCommandPool& p : frameCommandPools) {
        if (p != VK_NULL_HANDLE) {
            resources.removeCommandPool(p);
            vkDestroyCommandPool(device, p, nullptr);
            p = VK_NULL_HANDLE;
        }
    }
    frameCommandPools.clear();
    if (transientCommandPool != VK_NULL_HANDLE) {
        resources.removeCommandPool(transientCommandPool);
        vkDestroyCommandPool(device, transientCommandPool, nullptr);
        transientCommandPool = VK_NULL_HANDLE;
    }

    QueueFamilyIndices queueFamilyIndices = findQueueFamilies(physicalDevice);

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndices.graphicsFamily.value();
    // No RESET_COMMAND_BUFFER_BIT: we reset whole pools via vkResetCommandPool.
    poolInfo.flags = 0;

    // Keep commandPool for legacy allocation (may hold other transient buffers).
    if (vkCreateCommandPool(device, &poolInfo, nullptr, &commandPool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create command pool!");
    }
    resources.addCommandPool(commandPool, "VulkanApp: commandPool");

    // Create one per-frame pool so that vkResetCommandPool resets only the
    // current frame's command buffer without touching in-flight frames.
    const uint32_t numImages = static_cast<uint32_t>(swapchainImages.size());
    frameCommandPools.resize(numImages, VK_NULL_HANDLE);
    for (uint32_t i = 0; i < numImages; ++i) {
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &frameCommandPools[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create per-frame command pool!");
        }
        resources.addCommandPool(frameCommandPools[i], "VulkanApp: frameCommandPool");
    }

    // secondary/transient pool for short-lived or async work
    VkCommandPoolCreateInfo transInfo{};
    transInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    transInfo.queueFamilyIndex = queueFamilyIndices.graphicsFamily.value();
    transInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    if (vkCreateCommandPool(device, &transInfo, nullptr, &transientCommandPool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create transient command pool!");
    }
    resources.addCommandPool(transientCommandPool, "VulkanApp: transientCommandPool");

    // initialize async bookkeeping containers (m_submissionMutex guards all)
    m_pendingCommandBuffers.clear();
    m_pendingCommandBuffersSet.clear();
    m_cmdQueueMap.clear();
    m_extraWaitSemaphores.clear();
}

// Pre-allocate async command pool ring so allocatePrimaryCommandBuffer can
// reuse pools instead of creating/destroying one per call.
void VulkanApp::createAsyncCmdPoolRing() {
    QueueFamilyIndices qfi = findQueueFamilies(physicalDevice);
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = qfi.graphicsFamily.value();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (uint32_t i = 0; i < ASYNC_CMD_POOL_RING_SIZE; i++) {
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &asyncCmdPoolRing[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create async command pool ring");
        }
        resources.addCommandPool(asyncCmdPoolRing[i], "VulkanApp: asyncCmdPoolRing");

        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool = asyncCmdPoolRing[i];
        allocInfo.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &allocInfo, &asyncCmdBufferRing[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to pre-allocate async command buffer");
        }
        if (vkCreateFence(device, &fenceInfo, nullptr, &asyncCmdFenceRing[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create async ring fence");
        }
        resources.addFence(asyncCmdFenceRing[i], "VulkanApp: asyncCmdFenceRing");
    }
}

void VulkanApp::createSingleTimeCmdRing() {
    QueueFamilyIndices qfi = findQueueFamilies(physicalDevice);
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = qfi.graphicsFamily.value();
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    for (uint32_t i = 0; i < SINGLE_TIME_CMD_RING_SIZE; i++) {
        if (vkCreateCommandPool(device, &poolInfo, nullptr, &singleTimeCmdPools[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create single-time command pool");
        }
        resources.addCommandPool(singleTimeCmdPools[i], "VulkanApp: singleTimeCmdPool");
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandPool = singleTimeCmdPools[i];
        allocInfo.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &allocInfo, &singleTimeCmdBuffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to pre-allocate single-time command buffer");
        }
        if (vkCreateFence(device, &fenceInfo, nullptr, &singleTimeCmdFences[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create single-time ring fence");
        }
        resources.addFence(singleTimeCmdFences[i], "VulkanApp: singleTimeCmdFence");
    }
}

void VulkanApp::runSingleTimeCommands(const std::function<void(VkCommandBuffer)>& fn) {
    // Pick a ring slot first; singleTimeCmdNext is atomic, so any four
    // consecutive callers get four distinct slots. Each slot owns its command
    // pool, command buffer and fence, so two threads may record and submit on
    // different slots at the same time. The per-slot mutex covers the whole
    // wait/reset/record/submit/wait sequence: two threads can only collide on
    // the same slot after the ring wraps (more than four in-flight calls), and
    // then the slot mutex serializes exactly those two. The queue submit mutex
    // (inside) still serializes vkQueueSubmit2 itself, and the layout-update
    // locks are unchanged -- neither is held while waiting for the fence.
    const uint32_t idx = singleTimeCmdNext.fetch_add(1) % SINGLE_TIME_CMD_RING_SIZE;
    std::lock_guard<std::mutex> singleTimeLock(singleTimeSlotMutexes[idx]);
    VkCommandBuffer cmd = singleTimeCmdBuffers[idx];
    VkFence fence = singleTimeCmdFences[idx];
    // Wait for the previous submission using this ring slot to complete
    // before reusing the command buffer.
    waitFence(device, fence);
    // The fence is now provably signaled (we waited) and therefore no longer
    // pending, so it is legal to reset and reuse it.  This avoids the old
    // recreate + defer-destroy path, which forced a full vkQueueWaitIdle(q) per
    // rotation inside processPendingCommandBuffers() and serialized the queue.
    // Fence reset does not require a queue idle.
    resetFence(device, fence);
    vkResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
        throw std::runtime_error("failed to begin command buffer in runSingleTimeCommands");
    }

    try {
        fn(cmd);
    } catch (...) {
        vkEndCommandBuffer(cmd);
        VkCommandBufferSubmitInfo cmdBufInfo{};
        cmdBufInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
        cmdBufInfo.commandBuffer = cmd;

    VkSubmitInfo2 submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        submitInfo.commandBufferInfoCount = 1;
        submitInfo.pCommandBufferInfos = &cmdBufInfo;
        {
            std::lock_guard<std::mutex> lock(getQueueSubmitMutex(graphicsQueue));
            SubmissionTracker::record("sync");
            VkResult sr = submitWithFence(graphicsQueue, 1, &submitInfo, fence);
            if (sr == VK_ERROR_DEVICE_LOST) {
                deviceLost.store(true);
                throw;
            }
        }
        waitFence(device, fence);
        throw;
    }

    if (vkEndCommandBuffer(cmd) != VK_SUCCESS) {
        throw std::runtime_error("failed to end command buffer in runSingleTimeCommands");
    }

    VkCommandBufferSubmitInfo cmdBufInfo{};
    cmdBufInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmdBufInfo.commandBuffer = cmd;

    VkSubmitInfo2 submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submitInfo.commandBufferInfoCount = 1;
    submitInfo.pCommandBufferInfos = &cmdBufInfo;

    {
        std::lock_guard<std::mutex> lock(getQueueSubmitMutex(graphicsQueue));
        // Assign a submit id for this submission for diagnostics
        uint64_t submitId = m_submitCounter.fetch_add(1);
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            m_cmdSubmitMap[cmd] = submitId;
        }

        // Promote pending layout updates before submit so validation sees
        // a populated authoritative layout for affected subresources.
        preApplyPendingLayoutsBeforeSubmit(cmd);

        SubmissionTracker::record("single");
        VkResult submitRes = submitWithFence(graphicsQueue, 1, &submitInfo, fence);
        if (submitRes != VK_SUCCESS) {
            if (submitRes == VK_ERROR_DEVICE_LOST) {
                deviceLost.store(true);
                std::cerr << "[VulkanApp] runSingleTimeCommands: vkQueueSubmit2 returned VK_ERROR_DEVICE_LOST\n";
                return;
            } else {
                throw std::runtime_error("failed to submit command buffer in runSingleTimeCommands");
            }
        }
    }

    // Wait for completion of the submitted command buffer via the fence,
    // then apply pending layout updates.
    waitFence(device, fence);

    // Apply any pending layout updates recorded while recording this
    // single-time command buffer (GPU work is complete — waited on fence).
    applyPendingLayoutUpdatesForCommandBuffer(cmd);
}

VkFence VulkanApp::runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore) {
    // VK_NULL_HANDLE historically meant "use the graphics queue".
    return runSingleTimeCommandsAsync(fn, outSemaphore, graphicsQueue);
}

VkFence VulkanApp::runSingleTimeCommandsAsync(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore, VkQueue targetQueue) {
    // Use the pre-allocated async command buffer ring to avoid per-call
    // vkAllocateCommandBuffers / vkFreeCommandBuffers churn.
    VkCommandBuffer cmd = allocatePrimaryCommandBuffer();

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    if (vkBeginCommandBuffer(cmd, &beginInfo) != VK_SUCCESS) {
        throw std::runtime_error("failed to begin command buffer in runSingleTimeCommandsAsync");
    }
    fn(cmd);
    // Do NOT call vkEndCommandBuffer here; submitCommandBufferAsync will end and submit it.
    // Note: allocatePrimaryCommandBuffer already set m_commandBufferPoolMap and
    // m_cmdToRingSlot, so submitCommandBufferAsync will find them and avoid
    // assigning a transientCommandPool fallback.

    // Submit asynchronously and return the fence so the caller may track completion.
    // Submit to the requested queue so upload work overlaps frame rendering
    // instead of contending for the main graphics queue's submit mutex. Cross-queue
    // ordering is preserved: submitCommandBufferAsyncToQueue registers the completion
    // semaphore in m_extraWaitSemaphores, which drawFrame waits on before rendering.
    VkFence fence = submitCommandBufferAsyncToQueue(cmd, targetQueue, outSemaphore);
    return fence;
}

VkFence VulkanApp::runSingleTimeCommandsAsyncOnTransfer(const std::function<void(VkCommandBuffer)>& fn, VkSemaphore* outSemaphore) {
    // Route uploads to the distinct graphics-family geometry queue when one was
    // acquired (gfxRequested > 2), so staging copies overlap frame rendering
    // instead of contending for the main graphics queue's submit mutex. This is
    // feature-detected: when no distinct queue exists the path falls back to the
    // main graphics queue, preserving the documented RADV/RENOIR safety net (a
    // dedicated *transfer-family* queue is the one that caused GPUVM faults;
    // geometryQueue is the same graphics family, just a separate queue object).
    // A completion semaphore is always registered so drawFrame waits for the
    // upload before consuming the (newly created) buffer, keeping cross-queue
    // ordering correct.
    // Route uploads to the distinct graphics-family geometry queue when one was
    // acquired (geometryTransferQueue() != VK_NULL_HANDLE, i.e. a separate Queue
    // object), so staging copies overlap frame rendering. Otherwise fall back to
    // the main graphics queue (preserving the RADV/RENOIR safety net).
    VkQueue q = geometryTransferQueue_;
    if (q != VK_NULL_HANDLE) {
        VkSemaphore sem = VK_NULL_HANDLE;
        VkFence fence = runSingleTimeCommandsAsync(fn, &sem, q);
        if (outSemaphore) *outSemaphore = sem;
        return fence;
    }
    return runSingleTimeCommandsAsync(fn, outSemaphore);
}

void VulkanApp::runSingleTimeCommandsOnTransfer(const std::function<void(VkCommandBuffer)>& fn) {
    // All transfers (sync and async) use the graphics queue. The dedicated
    // transfer queue on RADV/RENOIR causes GPU instability with buffer copies
    // that are later read by rendering — even with correct synchronization.
    // Same-queue transfers with pipeline barriers are always safe.
    runSingleTimeCommands(fn);
}

namespace {
// Process-wide serialization for host-side VkFence access. VkFence is
// externally synchronized by the Vulkan spec, and this app queries the same
// fences from the frame loop, the deferred-destroy pump (which may run on a
// worker via throttleIfTooManyPending) and renderer worker threads. Without
// this mutex the validation layer reports
//   vkGetFenceStatus(): THREADING ERROR : object of type VkFence is
//   simultaneously used ...
// It is held only for the non-blocking driver call, so a poll loop still
// sleeps between polls and never blocks unrelated fence waits for long.
std::mutex g_fenceAccessMutex;
} // namespace

VkResult VulkanApp::getFenceStatus(VkDevice device, VkFence fence) {
    if (fence == VK_NULL_HANDLE) return VK_SUCCESS;
    std::lock_guard<std::mutex> lk(g_fenceAccessMutex);
    return vkGetFenceStatus(device, fence);
}

VkResult VulkanApp::resetFence(VkDevice device, VkFence fence) {
    if (fence == VK_NULL_HANDLE) return VK_SUCCESS;
    std::lock_guard<std::mutex> lk(g_fenceAccessMutex);
    return vkResetFences(device, 1, &fence);
}

void VulkanApp::destroyFence(VkDevice device, VkFence fence) {
    if (fence == VK_NULL_HANDLE) return;
    std::lock_guard<std::mutex> lk(g_fenceAccessMutex);
    vkDestroyFence(device, fence, nullptr);
}

VkResult VulkanApp::submitWithFence(VkQueue queue, uint32_t submitCount,
                                    const VkSubmitInfo2* submits, VkFence fence) {
    if (fence == VK_NULL_HANDLE)
        return vkQueueSubmit2(queue, submitCount, submits, fence);
    // The fence parameter is externally synchronized by the spec (vk.xml
    // externsync="true"). The async path publishes its pending entry before
    // submitting, so another thread's pump may already poll this fence; hold
    // the same mutex those queries use for the duration of the submit call.
    std::lock_guard<std::mutex> lk(g_fenceAccessMutex);
    return vkQueueSubmit2(queue, submitCount, submits, fence);
}

VkResult VulkanApp::waitFence(VkDevice device, VkFence fence, uint64_t timeoutNs) {
    if (fence == VK_NULL_HANDLE) return VK_SUCCESS;
    // Poll the fence status instead of vkWaitForFences. The validation layer's
    // vkWaitForFences performs an internal state-tracking wait with a finite
    // timeout that spuriously reports INTERNAL-ERROR-VkFence-state-timeout (this
    // is most likely a validation bug) on slow or first submissions, aborting the
    // app. vkGetFenceStatus is non-blocking and has no such internal wait; polling
    // it waits for the same GPU completion in a spec-valid, validation-clean way.
    const uint64_t pollNs = 100'000ULL; // 100 µs between polls
    uint64_t waited = 0;
    while (true) {
        VkResult r = getFenceStatus(device, fence);
        if (r == VK_SUCCESS || r == VK_ERROR_DEVICE_LOST) return r;
        if (r != VK_NOT_READY) return r; // unexpected error — surface it
        if (timeoutNs != UINT64_MAX) {
            if (waited >= timeoutNs) return VK_TIMEOUT;
            uint64_t sleepNs = std::min(pollNs, timeoutNs - waited);
            std::this_thread::sleep_for(std::chrono::nanoseconds(sleepNs));
            waited += sleepNs;
        } else {
            std::this_thread::sleep_for(std::chrono::nanoseconds(pollNs));
        }
    }
}

VkResult VulkanApp::trackedFenceStatus(VkFence fence) {
    if (fence == VK_NULL_HANDLE) return VK_SUCCESS;
    std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
    // The pump erases the pending entry and untracks the fence before it is
    // destroyed, so an untracked handle means "completed and freed", never a
    // fence we may still query.
    if (!resources.find((uintptr_t)fence).has_value()) return VK_SUCCESS;
    return getFenceStatus(device, fence);
}

VkResult VulkanApp::waitTrackedFence(VkFence fence, uint64_t timeoutNs) {
    if (fence == VK_NULL_HANDLE) return VK_SUCCESS;
    const uint64_t pollNs = 100'000ULL;
    uint64_t waited = 0;
    while (true) {
        VkResult r;
        {
            // Atomic with the pump's removeFence + vkDestroyFence: if the fence
            // is still tracked here, it cannot be destroyed until we release
            // m_submissionMutex after the (non-blocking) status query.
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            if (!resources.find((uintptr_t)fence).has_value()) return VK_SUCCESS;
            r = getFenceStatus(device, fence);
        }
        if (r == VK_SUCCESS || r == VK_ERROR_DEVICE_LOST) return r;
        if (r != VK_NOT_READY) return r;
        if (timeoutNs != UINT64_MAX) {
            if (waited >= timeoutNs) return VK_TIMEOUT;
            uint64_t sleepNs = std::min(pollNs, timeoutNs - waited);
            std::this_thread::sleep_for(std::chrono::nanoseconds(sleepNs));
            waited += sleepNs;
        } else {
            std::this_thread::sleep_for(std::chrono::nanoseconds(pollNs));
        }
    }
}

VkResult VulkanApp::deviceWaitIdle() {
    // Serialize with every queue submission: vkDeviceWaitIdle uses all queues,
    // and a background worker (topology/upload/vegetation placement) may still
    // be submitting. Without this lock the validation layer reports
    // "VkQueue is simultaneously used" at the worker's vkQueueSubmit2.
    std::lock_guard<std::mutex> lock(getQueueSubmitMutex(graphicsQueue));
    return vkDeviceWaitIdle(device);
}

void VulkanApp::waitForFrameFences() {
    // Copy current in-flight fences under m_submissionMutex (the mutex that
    // guards the slot list and the deferred-destroy callback that clears it),
    // then use waitTrackedFence so a fence destroyed by a worker's pump between
    // the copy and the poll is treated as complete instead of dereferenced.
    // thread_local: callable from worker threads too.
    static thread_local std::vector<VkFence> fences;
    {
        std::lock_guard<std::recursive_mutex> lock(m_submissionMutex);
        fences = inFlightFences;
    }
    for (VkFence f : fences) {
        if (f != VK_NULL_HANDLE) {
            waitTrackedFence(f);
        }
    }
}

void VulkanApp::createImageWithVma(const VkImageCreateInfo& imageInfo, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName) {
    VmaAllocationCreateInfo allocCI{};
    allocCI.usage = VMA_MEMORY_USAGE_AUTO;
    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        allocCI.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
                      | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    if (properties & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
        allocCI.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    VmaAllocationInfo allocInfo;
    if (vmaCreateImage(vma.allocator, &imageInfo, &allocCI, &image, &allocation, &allocInfo) != VK_SUCCESS)
        throw std::runtime_error(std::string("failed to create image with VMA: ") + (debugName ? debugName : "unnamed"));

    imageMemory = allocInfo.deviceMemory;

    resources.addImageVma(image, allocation, debugName ? debugName : "VulkanApp: image");

    // Initialize per-layer layout tracking (default UNDEFINED)
    {
        std::lock_guard<std::mutex> lk(imageLayoutMutex);
        uint32_t layers = imageInfo.arrayLayers;
        for (uint32_t l = 0; l < layers; ++l) {
            uint64_t key = ( (uint64_t)(uintptr_t)image << 32 ) | (uint64_t)l;
            imageLayerLayouts[key] = VK_IMAGE_LAYOUT_UNDEFINED;
        }
    }
}

void VulkanApp::createImage(uint32_t width, uint32_t height, VkFormat format, VkImageTiling tiling, uint32_t mipLevelCount, VkImageUsageFlags usage, VkMemoryPropertyFlags properties, VkImage& image, VmaAllocation& allocation, VkDeviceMemory& imageMemory, const char* debugName) {
    VkImageCreateInfo imageInfo{};
    std::memset(&imageInfo, 0, sizeof(imageInfo));
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = nullptr;
    imageInfo.flags = 0;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = mipLevelCount;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = tiling;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.queueFamilyIndexCount = 0;
    imageInfo.pQueueFamilyIndices = nullptr;

    createImageWithVma(imageInfo, properties, image, allocation, imageMemory, debugName);
}

void VulkanApp::destroyImageWithVma(VkImage image, VmaAllocation allocation, VkDeviceMemory imageMemory) {
    if (image == VK_NULL_HANDLE) return;
    if (allocation && vma.allocator) {
        resources.removeImage(image);
        vmaDestroyImage(vma.allocator, image, allocation);
    } else {
        if (image != VK_NULL_HANDLE) {
            resources.removeImage(image);
            vkDestroyImage(device, image, nullptr);
        }
        if (imageMemory != VK_NULL_HANDLE) {
            resources.removeDeviceMemory(imageMemory);
            vkFreeMemory(device, imageMemory, nullptr);
        }
    }
}

// Record mipmap generation commands into an existing command buffer (no begin/end or wait)
void VulkanApp::recordGenerateMipmaps(VkCommandBuffer commandBuffer, VkImage image, VkFormat imageFormat, int32_t texWidth, int32_t texHeight, uint32_t mipLevels, uint32_t layerCount, uint32_t baseArrayLayer) {
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.image = image;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.layerCount = 1;

    for (uint32_t layer = 0; layer < layerCount; ++layer) {
        int32_t mipWidth = texWidth;
        int32_t mipHeight = texHeight;
        uint32_t targetLayer = baseArrayLayer + layer;

        // ensure base level is in TRANSFER_DST_OPTIMAL before generating mips
        // Use recordTransitionImageLayoutLayer so the barrier is skipped if
        // the subresource is already in TRANSFER_DST_OPTIMAL (e.g. after a
        // compute-shader mip-prep barrier from TextureMixer). When the image
        // needs a real transition, the helper picks the correct access masks
        // from the effective old layout.
        recordTransitionImageLayoutLayer(commandBuffer, image, imageFormat,
                                         VK_IMAGE_LAYOUT_UNDEFINED,
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                         1, targetLayer, 1);

        for (uint32_t i = 1; i < mipLevels; i++) {
            // transition current mip level i to TRANSFER_DST_OPTIMAL from UNDEFINED
            barrier.subresourceRange.baseMipLevel = i;
            barrier.subresourceRange.baseArrayLayer = targetLayer;
            barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;

            {
            VkDependencyInfo depInfo{};
            depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            depInfo.imageMemoryBarrierCount = 1;
            depInfo.pImageMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commandBuffer, &depInfo);
            }

            // now transition previous level (i-1) to TRANSFER_SRC_OPTIMAL
            barrier.subresourceRange.baseMipLevel = i - 1;
            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            barrier.subresourceRange.baseArrayLayer = targetLayer;
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;

            {
            VkDependencyInfo depInfo{};
            depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            depInfo.imageMemoryBarrierCount = 1;
            depInfo.pImageMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commandBuffer, &depInfo);
            }

            VkImageBlit blit{};
            blit.srcOffsets[0] = {0, 0, 0};
            blit.srcOffsets[1] = {mipWidth, mipHeight, 1};
            blit.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.srcSubresource.mipLevel = i - 1;
            blit.srcSubresource.baseArrayLayer = targetLayer;
            blit.srcSubresource.layerCount = 1;

            blit.dstOffsets[0] = {0, 0, 0};
            blit.dstOffsets[1] = { std::max(1, mipWidth / 2), std::max(1, mipHeight / 2), 1 };
            blit.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            blit.dstSubresource.mipLevel = i;
            blit.dstSubresource.baseArrayLayer = targetLayer;
            blit.dstSubresource.layerCount = 1;

            vkCmdBlitImage(commandBuffer,
                        image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        1, &blit,
                        VK_FILTER_LINEAR);

            barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barrier.subresourceRange.baseMipLevel = i - 1;
            barrier.subresourceRange.baseArrayLayer = targetLayer;
            barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

            {
            VkDependencyInfo depInfo{};
            depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            depInfo.imageMemoryBarrierCount = 1;
            depInfo.pImageMemoryBarriers = &barrier;
            vkCmdPipelineBarrier2(commandBuffer, &depInfo);
            }

            if (mipWidth > 1) mipWidth /= 2;
            if (mipHeight > 1) mipHeight /= 2;
        }

        // Transition last mip level for this layer to SHADER_READ_ONLY_OPTIMAL
        barrier.subresourceRange.baseMipLevel = mipLevels - 1;
        barrier.subresourceRange.baseArrayLayer = targetLayer;
        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);

        // This function records its mip barriers raw (not through
        // recordTransitionImageLayoutLayer), so register the layer's final
        // READ state as a pending update. Without it the tracker kept the
        // helper's base-level TRANSFER_DST entry, and the next transition of
        // this layer (e.g. the following mixer generation) would claim a
        // stale oldLayout (perf report 23 H4 closure; also covers C3's
        // batched load path, which uses this helper).
        {
            std::lock_guard<std::mutex> plk(pendingLayoutMutex);
            PendingLayoutUpdate up;
            up.image = image;
            up.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            up.baseArrayLayer = targetLayer;
            up.layerCount = 1;
            up.isBarrier = true;
            commandBufferPendingLayouts[commandBuffer].push_back(up);
        }
    }
}
// Process any pending command buffers (free command buffers and fences when fence signaled)
void VulkanApp::processPendingCommandBuffers() {
    // Deferred-destruction callbacks are collected under m_submissionMutex but
    // INVOKED OUTSIDE it. Callbacks may still perform a blocking queue wait to
    // fully retire a fence on drivers that lag (RADV). Running a blocking queue
    // wait while holding m_submissionMutex would invert the established lock
    // ordering (submitMutex -> m_submissionMutex): a worker thread that holds a
    // queue's submit mutex and is blocked waiting for m_submissionMutex would
    // deadlock against the main thread parked in vkQueueWaitIdle. See below for
    // how the collected closures are flushed after each guarded section.
    // Reusable per-call scratch buffers. processPendingCommandBuffers may run
    // on worker threads (throttleIfTooManyPending -> waitForAllPendingCommandBuffers
    // is reached from async submits), so these are thread_local; clear() retains
    // capacity across calls. No deferred-destroy callback re-enters this
    // function, so reuse is safe.
    static thread_local std::vector<std::function<void()>> deferredToRun;
    static thread_local std::vector<std::pair<VkCommandBuffer, VkFence>> toFree;
    deferredToRun.clear();
    toFree.clear();
    {
        std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
        for (auto it = m_deferredDestroys.begin(); it != m_deferredDestroys.end(); ) {
            VkFence f = it->first;
            auto fn = it->second; // copy the function so we can call it safely
            bool canRun = false;
            if (f == VK_NULL_HANDLE) {
                // Run when no pending async command buffers are outstanding
                // AND when all per-frame inFlight fences are signaled. This
                // prevents destroying resources that may still be referenced
                // by submitted render command buffers (which use inFlightFences).
                // No re-lock needed: m_submissionMutex is already held by the outer scope.
                // The vkGetFenceStatus check is non-blocking and reliable.
                // The timeline semaphore can return stale values on some drivers,
                // so we rely on fence state rather than timeline value.
                bool allPendingSignaled = true;
                for (const auto& pcb : m_pendingCommandBuffers) {
                    VkResult fs = getFenceStatus(device, pcb.second);
                    if (fs == VK_NOT_READY) { allPendingSignaled = false; break; }
                }
                if (allPendingSignaled) {
                    bool fenceCheck = true;
                    for (uint32_t fi = 0; fi < inFlightFences.size(); fi++) {
                        if (inFlightFences[fi] == VK_NULL_HANDLE) continue;
                        VkResult fs = getFenceStatus(device, inFlightFences[fi]);
                        if (fs == VK_NOT_READY) { fenceCheck = false; break; }
                    }
                    if (fenceCheck) canRun = true;
                }
            } else {
                // If the resource manager no longer tracks this fence the
                // fence has been destroyed out-of-band; treat the callback as
                // eligible to run to avoid calling into an invalid handle.
                if (!resources.find((uintptr_t)f).has_value()) {
                    canRun = true;
                } else {
                    VkResult st = getFenceStatus(device, f);
                    if (st == VK_SUCCESS) canRun = true;
                }
            }
            if (canRun) {
                deferredToRun.push_back(std::move(fn));
                it = m_deferredDestroys.erase(it);
            } else ++it;
        }
    }
    // Flush collected callback closures WITHOUT holding m_submissionMutex so any
    // blocking queue wait inside them cannot deadlock against a submit path.
    for (auto& fn : deferredToRun) fn();
    deferredToRun.clear();

    // Now process pending command buffers and free their command buffers when fences signal.
    // We first collect signaled entries while holding the m_submissionMutex, then
    // perform frees/destroys without holding that mutex to avoid lock reentrancy.
    // To avoid long CPU spikes while still preventing unbounded resource buildup,
    // process up to `MAX_PENDING_FREE_PER_FRAME` signaled entries per-frame. If a
    // very large number of signaled entries appears at once, fall back to processing
    // them all to avoid allowing growth to spiral out of control.
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        for (auto it = m_pendingCommandBuffers.begin(); it != m_pendingCommandBuffers.end(); ) {
            VkCommandBuffer cmd = it->first;
            VkFence fence = it->second;
            // Guard vkGetFenceStatus by ensuring the fence is still tracked
            // by the resource manager. If not tracked, assume it was
            // destroyed and treat it as signaled so we can clean up.
            bool signaledOrGone = false;
            if (!resources.find((uintptr_t)fence).has_value()) {
                signaledOrGone = true;
                } else {
                VkResult st = getFenceStatus(device, fence);
                if (st == VK_SUCCESS) signaledOrGone = true;
            }
            if (signaledOrGone) {
                toFree.emplace_back(cmd, fence);
                // Resolve the queue-timeline segment end before the fence is
                // destroyed below, so the slotted view can show exact busy time.
                // Queue-activity accounting: this submission finished, so drop the
                // in-flight counter and bump the cumulative-completed counter.
                auto qit = m_cmdQueueMap.find(cmd);
                if (qit != m_cmdQueueMap.end()) {
                    VkQueue q = qit->second;
                    auto qp = m_queuePending.find(q);
                    if (qp != m_queuePending.end() && qp->second > 0) qp->second--;
                    m_queueCompleted[q]++;
                    markQueueSegmentDone(fence, nowNs());
                    m_cmdQueueMap.erase(qit);
                }
                m_pendingCommandBuffersSet.erase(cmd);
                it = m_pendingCommandBuffers.erase(it);
            } else {
                ++it;
            }
        }
    }

    for (size_t i = 0; i < toFree.size(); ++i) {
        VkCommandBuffer cmd = toFree[i].first;
        VkFence fence = toFree[i].second;
        // Apply any pending layout updates recorded for this command buffer
        // before freeing it so the authoritative tracked layout matches what
        // the GPU has actually executed.
        applyPendingLayoutUpdatesForCommandBuffer(cmd);

        // Free the command buffer using the correct originating pool (may destroy the pool)
        freeCommandBuffer(cmd);
        // Destroy and unregister the fence.  Hold m_submissionMutex to:
        //  1) run and remove any deferred callbacks registered for this fence,
        //     so that no future processPendingCommandBuffers call will call
        //     vkGetFenceStatus on a fence we are about to destroy, and
        //  2) make the removeFence+vkDestroyFence pair atomic with respect
        //     to the deferred-destroy loop which also calls vkGetFenceStatus.
        {
            std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
            for (auto dit = m_deferredDestroys.begin(); dit != m_deferredDestroys.end(); ) {
                if (dit->first == fence) {
                    deferredToRun.push_back(std::move(dit->second));
                    dit = m_deferredDestroys.erase(dit);
                } else {
                    ++dit;
                }
            }
            resources.removeFence(fence);
            destroyFence(device, fence);
        }
    }
    // Flush any per-fence deferred-destruction closures collected above,
    // OUTSIDE m_submissionMutex, so their vkQueueWaitIdle(queue) calls
    // cannot deadlock against a submit path (submitMutex -> m_submissionMutex).
    for (auto& fn : deferredToRun) fn();
}

void VulkanApp::applyPendingLayoutUpdatesForCommandBuffer(VkCommandBuffer cmd) {
    if (cmd == VK_NULL_HANDLE) return;
    // Move pending updates out under the pending lock
    std::vector<PendingLayoutUpdate> updates;
    {
        std::lock_guard<std::mutex> plk(pendingLayoutMutex);
        auto it = commandBufferPendingLayouts.find(cmd);
        if (it == commandBufferPendingLayouts.end()) return;
        updates = std::move(it->second);
        commandBufferPendingLayouts.erase(it);
    }

    if (updates.empty()) return;

    // Apply updates into the authoritative map
    {
        std::lock_guard<std::mutex> lk(imageLayoutMutex);
        for (const auto &u : updates) {
            for (uint32_t l = 0; l < u.layerCount; ++l) {
                uint64_t key = ((uint64_t)(uintptr_t)u.image << 32) | (uint64_t)(u.baseArrayLayer + l);
                imageLayerLayouts[key] = u.newLayout;
            }
        }
    }
}

void VulkanApp::preApplyPendingLayoutsBeforeSubmit(VkCommandBuffer commandBuffer) {
    // Obtain the submit id (if any) for diagnostics *before* taking
    // pendingLayoutMutex so we maintain a consistent lock ordering
    // with callers that hold getQueueSubmitMutex(graphicsQueue).
    // Build a map of latest-seen pending updates for affected subresources.
    // "Latest" means the last recorded update for each key, which reflects
    // the final layout the GPU image will be in after the command buffer
    // finishes executing. Only this command buffer's own pending entries
    // are considered (other command buffers' entries are only safe to apply
    // when those buffers complete, via processPendingCommandBuffers).
    // Thread-local scratch: preApply runs from worker-thread async submits
    // concurrently with the main-thread drawFrame path, so a shared member
    // would race; clear() retains capacity across calls.
    static thread_local std::unordered_map<uint64_t, VkImageLayout> latest;
    latest.clear();

    {
        std::lock_guard<std::mutex> plk(pendingLayoutMutex);
        auto pit = commandBufferPendingLayouts.find(commandBuffer);
        if (pit != commandBufferPendingLayouts.end()) {
            for (const auto &u : pit->second) {
                for (uint32_t l = 0; l < u.layerCount; ++l) {
                    uint64_t key = ((uint64_t)(uintptr_t)u.image << 32) | (uint64_t)(u.baseArrayLayer + l);
                    // Always overwrite — iterate in order so the last entry wins.
                    latest[key] = u.newLayout;
                }
            }
        }

        // NOTE: intentionally do NOT fill gaps from other command buffers.
        // Promoting pending updates recorded in other command buffers into
        // the authoritative map here is optimistic: those other command
        // buffers may not have executed before this submit, so applying
        // their updates can make the tracked state diverge from the GPU
        // state and lead to validation errors. Only apply this command
        // buffer's own pending updates; other pending updates will be
        // applied when their command buffers complete.
    }

    if (latest.empty()) return;


    // Apply the collected latest updates into the authoritative map.
    std::lock_guard<std::mutex> lk(imageLayoutMutex);
    for (const auto &p : latest) {
        imageLayerLayouts[p.first] = p.second;
    }
}

void VulkanApp::waitForAllPendingCommandBuffers() {
    // thread_local: this may run on worker threads (throttleIfTooManyPending).
    static thread_local std::vector<VkFence> fences;
    fences.clear();
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        fences.reserve(m_pendingCommandBuffers.size());
        for (auto &p : m_pendingCommandBuffers) fences.push_back(p.second);
    }
    if (!fences.empty()) {
        // Wait until all snapshot fences signal. waitTrackedFence re-checks
        // tracking on every poll: another thread's pump may signal, untrack and
        // destroy a fence while we are waiting, which must count as complete.
        for (VkFence f : fences) waitTrackedFence(f);
        // Clear out any completed entries
        processPendingCommandBuffers();
    }
}

// Throttle helper: if too many pending command buffers are queued, wait
// for them to complete before allowing more submissions. This avoids
// unbounded growth of pending resources which can trigger driver GPU hangs
// on some implementations when memory/queue pressure is high.
void VulkanApp::throttleIfTooManyPending() {
    const size_t MAX_PENDING = 128;
    size_t pending = 0;
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        pending = m_pendingCommandBuffers.size();
    }
    if (pending <= MAX_PENDING) return;
    // Wait for all currently pending command buffers to complete.
    waitForAllPendingCommandBuffers();
}

// Ground-truth completion query (see header): never sticks, unlike the
// tracking-list membership test when the pump is not running.
bool VulkanApp::isFenceDone(VkFence fence) {
    // Freed by the pump only after signaling: untracked means complete.
    // trackedFenceStatus performs the tracking check and the query atomically
    // with respect to the pump's removeFence + destroy pair.
    return trackedFenceStatus(fence) == VK_SUCCESS;
}


// Submit a pre-recorded command buffer asynchronously to a specific queue and return a fence that will be signaled on completion.
VkFence VulkanApp::submitCommandBufferAsyncToQueue(VkCommandBuffer commandBuffer, VkQueue targetQueue, VkSemaphore* outSemaphore, const std::vector<VkSemaphore>& waitSemaphores, bool registerSignal, const std::vector<VkSemaphore>& extraSignalSemaphores, const std::vector<uint64_t>& waitSemaphoreValues, uint64_t signalValue, const std::vector<uint64_t>& extraSignalValues, bool persistentSignal) {
    // Throttle excessive outstanding submissions which can cause driver hangs
    // on some implementations when resources are exhausted.
    throttleIfTooManyPending();
    if (vkEndCommandBuffer(commandBuffer) != VK_SUCCESS) {
        std::cerr << "[VulkanApp] submitCommandBufferAsyncToQueue: vkEndCommandBuffer failed" << std::endl;
        throw std::runtime_error("failed to end command buffer before async submit");
    }

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = 0;
    VkFence fence = VK_NULL_HANDLE;
    if (vkCreateFence(device, &fenceInfo, nullptr, &fence) != VK_SUCCESS)
        throw std::runtime_error("failed to create fence for async submit");
    resources.addFence(fence, "VulkanApp::submitCommandBufferAsyncToQueue: fence");

    VkSemaphore semaphore = VK_NULL_HANDLE;
    bool createdSemaphore = false;
    if (outSemaphore) {
        // If the caller already owns a semaphore (e.g. a persistent frame-graph
        // timeline semaphore reused across frames), signal that one instead of
        // allocating a fresh binary semaphore.
        if (*outSemaphore != VK_NULL_HANDLE) {
            semaphore = *outSemaphore;
        } else {
            VkSemaphoreCreateInfo semInfo{};
            semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
            if (vkCreateSemaphore(device, &semInfo, nullptr, &semaphore) != VK_SUCCESS) {
                resources.removeFence(fence);
                destroyFence(device, fence);
                throw std::runtime_error("failed to create semaphore");
            }
            createdSemaphore = true;
            resources.addSemaphore(semaphore, "VulkanApp::submitCommandBufferAsyncToQueue: semaphore");
        }
    }

    VkCommandBufferSubmitInfo cmdBufInfo{};
    cmdBufInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmdBufInfo.commandBuffer = commandBuffer;

    // Determine stage mask based on the target queue family.
    // Graphics and vegetation (compute) queues support graphics + compute stages;
    // transfer queues only support COPY and related stages. Include the transfer
    // stages on graphics/compute queues too: async passes may end with blits or
    // copies (the video upload ends with its mip chain), and a semaphore signal
    // must not fire before those writes are complete for a consumer that samples
    // the result (video upload timeline -> frame).
    VkPipelineStageFlags2 signalStageMask =
        (targetQueue == transferQueue)
            ? VkPipelineStageFlags2(VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT | VK_PIPELINE_STAGE_2_RESOLVE_BIT)
            : VkPipelineStageFlags2(VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT |
                                    VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT |
                                    VK_PIPELINE_STAGE_2_RESOLVE_BIT);

    std::vector<VkSemaphoreSubmitInfo> signalSemaphoreInfos;
    signalSemaphoreInfos.reserve((semaphore != VK_NULL_HANDLE ? 1u : 0u) + extraSignalSemaphores.size());
    if (semaphore != VK_NULL_HANDLE) {
        VkSemaphoreSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        info.semaphore = semaphore;
        info.value = signalValue;
        info.stageMask = signalStageMask;
        info.deviceIndex = 0;
        signalSemaphoreInfos.push_back(info);
    }
    for (size_t ei = 0; ei < extraSignalSemaphores.size(); ++ei) {
        VkSemaphore es = extraSignalSemaphores[ei];
        if (es == VK_NULL_HANDLE) continue;
        VkSemaphoreSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        info.semaphore = es;
        info.value = (ei < extraSignalValues.size()) ? extraSignalValues[ei] : 0;
        info.stageMask = signalStageMask;
        info.deviceIndex = 0;
        signalSemaphoreInfos.push_back(info);
        // Track for shutdown cleanup (matches how the primary signal semaphore is tracked).
        resources.addSemaphore(es, "VulkanApp::submitCommandBufferAsyncToQueue: extraSignalSemaphore");
    }

    // Determine stage mask for wait semaphores.
    // For graphics/compute queues, include COMPUTE_SHADER so compute dispatches
    // properly wait on timeline semaphores from preceding compute work.
    // Transfer queues only need COPY/BLIT/RESOLVE.
    VkPipelineStageFlags2 waitStageMask;
    if (targetQueue == transferQueue) {
        waitStageMask = VK_PIPELINE_STAGE_2_COPY_BIT | VK_PIPELINE_STAGE_2_BLIT_BIT | VK_PIPELINE_STAGE_2_RESOLVE_BIT;
    } else {
        waitStageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    }

    std::vector<VkSemaphoreSubmitInfo> waitSemaphoreInfos;
    waitSemaphoreInfos.reserve(waitSemaphores.size());
    for (size_t wi = 0; wi < waitSemaphores.size(); ++wi) {
        VkSemaphore ws = waitSemaphores[wi];
        if (ws == VK_NULL_HANDLE) continue;
        VkSemaphoreSubmitInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        info.semaphore = ws;
        info.value = (wi < waitSemaphoreValues.size()) ? waitSemaphoreValues[wi] : 0;
        info.stageMask = waitStageMask;
        info.deviceIndex = 0;
        waitSemaphoreInfos.push_back(info);
    }

    VkSubmitInfo2 submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submitInfo.commandBufferInfoCount = 1;
    submitInfo.pCommandBufferInfos = &cmdBufInfo;
        submitInfo.waitSemaphoreInfoCount = static_cast<uint32_t>(waitSemaphoreInfos.size());
        submitInfo.pWaitSemaphoreInfos = waitSemaphoreInfos.empty() ? nullptr : waitSemaphoreInfos.data();
        submitInfo.signalSemaphoreInfoCount = static_cast<uint32_t>(signalSemaphoreInfos.size());
        submitInfo.pSignalSemaphoreInfos = signalSemaphoreInfos.empty() ? nullptr : signalSemaphoreInfos.data();

        {
        // Serialize for submit using the target queue's own submit mutex. Each
        // Queue owns its mutex, so distinct (non-aliased) queues never contend.
        // Aliased queues share the same Queue object, hence the same mutex — so
        // two code paths targeting one physical queue still serialize correctly
        // (no double-mutex race). This replaces the old per-queue mutex-selection
        // chain (graphics/transfer/vegetation/sdf/bbox/geometry/solid/water).
        std::mutex& submitMtx = getQueueSubmitMutex(targetQueue);
        std::lock_guard<std::mutex> lock(submitMtx);

        // Double-use validation: check if this command buffer is already pending
        // (O(1) membership test against the pending-set mirror; the linear
        // scan over m_pendingCommandBuffers was a per-submission hot spot).
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            if (m_pendingCommandBuffersSet.count(commandBuffer) != 0) {
                std::cerr << "[VulkanApp][ERROR] Attempted to submit command buffer " << (void*)commandBuffer << " which is already pending! Aborting submission to prevent device loss." << std::endl;
                {
                    auto sit = m_cmdSubmitMap.find(commandBuffer);
                    if (sit != m_cmdSubmitMap.end())
                        std::cerr << "[VulkanApp] previous submit id=" << sit->second << std::endl;
                    auto it = m_cmdBacktraces.find(commandBuffer);
                    if (it != m_cmdBacktraces.end())
                        std::cerr << "[VulkanApp] allocation backtrace:\n" << it->second;
                }
                if (semaphore != VK_NULL_HANDLE) {
                    resources.removeSemaphore(semaphore);
                    vkDestroySemaphore(device, semaphore, nullptr);
                }
                resources.removeFence(fence);
                destroyFence(device, fence);
                throw std::runtime_error("Double-use of command buffer detected");
            }
        }

        // Assign a submit id for this submission to aid post-mortem correlation
        uint64_t submitId = m_submitCounter.fetch_add(1);
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            m_cmdSubmitMap[commandBuffer] = submitId;
        }
        // Track the command buffer in m_pendingCommandBuffers BEFORE calling
        // vkQueueSubmit2 (same reasoning as submitCommandBufferAsync — prevents
        // a concurrent processPendingCommandBuffers from seeing an empty list
        // and freeing GPU memory still referenced by this submission).
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            if (m_commandBufferPoolMap.find(commandBuffer) == m_commandBufferPoolMap.end()) {
                m_commandBufferPoolMap[commandBuffer] = transientCommandPool;
            }
            m_pendingCommandBuffers.emplace_back(commandBuffer, fence);
            m_pendingCommandBuffersSet.insert(commandBuffer);
            // Queue-activity accounting: record which queue owns this submission and
            // bump the in-flight + cumulative-submitted counters. Keyed by handle, so
            // aliased queues naturally share one counter (the real hardware queue).
            m_cmdQueueMap[commandBuffer] = targetQueue;
            // Queue-activity accounting + queue-timeline segment now live on the
            // VulkanApp itself, keyed by VkQueue handle (aliased queues share one
            // counter because they share a handle).
            m_queueSubmitted[targetQueue]++;
            m_totalSubmitted++;
            m_queuePending[targetQueue]++;
            // Record a queue-timeline segment for the queue-usage slotted view.
            recordQueueSegment(targetQueue, fence);
        }

        // Promote pending layout updates for this submission
        preApplyPendingLayoutsBeforeSubmit(commandBuffer);

        SubmissionTracker::record("async-q");
        // The per-queue submit mutex is already held by the enclosing block
        // (opened before the pending-entry bookkeeping), so no second lock here.
        VkResult submitRes = submitWithFence(targetQueue, 1, &submitInfo, fence);
        if (submitRes == VK_SUCCESS) {
            // Also under the same queue lock; signalRingSlotFence must not lock.
            signalRingSlotFence(commandBuffer, targetQueue);
        }
        if (submitRes != VK_SUCCESS) {
            if (semaphore != VK_NULL_HANDLE) {
                if (submitRes == VK_ERROR_DEVICE_LOST) {
                    std::cerr << "[VulkanApp] submitCommandBufferAsyncToQueue: vkQueueSubmit2 returned VK_ERROR_DEVICE_LOST\n";
                } else if (createdSemaphore) {
                    resources.removeSemaphore(semaphore);
                    vkDestroySemaphore(device, semaphore, nullptr);
                }
            }
            if (submitRes == VK_ERROR_DEVICE_LOST) {
                deviceLost.store(true);
                // Print allocation backtrace (if available) to aid debugging
                {
                    std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
                    auto it = m_cmdBacktraces.find(commandBuffer);
                    if (it != m_cmdBacktraces.end()) {
                        std::cerr << "[VulkanApp] submitToQueue id=" << submitId << " allocation backtrace:\n" << it->second;
                    }
                }
                // Leave fence registered for centralized cleanup and return the fence so caller can still defer destroys.
                return fence;
            } else {
                // Non-device-lost failure: remove the pending entry before cleanup
                {
                    std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
                    for (auto it = m_pendingCommandBuffers.begin(); it != m_pendingCommandBuffers.end(); ++it) {
                        if (it->first == commandBuffer) { m_pendingCommandBuffers.erase(it); break; }
                    }
                    m_pendingCommandBuffersSet.erase(commandBuffer);
                }
                resources.removeFence(fence);
                destroyFence(device, fence);
                throw std::runtime_error("failed to submit async command buffer to target queue");
            }
        }
    }

    if (semaphore != VK_NULL_HANDLE && outSemaphore) {
        *outSemaphore = semaphore;
        // register the semaphore so drawFrame will wait on it and later clean it up.
        // For passes the main command buffer does not directly consume, callers
        // pass registerSignal=false to avoid needlessly serializing the main CB.
        if (registerSignal) {
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            VkPipelineStageFlags2 waitStage = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT
                | VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT
                | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT
                | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT
                | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT
                | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            if (persistentSignal) {
                // Frame-graph timeline semaphore: the composite waits on it with the
                // frame value. It is NOT destroyed after the frame (persistent,
                // monotonic value reused across frames). Stored separately from
                // m_extraWaitSemaphores which still owns one-shot binary signals.
                m_compositeTimelineWaits.emplace_back(semaphore, signalValue);
            } else {
                m_extraWaitSemaphores.emplace_back(semaphore, waitStage);
            }
        }
    }

    return fence;
}

VkSemaphore VulkanApp::createTimelineSemaphore(uint64_t initialValue) {
    VkSemaphoreTypeCreateInfo typeInfo{};
    typeInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    typeInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    typeInfo.initialValue = initialValue;

    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semInfo.pNext = &typeInfo;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    if (vkCreateSemaphore(device, &semInfo, nullptr, &semaphore) != VK_SUCCESS) {
        throw std::runtime_error("failed to create timeline semaphore");
    }
    resources.addSemaphore(semaphore, "VulkanApp::createTimelineSemaphore");
    return semaphore;
}

void VulkanApp::submitCommandBufferAndWait(VkCommandBuffer commandBuffer) {
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = 0;
    VkFence fence = VK_NULL_HANDLE;
    if (vkCreateFence(device, &fenceInfo, nullptr, &fence) != VK_SUCCESS) {
        throw std::runtime_error("failed to create fence for submitCommandBufferAndWait");
    }

    VkCommandBufferSubmitInfo cmdBufInfo{};
    cmdBufInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmdBufInfo.commandBuffer = commandBuffer;

    VkSubmitInfo2 submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submitInfo.commandBufferInfoCount = 1;
    submitInfo.pCommandBufferInfos = &cmdBufInfo;

    {
        // Serialize pre-apply and submission to maintain consistent ordering
        std::lock_guard<std::mutex> lock(getQueueSubmitMutex(graphicsQueue));

        // Promote pending layout updates for this submission so validation
        // sees populated layouts for affected subresources.
        preApplyPendingLayoutsBeforeSubmit(commandBuffer);

        SubmissionTracker::record("sync-2");
        // The enclosing block already holds this queue's submit mutex; locking
        // it again here self-deadlocks (std::mutex is not recursive).
        VkResult submitRes = submitWithFence(graphicsQueue, 1, &submitInfo, fence);
        if (submitRes == VK_SUCCESS) {
            // Also under the same queue lock; signalRingSlotFence must not lock.
            signalRingSlotFence(commandBuffer, graphicsQueue);
        }
        if (submitRes != VK_SUCCESS) {
            if (submitRes == VK_ERROR_DEVICE_LOST) {
                deviceLost.store(true);
                std::cerr << "[VulkanApp] submitCommandBufferAndWait: vkQueueSubmit2 returned VK_ERROR_DEVICE_LOST\n";
                // Print allocation backtrace (if available) to help correlate
                // the failing submit with the recording site.
                {
                    std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
                    auto it = m_cmdBacktraces.find(commandBuffer);
                    if (it != m_cmdBacktraces.end()) {
                        std::cerr << "[VulkanApp] submitCommandBufferAndWait allocation backtrace:\n" << it->second;
                    }
                }
                // Register fence with resource tracker and defer freeing the
                // command buffer so we don't call vkFreeCommandBuffers while
                // the driver still considers it in use.
                resources.addFence(fence, "VulkanApp::submitCommandBufferAndWait: fence");
                {
                    std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
                    if (m_commandBufferPoolMap.find(commandBuffer) == m_commandBufferPoolMap.end()) {
                        m_commandBufferPoolMap[commandBuffer] = commandPool;
                    }
                m_pendingCommandBuffers.emplace_back(commandBuffer, fence);
                m_pendingCommandBuffersSet.insert(commandBuffer);
                // Queue-activity accounting: record which queue owns this submission and
                // bump the in-flight + cumulative-submitted counters. Keyed by handle, so
                // aliased queues naturally share one counter (the real hardware queue).
                m_cmdQueueMap[commandBuffer] = graphicsQueue;
                m_queueSubmitted[graphicsQueue]++;
                m_totalSubmitted++;
                m_queuePending[graphicsQueue]++;
        }
                return;
            }
            destroyFence(device, fence);
            throw std::runtime_error("failed to submit command buffer in submitCommandBufferAndWait");
        }
    }

    // Wait for the fence to signal completion (avoids calling vkQueueWaitIdle)
    waitFence(device, fence);
    // The command buffer has completed execution; apply any pending layout
    // updates that were recorded into it.
    applyPendingLayoutUpdatesForCommandBuffer(commandBuffer);
    destroyFence(device, fence);
}

// File-scope helpers shared by every image-layout transition path in this
// translation unit (defined below, next to the recording paths): the
// format -> aspect mapping and the (effectiveOld, newLayout) ->
// (srcAccess, dstAccess, srcStage, dstStage) table. Forward-declared here so
// the synchronous transition functions can call the same single copy.
static VkImageAspectFlags aspectFromFormat(VkFormat fmt);
static bool fillTransitionStagesAccess(VkImageMemoryBarrier2& barrier, VkImageLayout effectiveOld, VkImageLayout newLayout,
                                       VkPipelineStageFlags2& sourceStage, VkPipelineStageFlags2& destinationStage);

void VulkanApp::transitionImageLayout(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t arrayLayers) {
    if (image == VK_NULL_HANDLE) {
        throw std::runtime_error("transitionImageLayout called with VK_NULL_HANDLE image!");
    }

    runSingleTimeCommands([&](VkCommandBuffer commandBuffer){
        // For whole-image synchronous transitions use baseArrayLayer=0 and
        // cover all array layers. Prefer the app-tracked layout if present.
        VkImageLayout effectiveOld = oldLayout;
        {
            std::lock_guard<std::mutex> lk(imageLayoutMutex);
            uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)0;
            auto it = imageLayerLayouts.find(key);
            if (it != imageLayerLayouts.end()) {
                VkImageLayout tracked = it->second;
                if (tracked != oldLayout) {
                    effectiveOld = tracked;
                }
            } else {
                imageLayerLayouts[key] = oldLayout;
            }
        }

        if (effectiveOld > 7) {
            std::cerr << "[VulkanApp] WARNING: invalid effectiveOld " << effectiveOld
                      << " for image " << (void*)image << ", clamping to UNDEFINED" << std::endl;
            effectiveOld = VK_IMAGE_LAYOUT_UNDEFINED;
        }

        // If the tracked layout already matches the requested final layout,
        // no barrier is required.
        if (effectiveOld == newLayout) {
            return;
        }

        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.oldLayout = effectiveOld;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = aspectFromFormat(format);
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = mipLevels;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = arrayLayers;

        VkPipelineStageFlags2 sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags2 destinationStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;

        // Use the authoritative old layout (effectiveOld) when selecting
        // access masks and pipeline stages so they match barrier.oldLayout.
        // Shared mapping table: identical semantics to the recording paths.
        if (!fillTransitionStagesAccess(barrier, effectiveOld, newLayout, sourceStage, destinationStage)) {
            throw std::invalid_argument("unsupported layout transition!");
        }

        barrier.srcStageMask = sourceStage;
        barrier.dstStageMask = destinationStage;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
        // Update authoritative tracked layout for the affected layers
        {
            std::lock_guard<std::mutex> lk(imageLayoutMutex);
            for (uint32_t l = 0; l < arrayLayers; ++l) {
                uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)l;
                imageLayerLayouts[key] = newLayout;
            }
        }
    });
}

#ifndef NDEBUG
namespace {

// Debug-only command-buffer allocation backtrace (report T11).
//
// The trail exists so a failing vkQueueSubmit2() can be correlated with the
// code path that recorded the command buffer. Capturing it with
// backtrace()/backtrace_symbols() on every async command buffer cost 44.02%
// of the Test-frame CPU in the iteration-4 callgrind profile
// (backtrace_symbols inclusive, _dl_addr self 38.66%), so capture is now
// opt-in per process via VULKAN_ALLOC_TRACE=1. When enabled it is bounded to
// the first kAllocTraceCaptureLimit command buffers so a long session cannot
// grow m_cmdBacktraces without limit.
constexpr uint32_t kAllocTraceCaptureLimit = 256;

bool allocTraceEnabled() {
    // Read once. The state is logged so a captured log always distinguishes
    // "no backtrace because tracing was off" from "no backtrace because the
    // failing buffer was never traced".
    static const bool enabled = [] {
        const char* v = std::getenv("VULKAN_ALLOC_TRACE");
        const bool on = v != nullptr && v[0] == '1';
        std::cout << "[VulkanApp] command-buffer allocation backtrace ";
        if (on) {
            std::cout << "ENABLED (bounded to the first " << kAllocTraceCaptureLimit << " command buffers)";
        } else {
            std::cout << "disabled (set VULKAN_ALLOC_TRACE=1 to capture)";
        }
        std::cout << std::endl;
        return on;
    }();
    return enabled;
}

uint32_t nextAllocTraceIndex() {
    static std::atomic<uint32_t> index{0};
    return index.fetch_add(1, std::memory_order_relaxed);
}

} // namespace
#endif // !NDEBUG

    VkCommandBuffer VulkanApp::allocatePrimaryCommandBuffer() {
        // Grab next pre-allocated command buffer from the ring and reset it.
        // This avoids per-call vkAllocateCommandBuffers/vkFreeCommandBuffers
        // under async submissions (back-face pass, vegetation, widgets, …).
        uint32_t idx = asyncCmdPoolNext.fetch_add(1) % ASYNC_CMD_POOL_RING_SIZE;
        VkCommandPool pool = asyncCmdPoolRing[idx];
        VkCommandBuffer cmd = asyncCmdBufferRing[idx];

        // Wait for the previous submission using this ring slot to complete
        // before resetting the command buffer. Without this wait the GPU may
        // still be consuming the old recording, causing memory corruption and
        // GPU hangs.
        VkFence slotFence = asyncCmdFenceRing[idx];
        if (slotFence != VK_NULL_HANDLE) {
            // Finite wait instead of UINT64_MAX: if the previous submission on this
            // ring slot never signals (e.g. a submission on a distinct physical
            // queue that the driver/GPU cannot complete), an infinite wait would
            // hang the whole app with no diagnostics. Surface the stuck slot
            // instead so a cross-queue stall is pinpointed rather than silent.
            VkResult waitRes = waitFence(device, slotFence, 10'000'000'000ULL); // 10s watchdog
            if (waitRes == VK_TIMEOUT) {
                std::cerr << "[VulkanApp][WATCHDOG] async ring slot " << (unsigned)idx
                          << " (fence " << (void*)slotFence << ") did not signal within 10s. "
                          << "geometryTransferQueue routing is "
                          << (geometryTransferQueue() != VK_NULL_HANDLE ? "ACTIVE" : "inactive")
                          << " — possible cross-queue stall. Aborting to avoid infinite hang.\n";
                abort();
            }
            if (waitRes != VK_SUCCESS) {
                throw std::runtime_error("vkWaitForFences failed on async ring slot");
            }
            // The fence is now signaled (we waited) and therefore no longer
            // pending, so it is legal to reset and reuse it.  This avoids the old
            // recreate + defer-destroy path, which forced a full vkQueueWaitIdle(q)
            // per rotation inside processPendingCommandBuffers() and serialized the
            // queue.  Fence reset does not require a queue idle.
            resetFence(device, slotFence);

            // The fence wait above proves the previous submission using this
            // ring slot has COMPLETED on the GPU, so any pending-entry for this
            // command buffer is obsolete. Remove it eagerly: the pending set is
            // drained by processPendingCommandBuffers() on the main thread per
            // frame, but during setup/loading there are no frames yet — without
            // this removal the ring slot's command buffer gets re-submitted while
            // its stale entry is still in the set, tripping the double-use guard.
            {
                std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
                for (auto it = m_pendingCommandBuffers.begin(); it != m_pendingCommandBuffers.end(); ++it) {
                    if (it->first == cmd) { m_pendingCommandBuffers.erase(it); break; }
                }
                m_pendingCommandBuffersSet.erase(cmd);
            }
        }

        VkResult resetRes = vkResetCommandBuffer(cmd, 0);
        if (resetRes != VK_SUCCESS) {
            throw std::runtime_error("failed to reset async command buffer");
        }

        {
            std::lock_guard<std::mutex> lk(m_cmdToRingSlotMtx);
            m_cmdToRingSlot[cmd] = idx;
        }

        // Track mapping so we can free using the correct pool later.
        {
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            m_commandBufferPoolMap[cmd] = pool;

#ifndef NDEBUG
            // Optional allocation backtrace for this command buffer so a
            // failing vkQueueSubmit2() can be correlated with the code path
            // that allocated/recorded it (see allocTraceEnabled() above).
            // Off unless VULKAN_ALLOC_TRACE=1: backtrace_symbols() calls
            // malloc and walks the ELF symbol tables, which measured 44% of
            // the Test-frame CPU when it ran on every async command buffer.
            if (allocTraceEnabled()) {
                const uint32_t traceIndex = nextAllocTraceIndex();
                if (traceIndex < kAllocTraceCaptureLimit) {
                    void* bt_buf[32];
                    int bt_n = backtrace(bt_buf, 32);
                    char** bt_syms = backtrace_symbols(bt_buf, bt_n);
                    std::string bt_str;
                    for (int i = 1; i < bt_n; ++i) {
                        if (bt_syms && bt_syms[i]) {
                            bt_str += bt_syms[i];
                            bt_str += "\n";
                        }
                    }
                    if (bt_syms) free(bt_syms);
                    m_cmdBacktraces[cmd] = bt_str;
                } else {
                    // Capture is off for the rest of the session. This ring
                    // slot may still carry the trace of its last captured
                    // allocation; drop it on reuse so a later failure cannot
                    // print a backtrace from an earlier frame (wrong
                    // attribution). Traces of captured buffers that have not
                    // been recycled yet stay available.
                    m_cmdBacktraces.erase(cmd);
                    if (traceIndex == kAllocTraceCaptureLimit) {
                        std::cout << "[VulkanApp] allocation backtrace capture limit (" << kAllocTraceCaptureLimit
                                  << ") reached; later command buffers are not traced." << std::endl;
                    }
                }
            }
#endif
        }
        return cmd;
    }

    void VulkanApp::freeCommandBuffer(VkCommandBuffer cmd) {
        if (cmd == VK_NULL_HANDLE) return;
        VkDevice dev = device;
        VkCommandPool pool = VK_NULL_HANDLE;
        // Extract mapping (if any)
        {
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            auto it = m_commandBufferPoolMap.find(cmd);
            if (it != m_commandBufferPoolMap.end()) {
                pool = it->second;
                m_commandBufferPoolMap.erase(it);
            }
        }
        if (pool == VK_NULL_HANDLE) pool = commandPool;

        // Free the command buffer from the appropriate pool.
        // The transientCommandPool is protected by transientPoolMutex
        // (used by runSingleTimeCommands / runSingleTimeCommandsAsync for
        // allocation). All other pools are protected by commandPoolMutex.
        // Ring-pool command buffers are pre-allocated and reused — skip
        // freeing them to avoid the alloc/free churn every frame.
        bool isRingPool = false;
        for (uint32_t i = 0; i < ASYNC_CMD_POOL_RING_SIZE; i++) {
            if (pool == asyncCmdPoolRing[i]) { isRingPool = true; break; }
        }
        if (!isRingPool) {
            for (uint32_t i = 0; i < SINGLE_TIME_CMD_RING_SIZE; i++) {
                if (pool == singleTimeCmdPools[i]) { isRingPool = true; break; }
            }
        }
        if (!isRingPool) {
            if (pool == transientCommandPool) {
                std::lock_guard<std::mutex> lock(transientPoolMutex);
                vkFreeCommandBuffers(dev, pool, 1, &cmd);
            } else {
                std::lock_guard<std::mutex> lock(commandPoolMutex);
                vkFreeCommandBuffers(dev, pool, 1, &cmd);
            }
        }

        // Remove any submit mapping for this command buffer (cleanup trace state)
        {
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            m_cmdSubmitMap.erase(cmd);
            m_cmdBacktraces.erase(cmd);
        }
        // Remove ring-slot mapping
        {
            std::lock_guard<std::mutex> lk(m_cmdToRingSlotMtx);
            m_cmdToRingSlot.erase(cmd);
        }

        // If this was a temporary pool (not ring, not persistent), destroy it now.
        // Ring pools are recycled; persistent pools live for the app lifetime.
        if (!isRingPool && pool != VK_NULL_HANDLE && pool != commandPool && pool != transientCommandPool) {
            resources.removeCommandPool(pool);
            vkDestroyCommandPool(dev, pool, nullptr);
        }
    }

    void VulkanApp::signalRingSlotFence(VkCommandBuffer cmd, VkQueue queue) {
        uint32_t ringSlot;
        {
            std::lock_guard<std::mutex> lk(m_cmdToRingSlotMtx);
            auto it = m_cmdToRingSlot.find(cmd);
            if (it == m_cmdToRingSlot.end()) return;
            ringSlot = it->second;
        }
        VkFence slotFence = asyncCmdFenceRing[ringSlot];
        VkSubmitInfo2 emptySubmit{};
        emptySubmit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
        // Callers (submitCommandBufferAsyncToQueue / submitCommandBufferAndWait)
        // already hold this queue's submit mutex; do not lock again.
        VkResult sr = submitWithFence(queue, 1, &emptySubmit, slotFence);
        if (sr != VK_SUCCESS && sr != VK_ERROR_DEVICE_LOST) {
            std::cerr << "[VulkanApp] WARNING: signalRingSlotFence failed for slot "
                      << ringSlot << " (VkResult=" << sr << ")\n";
        }
    }

    static VkImageAspectFlags aspectFromFormat(VkFormat fmt) {
        switch (fmt) {
            case VK_FORMAT_D16_UNORM:
            case VK_FORMAT_X8_D24_UNORM_PACK32:
            case VK_FORMAT_D32_SFLOAT:
                return VK_IMAGE_ASPECT_DEPTH_BIT;
            case VK_FORMAT_D16_UNORM_S8_UINT:
            case VK_FORMAT_D24_UNORM_S8_UINT:
            case VK_FORMAT_D32_SFLOAT_S8_UINT:
                return VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT);
            default:
                return VK_IMAGE_ASPECT_COLOR_BIT;
        }
    }

    // Shared stage/access mapping for image layout transitions. Backs both
    // recordTransitionImageLayoutLayer() and recordTransitionBatch() so a
    // batched barrier has exactly the same semantics as the equivalent single
    // barriers — only the vkCmdPipelineBarrier2 call count drops. Fills
    // barrier.srcAccessMask/dstAccessMask/srcStageMask/dstStageMask from the
    // (effectiveOld, newLayout) pair. Returns false for unhandled pairs (the
    // caller throws with its own context message).
    static bool fillTransitionStagesAccess(VkImageMemoryBarrier2& barrier, VkImageLayout effectiveOld, VkImageLayout newLayout,
                                           VkPipelineStageFlags2& sourceStage, VkPipelineStageFlags2& destinationStage) {
        sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        destinationStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;

        if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            // Cover every shader stage that may sample the image (vertex through
            // compute), matching the other *_->SHADER_READ cases. The whole-image
            // synchronous path already used the full set, so folding all callers
            // onto this table must not narrow it.
            destinationStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_GENERAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if ((effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL) && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            // Depth pre-passes (e.g. water back-face) write at EARLY_FRAGMENT_TESTS,
            // so the source must include EARLY (not just LATE). The sampled image can
            // be read in the tessellation evaluation shader too, so the destination
            // covers all graphics/compute shader stages (matching the COLOR ->
            // SHADER_READ case used elsewhere).
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && (newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            if (newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
                barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            } else {
                barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            }
            sourceStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
            barrier.srcAccessMask = 0;
            // Allow READ as well as WRITE: a target transitioned to
            // COLOR_ATTACHMENT_OPTIMAL may be LOADed by the render pass.
            barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && (newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL || newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)) {
            barrier.srcAccessMask = 0;
            if (newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
                barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            } else {
                barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            }
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            // Use COMPUTE_SHADER_BIT instead of FRAGMENT_SHADER_BIT to remain
            // compatible with transfer-only queues that support compute
            // (VUID-06461). The inter-queue semaphore already provides the
            // execution dependency for fragment shader work.
            sourceStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            // Allow READ as well as WRITE: a color target transitioned to
            // COLOR_ATTACHMENT_OPTIMAL may subsequently be LOADed (read) by the
            // render pass, not just written. Omitting READ triggers a
            // READ_AFTER_WRITE hazard in syncval.
            barrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL) {
            // Depth attachment → read-only (e.g. water pass reusing the same depth buffer)
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL) {
            // Depth read-only → attachment (restore write access)
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_GENERAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            // Compute shader wrote to image → prepare for mipmap generation blit
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        } else if (effectiveOld == VK_IMAGE_LAYOUT_GENERAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            // Compute shader wrote to image → ready for fragment shader sampling
            barrier.srcAccessMask = VK_ACCESS_2_SHADER_WRITE_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            sourceStage = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            destinationStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        } else {
            return false;
        }

        barrier.srcStageMask = sourceStage;
        barrier.dstStageMask = destinationStage;
        return true;
    }

    void VulkanApp::recordTransitionImageLayoutLayer(VkCommandBuffer commandBuffer, VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount) {
        if (commandBuffer == VK_NULL_HANDLE) throw std::runtime_error("recordTransitionImageLayoutLayer called with VK_NULL_HANDLE commandBuffer");
        if (image == VK_NULL_HANDLE) throw std::runtime_error("recordTransitionImageLayoutLayer called with VK_NULL_HANDLE image");

            // If this image belongs to the swapchain, skip recording transitions
            // here — `drawFrame()` performs explicit swapchain image transitions
            // (UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL, COLOR_ATTACHMENT_OPTIMAL -> PRESENT_SRC_KHR).
            // Recording additional transitions for swapchain images from other
            // modules can produce duplicate barriers and validation hazards.
            for (const auto &si : swapchainImages) {
                if (si == image) {
                    std::cerr << "[VulkanApp] recordTransitionImageLayoutLayer: skipping swapchain image=" << (void*)image << " (drawFrame handles swapchain transitions)" << std::endl;
                    return;
                }
            }

        // Determine authoritative oldLayout per image-layer. If the caller's
        // supplied oldLayout disagrees with the app-tracked layout, prefer the
        // app-tracked value to avoid validation-layer VUID-oldLayout-01197.
        VkImageLayout effectiveOld = oldLayout;
        VkImageLayout tracked = VK_IMAGE_LAYOUT_UNDEFINED;
        {
            std::lock_guard<std::mutex> lk(imageLayoutMutex);
            uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)baseArrayLayer;
            auto it = imageLayerLayouts.find(key);
            if (it != imageLayerLayouts.end()) {
                tracked = it->second;
                if (tracked != oldLayout) {
                    // Prefer the app-tracked layout when available. Recording
                    // a transition from the tracked layout reduces the chance
                    // of emitting barriers that claim an UNDEFINED oldLayout
                    // while the app (or previous submissions) know the image
                    // is already in a concrete layout. This helps avoid
                    // validation errors when callers pass VK_IMAGE_LAYOUT_UNDEFINED
                    // to indicate they don't know the current layout.
                    // KHR/EXT extension layouts have values in 1000000000+ range.
                    // Catch truly corrupted values (small positive numbers that aren't
                    // valid core layouts 0-5 or the KHR attachment layout 7).
                    effectiveOld = tracked;
                }
            } else {
                // Initialize tracking for this layer from caller's oldLayout.
                imageLayerLayouts[key] = oldLayout;
            }
        }

        // Guard against corrupted effectiveOld (from caller or tracked map)
        if (effectiveOld > 7) {
            std::cerr << "[VulkanApp] WARNING: invalid effectiveOld " << effectiveOld
                      << " for image " << (void*)image << ", clamping to UNDEFINED" << std::endl;
            effectiveOld = VK_IMAGE_LAYOUT_UNDEFINED;
        }

        // If this command buffer has previously recorded layout updates for
        // the same image/layer, prefer the most recent pending value so
        // subsequent records within the same command buffer observe earlier
        // recorded operations. Use the most recent pending update (barrier or
        // tracked-only) because tracked entries can represent implicit
        // render-pass transitions that affect the effective layout.
        {
            std::lock_guard<std::mutex> plk(pendingLayoutMutex);
            auto pit = commandBufferPendingLayouts.find(commandBuffer);
            if (pit != commandBufferPendingLayouts.end()) {
                auto &vec = pit->second;
                // Prefer the most recent pending update that was recorded as
                // an actual barrier. Tracked-only updates (isBarrier==false)
                // represent implicit render-pass finalLayouts and do not
                // correspond to an emitted VkImageMemoryBarrier; using them
                // as the effective old layout for a vkCmdPipelineBarrier can
                // lead to validation-layer mismatches. If no barrier-type
                // pending update exists, fall back to the most recent
                // pending update of any type.
                bool foundBarrier = false;
                // Prefer the most recent pending barrier recorded for this
                // command buffer. If an earlier vkCmdPipelineBarrier was
                // emitted in the same command buffer for the same image/layer,
                // the effective old layout for any subsequent barrier must
                // reflect that earlier pending barrier to avoid emitting a
                // second barrier whose oldLayout disagrees with the validation
                // layer's recorded state for this command buffer.
                for (auto it = vec.rbegin(); it != vec.rend(); ++it) {
                    if (it->image == image && it->isBarrier) {
                        uint32_t pendingBase = it->baseArrayLayer;
                        uint32_t pendingCount = it->layerCount;
                        // Treat a pending update as applicable if it covers the
                        // requested base array layer (overlap). This handles
                        // cases where a previous barrier updated multiple
                        // layers but the current request targets a single
                        // layer inside that range.
                        if (baseArrayLayer >= pendingBase && baseArrayLayer < pendingBase + pendingCount) {
                            // A recorded barrier in the same command buffer is
                            // the authoritative subresource layout for any
                            // subsequent barrier in that command buffer.
                            // Always prefer it over global tracked state.
                            effectiveOld = it->newLayout;
                            foundBarrier = true;
                            break;
                        }
                    }
                }
                if (!foundBarrier) {
                    // If no barrier-type pending update exists, do NOT adopt
                    // tracked-only pending updates as the effective old layout.
                    // Tracked-only updates represent implicit render-pass
                    // finalLayouts and do not correspond to an emitted
                    // VkImageMemoryBarrier; using them here can cause
                    // validation-layer mismatches. Leave `effectiveOld`
                    // unchanged so we prefer the caller-supplied or
                    // authoritative tracked layout instead.
                }
            }
        }

        // If the authoritative (tracked) layout already equals the requested
        // final layout, there's nothing to emit.
        if (effectiveOld == newLayout) {
            return;
        }

        // Runtime validation: if we have recorded array-layer metadata for this
        // image, ensure the requested baseArrayLayer+layerCount is within bounds.
        if (image != VK_NULL_HANDLE) {
            auto layersOpt = resources.getImageArrayLayers(image);
            if (layersOpt.has_value()) {
                uint32_t recordedLayers = layersOpt.value();
                // Detect obvious out-of-range requests
                if (baseArrayLayer >= recordedLayers || baseArrayLayer + layerCount > recordedLayers) {
                    auto entry = resources.find((uintptr_t)image);
                    std::string desc = entry ? entry->desc : std::string("(unknown)");
                    std::cerr << "[VulkanApp] ERROR: requested array layer range out-of-bounds for image=" << (void*)image
                              << " desc='" << desc << "' base=" << baseArrayLayer << " count=" << layerCount
                              << " recordedLayers=" << recordedLayers << std::endl;
                    throw std::runtime_error("recordTransitionImageLayoutLayer: requested array layer range out-of-bounds");
                }
            }
        }

        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.oldLayout = effectiveOld;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = aspectFromFormat(format);
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = mipLevels;
        barrier.subresourceRange.baseArrayLayer = baseArrayLayer;
        barrier.subresourceRange.layerCount = layerCount;

        VkPipelineStageFlags2 sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags2 destinationStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
        if (!fillTransitionStagesAccess(barrier, effectiveOld, newLayout, sourceStage, destinationStage)) {
            throw std::runtime_error(
                std::string("[recordTransitionImageLayoutLayer] Unhandled transition: old=") +
                std::to_string((int)effectiveOld) + " new=" + std::to_string((int)newLayout));
        }

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
        RendererUtils::BarrierStats::noteBarrier(1);
        // Record pending layout update for this command buffer so the
        // authoritative map is only updated when the command buffer actually
        // completes. This avoids marking the global tracked layout as changed
        // before the GPU has executed the recorded barrier (which would allow
        // other threads to skip required barriers prematurely).
        {
            std::lock_guard<std::mutex> plk(pendingLayoutMutex);
            PendingLayoutUpdate up;
            up.image = image;
            up.newLayout = newLayout;
            up.baseArrayLayer = baseArrayLayer;
            up.layerCount = layerCount;
            up.isBarrier = true;
            commandBufferPendingLayouts[commandBuffer].push_back(up);
        }
    }

    uint32_t VulkanApp::recordTransitionBatch(VkCommandBuffer commandBuffer,
                                              const std::vector<BatchTransition>& transitions) {
        if (commandBuffer == VK_NULL_HANDLE) throw std::runtime_error("recordTransitionBatch called with VK_NULL_HANDLE commandBuffer");
        if (transitions.empty()) return 0;

        // Same-CB pending lookups below only resolve correctly when every item
        // targets a distinct (image, layer-range) subresource; shared images
        // across items must use disjoint layer ranges.
        std::vector<VkImageMemoryBarrier2> barriers;
        std::vector<PendingLayoutUpdate> pushes;
        barriers.reserve(transitions.size());
        pushes.reserve(transitions.size());

        for (const auto& t : transitions) {
            if (t.image == VK_NULL_HANDLE) throw std::runtime_error("recordTransitionBatch called with VK_NULL_HANDLE image");

            // Swapchain images are owned by drawFrame() — skip, as in the
            // single-transition path.
            bool isSwapchain = false;
            for (const auto& si : swapchainImages) {
                if (si == t.image) { isSwapchain = true; break; }
            }
            if (isSwapchain) {
                std::cerr << "[VulkanApp] recordTransitionBatch: skipping swapchain image=" << (void*)t.image
                          << " (drawFrame handles swapchain transitions)" << std::endl;
                continue;
            }

            // Authoritative oldLayout: app-tracked value wins over the
            // caller's hint (avoids VUID-oldLayout mismatches), exactly as in
            // recordTransitionImageLayoutLayer().
            VkImageLayout effectiveOld = t.oldLayout;
            {
                std::lock_guard<std::mutex> lk(imageLayoutMutex);
                uint64_t key = ((uint64_t)(uintptr_t)t.image << 32) | (uint64_t)t.baseArrayLayer;
                auto it = imageLayerLayouts.find(key);
                if (it != imageLayerLayouts.end()) {
                    if (it->second != t.oldLayout)
                        effectiveOld = it->second;
                } else {
                    imageLayerLayouts[key] = t.oldLayout;
                }
            }

            if (effectiveOld > 7) {
                std::cerr << "[VulkanApp] WARNING: invalid effectiveOld " << effectiveOld
                          << " for image " << (void*)t.image << ", clamping to UNDEFINED" << std::endl;
                effectiveOld = VK_IMAGE_LAYOUT_UNDEFINED;
            }

            // Prefer the most recent same-CB pending *barrier* for an
            // overlapping layer range (tracked-only render-pass layouts do not
            // correspond to an emitted barrier and must not be adopted here).
            {
                std::lock_guard<std::mutex> plk(pendingLayoutMutex);
                auto pit = commandBufferPendingLayouts.find(commandBuffer);
                if (pit != commandBufferPendingLayouts.end()) {
                    auto& vec = pit->second;
                    for (auto it = vec.rbegin(); it != vec.rend(); ++it) {
                        if (it->image == t.image && it->isBarrier) {
                            uint32_t pendingBase = it->baseArrayLayer;
                            uint32_t pendingCount = it->layerCount;
                            if (t.baseArrayLayer >= pendingBase && t.baseArrayLayer < pendingBase + pendingCount) {
                                effectiveOld = it->newLayout;
                                break;
                            }
                        }
                    }
                }
            }

            VkImageMemoryBarrier2 barrier{};
            barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
            barrier.oldLayout = effectiveOld;
            barrier.newLayout = t.newLayout;
            barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            barrier.image = t.image;
            barrier.subresourceRange.aspectMask = aspectFromFormat(t.format);
            barrier.subresourceRange.baseMipLevel = 0;
            barrier.subresourceRange.levelCount = t.mipLevels;
            barrier.subresourceRange.baseArrayLayer = t.baseArrayLayer;
            barrier.subresourceRange.layerCount = t.layerCount;

            if (effectiveOld == t.newLayout) {
                // Layout unchanged. Explicit frame-graph no-op entries become
                // VK_ACCESS_2_NONE / VK_PIPELINE_STAGE_2_NONE barriers inside
                // the merged call (document the edge, no stall); anything else
                // is skipped, matching the single-transition early-out.
                if (!t.isNoOp) continue;
                barrier.srcAccessMask = VK_ACCESS_2_NONE;
                barrier.dstAccessMask = VK_ACCESS_2_NONE;
                barrier.srcStageMask  = VK_PIPELINE_STAGE_2_NONE;
                barrier.dstStageMask  = VK_PIPELINE_STAGE_2_NONE;
                barriers.push_back(barrier);
                PendingLayoutUpdate up{};
                up.image = t.image;
                up.newLayout = t.newLayout;
                up.baseArrayLayer = t.baseArrayLayer;
                up.layerCount = t.layerCount;
                up.isBarrier = true;
                pushes.push_back(up);
                continue;
            }

            // Layer bounds check (mirrors the single-transition path).
            {
                auto layersOpt = resources.getImageArrayLayers(t.image);
                if (layersOpt.has_value()) {
                    uint32_t recordedLayers = layersOpt.value();
                    if (t.baseArrayLayer >= recordedLayers || t.baseArrayLayer + t.layerCount > recordedLayers) {
                        auto entry = resources.find((uintptr_t)t.image);
                        std::string desc = entry ? entry->desc : std::string("(unknown)");
                        std::cerr << "[VulkanApp] ERROR: requested array layer range out-of-bounds for image=" << (void*)t.image
                                  << " desc='" << desc << "' base=" << t.baseArrayLayer << " count=" << t.layerCount
                                  << " recordedLayers=" << recordedLayers << std::endl;
                        throw std::runtime_error("recordTransitionBatch: requested array layer range out-of-bounds");
                    }
                }
            }

            VkPipelineStageFlags2 sourceStage;
            VkPipelineStageFlags2 destinationStage;
            if (!fillTransitionStagesAccess(barrier, effectiveOld, t.newLayout, sourceStage, destinationStage)) {
                throw std::runtime_error(
                    std::string("[recordTransitionBatch] Unhandled transition: old=") +
                    std::to_string((int)effectiveOld) + " new=" + std::to_string((int)t.newLayout));
            }
            barriers.push_back(barrier);
            PendingLayoutUpdate up{};
            up.image = t.image;
            up.newLayout = t.newLayout;
            up.baseArrayLayer = t.baseArrayLayer;
            up.layerCount = t.layerCount;
            up.isBarrier = true;
            pushes.push_back(up);
        }

        if (barriers.empty()) return 0;

        // Single barrier call for the whole batch: this is where the
        // per-frame vkCmdPipelineBarrier2 count drops (N transitions, 1 call).
        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = static_cast<uint32_t>(barriers.size());
        depInfo.pImageMemoryBarriers = barriers.data();
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
        RendererUtils::BarrierStats::noteBarrier(barriers.size());

        {
            std::lock_guard<std::mutex> plk(pendingLayoutMutex);
            auto& vec = commandBufferPendingLayouts[commandBuffer];
            for (const auto& up : pushes) vec.push_back(up);
        }
        return 1;
    }

void VulkanApp::transitionImageLayoutLayer(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount) {
    if (image == VK_NULL_HANDLE) throw std::runtime_error("transitionImageLayoutLayer called with VK_NULL_HANDLE image");
    runSingleTimeCommands([&](VkCommandBuffer commandBuffer){
        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = aspectFromFormat(format);
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = mipLevels;
        barrier.subresourceRange.baseArrayLayer = baseArrayLayer;
        barrier.subresourceRange.layerCount = layerCount;

        // If a caller requested TRANSFER_DST_OPTIMAL for a depth-format
        // image, that's invalid unless the image was created with
        // VK_IMAGE_USAGE_TRANSFER_DST_BIT. We cannot query usage flags
        // here, so defensively map depth-image TRANSFER_DST transitions
        // to SHADER_READ_ONLY_OPTIMAL to avoid emitting invalid barriers.
        // This preserves the intent of initializing to a shader-readable
        // state without requiring a transfer usage bit.
        VkImageAspectFlags aspectMask = barrier.subresourceRange.aspectMask;
        if ((aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) != 0 && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            throw std::runtime_error("transitionImageLayoutLayer: TRANSFER_DST_OPTIMAL requested for depth image (no fallback allowed)");
        }

        // Determine authoritative oldLayout for these layers and prefer the
        // app-tracked layout if it disagrees with the caller-supplied value.
        VkImageLayout effectiveOld = oldLayout;
        {
            std::lock_guard<std::mutex> lk(imageLayoutMutex);
            uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)baseArrayLayer;
            auto it = imageLayerLayouts.find(key);
            if (it != imageLayerLayouts.end()) {
                VkImageLayout tracked = it->second;
                if (tracked != oldLayout) {
                    std::cerr << "[VulkanApp] transitionImageLayoutLayer: image=" << (void*)image << " callerOld=" << (int)oldLayout << " trackedOld=" << (int)tracked << " -> using tracked" << std::endl;
                    effectiveOld = tracked;
                }
            } else {
                imageLayerLayouts[key] = oldLayout;
            }
        }

        if (effectiveOld > 7) {
            std::cerr << "[VulkanApp] WARNING: invalid effectiveOld " << effectiveOld
                      << " for image " << (void*)image << ", clamping to UNDEFINED" << std::endl;
            effectiveOld = VK_IMAGE_LAYOUT_UNDEFINED;
        }

        // If the authoritative (tracked) layout already equals the requested
        // final layout, there's nothing to emit.
        if (effectiveOld == newLayout) {
            return;
        }

        VkPipelineStageFlags2 sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags2 destinationStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;

        // Shared (effectiveOld, newLayout) mapping table — same barrier fields
        // as the recording paths. Unhandled pairs keep this caller's message.
        if (!fillTransitionStagesAccess(barrier, effectiveOld, newLayout, sourceStage, destinationStage)) {
            throw std::runtime_error("transitionImageLayoutLayer: Unsupported image layout transition requested (no fallback allowed)");
        }

        barrier.srcStageMask = sourceStage;
        barrier.dstStageMask = destinationStage;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
    });

        // After performing the synchronous transition, update the authoritative
        // tracked layout for the affected layers so future record-time callers
        // observe the correct oldLayout (keeps this helper consistent with
        // recordTransitionImageLayoutLayer which updates the tracked map).
        {
            std::lock_guard<std::mutex> lk(imageLayoutMutex);
            for (uint32_t l = 0; l < layerCount; ++l) {
                uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)(baseArrayLayer + l);
                imageLayerLayouts[key] = newLayout;
            }
        }
}

// Force a synchronous transition on the GPU for the specified image layers
// even if the app-tracked layout would normally suppress emitting a barrier.
void VulkanApp::transitionImageLayoutLayerForce(VkImage image, VkFormat format, VkImageLayout oldLayout, VkImageLayout newLayout, uint32_t mipLevels, uint32_t baseArrayLayer, uint32_t layerCount) {
    if (image == VK_NULL_HANDLE) throw std::runtime_error("transitionImageLayoutLayerForce called with VK_NULL_HANDLE image");
    runSingleTimeCommands([&](VkCommandBuffer commandBuffer){
        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image;
        barrier.subresourceRange.aspectMask = aspectFromFormat(format);
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = mipLevels;
        barrier.subresourceRange.baseArrayLayer = baseArrayLayer;
        barrier.subresourceRange.layerCount = layerCount;

        VkPipelineStageFlags2 sourceStage = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        VkPipelineStageFlags2 destinationStage = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;

        // Choose access masks and stages similar to transitionImageLayoutLayer
        VkImageAspectFlags aspectMask = barrier.subresourceRange.aspectMask;
        if ((aspectMask & VK_IMAGE_ASPECT_DEPTH_BIT) != 0 && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            throw std::runtime_error("transitionImageLayoutLayerForce: TRANSFER_DST_OPTIMAL requested for depth image (no fallback allowed)");
        }

        // Shared (oldLayout, newLayout) mapping table — same barrier fields as
        // the recording paths. Unhandled pairs keep this caller's message.
        if (!fillTransitionStagesAccess(barrier, oldLayout, newLayout, sourceStage, destinationStage)) {
            throw std::runtime_error("transitionImageLayoutLayerForce: Unsupported image layout transition requested (no fallback allowed)");
        }

        barrier.srcStageMask = sourceStage;
        barrier.dstStageMask = destinationStage;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
    });

    // Update authoritative tracked layout after forcing the transition
    {
        std::lock_guard<std::mutex> lk(imageLayoutMutex);
        for (uint32_t l = 0; l < layerCount; ++l) {
            uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)(baseArrayLayer + l);
            imageLayerLayouts[key] = newLayout;
        }
    }
}

// Update the authoritative tracked layout for the specified image layers
// without emitting any pipeline barrier. Useful when the layout change is
// performed implicitly by a render pass (finalLayout) or other recorded
// commands and we only need to synchronize our tracked state.
void VulkanApp::setImageLayoutTracked(VkImage image, VkImageLayout newLayout, uint32_t baseArrayLayer, uint32_t layerCount) {
    if (image == VK_NULL_HANDLE) return;
    std::lock_guard<std::mutex> lk(imageLayoutMutex);
    for (uint32_t l = 0; l < layerCount; ++l) {
        uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)(baseArrayLayer + l);
        imageLayerLayouts[key] = newLayout;
    }
}

VkImageLayout VulkanApp::getImageLayoutTracked(VkImage image, uint32_t baseArrayLayer) const {
    if (image == VK_NULL_HANDLE) return VK_IMAGE_LAYOUT_UNDEFINED;
    std::lock_guard<std::mutex> lk(imageLayoutMutex);
    uint64_t key = ((uint64_t)(uintptr_t)image << 32) | (uint64_t)baseArrayLayer;
    auto it = imageLayerLayouts.find(key);
    if (it != imageLayerLayouts.end()) return it->second;
    return VK_IMAGE_LAYOUT_UNDEFINED;
}

// Deferred-destruction helpers
void VulkanApp::deferDestroyUntilAllPending(std::function<void()> destroyFn) {
    // Always enqueue a VK_NULL_HANDLE deferred destroy which means "wait
    // for all pending command buffers AND for in-flight frame fences to
    // signal". Running the callback immediately when no transfer command
    // buffers are outstanding risks destroying resources that are still
    // referenced by submitted render command buffers; defer to the
    // centralized processor to make the destruction decision.
    std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
    m_deferredDestroys.emplace_back(VK_NULL_HANDLE, destroyFn);
}

void VulkanApp::deferDestroyUntilFence(VkFence fence, std::function<void()> destroyFn) {
    if (fence == VK_NULL_HANDLE) {
        deferDestroyUntilAllPending(destroyFn);
        return;
    }
    std::lock_guard<std::recursive_mutex> dd(m_submissionMutex);
    m_deferredDestroys.emplace_back(fence, destroyFn);
}

void VulkanApp::addExtraWaitSemaphore(VkSemaphore sem, VkPipelineStageFlags2 stage) {
    std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
    m_extraWaitSemaphores.emplace_back(sem, stage);
}

void VulkanApp::addCompositeTimelineWait(VkSemaphore sem, uint64_t value) {
    if (sem == VK_NULL_HANDLE) return;
    // Persistent timeline waits are consumed by the next frame submit before
    // recording and are not destroyed there (resources tracks the producer's
    // semaphore for device teardown).
    std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
    m_compositeTimelineWaits.emplace_back(sem, value);
}



void VulkanApp::copyBufferToImage(VkBuffer buffer, VkImage image, uint32_t width, uint32_t height) {
    // Perform buffer->image copy on the transfer queue to avoid blocking graphics.
    runSingleTimeCommandsOnTransfer([&](VkCommandBuffer commandBuffer){
        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = { width, height, 1 };

        vkCmdCopyBufferToImage(commandBuffer, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    });
}

std::vector<VkCommandBuffer> VulkanApp::createCommandBuffers() {
    commandBuffers.clear();
    commandBuffers.resize(swapchainImages.size());
    // Allocate each command buffer from its own per-frame pool so that
    // vkResetCommandPool only resets the buffer for the current frame.
    for (uint32_t i = 0; i < commandBuffers.size(); ++i) {
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = frameCommandPools[i];
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        if (vkAllocateCommandBuffers(device, &allocInfo, &commandBuffers[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to allocate command buffers!");
        }
    }

    return commandBuffers;
}

void VulkanApp::createSyncObjects() {
    // Create semaphores per frame-in-flight to avoid reuse before presentation completes.
    // Fences are per frame-in-flight for CPU-GPU synchronization.
    const uint32_t maxFrames = VulkanApp::MAX_FRAMES_IN_FLIGHT;
    const uint32_t numImages = static_cast<uint32_t>(swapchainImages.size());

    VkSemaphoreCreateInfo semaphoreInfo{};
    semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    // imageAvailableSemaphores: one per CPU frame-in-flight slot, used to wait on acquire
    imageAvailableSemaphores.resize(maxFrames);
    // renderFinishedSemaphores: one per swapchain image to avoid re-signaling a semaphore
    // that is still in use by the presentation engine (VUID-vkQueueSubmit2-pSignalSemaphores-00067).
    renderFinishedSemaphores.resize(numImages);

    for (uint32_t i = 0; i < maxFrames; i++) {
        if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &imageAvailableSemaphores[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create imageAvailableSemaphore for frame " + std::to_string(i));
        }
        resources.addSemaphore(imageAvailableSemaphores[i], "VulkanApp: imageAvailableSemaphore");
    }
    for (uint32_t i = 0; i < numImages; i++) {
        if (vkCreateSemaphore(device, &semaphoreInfo, nullptr, &renderFinishedSemaphores[i]) != VK_SUCCESS) {
            throw std::runtime_error("failed to create renderFinishedSemaphore for image " + std::to_string(i));
        }
        resources.addSemaphore(renderFinishedSemaphores[i], "VulkanApp: renderFinishedSemaphore");
    }
    
    // Per-frame fences are created lazily inside drawFrame() — one fresh fence
    // per frame submission, destroyed once its GPU work completes. This avoids
    // resetting a fence the validation layer may still consider "in use" after it
    // is observed as signaled (VUID-vkResetFences-pFences-01123, a RADV
    // completion-tracking lag when a binary fence shares a submit with a timeline
    // semaphore signal). The frame-in-flight limit is enforced by waiting on the
    // previous fence of the same slot (reliable binary vkWaitForFences) plus the
    // timeline semaphore governor below.
    // Guarded: worker-thread pumps iterate inFlightFences under this mutex.
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        inFlightFences.assign(maxFrames, VK_NULL_HANDLE);
    }

    // Create the frame timeline semaphore (replaces per-frame binary fences for frame pacing).
    // Enables finer CPU↔GPU overlap by allowing intermediate signal points per frame.
    {
        VkSemaphoreTypeCreateInfo typeInfo{};
        typeInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
        typeInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        typeInfo.initialValue = 0;

        VkSemaphoreCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        createInfo.pNext = &typeInfo;
        if (vkCreateSemaphore(device, &createInfo, nullptr, &frameTimeline) != VK_SUCCESS) {
            throw std::runtime_error("failed to create frame timeline semaphore");
        }
        resources.addSemaphore(frameTimeline, "VulkanApp: frameTimeline");
        frameTimelineValue.store(0);
    }

    // imagesInFlight tracks the frameTimeline value when each swapchain image was last acquired
    imagesInFlight.clear();
    imagesInFlight.resize(numImages, 0);

    // async submission bookkeeping (worker pumps touch these under the mutex)
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        m_pendingCommandBuffers.clear();
        m_pendingCommandBuffersSet.clear();
        m_extraWaitSemaphores.clear();
    }
}

VkSampler VulkanApp::createSampler(const VkSamplerCreateInfo& info, const char* name) {
    VkSampler sampler = VK_NULL_HANDLE;
    if (vkCreateSampler(device, &info, nullptr, &sampler) != VK_SUCCESS) {
        throw std::runtime_error(std::string("Failed to create sampler: ") + name);
    }
    resources.addSampler(sampler, name);
    return sampler;
}

VkSampler VulkanApp::createSamplerLinearClamp(const char* name) {
    VkSamplerCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    info.magFilter = VK_FILTER_LINEAR;
    info.minFilter = VK_FILTER_LINEAR;
    info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    info.anisotropyEnable = VK_FALSE;
    info.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    info.unnormalizedCoordinates = VK_FALSE;
    info.compareEnable = VK_FALSE;
    info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    return createSampler(info, name);
}

VkSampler VulkanApp::createTextureSampler(uint32_t mipLevels) {
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    samplerInfo.magFilter = VK_FILTER_LINEAR;
    samplerInfo.minFilter = VK_FILTER_LINEAR;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    // enable anisotropic filtering when supported by the device
    VkPhysicalDeviceProperties deviceProperties{};
    vkGetPhysicalDeviceProperties(physicalDevice, &deviceProperties);
    if (deviceProperties.limits.maxSamplerAnisotropy > 1.0f) {
        samplerInfo.anisotropyEnable = VK_TRUE;
        // clamp requested anisotropy to device maximum
        float desiredAniso = std::min<float>(16.0f, deviceProperties.limits.maxSamplerAnisotropy);
        samplerInfo.maxAnisotropy = desiredAniso;
    } else {
        samplerInfo.anisotropyEnable = VK_FALSE;
        samplerInfo.maxAnisotropy = 1.0f;
    }
    samplerInfo.borderColor = VK_BORDER_COLOR_INT_OPAQUE_BLACK;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_FALSE;
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    samplerInfo.minLod = 0.0f;
    samplerInfo.maxLod = (float)mipLevels;
    samplerInfo.mipLodBias = 0.0f;
    VkSampler textureSampler = VK_NULL_HANDLE;
    if (vkCreateSampler(device, &samplerInfo, nullptr, &textureSampler) != VK_SUCCESS) {
        throw std::runtime_error("failed to create texture sampler!");
    }
    // Register sampler in resource registry for final-sweep safety
    resources.addSampler(textureSampler, "VulkanApp: textureSampler");
    return textureSampler;
}

void VulkanApp::createDepthResources() {
    // simple depth resources using a 32-bit float depth format
    VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = swapchainExtent.width;
    imageInfo.extent.height = swapchainExtent.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = depthFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    VmaAllocationCreateInfo allocCI{};
    allocCI.usage = VMA_MEMORY_USAGE_AUTO;
    allocCI.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    VmaAllocationInfo allocInfo;
    if (vmaCreateImage(vma.allocator, &imageInfo, &allocCI, &depthImage, &depthImageAllocation, &allocInfo) != VK_SUCCESS) {
        throw std::runtime_error("failed to create depth image with VMA!");
    }
    depthImageMemory = allocInfo.deviceMemory;
    resources.addImageVma(depthImage, depthImageAllocation, "VulkanApp: depthImage");

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = depthImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = depthFormat;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    if (vkCreateImageView(device, &viewInfo, nullptr, &depthImageView) != VK_SUCCESS) {
        throw std::runtime_error("failed to create depth image view!");
    }

    resources.addImageView(depthImageView, "VulkanApp: depthImageView");


    // transition depth image to DEPTH_STENCIL_ATTACHMENT_OPTIMAL
    runSingleTimeCommands([&](VkCommandBuffer commandBuffer){
        VkImageMemoryBarrier2 barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = depthImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        barrier.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        barrier.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &barrier;
        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
    });
    // Update authoritative tracked layout so the app's layout map reflects
    // the synchronous transition we just performed. This prevents later
    // record-time callers from assuming an UNDEFINED layout when the GPU
    // already has the image in DEPTH_STENCIL_ATTACHMENT_OPTIMAL.
    setImageLayoutTracked(depthImage, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
}

void VulkanApp::createDescriptorPool(uint32_t uboCount, uint32_t samplerCount) {
    // Reserve descriptors: uniform buffers, combined image samplers, storage
    // buffers for materials and storage images.
    std::array<VkDescriptorPoolSize, 5> poolSizes{};
    uint32_t poolSizeCount = 0;
    poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    // Each descriptor set will reference the per-set scene UBO (binding 0)
    // and the shared Sky UBO (binding 6). Reserve two uniform descriptors per set.
    poolSizes[poolSizeCount].descriptorCount = uboCount * 2;
    ++poolSizeCount;
    poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    poolSizes[poolSizeCount].descriptorCount = samplerCount;
    ++poolSizeCount;
    poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    // Increase storage buffer descriptors for compute workloads (was: uboCount)
    poolSizes[poolSizeCount].descriptorCount = uboCount * 8;
    ++poolSizeCount;
    poolSizes[poolSizeCount].type = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    poolSizes[poolSizeCount].descriptorCount = 32;
    ++poolSizeCount;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.poolSizeCount = poolSizeCount;
    poolInfo.pPoolSizes = poolSizes.data();
    // Allow freeing individual descriptor sets (vegetation, etc.) and support UPDATE_AFTER_BIND layouts
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT | VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT;
    // Increase maxSets to support many compute/graphics allocations
    poolInfo.maxSets = uboCount * 16;

    if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS) {
        throw std::runtime_error("failed to create descriptor pool!");
    }
    // Register default descriptor pool for app-managed allocations
    resources.addDescriptorPool(descriptorPool, "VulkanApp: descriptorPool");
}

VkDescriptorSet VulkanApp::createDescriptorSet(VkDescriptorSetLayout layout) {
    VkDescriptorSetAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    allocInfo.descriptorPool = descriptorPool;
    allocInfo.descriptorSetCount = 1;
    allocInfo.pSetLayouts = &layout;

    if (layout == VK_NULL_HANDLE) {
        std::cerr << "[VulkanApp::createDescriptorSet] ERROR: requested layout is VK_NULL_HANDLE" << std::endl;
        throw std::runtime_error("createDescriptorSet called with VK_NULL_HANDLE layout");
    }

    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;
    {
        // Serialize allocations from the shared app descriptor pool to avoid
        // driver races when multiple threads allocate descriptor sets concurrently.
        std::lock_guard<std::mutex> lk(descriptorAllocMutex);
        if (vkAllocateDescriptorSets(device, &allocInfo, &descriptorSet) != VK_SUCCESS) {
            std::cerr << "[VulkanApp::createDescriptorSet] vkAllocateDescriptorSets failed for layout=" << (void*)layout << std::endl;
            throw std::runtime_error("failed to allocate descriptor set!");
        }
    }
    // Register descriptor set so manager can track it for inspection
    resources.addDescriptorSet(descriptorSet, "VulkanApp: descriptorSet");
    if ((uint64_t)descriptorSet == 0x6c100000006c1ULL) {
        std::cerr << "[VulkanApp::createDescriptorSet] *** CRITICAL: allocated suspicious handle 0x6c100000006c1 ***" << std::endl;
    }
    return descriptorSet;
}

VkResult VulkanApp::allocateDescriptorSetsThreadSafe(const VkDescriptorSetAllocateInfo* pAllocInfo, VkDescriptorSet* pDescriptorSets) {
    std::lock_guard<std::mutex> lk(descriptorAllocMutex);
    VkResult res = vkAllocateDescriptorSets(device, pAllocInfo, pDescriptorSets);
    if (res != VK_SUCCESS) {
        std::cerr << "[VulkanApp::allocateDescriptorSetsThreadSafe] vkAllocateDescriptorSets failed: " << res << std::endl;
    }
    return res;
}

void VulkanApp::updateDescriptorSet(std::initializer_list<VkWriteDescriptorSet> descriptors) {
    std::vector<VkWriteDescriptorSet> descriptorWrites(descriptors);
    std::vector<VkWriteDescriptorSet> filtered;
    filtered.reserve(descriptorWrites.size());
    for (size_t i = 0; i < descriptorWrites.size(); ++i) {
        const VkWriteDescriptorSet &w = descriptorWrites[i];
        if (w.pImageInfo) {
            if (w.pImageInfo[0].imageView == VK_NULL_HANDLE || w.pImageInfo[0].sampler == VK_NULL_HANDLE) {
                continue;
            }
            filtered.push_back(w);
        } else if (w.pBufferInfo) {
            if (w.pBufferInfo[0].buffer == VK_NULL_HANDLE) {
                continue;
            }
            filtered.push_back(w);
        } else {
            filtered.push_back(w);
        }
    }
    if (filtered.empty()) return;
    std::vector<VkWriteDescriptorSet> safe;
    safe.reserve(filtered.size());
    for (auto &f : filtered) {
        if ((uint64_t)f.dstSet == 0x6c100000006c1ULL) {
            std::cerr << "[VulkanApp::updateDescriptorSet(init)] *** SKIPPING BAD HANDLE 0x6c100000006c1 *** binding=" << f.dstBinding << std::endl;
            continue;
        }
        safe.push_back(f);
    }
    if (safe.empty()) return;
    vkUpdateDescriptorSets(device, static_cast<uint32_t>(safe.size()), safe.data(), 0, nullptr);
}


VkShaderModule VulkanApp::createShaderModule(const std::vector<char>& code) {
    if (!pipelineManager_) createPipelineManager();
    VkShaderModule module = pipelineManager_->getOrCreateShaderModuleByContent(code);
    if (module == VK_NULL_HANDLE)
        throw std::runtime_error("failed to create shader module!");
    return module;
}

VkShaderModule VulkanApp::getOrCreateShaderModule(const std::string& path) {
    if (!pipelineManager_) createPipelineManager();
    return pipelineManager_->getOrCreateShaderModule(path);
}

PipelineManager& VulkanApp::pipelineManager() {
    if (!pipelineManager_) createPipelineManager();
    return *pipelineManager_;
}

const PipelineManager& VulkanApp::pipelineManager() const {
    return *pipelineManager_;
}

PipelineStats VulkanApp::getPipelineStats() const {
    if (!pipelineManager_) return PipelineStats{};
    return pipelineManager_->stats();
}

void VulkanApp::printPipelineStats() const {
    if (!pipelineManager_) return;
    const PipelineStats stats = pipelineManager_->stats();
    std::cout << stats.format() << std::flush;
}

void VulkanApp::printPipelineStatsIfRequested() const {
    if (!pipelineManager_) return;
    // Always print the compact summary at shutdown; it is one block, not a
    // per-frame log, and makes cold/warm benchmark runs self-describing.
    printPipelineStats();
}

void VulkanApp::releaseDescriptorSetLayout(VkDescriptorSetLayout layout) {
    if (pipelineManager_) pipelineManager_->releaseDescriptorSetLayout(layout);
}

void VulkanApp::releasePipelineLayout(VkPipelineLayout layout) {
    if (pipelineManager_) pipelineManager_->releasePipelineLayout(layout);
}

void VulkanApp::releasePipeline(VkPipeline pipeline) {
    if (pipelineManager_ && pipelineManager_->releasePipeline(pipeline)) return;
    if (pipeline != VK_NULL_HANDLE) {
        resources.removePipeline(pipeline);
        vkDestroyPipeline(device, pipeline, nullptr);
    }
}

VkDescriptorSetLayout VulkanApp::createDescriptorSetLayout(
    const VkDescriptorSetLayoutBinding* bindings, uint32_t bindingCount,
    VkDescriptorSetLayoutCreateFlags flags,
    const VkDescriptorBindingFlags* bindingFlags, const char* name) {
    (void)name;
    if (!pipelineManager_) createPipelineManager();
    return pipelineManager_->getOrCreateDescriptorSetLayout(
        bindings, bindingCount, flags, bindingFlags);
}

VkPipelineLayout VulkanApp::createPipelineLayout(
    const VkDescriptorSetLayout* setLayouts, uint32_t setLayoutCount,
    const VkPushConstantRange* pushConstantRanges,
    uint32_t pushConstantRangeCount, VkPipelineLayoutCreateFlags flags,
    const char* name) {
    (void)name;
    if (!pipelineManager_) createPipelineManager();
    return pipelineManager_->getOrCreatePipelineLayout(
        setLayouts, setLayoutCount, pushConstantRanges, pushConstantRangeCount,
        flags);
}

VkPipeline VulkanApp::createComputePipeline(
    const VkPipelineShaderStageCreateInfo& stage, VkPipelineLayout layout,
    VkPipelineCreateFlags flags, const char* name, PipelinePriority priority) {
    (void)priority;
    if (!pipelineManager_) createPipelineManager();
    ComputePipelineDesc desc;
    desc.flags = flags;
    if (!pipelineManager_->shaderStageKeyFromCreateInfo(stage, desc.stage))
        return VK_NULL_HANDLE;
    auto create = [&](VkPipeline* out) -> VkResult {
        VkComputePipelineCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        info.flags = flags;
        info.stage = stage;
        info.layout = layout;
        VkResult result =
            vkCreateComputePipelines(device, pipelineCache, 1, &info, nullptr, out);
        if (result == VK_SUCCESS && *out != VK_NULL_HANDLE) {
            resources.addPipeline(*out, name ? name : "VulkanApp: computePipeline");
            {
                std::lock_guard<std::mutex> lk(m_registeredPipelinesMutex);
                registeredPipelines.push_back(*out);
            }
        }
        return result;
    };
    return pipelineManager_->getOrCreateCompute(desc, layout, create, name);
}

VkPipeline VulkanApp::createGraphicsPipelineManaged(
    GraphicsPipelineDesc desc, VkPipelineLayout layout,
    const std::function<VkResult(VkPipeline*)>& create, const char* name) {
    if (!pipelineManager_) createPipelineManager();
    return pipelineManager_->getOrCreateGraphics(std::move(desc), layout, create,
                                                 name);
}

VkDevice VulkanApp::getDevice() const {
    return device;
}

std::pair<VkPipeline, VkPipelineLayout> VulkanApp::createGraphicsPipeline(
    std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
    const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
    const std::vector<VkVertexInputAttributeDescription>& descriptions,
    const std::vector<VkDescriptorSetLayout>& setLayouts,
    const VkPushConstantRange* pushConstantRange,
    VkPolygonMode polygonMode,
    VkCullModeFlagBits cullMode,
    bool depthWrite,
    bool colorWrite,
    VkCompareOp depthCompare,
    VkPrimitiveTopology topology,
    bool depthClampEnable,
    const std::vector<VkFormat>& colorFormats,
    VkFormat depthFormat,
    bool noColorAttachment,
    bool depthBiasEnable,
    VkFrontFace frontFace,
    bool depthTestEnable,
    bool blendEnable,
    VkPipelineLayout existingLayout,
    VkBlendFactor blendSrcColorFactor,
    VkBlendFactor blendDstColorFactor,
    VkBlendFactor blendSrcAlphaFactor,
    VkBlendFactor blendDstAlphaFactor) {

    std::vector<VkPipelineShaderStageCreateInfo> shaderStages(stages);
    const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions = descriptions;
    if (!pipelineManager_) createPipelineManager();

    VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
    vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vertexInputInfo.vertexBindingDescriptionCount = static_cast<uint32_t>(bindingDescriptions.size());
    vertexInputInfo.pVertexBindingDescriptions = bindingDescriptions.data();
    vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size());
    vertexInputInfo.pVertexAttributeDescriptions = attributeDescriptions.data();

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = topology;
    inputAssembly.primitiveRestartEnable = VK_FALSE;

    VkRect2D scissor{};
    scissor.offset = {0,0};
    scissor.extent = swapchainExtent;

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.pViewports = nullptr;
    viewportState.scissorCount = 1;
    viewportState.pScissors = &scissor;

    VkDynamicState dynamicStates[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = 3;
    dynamicState.pDynamicStates = dynamicStates;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.depthClampEnable = depthClampEnable ? VK_TRUE : VK_FALSE;
    rasterizer.rasterizerDiscardEnable = VK_FALSE;
    rasterizer.polygonMode = polygonMode;
    rasterizer.lineWidth = 1.0f;
    rasterizer.cullMode = cullMode;
    rasterizer.frontFace = frontFace;
    rasterizer.depthBiasEnable = depthBiasEnable ? VK_TRUE : VK_FALSE;

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.sampleShadingEnable = VK_FALSE;
    multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState colorBlendAttachment{};
    if (colorWrite) {
        colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    } else {
        colorBlendAttachment.colorWriteMask = 0;
    }
    colorBlendAttachment.blendEnable = blendEnable ? VK_TRUE : VK_FALSE;
    // Normalize factors when blending is disabled so ignored state cannot
    // split otherwise identical pipelines.
    colorBlendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
    colorBlendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    colorBlendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
    colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    if (blendEnable) {
        colorBlendAttachment.srcColorBlendFactor = blendSrcColorFactor;
        colorBlendAttachment.dstColorBlendFactor = blendDstColorFactor;
        colorBlendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        colorBlendAttachment.srcAlphaBlendFactor = blendSrcAlphaFactor;
        colorBlendAttachment.dstAlphaBlendFactor = blendDstAlphaFactor;
        colorBlendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
    }

    // Determine effective color formats for dynamic rendering
    std::vector<VkFormat> effectiveColorFormats;
    if (noColorAttachment) {
        // depth-only pipeline: no color attachments
    } else if (colorFormats.empty()) {
        effectiveColorFormats = { swapchainImageFormat };
    } else {
        effectiveColorFormats = colorFormats;
    }

    std::vector<VkPipelineColorBlendAttachmentState> colorBlendAttachments(
        effectiveColorFormats.size(), colorBlendAttachment);
    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.logicOpEnable = VK_FALSE;
    colorBlending.attachmentCount = static_cast<uint32_t>(effectiveColorFormats.size());
    colorBlending.pAttachments = effectiveColorFormats.empty() ? nullptr : colorBlendAttachments.data();

    // Diagnostic: print provided set layouts for easier debugging of descriptor mismatches
    if (setLayouts.empty()) {
        std::cerr << "[createGraphicsPipeline] setLayouts count=0\n";
    }

    VkPipelineLayout pl = existingLayout;
    if (pl == VK_NULL_HANDLE) {
        pl = createPipelineLayout(setLayouts.empty() ? nullptr : setLayouts.data(),
                                  static_cast<uint32_t>(setLayouts.size()),
                                  pushConstantRange, pushConstantRange ? 1u : 0u,
                                  0, "VulkanApp: pipelineLayout");
        if (pl == VK_NULL_HANDLE) {
            throw std::runtime_error("failed to create pipeline layout!");
        }
    }

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = depthTestEnable ? VK_TRUE : VK_FALSE;
    depthStencil.depthWriteEnable = depthWrite ? VK_TRUE : VK_FALSE;
    depthStencil.depthCompareOp = depthCompare;
    depthStencil.depthBoundsTestEnable = VK_FALSE;
    depthStencil.stencilTestEnable = VK_FALSE;
    depthStencil.maxDepthBounds = 0.0f;

    // If tessellation shaders are present, set input assembly topology to patch list and add tessellation state
    bool hasTessellation = false;
    for (const auto &s : shaderStages) {
        if (s.stage & (VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT | VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT)) {
            hasTessellation = true;
            break;
        }
    }
    VkPipelineTessellationStateCreateInfo tessState{};
    if (hasTessellation) {
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_PATCH_LIST;
        tessState.sType = VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO;
        tessState.patchControlPoints = 3; // triangles
    }

    VkPipelineRenderingCreateInfo pipelineRenderingInfo{};
    pipelineRenderingInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    pipelineRenderingInfo.pNext = nullptr;
    pipelineRenderingInfo.colorAttachmentCount = static_cast<uint32_t>(effectiveColorFormats.size());
    pipelineRenderingInfo.pColorAttachmentFormats = effectiveColorFormats.empty() ? nullptr : effectiveColorFormats.data();
    pipelineRenderingInfo.depthAttachmentFormat = depthFormat;
    pipelineRenderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;

    GraphicsPipelineDesc desc;
    desc.flags = 0;
    if (!pipelineManager_->pipelineLayoutKey(pl, desc.layoutKey)) {
        uint64_t handle = 0;
        std::memcpy(&handle, &pl, std::min(sizeof(handle), sizeof(pl)));
        PipelineHash::appendU8(desc.layoutKey, 0x7fu);
        PipelineHash::appendU64(desc.layoutKey, handle);
    }
    for (const auto& stage : shaderStages) {
        ShaderStageKey key;
        pipelineManager_->shaderStageKeyFromCreateInfo(stage, key);
        desc.stages.push_back(std::move(key));
    }
    for (const auto& binding : bindingDescriptions) {
        desc.vertexBindings.push_back(
            {binding.binding, binding.stride, binding.inputRate});
    }
    for (const auto& attribute : attributeDescriptions) {
        desc.vertexAttributes.push_back(
            {attribute.location, attribute.binding, attribute.format,
             attribute.offset});
    }
    desc.topology = hasTessellation ? VK_PRIMITIVE_TOPOLOGY_PATCH_LIST : topology;
    desc.primitiveRestartEnable = VK_FALSE;
    desc.patchControlPoints = hasTessellation ? 3u : 0u;
    desc.viewportCount = 1;
    desc.scissorCount = 1;
    desc.dynamicStates = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR,
                          VK_DYNAMIC_STATE_DEPTH_BIAS};
    desc.depthClampEnable = rasterizer.depthClampEnable;
    desc.rasterizerDiscardEnable = rasterizer.rasterizerDiscardEnable;
    desc.polygonMode = rasterizer.polygonMode;
    desc.cullMode = rasterizer.cullMode;
    desc.frontFace = rasterizer.frontFace;
    desc.depthBiasEnable = rasterizer.depthBiasEnable;
    desc.lineWidth = rasterizer.lineWidth;
    desc.rasterizationSamples = multisampling.rasterizationSamples;
    desc.sampleShadingEnable = multisampling.sampleShadingEnable;
    desc.minSampleShading = multisampling.minSampleShading;
    desc.alphaToCoverageEnable = multisampling.alphaToCoverageEnable;
    desc.alphaToOneEnable = multisampling.alphaToOneEnable;
    desc.depthTestEnable = depthStencil.depthTestEnable;
    desc.depthWriteEnable = depthStencil.depthWriteEnable;
    desc.depthCompareOp = depthStencil.depthCompareOp;
    desc.depthBoundsTestEnable = depthStencil.depthBoundsTestEnable;
    desc.minDepthBounds = depthStencil.minDepthBounds;
    desc.maxDepthBounds = depthStencil.maxDepthBounds;
    desc.stencilTestEnable = depthStencil.stencilTestEnable;
    desc.logicOpEnable = colorBlending.logicOpEnable;
    desc.logicOp = colorBlending.logicOp;
    for (size_t i = 0; i < effectiveColorFormats.size(); ++i) {
        GraphicsPipelineDesc::ColorBlendAttachment attachment;
        attachment.blendEnable = colorBlendAttachment.blendEnable;
        attachment.srcColorBlendFactor =
            colorBlendAttachment.srcColorBlendFactor;
        attachment.dstColorBlendFactor =
            colorBlendAttachment.dstColorBlendFactor;
        attachment.colorBlendOp = colorBlendAttachment.colorBlendOp;
        attachment.srcAlphaBlendFactor =
            colorBlendAttachment.srcAlphaBlendFactor;
        attachment.dstAlphaBlendFactor =
            colorBlendAttachment.dstAlphaBlendFactor;
        attachment.alphaBlendOp = colorBlendAttachment.alphaBlendOp;
        attachment.colorWriteMask = colorBlendAttachment.colorWriteMask;
        desc.colorAttachments.push_back(attachment);
    }
    desc.colorFormats = effectiveColorFormats;
    desc.depthFormat = depthFormat;
    desc.stencilFormat = VK_FORMAT_UNDEFINED;
    desc.viewMask = 0;
    desc.renderingLayerCount = 1;

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<uint32_t>(shaderStages.size());
    pipelineInfo.pStages = shaderStages.data();
    pipelineInfo.pVertexInputState = &vertexInputInfo;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.layout = pl;
    pipelineInfo.subpass = 0;
    if (hasTessellation) pipelineInfo.pTessellationState = &tessState;

    pipelineInfo.pNext = &pipelineRenderingInfo;
    pipelineInfo.renderPass = VK_NULL_HANDLE;
    VkPipeline graphicsPipeline = VK_NULL_HANDLE;
    std::string error;

    const std::string pipelineKey =
        PipelineManager::graphicsPipelineKey(desc);
    std::vector<VkPipelineBinaryKHR> restoredBinaries;
    VkPipelineBinaryInfoKHR binaryInfo{};
    binaryInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_BINARY_INFO_KHR;
    bool binaryChainAttached = false;
    auto releaseRestoredBinaries = [&]() {
        if (pipelineBinaryCache_ && !restoredBinaries.empty()) {
            pipelineBinaryCache_->destroyBinaries(restoredBinaries);
        }
        restoredBinaries.clear();
        if (binaryChainAttached) {
            pipelineRenderingInfo.pNext = nullptr;
            binaryChainAttached = false;
        }
    };
    if (pipelineBinaryCache_ && pipelineBinaryCache_->available()) {
        PipelineBinaryCache::Blob blob;
        if (pipelineBinaryCache_->load(pipelineKey, blob) &&
            pipelineBinaryCache_->restore(blob, restoredBinaries)) {
            binaryInfo.binaryCount =
                static_cast<uint32_t>(restoredBinaries.size());
            binaryInfo.pPipelineBinaries = restoredBinaries.data();
            pipelineRenderingInfo.pNext = &binaryInfo;
            binaryChainAttached = true;
        } else {
            pipelineManager_->notePipelineBinaryMiss();
        }
    }

    auto createGraphics = [&](VkPipeline* out) -> VkResult {
        VkResult result = VK_ERROR_INITIALIZATION_FAILED;
        bool created = false;
        GraphicsPipelineLibrary& libraries =
            pipelineManager_->graphicsLibraries();
        if (libraries.shouldUse()) {
            auto createComponent = [&](uint32_t flags) -> VkPipeline {
                const std::vector<uint8_t> componentKey =
                    GraphicsPipelineLibrary::componentKey(desc, flags);
                return libraries.getOrCreateComponent(
                    flags, componentKey, [&]() -> VkPipeline {
                        VkGraphicsPipelineCreateInfo partial = pipelineInfo;
                        partial.flags = pipelineInfo.flags |
                                        VK_PIPELINE_CREATE_LIBRARY_BIT_KHR;
                        // Graphics pipeline libraries partition shader state:
                        // vertex-input and fragment-output libraries carry no
                        // shader stages, pre-rasterization carries vertex /
                        // tessellation / geometry stages, fragment carries the
                        // fragment stage. All fixed-function state stays valid
                        // for every subset; library creation ignores subsets
                        // not included in the flags.
                        std::vector<VkPipelineShaderStageCreateInfo> subsetStages;
                        if (flags &
                            GraphicsPipelineLibrary::kPreRasterizationShaders) {
                            for (uint32_t s = 0; s < pipelineInfo.stageCount;
                                 ++s) {
                                const VkShaderStageFlagBits stage =
                                    pipelineInfo.pStages[s].stage;
                                if (stage == VK_SHADER_STAGE_VERTEX_BIT ||
                                    stage ==
                                        VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT ||
                                    stage ==
                                        VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT ||
                                    stage == VK_SHADER_STAGE_GEOMETRY_BIT) {
                                    subsetStages.push_back(
                                        pipelineInfo.pStages[s]);
                                }
                            }
                        } else if (flags &
                                   GraphicsPipelineLibrary::kFragmentShader) {
                            for (uint32_t s = 0; s < pipelineInfo.stageCount;
                                 ++s) {
                                if (pipelineInfo.pStages[s].stage ==
                                    VK_SHADER_STAGE_FRAGMENT_BIT) {
                                    subsetStages.push_back(
                                        pipelineInfo.pStages[s]);
                                }
                            }
                        }
                        partial.stageCount =
                            static_cast<uint32_t>(subsetStages.size());
                        partial.pStages = subsetStages.empty()
                                              ? nullptr
                                              : subsetStages.data();
                        partial.layout =
                            (flags & (GraphicsPipelineLibrary::
                                          kPreRasterizationShaders |
                                      GraphicsPipelineLibrary::
                                          kFragmentShader))
                                ? pipelineInfo.layout
                                : VK_NULL_HANDLE;
                        VkGraphicsPipelineLibraryCreateInfoEXT libraryInfo{};
                        libraryInfo.sType =
                            VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_LIBRARY_CREATE_INFO_EXT;
                        libraryInfo.flags =
                            static_cast<VkGraphicsPipelineLibraryFlagsEXT>(flags);
                        libraryInfo.pNext = pipelineInfo.pNext;
                        partial.pNext = &libraryInfo;
                        VkPipeline component = VK_NULL_HANDLE;
                        if (vkCreateGraphicsPipelines(device, pipelineCache, 1,
                                                      &partial, nullptr,
                                                      &component) != VK_SUCCESS) {
                            return VK_NULL_HANDLE;
                        }
                        resources.addPipeline(
                            component,
                            "VulkanApp: graphicsPipelineLibraryComponent");
                        return component;
                    });
            };
            VkPipeline vertexInput = createComponent(
                GraphicsPipelineLibrary::kVertexInputInterface);
            VkPipeline preRaster = createComponent(
                GraphicsPipelineLibrary::kPreRasterizationShaders);
            VkPipeline fragment = createComponent(
                GraphicsPipelineLibrary::kFragmentShader);
            VkPipeline fragmentOutput = createComponent(
                GraphicsPipelineLibrary::kFragmentOutputInterface);
            if (vertexInput != VK_NULL_HANDLE && preRaster != VK_NULL_HANDLE &&
                fragment != VK_NULL_HANDLE &&
                fragmentOutput != VK_NULL_HANDLE) {
                VkPipeline libraryHandles[4] = {vertexInput, preRaster, fragment,
                                                fragmentOutput};
                VkPipelineLibraryCreateInfoKHR linkInfo{};
                linkInfo.sType =
                    VK_STRUCTURE_TYPE_PIPELINE_LIBRARY_CREATE_INFO_KHR;
                linkInfo.libraryCount = 4;
                linkInfo.pLibraries = libraryHandles;
                linkInfo.pNext = &pipelineRenderingInfo;
                VkGraphicsPipelineCreateInfo linkCreate{};
                linkCreate.sType =
                    VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
                linkCreate.pNext = &linkInfo;
                linkCreate.layout = pipelineInfo.layout;
                bool linked = false;
                VkPipeline linkedPipeline = libraries.linkComponents(
                    {vertexInput, preRaster, fragment, fragmentOutput},
                    [&]() -> VkPipeline {
                        VkPipeline linkedOut = VK_NULL_HANDLE;
                        if (vkCreateGraphicsPipelines(
                                device, pipelineCache, 1, &linkCreate, nullptr,
                                &linkedOut) != VK_SUCCESS) {
                            return VK_NULL_HANDLE;
                        }
                        return linkedOut;
                    },
                    &linked);
                if (linked && linkedPipeline != VK_NULL_HANDLE) {
                    *out = linkedPipeline;
                    result = VK_SUCCESS;
                    created = true;
                }
            }
            if (!created) {
                libraries.noteFallback();
            }
        }
        if (!created) {
            result = vkCreateGraphicsPipelines(
                device, pipelineCache, 1, &pipelineInfo, nullptr, out);
            if (result != VK_SUCCESS && binaryChainAttached) {
                // Stored binary was incompatible with this driver/cache state:
                // drop it and retry conventional creation once.
                releaseRestoredBinaries();
                result = vkCreateGraphicsPipelines(
                    device, pipelineCache, 1, &pipelineInfo, nullptr, out);
            }
        }
        releaseRestoredBinaries();
        if (result == VK_SUCCESS && *out != VK_NULL_HANDLE) {
            resources.addPipeline(*out, "VulkanApp: graphicsPipeline");
            {
                std::lock_guard<std::mutex> lk(m_registeredPipelinesMutex);
                registeredPipelines.push_back(*out);
            }
            if (pipelineBinaryCache_ && pipelineBinaryCache_->available()) {
                PipelineBinaryCache::Blob blob;
                if (pipelineBinaryCache_->extract(*out, blob) &&
                    pipelineBinaryCache_->store(pipelineKey, blob)) {
                    pipelineManager_->notePipelineBinaryStored();
                }
            }
            std::cout << "graphics pipeline created\n";
        }
        return result;
    };
    graphicsPipeline = pipelineManager_->getOrCreateGraphics(
        desc, pl, createGraphics, nullptr, &error);
    releaseRestoredBinaries();
    if (graphicsPipeline == VK_NULL_HANDLE) {
        if (existingLayout == VK_NULL_HANDLE) releasePipelineLayout(pl);
        throw std::runtime_error("failed to create graphics pipeline!");
    }
    return {graphicsPipeline, pl};
}

std::pair<VkPipeline, VkPipelineLayout> VulkanApp::createGraphicsPipeline(
    std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
    const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
    const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
    const std::vector<VkDescriptorSetLayout>& setLayouts,
    const VkPushConstantRange* pushConstantRange,
    const GraphicsPipelineConfig& config) {

    return createGraphicsPipeline(stages, bindingDescriptions, attributeDescriptions,
        setLayouts, pushConstantRange,
        config.polygonMode, config.cullMode, config.depthWriteEnable, config.colorWrite,
        config.depthCompareOp, config.topology, config.depthClampEnable,
        config.colorFormats, config.depthFormat, config.noColorAttachment,
        config.depthBiasEnable, config.frontFace,
        config.depthTestEnable,
        config.blendEnable, VK_NULL_HANDLE,
        config.blendSrcColorFactor, config.blendDstColorFactor,
        config.blendSrcAlphaFactor, config.blendDstAlphaFactor);
}

VkPipeline VulkanApp::createGraphicsPipelineWithLayout(
    std::initializer_list<VkPipelineShaderStageCreateInfo> stages,
    const std::vector<VkVertexInputBindingDescription>& bindingDescriptions,
    const std::vector<VkVertexInputAttributeDescription>& attributeDescriptions,
    const std::vector<VkDescriptorSetLayout>& setLayouts,
    const VkPushConstantRange* pushConstantRange,
    const GraphicsPipelineConfig& config,
    VkPipelineLayout layout) {

    return createGraphicsPipeline(stages, bindingDescriptions, attributeDescriptions,
        setLayouts, pushConstantRange,
        config.polygonMode, config.cullMode, config.depthWriteEnable, config.colorWrite,
        config.depthCompareOp, config.topology, config.depthClampEnable,
        config.colorFormats, config.depthFormat, config.noColorAttachment,
        config.depthBiasEnable, config.frontFace,
        config.depthTestEnable,
        config.blendEnable,
        layout,
        config.blendSrcColorFactor, config.blendDstColorFactor,
        config.blendSrcAlphaFactor, config.blendDstAlphaFactor).first;
}

Buffer VulkanApp::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties, bool zeroInit) {
    Buffer buffer;
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    // Every buffer is zero-initialized (see below): host-visible on the CPU,
    // device-local via vkCmdFillBuffer, which requires TRANSFER_DST.
    bufferInfo.usage = (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
                           ? usage
                           : (usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT);
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocCI{};
    allocCI.usage = VMA_MEMORY_USAGE_AUTO;
    if (properties & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {
        allocCI.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT
                      | VMA_ALLOCATION_CREATE_MAPPED_BIT;
    }
    if (properties & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)
        allocCI.preferredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;

    VmaAllocation allocation;
    VmaAllocationInfo allocInfo;
    if (vmaCreateBuffer(vma.allocator, &bufferInfo, &allocCI, &buffer.buffer, &allocation, &allocInfo) != VK_SUCCESS)
        throw std::runtime_error("failed to create buffer with VMA!");

    buffer.allocation = allocation;
    buffer.mappedData = allocInfo.pMappedData;
    buffer.memory = allocInfo.deviceMemory;
    noteBufferSize(buffer.buffer, size);

    // No garbage may ever be renderable: zero the full range now.
    // Host-visible: memset the persistent mapping. Device-local: synchronous
    // GPU fill (the single-time submit waits), so the buffer is guaranteed
    // zeroed before this function returns and before any later async upload.
    // zeroInit=false skips this for callers that fully overwrite the buffer
    // before first use (e.g. createDeviceLocalBufferAsync) — avoids the extra
    // GPU submit per buffer on streaming paths.
    if (zeroInit && size > 0) {
        if (buffer.mappedData) {
            memset(buffer.mappedData, 0, static_cast<size_t>(size));
        } else {
            runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd) {
                vkCmdFillBuffer(cmd, buffer.buffer, 0, size, 0);
            });
        }
    }

    resources.addBufferVma(buffer.buffer, allocation, "VulkanApp: buffer.buffer");
    return buffer;
}



void VulkanApp::destroyBuffer(Buffer& buf) {
    forgetBufferSize(buf.buffer);
    if (buf.allocation && vma.allocator) {
        resources.removeBuffer(buf.buffer);
        vmaDestroyBuffer(vma.allocator, buf.buffer, buf.allocation);
    } else {
        if (buf.buffer != VK_NULL_HANDLE) {
            resources.removeBuffer(buf.buffer);
            vkDestroyBuffer(device, buf.buffer, nullptr);
        }
        if (buf.memory != VK_NULL_HANDLE) {
            resources.removeDeviceMemory(buf.memory);
            vkFreeMemory(device, buf.memory, nullptr);
        }
    }
    buf = {};
}

void VulkanApp::updateUniformBuffer(Buffer &uniform, void *data, size_t dataSize) {
    // Defensive: ensure memory is valid before mapping
    memcpy(uniform.mappedData, data, dataSize);
}

Buffer VulkanApp::createVertexBuffer(const std::vector<Vertex> &vertices) {
    VkDeviceSize bufferSize = sizeof(vertices[0]) * vertices.size();
    
    // Create staging buffer (host-visible) to transfer data to GPU
    Buffer stagingBuffer = createBuffer(bufferSize, 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    
    memcpy(stagingBuffer.mappedData, vertices.data(), (size_t)bufferSize);
    
    // Create device-local vertex buffer for fast GPU access
    Buffer vertexBuffer = createBuffer(bufferSize, 
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    
    // Copy from staging to device-local buffer on transfer queue
    runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd){
        VkBufferCopy copyRegion{};
        copyRegion.size = bufferSize;
        vkCmdCopyBuffer(cmd, stagingBuffer.buffer, vertexBuffer.buffer, 1, &copyRegion);
    });
    
    // Transfer completed synchronously; destroy staging resources now.
    destroyBuffer(stagingBuffer);
    
    return vertexBuffer;
}

std::vector<MemoryHeapBudget> VulkanApp::getMemoryBudgets() const {
    m_memoryBudgetScratch.clear();
    if (!physicalDevice) return m_memoryBudgetScratch;

    // Chain VkPhysicalDeviceMemoryBudgetPropertiesEXT into VkPhysicalDeviceMemoryProperties2
    VkPhysicalDeviceMemoryBudgetPropertiesEXT budgetProps{};
    budgetProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;

    VkPhysicalDeviceMemoryProperties2 memProps2{};
    memProps2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
    memProps2.pNext = &budgetProps;

    vkGetPhysicalDeviceMemoryProperties2(physicalDevice, &memProps2);

    for (uint32_t i = 0; i < memProps2.memoryProperties.memoryHeapCount; ++i) {
        MemoryHeapBudget hb{};
        hb.flags  = memProps2.memoryProperties.memoryHeaps[i].flags;
        hb.size   = memProps2.memoryProperties.memoryHeaps[i].size;
        hb.usage  = budgetProps.heapUsage[i];
        hb.budget = budgetProps.heapBudget[i];
        m_memoryBudgetScratch.push_back(hb);
    }
    return m_memoryBudgetScratch;
}

Buffer VulkanApp::createIndexBuffer(const std::vector<uint> &indices) {
    VkDeviceSize bufferSize = sizeof(indices[0]) * indices.size();
    
    // Create staging buffer (host-visible) to transfer data to GPU
    Buffer stagingBuffer = createBuffer(bufferSize, 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    
    memcpy(stagingBuffer.mappedData, indices.data(), (size_t)bufferSize);
    
    // Create device-local index buffer for fast GPU access
    Buffer indexBuffer = createBuffer(bufferSize, 
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    
    // Copy from staging to device-local buffer on transfer queue
    runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd){
        VkBufferCopy copyRegion{};
        copyRegion.size = bufferSize;
        vkCmdCopyBuffer(cmd, stagingBuffer.buffer, indexBuffer.buffer, 1, &copyRegion);
    });
    
    // Transfer completed synchronously; destroy staging resources now.
    destroyBuffer(stagingBuffer);
    
    return indexBuffer;
}

Buffer VulkanApp::createDeviceLocalBuffer(const void* data, VkDeviceSize size, VkBufferUsageFlags usage) {
    // Create staging buffer (host-visible) to transfer data to GPU
    Buffer stagingBuffer = createBuffer(size, 
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT, 
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    
    memcpy(stagingBuffer.mappedData, data, (size_t)size);
    
    // Create device-local buffer for fast GPU access
    Buffer gpuBuffer = createBuffer(size, 
        VK_BUFFER_USAGE_TRANSFER_DST_BIT | usage, 
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    
    // Copy from staging to device-local buffer, then insert a pipeline barrier
    // so that subsequent shader/compute reads see the transferred data.
    runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd){
        VkBufferCopy copyRegion{};
        copyRegion.size = size;
        vkCmdCopyBuffer(cmd, stagingBuffer.buffer, gpuBuffer.buffer, 1, &copyRegion);

        VkBufferMemoryBarrier2 bufBarrier{};
        bufBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        bufBarrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        bufBarrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        bufBarrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
        bufBarrier.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT | VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
        bufBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bufBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        bufBarrier.buffer = gpuBuffer.buffer;
        bufBarrier.size = VK_WHOLE_SIZE;

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.bufferMemoryBarrierCount = 1;
        depInfo.pBufferMemoryBarriers = &bufBarrier;
        vkCmdPipelineBarrier2(cmd, &depInfo);
    });
    
    // Transfer completed synchronously; destroy staging resources now.
    destroyBuffer(stagingBuffer);
    
    return gpuBuffer;
}

void VulkanApp::registerDescriptorSetLayout(VkDescriptorSetLayout layout, const char* name) {
    resources.addDescriptorSetLayout(layout, name);
}

VulkanApp::~VulkanApp() = default;

void VulkanApp::drawFrame() {
    if (!firstFrameMilestoneLogged_.exchange(true)) {
        logStartupMilestone("first_frame_start");
    }
    if (scenePipelinesReady_.load(std::memory_order_acquire) &&
        !firstSceneFrameLogged_.exchange(true)) {
        logStartupMilestone("first_scene_frame_start");
    }
    // Frame GPU-time probe: report any frame that took >100 ms of wall time so
    // amdgpu-watchdog-scale frames (>2 s GPU time per submission) are visible.
    struct FrameProbe {
        double t0;
        bool timedOut = false;
        FrameProbe() : t0(glfwGetTime()) {}
        ~FrameProbe() {
            const double ms = (glfwGetTime() - t0) * 1000.0;
            // T12: the acquire timeout is an abnormal event and always prints.
            // A >100 ms frame is routine during load/shader compile, so the
            // benchmark (VULKAN_BENCH_REPORT) keeps every line for its hitch
            // record while ordinary runs are limited to one line per second.
            static const bool benchReport =
                std::getenv("VULKAN_BENCH_REPORT") != nullptr;
            static double lastPrintTime = -1.0e9;
            if (timedOut) {
                std::cout << "[frame] acquire-timeout " << ms << " ms\n";
            } else if (ms > 100.0) {
                const double now = glfwGetTime();
                if (benchReport || now - lastPrintTime >= 1.0) {
                    lastPrintTime = now;
                    std::cout << "[frame] " << ms << " ms\n";
                }
            }
        }
    } frameProbe;
    // Absolute draw-frame index used to group queue-timeline segments per frame.
    frameCounter_.fetch_add(1, std::memory_order_relaxed);
    // Reset the per-frame vkCmdPipelineBarrier2 counter (see BarrierStats;
    // report at the end of this function when VULKAN_BARRIER_STATS=1).
    RendererUtils::BarrierStats::beginFrame();
    const uint32_t maxFrames = static_cast<uint32_t>(inFlightFences.size());
    uint32_t imageIndex;

    // Use the current CPU frame index as the semaphore index so the
    // acquire semaphore and submit wait semaphore are aligned per-frame.
    uint32_t semaphoreIndex = currentFrame;

    // Wait for the oldest in-flight frame using the frame timeline semaphore.
    // This limits outstanding frames to MAX_FRAMES_IN_FLIGHT and enables finer
    // CPU↔GPU overlap vs. binary fences — intermediate signal points can be
    // added later (e.g., after shadow pass) to reduce stalls on queue bubbles.
    {
        uint64_t counter = frameTimelineValue.load();
        uint64_t targetValue = (counter >= maxFrames)
            ? (counter - maxFrames + 1)
            : 0;
        if (targetValue > 0) {
            VkSemaphoreWaitInfo waitInfo{};
            waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
            waitInfo.semaphoreCount = 1;
            waitInfo.pSemaphores = &frameTimeline;
            waitInfo.pValues = &targetValue;
            // Snapshot the GPU-side counter so a timeout can distinguish a slow
            // but healthy GPU (the counter keeps advancing) from a genuinely
            // stale timeline (the counter never reaches the target).
            uint64_t observedBefore = 0;
            const VkResult counterResult =
                vkGetSemaphoreCounterValue(device, frameTimeline, &observedBefore);
            // Bounded wait: the reliable throttle is the binary in-flight fence
            // below. On some drivers (RADV) the frame timeline can report stale
            // values, so an infinite wait deadlocks the whole app. Cap it and
            // proceed on timeout instead of blocking forever.
            const double waitStart = glfwGetTime();
            VkResult r = vkWaitSemaphores(device, &waitInfo, 250'000'000ULL);
            if (r == VK_ERROR_DEVICE_LOST) return;
            if (r == VK_SUCCESS) {
                lastObservedFrameTimeline_ =
                    std::max(lastObservedFrameTimeline_, targetValue);
                lastFrameTimelineProgressTime_ = glfwGetTime();
            } else if (r == VK_TIMEOUT) {
                uint64_t observedAfter = observedBefore;
                const bool haveCounter = counterResult == VK_SUCCESS &&
                    vkGetSemaphoreCounterValue(device, frameTimeline, &observedAfter) == VK_SUCCESS;
                // A 250 ms timeout is normal on a heavy frame. Treat the
                // timeline as stalled only when the GPU value has not moved
                // for a full 2 s window across frames; the binary frame-slot
                // fence below remains the authoritative CPU throttle.
                const double now = glfwGetTime();
                if (haveCounter && observedAfter != lastObservedFrameTimeline_) {
                    lastObservedFrameTimeline_ = observedAfter;
                    lastFrameTimelineProgressTime_ = now;
                } else if (lastFrameTimelineProgressTime_ == 0.0) {
                    lastFrameTimelineProgressTime_ = now;
                }
                if (haveCounter &&
                    now - lastFrameTimelineProgressTime_ >= 2.0) {
                    // Genuinely stale ring: dump recent submissions and (via
                    // the stall hook) partial query timestamps. Rate limit so
                    // a persistent stall cannot flood the log.
                    static double lastStallDumpTime = -1.0e9;
                    if (now - lastStallDumpTime >= 5.0) {
                        lastStallDumpTime = now;
                        std::cerr << "[" << wallClockNow()
                                  << "] [VulkanApp] WARNING: frameTimeline vkWaitSemaphores timed out"
                                     " (stale timeline: GPU value " << observedAfter
                                  << " < target " << targetValue << ") — proceeding to avoid deadlock\n";
                        SubmissionTracker::dump();
                        if (onFrameStall) onFrameStall(currentFrame);
                    }
                }
                (void)waitStart;
            } else if (r != VK_SUCCESS) {
                std::cerr << "vkWaitSemaphores (frameTimeline) failed: " << r << std::endl;
                return;
            }
        }
    }

    // Process any completed async generation submissions and free their command buffers/fences/semaphores
    // and run deferred-destroy callbacks. Must run BEFORE the frame-slot fence wait below so that the
    // fence check in processPendingCommandBuffers() sees ALL fences in their signaled state and does not
    // skip the current frame slot — this eliminates the stale-timeline semaphore race.
    processPendingCommandBuffers();

    // Frame-in-flight throttling: wait for the PREVIOUS fence submitted for this
    // slot BEFORE vkAcquireNextImageKHR. This is the reliable signal on all drivers
    // (unlike the timeline counter, which can report stale values). We never reset
    // the fence — it is destroyed once signaled (see the submit below) — so we avoid
    // VUID-vkResetFences-pFences-01123. Crucially, this wait must precede the acquire:
    // the acquire semaphore for this slot (imageAvailableSemaphores[semaphoreIndex]) is
    // only freed once the previous slot submission that waits on it completes. Waiting
    // here guarantees the semaphore has no pending operations, satisfying
    // VUID-vkAcquireNextImageKHR-semaphore-01779.
    VkFence prevFrameFence = VK_NULL_HANDLE;
    {
        // The deferred-destroy callback clears this slot from a worker's pump,
        // so the slot read must be under the same mutex.
        std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
        prevFrameFence = inFlightFences[currentFrame];
    }
    if (prevFrameFence != VK_NULL_HANDLE) {
        double waitT0 = glfwGetTime();
        // waitTrackedFence tolerates the pump destroying this fence after the
        // handle was captured: it re-checks tracking under m_submissionMutex on
        // every poll, so a signaled-then-freed fence counts as complete.
        VkResult waitForFenceResult = waitTrackedFence(prevFrameFence);
        double waitMs = (glfwGetTime() - waitT0) * 1000.0;
        if (waitMs > 500.0) {
            // The ring has been busy for >0.5s on this frame slot. During the
            // world-load window this is the amdgpu watchdog signature; dump the
            // submission ring and, via onFrameStall, the partial per-pass query
            // timestamps of the stuck frame to attribute the hang to a pass.
            // std::cerr: unbuffered, so the dump survives watchdog kills that
            // drop the buffered stdout tail.
            std::cerr << "[" << wallClockNow() << "] [frame] frame-slot fence wait " << waitMs << " ms\n";
            SubmissionTracker::dump();
            if (onFrameStall) onFrameStall(currentFrame);
        }
        if (waitForFenceResult == VK_ERROR_DEVICE_LOST) return;
        if (waitForFenceResult != VK_SUCCESS) {
            std::cerr << "vkWaitForFences (frame slot) failed: " << waitForFenceResult << std::endl;
            return;
        }
    }

    // Acquire next image using per-image semaphore.  Use a finite timeout so
    // the application does not hang when the window is minimised (the
    // presentation engine may never signal in that case).
    constexpr uint64_t kAcquireTimeoutNs = 1'000'000'000ULL; // 1 s
    VkResult r = vkAcquireNextImageKHR(device, swapchain, kAcquireTimeoutNs, imageAvailableSemaphores[semaphoreIndex], VK_NULL_HANDLE, &imageIndex);
    if (r == VK_TIMEOUT) {
        frameProbe.timedOut = true;
        return;
    } else if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        // During bring-up the swapchain is recreated after setup, so async boot
        // stages never observe renderer targets being torn down mid-init.
        if (isLoading) { framebufferResized = true; return; }
        recreateSwapchain();
        return;
    } else if (r == VK_ERROR_DEVICE_LOST) {
        return;
    } else if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR) {
        std::cerr << "vkAcquireNextImageKHR failed: " << r << std::endl;
        return;
    }

    // Track if a previous frame is using this image, for GPU-side timeline wait.
    // The CPU throttling is handled by the frame-slot fence above. This GPU-side
    // wait gives the validation layer a visible semaphore dependency chain from
    // the previous frame's present through to this frame's write, preventing
    // false SYNC-HAZARD-WRITE-AFTER-PRESENT detections.
    uint64_t imageWaitValue = 0;
    bool needImageWait = false;
    {
        uint64_t nextVal = frameTimelineValue.load() + 1;
        if (imagesInFlight.size() > imageIndex &&
            imagesInFlight[imageIndex] != 0 &&
            imagesInFlight[imageIndex] != nextVal) {
            imageWaitValue = imagesInFlight[imageIndex];
            needImageWait = true;
        }
        if (imagesInFlight.size() > imageIndex) imagesInFlight[imageIndex] = nextVal;
    }

    // Record authoritative tracked layout for the acquired swapchain image.
    // The acquire operation yields the image in PRESENT_SRC_KHR for use
    // by the renderer. Populate the tracked map so preApply can see the
    // correct layout and avoid validation mismatches.
    {
        std::lock_guard<std::mutex> lk(imageLayoutMutex);
        uint64_t key = ((uint64_t)(uintptr_t)swapchainImages[imageIndex] << 32) | (uint64_t)0;
        imageLayerLayouts[key] = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    }

    // Create a fresh fence for this frame submission. It is destroyed (never
    // reset) once its GPU work completes, eliminating the reset-while-in-use race.
    VkFence frameFence = VK_NULL_HANDLE;
    {
        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = 0;
        if (vkCreateFence(device, &fenceInfo, nullptr, &frameFence) != VK_SUCCESS) {
            std::cerr << "failed to create frame fence" << std::endl;
            return;
        }
        resources.addFence(frameFence, "VulkanApp: frameFence");
    }
    // compute deltaTime for this frame
    double frameNow = glfwGetTime();
    float deltaTime = 0.0f;
    if (lastFrameTime > 0.0) deltaTime = static_cast<float>(frameNow - lastFrameTime);
    lastFrameTime = frameNow;
    if (!isLoading) {
        update(deltaTime);
    } else {
        updateBoot(deltaTime);
    }

    // ImGui new frame (backend)
    ImGui_ImplVulkan_NewFrame();
    // VULKAN_HIDE_UI=1 makes MyApp::renderImGui() return immediately, so the
    // GLFW backend's per-frame input poll (mouse data/cursor, gamepad state)
    // has no consumer. Keep the ImGui frame contract (NewFrame/Render) but
    // skip that poll on hidden-UI benchmark/capture runs; seed the display
    // size the backend would otherwise write so NewFrame's DisplaySize assert
    // still holds. T12.
    static const bool hideUiInput = std::getenv("VULKAN_HIDE_UI") != nullptr;
    if (!hideUiInput) {
        ImGui_ImplGlfw_NewFrame();
    } else {
        ImGuiIO& io = ImGui::GetIO();
        io.DisplaySize = ImVec2(static_cast<float>(getWidth()),
                                static_cast<float>(getHeight()));
        io.DisplayFramebufferScale = ImVec2(1.0f, 1.0f);
    }
    ImGui::NewFrame();

    if (isLoading) {
        // S1: the full app UI is available as soon as its panels exist; until
        // then the minimal boot panel is drawn. The scene hooks stay disabled
        // until setup completes.
        if (uiReady) {
            renderImGui();
        } else {
            renderBootUi();
        }
    } else {
        // call into the derived app to build the UI
        renderImGui();
    }

    // Exit screenshot: the close flag was set by GLFW (window X), by update()
    // (ESC) or by the Exit menu during renderImGui() above. Checked last so all
    // close paths are covered, but still before command recording so this final
    // frame can copy the swapchain image for cleanup() to save.
    if (!screenshotRequested && glfwWindowShouldClose(window)) {
        requestExitScreenshot();
    }

    // Agent frame capture (GET /render): a web thread queued the request and
    // waits on frameCaptureCv_. Pick it up for THIS frame, after update(), so
    // a camera/fov command applied in the same tick is what gets captured.
    // The exit screenshot owns the final frame; never run both.
    if (!glfwWindowShouldClose(window)) {
        beginFrameCapture();
    }

    // Wait on the semaphore used for this acquire (indexed by semaphoreIndex).
    // Reused across frames (drawFrame runs on the main thread only); clear()
    // retains capacity so the per-frame push_backs below stop allocating after
    // the first frame (or when the wait list grows).
    static std::vector<VkSemaphoreSubmitInfo> waitSemaphoreInfos;
    waitSemaphoreInfos.clear();

    VkSemaphoreSubmitInfo initialWait{};
    initialWait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    initialWait.semaphore = imageAvailableSemaphores[semaphoreIndex];
    initialWait.value = 0;
    // Include COLOR_ATTACHMENT_OUTPUT and EARLY_FRAGMENT_TESTS so the
    // validation layer's syncval tracker sees that swapchain writes are
    // explicitly gated by the acquire semaphore, suppressing false
    // WRITE_AFTER_PRESENT detections.
    initialWait.stageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT |
                            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;
    initialWait.deviceIndex = 0;
    waitSemaphoreInfos.push_back(initialWait);

    // Pull extra semaphores signaled by async generation submissions (if any).
    // Reused across frames (same main-thread-only rationale as above).
    static std::vector<std::pair<VkSemaphore, VkPipelineStageFlags2>> consumedExtraWaits;
    consumedExtraWaits.clear();
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        if (!m_extraWaitSemaphores.empty()) {
            // Detach the pending extra waits from the member list. They are
            // consumed as wait points by THIS submit below; if this frame then
            // bails out before submitting (abortFrameFence), they are pushed
            // back so a later submit (or the shutdown sweep) still consumes
            // their signal before destruction (VUID-vkDestroySemaphore-semaphore-05149).
            consumedExtraWaits = std::move(m_extraWaitSemaphores);
            m_extraWaitSemaphores.clear();
        }
        for (auto &e : consumedExtraWaits) {
            VkSemaphoreSubmitInfo extraWait{};
            extraWait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
            extraWait.semaphore = e.first;
            extraWait.value = 0;
            extraWait.stageMask = e.second;
            extraWait.deviceIndex = 0;
            waitSemaphoreInfos.push_back(extraWait);
        }
        // These semaphores are consumed as wait points by THIS submit
        // (see the extraWait added above). When frameFence signals the GPU has
        // finished the submit, so the semaphores are no longer referenced and
        // safe to destroy. Defer the destruction on the binary fence rather
        // than polling vkGetSemaphoreCounterValue(frameTimeline): the validation
        // layer's timeline-semaphore state tracking (UNASSIGNED-VkSemaphore-state-timeout,
        // see KhronosGroup/Vulkan-ValidationLayers#4968 / #8461) spuriously
        // times out on that query, and the binary fence is the reliable,
        // validation-clean signal on all drivers.
        if (!consumedExtraWaits.empty()) {
            for (auto &e : consumedExtraWaits) {
                VkSemaphore s = e.first;
                deferDestroyUntilFence(frameFence, [this, s]() {
                    if (s != VK_NULL_HANDLE) {
                        resources.removeSemaphore(s);
                        vkDestroySemaphore(device, s, nullptr);
                    }
                });
            }
        }
    }

    // Pull persistent frame-graph timeline semaphores (one per producer, signaled
    // with the current frame value). The composite waits on each with that value.
    // These are NOT destroyed here: the semaphore is reusable across frames and its
    // value increments monotonically, so the wait point is consumed but the
    // semaphore persists until shutdown (resources tracks it for device teardown).
    static std::vector<std::pair<VkSemaphore, uint64_t>> consumedTimelineWaits;
    consumedTimelineWaits.clear();
    {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        if (!m_compositeTimelineWaits.empty()) {
            consumedTimelineWaits = std::move(m_compositeTimelineWaits);
            m_compositeTimelineWaits.clear();
        }
        for (auto &e : consumedTimelineWaits) {
            VkSemaphoreSubmitInfo extraWait{};
            extraWait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
            extraWait.semaphore = e.first;
            extraWait.value = e.second;
            // The composite's work (and downstream) is gated until the producer has
            // finished; waiting at all-commands completion is correct here.
            extraWait.stageMask = VK_PIPELINE_STAGE_2_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            extraWait.deviceIndex = 0;
            waitSemaphoreInfos.push_back(extraWait);
        }
    }

    // If recording or submission fails after the extra waits were consumed, this
    // frame will not submit its fresh fence. Undo the consumption: re-register
    // the extra semaphores (their signal operations may still be pending on the
    // GPU — destroying them now would violate VUID-vkDestroySemaphore-semaphore-05149),
    // drop the deferred destroys gated on the never-submitted fence, destroy the
    // fence itself, and null the frame slot so the next frame does not wait on a
    // fence that will never signal (shutdown hang).
    auto abortFrameFence = [&]() {
        std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
        for (auto &e : consumedExtraWaits) {
            if (e.first != VK_NULL_HANDLE) m_extraWaitSemaphores.push_back(e);
        }
        consumedExtraWaits.clear();
        // Restore any consumed persistent timeline waits so a later submit (or the
        // shutdown sweep) still waits on the producer's frame value before teardown.
        for (auto &e : consumedTimelineWaits) {
            if (e.first != VK_NULL_HANDLE) m_compositeTimelineWaits.push_back(e);
        }
        consumedTimelineWaits.clear();
        for (auto it = m_deferredDestroys.begin(); it != m_deferredDestroys.end();) {
            if (it->first == frameFence) it = m_deferredDestroys.erase(it);
            else ++it;
        }
        if (resources.find((uintptr_t)frameFence).has_value()) {
            resources.removeFence(frameFence);
            destroyFence(device, frameFence);
        }
        // The previous fence for this slot (if any) was already waited on above
        // and is released by its own deferred callback; clearing the slot only
        // drops the (never-submitted) fence handle and the stale reference.
        inFlightFences[currentFrame] = VK_NULL_HANDLE;

        // A failed frame never fills the readback buffer: release it and wake
        // the waiting web thread instead of letting it time out.
        failFrameCaptureForCurrentFrame("frame submission aborted");
    };

    // GPU-side timeline wait: if a previous frame is still using this swapchain
    // image, wait for its frameTimeline value before writing.  This provides a
    // visible semaphore dependency chain to the validation layer, suppressing
    // false SYNC-HAZARD-WRITE-AFTER-PRESENT detections across frames.
    if (needImageWait) {
        VkSemaphoreSubmitInfo imgWait{};
        imgWait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
        imgWait.semaphore = frameTimeline;
        imgWait.value = imageWaitValue;
        imgWait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT |
                            VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT;
        imgWait.deviceIndex = 0;
        waitSemaphoreInfos.push_back(imgWait);
    }

    // Signal semaphore indexed by swapchain image (binary, for presentation engine)
    // and the frame timeline semaphore (for CPU frame pacing).
    uint64_t nextTimelineValue = frameTimelineValue.load() + 1;
    VkSemaphore signalSemaphores[] = { renderFinishedSemaphores[imageIndex], frameTimeline };

    VkSemaphoreSubmitInfo signalSemaphoreInfos[2] = {};
    signalSemaphoreInfos[0].sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signalSemaphoreInfos[0].semaphore = renderFinishedSemaphores[imageIndex];
    signalSemaphoreInfos[0].value = 0;
    signalSemaphoreInfos[0].stageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
    signalSemaphoreInfos[0].deviceIndex = 0;
    signalSemaphoreInfos[1].sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signalSemaphoreInfos[1].semaphore = frameTimeline;
    signalSemaphoreInfos[1].value = nextTimelineValue;
    signalSemaphoreInfos[1].stageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
    signalSemaphoreInfos[1].deviceIndex = 0;

    VkSubmitInfo2 submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submitInfo.waitSemaphoreInfoCount = static_cast<uint32_t>(waitSemaphoreInfos.size());
    submitInfo.pWaitSemaphoreInfos = waitSemaphoreInfos.data();
    submitInfo.signalSemaphoreInfoCount = 2;
    submitInfo.pSignalSemaphoreInfos = signalSemaphoreInfos;

    // Debug: check commandBuffers size and imageIndex
    if (imageIndex >= commandBuffers.size()) {
        std::cerr << "[FATAL] imageIndex out of bounds for commandBuffers!" << std::endl;
        abort();
    }
    VkCommandBuffer &commandBuffer = commandBuffers[imageIndex];
    if (commandBuffer == VK_NULL_HANDLE) {
        std::cerr << "[FATAL] commandBuffer is VK_NULL_HANDLE!" << std::endl;
        abort();
    }
    // reset the per-frame command pool (and implicitly the command buffer) for this frame
    VkResult resetCmdResult;
    {
        // Acquire getQueueSubmitMutex(graphicsQueue) first to match the lock ordering used by endSingleTimeCommands()
        std::lock_guard<std::mutex> lockQ(getQueueSubmitMutex(graphicsQueue));
        std::lock_guard<std::mutex> lockC(commandPoolMutex);
        resetCmdResult = vkResetCommandPool(device, frameCommandPools[imageIndex], 0);
    }
    if (resetCmdResult == VK_ERROR_DEVICE_LOST) {
        abortFrameFence();
        return;
    } else if (resetCmdResult != VK_SUCCESS) {
        std::cerr << "vkResetCommandPool failed: " << resetCmdResult << std::endl;
        abortFrameFence();
        return;
    }

    // Begin recording commands
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VkResult beginCmdResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (beginCmdResult != VK_SUCCESS) {
        std::cerr << "vkBeginCommandBuffer failed: " << beginCmdResult << std::endl;
        abortFrameFence();
        return;
    }

    // Only run scene hooks when the app is fully set up. The app hooks
    // (preRenderPass/draw) may throw (e.g. a device-lost mid-frame); the
    // consumed extra waits were detached from m_extraWaitSemaphores above but
    // are never waited on because this frame will not submit — restore them via
    // abortFrameFence() so teardown stays validation-clean
    // (VUID-vkDestroySemaphore-semaphore-05149), then rethrow.
    try {
    if (!isLoading) {
        // Hook for compute/barrier operations before render pass
        preRenderPass(commandBuffer);
    }

    // Transition swapchain image: UNDEFINED → COLOR_ATTACHMENT_OPTIMAL
    // The acquire semaphore provides the execution dependency (the semaphore
    // signals once the presentation engine has released the image).  We list
    // COLOR_ATTACHMENT_OUTPUT in the semaphore wait stage mask below so the
    // validation layer's syncval tracker sees the dependency chain and does
    // not flag a false WRITE_AFTER_PRESENT hazard.
    {
        VkImageMemoryBarrier2 colorBarrier{};
        colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        colorBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorBarrier.newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorBarrier.srcStageMask = VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT;
        colorBarrier.srcAccessMask = 0;
        colorBarrier.dstStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        // Allow READ as well as WRITE: the swapchain color attachment may be
        // LOADed by the render pass. Omitting READ triggers a READ_AFTER_WRITE
        // hazard in syncval if the pass loads.
        colorBarrier.dstAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        colorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        colorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        colorBarrier.image = swapchainImages[imageIndex];
        colorBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &colorBarrier;

        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
    }

    VkClearValue clearColor = isLoading ? VkClearValue{{{0.0f, 0.0f, 0.0f, 1.0f}}}
                                        : VkClearValue{{{0.0f, 0.0f, 0.0f, 0.0f}}};
    VkClearValue clearDepth{};
    clearDepth.depthStencil = {1.0f, 0};

    VkRenderingAttachmentInfo colorAttachmentInfo{};
    colorAttachmentInfo.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    colorAttachmentInfo.imageView = swapchainImageViews[imageIndex];
    colorAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    colorAttachmentInfo.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colorAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colorAttachmentInfo.clearValue = clearColor;

    VkRenderingAttachmentInfo depthAttachmentInfo{};
    depthAttachmentInfo.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
    depthAttachmentInfo.imageView = depthImageView;
    depthAttachmentInfo.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    depthAttachmentInfo.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachmentInfo.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachmentInfo.clearValue = clearDepth;

    VkRenderingInfo renderingInfo{};
    renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
    renderingInfo.renderArea.offset = {0, 0};
    renderingInfo.renderArea.extent = swapchainExtent;
    renderingInfo.layerCount = 1;
    renderingInfo.colorAttachmentCount = 1;
    renderingInfo.pColorAttachments = &colorAttachmentInfo;
    renderingInfo.pDepthAttachment = &depthAttachmentInfo;

    vkCmdBeginRendering(commandBuffer, &renderingInfo);

    ImGui::Render();
    // Agent captures are scene-only by default: skip recording the ImGui draw
    // list on the capture frame (the UI is still built, so widget state is not
    // disturbed).
    const bool captureHidesUi = frameCaptureActive_ && !frameCaptureIncludeUi_;
    if (!isLoading) {
        draw(commandBuffer);
    } else {
        ImDrawData* drawData = ImGui::GetDrawData();
        if (drawData && !captureHidesUi) {
            // Same dynamic-texture submit as the app path: serialize it.
            std::lock_guard<std::mutex> qlock(getQueueSubmitMutex(graphicsQueue));
            ImGui_ImplVulkan_RenderDrawData(drawData, commandBuffer);
        }
    }

    vkCmdEndRendering(commandBuffer);

    // Readback copies: the just-rendered swapchain image is in
    // COLOR_ATTACHMENT_OPTIMAL here. Transition it to TRANSFER_SRC_OPTIMAL
    // once (a barrier makes the render-pass writes visible to the copies), then
    // copy into the exit-screenshot buffer and/or the agent capture buffer.
    // The present transition below starts from TRANSFER_SRC_OPTIMAL when any
    // readback happened.
    const bool captureReadback = frameCaptureActive_;
    const bool anyReadback = screenshotRequested || captureReadback;
    if (anyReadback) {
        VkImageMemoryBarrier2 copyBarrier{};
        copyBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        copyBarrier.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        copyBarrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        copyBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        copyBarrier.srcAccessMask = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        copyBarrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        copyBarrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        copyBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        copyBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        copyBarrier.image = swapchainImages[imageIndex];
        copyBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

        VkDependencyInfo copyDepInfo{};
        copyDepInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        copyDepInfo.imageMemoryBarrierCount = 1;
        copyDepInfo.pImageMemoryBarriers = &copyBarrier;
        vkCmdPipelineBarrier2(commandBuffer, &copyDepInfo);

        VkBufferImageCopy copyRegion{};
        copyRegion.bufferOffset = 0;
        copyRegion.bufferRowLength = 0;
        copyRegion.bufferImageHeight = 0;
        copyRegion.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        copyRegion.imageOffset = { 0, 0, 0 };
        copyRegion.imageExtent = { swapchainExtent.width, swapchainExtent.height, 1 };
        if (screenshotRequested) {
            vkCmdCopyImageToBuffer(commandBuffer, swapchainImages[imageIndex],
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   screenshotBuffer.buffer, 1, &copyRegion);
        }
        if (captureReadback) {
            vkCmdCopyImageToBuffer(commandBuffer, swapchainImages[imageIndex],
                                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                                   frameCaptureBuffer_.buffer, 1, &copyRegion);
        }
    }

    // Transition swapchain image: COLOR_ATTACHMENT_OPTIMAL → PRESENT_SRC_KHR
    // (or TRANSFER_SRC_OPTIMAL → PRESENT_SRC_KHR when a readback copy above
    // read the image).
    {
        VkImageMemoryBarrier2 presentBarrier{};
        presentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
        presentBarrier.oldLayout = anyReadback ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL
                                               : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        presentBarrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        presentBarrier.srcStageMask = anyReadback ? VK_PIPELINE_STAGE_2_TRANSFER_BIT
                                                  : VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        presentBarrier.srcAccessMask = anyReadback ? VK_ACCESS_2_TRANSFER_READ_BIT
                                                   : VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
        presentBarrier.dstStageMask = VK_PIPELINE_STAGE_2_BOTTOM_OF_PIPE_BIT;
        presentBarrier.dstAccessMask = 0;
        presentBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        presentBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        presentBarrier.image = swapchainImages[imageIndex];
        presentBarrier.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };

        VkDependencyInfo depInfo{};
        depInfo.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depInfo.imageMemoryBarrierCount = 1;
        depInfo.pImageMemoryBarriers = &presentBarrier;

        vkCmdPipelineBarrier2(commandBuffer, &depInfo);
    }
    } catch (...) {
        abortFrameFence();
        throw;
    }

    // End recording commands
    VkResult endCmdResult = vkEndCommandBuffer(commandBuffer);
    if (endCmdResult != VK_SUCCESS) {
        std::cerr << "vkEndCommandBuffer failed: " << endCmdResult << std::endl;
        abortFrameFence();
        return;
    }

    VkCommandBufferSubmitInfo cmdBufInfo{};
    cmdBufInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmdBufInfo.commandBuffer = commandBuffer;
    submitInfo.commandBufferInfoCount = 1;
    submitInfo.pCommandBufferInfos = &cmdBufInfo;

    uint64_t submitId = 0;
    {
        // Serialize pre-apply and submission to ensure tracked layouts match
        // the submission order. Acquire `getQueueSubmitMutex(graphicsQueue)` first.
        std::lock_guard<std::mutex> lock(getQueueSubmitMutex(graphicsQueue));

        // Assign a submit id for this frame submission for diagnostics and
        // expose it via m_cmdSubmitMap so preApply/apply logging can show it.
        submitId = m_submitCounter.fetch_add(1);
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            m_cmdSubmitMap[commandBuffer] = submitId;
        }

        // Log submit details (verbose — disabled for production)
        SubmissionTracker::record("frame");

        // Promote pending layout updates for this submission so validation
        // sees populated layouts for affected subresources.
        preApplyPendingLayoutsBeforeSubmit(commandBuffer);

        r = submitWithFence(graphicsQueue, 1, &submitInfo, frameFence);
        if (r == VK_SUCCESS) {
            frameTimelineValue.store(nextTimelineValue);
            // The readback copies ride in this command buffer, so a successful
            // submit means the buffers will be filled.
            if (screenshotRequested) screenshotCopySubmitted = true;
            if (frameCaptureActive_) frameCaptureSubmitted_ = true;
        }
        // Track the live fence for this slot so the deferred-destroy gate and
        // waitForFrameFences() observe the correct in-flight state. Guarded by
        // m_submissionMutex because the deferred callback below clears the slot
        // from whichever thread pumps.
        {
            std::lock_guard<std::recursive_mutex> cmdlk(m_submissionMutex);
            inFlightFences[currentFrame] = frameFence;
        }
        // Register pending layout updates recorded into this frame's command
        // buffer so they are applied when the frame fence signals, then destroy
        // the (never-reset) fence. The slot pointer is cleared first so a later
        // reuse of this slot does not wait on / destroy an already-freed fence.
        deferDestroyUntilFence(frameFence, [this, frameFence, commandBuffer, slot = currentFrame]() {
            applyPendingLayoutUpdatesForCommandBuffer(commandBuffer);
            // Clear the slot and destroy the fence under m_submissionMutex so
            // this is atomic with waitTrackedFence's tracking check: a waiter
            // that captured this handle either polls it before this callback
            // runs, or sees it untracked and treats it as complete.
            std::lock_guard<std::recursive_mutex> lk(m_submissionMutex);
            if (inFlightFences[slot] == frameFence) inFlightFences[slot] = VK_NULL_HANDLE;
            if (resources.find((uintptr_t)frameFence).has_value()) {
                resources.removeFence(frameFence);
                destroyFence(device, frameFence);
            }
        });
    }
    if (r == VK_ERROR_DEVICE_LOST) {
        std::cerr << "[drawFrame] vkQueueSubmit2 returned VK_ERROR_DEVICE_LOST (submitId=" << submitId << ")" << std::endl;
        deviceLost.store(true);
        abortFrameFence();
        return;
    } else if (r != VK_SUCCESS) {
        std::cerr << "[drawFrame] vkQueueSubmit2 failed: " << r << " (submitId=" << submitId << ")" << std::endl;
        abortFrameFence();
        return;
    }

    // Semaphore cleanup is now handled by the binary-fence deferred-destroy
    // mechanism (see the m_extraWaitSemaphores handling above), so no
    // vkGetSemaphoreCounterValue polling is required here.

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;

    VkSwapchainKHR swapChains[] = { swapchain };
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;
    presentInfo.pImageIndices = &imageIndex;

    {
        std::lock_guard<std::mutex> lock(getQueueSubmitMutex(presentQueue));
        r = vkQueuePresentKHR(presentQueue, &presentInfo);
    }
    // Record a (zero-duration) timeline segment for the present queue so the
    // queue-usage slotted view can show present as a distinct row/event.
    recordQueueSegment(presentQueue, VK_NULL_HANDLE);

    // The readback copy is part of the frame submission. Wait for its fence
    // and hand the encoded image to the waiting web thread before any swapchain
    // recreation below (the copy buffer itself is independent of the swapchain).
    finishFrameCapture(frameFence);

    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR || framebufferResized) {
        framebufferResized = false;
        // Defer resize processing until setup completes (see the acquire path).
        if (isLoading) { framebufferResized = true; return; }
        recreateSwapchain();
        return;
    } else if (r == VK_ERROR_DEVICE_LOST) {
        return;
    } else if (r != VK_SUCCESS) {
        std::cerr << "vkQueuePresentKHR failed: " << r << std::endl;
        return;
    }

    // Process pending command buffers and deferred-destroy callbacks now that present is done
    processPendingCommandBuffers();

    // Hook for derived apps to run post-submit instrumentation (e.g., readback).
    // During bring-up the app may only be partially initialized; boot stages are
    // advanced from run(), so postSubmit() must not consume scene flags yet.
    if (!isLoading) postSubmit();

    // Per-frame barrier accounting: logs vkCmdPipelineBarrier2 calls recorded
    // this frame (target <20/frame). Enable with VULKAN_BARRIER_STATS=1.
    RendererUtils::BarrierStats::endFrameReport();

    // Advance to next CPU frame
    currentFrame = (currentFrame + 1) % MAX_FRAMES_IN_FLIGHT;
}

void VulkanApp::requestExitScreenshot() {
    if (screenshotRequested) return;
    if (!screenshotSupportsTransferSrc) {
        std::cerr << "[VulkanApp] exit screenshot skipped: surface does not support "
                     "VK_IMAGE_USAGE_TRANSFER_SRC_BIT on swapchain images\n";
        return;
    }
    const VkDeviceSize size = static_cast<VkDeviceSize>(swapchainExtent.width) *
                              static_cast<VkDeviceSize>(swapchainExtent.height) * 4;
    if (size == 0) return;
    try {
        // Host-visible readback target for vkCmdCopyImageToBuffer; zeroInit is
        // unnecessary since the copy overwrites every byte.
        screenshotBuffer = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, false);
    } catch (const std::exception &e) {
        std::cerr << "[VulkanApp] exit screenshot buffer creation failed: " << e.what() << "\n";
        return;
    }
    screenshotBufferSize = size;
    screenshotExtent = swapchainExtent;
    screenshotFormat = swapchainImageFormat;
    screenshotRequested = true;
}

void VulkanApp::writeExitScreenshot() {
    if (!screenshotRequested || screenshotBuffer.buffer == VK_NULL_HANDLE) return;
    screenshotRequested = false;
    if (!screenshotCopySubmitted) {
        // The capture frame aborted before submission, so the buffer holds no
        // image data (createBuffer was called with zeroInit=false).
        std::cerr << "[VulkanApp] exit screenshot skipped: capture frame was not submitted\n";
        destroyBuffer(screenshotBuffer);
        screenshotBufferSize = 0;
        return;
    }
    screenshotCopySubmitted = false;

    const uint32_t width = screenshotExtent.width;
    const uint32_t height = screenshotExtent.height;
    const uint8_t* src = static_cast<const uint8_t*>(screenshotBuffer.mappedData);
    if (src == nullptr) {
        std::cerr << "[VulkanApp] exit screenshot skipped: readback buffer is not mapped\n";
        destroyBuffer(screenshotBuffer);
        screenshotBufferSize = 0;
        return;
    }

    // The GPU wrote the buffer; make those writes visible to the CPU (the
    // allocation may be non-coherent).
    VkResult invalidateRes = vmaInvalidateAllocation(vma.allocator, screenshotBuffer.allocation,
                                                     0, screenshotBufferSize);
    if (invalidateRes != VK_SUCCESS) {
        std::cerr << "[VulkanApp] vmaInvalidateAllocation failed for exit screenshot: "
                  << invalidateRes << "\n";
        destroyBuffer(screenshotBuffer);
        screenshotBufferSize = 0;
        return;
    }

    // stbi_write_png wants RGBA8; the swapchain is B8G8R8A8_SRGB on this app.
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    const bool bgra = (screenshotFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                       screenshotFormat == VK_FORMAT_B8G8R8A8_UNORM);
    const bool rgba8 = (screenshotFormat == VK_FORMAT_R8G8B8A8_SRGB ||
                        screenshotFormat == VK_FORMAT_R8G8B8A8_UNORM);
    if (bgra) {
        for (size_t i = 0; i < rgba.size(); i += 4) {
            rgba[i + 0] = src[i + 2];
            rgba[i + 1] = src[i + 1];
            rgba[i + 2] = src[i + 0];
            rgba[i + 3] = src[i + 3];
        }
    } else if (rgba8) {
        std::memcpy(rgba.data(), src, rgba.size());
    } else {
        std::cerr << "[VulkanApp] exit screenshot skipped: unsupported swapchain format "
                  << screenshotFormat << "\n";
        destroyBuffer(screenshotBuffer);
        screenshotBufferSize = 0;
        return;
    }

    // CWD-relative: the app runs from bin/, so this lands in bin/screenshot.png.
    const char* path = "screenshot.png";
    if (stbi_write_png(path, static_cast<int>(width), static_cast<int>(height), 4,
                       rgba.data(), static_cast<int>(width) * 4) != 0) {
        std::cout << "[VulkanApp] saved exit screenshot to " << path
                  << " (" << width << "x" << height << ")\n";
    } else {
        std::cerr << "[VulkanApp] failed to write exit screenshot to " << path << "\n";
    }
    destroyBuffer(screenshotBuffer);
    screenshotBufferSize = 0;
}

namespace {
// stbi write callback: append the encoded chunks to a byte vector.
void frameCaptureWriteCallback(void* context, void* data, int size) {
    if (!context || !data || size <= 0) return;
    auto* out = static_cast<std::vector<uint8_t>*>(context);
    const auto* bytes = static_cast<const uint8_t*>(data);
    out->insert(out->end(), bytes, bytes + size);
}
} // namespace

void VulkanApp::failFrameCapture(uint64_t generation, const std::string& error) {
    {
        std::lock_guard<std::mutex> lk(frameCaptureMutex_);
        frameCaptureResultOk_ = false;
        frameCaptureResultError_ = error;
        frameCaptureResultBytes_.clear();
        frameCaptureResultContentType_.clear();
        frameCaptureCompletedGeneration_ = std::max(frameCaptureCompletedGeneration_, generation);
        frameCapturePending_ = false;
    }
    frameCaptureCv_.notify_all();
}

void VulkanApp::failFrameCaptureForCurrentFrame(const std::string& error) {
    if (!frameCaptureActive_) return;
    const uint64_t gen = frameCaptureActiveGeneration_;
    frameCaptureActive_ = false;
    frameCaptureSubmitted_ = false;
    if (frameCaptureBuffer_.buffer != VK_NULL_HANDLE) {
        destroyBuffer(frameCaptureBuffer_);
        frameCaptureBufferSize_ = 0;
    }
    failFrameCapture(gen, error);
}

void VulkanApp::cancelFrameCapture(const std::string& error) {
    uint64_t gen = 0;
    {
        std::lock_guard<std::mutex> lk(frameCaptureMutex_);
        if (frameCaptureCompletedGeneration_ >= frameCaptureGeneration_) return;
        gen = frameCaptureGeneration_;
        frameCapturePending_ = false;
    }
    failFrameCapture(gen, error);
}

bool VulkanApp::captureFrameImage(const FrameCaptureParams& params,
                                  std::vector<uint8_t>& out,
                                  std::string& contentType,
                                  uint32_t& width, uint32_t& height,
                                  std::string& error,
                                  int timeoutMs) {
    // One capture at a time: the WebServer handlers may run on several client
    // threads (HTTP /render plus a WS render command).
    std::lock_guard<std::mutex> serial(frameCaptureRequestMutex_);

    uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lk(frameCaptureMutex_);
        if (!screenshotSupportsTransferSrc) {
            error = "swapchain images do not support TRANSFER_SRC (cannot read back)";
            return false;
        }
        generation = ++frameCaptureGeneration_;
        frameCapturePending_ = true;
        frameCaptureRequestedFormat_ = params.format == "jpeg" ? "jpeg" : "png";
        frameCaptureRequestedIncludeUi_ = params.includeUi;
        frameCaptureResultBytes_.clear();
        frameCaptureResultContentType_.clear();
        frameCaptureResultError_.clear();
        frameCaptureResultOk_ = false;
    }

    std::unique_lock<std::mutex> lk(frameCaptureMutex_);
    const bool done = frameCaptureCv_.wait_for(
        lk, std::chrono::milliseconds(std::max(0, timeoutMs)), [&]() {
            return frameCaptureCompletedGeneration_ >= generation;
        });
    if (!done) {
        // The render thread never picked it up (loading, shut down, stalled).
        if (frameCaptureCompletedGeneration_ < generation) {
            frameCapturePending_ = false;
            error = "timed out waiting for the render thread to capture a frame";
        } else {
            error = "timed out waiting for the capture";
        }
        return false;
    }
    if (!frameCaptureResultOk_) {
        error = frameCaptureResultError_.empty() ? "frame capture failed" : frameCaptureResultError_;
        return false;
    }
    out = frameCaptureResultBytes_;
    contentType = frameCaptureResultContentType_;
    width = frameCaptureResultWidth_;
    height = frameCaptureResultHeight_;
    return true;
}

void VulkanApp::beginFrameCapture() {
    std::string format;
    bool includeUi = false;
    uint64_t generation = 0;
    {
        std::lock_guard<std::mutex> lk(frameCaptureMutex_);
        if (!frameCapturePending_) return;
        generation = frameCaptureGeneration_;
        format = frameCaptureRequestedFormat_;
        includeUi = frameCaptureRequestedIncludeUi_;
        frameCapturePending_ = false;
    }

    if (screenshotRequested) {
        failFrameCapture(generation, "engine is shutting down");
        return;
    }
    if (!screenshotSupportsTransferSrc) {
        failFrameCapture(generation, "swapchain images do not support TRANSFER_SRC");
        return;
    }

    const VkDeviceSize size = static_cast<VkDeviceSize>(swapchainExtent.width) *
                              static_cast<VkDeviceSize>(swapchainExtent.height) * 4;
    if (size == 0) {
        failFrameCapture(generation, "swapchain has zero extent");
        return;
    }
    try {
        frameCaptureBuffer_ = createBuffer(size, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                           VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT, false);
    } catch (const std::exception& e) {
        failFrameCapture(generation, std::string("readback buffer creation failed: ") + e.what());
        return;
    }
    frameCaptureBufferSize_ = size;
    frameCaptureExtent_ = swapchainExtent;
    frameCaptureSwapchainFormat_ = swapchainImageFormat;
    frameCaptureFormat_ = format == "jpeg" ? "jpeg" : "png";
    frameCaptureIncludeUi_ = includeUi;
    frameCaptureActive_ = true;
    frameCaptureSubmitted_ = false;
    frameCaptureActiveGeneration_ = generation;
}

void VulkanApp::finishFrameCapture(VkFence frameFence) {
    if (!frameCaptureActive_) return;
    const uint64_t generation = frameCaptureActiveGeneration_;
    const std::string format = frameCaptureFormat_;
    const VkExtent2D extent = frameCaptureExtent_;
    const VkFormat swapchainFormat = frameCaptureSwapchainFormat_;

    if (!frameCaptureSubmitted_) {
        failFrameCaptureForCurrentFrame("capture frame was not submitted");
        return;
    }

    const VkResult waitRes = waitTrackedFence(frameFence);
    if (waitRes != VK_SUCCESS) {
        failFrameCaptureForCurrentFrame(
            std::string("waiting for the capture frame failed: ") + std::to_string(waitRes));
        return;
    }

    const uint8_t* src = static_cast<const uint8_t*>(frameCaptureBuffer_.mappedData);
    if (!src) {
        failFrameCaptureForCurrentFrame("readback buffer is not mapped");
        return;
    }
    const VkResult invalidateRes = vmaInvalidateAllocation(
        vma.allocator, frameCaptureBuffer_.allocation, 0, frameCaptureBufferSize_);
    if (invalidateRes != VK_SUCCESS) {
        failFrameCaptureForCurrentFrame(
            std::string("vmaInvalidateAllocation failed: ") + std::to_string(invalidateRes));
        return;
    }

    const uint32_t width = extent.width;
    const uint32_t height = extent.height;
    const bool bgra = (swapchainFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                       swapchainFormat == VK_FORMAT_B8G8R8A8_UNORM);
    const bool rgba8 = (swapchainFormat == VK_FORMAT_R8G8B8A8_SRGB ||
                        swapchainFormat == VK_FORMAT_R8G8B8A8_UNORM);
    if (!bgra && !rgba8) {
        failFrameCaptureForCurrentFrame(
            std::string("unsupported swapchain format ") + std::to_string(swapchainFormat));
        return;
    }

    const size_t pixelCount = static_cast<size_t>(width) * height;
    std::vector<uint8_t> rgba(pixelCount * 4);
    if (bgra) {
        for (size_t i = 0; i < rgba.size(); i += 4) {
            rgba[i + 0] = src[i + 2];
            rgba[i + 1] = src[i + 1];
            rgba[i + 2] = src[i + 0];
            rgba[i + 3] = src[i + 3];
        }
    } else {
        std::memcpy(rgba.data(), src, rgba.size());
    }

    std::vector<uint8_t> encoded;
    encoded.reserve(pixelCount / 2 + 1024);
    bool encodeOk = false;
    std::string contentType;
    if (format == "jpeg") {
        std::vector<uint8_t> rgb(pixelCount * 3);
        for (size_t i = 0, j = 0; i < rgba.size(); i += 4, j += 3) {
            rgb[j + 0] = rgba[i + 0];
            rgb[j + 1] = rgba[i + 1];
            rgb[j + 2] = rgba[i + 2];
        }
        encodeOk = stbi_write_jpg_to_func(frameCaptureWriteCallback, &encoded,
                                          static_cast<int>(width), static_cast<int>(height),
                                          3, rgb.data(), 92) != 0;
        contentType = "image/jpeg";
    } else {
        encodeOk = stbi_write_png_to_func(frameCaptureWriteCallback, &encoded,
                                          static_cast<int>(width), static_cast<int>(height),
                                          4, rgba.data(), static_cast<int>(width) * 4) != 0;
        contentType = "image/png";
    }

    if (!encodeOk || encoded.empty()) {
        failFrameCaptureForCurrentFrame("image encoding failed");
        return;
    }

    {
        std::lock_guard<std::mutex> lk(frameCaptureMutex_);
        frameCaptureResultOk_ = true;
        frameCaptureResultBytes_ = std::move(encoded);
        frameCaptureResultContentType_ = std::move(contentType);
        frameCaptureResultWidth_ = width;
        frameCaptureResultHeight_ = height;
        frameCaptureResultError_.clear();
        frameCaptureCompletedGeneration_ =
            std::max(frameCaptureCompletedGeneration_, generation);
    }
    frameCaptureCv_.notify_all();

    frameCaptureActive_ = false;
    frameCaptureSubmitted_ = false;
    if (frameCaptureBuffer_.buffer != VK_NULL_HANDLE) {
        destroyBuffer(frameCaptureBuffer_);
        frameCaptureBufferSize_ = 0;
    }
}

void VulkanApp::cleanupSwapchain() {
    // Defer destruction to VulkanResourceManager; clear local handles for swapchain image views
    // Explicitly unregister and destroy swapchain image views now to ensure they're
    // released before device teardown (avoid manager ordering surprises).
    for (auto &iv : swapchainImageViews) {
        if (iv != VK_NULL_HANDLE) {
            if (resources.removeImageView(iv)) vkDestroyImageView(device, iv, nullptr);
            iv = VK_NULL_HANDLE;
        }
    }
    swapchainImageViews.clear();

    // destroy depth resources
    // Unregister and destroy depth resources now
    if (depthImageView != VK_NULL_HANDLE) {
        if (resources.removeImageView(depthImageView)) vkDestroyImageView(device, depthImageView, nullptr);
        depthImageView = VK_NULL_HANDLE;
    }
    destroyImageWithVma(depthImage, depthImageAllocation, depthImageMemory);
    depthImage = VK_NULL_HANDLE;
    depthImageAllocation = VK_NULL_HANDLE;
    depthImageMemory = VK_NULL_HANDLE;

    // free command buffers from their per-frame pools (not the main commandPool)
    if (!commandBuffers.empty()) {
        // Acquire getQueueSubmitMutex(graphicsQueue) first to maintain consistent lock ordering
        std::lock_guard<std::mutex> lockQ(getQueueSubmitMutex(graphicsQueue));
        std::lock_guard<std::mutex> lockC(commandPoolMutex);
        for (uint32_t i = 0; i < static_cast<uint32_t>(commandBuffers.size()); ++i) {
            if (commandBuffers[i] != VK_NULL_HANDLE && i < frameCommandPools.size()) {
                vkFreeCommandBuffers(device, frameCommandPools[i], 1, &commandBuffers[i]);
            }
        }
        commandBuffers.clear();
    }

    // destroy swapchain
    if (swapchain != VK_NULL_HANDLE) {
        auto fp = (PFN_vkDestroySwapchainKHR)vkGetInstanceProcAddr(instance, "vkDestroySwapchainKHR");
        if (fp) fp(device, swapchain, nullptr);
        else vkDestroySwapchainKHR(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }

    // Clear tracked image-layer layouts: swapchain and depth images are
    // destroyed here, and new ones created at different (or recycled) addresses
    // would pick up stale layouts (e.g. VK_IMAGE_LAYOUT_PRESENT_SRC_KHR) that
    // this helper cannot handle, causing an "Unsupported image layout
    // transition" error. Persistent images (texture arrays, render targets)
    // will get their tracked layouts re-established naturally by their first
    // transition barrier, which now correctly handles UNDEFINED old layouts.
    imageLayerLayouts.clear();

    swapchainImages.clear();
    imagesInFlight.clear();
}

void VulkanApp::recreateSwapchain() {
    int width = 0, height = 0;
    // wait for non-zero size (window might be minimized)
    while (width == 0 || height == 0) {
        glfwGetFramebufferSize(window, &width, &height);
        glfwWaitEvents();
    }

    VkResult waitResult = deviceWaitIdle();
    if (waitResult == VK_ERROR_DEVICE_LOST) {
        return;
    }
    
    // Wait for all in-flight frames via the timeline semaphore.
    // deviceWaitIdle above already ensures this, but the explicit wait
    // guarantees the timeline value is visible to the CPU.
    {
        uint64_t target = frameTimelineValue.load();
        if (target > 0) {
            VkSemaphoreWaitInfo waitInfo{};
            waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
            waitInfo.semaphoreCount = 1;
            waitInfo.pSemaphores = &frameTimeline;
            waitInfo.pValues = &target;
            vkWaitSemaphores(device, &waitInfo, UINT64_MAX);
        }
    }
    
    cleanupSwapchain();


    createSwapchain();
    createImageViews();
    createCommandPool();
    createDepthResources();
    // Resize all renderer offscreen targets (solid/liquid/water/back-face/SDF/bbox,
    // vegetation, etc.) to the NEW swapchain extent. recreateSwapchain updates
    // swapchainExtent + the swapchain image views + the main depth buffer, but the
    // scene offscreen targets are owned by SceneRenderer and would otherwise stay at
    // the OLD size while renderArea advances to the new extent — producing
    // VUID-VkRenderingInfo-pNext-06079 (renderArea wider/taller than an attachment).
    // onSwapchainResized is virtual (MyApp routes it to SceneRenderer::onSwapchainResized).
    onSwapchainResized(swapchainExtent.width, swapchainExtent.height);
    commandBuffers = createCommandBuffers();

    // Ensure imagesInFlight matches the new swapchain image count
    imagesInFlight.clear();
    imagesInFlight.resize(swapchainImages.size(), 0);

    // Recreate sync objects (semaphores) with the correct count for the new swapchain.
    // Destroy old semaphores first since cleanupSwapchain preserved them.
    for (auto &s : imageAvailableSemaphores) {
        if (s != VK_NULL_HANDLE) { resources.removeSemaphore(s); vkDestroySemaphore(device, s, nullptr); s = VK_NULL_HANDLE; }
    }
    for (auto &s : renderFinishedSemaphores) {
        if (s != VK_NULL_HANDLE) { resources.removeSemaphore(s); vkDestroySemaphore(device, s, nullptr); s = VK_NULL_HANDLE; }
    }
    imageAvailableSemaphores.clear();
    renderFinishedSemaphores.clear();
    createSyncObjects();

    // Re-create ImGui Vulkan backend objects so they use the updated swapchain image count.
    // ImGui_ImplVulkan_Init stores internal arrays sized by ImageCount; when the swapchain
    // changes we must reinit the backend.
    // Destroy + recreate the imgui descriptor pool so the new backend starts with a
    // fresh, uncorrupted pool (reusing the old pool across Shutdown/Init cycles has
    // been observed to produce stale descriptor-set handles on some drivers).
    //
    // Order matters:
    //   1. preImGuiShutdown  — frees our AddTexture descriptors (shadow + widgets)
    //   2. ImGui_ImplVulkan_Shutdown — frees the font descriptor internally via
    //      DestroyFontsTexture → RemoveTexture → vkFreeDescriptorSets
    //   3. Destroy old pool   — safe after all descriptors are freed
    //   4. Create new pool    — fresh, uncorrupted pool
    //   5. Init + CreateFontsTexture
    //   6. onImGuiRecreated   — re-allocate widget descriptors from the new pool
    preImGuiShutdown();
    ImGui_ImplVulkan_Shutdown();
    if (imguiDescriptorPool != VK_NULL_HANDLE) {
        resources.removeDescriptorPool(imguiDescriptorPool);
        vkDestroyDescriptorPool(device, imguiDescriptorPool, nullptr);
        imguiDescriptorPool = VK_NULL_HANDLE;
    }

    // Create a fresh imgui descriptor pool
    imguiDescriptorPool = createImGuiDescriptorPool();
    if (imguiDescriptorPool == VK_NULL_HANDLE) {
        throw std::runtime_error("failed to recreate ImGui descriptor pool during swapchain recreation!");
    }
    resources.addDescriptorPool(imguiDescriptorPool, "VulkanApp: imguiDescriptorPool (recreated)");

    ImGui_ImplVulkan_InitInfo init_info{};
    fillImGuiInitInfo(init_info);


    bool imguiInitOk = ImGui_ImplVulkan_Init(&init_info);
    // Fonts are uploaded automatically by the backend on first NewFrame()
    if (!imguiInitOk) {
        printf("[ImGui] ERROR: ImGui_ImplVulkan_Init (recreate) failed!\n");
    }

    // Notify derived app to re-create any ImGui AddTexture DS that used the old DSL.
    // The Shutdown() above destroyed the old DescriptorSetLayout; DS allocated with it
    // must be freed and re-created with the new DSL to pass validation.
    onImGuiRecreated();

    // Notify derived app to recreate size-dependent offscreen resources
    onSwapchainResized(static_cast<uint32_t>(width), static_cast<uint32_t>(height));

    framebufferResized = false;
}

void VulkanApp::framebufferResizeCallback(GLFWwindow* window, int width, int height) {
    auto app = reinterpret_cast<VulkanApp*>(glfwGetWindowUserPointer(window));
    if (app) {
        app->framebufferResized = true;
    }
}

void VulkanApp::createInstance() {
    if (enableValidationLayers && !checkValidationLayerSupport()) {
        throw std::runtime_error("Validation layers requested, but not available!");
    }

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "Vulkan Starter";
    appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.pEngineName = "No Engine";
    appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    appInfo.apiVersion = VK_API_VERSION_1_4;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    // extensions
    uint32_t glfwExtensionCount = 0;
    const char** glfwExtensions;
    glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
    std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);

    if (enableValidationLayers) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }

    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    if (enableValidationLayers) {
        createInfo.enabledLayerCount = static_cast<uint32_t>(validationLayers.size());
        createInfo.ppEnabledLayerNames = validationLayers.data();

        // Enable synchronization validation to catch sync errors.
        // GPU-assisted validation is enabled on demand (env VULKAN_GPU_ASSISTED=1):
        // it instruments shaders to pin down GPU hangs / device-lost faults with a
        // precise draw/descriptor report instead of an opaque VK_ERROR_DEVICE_LOST.
        // It requires bufferDeviceAddress (enabled in createLogicalDevice for the
        // same env flag), which modern GPUs like the Radeon 680M (RDNA2) support
        // but older integrated parts (RADV RENOIR) do not — hence the opt-in.
        const char* gpuAssistedEnv = std::getenv("VULKAN_GPU_ASSISTED");
        bool gpuAssisted = gpuAssistedEnv && gpuAssistedEnv[0] != '\0' && gpuAssistedEnv[0] != '0';
        std::vector<VkValidationFeatureEnableEXT> enabledValidationFeaturesVec = {
            VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT,
        };
        if (gpuAssisted) {
            enabledValidationFeaturesVec.push_back(VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT);
            enabledValidationFeaturesVec.push_back(VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_RESERVE_BINDING_SLOT_EXT);
        }
        VkValidationFeatureEnableEXT enabledValidationFeatures[4];
        uint32_t enabledValidationFeatureCount = 0;
        for (VkValidationFeatureEnableEXT f : enabledValidationFeaturesVec) {
            if (enabledValidationFeatureCount < 4) enabledValidationFeatures[enabledValidationFeatureCount++] = f;
        }
        VkValidationFeaturesEXT validationFeatures{};
        validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
        validationFeatures.enabledValidationFeatureCount = enabledValidationFeatureCount;
        validationFeatures.pEnabledValidationFeatures = enabledValidationFeatures;
        createInfo.pNext = &validationFeatures;
    } else {
        createInfo.enabledLayerCount = 0;
    }

    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        throw std::runtime_error("failed to create instance!");
    }
}

bool VulkanApp::checkValidationLayerSupport() {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);

    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

    for (const char* layerName : validationLayers) {
        bool found = false;

        for (const auto& layerProperties : availableLayers) {
            if (strcmp(layerName, layerProperties.layerName) == 0) {
                found = true;
                break;
            }
        }

        if (!found) return false;
    }

    return true;
}

void VulkanApp::setupDebugMessenger() {
    if (!enableValidationLayers) return;

    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                            VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;

    auto func = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    if (func != nullptr) {
        if (func(instance, &createInfo, nullptr, &debugMessenger) != VK_SUCCESS) {
            throw std::runtime_error("failed to set up debug messenger!");
        }
    }
}

void VulkanApp::createSurface() {
    if (glfwCreateWindowSurface(instance, window, nullptr, &surface) != VK_SUCCESS) {
        throw std::runtime_error("failed to create window surface!");
    }
}

QueueFamilyIndices VulkanApp::findQueueFamilies(VkPhysicalDevice physDevice) {
    QueueFamilyIndices indices;

    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &queueFamilyCount, nullptr);

    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &queueFamilyCount, queueFamilies.data());

    // Prefer a dedicated transfer-only queue family if available (has TRANSFER bit but not GRAPHICS)
    for (uint32_t j = 0; j < queueFamilies.size(); ++j) {
        const auto &qf = queueFamilies[j];
        if ((qf.queueFlags & VK_QUEUE_TRANSFER_BIT) && !(qf.queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
            indices.transferFamily = j;
            break;
        }
    }
    // If no dedicated transfer-only family found, fall back to any family that supports transfer
    if (!indices.transferFamily.has_value()) {
        for (uint32_t j = 0; j < queueFamilies.size(); ++j) {
            const auto &qf = queueFamilies[j];
            if (qf.queueFlags & VK_QUEUE_TRANSFER_BIT) {
                indices.transferFamily = j;
                break;
            }
        }
    }

    // Prefer a single graphics+present family, but keep scanning so transfer
    // discovery above is never bypassed.
    for (uint32_t i = 0; i < queueFamilies.size(); ++i) {
        const auto& queueFamily = queueFamilies[i];
        if (queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            VkBool32 presentSupport = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(physDevice, i, surface, &presentSupport);

            if (presentSupport) {
                indices.graphicsFamily = i;
                indices.presentFamily = i;
                break;
            }
        }
    }

    // If no combined graphics+present family was found, accept separate families.
    for (uint32_t i = 0; i < queueFamilies.size() && !indices.isComplete(); ++i) {
        const auto& queueFamily = queueFamilies[i];
        if ((queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) && !indices.graphicsFamily.has_value()) {
            indices.graphicsFamily = i;
        }
        VkBool32 presentSupport = false;
        vkGetPhysicalDeviceSurfaceSupportKHR(physDevice, i, surface, &presentSupport);
        if (presentSupport && !indices.presentFamily.has_value()) {
            indices.presentFamily = i;
        }
    }

    return indices;
}

void VulkanApp::pickPhysicalDevice() {
    uint32_t deviceCount = 0;
    VkResult enumCountRes = vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (enumCountRes != VK_SUCCESS) {
        std::cerr << "vkEnumeratePhysicalDevices (count) failed: " << enumCountRes << std::endl;
        throw std::runtime_error("failed to enumerate physical devices!");
    }
    if (deviceCount == 0) {
        throw std::runtime_error("failed to find GPUs with Vulkan support!");
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    VkResult enumDevRes = vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());
    if (enumDevRes != VK_SUCCESS) {
        std::cerr << "vkEnumeratePhysicalDevices (devices) failed: " << enumDevRes << std::endl;
        throw std::runtime_error("failed to enumerate physical devices!");
    }

    for (const auto& dev : devices) {
        if (isDeviceSuitable(dev)) {
            physicalDevice = dev;
            break;
        }
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        throw std::runtime_error("failed to find a suitable GPU! (requires Vulkan 1.2+ with "
                                 "drawIndirectCount for vkCmdDrawIndexedIndirectCount; "
                                 "Vulkan 1.0/1.1 devices are not supported)");
    }
}

bool VulkanApp::isDeviceSuitable(VkPhysicalDevice physDevice) {
    QueueFamilyIndices indices = findQueueFamilies(physDevice);
    if (!indices.isComplete()) return false;

    // Minimum requirement: Vulkan 1.2+ with drawIndirectCount
    // (vkCmdDrawIndexedIndirectCount is core since 1.2; the KHR
    // extension entry points are no longer loaded).
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(physDevice, &props);
    const uint32_t major = VK_VERSION_MAJOR(props.apiVersion);
    const uint32_t minor = VK_VERSION_MINOR(props.apiVersion);
    const bool is12OrNewer = (major > 1) || (major == 1 && minor >= 2);
    if (!is12OrNewer) return false;

    VkPhysicalDeviceVulkan12Features f12{};
    f12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceFeatures2 f2{};
    f2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    f2.pNext = &f12;
    vkGetPhysicalDeviceFeatures2(physDevice, &f2);
    if (f12.drawIndirectCount != VK_TRUE) {
        // Pre-1.2 fallback: VK_KHR_draw_indirect_count / VK_AMD_draw_indirect_count
        // would provide the KHR entry point, but the engine calls core
        // vkCmdDrawIndexedIndirectCount directly, so 1.2+ is mandatory.
        return false;
    }
    return true;
}

void VulkanApp::createLogicalDevice() {
    QueueFamilyIndices indices = findQueueFamilies(physicalDevice);

    std::set<uint32_t> uniqueQueueFamilies = {indices.graphicsFamily.value(), indices.presentFamily.value()};
    if (indices.transferFamily.has_value()) uniqueQueueFamilies.insert(indices.transferFamily.value());

    // Query available queue counts for families so we don't request more queues than supported
    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> familyProps(familyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &familyCount, familyProps.data());

    // Request one or more queues from each unique queue family. If the
    // graphics family supports multiple queues, request extra queues for
    // vegetation work. NOTE: we deliberately request only TWO queues from the
    // graphics family (graphics + vegetation). A third (geometry) queue was
    // previously requested for upload overlap, but on RADV/Rembrandt (680M) a
    // distinct 2nd graphics-family queue STALLS under burst load: uploads on
    // it never signal their binary semaphores, the frame submit waits forever,
    // and the kernel reports `ring gfx_0.0.0 timeout` -> GPU reset -> device
    // lost (reproduced 6/6 runs; routing uploads to the main graphics queue
    // made the full burst pass cleanly). geometryTransferQueue() therefore
    // aliases the main graphics queue and all upload/copy paths serialize
    // through getQueueSubmitMutex(graphicsQueue).
    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    // container to hold per-create-info priority arrays (must outlive createInfo usage)
    std::vector<std::vector<float>> queuePrioritiesStorage;
    float defaultPriority = 1.0f;
    // track how many queues we requested per family
    std::unordered_map<uint32_t, uint32_t> requestedQueueCount;
    for (uint32_t queueFamily : uniqueQueueFamilies) {
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamily;
        // determine desired queue count: try to allocate up to 9 from graphics family
        // (graphics + vegetation + sdf + bbox + geometry + solid + water + sky +
        // brush preview; see the queue-acquire block below). Clamped to
        // the family's reported queueCount, so on HW that exposes fewer (e.g.
        // integrated GPUs) the extra handles alias the main graphics queue and the
        // passes still run (no HW parallelism).
        uint32_t want = 1;
        if (queueFamily == indices.graphicsFamily.value()) want = 9; // graphics + veg + sdf + bbox + geo + solid + water + sky + brush preview
        uint32_t available = 1;
        if (queueFamily < familyProps.size()) available = familyProps[queueFamily].queueCount;
        uint32_t take = std::min(available, want);
        if (take == 0) {
            throw std::runtime_error("createLogicalDevice: requested queue family has no available queues (no fallback allowed)");
        }
        queueCreateInfo.queueCount = take;
        // prepare priority array for this create info
        queuePrioritiesStorage.emplace_back(queueCreateInfo.queueCount, defaultPriority);
        queueCreateInfo.pQueuePriorities = queuePrioritiesStorage.back().data();
        queueCreateInfos.push_back(queueCreateInfo);
        requestedQueueCount[queueFamily] = queueCreateInfo.queueCount;
    }

    // Query supported features and enable non-solid fill (wireframe) if available
    VkPhysicalDeviceFeatures supportedFeatures{};
    vkGetPhysicalDeviceFeatures(physicalDevice, &supportedFeatures);

    VkPhysicalDeviceFeatures deviceFeatures{};
    if (supportedFeatures.fillModeNonSolid) {
        deviceFeatures.fillModeNonSolid = VK_TRUE;
    }
    // Enable wide lines if supported so pipelines can use line widths > 1.0
    if (supportedFeatures.wideLines) {
        deviceFeatures.wideLines = VK_TRUE;
    }
    // Enable geometry shader if supported
    if (supportedFeatures.geometryShader) {
        deviceFeatures.geometryShader = VK_TRUE;
    } else {
        throw std::runtime_error("Selected GPU does not support geometry shaders, but they are required.");
    }
    deviceFeatures.tessellationShader = VK_TRUE;
    deviceFeatures.samplerAnisotropy = VK_TRUE;
    // Fragment-stage storage atomics back the SDF march counters. Without
    // fragmentStoresAndAtomics the counter path stays disabled (VUID-
    // RuntimeSpirv-NonWritable-06340).
    if (supportedFeatures.fragmentStoresAndAtomics) {
        deviceFeatures.fragmentStoresAndAtomics = VK_TRUE;
    }
    if (supportedFeatures.vertexPipelineStoresAndAtomics) {
        deviceFeatures.vertexPipelineStoresAndAtomics = VK_TRUE;
    }
    // Robust buffer access: out-of-bounds reads return 0 instead of undefined behavior
    deviceFeatures.robustBufferAccess = VK_TRUE;
    // Enable depth clamp so tessellation-displaced vertices beyond the far plane
    // are clamped instead of clipped (prevents ragged edges at far distance)
    if (supportedFeatures.depthClamp) {
        deviceFeatures.depthClamp = VK_TRUE;
    }
    // Enable multi-draw indirect for GPU-driven rendering
    if (supportedFeatures.multiDrawIndirect) {
        deviceFeatures.multiDrawIndirect = VK_TRUE;
        deviceFeatures.drawIndirectFirstInstance = VK_TRUE;
    }

    // ── Minimum requirement: Vulkan 1.2 + drawIndirectCount ──────────────
    // vkCmdDrawIndexedIndirectCount is core since Vulkan 1.2; the engine
    // calls it directly and no longer loads the KHR/AMD entry points.
    // Fail cleanly on Vulkan 1.0/1.1 devices with a clear message.
    {
        VkPhysicalDeviceProperties verProps{};
        vkGetPhysicalDeviceProperties(physicalDevice, &verProps);
        const uint32_t vMajor = VK_VERSION_MAJOR(verProps.apiVersion);
        const uint32_t vMinor = VK_VERSION_MINOR(verProps.apiVersion);
        const bool is12OrNewer = (vMajor > 1) || (vMajor == 1 && vMinor >= 2);
        if (!is12OrNewer) {
            throw std::runtime_error("Selected GPU only supports Vulkan 1." +
                std::to_string(vMinor) + ", but Vulkan 1.2+ is required "
                "(vkCmdDrawIndexedIndirectCount is core since 1.2; "
                "VK_KHR_draw_indirect_count alone is no longer sufficient).");
        }
        VkPhysicalDeviceVulkan12Features supported12{};
        supported12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        VkPhysicalDeviceFeatures2 supported2{};
        supported2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        supported2.pNext = &supported12;
        vkGetPhysicalDeviceFeatures2(physicalDevice, &supported2);
        if (supported12.drawIndirectCount != VK_TRUE) {
            throw std::runtime_error("Selected GPU does not support drawIndirectCount, "
                "but it is required for vkCmdDrawIndexedIndirectCount (core since Vulkan 1.2).");
        }
        printf("[VulkanApp] Vulkan %u.%u device — drawIndirectCount supported (core 1.2 path)\n",
            vMajor, vMinor);
    }

    // Enable Vulkan 1.1 shaderDrawParameters for gl_BaseInstanceARB in shaders
    VkPhysicalDeviceVulkan11Features vulkan11Features{};
    vulkan11Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
    vulkan11Features.shaderDrawParameters = VK_TRUE;

    // Mesa RADV ignores VkPhysicalDeviceVulkan13Features — use KHR/EXT extension structs instead.
    VkPhysicalDeviceSynchronization2FeaturesKHR sync2Features{};
    sync2Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES_KHR;
    sync2Features.pNext = nullptr;
    sync2Features.synchronization2 = VK_TRUE;

    // Enable demote-to-helper-invocation so shaders using discard compile under glslc
    // (glslc may emit SpvCapabilityDemoteToHelperInvocation even without the GLSL extension).
    VkPhysicalDeviceShaderDemoteToHelperInvocationFeatures demoteFeatures{};
    demoteFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES;
    demoteFeatures.pNext = &sync2Features;
    demoteFeatures.shaderDemoteToHelperInvocation = VK_TRUE;

    VkPhysicalDeviceDynamicRenderingFeaturesKHR dynRenderFeatures{};
    dynRenderFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR;
    dynRenderFeatures.pNext = &demoteFeatures;
    dynRenderFeatures.dynamicRendering = VK_TRUE;

    vulkan11Features.pNext = &dynRenderFeatures;

    // Enable Vulkan 1.2 features: drawIndirectCount + descriptorIndexing.
    // timelineSemaphore is part of VkPhysicalDeviceVulkan12Features (core 1.2).
    // NOTE: the descriptor update-after-bind subset (descriptorBinding*UpdateAfterBind)
    // is requested here too, but Mesa RADV on a Vulkan 1.4 device silently ignores
    // those fields inside VkPhysicalDeviceVulkan12Features (and ignores
    // VkPhysicalDeviceVulkan13Features entirely), so the layout's UPDATE_AFTER_BIND
    // bit is dropped and vkUpdateDescriptorSets on an in-flight set still trips
    // VUID-03047. The renderer therefore avoids touching in-flight descriptor sets
    // every frame (write-once for static bindings) instead of relying on
    // update-after-bind.
    VkPhysicalDeviceVulkan12Features vulkan12Features{};
    vulkan12Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    vulkan12Features.pNext = &vulkan11Features;
    vulkan12Features.drawIndirectCount = VK_TRUE;
    vulkan12Features.descriptorIndexing = VK_TRUE;
    vulkan12Features.timelineSemaphore = VK_TRUE;
    // GPU-assisted validation (VULKAN_GPU_ASSISTED=1) instruments shaders and needs
    // bufferDeviceAddress. Modern GPUs (Radeon 680M / RDNA2) support it; only older
    // integrated parts lack it. Gate on the same env flag used for the instance layer.
    {
        const char* gpuAssistedEnv = std::getenv("VULKAN_GPU_ASSISTED");
        bool gpuAssisted = gpuAssistedEnv && gpuAssistedEnv[0] != '\0' && gpuAssistedEnv[0] != '0';
        if (gpuAssisted) vulkan12Features.bufferDeviceAddress = VK_TRUE;
    }
    vulkan12Features.descriptorBindingUpdateUnusedWhilePending = VK_TRUE;
    vulkan12Features.descriptorBindingStorageBufferUpdateAfterBind = VK_TRUE;
    vulkan12Features.descriptorBindingSampledImageUpdateAfterBind = VK_TRUE;
    vulkan12Features.descriptorBindingStorageImageUpdateAfterBind = VK_TRUE;
    vulkan12Features.descriptorBindingUniformBufferUpdateAfterBind = VK_TRUE;
    vulkan12Features.descriptorBindingUniformTexelBufferUpdateAfterBind = VK_TRUE;
    vulkan12Features.descriptorBindingStorageTexelBufferUpdateAfterBind = VK_TRUE;

    // Query the physical device's actual API version so we can opt into Vulkan 1.4
    // features only when the GPU truly supports them (keeps 1.3 fallback intact).
    VkPhysicalDeviceProperties physDevProps{};
    vkGetPhysicalDeviceProperties(physicalDevice, &physDevProps);
    const bool deviceSupports14 =
        (VK_VERSION_MAJOR(physDevProps.apiVersion) == 1 && VK_VERSION_MINOR(physDevProps.apiVersion) >= 4);

    // Vulkan 1.4 features are enabled through VkPhysicalDeviceVulkan14Features.
    // This device is Vulkan 1.4, so the loader and validation layers recognize its
    // VkStructureType; we no longer need the 1.3-era KHR feature structs for
    // dynamicRenderingLocalRead / maintenance6 (they are folded into the 1.4 struct
    // below). The 1.2 features (drawIndirectCount, descriptorIndexing,
    // timelineSemaphore, bufferDeviceAddress, descriptorBinding*UpdateAfterBind)
    // remain in VkPhysicalDeviceVulkan12Features — VkPhysicalDeviceVulkan14Features
    // only carries the 1.4-specific features, so it is chained alongside, not in
    // place of, the 1.2 struct.
    VkPhysicalDeviceVulkan14Features vulkan14Features{};
    vulkan14Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES;
    vulkan14Features.pNext = &vulkan12Features;

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    // Chain Vulkan 1.4 + 1.2 + 1.1 + dynamic rendering + demote + sync2.
    createInfo.pNext = &vulkan14Features;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    createInfo.pEnabledFeatures = &deviceFeatures;


    // Build device extension list. Required extensions first, then optional ones.
    std::vector<const char*> extensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_EXT_MEMORY_BUDGET_EXTENSION_NAME,
        VK_EXT_SHADER_DEMOTE_TO_HELPER_INVOCATION_EXTENSION_NAME,
    };

    // Query available device extensions so we can conditionally enable optional
    // extensions like VK_KHR_pipeline_binary (Vulkan 1.4) for granular cache invalidation.
    // On a Vulkan 1.4 device these are core, so we must NOT request them as extensions
    // (the loader/validation would warn); their KHR feature structs are still valid to chain.
    bool maintenance5Supported = false;
    pipelineBinarySupported = deviceSupports14; // core in 1.4
    bool pipelineBinaryExtFound = false;
    bool graphicsPipelineLibraryExtFound = false;
    bool pipelineLibraryExtFound = false;
    bool dynRenderLocalReadSupported = deviceSupports14; // core in 1.4
    bool maintenance6Supported = deviceSupports14;       // core in 1.4
    bool descriptorBufferExtFound = false;
    uint32_t availExtCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &availExtCount, nullptr);
    if (availExtCount > 0) {
        std::vector<VkExtensionProperties> availExts(availExtCount);
        vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &availExtCount, availExts.data());
        for (const auto& ext : availExts) {
            if (strcmp(ext.extensionName, VK_KHR_MAINTENANCE5_EXTENSION_NAME) == 0) {
                maintenance5Supported = true;
            }
            if (strcmp(ext.extensionName, VK_KHR_PIPELINE_BINARY_EXTENSION_NAME) == 0) {
                pipelineBinarySupported = true;
                pipelineBinaryExtFound = true;
            }
            if (strcmp(ext.extensionName, VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME) == 0) {
                graphicsPipelineLibraryExtFound = true;
            }
            if (strcmp(ext.extensionName, VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME) == 0) {
                pipelineLibraryExtFound = true;
            }
            if (strcmp(ext.extensionName, VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME) == 0) {
                dynRenderLocalReadSupported = true;
            }
            if (strcmp(ext.extensionName, VK_KHR_MAINTENANCE6_EXTENSION_NAME) == 0) {
                maintenance6Supported = true;
            }
            if (strcmp(ext.extensionName, VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME) == 0) {
                descriptorBufferExtFound = true;
            }
        }
    }

    // Feature detection (not extension-name assumptions): pipeline binary and
    // graphics pipeline library are optional capabilities queried explicitly.
    if (pipelineBinarySupported) {
        VkPhysicalDevicePipelineBinaryFeaturesKHR pbFeat{};
        pbFeat.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PIPELINE_BINARY_FEATURES_KHR;
        VkPhysicalDeviceFeatures2 pbF2{};
        pbF2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        pbF2.pNext = &pbFeat;
        vkGetPhysicalDeviceFeatures2(physicalDevice, &pbF2);
        pipelineBinarySupported = pbFeat.pipelineBinaries == VK_TRUE;
    }
    graphicsPipelineLibrarySupported = false;
    graphicsPipelineLibraryEnabled = false;
    if (graphicsPipelineLibraryExtFound && pipelineLibraryExtFound) {
        VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT gplFeat{};
        gplFeat.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT;
        VkPhysicalDeviceFeatures2 gplF2{};
        gplF2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        gplF2.pNext = &gplFeat;
        vkGetPhysicalDeviceFeatures2(physicalDevice, &gplF2);
        graphicsPipelineLibrarySupported =
            gplFeat.graphicsPipelineLibrary == VK_TRUE;
    }
    if (const char* env = std::getenv("VULKAN_PIPELINE_LIBRARIES")) {
        graphicsPipelineLibraryEnabled =
            graphicsPipelineLibrarySupported && strcmp(env, "1") == 0;
    }
    if (graphicsPipelineLibrarySupported) {
        printf("[VulkanApp] VK_EXT_graphics_pipeline_library supported (%s)\n",
               graphicsPipelineLibraryEnabled ? "enabled via VULKAN_PIPELINE_LIBRARIES=1"
                                              : "disabled; conventional creation");
    }
    // Hardware RT is retired: no acceleration structures, ray queries or RT
    // pipelines exist anywhere in the renderer.
    fragmentStoresAndAtomicsSupported =
        supportedFeatures.fragmentStoresAndAtomics == VK_TRUE;

    // Query VK_EXT_descriptor_buffer feature support via vkGetPhysicalDeviceFeatures2.
    // Feature detection (not version checks): the extension may be advertised
    // without the descriptorBuffer feature, in which case we stay on the
    // classic vkUpdateDescriptorSets fallback path.
    VkPhysicalDeviceDescriptorBufferFeaturesEXT descriptorBufferFeaturesQuery{};
    descriptorBufferFeaturesQuery.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_FEATURES_EXT;
    VkPhysicalDeviceFeatures2 features2Query{};
    features2Query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2Query.pNext = &descriptorBufferFeaturesQuery;
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2Query);
    const bool descriptorBufferFeatSupported =
        descriptorBufferExtFound && descriptorBufferFeaturesQuery.descriptorBuffer == VK_TRUE;
    // Enabling struct chained into VkDeviceCreateInfo::pNext only when supported.
    VkPhysicalDeviceGraphicsPipelineLibraryFeaturesEXT graphicsPipelineLibraryFeaturesEnable{};
    graphicsPipelineLibraryFeaturesEnable.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_GRAPHICS_PIPELINE_LIBRARY_FEATURES_EXT;
    graphicsPipelineLibraryFeaturesEnable.graphicsPipelineLibrary =
        graphicsPipelineLibraryEnabled ? VK_TRUE : VK_FALSE;
    if (graphicsPipelineLibraryEnabled) {
        extensions.push_back(VK_EXT_GRAPHICS_PIPELINE_LIBRARY_EXTENSION_NAME);
        extensions.push_back(VK_KHR_PIPELINE_LIBRARY_EXTENSION_NAME);
    }
    VkPhysicalDeviceDescriptorBufferFeaturesEXT descriptorBufferFeaturesEnable{};
    descriptorBufferFeaturesEnable.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_FEATURES_EXT;
    descriptorBufferFeaturesEnable.descriptorBuffer = VK_TRUE;
    if (descriptorBufferFeatSupported) {
        // Chain: descriptorBuffer -> vulkan14 -> vulkan12 -> ... (createInfo.pNext
        // is rewired below to point at descriptorBufferFeaturesEnable).
        descriptorBufferFeaturesEnable.pNext = &vulkan14Features;
        // Descriptor buffers require bufferDeviceAddress (spec). Enable it
        // alongside whenever we opt into descriptor buffers.
        vulkan12Features.bufferDeviceAddress = VK_TRUE;
        extensions.push_back(VK_EXT_DESCRIPTOR_BUFFER_EXTENSION_NAME);
        printf("[VulkanApp] VK_EXT_descriptor_buffer supported — enabling (GPU-side descriptor updates)\n");
    } else {
        printf("[VulkanApp] VK_EXT_descriptor_buffer not supported — using vkUpdateDescriptorSets fallback (init-time only)\n");
    }
    if (maintenance5Supported && !deviceSupports14) {
        extensions.push_back(VK_KHR_MAINTENANCE5_EXTENSION_NAME);
    }
    if (pipelineBinarySupported && pipelineBinaryExtFound && !deviceSupports14) {
        extensions.push_back(VK_KHR_PIPELINE_BINARY_EXTENSION_NAME);
        printf("[VulkanApp] VK_KHR_pipeline_binary supported — enabling for granular pipeline cache invalidation\n");
    } else if (pipelineBinarySupported && deviceSupports14) {
        printf("[VulkanApp] Vulkan 1.4 — pipeline binary is core, VK_KHR_pipeline_binary not explicitly enabled\n");
    } else if (!pipelineBinarySupported) {
        printf("[VulkanApp] VK_KHR_pipeline_binary unavailable — pipeline cache only\n");
    }
    if (dynRenderLocalReadSupported && !deviceSupports14) {
        extensions.push_back(VK_KHR_DYNAMIC_RENDERING_LOCAL_READ_EXTENSION_NAME);
    }
    if (maintenance6Supported && !deviceSupports14) {
        extensions.push_back(VK_KHR_MAINTENANCE6_EXTENSION_NAME);
    }

    // Enable the Vulkan 1.4 features carried by VkPhysicalDeviceVulkan14Features.
    // dynamicRenderingLocalRead and maintenance6 are core in 1.4, so we opt into
    // them directly (gated on the same support checks used for the extension path).
    if (dynRenderLocalReadSupported) vulkan14Features.dynamicRenderingLocalRead = VK_TRUE;
    if (maintenance6Supported)     vulkan14Features.maintenance6 = VK_TRUE;

    // Rewire pNext for the optional head structs.
    VkBaseOutStructure* chainHead = reinterpret_cast<VkBaseOutStructure*>(&vulkan14Features);
    if (graphicsPipelineLibraryEnabled) {
        graphicsPipelineLibraryFeaturesEnable.pNext = chainHead;
        chainHead = reinterpret_cast<VkBaseOutStructure*>(&graphicsPipelineLibraryFeaturesEnable);
    }
    if (descriptorBufferFeatSupported) {
        descriptorBufferFeaturesEnable.pNext = chainHead;
        chainHead = reinterpret_cast<VkBaseOutStructure*>(&descriptorBufferFeaturesEnable);
    }
    // Always rewired (no-op when no optionals: head == &vulkan14Features).
    createInfo.pNext = chainHead;

    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    // Device layers are deprecated since Vulkan 1.0 — must be 0.
    // Validation layers are enabled at instance creation only.
    createInfo.enabledLayerCount = 0;
    createInfo.ppEnabledLayerNames = nullptr;


    if (vkCreateDevice(physicalDevice, &createInfo, nullptr, &device) != VK_SUCCESS) {
        throw std::runtime_error("failed to create logical device!");
    }

    // Resolve VK_EXT_descriptor_buffer entry points and properties when enabled.
    // All calls are feature-gated: descriptorBufferSupported stays false unless
    // every entry point resolves, so renderers can branch on useDescriptorBuffer().
    descriptorBufferSupported = false;
    if (descriptorBufferFeatSupported) {
        fpGetDescriptorEXT = reinterpret_cast<PFN_vkGetDescriptorEXT>(
            vkGetDeviceProcAddr(device, "vkGetDescriptorEXT"));
        fpCmdBindDescriptorBuffersEXT = reinterpret_cast<PFN_vkCmdBindDescriptorBuffersEXT>(
            vkGetDeviceProcAddr(device, "vkCmdBindDescriptorBuffersEXT"));
        fpCmdSetDescriptorBufferOffsetsEXT = reinterpret_cast<PFN_vkCmdSetDescriptorBufferOffsetsEXT>(
            vkGetDeviceProcAddr(device, "vkCmdSetDescriptorBufferOffsetsEXT"));
        fpGetDescriptorSetLayoutSizeEXT = reinterpret_cast<PFN_vkGetDescriptorSetLayoutSizeEXT>(
            vkGetDeviceProcAddr(device, "vkGetDescriptorSetLayoutSizeEXT"));
        fpGetDescriptorSetLayoutBindingOffsetEXT = reinterpret_cast<PFN_vkGetDescriptorSetLayoutBindingOffsetEXT>(
            vkGetDeviceProcAddr(device, "vkGetDescriptorSetLayoutBindingOffsetEXT"));
        if (fpGetDescriptorEXT && fpCmdBindDescriptorBuffersEXT &&
            fpCmdSetDescriptorBufferOffsetsEXT && fpGetDescriptorSetLayoutSizeEXT &&
            fpGetDescriptorSetLayoutBindingOffsetEXT) {
            descriptorBufferProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_PROPERTIES_EXT;
            VkPhysicalDeviceProperties2 props2{};
            props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
            props2.pNext = &descriptorBufferProps;
            vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
            descriptorBufferSupported = true;
            printf("[VulkanApp] descriptor buffers enabled: uniformOffsetAlign=%llu storageOffsetAlign=%llu samplerOffsetAlign=%llu\n",
                (unsigned long long)descriptorBufferProps.descriptorBufferOffsetAlignment,
                (unsigned long long)descriptorBufferProps.descriptorBufferOffsetAlignment,
                (unsigned long long)descriptorBufferProps.descriptorBufferOffsetAlignment);
        } else {
            // Partial support: keep the fallback path. Null out everything so
            // renderers never dereference a null entry point.
            fpGetDescriptorEXT = nullptr;
            fpCmdBindDescriptorBuffersEXT = nullptr;
            fpCmdSetDescriptorBufferOffsetsEXT = nullptr;
            fpGetDescriptorSetLayoutSizeEXT = nullptr;
            fpGetDescriptorSetLayoutBindingOffsetEXT = nullptr;
            descriptorBufferSupported = false;
            fprintf(stderr, "[VulkanApp] WARNING: VK_EXT_descriptor_buffer enabled but entry points missing — using fallback\n");
        }
    }
    // ── Sparse binding + buffer device address support query ──────────────
    // Feature detection (never version checks): sparseBinding and
    // sparseResidencyBuffer come from VkPhysicalDeviceFeatures, while
    // bufferDeviceAddress availability comes from VkPhysicalDeviceVulkan12Features
    // via vkGetPhysicalDeviceFeatures2. Both are LOGGED at startup; renderers
    // branch on supportsSparseBinding()/supportsBufferDeviceAddress().
    // NOTE: VMA (used by createBuffer) has no sparse-binding allocator, so
    // even when sparse is supported the renderers keep the fixed pre-allocated
    // pool model (no runtime reallocation) and treat sparse as a future
    // virtual-aliasing optimization, not a current allocation path.
    {
        VkPhysicalDeviceFeatures sparseFeats{};
        vkGetPhysicalDeviceFeatures(physicalDevice, &sparseFeats);
        sparseBufferSupported = (sparseFeats.sparseBinding == VK_TRUE) &&
                                (sparseFeats.sparseResidencyBuffer == VK_TRUE);
        VkPhysicalDeviceVulkan12Features bdaQuery{};
        bdaQuery.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
        VkPhysicalDeviceFeatures2 bdaFeatures2{};
        bdaFeatures2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        bdaFeatures2.pNext = &bdaQuery;
        vkGetPhysicalDeviceFeatures2(physicalDevice, &bdaFeatures2);
        bufferDeviceAddressSupported = (bdaQuery.bufferDeviceAddress == VK_TRUE);
        printf("[VulkanApp] Sparse binding (virtual aliasing): %s; bufferDeviceAddress: %s\n",
            sparseBufferSupported ? "supported" : "NOT supported — using pre-allocated pools",
            bufferDeviceAddressSupported ? "supported" : "NOT supported");
    }
    printf("[VulkanApp] Device features: bufferDeviceAddress=%d descriptorBuffer=%d\n",
        (int)(vulkan12Features.bufferDeviceAddress == VK_TRUE), (int)descriptorBufferSupported);

    // Create main descriptor pool immediately after device creation
    // (choose reasonable default counts for UBOs and samplers)
    createDescriptorPool(32, 192);

    // retrieve queue handles. If we requested multiple queues from the
    // graphics family, obtain them; otherwise fall back to the main
    // graphics queue for vegetation/geometry work. Also obtain transferQueue if available.
    // Materialize the graphics-family queue handles. The 6 logical scene queues
    // (vegetation/sdf/bbox/solid/water/sky) plus the brush preview queue alias
    // graphicsQueue when the device exposes fewer physical graphics queues.
    auto acquireGfx = [&](uint32_t index) -> VkQueue {
        VkQueue h = VK_NULL_HANDLE;
        vkGetDeviceQueue(device, indices.graphicsFamily.value(), index, &h);
        return h;
    };

    uint32_t gfxFamily = indices.graphicsFamily.value();
    graphicsQueue = acquireGfx(0);
    uint32_t gfxRequested = 1;
    auto rit = requestedQueueCount.find(gfxFamily);
    if (rit != requestedQueueCount.end()) gfxRequested = rit->second;

    // A dedicated graphics-family queue for geometry-buffer uploads. Used by
    // UploadManager to overlap staging transfers with render submission on the
    // main graphics queue. When no extra graphics queue was acquired (single
    // graphics queue, e.g. RADV/RENOIR) it aliases graphicsQueue and is reported
    // as VK_NULL_HANDLE so callers fall back to graphicsQueue.
    geometryTransferQueue_ = (gfxRequested > 4) ? acquireGfx(4) : VK_NULL_HANDLE;

    // Collect every acquired graphics-family queue (deduplicated by handle) into
    // parallelGraphicsQueues so parallel passes can submit to different queues for
    // HW-parallel execution. Aliased queues share the
    // same handle, so they collapse to one entry and the faces degrade to serial
    // execution when the device exposes just one graphics queue. The scene render
    // queues (vegetation, sdf, bbox, solid, water, sky, brush, geometry compute)
    // are derived from this pool by SceneQueues::configure() in the application's
    // setup(), keeping VulkanApp agnostic about how the scene is staged.
    parallelGraphicsQueues.clear();
    auto addParallelQueue = [&](VkQueue q) {
        if (q == VK_NULL_HANDLE) return;
        for (VkQueue e : parallelGraphicsQueues) if (e == q) return;
        parallelGraphicsQueues.push_back(q);
    };
    for (uint32_t i = 0; i < gfxRequested; ++i) addParallelQueue(acquireGfx(i));

    if (indices.presentFamily.value() == gfxFamily) {
        // present uses the same family; reuse the main graphics queue handle
        presentQueue = graphicsQueue;
    } else {
        VkQueue ph = VK_NULL_HANDLE;
        vkGetDeviceQueue(device, indices.presentFamily.value(), 0, &ph);
        presentQueue = ph;
    }
    if (indices.transferFamily.has_value()) {
        if (indices.transferFamily.value() == gfxFamily) {
            transferQueue = graphicsQueue;
        } else {
            VkQueue th = VK_NULL_HANDLE;
            vkGetDeviceQueue(device, indices.transferFamily.value(), 0, &th);
            transferQueue = th;
        }
    } else {
        transferQueue = graphicsQueue;
    }
    // debug: print queue family indices and whether the queue handles are shared
    std::cerr << "createLogicalDevice: graphicsFamily=" << indices.graphicsFamily.value()
              << " presentFamily=" << indices.presentFamily.value()
              << " transferFamily="
              << (indices.transferFamily.has_value() ? std::to_string(indices.transferFamily.value()) : std::string("none"))
              << "\n";
    std::cerr << "graphicsQueue handle: " << graphicsQueue
              << " presentQueue handle: " << presentQueue
              << " transferQueue handle: " << transferQueue
              << " dedicatedTransfer=" << (transferQueue != graphicsQueue ? "yes" : "no")
               << " solidQueue=" << (parallelGraphicsQueues.size() > 5 ? "dedicated" : "aliased")
              << "\n";

}

int VulkanApp::getWidth() {
    return swapchainExtent.width;
}

int VulkanApp::getHeight() {
    return swapchainExtent.height;
}

GLFWwindow* VulkanApp::getWindow() {
    return window;
}


void VulkanApp::run() {
    // initWindow/initVulkan/setup() may throw (e.g. no suitable GPU, missing
    // resources). cleanup() must still run so the partially created device and
    // instance are torn down instead of leaking. The mainLoop catch blocks are
    // kept as before; any exception escaping them is caught by the outer try.
    bool setupComplete = false;
    try {
        initWindow();
        initVulkan();

        // S1: present one frame before the first setup stage so the user sees
        // the boot panel immediately. From then on the bring-up is advanced one
        // stage per frame: events are polled, the boot UI animates, and the
        // window can be closed at any point. Long stages are implemented as
        // async work started in one step and polled in the next.
        isLoading = true;
        glfwPollEvents();
        drawFrame();

        while (!glfwWindowShouldClose(window)) {
            setupComplete = setupStep();
            if (setupComplete) break;
            glfwPollEvents();
            drawFrame();
        }

        if (setupComplete && !glfwWindowShouldClose(window)) {
            isLoading = false;
            try {
                mainLoop();
            } catch (const std::exception& e) {
                fprintf(stderr, "[VulkanApp] mainLoop threw: %s, proceeding with cleanup\n", e.what());
            } catch (...) {
                std::type_info* ti = abi::__cxa_current_exception_type();
                fprintf(stderr, "[VulkanApp] mainLoop threw unknown exception (type=%s), proceeding with cleanup\n", ti ? ti->name() : "null");
            }
        }
    } catch (const std::exception& e) {
        fprintf(stderr, "[VulkanApp] setup threw: %s, proceeding with cleanup\n", e.what());
    } catch (...) {
        std::type_info* ti = abi::__cxa_current_exception_type();
        fprintf(stderr, "[VulkanApp] setup threw unknown exception (type=%s), proceeding with cleanup\n", ti ? ti->name() : "null");
    }
    // Join any async bring-up work before teardown touches the same resources.
    if (!setupComplete) abortSetup();
    cleanup();
}

int VulkanApp::getQueuePending(VkQueue q) const {
    if (q == VK_NULL_HANDLE) return 0;
    auto it = m_queuePending.find(q);
    return it != m_queuePending.end() ? it->second : 0;
}

uint64_t VulkanApp::getQueueSubmitted(VkQueue q) const {
    if (q == VK_NULL_HANDLE) return 0;
    auto it = m_queueSubmitted.find(q);
    return it != m_queueSubmitted.end() ? it->second : 0;
}

uint64_t VulkanApp::getTotalSubmitted() const {
    return m_totalSubmitted;
}

uint64_t VulkanApp::getQueueCompleted(VkQueue q) const {
    if (q == VK_NULL_HANDLE) return 0;
    auto it = m_queueCompleted.find(q);
    return it != m_queueCompleted.end() ? it->second : 0;
}

uint64_t VulkanApp::nowNs() {
    using namespace std::chrono;
    return static_cast<uint64_t>(
        duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
}

void VulkanApp::getQueueTimeline(std::vector<QueueSegment>& out) const {
    out.clear();
    std::lock_guard<std::mutex> lk(queueTimelineMtx_);
    out.reserve(queueSegments_.size());
    for (const auto& s : queueSegments_) out.push_back(s);
}

void VulkanApp::recordQueueSegment(VkQueue queue, VkFence fence) {
    std::lock_guard<std::mutex> lk(queueTimelineMtx_);
    // Cap the retained segments so the slotted view cannot grow unbounded.
    while (queueSegments_.size() > 4096) queueSegments_.pop_front();
    queueSegments_.push_back({ queue, fence, frameCounter_.load(std::memory_order_relaxed),
                               nowNs(), 0 });
    queueTimelineLive_[fence] = std::prev(queueSegments_.end());
}

void VulkanApp::markQueueSegmentDone(VkFence fence, uint64_t endNs) {
    std::lock_guard<std::mutex> lk(queueTimelineMtx_);
    auto it = queueTimelineLive_.find(fence);
    if (it != queueTimelineLive_.end()) {
        it->second->endNs = endNs;
        queueTimelineLive_.erase(it);
    }
}

std::mutex& VulkanApp::getQueueSubmitMutex(VkQueue q) {
    // One app-wide submission mutex. The engine exposes several queue objects
    // that can alias the same physical queue, and a submission race with the
    // main frame/present is never worth the microseconds saved by per-queue
    // locking (all submissions are cheap; GPU work stays asynchronous).
    (void)q;
    static std::mutex submissionMutex;
    return submissionMutex;
}

// ---------------------------------------------------------------------------
// Scene descriptor-set forwarders. VulkanApp owns no scene knowledge; it merely
// forwards to SceneDescriptorLayout (created and configured by the application).
// ---------------------------------------------------------------------------
VkDescriptorSet VulkanApp::getMainDescriptorSet() const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->getMainDescriptorSet(getCurrentFrame()) : VK_NULL_HANDLE;
}
VkDescriptorSet VulkanApp::getMainDescriptorSetForFrame(uint32_t idx) const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->getMainDescriptorSetForFrame(idx) : VK_NULL_HANDLE;
}
size_t VulkanApp::getMainDescriptorSetCount() const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->getMainDescriptorSetCount() : 0;
}
VkDescriptorSetLayout VulkanApp::getDescriptorSetLayout() const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->descriptorSetLayout() : VK_NULL_HANDLE;
}
VkDescriptorSet VulkanApp::getStaticDescriptorSet() const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->staticDescriptorSet() : VK_NULL_HANDLE;
}
VkDescriptorSetLayout VulkanApp::getBrushParamsDescriptorSetLayout() const {
    return sceneDescriptorLayout ? sceneDescriptorLayout->brushParamsDescriptorSetLayout() : VK_NULL_HANDLE;
}

// ---------------------------------------------------------------------------
// Scene render-queue forwarders. Storage lives in SceneQueues (owned by the
// application and configured from the generic parallel graphics-queue pool),
// keeping VulkanApp agnostic about how the scene is staged across queues.
// ---------------------------------------------------------------------------
VkQueue VulkanApp::getVegetationQueue() const { return sceneQueues ? sceneQueues->getVegetationQueue() : VK_NULL_HANDLE; }
VkQueue VulkanApp::getSdfQueue() const { return sceneQueues ? sceneQueues->getSdfQueue() : VK_NULL_HANDLE; }
VkQueue VulkanApp::getBoundingBoxQueue() const { return sceneQueues ? sceneQueues->getBoundingBoxQueue() : VK_NULL_HANDLE; }
VkQueue VulkanApp::getSolidQueue() const { return sceneQueues ? sceneQueues->getSolidQueue() : VK_NULL_HANDLE; }
VkQueue VulkanApp::getSkyQueue() const { return sceneQueues ? sceneQueues->getSkyQueue() : VK_NULL_HANDLE; }
VkQueue VulkanApp::getBrushQueue() const { return sceneQueues ? sceneQueues->getBrushQueue() : VK_NULL_HANDLE; }
