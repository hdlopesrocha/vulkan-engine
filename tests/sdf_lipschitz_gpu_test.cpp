// Headless Vulkan compute validation of the conservative Lipschitz bounds:
// dispatches shaders/computation/procedural/ProceduralSdfValidation.comp over
// all 113 profiles x 512 samples, compares finite-difference field gradients
// against the packed declared bounds, prints the maxima and exits non-zero if
// any ratio exceeds 1 + tolerance.

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralSdfBounds.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"
#include "src/render/gpu/ubo/SkyUniform.hpp"

namespace {

#define VK_CHECK(expr)                                                        \
    do {                                                                      \
        VkResult r_ = (expr);                                                 \
        if (r_ != VK_SUCCESS) {                                               \
            std::fprintf(stderr, "Vulkan error %d at %s:%d: %s\n",            \
                         static_cast<int>(r_), __FILE__, __LINE__, #expr);    \
            std::exit(1);                                                     \
        }                                                                     \
    } while (0)

struct Buffer {
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkDeviceSize size = 0;
};

Buffer makeBuffer(VkPhysicalDevice phys, VkDevice dev, VkDeviceSize size,
                  VkBufferUsageFlags usage, bool hostVisible) {
    Buffer b;
    b.size = size;
    VkBufferCreateInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bi.size = size;
    bi.usage = usage;
    bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VK_CHECK(vkCreateBuffer(dev, &bi, nullptr, &b.buffer));
    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(dev, b.buffer, &req);
    VkPhysicalDeviceMemoryProperties mp{};
    vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    const VkMemoryPropertyFlags want = hostVisible
        ? (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
           VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
        : VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
    uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
        if ((req.memoryTypeBits & (1u << i)) &&
            (mp.memoryTypes[i].propertyFlags & want) == want) {
            type = i;
            break;
        }
    }
    if (type == UINT32_MAX) {
        // Fall back to any host-visible type for tiny test buffers.
        for (uint32_t i = 0; i < mp.memoryTypeCount; ++i) {
            if ((req.memoryTypeBits & (1u << i)) &&
                (mp.memoryTypes[i].propertyFlags &
                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
                type = i;
                break;
            }
        }
    }
    if (type == UINT32_MAX) {
        std::fprintf(stderr, "No suitable Vulkan memory type\n");
        std::exit(1);
    }
    VkMemoryAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = type;
    VK_CHECK(vkAllocateMemory(dev, &ai, nullptr, &b.memory));
    VK_CHECK(vkBindBufferMemory(dev, b.buffer, b.memory, 0));
    return b;
}

std::vector<uint32_t> readSpv(const char* path) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) {
        std::fprintf(stderr, "Cannot open shader %s\n", path);
        std::exit(1);
    }
    const size_t bytes = static_cast<size_t>(f.tellg());
    f.seekg(0);
    std::vector<uint32_t> words((bytes + 3) / 4);
    f.read(reinterpret_cast<char*>(words.data()), bytes);
    return words;
}

}  // namespace

int main(int argc, char** argv) {
    const char* spvPath = argc > 1
        ? argv[1]
        : "bin/shaders/computation/procedural/ProceduralSdfValidation.comp.spv";

    // Build all 113 profiles with their packed conservative bounds.
    constexpr uint32_t kProfiles = kProceduralTextureBaseCount;
    constexpr uint32_t kSamples = 512;
    std::vector<ProceduralTextureParamsGpu> profiles(kProfiles);
    for (uint32_t i = 0; i < kProfiles; ++i) {
        ProceduralTextureSettings s;
        resetProceduralTextureSettings(i, s);
        profiles[i] = packProceduralTextureParameters(i, s, 1024, nullptr);
    }

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_2;
    VkInstance instance = VK_NULL_HANDLE;
    VkInstanceCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ii.pApplicationInfo = &app;
    VK_CHECK(vkCreateInstance(&ii, nullptr, &instance));
    uint32_t gpuCount = 0;
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &gpuCount, nullptr));
    if (gpuCount == 0) {
        std::fprintf(stderr, "No Vulkan physical device found\n");
        return 1;
    }
    std::vector<VkPhysicalDevice> gpus(gpuCount);
    VK_CHECK(vkEnumeratePhysicalDevices(instance, &gpuCount, gpus.data()));
    VkPhysicalDevice phys = gpus[0];
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(phys, &props);
    std::printf("device: %s\n", props.deviceName);

    uint32_t qCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, nullptr);
    std::vector<VkQueueFamilyProperties> qf(qCount);
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &qCount, qf.data());
    uint32_t qFamily = UINT32_MAX;
    for (uint32_t i = 0; i < qCount; ++i) {
        if (qf[i].queueFlags & VK_QUEUE_COMPUTE_BIT) {
            qFamily = i;
            break;
        }
    }
    if (qFamily == UINT32_MAX) {
        std::fprintf(stderr, "No compute queue family\n");
        return 1;
    }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qi{};
    qi.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qi.queueFamilyIndex = qFamily;
    qi.queueCount = 1;
    qi.pQueuePriorities = &prio;
    VkDeviceCreateInfo di{};
    di.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    VkDevice dev = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDevice(phys, &di, nullptr, &dev));
    VkQueue queue = VK_NULL_HANDLE;
    vkGetDeviceQueue(dev, qFamily, 0, &queue);

    const std::vector<uint32_t> code = readSpv(spvPath);
    VkShaderModuleCreateInfo smi{};
    smi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smi.codeSize = code.size() * sizeof(uint32_t);
    smi.pCode = code.data();
    VkShaderModule module = VK_NULL_HANDLE;
    VK_CHECK(vkCreateShaderModule(dev, &smi, nullptr, &module));

    VkDescriptorSetLayoutBinding bindings[2]{};
    bindings[0].binding = 0;
    bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[0].descriptorCount = 1;
    bindings[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[1].binding = 1;
    bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bindings[1].descriptorCount = 1;
    bindings[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo dli{};
    dli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dli.bindingCount = 2;
    dli.pBindings = bindings;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &dli, nullptr, &dsl));

    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 1;
    pli.pSetLayouts = &dsl;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(dev, &pli, nullptr, &layout));

    VkComputePipelineCreateInfo cpi{};
    cpi.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cpi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cpi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cpi.stage.module = module;
    cpi.stage.pName = "main";
    cpi.layout = layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &cpi, nullptr,
                                      &pipeline));

    Buffer profBuf = makeBuffer(phys, dev, sizeof(ProceduralTextureParamsGpu) * kProfiles,
                                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    void* mapped = nullptr;
    VK_CHECK(vkMapMemory(dev, profBuf.memory, 0, profBuf.size, 0, &mapped));
    std::memcpy(mapped, profiles.data(), profBuf.size);
    vkUnmapMemory(dev, profBuf.memory);

    const VkDeviceSize outBytes = sizeof(float) * 4 * kProfiles * kSamples;
    Buffer outBuf = makeBuffer(phys, dev, outBytes,
                               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 2;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.maxSets = 1;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorPool(dev, &poolInfo, nullptr, &pool));
    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = pool;
    dsai.descriptorSetCount = 1;
    dsai.pSetLayouts = &dsl;
    VkDescriptorSet set = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateDescriptorSets(dev, &dsai, &set));
    VkDescriptorBufferInfo b0{profBuf.buffer, 0, profBuf.size};
    VkDescriptorBufferInfo b1{outBuf.buffer, 0, outBuf.size};
    VkWriteDescriptorSet writes[2]{};
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = set;
    writes[0].dstBinding = 0;
    writes[0].descriptorCount = 1;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    writes[0].pBufferInfo = &b0;
    writes[1] = writes[0];
    writes[1].dstBinding = 1;
    writes[1].pBufferInfo = &b1;
    vkUpdateDescriptorSets(dev, 2, writes, 0, nullptr);

    VkCommandPoolCreateInfo cpiPool{};
    cpiPool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpiPool.queueFamilyIndex = qFamily;
    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateCommandPool(dev, &cpiPool, nullptr, &cmdPool));
    VkCommandBufferAllocateInfo cbai{};
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cbai.commandPool = cmdPool;
    cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cbai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(dev, &cbai, &cmd));
    VkCommandBufferBeginInfo cbbi{};
    cbbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    cbbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &cbbi));
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 1,
                            &set, 0, nullptr);
    vkCmdDispatch(cmd, (kProfiles + 15) / 16, (kSamples + 15) / 16, 1);
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1;
    si.pCommandBuffers = &cmd;
    VK_CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
    VK_CHECK(vkQueueWaitIdle(queue));

    const float* data = nullptr;
    void* rawOut = nullptr;
    VK_CHECK(vkMapMemory(dev, outBuf.memory, 0, outBuf.size, 0, &rawOut));
    data = static_cast<const float*>(rawOut);
    float maxCombined = 0.0f, maxSolid = 0.0f, maxAccent = 0.0f, maxShift = 0.0f;
    uint32_t bad = 0;
    const float kTolerance = 1.03f;
    for (uint32_t p = 0; p < kProfiles; ++p) {
        for (uint32_t s = 0; s < kSamples; ++s) {
            const float* r = data + 4u * (p + s * kProfiles);
            maxCombined = std::max(maxCombined, r[0]);
            maxSolid = std::max(maxSolid, r[1]);
            maxAccent = std::max(maxAccent, r[2]);
            maxShift = std::max(maxShift, r[3]);
            if (r[0] > kTolerance || r[1] > kTolerance || r[2] > kTolerance ||
                r[3] > kTolerance) {
                if (bad < 8) {
                    const ProceduralTextureInfo* info = proceduralTextureInfo(p);
                    std::fprintf(stderr,
                                 "ratio excess base=%u (%s) sample=%u "
                                 "combined=%.4f solid=%.4f accent=%.4f shift=%.4f\n",
                                 p, info ? info->name : "?", s, r[0], r[1],
                                 r[2], r[3]);
                }
                ++bad;
            }
        }
    }
    vkUnmapMemory(dev, outBuf.memory);

    std::printf("max actual-gradient/declared-bound ratios: "
                "combined=%.4f solid=%.4f accent=%.4f shift=%.4f (limit %.2f)\n",
                maxCombined, maxSolid, maxAccent, maxShift, kTolerance);

    // Optional snow-layer numerical validation shader (arg 2).
    if (argc > 2) {
        const std::vector<uint32_t> snowCode = readSpv(argv[2]);
        VkShaderModule snowModule = VK_NULL_HANDLE;
        VkShaderModuleCreateInfo ssmi{};
        ssmi.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        ssmi.codeSize = snowCode.size() * sizeof(uint32_t);
        ssmi.pCode = snowCode.data();
        VK_CHECK(vkCreateShaderModule(dev, &ssmi, nullptr, &snowModule));

        VkDescriptorSetLayoutBinding sb[2]{};
        sb[0].binding = 0;
        sb[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        sb[0].descriptorCount = 1;
        sb[0].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        sb[1].binding = 1;
        sb[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        sb[1].descriptorCount = 1;
        sb[1].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutCreateInfo sdli{};
        sdli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        sdli.bindingCount = 2;
        sdli.pBindings = sb;
        VkDescriptorSetLayout sdsl = VK_NULL_HANDLE;
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &sdli, nullptr, &sdsl));
        VkPipelineLayoutCreateInfo spli{};
        spli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        spli.setLayoutCount = 1;
        spli.pSetLayouts = &sdsl;
        VkPipelineLayout sLayout = VK_NULL_HANDLE;
        VK_CHECK(vkCreatePipelineLayout(dev, &spli, nullptr, &sLayout));
        VkComputePipelineCreateInfo scpi{};
        scpi.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        scpi.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        scpi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        scpi.stage.module = snowModule;
        scpi.stage.pName = "main";
        scpi.layout = sLayout;
        VkPipeline sPipeline = VK_NULL_HANDLE;
        VK_CHECK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &scpi,
                                          nullptr, &sPipeline));

        const VkDeviceSize skyUboSize = sizeof(SkyUniform);
        Buffer ubo = makeBuffer(phys, dev, skyUboSize,
                                VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true);
        void* um = nullptr;
        VK_CHECK(vkMapMemory(dev, ubo.memory, 0, skyUboSize, 0, &um));
        std::memset(um, 0, skyUboSize);
        auto setU32 = [&](size_t off, uint32_t v) {
            std::memcpy(static_cast<uint8_t*>(um) + off, &v, 4);
        };
        auto setF32 = [&](size_t off, float v) {
            std::memcpy(static_cast<uint8_t*>(um) + off, &v, 4);
        };
        setU32(416, 1u);            // snowEnabled
        setF32(420, 1.0f);          // snowAmount
        setF32(424, -5.0f);         // snowTemperatureC
        setF32(428, 6.5f);          // snowLapseRateCPerKm
        setF32(432, 3.0f);          // snowMaxHeight
        setF32(436, 1.0f);          // snowMeltTempC
        setF32(440, -8.0f);         // snowFreezeTempC
        setF32(444, 0.2f);          // snowSlopeStart
        setF32(448, 0.7f);          // snowSlopeFull
        setF32(452, 0.08f);         // snowNoiseScale
        setF32(456, 2.5f);          // snowTemperatureJitterC
        setF32(460, 0.0f);          // snowReferenceAltitude
        vkUnmapMemory(dev, ubo.memory);

        constexpr uint32_t kSnowOut = 4096;
        Buffer sOut = makeBuffer(phys, dev, sizeof(float) * 4 * kSnowOut,
                                 VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        VkDescriptorPoolSize sps{};
        sps.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        sps.descriptorCount = 1;
        VkDescriptorPoolSize sps2{};
        sps2.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        sps2.descriptorCount = 1;
        VkDescriptorPoolSize spsizes[2] = {sps, sps2};
        VkDescriptorPoolCreateInfo spoolInfo{};
        spoolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        spoolInfo.maxSets = 1;
        spoolInfo.poolSizeCount = 2;
        spoolInfo.pPoolSizes = spsizes;
        VkDescriptorPool sPool = VK_NULL_HANDLE;
        VK_CHECK(vkCreateDescriptorPool(dev, &spoolInfo, nullptr, &sPool));
        VkDescriptorSetAllocateInfo sdsai{};
        sdsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        sdsai.descriptorPool = sPool;
        sdsai.descriptorSetCount = 1;
        sdsai.pSetLayouts = &sdsl;
        VkDescriptorSet sSet = VK_NULL_HANDLE;
        VK_CHECK(vkAllocateDescriptorSets(dev, &sdsai, &sSet));
        VkDescriptorBufferInfo sB0{ubo.buffer, 0, skyUboSize};
        VkDescriptorBufferInfo sB1{sOut.buffer, 0, sOut.size};
        VkWriteDescriptorSet sw[2]{};
        sw[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        sw[0].dstSet = sSet;
        sw[0].dstBinding = 0;
        sw[0].descriptorCount = 1;
        sw[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        sw[0].pBufferInfo = &sB0;
        sw[1] = sw[0];
        sw[1].dstBinding = 1;
        sw[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        sw[1].pBufferInfo = &sB1;
        vkUpdateDescriptorSets(dev, 2, sw, 0, nullptr);

        VkCommandBuffer sCmd = VK_NULL_HANDLE;
        VkCommandBufferAllocateInfo scbai{};
        scbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        scbai.commandPool = cmdPool;
        scbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        scbai.commandBufferCount = 1;
        VK_CHECK(vkAllocateCommandBuffers(dev, &scbai, &sCmd));
        VkCommandBufferBeginInfo scbbi{};
        scbbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        scbbi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(sCmd, &scbbi));
        vkCmdBindPipeline(sCmd, VK_PIPELINE_BIND_POINT_COMPUTE, sPipeline);
        vkCmdBindDescriptorSets(sCmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                sLayout, 0, 1, &sSet, 0, nullptr);
        vkCmdDispatch(sCmd, 4, 4, 1);
        VK_CHECK(vkEndCommandBuffer(sCmd));
        VkSubmitInfo ssi{};
        ssi.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        ssi.commandBufferCount = 1;
        ssi.pCommandBuffers = &sCmd;
        VK_CHECK(vkQueueSubmit(queue, 1, &ssi, VK_NULL_HANDLE));
        VK_CHECK(vkQueueWaitIdle(queue));
        void* sraw = nullptr;
        VK_CHECK(vkMapMemory(dev, sOut.memory, 0, sOut.size, 0, &sraw));
        const float* sr = static_cast<const float*>(sraw);
        float maxSnowHeight = 0.0f, maxSnowCombined = 0.0f;
        for (uint32_t i = 0; i < kSnowOut; ++i) {
            maxSnowHeight = std::max(maxSnowHeight, sr[4 * i + 0]);
            maxSnowCombined = std::max(maxSnowCombined, sr[4 * i + 1]);
            if (sr[4 * i + 0] > kTolerance || sr[4 * i + 1] > kTolerance) {
                if (bad < 8) {
                    std::fprintf(stderr,
                                 "snow ratio excess sample=%u height=%.4f combined=%.4f\n",
                                 i, sr[4 * i + 0], sr[4 * i + 1]);
                }
                ++bad;
            }
        }
        vkUnmapMemory(dev, sOut.memory);
        std::printf("max snow gradient/bound ratios: height=%.4f combined=%.4f (limit %.2f)\n",
                    maxSnowHeight, maxSnowCombined, kTolerance);

        vkDestroyBuffer(dev, sOut.buffer, nullptr);
        vkFreeMemory(dev, sOut.memory, nullptr);
        vkDestroyBuffer(dev, ubo.buffer, nullptr);
        vkFreeMemory(dev, ubo.memory, nullptr);
        vkDestroyDescriptorPool(dev, sPool, nullptr);
        vkDestroyPipeline(dev, sPipeline, nullptr);
        vkDestroyPipelineLayout(dev, sLayout, nullptr);
        vkDestroyDescriptorSetLayout(dev, sdsl, nullptr);
        vkDestroyShaderModule(dev, snowModule, nullptr);
    }

    vkDestroyCommandPool(dev, cmdPool, nullptr);
    vkDestroyDescriptorPool(dev, pool, nullptr);
    vkDestroyPipeline(dev, pipeline, nullptr);
    vkDestroyPipelineLayout(dev, layout, nullptr);
    vkDestroyDescriptorSetLayout(dev, dsl, nullptr);
    vkDestroyShaderModule(dev, module, nullptr);
    vkDestroyBuffer(dev, outBuf.buffer, nullptr);
    vkDestroyBuffer(dev, profBuf.buffer, nullptr);
    vkFreeMemory(dev, outBuf.memory, nullptr);
    vkFreeMemory(dev, profBuf.memory, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroyInstance(instance, nullptr);

    if (bad > 0) {
        std::fprintf(stderr, "FAILED: %u samples exceeded conservative bounds\n", bad);
        return 1;
    }
    std::printf("ok: SDF field gradients respect declared conservative bounds\n");
    return 0;
}
