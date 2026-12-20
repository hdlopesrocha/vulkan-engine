// Headless Vulkan compute validation + benchmark for the compressed GPU SDF
// table. Compresses synthetic source octrees through every representation
// (Recursive/Structural, Symbol/Dense, Fourier, Wavelet, LowRank, Hybrid,
// Progressive and exact OriginalTree), packs them, dispatches
// SdfCompressionValidation.comp over sample grids and compares GPU samples
// against the CPU SdfCompressedOctree::evaluateInstance reference. With
// --benchmark it also measures GPU evaluation time with timestamp queries.
//
// Build/run: scripts/test_sdf_compression_gpu.sh [--benchmark]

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

#include <glm/glm.hpp>

#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"
#include "src/geometry/octree/compression/SdfCompressionBenchmark.hpp"
#include "src/geometry/octree/compression/SdfAdaptiveQuantizedCompressor.hpp"
#include "src/geometry/octree/compression/SdfBlockFloatingPointCompressor.hpp"
#include "src/geometry/octree/compression/SdfLorenzoCompressor.hpp"
#include "src/geometry/octree/compression/SdfWaveletCompressor.hpp"
#include "src/geometry/octree/compression/SdfFourierCompressor.hpp"
#include "src/geometry/octree/compression/SdfGpuRuntimeStrategy.hpp"
#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"
#include "src/geometry/octree/compression/SdfGeometryTemplate.hpp"
#include "src/geometry/octree/compression/SdfProgressiveCompressor.hpp"
#include "src/geometry/octree/compression/SdfVolume.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuPacker.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuTable.hpp"
#include "src/geometry/octree/compression/gpu_types/SdfCompressedSceneGpuPacker.hpp"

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
    bi.size = std::max<VkDeviceSize>(size, 4);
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

void copyToHost(VkDevice dev, const Buffer& dst, const void* data,
                VkDeviceSize bytes) {
    void* mapped = nullptr;
    VK_CHECK(vkMapMemory(dev, dst.memory, 0, bytes, 0, &mapped));
    std::memcpy(mapped, data, static_cast<size_t>(bytes));
    vkUnmapMemory(dev, dst.memory);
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

struct Push {
    uint32_t instanceId = 0;
    uint32_t gridN = 8;
    int32_t lodLevel = -1;
    uint32_t mode = 0;
};

std::vector<glm::vec3> sampleLocalPoints(uint32_t gridN) {
    std::vector<glm::vec3> out;
    const uint32_t count = gridN * gridN * gridN;
    out.reserve(count);
    for (uint32_t z = 0; z < gridN; ++z)
        for (uint32_t y = 0; y < gridN; ++y)
            for (uint32_t x = 0; x < gridN; ++x) {
                out.emplace_back(
                    (static_cast<float>(x) + 0.5f) / static_cast<float>(gridN),
                    (static_cast<float>(y) + 0.5f) / static_cast<float>(gridN),
                    (static_cast<float>(z) + 0.5f) / static_cast<float>(gridN));
            }
    return out;
}

glm::vec3 localToWorld(const SdfSpatialInstance& inst, const glm::vec3& local) {
    return inst.localToWorld(local);
}

SdfCompressedOctree makeProgressiveDoc(const SdfSourceTree& source) {
    SdfVolume volume = source.extractVolumeInCube(source.rootCube, 8);
    if (!volume.valid()) return {};
    SdfCompressedOctree doc;
    SdfCompressionConfig config;
    config.preset = SdfCompressionPreset::Balanced;
    config.applyPreset(SdfCompressionPreset::Balanced);
    config.enabled = true;
    config.algorithm = SdfCompressionAlgorithm::Hybrid;
    config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
    doc.config = config;
    SdfGeometryTemplate tmpl;
    tmpl.kind = SdfRepresentationKind::Progressive;
    tmpl.progressive = SdfProgressiveCompressor::encode(volume, 2, 2, 0.02f);
    if (!tmpl.progressive.valid()) return {};
    for (int lvl = 0; lvl <= tmpl.progressive.levels; ++lvl) {
        SdfTemplateLod lod;
        lod.level = static_cast<uint32_t>(lvl);
        lod.kind = SdfRepresentationKind::Progressive;
        lod.gpuEvalCost = 2.2f;
        tmpl.lods.push_back(lod);
    }
    tmpl.errorBounds.maxSdfError = 0.04f;
    tmpl.errorBounds.conservativeError = 0.04f;
    tmpl.errorBounds.lipschitzEstimate = 1.0f;
    tmpl.gpuEvalCost = 2.2f;
    const uint32_t tid = doc.addTemplate(std::move(tmpl));
    SdfSpatialInstance inst;
    inst.templateId = tid;
    inst.position = source.rootCube.getMin();
    inst.scale = glm::vec3(source.rootCube.getLengthX());
    inst.sourceNode = static_cast<uint32_t>(source.rootIndex);
    doc.rootTemplate = tid;
    doc.rootInstance = doc.addInstance(inst);
    doc.stats.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    doc.stats.sourceNodes = source.nodes.size();
    doc.stats.compressedBytes = doc.templates[0].payloadBytes() +
                                sizeof(SdfSpatialInstance);
    doc.stats.compressionRatio = doc.stats.compressedBytes > 0
        ? static_cast<double>(doc.stats.originalBytes) /
          static_cast<double>(doc.stats.compressedBytes)
        : 1.0;
    return doc;
}

SdfCompressedOctree makeOriginalTreeDoc(const SdfSourceTree& source) {
    SdfCompressedOctree doc;
    SdfSourceTree localTree;
    localTree.rootCube = BoundingCube(glm::vec3(0.0f), 1.0f);
    localTree.rootIndex = source.rootIndex;
    localTree.nodes = source.nodes;
    const float cubeLength = std::max(source.rootCube.getLengthX(), 1.0e-6f);
    for (SdfSourceNode& node : localTree.nodes)
        for (float& v : node.sdf)
            if (std::isfinite(v)) v /= cubeLength;
    localTree.refreshCubes();
    SdfGeometryTemplate tmpl;
    tmpl.kind = SdfRepresentationKind::Original;
    tmpl.originalSource = localTree;
    SdfTemplateLod lod;
    lod.level = 0;
    lod.kind = SdfRepresentationKind::Original;
    tmpl.lods.push_back(lod);
    tmpl.errorBounds.lipschitzEstimate = 1.0f;
    const uint32_t tid = doc.addTemplate(std::move(tmpl));
    SdfSpatialInstance inst;
    inst.templateId = tid;
    inst.position = source.rootCube.getMin();
    inst.scale = glm::vec3(source.rootCube.getLengthX());
    inst.sourceNode = static_cast<uint32_t>(source.rootIndex);
    doc.rootTemplate = tid;
    doc.rootInstance = doc.addInstance(inst);
    return doc;
}

SdfCompressedOctree makeSingleTemplateDoc(SdfGeometryTemplate tmpl,
                                          const SdfCompressionConfig& config) {
    SdfCompressedOctree doc;
    doc.config = config;
    SdfTemplateLod lod;
    lod.level = 0;
    lod.kind = tmpl.kind;
    lod.maxSdfError = tmpl.errorBounds.maxSdfError;
    lod.rmsSdfError = tmpl.errorBounds.rmsSdfError;
    lod.surfaceErrorEstimate = tmpl.errorBounds.surfaceDisplacement;
    lod.gpuEvalCost = tmpl.gpuEvalCost;
    if (tmpl.lods.empty()) tmpl.lods.push_back(lod);
    if (tmpl.localMax.x <= tmpl.localMin.x) {
        tmpl.localMin = glm::vec3(0.0f);
        tmpl.localMax = glm::vec3(1.0f);
    }
    tmpl.errorBounds.lipschitzEstimate =
        std::max(tmpl.errorBounds.lipschitzEstimate, 1.0f);
    tmpl.errorBounds.conservativeError =
        std::max(tmpl.errorBounds.maxSdfError,
                 tmpl.errorBounds.conservativeError);
    const uint32_t tid = doc.addTemplate(std::move(tmpl));
    SdfSpatialInstance inst;
    inst.templateId = tid;
    inst.position = glm::vec3(-1.0f);
    inst.scale = glm::vec3(2.0f);
    inst.sourceNode = 0;
    doc.rootTemplate = tid;
    doc.rootInstance = doc.addInstance(inst);
    doc.stats.originalBytes = 0;
    doc.stats.sourceNodes = 1;
    doc.stats.compressedBytes = doc.templates[0].payloadBytes() +
                                sizeof(SdfSpatialInstance);
    doc.stats.compressionRatio = 1.0;
    return doc;
}

SdfVolume normalizedRootVolume(const SdfSourceTree& source, int resolution) {
    SdfVolume volume = source.extractVolumeInCube(source.rootCube, resolution);
    const float cubeLength = std::max(source.rootCube.getLengthX(), 1.0e-6f);
    for (float& v : volume.samples())
        if (std::isfinite(v)) v /= cubeLength;
    return volume;
}

std::string quotedName(const std::string& s) { return s; }

} // namespace

int main(int argc, char** argv) {
    bool benchmark = false;
    const char* spvPath =
        "bin/shaders/computation/octree/SdfCompressionValidation.comp.spv";
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--benchmark") benchmark = true;
        else if (argv[i][0] != '-') spvPath = argv[i];
    }

    // ── Build source trees and compressed documents for every encoding ──
    SdfSourceTree source = SdfCompressionBenchmark::makeSyntheticSourceTree(1);
    SdfSourceTree sourceDepth2 = SdfCompressionBenchmark::makeSyntheticSourceTree(2);
    std::vector<std::pair<std::string, SdfCompressedOctree>> docs;
    auto addCompressed = [&](const char* name, SdfSourceTree& tree,
                             SdfCompressionAlgorithm algorithm) {
        SdfCompressionConfig config;
        config.preset = SdfCompressionPreset::Balanced;
        config.applyPreset(SdfCompressionPreset::Balanced);
        config.enabled = true;
        config.algorithm = algorithm;
        config.allowExplicitMethodNoSavings = true;
        config.maxSdfError = 0.05f;
        config.rmsErrorThreshold = 0.03f;
        config.maxSurfaceDisplacement = 0.05f;
        config.maxNormalDeviationDegrees = 25.0f;
        config.samplingDensity = 8;
        config.maxCompressionDepth = 1;
        config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
        config.compactStructuralTopology = true;
        config.mortonDenseLayout = false;
        SdfCompressedOctree doc = SdfCompressionEngine::compress(tree, config);
        if (doc.validate()) docs.emplace_back(name, std::move(doc));
    };
    addCompressed("Recursive", source, SdfCompressionAlgorithm::Recursive);
    addCompressed("Symbol", source, SdfCompressionAlgorithm::Symbol);
    addCompressed("Fourier", source, SdfCompressionAlgorithm::Fourier);
    addCompressed("Wavelet", source, SdfCompressionAlgorithm::Wavelet);
    addCompressed("LowRank", source, SdfCompressionAlgorithm::LowRank);
    addCompressed("Hybrid", sourceDepth2, SdfCompressionAlgorithm::Hybrid);
    {
        SdfCompressedOctree doc = makeProgressiveDoc(source);
        if (doc.validate()) docs.emplace_back("Progressive", std::move(doc));
    }
    {
        SdfCompressedOctree doc = makeOriginalTreeDoc(source);
        if (doc.validate()) docs.emplace_back("OriginalTree", std::move(doc));
    }
    {
        SdfCompressionConfig config;
        config.applyPreset(SdfCompressionPreset::Balanced);
        config.enabled = true;
        config.maxSdfError = 0.03f;
        config.rmsErrorThreshold = 0.02f;
        config.maxSurfaceDisplacement = 0.03f;
        config.maxNormalDeviationDegrees = 25.0f;
        config.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
        config.compactStructuralTopology = true;
        config.bfpBlockSize = 4;
        config.bfpMantissaBits = 0;
        config.adaptiveQuantBits = 0;
        const SdfVolume volume = normalizedRootVolume(source, 8);
        SdfGeometryTemplate lor;
        lor.kind = SdfRepresentationKind::Lorenzo;
        lor.lorenzo = SdfLorenzoCompressor::encode(volume, config);
        if (lor.lorenzo.valid()) {
            SdfCompressedOctree doc = makeSingleTemplateDoc(lor, config);
            if (doc.validate()) docs.emplace_back("Lorenzo", std::move(doc));
        }
        SdfGeometryTemplate bf;
        bf.kind = SdfRepresentationKind::BlockFloat;
        bf.blockFloat = SdfBlockFloatingPointCompressor::encode(volume, config);
        if (bf.blockFloat.valid()) {
            SdfCompressedOctree doc = makeSingleTemplateDoc(bf, config);
            if (doc.validate()) docs.emplace_back("BlockFloat", std::move(doc));
        }
        SdfGeometryTemplate aq;
        aq.kind = SdfRepresentationKind::AdaptiveQuant;
        aq.adaptiveQuant = SdfAdaptiveQuantizedCompressor::encode(volume, config);
        if (aq.adaptiveQuant.valid()) {
            SdfCompressedOctree doc = makeSingleTemplateDoc(aq, config);
            if (doc.validate()) docs.emplace_back("AdaptiveQuant", std::move(doc));
        }
        SdfGeometryTemplate dense;
        dense.kind = SdfRepresentationKind::Symbol;
        dense.canonicalVolume = volume;
        SdfCompressionConfig mortonConfig = config;
        mortonConfig.mortonDenseLayout = true;
        SdfCompressedOctree mortonDoc = makeSingleTemplateDoc(dense, mortonConfig);
        if (mortonDoc.validate()) docs.emplace_back("MortonDense", std::move(mortonDoc));
        SdfGeometryTemplate fourier;
        fourier.kind = SdfRepresentationKind::Fourier;
        fourier.fourier = SdfFourierCompressor::encode(volume, config);
        if (fourier.fourier.valid()) {
            SdfCompressionConfig fourierConfig = config;
            fourierConfig.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
            SdfCompressedOctree doc =
                makeSingleTemplateDoc(fourier, fourierConfig);
            if (doc.validate()) docs.emplace_back("FourierDirect", std::move(doc));
        }
        SdfGeometryTemplate pre;
        pre.kind = SdfRepresentationKind::Wavelet;
        pre.wavelet = SdfWaveletCompressor::encode(volume, config);
        if (pre.wavelet.valid()) {
            SdfCompressionConfig preConfig = config;
            preConfig.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Predecoded;
            preConfig.predecodeResolution = 8;
            SdfCompressedOctree doc = makeSingleTemplateDoc(pre, preConfig);
            if (doc.validate()) docs.emplace_back("Predecoded", std::move(doc));
        }
        SdfGeometryTemplate compact;
        compact.kind = SdfRepresentationKind::Structural;
        compact.structural.valid = true;
        for (int i = 0; i < 8; ++i) {
            compact.structural.sdf[i] = static_cast<float>(i) * 0.1f - 0.35f;
            compact.structural.children[i] = -1;
        }
        compact.structural.childMask = 0u;
        SdfCompressionConfig compactConfig = config;
        compactConfig.compactStructuralTopology = true;
        SdfCompressedOctree compactDoc =
            makeSingleTemplateDoc(compact, compactConfig);
        if (compactDoc.validate()) {
            docs.emplace_back("CompactStruct", std::move(compactDoc));
        }
    }
    if (docs.empty()) {
        std::fprintf(stderr, "No compressed documents generated\n");
        return 1;
    }

    // ── Vulkan setup ────────────────────────────────────────────────────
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

    // Set 0: output buffer; set 1: empty layout; set 2: compressed table.
    VkDescriptorSetLayoutBinding outBinding{};
    outBinding.binding = 0;
    outBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    outBinding.descriptorCount = 1;
    outBinding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo outDli{};
    outDli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    outDli.bindingCount = 1;
    outDli.pBindings = &outBinding;
    VkDescriptorSetLayout outLayout = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &outDli, nullptr, &outLayout));

    VkDescriptorSetLayout emptyLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayoutCreateInfo emptyDli{};
    emptyDli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    emptyDli.bindingCount = 0;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &emptyDli, nullptr, &emptyLayout));

    VkDescriptorSetLayoutBinding tableBinding{};
    tableBinding.binding = 2;
    tableBinding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    tableBinding.descriptorCount = 1;
    tableBinding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    VkDescriptorSetLayoutCreateInfo tableDli{};
    tableDli.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    tableDli.bindingCount = 1;
    tableDli.pBindings = &tableBinding;
    VkDescriptorSetLayout tableLayout = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &tableDli, nullptr, &tableLayout));

    const VkDescriptorSetLayout setLayouts[3] = {outLayout, emptyLayout, tableLayout};
    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    pcr.offset = 0;
    pcr.size = sizeof(Push);
    VkPipelineLayoutCreateInfo pli{};
    pli.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pli.setLayoutCount = 3;
    pli.pSetLayouts = setLayouts;
    pli.pushConstantRangeCount = 1;
    pli.pPushConstantRanges = &pcr;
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

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 512;
    VkDescriptorPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    poolInfo.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    poolInfo.maxSets = 512;
    poolInfo.poolSizeCount = 1;
    poolInfo.pPoolSizes = &poolSize;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VK_CHECK(vkCreateDescriptorPool(dev, &poolInfo, nullptr, &pool));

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

    const uint32_t kGridN = 6;
    const uint32_t kSampleCount = kGridN * kGridN * kGridN;
    const std::vector<glm::vec3> samples = sampleLocalPoints(kGridN);
    Buffer outBuf = makeBuffer(phys, dev, sizeof(float) * kSampleCount,
                               VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
    VkDescriptorSet outSet = VK_NULL_HANDLE;
    {
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &outLayout;
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &outSet));
        VkDescriptorBufferInfo bi{outBuf.buffer, 0, outBuf.size};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = outSet;
        w.dstBinding = 0;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);
    }

    // Timestamp query pool (used only by --benchmark).
    VkQueryPool queryPool = VK_NULL_HANDLE;
    {
        VkQueryPoolCreateInfo qpi{};
        qpi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        qpi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qpi.queryCount = 2;
        VK_CHECK(vkCreateQueryPool(dev, &qpi, nullptr, &queryPool));
    }

    auto dispatch = [&](const SdfCompressedGpuTable& table, uint32_t instanceId,
                        Push push, uint32_t count) {
        const std::vector<uint32_t> words = table.serializeWords();
        Buffer tableBuf = makeBuffer(
            phys, dev, words.size() * sizeof(uint32_t),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        copyToHost(dev, tableBuf, words.data(), words.size() * sizeof(uint32_t));
        VkDescriptorSet tableSet = VK_NULL_HANDLE;
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &tableLayout;
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, &tableSet));
        VkDescriptorBufferInfo bi{tableBuf.buffer, 0, tableBuf.size};
        VkWriteDescriptorSet w{};
        w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w.dstSet = tableSet;
        w.dstBinding = 2;
        w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &bi;
        vkUpdateDescriptorSets(dev, 1, &w, 0, nullptr);

        VkCommandBufferBeginInfo begin{};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK_CHECK(vkBeginCommandBuffer(cmd, &begin));
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0,
                                1, &outSet, 0, nullptr);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 2,
                                1, &tableSet, 0, nullptr);
        push.instanceId = instanceId;
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(Push), &push);
        vkCmdDispatch(cmd, (count + 63u) / 64u, 1, 1);
        VK_CHECK(vkEndCommandBuffer(cmd));
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cmd;
        VK_CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
        VK_CHECK(vkQueueWaitIdle(queue));
        vkDestroyBuffer(dev, tableBuf.buffer, nullptr);
        vkFreeMemory(dev, tableBuf.memory, nullptr);
        vkFreeDescriptorSets(dev, pool, 1, &tableSet);
    };

    // ── Validation: all encodings and multi-LOD instances ───────────────
    float worstError = 0.0f;
    int checkedValues = 0;
    int failedInstances = 0;
    for (const auto& entry : docs) {
        const SdfCompressedGpuTable table =
            SdfCompressedGpuPacker::pack(entry.second);
        if (!table.valid()) {
            std::fprintf(stderr, "FAIL: packed table invalid for %s\n",
                         entry.first.c_str());
            ++failedInstances;
            continue;
        }
        const size_t instanceLimit = std::min<size_t>(entry.second.instances.size(), 2);
        for (size_t ii = 0; ii < instanceLimit; ++ii) {
            const SdfSpatialInstance& inst = entry.second.instances[ii];
            std::vector<int> lods = {-1};
            const SdfGeometryTemplate* tmpl =
                entry.second.templateById(inst.templateId);
            if (tmpl && tmpl->lods.size() > 1u)
                lods.push_back(static_cast<int>(tmpl->lods.back().level));
            for (int lod : lods) {
                Push push;
                push.gridN = kGridN;
                push.lodLevel = lod;
                push.mode = 0;
                dispatch(table, static_cast<uint32_t>(ii), push, kSampleCount);
                void* mapped = nullptr;
                VK_CHECK(vkMapMemory(dev, outBuf.memory, 0,
                                     sizeof(float) * kSampleCount, 0, &mapped));
                const float* gpu = static_cast<const float*>(mapped);
                float maxError = 0.0f;
                for (uint32_t s = 0; s < kSampleCount; ++s) {
                    const glm::vec3 world = inst.localToWorld(samples[s]);
                    const float cpu = entry.second.evaluateInstance(inst, world, lod);
                    const float g = gpu[s];
                    ++checkedValues;
                    if (std::isfinite(cpu) && std::isfinite(g)) {
                        const float e = std::fabs(cpu - g);
                        if (e > maxError) maxError = e;
                    } else if (cpu != g) {
                        // Accept the common large finite sentinel mismatch.
                        if (!(cpu > 1e20f && g > 1e20f)) {
                            maxError = 1.0e30f;
                        }
                    }
                }
                vkUnmapMemory(dev, outBuf.memory);
                worstError = std::max(worstError, maxError);
                const float tolerance = 2.5e-2f;
                if (!(maxError <= tolerance)) {
                    std::fprintf(stderr,
                                 "FAIL: %s instance %zu lod %d max error %.6g > %.6g\n",
                                 entry.first.c_str(), ii, lod, maxError, tolerance);
                    ++failedInstances;
                }
            }
        }
        const uint32_t firstEncoding = table.templates.empty()
            ? 99u : table.templates.front().encoding;
        std::printf("validated %-12s templates=%zu instances=%zu words=%zu encoding=%s\n",
                    entry.first.c_str(), table.templates.size(),
                    table.instances.size(), table.serializeWords().size(),
                    sdfCompressedGpuEncodingName(
                        static_cast<SdfCompressedGpuEncoding>(firstEncoding)));
    }
    // ── Combined scene-root dispatch validation (two docs, sparse roots) ──
    {
        SdfCompressionConfig sceneConfig;
        sceneConfig.enabled = true;
        sceneConfig.automaticLod = false;
        sceneConfig.explicitLod = false;
        const std::vector<const SdfCompressedOctree*> sceneDocs = {
            &docs[0].second, &docs[1].second};
        const std::vector<uint32_t> rootIndices = {0u, 3u};
        const SdfCompressedGpuTable sceneTable =
            SdfCompressedSceneGpuPacker::pack(sceneDocs, rootIndices, 4u,
                                              sceneConfig);
        if (!sceneTable.valid() || sceneTable.roots.size() != 4u ||
            sceneTable.roots[0].flags == 0u || sceneTable.roots[3].flags == 0u) {
            std::fprintf(stderr, "FAIL: scene compressed table packing invalid\n");
            ++failedInstances;
        } else {
            for (size_t k = 0; k < sceneDocs.size(); ++k) {
                const SdfCompressedOctree& doc = *sceneDocs[k];
                if (doc.instances.empty()) continue;
                const SdfSpatialInstance& inst = doc.instances.front();
                Push push;
                push.gridN = kGridN;
                push.lodLevel = -1;
                push.mode = 2;
                dispatch(sceneTable, rootIndices[k], push, kSampleCount);
                void* mapped = nullptr;
                VK_CHECK(vkMapMemory(dev, outBuf.memory, 0,
                                     sizeof(float) * kSampleCount, 0, &mapped));
                const float* gpu = static_cast<const float*>(mapped);
                float maxError = 0.0f;
                for (uint32_t s = 0; s < kSampleCount; ++s) {
                    const glm::vec3 world = inst.localToWorld(samples[s]);
                    const float cpu = doc.evaluate(world, -1);
                    const float g = gpu[s];
                    ++checkedValues;
                    if (std::isfinite(cpu) && std::isfinite(g)) {
                        maxError = std::max(maxError, std::fabs(cpu - g));
                    } else if (!(cpu > 1e20f && g > 1e20f)) {
                        maxError = 1.0e30f;
                    }
                }
                vkUnmapMemory(dev, outBuf.memory);
                worstError = std::max(worstError, maxError);
                if (!(maxError <= 2.5e-2f)) {
                    std::fprintf(stderr,
                                 "FAIL: scene root %u (%s) max error %.6g\n",
                                 rootIndices[k], docs[k].first.c_str(),
                                 maxError);
                    ++failedInstances;
                }
            }
            std::printf("validated scene roots 0,3 templates=%zu instances=%zu "
                        "words=%zu\n",
                        sceneTable.templates.size(),
                        sceneTable.instances.size(),
                        sceneTable.serializeWords().size());
        }
    }

    std::printf("GPU compression validation: %d samples checked, max error %.6g, failed=%d\n",
                checkedValues, worstError, failedInstances);

    // ── Optional GPU benchmark with timestamp queries ────────────────────
    if (benchmark) {
        const uint32_t kBenchCount = 65536u;
        const uint32_t kReps = 12u;
        std::printf("GPU compression benchmark: %u samples x %u reps (mode 1 hashed local samples, timestampPeriod=%.3f ns)\n",
                    kBenchCount, kReps,
                    static_cast<double>(props.limits.timestampPeriod));
        std::printf("variant             encoding           tableKiB    gpu_ms_per_dispatch  gpu_ns_per_eval  evals\n");
        struct BenchCase {
            std::string label;
            const SdfCompressedOctree* doc;
            SdfCompressionConfig config;
        };
        std::vector<BenchCase> cases;
        for (const auto& entry : docs) {
            SdfCompressionConfig autoCfg = entry.second.config;
            autoCfg.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Auto;
            SdfCompressionConfig directCfg = entry.second.config;
            directCfg.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::DirectCompressed;
            SdfCompressionConfig preCfg = entry.second.config;
            preCfg.gpuRuntimeStrategy = SdfGpuRuntimeStrategy::Predecoded;
            preCfg.predecodeResolution = 8;
            const bool structural = !entry.second.templates.empty() &&
                entry.second.templates.front().kind == SdfRepresentationKind::Structural;
            if (entry.first == "MortonDense") {
                SdfCompressionConfig linearCfg = directCfg;
                linearCfg.mortonDenseLayout = false;
                cases.push_back({entry.first + "/linear", &entry.second, linearCfg});
                cases.push_back({entry.first + "/morton", &entry.second, directCfg});
                continue;
            }
            if (structural) {
                cases.push_back({entry.first + "/direct", &entry.second, directCfg});
                continue;
            }
            if (entry.first == "Symbol" || entry.first == "OriginalTree") {
                cases.push_back({entry.first + "/direct", &entry.second, directCfg});
                continue;
            }
            cases.push_back({entry.first + "/direct", &entry.second, directCfg});
            cases.push_back({entry.first + "/predecoded", &entry.second, preCfg});
            if (entry.first == "Hybrid" || entry.first == "Wavelet") {
                cases.push_back({entry.first + "/auto", &entry.second, autoCfg});
            }
        }
        for (const BenchCase& bc : cases) {
            const SdfCompressedGpuTable table =
                SdfCompressedGpuPacker::pack(*bc.doc, bc.config);
            if (!table.valid() || table.instances.empty()) continue;
            const std::vector<uint32_t> words = table.serializeWords();
            Buffer tableBuf = makeBuffer(
                phys, dev, words.size() * sizeof(uint32_t),
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
            copyToHost(dev, tableBuf, words.data(), words.size() * sizeof(uint32_t));
            Buffer benchOut = makeBuffer(
                phys, dev, sizeof(float) * kBenchCount,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
            VkDescriptorSet tableSet = VK_NULL_HANDLE;
            VkDescriptorSet outBenchSet = VK_NULL_HANDLE;
            VkDescriptorSetAllocateInfo tai{};
            tai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            tai.descriptorPool = pool;
            tai.descriptorSetCount = 1;
            tai.pSetLayouts = &tableLayout;
            VK_CHECK(vkAllocateDescriptorSets(dev, &tai, &tableSet));
            VkDescriptorSetAllocateInfo oai{};
            oai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
            oai.descriptorPool = pool;
            oai.descriptorSetCount = 1;
            oai.pSetLayouts = &outLayout;
            VK_CHECK(vkAllocateDescriptorSets(dev, &oai, &outBenchSet));
            VkDescriptorBufferInfo tbi{tableBuf.buffer, 0, tableBuf.size};
            VkWriteDescriptorSet tw{};
            tw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            tw.dstSet = tableSet;
            tw.dstBinding = 2;
            tw.descriptorCount = 1;
            tw.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            tw.pBufferInfo = &tbi;
            vkUpdateDescriptorSets(dev, 1, &tw, 0, nullptr);
            VkDescriptorBufferInfo obi{benchOut.buffer, 0, benchOut.size};
            VkWriteDescriptorSet ow{};
            ow.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            ow.dstSet = outBenchSet;
            ow.dstBinding = 0;
            ow.descriptorCount = 1;
            ow.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            ow.pBufferInfo = &obi;
            vkUpdateDescriptorSets(dev, 1, &ow, 0, nullptr);

            const uint32_t instanceCount = static_cast<uint32_t>(
                std::min<size_t>(table.instances.size(), 8));
            const uint32_t totalEvals = kBenchCount * kReps * instanceCount;
            Push push;
            push.gridN = 1;
            push.lodLevel = -1;
            push.mode = 1;
            VkCommandBufferBeginInfo begin{};
            begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
            VK_CHECK(vkBeginCommandBuffer(cmd, &begin));
            vkCmdResetQueryPool(cmd, queryPool, 0, 2);
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                                queryPool, 0);
            for (uint32_t rep = 0; rep < kReps; ++rep) {
                for (uint32_t instId = 0; instId < instanceCount; ++instId) {
                    push.instanceId = instId;
                    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                            layout, 0, 1, &outBenchSet, 0, nullptr);
                    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE,
                                            layout, 2, 1, &tableSet, 0, nullptr);
                    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_COMPUTE_BIT,
                                       0, sizeof(Push), &push);
                    vkCmdDispatch(cmd, (kBenchCount + 63u) / 64u, 1, 1);
                }
            }
            vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                                queryPool, 1);
            VK_CHECK(vkEndCommandBuffer(cmd));
            VkSubmitInfo si{};
            si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            si.commandBufferCount = 1;
            si.pCommandBuffers = &cmd;
            VK_CHECK(vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE));
            VK_CHECK(vkQueueWaitIdle(queue));
            uint64_t ts[2] = {0, 0};
            VK_CHECK(vkGetQueryPoolResults(dev, queryPool, 0, 2,
                                           sizeof(ts), ts, sizeof(uint64_t),
                                           VK_QUERY_RESULT_64_BIT |
                                               VK_QUERY_RESULT_WAIT_BIT));
            const double ns =
                static_cast<double>(ts[1] > ts[0] ? ts[1] - ts[0] : 0) *
                static_cast<double>(props.limits.timestampPeriod);
            const double calls = static_cast<double>(kReps * instanceCount);
            const double nsPerDispatch = ns / std::max(calls, 1.0);
            const double nsPerEval = ns / std::max(static_cast<double>(totalEvals), 1.0);
            const char* encodingName = table.templates.empty() ? "Unknown"
                : sdfCompressedGpuEncodingName(static_cast<SdfCompressedGpuEncoding>(
                      table.templates.front().encoding));
            const double tableKiB =
                static_cast<double>(table.memoryBytes()) / 1024.0;
            std::printf("%-19s %-18s %10.3f %20.3f %18.2f %12u\n",
                        bc.label.c_str(), encodingName, tableKiB,
                        nsPerDispatch / 1.0e6, nsPerEval, totalEvals);
            vkDestroyBuffer(dev, benchOut.buffer, nullptr);
            vkFreeMemory(dev, benchOut.memory, nullptr);
            vkDestroyBuffer(dev, tableBuf.buffer, nullptr);
            vkFreeMemory(dev, tableBuf.memory, nullptr);
            vkFreeDescriptorSets(dev, pool, 1, &tableSet);
            vkFreeDescriptorSets(dev, pool, 1, &outBenchSet);
        }
    }

    vkDestroyQueryPool(dev, queryPool, nullptr);
    vkDestroyBuffer(dev, outBuf.buffer, nullptr);
    vkFreeMemory(dev, outBuf.memory, nullptr);
    vkDestroyCommandPool(dev, cmdPool, nullptr);
    vkDestroyPipeline(dev, pipeline, nullptr);
    vkDestroyPipelineLayout(dev, layout, nullptr);
    vkDestroyDescriptorPool(dev, pool, nullptr);
    vkDestroyDescriptorSetLayout(dev, outLayout, nullptr);
    vkDestroyDescriptorSetLayout(dev, emptyLayout, nullptr);
    vkDestroyDescriptorSetLayout(dev, tableLayout, nullptr);
    vkDestroyShaderModule(dev, module, nullptr);
    vkDestroyDevice(dev, nullptr);
    vkDestroyInstance(instance, nullptr);
    return failedInstances == 0 ? 0 : 1;
}
