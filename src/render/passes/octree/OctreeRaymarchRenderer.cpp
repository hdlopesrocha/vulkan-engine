#include "src/render/passes/octree/OctreeRaymarchRenderer.hpp"

#include "src/render/passes/octree/ProceduralShadeMode.hpp"
#include "src/render/passes/octree/TileLocalPrimaryOrder.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchShaderContract.hpp"
#include "src/geometry/octree/raymarch/progressive/ProgressiveRaymarchTableValidator.hpp"

#include <chrono>

#include "src/render/scene/RendererUtils.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/CommandBufferState.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/render/gpu/pipeline/PipelinePriority.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/geometry/physics/SdfWallDestructionSimulation.hpp"
#include "src/geometry/physics/SdfMasonryWallSimulation.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>

namespace {
constexpr size_t kNodeBytes = sizeof(OctreeRaymarchNode);
constexpr size_t kRootBytes = sizeof(OctreeRaymarchRoot);

// T8 diff granularity: one page per 64 KiB of node records (~683 records).
// Changed pages are merged into byte ranges; a changed root slice is a handful
// of pages, while an index-shifting splice turns most tail pages different and
// is promoted to the full host upload instead of hundreds of copy regions.
constexpr VkDeviceSize kStagingPageBytes = 64 * 1024;
// Compressed scene tables are much smaller than node tables; a 16 KiB page
// granularity stages fewer bytes for incremental compressor/config edits.
constexpr VkDeviceSize kCompressedPageBytes = 16 * 1024;
// More scattered ranges than this are cheaper as one full staging gather +
// one buffer copy than as many vkCmdCopyBuffer regions.
constexpr size_t kMaxPartialRanges = 256;
// Changed bytes above this fraction of the node buffer take the full path: the
// unchanged remainder no longer pays for the extra bookkeeping.
constexpr double kPartialByteFraction = 0.75;

struct UploadRange {
    VkDeviceSize offset = 0;
    VkDeviceSize size = 0;
};

void pushMergedRange(std::vector<UploadRange>& ranges, VkDeviceSize offset,
                     VkDeviceSize size) {
    if (size == 0) return;
    if (!ranges.empty()) {
        UploadRange& back = ranges.back();
        if (back.offset + back.size == offset) {
            back.size += size;
            return;
        }
    }
    ranges.push_back({offset, size});
}

// Append the complement of `changed` inside [0, bytes) (changed is sorted,
// merged and non-overlapping). Zero-size ranges are never produced.
void appendComplementRanges(const std::vector<UploadRange>& changed,
                            VkDeviceSize bytes,
                            std::vector<UploadRange>& out) {
    VkDeviceSize cursor = 0;
    for (const UploadRange& range : changed) {
        if (range.offset >= bytes) break;
        const VkDeviceSize end = std::min(bytes, range.offset + range.size);
        if (range.offset > cursor)
            out.push_back({cursor, range.offset - cursor});
        cursor = std::max(cursor, end);
    }
    if (cursor < bytes) out.push_back({cursor, bytes - cursor});
}

// "76.4%" into a caller buffer: logs must not leave std::cout in fixed /
// setprecision state for every later line.
void formatPercent(char* out, size_t outSize, size_t value, size_t cap) {
    const double pct = cap == 0 ? 0.0
                                : 100.0 * static_cast<double>(value) /
                                      static_cast<double>(cap);
    std::snprintf(out, outSize, "%.1f%%", pct);
}

// T10: the six SPIR-V modules every raymarch pipeline is built from, in a
// fixed order. Their combined FNV-1a 64 identifies the shader variant: any
// edit and `make shaders` changes it, so one run log states which variant its
// per-pipeline compile times belong to and the pipeline-cache snapshot script
// can key a cache file per variant. Paths are relative to the app CWD (bin/),
// exactly like getOrCreateShaderModule().
constexpr std::array<const char*, 6> kPipelineModules = {
    "shaders/renderer/Fullscreen.vert.spv",
    "shaders/renderer/octree/OctreeRaymarchTelemetry.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTrace.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchShade.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchWaterShade.frag.spv",
    "shaders/computation/octree/OctreeDerive.comp.spv",
};

// Compile-time octree shader variant modules (index 0 = flat, 1 = procedural).
// The flat modules are compiled with -DOCTREE_NO_PROCEDURAL_SDF; the
// procedural modules are the base sources (with the trace/telemetry source
// additionally compiled geometry-only for the march field).
constexpr std::array<const char*, 4> kTraceModulePaths = {
    "shaders/renderer/octree/OctreeRaymarchTraceFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTrace.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTraceCompressedFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTraceCompressed.frag.spv",
};
// Experimental SVSO trace variant (procedural geometry-only source plus the
// VirtualSdfOctree.glsl module). Compiled lazily only when requested.
constexpr const char* kVirtualTraceModulePath =
    "shaders/renderer/octree/OctreeRaymarchVirtualTrace.frag.spv";
constexpr std::array<const char*, 4> kShadeModulePaths = {
    "shaders/renderer/octree/OctreeRaymarchShadeFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchShade.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchShadeCompressedFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchShadeCompressed.frag.spv",
};
constexpr const char* kVehicleCompactFlatShadePath =
    "shaders/renderer/octree/OctreeRaymarchShadeFlatVehicle.frag.spv";
constexpr const char* kCharacterCompactFlatShadePath =
    "shaders/renderer/octree/OctreeRaymarchShadeFlatCharacter.frag.spv";
constexpr std::array<const char*, 4> kWaterShadeModulePaths = {
    "shaders/renderer/octree/OctreeRaymarchWaterShadeFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchWaterShade.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchWaterShadeCompressedFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchWaterShadeCompressed.frag.spv",
};
constexpr std::array<const char*, 4> kTelemetryModulePaths = {
    "shaders/renderer/octree/OctreeRaymarchTelemetryFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTelemetry.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTelemetryCompressedFlat.frag.spv",
    "shaders/renderer/octree/OctreeRaymarchTelemetryCompressed.frag.spv",
};

const char* shaderVariantName(uint32_t variant) {
    switch (variant) {
        case 0u: return "flat";
        case 1u: return "procedural";
        case 2u: return "compressed-flat";
        case 3u: return "compressed-procedural";
        default: return "unknown";
    }
}

struct ModuleFingerprint {
    const char* path = nullptr;
    VkDeviceSize bytes = 0;  // 0 = not readable from the CWD
};

// FNV-1a 64 over one module's bytes. Returns false when the file cannot be
// read (a caller-supplied module cache may have been seeded another way); the
// fingerprint then only covers the modules that exist, and the size column
// shows `missing`.
bool hashModuleFile(const char* path, uint64_t& hash, VkDeviceSize& bytes) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) return false;
    const std::streamoff size = file.tellg();
    if (size < 0) return false;
    file.seekg(0);
    uint64_t h = 1469598103934665603ull;
    constexpr size_t kChunk = 64 * 1024;
    std::array<char, kChunk> buffer{};
    std::streamoff remaining = size;
    while (remaining > 0) {
        const size_t want = static_cast<size_t>(
            std::min<std::streamoff>(remaining, static_cast<std::streamoff>(kChunk)));
        file.read(buffer.data(), static_cast<std::streamsize>(want));
        const std::streamsize got = file.gcount();
        if (got <= 0) break;
        for (std::streamsize i = 0; i < got; ++i)
            h = (h ^ static_cast<unsigned char>(buffer[static_cast<size_t>(i)])) *
                1099511628211ull;
        remaining -= got;
    }
    if (remaining != 0) return false;
    hash = h;
    bytes = static_cast<VkDeviceSize>(size);
    return true;
}

// Combined variant fingerprint + per-module sizes for the T10 log line.
std::array<ModuleFingerprint, kPipelineModules.size()> fingerprintModules(
    uint64_t& variantHash) {
    std::array<ModuleFingerprint, kPipelineModules.size()> out{};
    variantHash = 1469598103934665603ull;
    for (size_t i = 0; i < kPipelineModules.size(); ++i) {
        out[i].path = kPipelineModules[i];
        uint64_t moduleHash = 0;
        VkDeviceSize bytes = 0;
        if (hashModuleFile(kPipelineModules[i], moduleHash, bytes)) {
            out[i].bytes = bytes;
            // Mix the per-module hash so the combination is order-sensitive
            // and never collapses two different module sets.
            variantHash = (variantHash ^ moduleHash) * 1099511628211ull;
        } else {
            variantHash = (variantHash ^ 0x9e3779b97f4a7c15ull) *
                          1099511628211ull;
        }
    }
    return out;
}

uint64_t elapsedMs(const std::chrono::steady_clock::time_point& start) {
    return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                     std::chrono::steady_clock::now() - start)
                                     .count());
}
} // namespace

namespace {

// Unique task keys for the unified async pipeline compiler. Each renderer
// instance requests the procedural variants at most once; deduplication of the
// created pipelines themselves happens inside PipelineRegistry by canonical
// pipeline key.
std::atomic<uint64_t> nextAsyncRendererId{0};

std::string proceduralTaskKey(uint64_t instanceId, const char* suffix) {
    return "OctreeRaymarchRenderer#" + std::to_string(instanceId) + ":" + suffix;
}

// Build one fullscreen raymarch pipeline without touching renderer members.
// The flat init wrapper and the async workers call these with captured layout
// handles, so a renderer destroyed while a compile is running is never
// dereferenced.
VkPipeline createTracePipelineFromModule(VulkanApp* app,
                                         VkPipelineLayout layout,
                                         const char* path,
                                         const char* label,
                                         bool compileLog) {
    if (!app || path == nullptr || layout == VK_NULL_HANDLE)
        return VK_NULL_HANDLE;
    const char* vertPath = "shaders/renderer/Fullscreen.vert.spv";
    ShaderStage vertStage(app->getOrCreateShaderModule(vertPath),
                          VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage traceStage(app->getOrCreateShaderModule(path),
                           VK_SHADER_STAGE_FRAGMENT_BIT);
    if (vertStage.info.module == VK_NULL_HANDLE ||
        traceStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing "
                  << (vertStage.info.module == VK_NULL_HANDLE ? vertPath : path)
                  << "; " << label << " traversal pipeline unavailable."
                  << std::endl;
        return VK_NULL_HANDLE;
    }
    // Announce the compile first: on a cold cache (or after a shader edit
    // that defeats RADV's optimizer) the driver can sit here for minutes,
    // and without this line the run log simply stops at the previous line.
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] compiling split traversal pipeline ("
                  << label << ")..." << std::endl;
    }
    const auto compileStart = std::chrono::steady_clock::now();
    RendererUtils::FullscreenPipelineOpts traceOpts{};
    traceOpts.depthTestEnable = true;
    traceOpts.depthWriteEnable = true;
    traceOpts.depthCompareOp = VK_COMPARE_OP_LESS;
    traceOpts.colorFormats.assign(OctreeRaymarchRenderer::HIT_RECORD_ATTACHMENTS,
                                  OctreeRaymarchRenderer::HIT_RECORD_FORMAT);
    VkPipeline pipeline = RendererUtils::buildFullscreenPipeline(
        app->getDevice(), app, OctreeRaymarchRenderer::HIT_RECORD_FORMAT,
        VK_FORMAT_D32_SFLOAT, layout,
        { vertStage.info, traceStage.info }, traceOpts,
        "OctreeRaymarchRenderer: hit record traversal");
    // The app owns the shader modules; do not let the stage holder destroy
    // them.
    vertStage.info.module = VK_NULL_HANDLE;
    traceStage.info.module = VK_NULL_HANDLE;
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] traversal pipeline="
                  << pipeline << " (" << label << ", compiled in "
                  << elapsedMs(compileStart) << " ms)" << std::endl;
    }
    return pipeline;
}

VkPipeline createTracePipeline(VulkanApp* app, VkPipelineLayout layout,
                               uint32_t variant, bool compileLog) {
    if (static_cast<size_t>(variant) >= kTraceModulePaths.size())
        return VK_NULL_HANDLE;
    return createTracePipelineFromModule(app, layout, kTraceModulePaths[variant],
                                         shaderVariantName(variant), compileLog);
}

// Task M7 opt-in tile-local primary traversal pipeline: same fragment module,
// attachments, depth contract and traversal math as the production trace; only
// the vertex stage emits one screen-aligned 16x16 tile quad per padded Morton
// tile instance. The isolated pipeline layout carries the same 72 B push block
// in both vertex and fragment stages, so the production layout/cache identity
// is untouched when the env switch is off.
VkPipeline createTileLocalTracePipeline(VulkanApp* app,
                                        VkPipelineLayout layout,
                                        const char* fragPath,
                                        const char* label,
                                        bool compileLog) {
    if (!app || fragPath == nullptr || layout == VK_NULL_HANDLE)
        return VK_NULL_HANDLE;
    const char* vertPath = "shaders/renderer/octree/TileLocalTrace.vert.spv";
    ShaderStage vertStage(app->getOrCreateShaderModule(vertPath),
                          VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage traceStage(app->getOrCreateShaderModule(fragPath),
                           VK_SHADER_STAGE_FRAGMENT_BIT);
    if (vertStage.info.module == VK_NULL_HANDLE ||
        traceStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing "
                  << (vertStage.info.module == VK_NULL_HANDLE ? vertPath
                                                              : fragPath)
                  << "; " << label << " tile-local traversal unavailable "
                     "(falling back to production fullscreen trace)."
                  << std::endl;
        return VK_NULL_HANDLE;
    }
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] compiling tile-local traversal "
                     "pipeline ("
                  << label << ")..." << std::endl;
    }
    const auto compileStart = std::chrono::steady_clock::now();
    RendererUtils::FullscreenPipelineOpts traceOpts{};
    traceOpts.depthTestEnable = true;
    traceOpts.depthWriteEnable = true;
    traceOpts.depthCompareOp = VK_COMPARE_OP_LESS;
    traceOpts.colorFormats.assign(OctreeRaymarchRenderer::HIT_RECORD_ATTACHMENTS,
                                  OctreeRaymarchRenderer::HIT_RECORD_FORMAT);
    VkPipeline pipeline = RendererUtils::buildFullscreenPipeline(
        app->getDevice(), app, OctreeRaymarchRenderer::HIT_RECORD_FORMAT,
        VK_FORMAT_D32_SFLOAT, layout,
        { vertStage.info, traceStage.info }, traceOpts,
        "OctreeRaymarchRenderer: tile-local hit record traversal");
    vertStage.info.module = VK_NULL_HANDLE;
    traceStage.info.module = VK_NULL_HANDLE;
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] tile-local traversal pipeline="
                  << pipeline << " (" << label << ", compiled in "
                  << elapsedMs(compileStart) << " ms)" << std::endl;
    }
    return pipeline;
}

VkPipeline createVirtualTracePipeline(VulkanApp* app, VkPipelineLayout layout,
                                      bool compileLog) {
    return createTracePipelineFromModule(app, layout, kVirtualTraceModulePath,
                                         "virtual-svso", compileLog);
}

// Build one shading pipeline of one variant. Output stays null on a missing
// module; exceptions from buildFullscreenPipeline propagate to the caller
// (init catches them, the async jobs catch and report them).
RendererUtils::FullscreenPipelineOpts shadePipelineOpts(VkFormat colorFormat,
                                                        bool depthReject) {
    RendererUtils::FullscreenPipelineOpts shadeOpts{};
    // Pass 1 writes hit depth (< 1.0, see RM_MAX_HIT_DEPTH) and leaves misses
    // cleared at 1.0. With the shading draw's viewport depth range pinned to
    // [1,1], GREATER accepts every hit and rejects every miss before fragment
    // shading; VULKAN_SHADE_DEPTH_REJECT=0 restores the legacy depth-disabled
    // pipeline for an A/B run.
    shadeOpts.depthTestEnable = depthReject;
    shadeOpts.depthWriteEnable = false;
    shadeOpts.depthCompareOp = depthReject ? VK_COMPARE_OP_GREATER
                                           : VK_COMPARE_OP_ALWAYS;
    shadeOpts.colorFormats = { colorFormat };
    return shadeOpts;
}

ProceduralShadeMode queryProceduralShadeMode(VulkanApp* app,
                                             bool stadiumScene) {
    if (!stadiumScene || !app || app->getPhysicalDevice() == VK_NULL_HANDLE)
        return ProceduralShadeMode::Full;
    VkPhysicalDeviceDriverProperties driver{};
    driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
    VkPhysicalDeviceProperties2 props{};
    props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props.pNext = &driver;
    vkGetPhysicalDeviceProperties2(app->getPhysicalDevice(), &props);
    return selectProceduralShadeMode(stadiumScene, driver.driverName,
                                     driver.driverInfo);
}

VkPipeline createSolidShadePipeline(VulkanApp* app, VkPipelineLayout layout,
                                    VkFormat colorFormat, uint32_t variant,
                                    bool compileLog, bool depthReject,
                                    const char* shadePathOverride = nullptr,
                                    const char* modeLabel = nullptr) {
    if (!app || static_cast<size_t>(variant) >= kShadeModulePaths.size() ||
        layout == VK_NULL_HANDLE)
        return VK_NULL_HANDLE;
    const char* vertPath = "shaders/renderer/Fullscreen.vert.spv";
    const char* shadePath = shadePathOverride ? shadePathOverride
                                              : kShadeModulePaths[variant];
    ShaderStage vertStage(app->getOrCreateShaderModule(vertPath),
                          VK_SHADER_STAGE_VERTEX_BIT);
    if (vertStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing " << vertPath << "; "
                  << shaderVariantName(variant) << " shading unavailable."
                  << std::endl;
        return VK_NULL_HANDLE;
    }
    ShaderStage shadeStage(app->getOrCreateShaderModule(shadePath),
                           VK_SHADER_STAGE_FRAGMENT_BIT);
    if (shadeStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing " << shadePath << "; "
                  << shaderVariantName(variant) << " shading unavailable."
                  << std::endl;
        vertStage.info.module = VK_NULL_HANDLE;
        return VK_NULL_HANDLE;
    }
    const RendererUtils::FullscreenPipelineOpts shadeOpts =
        shadePipelineOpts(colorFormat, depthReject);
    const char* overrideLabel =
        modeLabel ? modeLabel : (shadePathOverride ? ", compact-stadium" : "");
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] compiling split shading pipeline ("
                  << shaderVariantName(variant) << overrideLabel << ")..."
                  << std::endl;
    }
    const auto shadeCompileStart = std::chrono::steady_clock::now();
    VkPipeline solid = RendererUtils::buildFullscreenPipeline(
        app->getDevice(), app, colorFormat,
        VK_FORMAT_D32_SFLOAT, layout, { vertStage.info, shadeStage.info },
        shadeOpts, "OctreeRaymarchRenderer: hit record shading");
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] shading pipeline="
                  << solid << " ("
                  << shaderVariantName(variant) << overrideLabel
                  << ", compiled in "
                  << elapsedMs(shadeCompileStart) << " ms)" << std::endl;
    }
    vertStage.info.module = VK_NULL_HANDLE;
    shadeStage.info.module = VK_NULL_HANDLE;
    return solid;
}

VkPipeline createWaterShadePipeline(VulkanApp* app, VkPipelineLayout layout,
                                    VkFormat colorFormat, uint32_t variant,
                                    bool compileLog, bool depthReject) {
    if (!app || static_cast<size_t>(variant) >= kWaterShadeModulePaths.size() ||
        layout == VK_NULL_HANDLE)
        return VK_NULL_HANDLE;
    const char* vertPath = "shaders/renderer/Fullscreen.vert.spv";
    const char* waterPath = kWaterShadeModulePaths[variant];
    ShaderStage vertStage(app->getOrCreateShaderModule(vertPath),
                          VK_SHADER_STAGE_VERTEX_BIT);
    if (vertStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing " << vertPath << "; "
                  << shaderVariantName(variant)
                  << " water shading unavailable." << std::endl;
        return VK_NULL_HANDLE;
    }
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] compiling split water shading pipeline ("
                  << shaderVariantName(variant) << ")..." << std::endl;
    }
    const auto waterCompileStart = std::chrono::steady_clock::now();
    ShaderStage waterShadeStage(app->getOrCreateShaderModule(waterPath),
                                VK_SHADER_STAGE_FRAGMENT_BIT);
    if (waterShadeStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing " << waterPath
                  << "; split water shading unavailable." << std::endl;
        vertStage.info.module = VK_NULL_HANDLE;
        return VK_NULL_HANDLE;
    }
    const RendererUtils::FullscreenPipelineOpts shadeOpts =
        shadePipelineOpts(colorFormat, depthReject);
    VkPipeline water = RendererUtils::buildFullscreenPipeline(
        app->getDevice(), app, colorFormat,
        VK_FORMAT_D32_SFLOAT, layout,
        { vertStage.info, waterShadeStage.info }, shadeOpts,
        "OctreeRaymarchRenderer: water shading");
    if (compileLog) {
        std::cout << "[OctreeRaymarchRenderer] water shading pipeline="
                  << water << " ("
                  << shaderVariantName(variant) << ", compiled in "
                  << elapsedMs(waterCompileStart) << " ms)" << std::endl;
    }
    vertStage.info.module = VK_NULL_HANDLE;
    waterShadeStage.info.module = VK_NULL_HANDLE;
    return water;
}

// Build the solid + water shading pipelines of one variant in order (used by
// the synchronous flat init path). Outputs stay null on a missing module or
// creation failure; exceptions propagate to the caller.
void createShadePipelines(VulkanApp* app, VkPipelineLayout layout,
                          VkFormat colorFormat, uint32_t variant,
                          bool compileLog, bool depthReject,
                          VkPipeline& solidOut, VkPipeline& waterOut) {
    solidOut = VK_NULL_HANDLE;
    waterOut = VK_NULL_HANDLE;
    solidOut = createSolidShadePipeline(app, layout, colorFormat, variant,
                                        compileLog, depthReject);
    if (solidOut == VK_NULL_HANDLE) return;
    waterOut = createWaterShadePipeline(app, layout, colorFormat, variant,
                                        compileLog, depthReject);
}

} // namespace

void OctreeRaymarchRenderer::logRayTransportOnce() {
    std::cout << "[OctreeRaymarchRenderer] unified ray transport flags="
              << transportFlags_
              << " (bits: 1 unified, 2 adaptive-medium, 4 interval-merge, "
                 "8 contribution)"
              << " mediumSteps=" << transportMediumSteps_
              << " contributionEpsilon=" << transportContributionEpsilon_
              << std::endl;
}

void OctreeRaymarchRenderer::setVirtualSdfConfig(
    bool enableLocal, bool enableShared, uint32_t maxDepth, uint32_t maxNodes,
    float minCellSize, uint32_t strategy, bool detailedStats,
    uint64_t materialRevision, bool proceduralActive, bool debugViewActive) {
    const bool local = enableLocal;
    // Shared caching only has a consumer through the local hierarchy.
    const bool shared = enableShared && local && virtualCacheBytes_ > 0;
    const uint32_t depth = std::clamp(
        maxDepth, 1u, kVirtualSdfMaxDepthLimit);
    const uint32_t nodes = std::clamp(maxNodes, 1u, 1024u);
    const float minCell = std::isfinite(minCellSize)
        ? std::clamp(minCellSize, 0.0f, 100000.0f) : 0.1f;
    const uint32_t strat = strategy & 7u;
    virtualLocalEnabled_ = local;
    virtualSharedEnabled_ = shared;
    virtualStatsEnabled_ = detailedStats;
    virtualMaxDepth_ = depth;
    virtualMaxNodes_ = nodes;
    virtualMinCellSize_ = minCell;
    virtualStrategy_ = strat;
    virtualMaterialRevision_ = materialRevision;
    virtualFlags_ = (local ? kVirtualSdfFlagLocal : 0u) |
                    (shared ? kVirtualSdfFlagShared : 0u) |
                    (detailedStats ? kVirtualSdfFlagStats : 0u);

    const bool requestVirtual =
        (local && proceduralActive) || debugViewActive;
    const bool wasRequested =
        virtualTraceRequested_.load(std::memory_order_acquire);
    if (requestVirtual != wasRequested)
        virtualTraceRequested_.store(requestVirtual, std::memory_order_release);

    // Stable hash of the config for once-per-change logging.
    uint64_t key = 1469598103934665603ull;
    auto mix = [&key](uint64_t v) {
        key = (key ^ v) * 1099511628211ull;
    };
    mix(local ? 1u : 0u); mix(shared ? 1u : 0u);
    mix(depth); mix(nodes);
    mix(static_cast<uint64_t>(minCell * 1000.0f));
    mix(strat); mix(detailedStats ? 1u : 0u);
    mix(materialRevision); mix(proceduralActive ? 1u : 0u);
    mix(debugViewActive ? 1u : 0u);
    if (key != virtualConfigLogKey_) {
        virtualConfigLogKey_ = key;
        std::cout << "[OctreeRaymarchRenderer] SVSO local=" << (local ? 1 : 0)
                  << " sharedCache=" << (shared ? 1 : 0)
                  << " maxDepth=" << depth
                  << " maxNodes=" << nodes
                  << " minCell=" << minCell
                  << " strategy=" << strat
                  << " detailedStats=" << (detailedStats ? 1 : 0)
                  << " materialRevision=" << materialRevision
                  << " proceduralActive=" << (proceduralActive ? 1 : 0)
                  << " debugView=" << (debugViewActive ? 1 : 0)
                  << " traceRequested=" << (requestVirtual ? 1 : 0)
                  << std::endl;
    }
}

void OctreeRaymarchRenderer::init(VulkanApp* app) {
    if (!app) return;

    // Fit the node arrays to the device's storage-buffer descriptor range.
    // The shader bounds its own accesses (child indices are host-generated),
    // but the descriptor range must cover every byte the table can use.
    const size_t byRange = static_cast<size_t>(app->getMaxStorageBufferRange() / kNodeBytes);
    maxNodes_ = std::min({NODE_CAP, byRange});
    if (maxNodes_ == 0) {
        std::cerr << "[OctreeRaymarchRenderer] device storage-buffer range is too small; "
                     "SDF raymarch disabled" << std::endl;
        return;
    }
    // T7: make the hard budget observable before the first revision. A device
    // range below NODE_CAP is the effective cap; every larger table is refused
    // (and logged) by upload() instead of being silently truncated.
    //
    // The root table is small but still a storage-buffer descriptor range:
    // SHADER_MAX_ROOTS * 48 B must fit maxStorageBufferRange. Every Vulkan 1.3
    // device guarantees at least 128 MiB, so the 1536 B a 32-root table needs
    // always fits; the check is here so the invariant is verified, not assumed,
    // and the log states the root bytes next to the ceiling. The per-revision
    // root percentage (16/32 = 50% on Lisbon) is logged by logBudget().
    const VkDeviceSize maxRange = static_cast<VkDeviceSize>(app->getMaxStorageBufferRange());
    const VkDeviceSize rootRangeBytes =
        static_cast<VkDeviceSize>(SHADER_MAX_ROOTS) * kRootBytes;
    if (maxRange < rootRangeBytes) {
        std::cerr << "[OctreeRaymarchRenderer] storage-buffer range " << maxRange
                  << " B cannot hold the " << SHADER_MAX_ROOTS
                  << "-root table (" << rootRangeBytes
                  << " B); SDF raymarch disabled" << std::endl;
        return;
    }
    std::cout << "[OctreeRaymarchRenderer] node budget NODE_CAP=" << NODE_CAP
              << " maxNodes=" << maxNodes_
              << (maxNodes_ < NODE_CAP ? " (device range below NODE_CAP)" : "")
              << " RM_MAX_ROOTS=" << SHADER_MAX_ROOTS
              << " (root buffer " << rootRangeBytes << " B of " << maxRange
              << " B maxStorageBufferRange; ROOT_CAP=" << ROOT_CAP << " = "
              << static_cast<VkDeviceSize>(ROOT_CAP) * kRootBytes << " B)"
              << std::endl;
    // The C++ gate mirrors a GLSL compile-time array bound; neither side can
    // detect the other at run time. State the requirement once per run so a
    // 16-root shader with a 32-root publish (roots 17..32 silently dropped by
    // the shader's min()) is a visible configuration error, not a mystery.
    std::cout << "[OctreeRaymarchRenderer] RM_MAX_ROOTS=" << SHADER_MAX_ROOTS
              << " must match RM_MAX_ROOTS in "
                 "shaders/includes/octree/RaymarchPrelude.glsl; rebuild the "
                 "shaders after changing either side (T7)"
              << std::endl;
    // T8 escape hatch / A/B control: VULKAN_OCTREE_PARTIAL_UPLOAD=0 keeps the
    // persistent staging arena but always gathers the full node table, so a
    // partial publish can be pixel-compared with a full one.
    if (const char* progressiveEnv =
            std::getenv("VULKAN_PROGRESSIVE_GPU_STREAMING")) {
        if (std::strcmp(progressiveEnv, "1") == 0) {
            progressiveGpuStreamingEnabled_ = true;
            nextProgressiveGpuBindingToken_ = 1u;
            progressiveGpuBindingToken_ = nextProgressiveGpuBindingToken_++;
            (void)ensureProgressiveGpuCoordinator();
            std::cout << "[OctreeRaymarchRenderer] VULKAN_PROGRESSIVE_GPU_STREAMING=1: "
                         "Task F progressive GPU streaming enabled (opt-in; "
                         "full-table upload remains the default/fallback)"
                      << std::endl;
        }
    }
    if (const char* partialEnv = std::getenv("VULKAN_OCTREE_PARTIAL_UPLOAD")) {
        if (std::strcmp(partialEnv, "0") == 0) {
            partialUpload_ = false;
            std::cout << "[OctreeRaymarchRenderer] VULKAN_OCTREE_PARTIAL_UPLOAD=0: "
                         "full table uploads (partial-upload A/B reference)"
                      << std::endl;
        }
    }
    // T8 verification hook: add the uploaded table hash to every publish line so
    // a second-revision partial publish and its full-upload control can be
    // compared by hash instead of by eye (see upload()).
    if (const char* hashEnv = std::getenv("VULKAN_OCTREE_PUBLISH_HASH")) {
        if (std::strcmp(hashEnv, "1") == 0) {
            publishHash_ = true;
            std::cout << "[OctreeRaymarchRenderer] VULKAN_OCTREE_PUBLISH_HASH=1: "
                         "publish lines carry hash=<16 hex> of the uploaded bytes"
                      << std::endl;
        }
    }
    // T10: one variant fingerprint per run. The per-pipeline compile lines
    // below say what the driver spent; this line says on which shader variant.
    // It is FNV-1a over the same six SPIR-V modules the pipelines use, so any
    // shader edit that reaches bin/shaders/ changes it.
    // Task M7 opt-in tile-local primary ordering (default off). The env switch
    // only selects an isolated vertex-shader/pipeline path; when unset the
    // production fullscreen trace pipeline, layouts and cache keys are exactly
    // as before and no M7 shader module is loaded.
    tileLocalPrimaryEnabled_ =
        TileLocalPrimaryOrder::envEnabled(std::getenv("VULKAN_TILE_LOCAL_PRIMARY"));
    tileLocalPrimaryStatsEnabled_ = TileLocalPrimaryOrder::envEnabled(
        std::getenv("VULKAN_TILE_LOCAL_PRIMARY_STATS"));
    if (tileLocalPrimaryEnabled_ || tileLocalPrimaryStatsEnabled_) {
        std::cout << "[OctreeRaymarchRenderer] tile-local primary prototype "
                     "enabled="
                  << (tileLocalPrimaryEnabled_ ? 1 : 0)
                  << " stats=" << (tileLocalPrimaryStatsEnabled_ ? 1 : 0)
                  << " tile=" << TileLocalPrimaryOrder::kTileSize << "x"
                  << TileLocalPrimaryOrder::kTileSize
                  << " paddedTiles=" << TileLocalPrimaryOrder::kPadDim << "x"
                  << TileLocalPrimaryOrder::kPadDim
                  << " instances="
                  << TileLocalPrimaryOrder::kPaddedInstanceCount
                  << " maxDim=" << TileLocalPrimaryOrder::kMaxDimension
                  << " order=tile-morton-xy" << std::endl;
    }
    {
        uint64_t variantHash = 0;
        const auto modules = fingerprintModules(variantHash);
        char variant[17] = {};
        std::snprintf(variant, sizeof(variant), "%016llx",
                      static_cast<unsigned long long>(variantHash));
        std::cout << "[OctreeRaymarchRenderer] pipeline variant " << variant
                  << " (";
        for (size_t i = 0; i < modules.size(); ++i) {
            std::cout << (i ? ", " : "") << modules[i].path << " ";
            if (modules[i].bytes != 0)
                std::cout << modules[i].bytes << " B";
            else
                std::cout << "missing";
        }
        std::cout << "); snapshot it with scripts/pipeline_cache_snapshot.sh "
                     "save-variant after the first warm run"
                  << std::endl;
    }
    app_ = app;
    revisions_.reserve(4);
    // The full procedural water-only shading module duplicates the procedural
    // evaluator into the water path; on RADV its cold compile ran over 8
    // minutes and drove the 27 GiB reference system into host-memory
    // exhaustion/OOM. Keep the water pass on the flat module (which still
    // samples the baked procedural texture arrays) unless explicitly opted in.
    proceduralWaterShadingEnabled_ = false;
    if (const char* waterEnv = std::getenv("VULKAN_PROCEDURAL_WATER")) {
        proceduralWaterShadingEnabled_ =
            waterEnv[0] != '\0' && waterEnv[0] != '0';
        if (proceduralWaterShadingEnabled_) {
            std::cout << "[OctreeRaymarchRenderer] VULKAN_PROCEDURAL_WATER=1: "
                         "enabling full procedural secondary water shading "
                         "(large RADV cold-compile memory/time; default uses "
                         "the flat water pipeline)"
                      << std::endl;
        }
    }
    compressedWaterShadingEnabled_ = false;
    if (const char* waterEnv = std::getenv("VULKAN_COMPRESSED_WATER")) {
        compressedWaterShadingEnabled_ =
            waterEnv[0] != '\0' && waterEnv[0] != '0';
        if (compressedWaterShadingEnabled_) {
            std::cout << "[OctreeRaymarchRenderer] VULKAN_COMPRESSED_WATER=1: "
                         "enabling full compressed secondary water shading "
                         "(large RADV cold-compile memory/time; default uses "
                         "the flat water pipeline)"
                      << std::endl;
        }
    }
    // Fresh mailbox + unique compiler task id for this renderer instance.
    proceduralAsyncState_ = std::make_shared<ProceduralAsyncState>();
    asyncInstanceId_ =
        nextAsyncRendererId.fetch_add(1, std::memory_order_relaxed) + 1;

    DescriptorAllocator descAlloc{app->getDevice(), app};

    // Set=2: binding 0 = node table, binding 1 = layer roots, binding 2 =
    // packed compressed scene table (`SdfCompressionTable`), binding 3 =
    // dynamic SDF bodies (DynamicSdfBodyGpu), binding 4 = dynamic SDF
    // fragment half-space planes, binding 5 = dynamic SDF counts, binding 6 =
    // persistent surface-water SSBO, binding 7 = combined character SDF word
    // buffer. The node table is read by the fragment
    // march and written by the payload derive compute pass, so its stage mask
    // spans both stages; the other bindings are fragment-only. Every binding is
    // always valid (zero-count/host-visible buffers for the dynamic scene
    // layer, zeroed dummy for surface water) because all pipeline variants
    // share this layout.
    constexpr uint32_t kSet2Bindings = 8;
    VkDescriptorSetLayoutBinding bindings[kSet2Bindings]{};
    for (uint32_t b = 0; b < kSet2Bindings; ++b) {
        bindings[b].binding = b;
        bindings[b].descriptorCount = 1;
        bindings[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[0].stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
    setLayout_ = descAlloc.createLayout(bindings, kSet2Bindings, 0, nullptr,
                                        "OctreeRaymarchRenderer: set2 layout");
    emptySetLayout_ = app->createDescriptorSetLayout(
        nullptr, 0, 0, nullptr,
        "OctreeRaymarchRenderer: shared empty set layout");

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = kSet2Bindings * RAYMARCH_FRAMES;
    VkDescriptorPool pool = descAlloc.createPool(
        &poolSize, 1, RAYMARCH_FRAMES, 0, "OctreeRaymarchRenderer: pool");
    descAlloc.allocateSets(pool, setLayout_, RAYMARCH_FRAMES, sets_.data(),
                           "OctreeRaymarchRenderer: set");
    // Zeroed 64-byte header dummy (16 words): the compressed shader reads at
    // most the header before rejecting magic/version/active flags, so every
    // descriptor access stays in bounds when no compressed table is active.
    const uint32_t dummyHeader[16] = {};
    try {
        compressedDummy_ = app->createDeviceLocalBuffer(
            dummyHeader, sizeof(dummyHeader),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] compressed dummy buffer "
                     "unavailable ("
                  << e.what() << "); compressed rendering disabled."
                  << std::endl;
        compressedDummy_ = {};
    }
    if (compressedDummy_.buffer != VK_NULL_HANDLE) {
        for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
            DescriptorWriter(app->getDevice())
                .writeBuffer(sets_[fi], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compressedDummy_.buffer, 0,
                             app->getClampedWholeSizeRange(
                                 compressedDummy_.buffer))
                .flush();
        }
    }
    // Surface-water binding 6: a zeroed 256-byte dummy keeps the descriptor
    // valid before the SurfaceWaterController publishes its persistent SSBO
    // (SkyUniform.layout.w gates all shader reads).
    {
        const uint32_t zeroWords[64] = {};
        try {
            surfaceWaterDummy_ = app->createDeviceLocalBuffer(
                zeroWords, sizeof(zeroWords), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        } catch (const std::exception& e) {
            std::cerr << "[OctreeRaymarchRenderer] surface-water dummy buffer "
                         "unavailable (" << e.what() << ")" << std::endl;
            surfaceWaterDummy_ = {};
        }
        if (surfaceWaterDummy_.buffer != VK_NULL_HANDLE) {
            for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
                if (sets_[fi] == VK_NULL_HANDLE) continue;
                DescriptorWriter(app->getDevice())
                    .writeBuffer(sets_[fi], 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                 surfaceWaterDummy_.buffer, 0,
                                 app->getClampedWholeSizeRange(surfaceWaterDummy_.buffer))
                    .flush();
            }
        }
    }
    // Dynamic SDF scene layer buffers: one host-visible coherent slot set per
    // frame-in-flight (written in update() after that slot's fence wait, then
    // published by recordTraversalPass's HOST_WRITE -> FRAGMENT barrier). A
    // zero-count params record makes an inactive layer cost nothing beyond
    // one bounds test in the shader.
    createDynamicSdfBuffers(app);
    for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
        const DynamicSdfSlot& slot = dynamicSdfSlots_[fi];
        if (sets_[fi] != VK_NULL_HANDLE &&
            slot.bodies.buffer != VK_NULL_HANDLE &&
            slot.planes.buffer != VK_NULL_HANDLE &&
            slot.params.buffer != VK_NULL_HANDLE) {
            DescriptorWriter(app->getDevice())
                .writeBuffer(sets_[fi], 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             slot.bodies.buffer, 0,
                             app->getClampedWholeSizeRange(slot.bodies.buffer))
                .writeBuffer(sets_[fi], 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             slot.planes.buffer, 0,
                             app->getClampedWholeSizeRange(slot.planes.buffer))
                .writeBuffer(sets_[fi], 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             slot.params.buffer, 0,
                             app->getClampedWholeSizeRange(slot.params.buffer))
                .writeBuffer(sets_[fi], 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             slot.characterWords.buffer, 0,
                             app->getClampedWholeSizeRange(
                                 slot.characterWords.buffer))
                .flush();
        } else if (sets_[fi] != VK_NULL_HANDLE &&
                   compressedDummy_.buffer != VK_NULL_HANDLE) {
            // Degraded fallback: bind the zeroed dummy so descriptors stay
            // valid; the zero counts prevent any body/plane read.
            DescriptorWriter(app->getDevice())
                .writeBuffer(sets_[fi], 3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compressedDummy_.buffer, 0,
                             app->getClampedWholeSizeRange(compressedDummy_.buffer))
                .writeBuffer(sets_[fi], 4, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compressedDummy_.buffer, 0,
                             app->getClampedWholeSizeRange(compressedDummy_.buffer))
                .writeBuffer(sets_[fi], 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compressedDummy_.buffer, 0,
                             app->getClampedWholeSizeRange(compressedDummy_.buffer))
                .writeBuffer(sets_[fi], 7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                             compressedDummy_.buffer, 0,
                             app->getClampedWholeSizeRange(compressedDummy_.buffer))
                .flush();
        }
    }

    // The revision buffers are allocated lazily in upload(): a slot costs
    // ~64 MB at the full cap, so nothing is reserved until a table needs it.

    // Fullscreen raymarch pipeline. Set order matches the shader: 0 = main
    // scene, 1 = empty for trace/telemetry/water/virtual-trace (brush params
    // for solid shading), 2 = octree node table.
    if (app->getDescriptorSetLayout() == VK_NULL_HANDLE ||
        app->getBrushParamsDescriptorSetLayout() == VK_NULL_HANDLE ||
        emptySetLayout_ == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] scene descriptor layouts unavailable; "
                     "SDF raymarch disabled" << std::endl;
        return;
    }

    // T1 step-budget A/B: VULKAN_PRIMARY_STEPS bounds the primary camera march
    // at run time, so 1024/512/256/128 can be compared without editing the
    // shader (a shader edit invalidates the RADV pipeline cache and can cost
    // minutes of recompilation). Read once here; the value travels in
    // PushConstants::primarySteps. The compiled-in default is 16384, matching the
    // primary trace ceiling RM_PRIMARY_MAX_STEPS so dense Earth maximum-tier
    // 32 m patches do not exhaust primary rays; the shading continuation keeps
    // its own RM_MAX_STEPS clamp. Shadow rays keep their separate budget.
    if (const char* stepsEnv = std::getenv("VULKAN_PRIMARY_STEPS")) {
        char* end = nullptr;
        const long requested = std::strtol(stepsEnv, &end, 10);
        if (end == stepsEnv || *end != '\0') {
            std::cerr << "[OctreeRaymarchRenderer] VULKAN_PRIMARY_STEPS=\""
                      << stepsEnv << "\" is not an integer; keeping "
                      << primarySteps_ << std::endl;
        } else {
            primarySteps_ = static_cast<uint32_t>(std::clamp<long>(
                requested, static_cast<long>(kPrimaryStepsMin),
                static_cast<long>(kPrimaryStepsMax)));
        }
    }
    // One line per run so an A/B log states which variant produced its
    // [Bench] traversal numbers without relying on the shell history.
    std::cout << "[OctreeRaymarchRenderer] primary march step budget "
              << primarySteps_ << " (default " << kPrimaryStepsDefault
              << ", VULKAN_PRIMARY_STEPS range [" << kPrimaryStepsMin << ", "
              << kPrimaryStepsMax << "])" << std::endl;

    // T2 opt-in water distance caps. Default off: the caps remove the far
    // water reflection/shadow lobes, which is a large measured saving but also
    // flattens the water, so the default frame keeps the pre-T2 look.
    waterDistanceCaps_ = std::getenv("VULKAN_WATER_DISTANCE_CAPS") != nullptr;
    if (waterDistanceCaps_) {
        std::cout << "[OctreeRaymarchRenderer] water distance caps enabled "
                     "(VULKAN_WATER_DISTANCE_CAPS)" << std::endl;
    }

    // Exact optimization switches (runtime A/B). Default enables every exact
    // traversal/shading optimization; VULKAN_RAYMARCH_OPT=0 (or "off" /
    // "reference") reproduces the pre-optimization traversal, and a numeric
    // bitmask selects individual flags (see kFlags*).
    exactOptFlags_ = kFlagsExactOptimizations;
    if (const char* optEnv = std::getenv("VULKAN_RAYMARCH_OPT")) {
        std::string text(optEnv);
        for (char& c : text) c = static_cast<char>(std::tolower(
            static_cast<unsigned char>(c)));
        if (text == "off" || text == "reference" || text == "none") {
            exactOptFlags_ = 0u;
        } else if (text == "all" || text == "on") {
            exactOptFlags_ = kFlagsExactOptimizations;
        } else {
            char* end = nullptr;
            const unsigned long v = std::strtoul(text.c_str(), &end, 0);
            if (end != text.c_str() && *end == '\0')
                exactOptFlags_ = static_cast<uint32_t>(v) &
                                 (kFlagsAll & ~kFlagsWaterDistanceCaps);
            else
                std::cerr << "[OctreeRaymarchRenderer] VULKAN_RAYMARCH_OPT=\""
                          << optEnv << "\" invalid; keeping defaults"
                          << std::endl;
        }
    }
    shadeDepthReject_ = true;
    if (const char* drEnv = std::getenv("VULKAN_SHADE_DEPTH_REJECT")) {
        shadeDepthReject_ = !(drEnv[0] == '0');
    }
    std::cout << "[OctreeRaymarchRenderer] exact optimizations flags="
              << exactOptFlags_ << " (rootIntervalReuse="
              << ((exactOptFlags_ & kFlagsRootIntervalReuse) ? 1 : 0)
              << " fastChildExit="
              << ((exactOptFlags_ & kFlagsFastChildExit) ? 1 : 0)
              << " coarseLodSkip="
              << ((exactOptFlags_ & kFlagsCoarseLodChildSkip) ? 1 : 0)
              << " batchDescent="
              << ((exactOptFlags_ & kFlagsBatchDescent) ? 1 : 0)
              << " shadowExact="
              << ((exactOptFlags_ & kFlagsShadowExact) ? 1 : 0)
              << " childDispBounds="
              << ((exactOptFlags_ & kFlagsChildDisplacedBounds) ? 1 : 0)
              << " primaryFrustumMask="
              << ((exactOptFlags_ & kFlagsPrimaryFrustumMask) ? 1 : 0)
              << " primarySkyClear="
              << ((exactOptFlags_ & kFlagsPrimarySkyClear) ? 1 : 0)
              << ") shadeDepthReject=" << (shadeDepthReject_ ? 1 : 0)
              << std::endl;

    // Ray visibility / opacity system configuration. Defaults enable the
    // visibility map, multi-layer opacity accumulation and lightweight early
    // ray rejection. VULKAN_VISIBILITY=0 (or VULKAN_VISIBILITY_MAP=0) restores
    // the original nearest-hit single-layer behaviour for A/B benchmarking.
    visibilityEnabled_ = true;
    if (const char* visEnv = std::getenv("VULKAN_VISIBILITY")) {
        if (visEnv[0] == '0') visibilityEnabled_ = false;
    }
    if (const char* mapEnv = std::getenv("VULKAN_VISIBILITY_MAP")) {
        if (mapEnv[0] == '0') visibilityEnabled_ = false;
    }
    opacityThreshold_ = kOpacityThresholdDefault;
    if (const char* thrEnv = std::getenv("VULKAN_OPACITY_THRESHOLD")) {
        char* end = nullptr;
        const float v = std::strtof(thrEnv, &end);
        if (end != thrEnv && *end == '\0' && v > 0.0f && v <= 1.0f) {
            opacityThreshold_ = v;
        } else {
            std::cerr << "[OctreeRaymarchRenderer] VULKAN_OPACITY_THRESHOLD=\""
                      << thrEnv << "\" invalid; keeping " << opacityThreshold_
                      << std::endl;
        }
    }
    opacityLayers_ = kOpacityLayersDefault;
    if (const char* layEnv = std::getenv("VULKAN_VISIBILITY_LAYERS")) {
        char* end = nullptr;
        const long v = std::strtol(layEnv, &end, 10);
        if (end != layEnv && *end == '\0' && v >= 1) {
            opacityLayers_ = static_cast<uint32_t>(
                std::clamp<long>(v, 1, static_cast<long>(kOpacityLayersMax)));
        } else {
            std::cerr << "[OctreeRaymarchRenderer] VULKAN_VISIBILITY_LAYERS=\""
                      << layEnv << "\" invalid; keeping " << opacityLayers_
                      << std::endl;
        }
    }
    visibilityWeightEpsilon_ = kVisibilityEpsilonDefault;
    if (const char* epsEnv = std::getenv("VULKAN_VISIBILITY_EPSILON")) {
        char* end = nullptr;
        const float v = std::strtof(epsEnv, &end);
        if (end != epsEnv && *end == '\0' && v >= 0.0f && v <= 0.1f) {
            visibilityWeightEpsilon_ = v;
        } else {
            std::cerr << "[OctreeRaymarchRenderer] VULKAN_VISIBILITY_EPSILON=\""
                      << epsEnv << "\" invalid; keeping "
                      << visibilityWeightEpsilon_ << std::endl;
        }
    }
    visibilityStats_ = false;
    if (const char* statsEnv = std::getenv("VULKAN_VISIBILITY_STATS")) {
        visibilityStats_ = !(statsEnv[0] == '0');
    }
    std::cout << "[OctreeRaymarchRenderer] visibility map enabled="
              << (visibilityEnabled_ ? 1 : 0)
              << " opacityThreshold=" << opacityThreshold_
              << " opacityLayers=" << opacityLayers_
              << " weightEpsilon=" << visibilityWeightEpsilon_
              << " stats=" << (visibilityStats_ ? 1 : 0) << std::endl;
    logRayTransportOnce();

    // Set 3 (normal path) holds the hit-record samplers (0..2), the per-frame
    // visibility map (3) and the shared opt-in visibility statistics buffer (4).
    // Its layout and the 72 B pipeline push range are intentionally unchanged
    // so existing normal octree pipeline cache entries stay valid.
    //
    // The experimental SVSO trace gets separate set-3 sets/layout with extra
    // bindings 5 (per-slot shared cache) and 6 (SVSO stats) plus its own 104 B
    // push pipeline layout. Normal shaders never see those bindings.
    {
        DescriptorAllocator hitAlloc{app->getDevice(), app};
        constexpr uint32_t kSet3Bindings = HIT_RECORD_ATTACHMENTS + 2u;
        VkDescriptorSetLayoutBinding hitBindings[kSet3Bindings]{};
        for (uint32_t b = 0; b < HIT_RECORD_ATTACHMENTS; ++b) {
            hitBindings[b].binding = b;
            hitBindings[b].descriptorCount = 1;
            hitBindings[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            hitBindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        for (uint32_t b = HIT_RECORD_ATTACHMENTS; b < kSet3Bindings; ++b) {
            hitBindings[b].binding = b;
            hitBindings[b].descriptorCount = 1;
            hitBindings[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            hitBindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        hitRecordSetLayout_ = hitAlloc.createLayout(
            hitBindings, kSet3Bindings, 0, nullptr,
            "OctreeRaymarchRenderer: hit record + visibility set layout");

        VkDescriptorPoolSize hitPoolSizes[2]{};
        hitPoolSizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        hitPoolSizes[0].descriptorCount = HIT_RECORD_ATTACHMENTS * RAYMARCH_FRAMES;
        hitPoolSizes[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        hitPoolSizes[1].descriptorCount = 2u * RAYMARCH_FRAMES;
        VkDescriptorPool hitPool = hitAlloc.createPool(
            hitPoolSizes, 2, RAYMARCH_FRAMES, 0,
            "OctreeRaymarchRenderer: hit record + visibility pool");
        hitAlloc.allocateSets(hitPool, hitRecordSetLayout_, RAYMARCH_FRAMES,
                              hitRecordSets_.data(),
                              "OctreeRaymarchRenderer: hit record + visibility set");

        // Experimental SVSO set-3 layout: only bindings 3..6 are declared by
        // OctreeRaymarchVirtualTrace.frag (visibility, visibility stats, shared
        // cache, SVSO stats); the hit-record samplers 0..2 are unused.
        constexpr uint32_t kVirtualSet3FirstBinding = HIT_RECORD_ATTACHMENTS;
        constexpr uint32_t kVirtualSet3Bindings = 4u;
        VkDescriptorSetLayoutBinding virtualBindings[kVirtualSet3Bindings]{};
        for (uint32_t i = 0; i < kVirtualSet3Bindings; ++i) {
            virtualBindings[i].binding = kVirtualSet3FirstBinding + i;
            virtualBindings[i].descriptorCount = 1;
            virtualBindings[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
            virtualBindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        virtualHitRecordSetLayout_ = hitAlloc.createLayout(
            virtualBindings, kVirtualSet3Bindings, 0, nullptr,
            "OctreeRaymarchRenderer: SVSO visibility + cache set layout");
        VkDescriptorPoolSize virtualPoolSizes{};
        virtualPoolSizes.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        virtualPoolSizes.descriptorCount = 4u * RAYMARCH_FRAMES;
        VkDescriptorPool virtualPool = hitAlloc.createPool(
            &virtualPoolSizes, 1, RAYMARCH_FRAMES, 0,
            "OctreeRaymarchRenderer: SVSO visibility + cache pool");
        hitAlloc.allocateSets(virtualPool, virtualHitRecordSetLayout_,
                              RAYMARCH_FRAMES, virtualRecordSets_.data(),
                              "OctreeRaymarchRenderer: SVSO visibility + cache set");

        hitRecordSampler_ = app->createSamplerLinearClamp(
            "OctreeRaymarchRenderer: hit record sampler");

        visibilityStatsBuffer_ = app->createBuffer(
            128u * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);

        // Experimental SVSO shared cache capacity (direct-mapped entries of
        // 40 B aligned with VirtualSdfCacheEntryGpu). One buffer per frame slot
        // avoids cross-frame races; each frame is cleared by a GPU fill before
        // use. Bound the size to a small, predictable VRAM budget.
        virtualCacheEntries_ = 16384u;
        if (const char* cacheEnv = std::getenv("VULKAN_PROCEDURAL_VIRTUAL_CACHE_ENTRIES")) {
            char* end = nullptr;
            const long v = std::strtol(cacheEnv, &end, 10);
            if (end != cacheEnv && *end == '\0' && v > 0) {
                virtualCacheEntries_ = static_cast<uint32_t>(
                    std::clamp<long>(v, 1024, 262144));
            }
        }
        virtualCacheBytes_ = static_cast<VkDeviceSize>(virtualCacheEntries_) *
                             kVirtualSdfCacheEntryBytes;
        virtualStatsBuffer_ = app->createBuffer(
            static_cast<VkDeviceSize>(kVirtualSdfStatsCount) * sizeof(uint32_t),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            true);
        bool virtualBuffersOk = virtualStatsBuffer_.buffer != VK_NULL_HANDLE;
        for (uint32_t fi = 0; fi < RAYMARCH_FRAMES && virtualBuffersOk; ++fi) {
            virtualCacheBuffers_[fi] = app->createBuffer(
                virtualCacheBytes_, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, true);
            if (virtualCacheBuffers_[fi].buffer == VK_NULL_HANDLE)
                virtualBuffersOk = false;
        }
        if (virtualBuffersOk) {
            for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
                DescriptorWriter writer(app->getDevice());
                writer.writeBuffer(virtualRecordSets_[fi], 5,
                                   VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                   virtualCacheBuffers_[fi].buffer, 0,
                                   app->getClampedWholeSizeRange(
                                       virtualCacheBuffers_[fi].buffer));
                writer.writeBuffer(virtualRecordSets_[fi], 6,
                                   VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                   virtualStatsBuffer_.buffer, 0,
                                   app->getClampedWholeSizeRange(
                                       virtualStatsBuffer_.buffer));
                writer.flush();
            }
            std::cout << "[OctreeRaymarchRenderer] SVSO shared cache "
                      << virtualCacheEntries_ << " entries x "
                      << kVirtualSdfCacheEntryBytes << " B x "
                      << RAYMARCH_FRAMES << " slots = "
                      << (virtualCacheBytes_ * RAYMARCH_FRAMES) / 1024
                      << " KiB (cleared per frame use)"
                      << std::endl;
        } else {
            std::cerr << "[OctreeRaymarchRenderer] SVSO shared cache buffers "
                         "unavailable; shared virtual cache disabled."
                      << std::endl;
            for (Buffer& buffer : virtualCacheBuffers_) {
                if (buffer.buffer != VK_NULL_HANDLE) app->destroyBuffer(buffer);
                buffer = {};
            }
            if (virtualStatsBuffer_.buffer != VK_NULL_HANDLE)
                app->destroyBuffer(virtualStatsBuffer_);
            virtualStatsBuffer_ = {};
            virtualCacheBytes_ = 0;
        }
    }

    try {
        // Set 1 keeps its slot for set-2/3 numbering but is statically unused
        // by trace, telemetry, water-shade and virtual-trace; only solid
        // shading reads the brush params, so its layout keeps the brush set.
        std::vector<VkDescriptorSetLayout> setLayouts = {
            app->getDescriptorSetLayout(),
            emptySetLayout_,
            setLayout_,
            hitRecordSetLayout_
        };

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = kBasePushSize;

        // One pipeline layout shared by the telemetry debug pass and the R1
        // traversal pass (same sets 0/1/2/3 and the same push-constant block).
        {
            pipelineLayout_ = app->createPipelineLayout(
                setLayouts.data(), static_cast<uint32_t>(setLayouts.size()),
                &pushRange, 1, 0, "OctreeRaymarchRenderer: pipelineLayout");
            if (pipelineLayout_ == VK_NULL_HANDLE) {
                throw std::runtime_error("vkCreatePipelineLayout failed (raymarch)");
            }
        }

        // Opt-in Task M7 tile-local trace layout: same descriptor sets as the
        // production trace, with the 72 B push block visible to both vertex and
        // fragment stages (the tile vertex shader expands gl_InstanceIndex into
        // tile quads using pc.viewport). Created only when the env switch is
        // on so the default layout/cache identity is unchanged.
        if (tileLocalPrimaryEnabled_) {
            VkPushConstantRange tilePushRange{};
            tilePushRange.stageFlags =
                VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
            tilePushRange.offset = 0;
            tilePushRange.size = kBasePushSize;
            tileLocalPipelineLayout_ = app->createPipelineLayout(
                setLayouts.data(), static_cast<uint32_t>(setLayouts.size()),
                &tilePushRange, 1, 0,
                "OctreeRaymarchRenderer: tile-local pipelineLayout");
            if (tileLocalPipelineLayout_ == VK_NULL_HANDLE) {
                std::cerr << "[OctreeRaymarchRenderer] failed to create the "
                             "tile-local pipeline layout; falling back to the "
                             "production fullscreen trace." << std::endl;
            }
        }

        // Sharing layout for the two shading pipelines: solid shading keeps
        // the live brush params at set 1.
        std::vector<VkDescriptorSetLayout> shadingSetLayouts = {
            app->getDescriptorSetLayout(),
            app->getBrushParamsDescriptorSetLayout(),
            setLayout_,
            hitRecordSetLayout_
        };
        {
            shadingLayout_ = app->createPipelineLayout(
                shadingSetLayouts.data(),
                static_cast<uint32_t>(shadingSetLayouts.size()), &pushRange, 1,
                0, "OctreeRaymarchRenderer: shadingLayout");
            if (shadingLayout_ == VK_NULL_HANDLE) {
                throw std::runtime_error("vkCreatePipelineLayout failed (shading)");
            }
        }

        // Experimental SVSO trace layout: same sets 0/1/2, isolated set 3
        // (bindings 3..6) and the append-only 104 B push range. Keeping this
        // separate preserves the normal pipeline layout/cache identity.
        if (virtualHitRecordSetLayout_ != VK_NULL_HANDLE &&
            setLayout_ != VK_NULL_HANDLE) {
            std::vector<VkDescriptorSetLayout> virtualSetLayouts = {
                app->getDescriptorSetLayout(),
                emptySetLayout_,
                setLayout_,
                virtualHitRecordSetLayout_
            };
            VkPushConstantRange virtualPushRange{};
            virtualPushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
            virtualPushRange.offset = 0;
            virtualPushRange.size = sizeof(PushConstants);
            virtualPipelineLayout_ = app->createPipelineLayout(
                virtualSetLayouts.data(),
                static_cast<uint32_t>(virtualSetLayouts.size()),
                &virtualPushRange, 1, 0,
                "OctreeRaymarchRenderer: SVSO virtual pipelineLayout");
            if (virtualPipelineLayout_ == VK_NULL_HANDLE) {
                std::cerr << "[OctreeRaymarchRenderer] failed to create the "
                             "SVSO virtual pipeline layout; shared/virtual "
                             "trace unavailable." << std::endl;
            }
        }

        // The small march-telemetry debug module is queued asynchronously on
        // the first of the march-telemetry debug views; normal frames only
        // compile the split trace/shade pair below. The flat octree variants
        // are built eagerly; the procedural geometry/shading variants are
        // queued asynchronously on their first request.
        std::cout << "[OctreeRaymarchRenderer] march-telemetry pipeline deferred "
                     "(compiled only for the march-telemetry debug views)"
                  << std::endl;

        // Build the flat split trace/solid-shade pair eagerly. The flat water
        // shading module is compiled lazily on the first frame that actually
        // contains a water layer (keeps non-water scenes' startup/shader
        // compile memory low); procedural variants remain lazy as before.
        if (!buildTracePipeline(app, kShaderVariantFlat, true)) {
            throw std::runtime_error("flat octree shader variant unavailable");
        }
        // Task M7 opt-in prototype pipelines (never built with default env).
        // The stats variant reuses the identical flat trace fragment source
        // compiled with OCTREE_TRAVERSAL_STATS for both arms; the tile-local
        // pipeline pairs its fragment module with TileLocalTrace.vert.
        if (tileLocalPrimaryStatsEnabled_) {
            statsTracePipeline_ = createTracePipelineFromModule(
                app, pipelineLayout_,
                "shaders/renderer/octree/OctreeRaymarchTraceStatsFlat.frag.spv",
                "flat-stats", true);
            if (statsTracePipeline_ == VK_NULL_HANDLE) {
                std::cerr << "[OctreeRaymarchRenderer] traversal stats trace "
                             "pipeline unavailable; continuing with the "
                             "production trace module." << std::endl;
            }
        }
        if (tileLocalPrimaryEnabled_ &&
            tileLocalPipelineLayout_ != VK_NULL_HANDLE) {
            const char* tileFragPath =
                tileLocalPrimaryStatsEnabled_
                    ? "shaders/renderer/octree/"
                      "OctreeRaymarchTraceStatsFlat.frag.spv"
                    : kTraceModulePaths[kShaderVariantFlat];
            tileLocalTracePipeline_ = createTileLocalTracePipeline(
                app, tileLocalPipelineLayout_, tileFragPath,
                tileLocalPrimaryStatsEnabled_ ? "flat-stats" : "flat", true);
            if (tileLocalTracePipeline_ == VK_NULL_HANDLE) {
                std::cerr << "[OctreeRaymarchRenderer] tile-local trace "
                             "pipeline unavailable; falling back to the "
                             "production fullscreen trace." << std::endl;
            }
        }
        // When human/anatomy validation requested the compact character
        // module before initialization, build it directly as the flat
        // pipeline so the full static-shading module is never cold-compiled.
        const bool useCharacterCompact =
            characterCompactFlatShaderRequested_.load(
                std::memory_order_acquire);
        shadingPipeline_[kShaderVariantFlat] = createSolidShadePipeline(
            app, shadingLayout_, app->getSwapchainImageFormat(),
            kShaderVariantFlat, true, shadeDepthReject_,
            useCharacterCompact ? kCharacterCompactFlatShadePath : nullptr,
            useCharacterCompact ? ", compact-character" : nullptr);
        flatCharacterCompactActive_ = useCharacterCompact;
        if (shadingPipeline_[kShaderVariantFlat] == VK_NULL_HANDLE) {
            throw std::runtime_error("flat octree solid shading unavailable");
        }
        activeTraceVariant_ = kShaderVariantFlat;
        activeShadeVariant_ = kShaderVariantFlat;
        logSelectedVariantOnce();

        // Per-frame-in-flight hit records at the solid target size. Failure is
        // non-fatal: splitPathReady() then skips terrain frames; there is no
        // monolithic fallback pipeline.
        if (!createHitRecordTargets(app, app->getWidth(), app->getHeight())) {
            std::cerr << "[OctreeRaymarchRenderer] hit record targets unavailable; "
                         "split traversal/shading disabled (terrain skipped)."
                      << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] shader/pipeline setup failed ("
                  << e.what() << "); split raymarch disabled (terrain skipped)."
                  << std::endl;
    }
    if (tracePipeline_[kShaderVariantFlat] == VK_NULL_HANDLE ||
        shadingPipeline_[kShaderVariantFlat] == VK_NULL_HANDLE ||
        shadingLayout_ == VK_NULL_HANDLE) {
        loggedSplitUnavailable_ = true;
        std::cerr << "[OctreeRaymarchRenderer] split traversal/shading unavailable; "
                     "terrain frames will be skipped (no monolithic single-pass fallback)."
                  << std::endl;
    }

    // Once-per-revision payload derive pass (OctreeDerive.comp). It reuses the
    // set-2 layout (sets 0/1 are declared only for index compatibility with the
    // shader's set=2 binding and are never accessed) and carries an 8-byte
    // compute push constant. A missing module or pipeline is non-fatal: the
    // fragment march classifies at the cell centre and uses the fixed-0.5
    // fallback.
    if (setLayout_ != VK_NULL_HANDLE) {
        try {
            VkShaderModule deriveModule =
                app->getOrCreateShaderModule("shaders/computation/octree/OctreeDerive.comp.spv");
            if (deriveModule == VK_NULL_HANDLE) {
                std::cerr << "[OctreeRaymarchRenderer] missing "
                             "shaders/computation/octree/OctreeDerive.comp.spv; "
                             "using the fragment fallback." << std::endl;
            } else {
                VkPushConstantRange derivePush{};
                derivePush.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
                derivePush.offset = 0;
                derivePush.size = 8;

                std::vector<VkDescriptorSetLayout> deriveSetLayouts = {
                    emptySetLayout_,
                    emptySetLayout_,
                    setLayout_
                };
                deriveLayout_ = app->createPipelineLayout(
                    deriveSetLayouts.data(),
                    static_cast<uint32_t>(deriveSetLayouts.size()), &derivePush,
                    1, 0, "OctreeRaymarchRenderer: deriveLayout");
                if (deriveLayout_ == VK_NULL_HANDLE) {
                    std::cerr << "[OctreeRaymarchRenderer] failed to create the derive "
                                 "pipeline layout; using the fragment fallback."
                              << std::endl;
                } else {
                    VkPipelineShaderStageCreateInfo info{};
                    info.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                    info.stage = VK_SHADER_STAGE_COMPUTE_BIT;
                    info.module = deriveModule;
                    info.pName = "main";
                    std::cout << "[OctreeRaymarchRenderer] compiling derive "
                                 "compute pipeline..." << std::endl;
                    const auto deriveCompileStart = std::chrono::steady_clock::now();
                    derivePipeline_ = app->createComputePipeline(
                        info, deriveLayout_, 0,
                        "OctreeRaymarchRenderer: derivePipeline");
                    if (derivePipeline_ == VK_NULL_HANDLE) {
                        std::cerr << "[OctreeRaymarchRenderer] failed to create the derive "
                                     "pipeline; using the fragment fallback." << std::endl;
                    } else {
                        // T10: the derive pass shares the node-record layout but
                        // has its own module; its compile cost is independent.
                        std::cout << "[OctreeRaymarchRenderer] derive pipeline="
                                  << derivePipeline_ << " (compiled in "
                                  << elapsedMs(deriveCompileStart) << " ms)"
                                  << std::endl;
                    }
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "[OctreeRaymarchRenderer] derive pass unavailable ("
                      << e.what() << "); using the fragment fallback." << std::endl;
            derivePipeline_ = VK_NULL_HANDLE;
        }
    }

}

bool OctreeRaymarchRenderer::buildTracePipeline(VulkanApp* app, uint32_t variant,
                                                bool compileLog) {
    if (!app || variant >= kShaderVariantCount ||
        pipelineLayout_ == VK_NULL_HANDLE)
        return false;
    tracePipeline_[variant] = createTracePipeline(
        app, pipelineLayout_, variant, compileLog);
    return tracePipeline_[variant] != VK_NULL_HANDLE;
}

bool OctreeRaymarchRenderer::buildShadePipelines(VulkanApp* app, uint32_t variant,
                                                 bool compileLog) {
    if (!app || variant >= kShaderVariantCount ||
        shadingLayout_ == VK_NULL_HANDLE)
        return false;
    VkPipeline solid = VK_NULL_HANDLE;
    VkPipeline water = VK_NULL_HANDLE;
    createShadePipelines(app, shadingLayout_, app->getSwapchainImageFormat(),
                         variant, compileLog, shadeDepthReject_, solid, water);
    shadingPipeline_[variant] = solid;
    waterShadingPipeline_[variant] = water;
    return solid != VK_NULL_HANDLE && water != VK_NULL_HANDLE;
}

bool OctreeRaymarchRenderer::enqueueProceduralTracePipeline(VulkanApp* app) {
    if (!app || !proceduralAsyncState_ || pipelineLayout_ == VK_NULL_HANDLE)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = pipelineLayout_;
    const std::string key =
        proceduralTaskKey(asyncInstanceId_, "procedural-trace");
    std::cout << "[OctreeRaymarchRenderer] procedural trace pipeline queued "
                 "(asynchronous compile, High priority); flat traversal active "
                 "until ready"
              << std::endl;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline built = VK_NULL_HANDLE;
            try {
                built = createTracePipeline(app, layout,
                                            kShaderVariantProcedural, true);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] procedural trace pipeline "
                             "asynchronous compile failed ("
                          << e.what() << "); staying on flat traversal."
                          << std::endl;
                built = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = built;
                    built = VK_NULL_HANDLE;
                } else if (built != VK_NULL_HANDLE) {
                    state->traceReady[kShaderVariantProcedural] = built;
                } else {
                    state->traceFailed[kShaderVariantProcedural] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] procedural trace pipeline "
                             "unavailable; staying on flat traversal."
                          << std::endl;
                return false;
            }
            return built != VK_NULL_HANDLE;
        });
    if (!queued) {
        proceduralTraceFailed_.store(true, std::memory_order_release);
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "procedural trace pipeline; staying on flat traversal."
                  << std::endl;
    }
    return queued;
}

bool OctreeRaymarchRenderer::enqueueProceduralShadePipeline(VulkanApp* app) {
    if (!app || !proceduralAsyncState_ || shadingLayout_ == VK_NULL_HANDLE)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = shadingLayout_;
    const VkFormat colorFormat = app->getSwapchainImageFormat();
    const std::string key =
        proceduralTaskKey(asyncInstanceId_, "procedural-shading");
    const ProceduralShadeMode shadeMode = queryProceduralShadeMode(
        app, stadiumCompactShaderRequested_.load(std::memory_order_acquire));
    const bool compactStadium = shadeMode == ProceduralShadeMode::StadiumCompact;
    proceduralShadeCompactModule_ = compactStadium;
    const char* shadePathOverride =
        compactStadium ? proceduralShadeModulePath(shadeMode) : nullptr;
    if (compactStadium) {
        std::cout << "[OctreeRaymarchRenderer] RADV Mesa 25.2.8 live-stadium "
                     "workaround: using compact live procedural shading module "
                  << proceduralShadeModulePath(shadeMode)
                  << " (full 1.85 MB module exceeds driver cold-compile limit)"
                  << std::endl;
    }
    std::cout << "[OctreeRaymarchRenderer] procedural shading pipeline queued "
                 "(asynchronous compile, High priority); flat shading active "
                 "until ready"
              << std::endl;
    const bool depthReject = shadeDepthReject_;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout, colorFormat, depthReject, shadePathOverride]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline built = VK_NULL_HANDLE;
            try {
                built = createSolidShadePipeline(
                    app, layout, colorFormat, kShaderVariantProcedural, true,
                    depthReject, shadePathOverride);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] procedural shading "
                             "pipeline asynchronous compile failed ("
                          << e.what() << "); staying on flat shading "
                             "(fallback=flat)."
                          << std::endl;
                built = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = built;
                    built = VK_NULL_HANDLE;
                } else if (built != VK_NULL_HANDLE) {
                    state->shadingReady[kShaderVariantProcedural] = built;
                } else {
                    state->shadingFailed[kShaderVariantProcedural] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] procedural shading "
                             "pipeline unavailable; staying on flat shading "
                             "(fallback=flat)."
                          << std::endl;
                return false;
            }
            return built != VK_NULL_HANDLE;
        });
    if (!queued) {
        proceduralShadeFailed_.store(true, std::memory_order_release);
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "procedural shading pipeline; staying on flat shading "
                     "(fallback=flat)."
                  << std::endl;
    }
    return queued;
}

bool OctreeRaymarchRenderer::enqueueProceduralWaterShadePipeline(
    VulkanApp* app) {
    if (!app || !proceduralAsyncState_ || shadingLayout_ == VK_NULL_HANDLE)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = shadingLayout_;
    const VkFormat colorFormat = app->getSwapchainImageFormat();
    const std::string key =
        proceduralTaskKey(asyncInstanceId_, "procedural-water-shading");
    std::cout << "[OctreeRaymarchRenderer] procedural water shading pipeline "
                 "queued (asynchronous compile, High priority); flat water "
                 "shading active until ready"
              << std::endl;
    const bool depthReject = shadeDepthReject_;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout, colorFormat, depthReject]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline built = VK_NULL_HANDLE;
            try {
                built = createWaterShadePipeline(
                    app, layout, colorFormat, kShaderVariantProcedural, true,
                    depthReject);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] procedural water "
                             "shading pipeline asynchronous compile failed ("
                          << e.what() << "); keeping flat water shading."
                          << std::endl;
                built = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = built;
                    built = VK_NULL_HANDLE;
                } else if (built != VK_NULL_HANDLE) {
                    state->waterShadingReady[kShaderVariantProcedural] = built;
                } else {
                    state->waterShadingFailed[kShaderVariantProcedural] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] procedural water "
                             "shading pipeline unavailable; keeping flat "
                             "water shading."
                          << std::endl;
                return false;
            }
            return built != VK_NULL_HANDLE;
        });
    if (!queued) {
        proceduralWaterShadeFailed_.store(true, std::memory_order_release);
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "procedural water shading pipeline; keeping flat water "
                     "shading."
                  << std::endl;
    }
    return queued;
}

bool OctreeRaymarchRenderer::enqueueCompressedTracePipeline(VulkanApp* app,
                                                            uint32_t variant) {
    if (!app || !proceduralAsyncState_ || pipelineLayout_ == VK_NULL_HANDLE ||
        variant < kShaderVariantCompressedFlat ||
        variant > kShaderVariantCompressedProcedural)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = pipelineLayout_;
    const std::string key = proceduralTaskKey(
        asyncInstanceId_, variant == kShaderVariantCompressedFlat
                              ? "compressed-trace-flat"
                              : "compressed-trace-procedural");
    std::cout << "[OctreeRaymarchRenderer] compressed trace pipeline queued ("
              << shaderVariantName(variant)
              << ", asynchronous compile); original traversal active until ready"
              << std::endl;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout, variant]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline built = VK_NULL_HANDLE;
            try {
                built = createTracePipeline(app, layout, variant, true);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] compressed trace "
                             "pipeline asynchronous compile failed ("
                          << e.what() << "); using the original traversal."
                          << std::endl;
                built = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = built;
                    built = VK_NULL_HANDLE;
                } else if (built != VK_NULL_HANDLE) {
                    state->traceReady[variant] = built;
                } else {
                    state->traceFailed[variant] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] compressed trace "
                             "pipeline unavailable; using the original "
                             "traversal."
                          << std::endl;
                return false;
            }
            return built != VK_NULL_HANDLE;
        });
    if (!queued)
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "compressed trace pipeline; using the original traversal."
                  << std::endl;
    return queued;
}

bool OctreeRaymarchRenderer::enqueueCompressedShadePipeline(VulkanApp* app,
                                                            uint32_t variant) {
    if (!app || !proceduralAsyncState_ || shadingLayout_ == VK_NULL_HANDLE ||
        variant < kShaderVariantCompressedFlat ||
        variant > kShaderVariantCompressedProcedural)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = shadingLayout_;
    const VkFormat colorFormat = app->getSwapchainImageFormat();
    const std::string key = proceduralTaskKey(
        asyncInstanceId_, variant == kShaderVariantCompressedFlat
                              ? "compressed-shading-flat"
                              : "compressed-shading-procedural");
    std::cout << "[OctreeRaymarchRenderer] compressed shading pipeline queued ("
              << shaderVariantName(variant)
              << ", asynchronous compile); original shading active until ready"
              << std::endl;
    const bool depthReject = shadeDepthReject_;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout, colorFormat, variant, depthReject]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline solid = VK_NULL_HANDLE;
            try {
                solid = createSolidShadePipeline(app, layout, colorFormat,
                                                 variant, true, depthReject);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] compressed shading "
                             "pipeline asynchronous compile failed ("
                          << e.what() << "); using the original shading."
                          << std::endl;
                solid = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = solid;
                    solid = VK_NULL_HANDLE;
                } else if (solid != VK_NULL_HANDLE) {
                    state->shadingReady[variant] = solid;
                } else {
                    state->shadingFailed[variant] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] compressed shading "
                             "pipeline unavailable; using the original shading."
                          << std::endl;
                return false;
            }
            return solid != VK_NULL_HANDLE;
        });
    if (!queued)
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "compressed shading pipeline; using the original shading."
                  << std::endl;
    return queued;
}

bool OctreeRaymarchRenderer::enqueueCompressedWaterShadePipeline(
    VulkanApp* app, uint32_t variant) {
    if (!app || !proceduralAsyncState_ || shadingLayout_ == VK_NULL_HANDLE ||
        variant < kShaderVariantCompressedFlat ||
        variant > kShaderVariantCompressedProcedural)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = shadingLayout_;
    const VkFormat colorFormat = app->getSwapchainImageFormat();
    const std::string key = proceduralTaskKey(
        asyncInstanceId_, variant == kShaderVariantCompressedFlat
                              ? "compressed-water-shading-flat"
                              : "compressed-water-shading-procedural");
    std::cout << "[OctreeRaymarchRenderer] compressed water shading pipeline "
                 "queued ("
              << shaderVariantName(variant)
              << ", asynchronous low-priority compile); flat water shading "
                 "active until ready"
              << std::endl;
    const bool depthReject = shadeDepthReject_;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::Low,
        [app, state, layout, colorFormat, variant, depthReject]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline water = VK_NULL_HANDLE;
            try {
                water = createWaterShadePipeline(app, layout, colorFormat,
                                                 variant, true, depthReject);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] compressed water "
                             "shading pipeline asynchronous compile failed ("
                          << e.what() << "); keeping flat water shading."
                          << std::endl;
                water = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = water;
                    water = VK_NULL_HANDLE;
                } else if (water != VK_NULL_HANDLE) {
                    state->waterShadingReady[variant] = water;
                } else {
                    state->waterShadingFailed[variant] = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] compressed water shading "
                             "pipeline unavailable; keeping flat water shading."
                          << std::endl;
                return false;
            }
            return water != VK_NULL_HANDLE;
        });
    if (!queued)
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "compressed water shading pipeline; keeping flat water "
                     "shading."
                  << std::endl;
    return queued;
}

bool OctreeRaymarchRenderer::enqueueVirtualTracePipeline(VulkanApp* app) {
    if (!app || !proceduralAsyncState_ || virtualPipelineLayout_ == VK_NULL_HANDLE)
        return false;
    auto state = proceduralAsyncState_;
    const VkPipelineLayout layout = virtualPipelineLayout_;
    const std::string key =
        proceduralTaskKey(asyncInstanceId_, "virtual-svso-trace");
    std::cout << "[OctreeRaymarchRenderer] SVSO virtual trace pipeline queued "
                 "(asynchronous compile, High priority); normal traversal "
                 "stays active until ready"
              << std::endl;
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        key, PipelinePriority::High,
        [app, state, layout]() -> bool {
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) return false;
            }
            VkPipeline built = VK_NULL_HANDLE;
            try {
                built = createVirtualTracePipeline(app, layout, true);
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] SVSO virtual trace "
                             "pipeline asynchronous compile failed ("
                          << e.what() << "); using normal traversal."
                          << std::endl;
                built = VK_NULL_HANDLE;
            }
            VkPipeline discard = VK_NULL_HANDLE;
            bool failed = false;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->cancelled) {
                    discard = built;
                    built = VK_NULL_HANDLE;
                } else if (built != VK_NULL_HANDLE) {
                    state->virtualTraceReady = built;
                } else {
                    state->virtualTraceFailed = true;
                    failed = true;
                }
            }
            if (discard != VK_NULL_HANDLE) app->releasePipeline(discard);
            if (failed) {
                std::cerr << "[OctreeRaymarchRenderer] SVSO virtual trace "
                             "pipeline unavailable; using normal traversal."
                          << std::endl;
                return false;
            }
            return built != VK_NULL_HANDLE;
        });
    if (!queued) {
        virtualTraceFailed_.store(true, std::memory_order_release);
        std::cerr << "[OctreeRaymarchRenderer] failed to queue asynchronous "
                     "SVSO virtual trace pipeline; using normal traversal."
                  << std::endl;
    }
    return queued;
}

void OctreeRaymarchRenderer::adoptProceduralPipelines() {
    if (!proceduralAsyncState_) return;
    std::array<VkPipeline, kShaderVariantCount> trace{};
    std::array<VkPipeline, kShaderVariantCount> shading{};
    std::array<VkPipeline, kShaderVariantCount> waterShading{};
    std::array<bool, kShaderVariantCount> traceFailed{};
    std::array<bool, kShaderVariantCount> shadingFailed{};
    std::array<bool, kShaderVariantCount> waterShadingFailed{};
    VkPipeline virtualTrace = VK_NULL_HANDLE;
    bool virtualTraceFailed = false;
    {
        std::lock_guard<std::mutex> lock(proceduralAsyncState_->mutex);
        virtualTrace = proceduralAsyncState_->virtualTraceReady;
        proceduralAsyncState_->virtualTraceReady = VK_NULL_HANDLE;
        virtualTraceFailed = proceduralAsyncState_->virtualTraceFailed;
        proceduralAsyncState_->virtualTraceFailed = false;
        for (uint32_t v = 0; v < kShaderVariantCount; ++v) {
            trace[v] = proceduralAsyncState_->traceReady[v];
            proceduralAsyncState_->traceReady[v] = VK_NULL_HANDLE;
            shading[v] = proceduralAsyncState_->shadingReady[v];
            proceduralAsyncState_->shadingReady[v] = VK_NULL_HANDLE;
            waterShading[v] = proceduralAsyncState_->waterShadingReady[v];
            proceduralAsyncState_->waterShadingReady[v] = VK_NULL_HANDLE;
            traceFailed[v] = proceduralAsyncState_->traceFailed[v];
            proceduralAsyncState_->traceFailed[v] = false;
            shadingFailed[v] = proceduralAsyncState_->shadingFailed[v];
            proceduralAsyncState_->shadingFailed[v] = false;
            waterShadingFailed[v] =
                proceduralAsyncState_->waterShadingFailed[v];
            proceduralAsyncState_->waterShadingFailed[v] = false;
        }
    }
    if (virtualTrace != VK_NULL_HANDLE) {
        virtualTracePipeline_ = virtualTrace;
        virtualTraceReady_.store(true, std::memory_order_release);
    }
    if (virtualTraceFailed) {
        virtualTraceFailed_.store(true, std::memory_order_release);
    }
    for (uint32_t v = 0; v < kShaderVariantCount; ++v) {
        if (trace[v] != VK_NULL_HANDLE) {
            tracePipeline_[v] = trace[v];
            if (v == kShaderVariantProcedural)
                proceduralTraceReady_.store(true, std::memory_order_release);
        }
        if (shading[v] != VK_NULL_HANDLE) {
            shadingPipeline_[v] = shading[v];
            if (v == kShaderVariantProcedural) {
                const bool wasReady =
                    proceduralShadeReady_.exchange(true,
                                                   std::memory_order_acq_rel);
                if (!wasReady) {
                    const ProceduralShadeMode mode =
                        proceduralShadeCompactModule_
                            ? ProceduralShadeMode::StadiumCompact
                            : ProceduralShadeMode::Full;
                    std::cout << "[OctreeRaymarchRenderer] procedural shading "
                                 "pipeline adopted (live mode="
                              << proceduralShadeModeName(mode)
                              << ", module=" << proceduralShadeModulePath(mode)
                              << ", handle=" << shading[v] << ")"
                              << std::endl;
                }
            }
        }
        if (waterShading[v] != VK_NULL_HANDLE) {
            waterShadingPipeline_[v] = waterShading[v];
            if (v == kShaderVariantProcedural)
                proceduralWaterReady_.store(true, std::memory_order_release);
        }
        if (v == kShaderVariantProcedural) {
            if (traceFailed[v])
                proceduralTraceFailed_.store(true, std::memory_order_release);
            if (shadingFailed[v])
                proceduralShadeFailed_.store(true, std::memory_order_release);
            if (waterShadingFailed[v])
                proceduralWaterShadeFailed_.store(true,
                                                  std::memory_order_release);
        }
        if (v >= kShaderVariantCompressedFlat) {
            const uint32_t c = v - kShaderVariantCompressedFlat;
            if (traceFailed[v]) compressedTraceFailed_[c] = true;
            if (shadingFailed[v]) compressedShadeFailed_[c] = true;
            if (waterShadingFailed[v]) compressedWaterFailed_[c] = true;
        }
    }
}

void OctreeRaymarchRenderer::releaseProceduralMailbox(VulkanApp* app) {
    if (!proceduralAsyncState_) return;
    std::array<VkPipeline, kShaderVariantCount> trace{};
    std::array<VkPipeline, kShaderVariantCount> shading{};
    std::array<VkPipeline, kShaderVariantCount> waterShading{};
    VkPipeline virtualTrace = VK_NULL_HANDLE;
    {
        std::lock_guard<std::mutex> lock(proceduralAsyncState_->mutex);
        proceduralAsyncState_->cancelled = true;
        virtualTrace = proceduralAsyncState_->virtualTraceReady;
        proceduralAsyncState_->virtualTraceReady = VK_NULL_HANDLE;
        for (uint32_t v = 0; v < kShaderVariantCount; ++v) {
            trace[v] = proceduralAsyncState_->traceReady[v];
            proceduralAsyncState_->traceReady[v] = VK_NULL_HANDLE;
            shading[v] = proceduralAsyncState_->shadingReady[v];
            proceduralAsyncState_->shadingReady[v] = VK_NULL_HANDLE;
            waterShading[v] = proceduralAsyncState_->waterShadingReady[v];
            proceduralAsyncState_->waterShadingReady[v] = VK_NULL_HANDLE;
        }
    }
    if (!app) return;
    if (virtualTrace != VK_NULL_HANDLE)
        app->releasePipeline(virtualTrace);
    for (uint32_t v = 0; v < kShaderVariantCount; ++v) {
        if (trace[v] != VK_NULL_HANDLE) app->releasePipeline(trace[v]);
        if (shading[v] != VK_NULL_HANDLE) app->releasePipeline(shading[v]);
        if (waterShading[v] != VK_NULL_HANDLE)
            app->releasePipeline(waterShading[v]);
    }
}

void OctreeRaymarchRenderer::resolveShaderVariants(VulkanApp* app,
                                                   int debugMode) {
    if (!app) return;
    adoptProceduralPipelines();
    const bool traceRequested =
        proceduralTraceRequested_.load(std::memory_order_acquire);
    const bool shadeRequested =
        proceduralShadeRequested_.load(std::memory_order_acquire);
    const bool compressed =
        compressedActive_.load(std::memory_order_acquire);
    const bool debugVirtual = isVirtualSdfDebugMode(debugMode);
    const bool virtualNeeded =
        (virtualLocalEnabled_ && traceRequested) || debugVirtual;
    if (virtualNeeded &&
        !virtualTraceRequested_.load(std::memory_order_acquire))
        virtualTraceRequested_.store(true, std::memory_order_release);
    // Queue the SVSO virtual trace first. When it is requested it supersedes
    // the procedural trace (same hit-record contract, plus the virtual
    // hierarchy), so the redundant procedural trace module is not compiled
    // alongside it. If the SVSO compile fails, the next frame requests the
    // normal procedural trace as the fallback.
    if (virtualNeeded &&
        virtualTracePipeline_ == VK_NULL_HANDLE &&
        !virtualTraceAttempted_) {
        virtualTraceAttempted_ = true;
        enqueueVirtualTracePipeline(app);
    }
    const bool virtualTraceCouldServe =
        virtualNeeded && !virtualTraceFailed_.load(std::memory_order_acquire) &&
        (virtualTracePipeline_ != VK_NULL_HANDLE || virtualTraceAttempted_);

    auto requestNormalVariants = [&]() {
        if (traceRequested &&
            tracePipeline_[kShaderVariantProcedural] == VK_NULL_HANDLE &&
            !proceduralTraceAttempted_ && !virtualTraceCouldServe) {
            proceduralTraceAttempted_ = true;
            enqueueProceduralTracePipeline(app);
        }
        if (shadeRequested) {
            if (shadingPipeline_[kShaderVariantProcedural] == VK_NULL_HANDLE &&
                !proceduralShadeAttempted_) {
                proceduralShadeAttempted_ = true;
                enqueueProceduralShadePipeline(app);
            }
            if (proceduralWaterShadingEnabled_ &&
                waterShadingPipeline_[kShaderVariantProcedural] ==
                    VK_NULL_HANDLE &&
                !proceduralWaterShadeAttempted_) {
                proceduralWaterShadeAttempted_ = true;
                enqueueProceduralWaterShadePipeline(app);
            }
        }
    };

    bool compressedPending = false;
    if (compressed) {
        const uint32_t traceCompressed = traceRequested
            ? kShaderVariantCompressedProcedural
            : kShaderVariantCompressedFlat;
        const uint32_t traceSlot =
            traceCompressed - kShaderVariantCompressedFlat;
        if (tracePipeline_[traceCompressed] == VK_NULL_HANDLE &&
            !compressedTraceAttempted_[traceSlot] &&
            !compressedTraceFailed_[traceSlot]) {
            compressedTraceAttempted_[traceSlot] = true;
            enqueueCompressedTracePipeline(app, traceCompressed);
        }
        if (tracePipeline_[traceCompressed] != VK_NULL_HANDLE) {
            activeTraceVariant_ = traceCompressed;
        } else {
            compressedPending = compressedPending ||
                !compressedTraceFailed_[traceSlot];
            // Only request the ordinary procedural variant when the compressed
            // variant failed permanently; while it is compiling, the flat
            // original traversal is the documented temporary fallback.
            if (compressedTraceFailed_[traceSlot]) requestNormalVariants();
            activeTraceVariant_ =
                (compressedTraceFailed_[traceSlot] && traceRequested &&
                 tracePipeline_[kShaderVariantProcedural] != VK_NULL_HANDLE)
                    ? kShaderVariantProcedural
                    : kShaderVariantFlat;
        }

        const uint32_t shadeCompressed = shadeRequested
            ? kShaderVariantCompressedProcedural
            : kShaderVariantCompressedFlat;
        const uint32_t shadeSlot =
            shadeCompressed - kShaderVariantCompressedFlat;
        if (shadingPipeline_[shadeCompressed] == VK_NULL_HANDLE &&
            !compressedShadeAttempted_[shadeSlot] &&
            !compressedShadeFailed_[shadeSlot]) {
            compressedShadeAttempted_[shadeSlot] = true;
            enqueueCompressedShadePipeline(app, shadeCompressed);
        }
        if (shadingPipeline_[shadeCompressed] != VK_NULL_HANDLE) {
            activeShadeVariant_ = shadeCompressed;
            if (compressedWaterShadingEnabled_ &&
                waterShadingPipeline_[shadeCompressed] == VK_NULL_HANDLE &&
                !compressedWaterAttempted_[shadeSlot] &&
                !compressedWaterFailed_[shadeSlot]) {
                compressedWaterAttempted_[shadeSlot] = true;
                enqueueCompressedWaterShadePipeline(app, shadeCompressed);
            }
        } else {
            compressedPending = compressedPending ||
                !compressedShadeFailed_[shadeSlot];
            if (compressedShadeFailed_[shadeSlot]) requestNormalVariants();
            activeShadeVariant_ =
                (compressedShadeFailed_[shadeSlot] && shadeRequested &&
                 shadingPipeline_[kShaderVariantProcedural] != VK_NULL_HANDLE)
                    ? kShaderVariantProcedural
                    : kShaderVariantFlat;
        }
    } else {
        requestNormalVariants();
        activeTraceVariant_ =
            (traceRequested &&
             tracePipeline_[kShaderVariantProcedural] != VK_NULL_HANDLE)
                ? kShaderVariantProcedural
                : kShaderVariantFlat;
        // Solid shading readiness is enough to select the procedural shading
        // variant; drawShading() uses the flat water pipeline by default (or
        // the opt-in procedural water pipeline once its
        // VULKAN_PROCEDURAL_WATER job publishes).
        activeShadeVariant_ =
            (shadeRequested &&
             shadingPipeline_[kShaderVariantProcedural] != VK_NULL_HANDLE)
                ? kShaderVariantProcedural
                : kShaderVariantFlat;
    }
    compressedPipelinesPending_.store(compressedPending,
                                      std::memory_order_release);
    logSelectedVariantOnce();
}

void OctreeRaymarchRenderer::logSelectedVariantOnce() {
    const int key = static_cast<int>(activeTraceVariant_) * 8 +
                    static_cast<int>(activeShadeVariant_);
    if (loggedVariant_ == key) return;
    loggedVariant_ = key;
    const char* shadeMode = "flat";
    if (activeShadeVariant_ == kShaderVariantProcedural) {
        shadeMode = proceduralShadeModeName(
            proceduralShadeCompactModule_
                ? ProceduralShadeMode::StadiumCompact
                : ProceduralShadeMode::Full);
    }
    std::cout << "[OctreeRaymarchRenderer] shader variant trace="
              << shaderVariantName(activeTraceVariant_)
              << " shade=" << shaderVariantName(activeShadeVariant_)
              << " live_mode=" << shadeMode
              << " selected (procedural/compressed variants compile "
                 "asynchronously only when requested; loaded-only frames stay "
                 "flat)"
              << std::endl;
}

void OctreeRaymarchRenderer::setSurfaceWaterBuffers(VkBuffer mainBuffer) {
    if (app_ == nullptr || surfaceWaterDummy_.buffer == VK_NULL_HANDLE) return;
    VkBuffer main = mainBuffer != VK_NULL_HANDLE ? mainBuffer
                                                 : surfaceWaterDummy_.buffer;
    VkDevice device = app_->getDevice();
    for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
        if (sets_[fi] == VK_NULL_HANDLE) continue;
        DescriptorWriter(device)
            .writeBuffer(sets_[fi], 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                         main, 0, app_->getClampedWholeSizeRange(main))
            .flush();
    }
}

void OctreeRaymarchRenderer::cleanup(VulkanApp* app) {
    if (app) {
        resetProgressiveGpuStreamingInternal();
        for (auto& revision : revisions_)
            destroyRevisionBuffers(revision);
        revisions_.clear();
        for (auto& revision : compressedRevisions_)
            destroyCompressedRevisionBuffers(revision);
        compressedRevisions_.clear();
        destroyCompressedStaging();
        destroyDynamicSdfBuffers(app);
        if (compressedDummy_.buffer != VK_NULL_HANDLE)
            app->destroyBuffer(compressedDummy_);
        compressedDummy_ = {};
        if (surfaceWaterDummy_.buffer != VK_NULL_HANDLE)
            app->destroyBuffer(surfaceWaterDummy_);
        surfaceWaterDummy_ = {};
        slotCompressed_.fill(-1);
        compressedMirror_.clear();
        compressedMirrorValid_ = false;
        compressedMirrorVersion_ = 0;
        // T8: the persistent staging arena is owned by this renderer. Release
        // it after the revisions (which may still reference its bytes only on
        // the host) and before app_ is cleared.
        destroyUploadStaging();
        refusedVersion_ = 0;
        failedVersion_ = 0;
        // R1 record targets are owned by this renderer (not the resource
        // manager): release them in reverse order of creation, after the
        // revisions and before the device goes away.
        readVisibilityStats(app);
        readVirtualStats(app);
        destroyHitRecordTargets(app);
        if (visibilityStatsBuffer_.buffer != VK_NULL_HANDLE) {
            app->destroyBuffer(visibilityStatsBuffer_);
        }
        visibilityStatsBuffer_ = {};
        for (Buffer& buffer : virtualCacheBuffers_) {
            if (buffer.buffer != VK_NULL_HANDLE) app->destroyBuffer(buffer);
            buffer = {};
        }
        virtualCacheBytes_ = 0;
        if (virtualStatsBuffer_.buffer != VK_NULL_HANDLE)
            app->destroyBuffer(virtualStatsBuffer_);
        virtualStatsBuffer_ = {};
        // Stop any pending procedural mailbox publication and release handles
        // that completed but were never adopted by a frame.
        releaseProceduralMailbox(app);
        // Release the registry references; shared pipelines/layouts survive
        // while other renderers still own them.
        if (derivePipeline_ != VK_NULL_HANDLE) {
            app->releasePipeline(derivePipeline_);
        }
        if (deriveLayout_ != VK_NULL_HANDLE) {
            app->releasePipelineLayout(deriveLayout_);
        }
        if (tileLocalTracePipeline_ != VK_NULL_HANDLE) {
            app->releasePipeline(tileLocalTracePipeline_);
        }
        if (statsTracePipeline_ != VK_NULL_HANDLE) {
            app->releasePipeline(statsTracePipeline_);
        }
        if (tileLocalPipelineLayout_ != VK_NULL_HANDLE) {
            app->releasePipelineLayout(tileLocalPipelineLayout_);
        }
        if (vehicleCompactFlatShadingPipeline_ != VK_NULL_HANDLE) {
            app->releasePipeline(vehicleCompactFlatShadingPipeline_);
        }
        if (characterCompactFlatShadingPipeline_ != VK_NULL_HANDLE) {
            app->releasePipeline(characterCompactFlatShadingPipeline_);
        }
        if (emptySetLayout_ != VK_NULL_HANDLE) {
            app->releaseDescriptorSetLayout(emptySetLayout_);
        }
    }
    if (!app) {
        if (proceduralAsyncState_) {
            std::lock_guard<std::mutex> lock(proceduralAsyncState_->mutex);
            proceduralAsyncState_->cancelled = true;
        }
    }
    proceduralAsyncState_.reset();
    dynamicSdfSimulation_ = nullptr;
    asyncInstanceId_ = 0;
    derivePipeline_ = VK_NULL_HANDLE;
    deriveLayout_ = VK_NULL_HANDLE;
    tileLocalPipelineLayout_ = VK_NULL_HANDLE;
    tileLocalTracePipeline_ = VK_NULL_HANDLE;
    statsTracePipeline_ = VK_NULL_HANDLE;
    tileLocalPrimaryEnabled_ = false;
    tileLocalPrimaryStatsEnabled_ = false;
    loggedTileLocalActive_ = false;
    loggedTileLocalFallback_ = false;
    loggedStatsTraceActive_ = false;
    loggedStatsTraceFallback_ = false;
    emptySetLayout_ = VK_NULL_HANDLE;
    sets_.fill(VK_NULL_HANDLE);
    slotRevision_.fill(-1);
    progressiveGpuCoordinator_.reset();
    progressiveGpuStreamingEnabled_ = false;
    progressiveGpuSlotTokens_.fill(0u);
    progressiveGpuSlotBoundSequence_.fill(0u);
    progressiveRevisionIndex_ = -1;
    app_ = nullptr;
    // The layout/pool/pipeline are registered with VulkanResourceManager at
    // creation and destroyed by it at shutdown (same contract as the other
    // renderers).
    setLayout_ = VK_NULL_HANDLE;
    telemetryPipeline_.fill(VK_NULL_HANDLE);
    telemetryPipelineAttempted_.fill(false);
    proceduralTraceRequested_.store(false, std::memory_order_release);
    proceduralShadeRequested_.store(false, std::memory_order_release);
    stadiumCompactShaderRequested_.store(false, std::memory_order_release);
    vehicleCompactFlatShaderRequested_.store(false, std::memory_order_release);
    vehicleCompactFlatShadingPipeline_ = VK_NULL_HANDLE;
    vehicleCompactFlatShaderAttempted_ = false;
    characterCompactFlatShaderRequested_.store(false, std::memory_order_release);
    characterCompactFlatShadingPipeline_ = VK_NULL_HANDLE;
    characterCompactFlatShaderAttempted_ = false;
    flatCharacterCompactActive_ = false;
    proceduralTraceReady_.store(false, std::memory_order_release);
    proceduralTraceFailed_.store(false, std::memory_order_release);
    proceduralShadeReady_.store(false, std::memory_order_release);
    proceduralShadeFailed_.store(false, std::memory_order_release);
    proceduralWaterReady_.store(false, std::memory_order_release);
    proceduralWaterShadeFailed_.store(false, std::memory_order_release);
    virtualTraceRequested_.store(false, std::memory_order_release);
    virtualTraceReady_.store(false, std::memory_order_release);
    virtualTraceFailed_.store(false, std::memory_order_release);
    proceduralTraceAttempted_ = false;
    proceduralShadeAttempted_ = false;
    proceduralShadeCompactModule_ = false;
    proceduralWaterShadeAttempted_ = false;
    proceduralWaterShadingEnabled_ = false;
    virtualTraceAttempted_ = false;
    virtualTracePipeline_ = VK_NULL_HANDLE;
    virtualHitRecordSetLayout_ = VK_NULL_HANDLE;
    virtualRecordSets_.fill(VK_NULL_HANDLE);
    virtualPipelineLayout_ = VK_NULL_HANDLE;
    virtualDebugPipeline_ = VK_NULL_HANDLE;
    virtualDebugPipelineAttempted_ = false;
    currentDebugMode_ = -1;
    compressedActive_.store(false, std::memory_order_release);
    compressedPipelinesPending_.store(false, std::memory_order_release);
    compressedTraceAttempted_.fill(false);
    compressedShadeAttempted_.fill(false);
    compressedTraceFailed_.fill(false);
    compressedShadeFailed_.fill(false);
    compressedWaterAttempted_.fill(false);
    compressedWaterFailed_.fill(false);
    compressedWaterShadingEnabled_ = false;
    virtualLocalEnabled_ = false;
    virtualSharedEnabled_ = false;
    virtualStatsEnabled_ = false;
    virtualFlags_ = 0;
    virtualConfigLogKey_ = ~0ull;
    virtualCacheEntries_ = 16384;
    virtualCacheBuffers_.fill(Buffer{});
    virtualStatsBuffer_ = {};
    loggedVirtualDebugUnavailable_ = false;
    loggedVirtualTraceActive_ = false;
    activeTraceVariant_ = kShaderVariantFlat;
    activeShadeVariant_ = kShaderVariantFlat;
    loggedVariant_ = -1;
    loggedSplitUnavailable_ = false;
    loggedTelemetryUnavailable_ = false;
    loggedHitRecordSizeMismatch_ = false;
    pipelineLayout_ = VK_NULL_HANDLE;
    tracePipeline_.fill(VK_NULL_HANDLE);
    shadingPipeline_.fill(VK_NULL_HANDLE);
    waterShadingPipeline_.fill(VK_NULL_HANDLE);
    shadingLayout_ = VK_NULL_HANDLE;
    hitRecordSetLayout_ = VK_NULL_HANDLE;
    hitRecordSets_.fill(VK_NULL_HANDLE);
    hitRecordSampler_ = VK_NULL_HANDLE;
    maxNodes_ = 0;
}

bool OctreeRaymarchRenderer::bindSlotRevision(uint32_t fi, int revision) {
    if (revision < 0 || static_cast<size_t>(revision) >= revisions_.size())
        return false;
    if (slotRevision_[fi] == revision) return true;
    const auto bindStart = std::chrono::steady_clock::now();

    SharedRevision& rev = revisions_[revision];
    if (rev.node.buffer == VK_NULL_HANDLE || rev.root.buffer == VK_NULL_HANDLE)
        return false;

    // Descriptor updates happen on the frame thread after this slot's fence,
    // so the old revision cannot still be read by this slot. Other slots keep
    // their own user count; the last release destroys the buffers.
    DescriptorWriter(app_->getDevice())
        .writeBuffer(sets_[fi], 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     rev.node.buffer, 0,
                     app_->getClampedWholeSizeRange(rev.node.buffer))
        .writeBuffer(sets_[fi], 1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     rev.root.buffer, 0,
                     app_->getClampedWholeSizeRange(rev.root.buffer))
        .flush();

    if (slotRevision_[fi] >= 0) {
        if (static_cast<size_t>(slotRevision_[fi]) < revisions_.size()) {
            SharedRevision& old = revisions_[slotRevision_[fi]];
            if (old.users > 0) --old.users;
            if (old.users == 0) destroyRevisionBuffers(old);
        }
        slotRevision_[fi] = -1;
    }
    ++rev.users;
    slotRevision_[fi] = revision;
    if (rev.hasProgressiveMetadata &&
        progressiveGpuSlotBoundSequence_[fi] !=
            rev.progressiveMetadata.publicationSequence) {
        progressiveGpuSlotBoundSequence_[fi] =
            rev.progressiveMetadata.publicationSequence;
        const double bindMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - bindStart).count();
        std::cout << "[OctreeRaymarchRenderer] Task G frame slot=" << fi
                  << " revision=" << rev.version
                  << " publicationSeq="
                  << rev.progressiveMetadata.publicationSequence
                  << " sourceEpoch="
                  << rev.progressiveMetadata.sourceIdentity.contentEpoch
                  << " nodes=" << rev.nodeCount
                  << " roots=" << rev.rootCount
                  << " tableRev=" << rev.progressiveMetadata.version.primary
                  << ":" << rev.progressiveMetadata.version.secondary
                  << " bindMs=" << bindMs << std::endl;
    }
    return true;
}

void OctreeRaymarchRenderer::releaseSlotRevision(uint32_t fi) {
    if (fi >= RAYMARCH_FRAMES || slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
        return;
    const int index = slotRevision_[fi];
    slotRevision_[fi] = -1;
    SharedRevision& rev = revisions_[index];
    if (rev.users > 0) --rev.users;
    if (rev.users == 0) destroyRevisionBuffers(rev);
}

int OctreeRaymarchRenderer::acquireRevision() {
    for (size_t i = 0; i < revisions_.size(); ++i) {
        if (revisions_[i].users == 0) {
            destroyRevisionBuffers(revisions_[i]);
            return static_cast<int>(i);
        }
    }
    revisions_.emplace_back();
    return static_cast<int>(revisions_.size() - 1);
}

void OctreeRaymarchRenderer::destroyRevisionBuffers(SharedRevision& revision) {
    if (revision.version != 0) {
        std::cout << "[OctreeRaymarchRenderer] revision " << revision.version
                  << " released";
        if (revision.hasProgressiveMetadata) {
            std::cout << " publicationSeq="
                      << revision.progressiveMetadata.publicationSequence
                      << " sourceEpoch="
                      << revision.progressiveMetadata.sourceIdentity
                             .contentEpoch
                      << " nodes=" << revision.nodeCount;
        }
        std::cout << std::endl;
    }
    if (app_) {
        if (revision.node.buffer != VK_NULL_HANDLE) app_->destroyBuffer(revision.node);
        if (revision.root.buffer != VK_NULL_HANDLE) app_->destroyBuffer(revision.root);
    }
    revision.node = Buffer{};
    revision.root = Buffer{};
    revision.version = 0;
    revision.nodeCount = 0;
    revision.rootCount = 0;
    revision.users = 0;
    revision.derived = false;
    revision.derivedSlot = 0;
    revision.derivedSerial = 0;
    revision.progressiveMetadata = ProgressiveGpuRepresentationMetadata{};
    revision.hasProgressiveMetadata = false;
}

bool OctreeRaymarchRenderer::ensureUploadStaging(VkDeviceSize bytes) {
    if (!app_ || bytes == 0) return false;
    if (uploadStaging_.buffer.buffer != VK_NULL_HANDLE) {
        if (uploadStaging_.capacity >= bytes &&
            uploadStaging_.buffer.mappedData != nullptr)
            return true;
        // Growing (or a lost mapping) means the mirror no longer describes
        // the revision the next publish starts from: drop it and take the
        // full host path for that publish.
        destroyUploadStaging();
    }
    try {
        uploadStaging_.buffer = app_->createBuffer(
            bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            /*zeroInit=*/false);
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] staging arena allocation failed ("
                  << e.what() << "); using the legacy device-local upload path"
                  << std::endl;
        destroyUploadStaging();
        return false;
    }
    if (uploadStaging_.buffer.buffer == VK_NULL_HANDLE ||
        uploadStaging_.buffer.mappedData == nullptr) {
        std::cerr << "[OctreeRaymarchRenderer] staging arena is not host-mapped; "
                     "using the legacy device-local upload path"
                  << std::endl;
        destroyUploadStaging();
        return false;
    }
    uploadStaging_.capacity = bytes;
    uploadStaging_.valid = false;
    return true;
}

void OctreeRaymarchRenderer::destroyUploadStaging() {
    if (app_ && uploadStaging_.buffer.buffer != VK_NULL_HANDLE)
        app_->destroyBuffer(uploadStaging_.buffer);
    uploadStaging_ = UploadStaging{};
}

bool OctreeRaymarchRenderer::ensureCompressedStaging(VkDeviceSize bytes) {
    if (!app_ || bytes == 0) return false;
    if (compressedStaging_.buffer != VK_NULL_HANDLE &&
        compressedStagingCapacity_ >= bytes &&
        compressedStaging_.mappedData != nullptr) {
        return true;
    }
    destroyCompressedStaging();
    try {
        compressedStaging_ = app_->createBuffer(
            bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            /*zeroInit=*/false);
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] compressed staging buffer "
                     "allocation failed ("
                  << e.what() << ")" << std::endl;
        compressedStaging_ = {};
        compressedStagingCapacity_ = 0;
        return false;
    }
    compressedStagingCapacity_ = bytes;
    return compressedStaging_.mappedData != nullptr;
}

void OctreeRaymarchRenderer::destroyCompressedStaging() {
    if (app_ && compressedStaging_.buffer != VK_NULL_HANDLE)
        app_->destroyBuffer(compressedStaging_);
    compressedStaging_ = {};
    compressedStagingCapacity_ = 0;
}

void OctreeRaymarchRenderer::destroyCompressedRevisionBuffers(
    CompressedRevision& revision) {
    if (app_ && revision.buffer.buffer != VK_NULL_HANDLE)
        app_->destroyBuffer(revision.buffer);
    revision = CompressedRevision{};
}

int OctreeRaymarchRenderer::acquireCompressedRevision() {
    for (size_t i = 0; i < compressedRevisions_.size(); ++i) {
        if (compressedRevisions_[i].users == 0) {
            destroyCompressedRevisionBuffers(compressedRevisions_[i]);
            return static_cast<int>(i);
        }
    }
    compressedRevisions_.emplace_back();
    return static_cast<int>(compressedRevisions_.size() - 1);
}

bool OctreeRaymarchRenderer::bindSlotCompressed(uint32_t fi, int revision) {
    if (!app_ || fi >= RAYMARCH_FRAMES || revision < 0 ||
        static_cast<size_t>(revision) >= compressedRevisions_.size() ||
        sets_[fi] == VK_NULL_HANDLE)
        return false;
    CompressedRevision& rev = compressedRevisions_[revision];
    if (rev.buffer.buffer == VK_NULL_HANDLE) return false;
    if (slotCompressed_[fi] == revision) return true;

    // Same frame-thread/fence-wait contract as bindSlotRevision(): this slot's
    // prior submission has completed, so rewriting descriptor binding 2 cannot
    // race an in-flight read by this slot. Other slots keep their own user
    // count; the last release destroys the immutable device buffer.
    DescriptorWriter(app_->getDevice())
        .writeBuffer(sets_[fi], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     rev.buffer.buffer, 0,
                     app_->getClampedWholeSizeRange(rev.buffer.buffer))
        .flush();

    if (slotCompressed_[fi] >= 0 &&
        static_cast<size_t>(slotCompressed_[fi]) < compressedRevisions_.size()) {
        CompressedRevision& old = compressedRevisions_[slotCompressed_[fi]];
        if (old.users > 0) --old.users;
        if (old.users == 0) destroyCompressedRevisionBuffers(old);
    }
    ++rev.users;
    slotCompressed_[fi] = revision;
    return true;
}

void OctreeRaymarchRenderer::releaseSlotCompressed(uint32_t fi) {
    if (fi >= RAYMARCH_FRAMES) return;
    if (slotCompressed_[fi] >= 0 &&
        static_cast<size_t>(slotCompressed_[fi]) < compressedRevisions_.size()) {
        CompressedRevision& old = compressedRevisions_[slotCompressed_[fi]];
        if (old.users > 0) --old.users;
        if (old.users == 0) destroyCompressedRevisionBuffers(old);
    }
    slotCompressed_[fi] = -1;
    if (app_ && sets_[fi] != VK_NULL_HANDLE &&
        compressedDummy_.buffer != VK_NULL_HANDLE) {
        DescriptorWriter(app_->getDevice())
            .writeBuffer(sets_[fi], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                         compressedDummy_.buffer, 0,
                         app_->getClampedWholeSizeRange(
                             compressedDummy_.buffer))
            .flush();
    }
}

namespace {
bool compressedWordsEqual(const std::vector<uint32_t>& a,
                          const std::vector<uint32_t>& b) {
    return a.size() == b.size() &&
           std::memcmp(a.data(), b.data(), a.size() * sizeof(uint32_t)) == 0;
}
} // namespace

int OctreeRaymarchRenderer::publishCompressedRevision(
    const std::vector<uint32_t>& words, uint64_t version) {
    if (!app_ || words.empty()) return -1;
    const VkDeviceSize bytes =
        static_cast<VkDeviceSize>(words.size()) * sizeof(uint32_t);
    if (!ensureCompressedStaging(bytes)) return -1;
    const bool identicalContent =
        compressedMirrorValid_ && compressedMirror_.size() == words.size() &&
        compressedWordsEqual(compressedMirror_, words);
    if (identicalContent) {
        for (size_t i = 0; i < compressedRevisions_.size(); ++i) {
            CompressedRevision& candidate = compressedRevisions_[i];
            if (candidate.version == compressedMirrorVersion_ &&
                candidate.users > 0 &&
                candidate.wordCount == words.size() &&
                candidate.buffer.buffer != VK_NULL_HANDLE) {
                // Re-key identical bytes to the new revision version without a
                // transfer; the immutable buffer serves the same content.
                candidate.version = version;
                compressedMirrorVersion_ = version;
                std::cout << "[OctreeRaymarchRenderer] compressed table revision "
                          << version << ": adopted unchanged " << words.size()
                          << " words (" << (static_cast<double>(bytes) / 1024.0)
                          << " KiB, zero staged bytes)" << std::endl;
                return static_cast<int>(i);
            }
        }
    }
    std::memcpy(compressedStaging_.mappedData, words.data(),
                static_cast<size_t>(bytes));

    // Find the device buffer matching the host mirror as an incremental copy
    // source. A mirror that no live revision owns degrades to a full upload.
    int baseIndex = -1;
    if (compressedMirrorValid_ &&
        compressedMirror_.size() == words.size()) {
        for (size_t i = 0; i < compressedRevisions_.size(); ++i) {
            const CompressedRevision& candidate = compressedRevisions_[i];
            if (candidate.version == compressedMirrorVersion_ &&
                candidate.users > 0 &&
                candidate.wordCount == words.size() &&
                candidate.buffer.buffer != VK_NULL_HANDLE) {
                baseIndex = static_cast<int>(i);
                break;
            }
        }
    }

    std::vector<UploadRange> changed;
    bool partial = false;
    VkDeviceSize changedBytes = 0;
    if (baseIndex >= 0) {
        const auto* source = reinterpret_cast<const unsigned char*>(words.data());
        const auto* mirror =
            reinterpret_cast<const unsigned char*>(compressedMirror_.data());
        bool full = false;
        for (VkDeviceSize offset = 0; offset < bytes;
             offset += kCompressedPageBytes) {
            const VkDeviceSize size =
                std::min(kCompressedPageBytes, bytes - offset);
            if (std::memcmp(source + offset, mirror + offset,
                            static_cast<size_t>(size)) != 0) {
                pushMergedRange(changed, offset, size);
                changedBytes += size;
            }
            if (changed.size() > kMaxPartialRanges ||
                static_cast<double>(changedBytes) >
                    static_cast<double>(bytes) * kPartialByteFraction) {
                full = true;
                break;
            }
        }
        if (full) {
            changed.clear();
            changed.push_back({0, bytes});
            changedBytes = bytes;
        } else {
            partial = true;
        }
    } else {
        changed.push_back({0, bytes});
        changedBytes = bytes;
    }
    std::vector<UploadRange> copyFromBase;
    if (partial) {
        appendComplementRanges(changed, bytes, copyFromBase);
    }
    if (partial && changedBytes == bytes) partial = false;

    Buffer fresh;
    try {
        fresh = app_->createBuffer(
            bytes,
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, /*zeroInit=*/false);
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] compressed table buffer "
                     "allocation failed ("
                  << e.what() << "); keeping the previous compressed revision"
                  << std::endl;
        return -1;
    }
    if (fresh.buffer == VK_NULL_HANDLE) return -1;

    try {
        app_->runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd) {
            VkMemoryBarrier2 hostToTransfer{};
            hostToTransfer.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
            hostToTransfer.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            hostToTransfer.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
            hostToTransfer.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            hostToTransfer.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            VkDependencyInfo hostDep{};
            hostDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            hostDep.memoryBarrierCount = 1;
            hostDep.pMemoryBarriers = &hostToTransfer;
            vkCmdPipelineBarrier2(cmd, &hostDep);

            if (partial && baseIndex >= 0) {
                // Why: the unchanged compressed pages were written by the base
                // revision's transfer upload and later read by fragment shader
                // storage reads. This dependency orders those earlier accesses
                // before the device copy reads the base buffer on transfer.
                VkBufferMemoryBarrier2 baseBarrier{};
                baseBarrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
                baseBarrier.srcStageMask =
                    VK_PIPELINE_STAGE_2_TRANSFER_BIT |
                    VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                    VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                baseBarrier.srcAccessMask =
                    VK_ACCESS_2_TRANSFER_WRITE_BIT |
                    VK_ACCESS_2_SHADER_READ_BIT |
                    VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
                baseBarrier.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                baseBarrier.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
                baseBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                baseBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                baseBarrier.buffer =
                    compressedRevisions_[baseIndex].buffer.buffer;
                baseBarrier.offset = 0;
                baseBarrier.size = VK_WHOLE_SIZE;
                VkDependencyInfo baseDep{};
                baseDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                baseDep.bufferMemoryBarrierCount = 1;
                baseDep.pBufferMemoryBarriers = &baseBarrier;
                vkCmdPipelineBarrier2(cmd, &baseDep);
                for (const UploadRange& range : copyFromBase) {
                    VkBufferCopy copy{};
                    copy.srcOffset = range.offset;
                    copy.dstOffset = range.offset;
                    copy.size = range.size;
                    vkCmdCopyBuffer(
                        cmd, compressedRevisions_[baseIndex].buffer.buffer,
                        fresh.buffer, 1, &copy);
                }
                for (const UploadRange& range : changed) {
                    VkBufferCopy copy{};
                    copy.srcOffset = range.offset;
                    copy.dstOffset = range.offset;
                    copy.size = range.size;
                    vkCmdCopyBuffer(cmd, compressedStaging_.buffer, fresh.buffer,
                                    1, &copy);
                }
            } else {
                VkBufferCopy copy{};
                copy.srcOffset = 0;
                copy.dstOffset = 0;
                copy.size = bytes;
                vkCmdCopyBuffer(cmd, compressedStaging_.buffer, fresh.buffer, 1,
                                &copy);
            }

            // Why: the compressed table is read by fragment storage loads
            // (field/normal/debug evaluation); publish the transfer writes to
            // fragment/compute shader reads before any later draw uses it.
            VkBufferMemoryBarrier2 publish{};
            publish.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            publish.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
            publish.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            publish.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
            publish.dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT |
                                    VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
            publish.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            publish.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            publish.buffer = fresh.buffer;
            publish.offset = 0;
            publish.size = VK_WHOLE_SIZE;
            VkDependencyInfo dep{};
            dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dep.bufferMemoryBarrierCount = 1;
            dep.pBufferMemoryBarriers = &publish;
            vkCmdPipelineBarrier2(cmd, &dep);
        });
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] compressed table transfer failed ("
                  << e.what() << "); keeping the previous compressed revision"
                  << std::endl;
        app_->destroyBuffer(fresh);
        return -1;
    }

    int revision = -1;
    try {
        revision = acquireCompressedRevision();
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] compressed revision slot "
                     "allocation failed ("
                  << e.what() << "); keeping the previous compressed revision"
                  << std::endl;
        app_->destroyBuffer(fresh);
        return -1;
    }
    CompressedRevision& rev = compressedRevisions_[revision];
    rev.buffer = fresh;
    rev.wordCount = static_cast<uint32_t>(words.size());
    rev.version = version;
    rev.users = 0;
    compressedMirror_ = words;
    compressedMirrorVersion_ = version;
    compressedMirrorValid_ = true;
    std::cout << "[OctreeRaymarchRenderer] compressed table revision " << version
              << ": " << words.size() << " words ("
              << (static_cast<double>(bytes) / 1024.0) << " KiB), upload="
              << (partial ? "partial" : "full");
    if (partial) {
        std::cout << " (" << changed.size() << " changed range(s), "
                  << (static_cast<double>(changedBytes) / 1024.0)
                  << " KiB staged, "
                  << (static_cast<double>(bytes - changedBytes) / 1024.0)
                  << " KiB device-copied from revision "
                  << compressedRevisions_[baseIndex].version << ")";
    }
    std::cout << std::endl;
    return revision;
}

void OctreeRaymarchRenderer::uploadCompressed(
    uint32_t frameIndex, const std::vector<uint32_t>& words, uint64_t version) {
    if (!app_) return;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (words.empty()) {
        const bool wasActive =
            compressedActive_.exchange(false, std::memory_order_acq_rel);
        releaseSlotCompressed(fi);
        if (wasActive)
            std::cout << "[OctreeRaymarchRenderer] compressed table cleared; "
                         "using the original octree path" << std::endl;
        return;
    }
    if (compressedDummy_.buffer == VK_NULL_HANDLE || sets_[fi] == VK_NULL_HANDLE)
        return;
    if (version == 0) version = 1;
    int revision = -1;
    for (size_t i = 0; i < compressedRevisions_.size(); ++i) {
        const CompressedRevision& candidate = compressedRevisions_[i];
        if (candidate.version == version &&
            candidate.wordCount == words.size() &&
            candidate.buffer.buffer != VK_NULL_HANDLE) {
            revision = static_cast<int>(i);
            break;
        }
    }
    if (revision < 0) revision = publishCompressedRevision(words, version);
    if (revision < 0) return;
    bindSlotCompressed(fi, revision);
    compressedActive_.store(true, std::memory_order_release);
}

void OctreeRaymarchRenderer::logBudget(uint64_t version, size_t rootCount,
                                       size_t nodeCount) const {
    char rootPct[32] = {};
    char nodePct[32] = {};
    formatPercent(rootPct, sizeof(rootPct), rootCount, SHADER_MAX_ROOTS);
    formatPercent(nodePct, sizeof(nodePct), nodeCount, NODE_CAP);
    std::cout << "[OctreeRaymarchRenderer] budget revision=" << version
              << " roots=" << rootCount << "/" << SHADER_MAX_ROOTS << " ("
              << rootPct << ") nodes=" << nodeCount << "/" << NODE_CAP << " ("
              << nodePct << ")" << std::endl;
    if (rootCount * 100u >= SHADER_MAX_ROOTS * 80u) {
        std::cout << "[OctreeRaymarchRenderer] budget WARNING revision="
                  << version << " roots at " << rootPct
                  << " (>= 80% of RM_MAX_ROOTS=" << SHADER_MAX_ROOTS
                  << "); raise RM_MAX_ROOTS or page the root table" << std::endl;
    }
    if (nodeCount * 100u >= NODE_CAP * 80u) {
        std::cout << "[OctreeRaymarchRenderer] budget WARNING revision="
                  << version << " nodes at " << nodePct
                  << " (>= 80% of NODE_CAP=" << NODE_CAP
                  << "); raise NODE_CAP or reduce scene content" << std::endl;
    }
}

int OctreeRaymarchRenderer::publishRevision(
    const OctreeRaymarchTable& table,
    const ProgressiveGpuRepresentationMetadata* progressiveMetadata) {
    if (!app_ || table.nodes.empty() || table.layerRoots.empty()) return -1;
    if (progressiveMetadata) {
        const ProgressiveRaymarchTableValidationResult validation =
            ProgressiveRaymarchTableValidator::validate(
                table, SHADER_MAX_ROOTS,
                ProgressiveRaymarchShaderContract::kMaxStackDepth);
        if (!validation.valid) {
            std::cerr << "[OctreeRaymarchRenderer] Task G refused progressive "
                         "table revision: "
                      << progressiveRaymarchTableValidationStatusName(
                             validation.status)
                      << " (" << validation.message << ") node="
                      << validation.failingNode << " slot="
                      << validation.failingSlot << " root="
                      << validation.failingRoot << std::endl;
            return -1;
        }
        if (progressiveMetadata->abiVersion !=
                ProgressiveGpuAbi::kAbiVersion ||
            progressiveMetadata->nodeCount != table.nodes.size() ||
            progressiveMetadata->rootCount != table.layerRoots.size() ||
            progressiveMetadata->tableHash !=
                octreeRaymarchTableHash(table)) {
            std::cerr << "[OctreeRaymarchRenderer] Task G refused progressive "
                         "revision metadata/table mismatch"
                      << std::endl;
            return -1;
        }
        std::cout << "[OctreeRaymarchRenderer] Task G validated nodes="
                  << validation.nodeCount
                  << " roots=" << validation.rootCount
                  << " reachable=" << validation.reachableNodes
                  << " surfaceLinks=" << validation.surfaceChildLinks
                  << " nonSurfaceSlots="
                  << validation.nonSurfaceChildSlots
                  << " prunedSlots=" << validation.prunedChildSlots
                  << " maxDepth=" << validation.maxDepth << std::endl;
    }
    const size_t nodeCount = table.nodes.size();
    const size_t rootCount = table.layerRoots.size();
    if (nodeCount > maxNodes_ || rootCount > SHADER_MAX_ROOTS) return -1;
    const VkDeviceSize nodeBytes =
        static_cast<VkDeviceSize>(nodeCount * kNodeBytes);
    const VkDeviceSize rootBytes =
        static_cast<VkDeviceSize>(rootCount * kRootBytes);
    const VkDeviceSize stagingBytes = nodeBytes + rootBytes;
    const auto uploadStart = std::chrono::steady_clock::now();

    // T8 step 1: find the revision the persistent staging mirror was built
    // from. It is only usable as a copy source while a slot still owns it
    // (users > 0, so acquireRevision() cannot have destroyed its buffers) and
    // once its one-time derive has been confirmed by a fence-waited upload for
    // the slot that recorded it (slotUploadSerial_ advanced past
    // derivedSerial). The copied records are re-derived in the new revision,
    // so the guard protects the buffer read, not derived values.
    const bool stagingUsable = ensureUploadStaging(stagingBytes);
    int baseIndex = -1;
    if (stagingUsable && partialUpload_ && uploadStaging_.valid &&
        uploadStaging_.version != 0) {
        for (size_t i = 0; i < revisions_.size(); ++i) {
            const SharedRevision& candidate = revisions_[i];
            if (candidate.version != uploadStaging_.version ||
                candidate.node.buffer == VK_NULL_HANDLE || candidate.users == 0 ||
                candidate.nodeCount != uploadStaging_.nodeCount ||
                candidate.rootCount != uploadStaging_.rootCount)
                continue;
            if (candidate.derived &&
                slotUploadSerial_[candidate.derivedSlot] <=
                    candidate.derivedSerial)
                continue;
            baseIndex = static_cast<int>(i);
            break;
        }
    }

    // T8 step 2: changed-page scan. The mirror holds the base revision's host
    // node bytes; pages that match are device-copied, everything else is
    // gathered on the host from the CPU table. A layout/padding mismatch or a
    // missing base simply marks the whole buffer changed (full upload).
    std::vector<UploadRange> changed;
    bool partial = false;
    const auto scanStart = std::chrono::steady_clock::now();
    if (baseIndex >= 0) {
        const auto* source =
            reinterpret_cast<const unsigned char*>(table.nodes.data());
        const auto* mirrored =
            static_cast<const unsigned char*>(uploadStaging_.buffer.mappedData);
        const VkDeviceSize mirroredBytes = uploadStaging_.nodeBytes;
        VkDeviceSize changedBytes = 0;
        bool scanAborted = false;
        for (VkDeviceSize offset = 0; offset < nodeBytes;
             offset += kStagingPageBytes) {
            const VkDeviceSize size =
                std::min(kStagingPageBytes, nodeBytes - offset);
            const bool same = offset + size <= mirroredBytes &&
                              std::memcmp(source + offset, mirrored + offset,
                                          static_cast<size_t>(size)) == 0;
            if (!same) {
                pushMergedRange(changed, offset, size);
                changedBytes += size;
            }
            // Stop scanning once the changed set is cheaper as one full gather;
            // the remaining pages are then covered by the full range below.
            if (changed.size() > kMaxPartialRanges ||
                static_cast<double>(changedBytes) >
                    static_cast<double>(nodeBytes) * kPartialByteFraction) {
                scanAborted = true;
                break;
            }
        }
        if (scanAborted) {
            changed.clear();
            changed.push_back({0, nodeBytes});
        } else {
            partial = true;
        }
    }
    if (baseIndex < 0) {
        changed.clear();
        changed.push_back({0, nodeBytes});
    }
    const double scanMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - scanStart).count();

    // The root entries are tiny and always uploaded from the host. A revision
    // whose node bytes and root bytes both match the previous one needs no
    // transfer at all: the existing revision is re-keyed to the new version
    // (the shaders read the same bytes, so the rendered result is identical).
    const bool sameRoots =
        baseIndex >= 0 && uploadStaging_.nodeBytes == nodeBytes &&
        uploadStaging_.rootCount == static_cast<uint32_t>(rootCount) &&
        std::memcmp(
            static_cast<const unsigned char*>(uploadStaging_.buffer.mappedData) +
                nodeBytes,
            table.layerRoots.data(), static_cast<size_t>(rootBytes)) == 0;
    // CPU copy of the root rejection geometry for the per-frame primary-only
    // frustum/sky mask. Population is tiny (<= 32 roots) and immutable per
    // revision. Node cubes come from the tables these root indices address.
    std::vector<RootBounds> rootBounds;
    rootBounds.reserve(rootCount);
    for (const OctreeRaymarchRoot& r : table.layerRoots) {
        RootBounds b;
        b.surfaceMin = r.surfaceMin;
        b.surfaceMax = r.surfaceMax;
        if (r.nodeIndex < table.nodes.size())
            b.cubeMinSize = table.nodes[r.nodeIndex].cubeMinSize;
        b.kind = r.kind;
        rootBounds.push_back(b);
    }
    if (baseIndex >= 0 && changed.empty() && sameRoots) {
        SharedRevision& adopted = revisions_[baseIndex];
        adopted.rootBounds = rootBounds;
        const uint64_t baseVersion = adopted.version;
        adopted.version = table.version;
        if (progressiveMetadata) {
            adopted.progressiveMetadata = *progressiveMetadata;
            adopted.hasProgressiveMetadata = true;
        } else {
            adopted.progressiveMetadata = ProgressiveGpuRepresentationMetadata{};
            adopted.hasProgressiveMetadata = false;
        }
        uploadStaging_.version = table.version;
        uploadStaging_.valid = table.version != 0;
        const double uploadMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - uploadStart).count();
        // T8 verification hook: an adopted revision uploads the same bytes as
        // its base, so it reports the same hash (the script treats an adopt as
        // "the edit did not change the table", not as a partial publish).
        char hashText[24] = {};
        if (publishHash_) {
            std::snprintf(
                hashText, sizeof(hashText), " hash=%016llx",
                static_cast<unsigned long long>(octreeRaymarchTableHash(table)));
        }
        std::cout << "[OctreeRaymarchRenderer] revision " << table.version
                  << " shared: " << nodeCount << " nodes, " << rootCount
                  << " roots, " << revisions_.size() << " pool entries, "
                  << "upload=adopt " << uploadMs << " ms (bytes match revision "
                  << baseVersion << ", no transfer)" << hashText << std::endl;
        // The adopted revision already has the new version; report the budget
        // from the same path as a fresh publish.
        logBudget(table.version, rootCount, nodeCount);
        return baseIndex;
    }

    // Complement ranges that stay in the base revision's device buffer. Every
    // page beyond the mirrored bytes was marked changed above, so the
    // complement cannot leave the base buffer; the clip is a defensive gate
    // that promotes a violated invariant to the full host path.
    std::vector<UploadRange> copyFromBase;
    if (partial) {
        const VkDeviceSize baseBytes =
            static_cast<VkDeviceSize>(revisions_[baseIndex].nodeCount) *
            kNodeBytes;
        appendComplementRanges(changed, std::min(nodeBytes, baseBytes),
                               copyFromBase);
        VkDeviceSize covered = 0;
        for (const UploadRange& range : copyFromBase) covered += range.size;
        for (const UploadRange& range : changed) covered += range.size;
        if (covered != nodeBytes) {
            partial = false;
            copyFromBase.clear();
            changed.clear();
            changed.push_back({0, nodeBytes});
        }
    }
    VkDeviceSize nodeGatheredBytes = 0;
    for (const UploadRange& range : changed) nodeGatheredBytes += range.size;
    // T8: a changed set that covers every page leaves nothing to copy from the
    // base. The gather is then a full host upload in all but name, so report
    // and submit it through the full path (one staging->node copy, no base
    // barrier) instead of labelling it partial.
    if (partial && nodeGatheredBytes == nodeBytes) partial = false;
    const VkDeviceSize copyBytes =
        partial ? nodeBytes - nodeGatheredBytes : 0;

    // T8 step 3: write only the changed node ranges (plus every root entry)
    // into the persistent staging arena. The arena is HOST_COHERENT, so the
    // submit below sees these writes.
    bool hostStaged = false;
    if (stagingUsable) {
        auto* staged =
            static_cast<unsigned char*>(uploadStaging_.buffer.mappedData);
        if (partial) {
            const auto* source =
                reinterpret_cast<const unsigned char*>(table.nodes.data());
            for (const UploadRange& range : changed) {
                std::memcpy(staged + range.offset, source + range.offset,
                            static_cast<size_t>(range.size));
            }
        } else {
            std::memcpy(staged, table.nodes.data(),
                        static_cast<size_t>(nodeBytes));
        }
        std::memcpy(staged + nodeBytes, table.layerRoots.data(),
                    static_cast<size_t>(rootBytes));
        hostStaged = true;
    }

    // T8 step 4: create the immutable revision buffers. Node buffers carry
    // TRANSFER_SRC so the *next* revision can device-copy unchanged ranges;
    // zeroInit=false skips a full vkCmdFillBuffer because every byte is
    // covered by the copies below. The legacy fallback (no host arena) goes
    // through the engine's createDeviceLocalBuffer() exactly as before; it
    // cannot support partial uploads and has no host mirror.
    SharedRevision fresh;
    fresh.rootBounds = std::move(rootBounds);
    try {
        if (hostStaged) {
            fresh.node = app_->createBuffer(
                nodeBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT |
                    VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, /*zeroInit=*/false);
            fresh.root = app_->createBuffer(
                rootBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, /*zeroInit=*/false);
        } else {
            fresh.node = app_->createDeviceLocalBuffer(
                table.nodes.data(), nodeBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
            fresh.root = app_->createDeviceLocalBuffer(
                table.layerRoots.data(), rootBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        }
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] failed to create revision buffers ("
                  << e.what() << "); keeping the previous revision" << std::endl;
        // The staging mirror was already overwritten with this revision's
        // bytes; it no longer describes the base the next diff would compare
        // against. Drop it so the next publish takes the full host path.
        if (hostStaged) uploadStaging_.valid = false;
        if (app_) {
            if (fresh.node.buffer != VK_NULL_HANDLE) app_->destroyBuffer(fresh.node);
            if (fresh.root.buffer != VK_NULL_HANDLE) app_->destroyBuffer(fresh.root);
        }
        return -1;
    }

    double submitMs = 0.0;
    if (hostStaged) {
        // T8 step 5: one transfer submission carries the device copies of the
        // unchanged ranges, the staging copies of the changed ranges/roots and
        // the HOST -> TRANSFER availability barrier. The trailing
        // TRANSFER_WRITE -> SHADER_READ barrier publishes both new buffers to
        // the fragment march and the derive compute pass.
        const auto submitStart = std::chrono::steady_clock::now();
        try {
            app_->runSingleTimeCommandsOnTransfer([&](VkCommandBuffer cmd) {
                VkMemoryBarrier2 hostToTransfer{};
                hostToTransfer.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
                hostToTransfer.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
                hostToTransfer.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
                hostToTransfer.dstStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                hostToTransfer.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
                VkDependencyInfo hostDep{};
                hostDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                hostDep.memoryBarrierCount = 1;
                hostDep.pMemoryBarriers = &hostToTransfer;
                vkCmdPipelineBarrier2(cmd, &hostDep);

                if (partial) {
                    const VkBuffer baseBuffer =
                        revisions_[baseIndex].node.buffer;
                    if (!copyFromBase.empty()) {
                        // Why: the unchanged byte ranges were last written by
                        // the base revision's transfer upload and, for the
                        // derived record fields, by OctreeDerive.comp. This
                        // barrier makes that revision's writes available to
                        // the transfer-stage read below. The copied derived
                        // bytes are re-derived in the new revision; the guard
                        // in publishRevision() already ensures the dispatch
                        // has completed on every frame slot that recorded it.
                        VkBufferMemoryBarrier2 baseBarrier{};
                        baseBarrier.sType =
                            VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
                        baseBarrier.srcStageMask =
                            VK_PIPELINE_STAGE_2_TRANSFER_BIT |
                            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                            VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                        baseBarrier.srcAccessMask =
                            VK_ACCESS_2_TRANSFER_WRITE_BIT |
                            VK_ACCESS_2_SHADER_WRITE_BIT |
                            VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
                        baseBarrier.dstStageMask =
                            VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                        baseBarrier.dstAccessMask =
                            VK_ACCESS_2_TRANSFER_READ_BIT;
                        baseBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                        baseBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                        baseBarrier.buffer = baseBuffer;
                        baseBarrier.offset = 0;
                        baseBarrier.size = VK_WHOLE_SIZE;
                        VkDependencyInfo baseDep{};
                        baseDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                        baseDep.bufferMemoryBarrierCount = 1;
                        baseDep.pBufferMemoryBarriers = &baseBarrier;
                        vkCmdPipelineBarrier2(cmd, &baseDep);
                    }
                    for (const UploadRange& range : copyFromBase) {
                        VkBufferCopy copy{};
                        copy.srcOffset = range.offset;
                        copy.dstOffset = range.offset;
                        copy.size = range.size;
                        vkCmdCopyBuffer(cmd, baseBuffer, fresh.node.buffer, 1,
                                        &copy);
                    }
                    for (const UploadRange& range : changed) {
                        VkBufferCopy copy{};
                        copy.srcOffset = range.offset;
                        copy.dstOffset = range.offset;
                        copy.size = range.size;
                        vkCmdCopyBuffer(cmd, uploadStaging_.buffer.buffer,
                                        fresh.node.buffer, 1, &copy);
                    }
                } else {
                    VkBufferCopy copy{};
                    copy.srcOffset = 0;
                    copy.dstOffset = 0;
                    copy.size = nodeBytes;
                    vkCmdCopyBuffer(cmd, uploadStaging_.buffer.buffer,
                                    fresh.node.buffer, 1, &copy);
                }
                VkBufferCopy rootCopy{};
                rootCopy.srcOffset = nodeBytes;
                rootCopy.dstOffset = 0;
                rootCopy.size = rootBytes;
                vkCmdCopyBuffer(cmd, uploadStaging_.buffer.buffer,
                                fresh.root.buffer, 1, &rootCopy);

                // Why: the node buffer is read by OctreeDerive.comp (compute)
                // and by the fragment march; the root buffer only by the
                // march. Both writes happened on the transfer stage, so the
                // barrier moves them to SHADER_READ for those two stages.
                VkBufferMemoryBarrier2 barriers[2]{};
                for (uint32_t i = 0; i < 2; ++i) {
                    barriers[i].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
                    barriers[i].srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
                    barriers[i].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
                    barriers[i].dstStageMask =
                        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT |
                        VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
                    barriers[i].dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT |
                                                VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
                    barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
                    barriers[i].offset = 0;
                    barriers[i].size = VK_WHOLE_SIZE;
                }
                barriers[0].buffer = fresh.node.buffer;
                barriers[1].buffer = fresh.root.buffer;
                VkDependencyInfo writeDep{};
                writeDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
                writeDep.bufferMemoryBarrierCount = 2;
                writeDep.pBufferMemoryBarriers = barriers;
                vkCmdPipelineBarrier2(cmd, &writeDep);
            });
        } catch (const std::exception& e) {
            std::cerr << "[OctreeRaymarchRenderer] revision transfer failed ("
                      << e.what() << "); keeping the previous revision" << std::endl;
            // The staging mirror no longer matches the base revision after the
            // partial write above; force the next publish through the full path.
            uploadStaging_.valid = false;
            if (app_) {
                if (fresh.node.buffer != VK_NULL_HANDLE)
                    app_->destroyBuffer(fresh.node);
                if (fresh.root.buffer != VK_NULL_HANDLE)
                    app_->destroyBuffer(fresh.root);
            }
            return -1;
        }
        submitMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - submitStart).count();
    }

    int revision = -1;
    try {
        revision = acquireRevision();
    } catch (const std::exception& e) {
        // No revision slot left to publish into: keep the previous revision and
        // drop the mirror (it already holds this revision's bytes).
        std::cerr << "[OctreeRaymarchRenderer] failed to allocate a revision "
                     "slot ("
                  << e.what() << "); keeping the previous revision" << std::endl;
        if (hostStaged) uploadStaging_.valid = false;
        if (app_) {
            if (fresh.node.buffer != VK_NULL_HANDLE) app_->destroyBuffer(fresh.node);
            if (fresh.root.buffer != VK_NULL_HANDLE) app_->destroyBuffer(fresh.root);
        }
        return -1;
    }
    SharedRevision& rev = revisions_[static_cast<size_t>(revision)];
    rev.node = fresh.node;
    rev.root = fresh.root;
    rev.version = table.version;
    rev.nodeCount = static_cast<uint32_t>(nodeCount);
    rev.rootCount = static_cast<uint32_t>(rootCount);
    rev.users = 0;
    rev.derived = false;
    rev.derivedSlot = 0;
    rev.derivedSerial = 0;
    rev.rootBounds = std::move(fresh.rootBounds);
    if (progressiveMetadata) {
        rev.progressiveMetadata = *progressiveMetadata;
        rev.hasProgressiveMetadata = true;
    } else {
        rev.progressiveMetadata = ProgressiveGpuRepresentationMetadata{};
        rev.hasProgressiveMetadata = false;
    }

    if (hostStaged) {
        uploadStaging_.nodeBytes = nodeBytes;
        uploadStaging_.nodeCount = static_cast<uint32_t>(nodeCount);
        uploadStaging_.rootCount = static_cast<uint32_t>(rootCount);
        uploadStaging_.version = table.version;
        uploadStaging_.valid = table.version != 0;
    } else {
        // The legacy path has no host mirror; the next publish is a full one.
        uploadStaging_.valid = false;
    }

    const auto now = std::chrono::steady_clock::now();
    const double uploadMs =
        std::chrono::duration<double, std::milli>(now - uploadStart).count();
    const double gatherMB =
        static_cast<double>(nodeGatheredBytes) / (1024.0 * 1024.0);
    const double copyMB = static_cast<double>(copyBytes) / (1024.0 * 1024.0);
    const double rootKB = static_cast<double>(rootBytes) / 1024.0;
    // T8 verification hook (off by default): hash of the exact bytes this
    // revision uploads, computed AFTER uploadMs so the diagnostic never hides
    // in the publish time.
    char hashText[24] = {};
    if (publishHash_) {
        std::snprintf(hashText, sizeof(hashText), " hash=%016llx",
                      static_cast<unsigned long long>(octreeRaymarchTableHash(table)));
    }
    std::cout << "[OctreeRaymarchRenderer] revision " << rev.version
              << " shared: " << rev.nodeCount << " nodes, " << rev.rootCount
              << " roots, " << revisions_.size() << " pool entries, ";
    if (!hostStaged) {
        std::cout << "upload=full-legacy " << uploadMs
                  << " ms (engine staging path; no host mirror)";
    } else if (partial) {
        std::cout << "upload=partial " << uploadMs << " ms (scan " << scanMs
                  << " ms, submit " << submitMs << " ms, node gather "
                  << gatherMB << " MB in " << changed.size()
                  << " range(s), root " << rootKB << " KB, copy " << copyMB
                  << " MB from revision " << revisions_[baseIndex].version << ")";
    } else {
        std::cout << "upload=full " << uploadMs << " ms (scan " << scanMs
                  << " ms, submit " << submitMs << " ms, node gather " << gatherMB
                  << " MB, root " << rootKB << " KB, copy " << copyMB << " MB)";
    }
    std::cout << hashText << std::endl;

    // T7 budget observability: one line per published revision, warnings for a
    // metric at >= 80%. Root headroom is the hard cliff: Lisbon was 16/16 at
    // the old RM_MAX_ROOTS=16 and is 16/32 (50%) after the T7 raise.
    logBudget(table.version, rootCount, nodeCount);
    return revision;
}

bool OctreeRaymarchRenderer::createDynamicSdfBuffers(VulkanApp* app) {
    if (!app) return false;
    const VkDeviceSize bodyBytes =
        static_cast<VkDeviceSize>(kDynamicSdfMaxBodies) * sizeof(DynamicSdfBodyGpu);
    const VkDeviceSize planeBytes =
        static_cast<VkDeviceSize>(kDynamicSdfMaxPlanes) * sizeof(glm::vec4);
    const VkDeviceSize paramBytes = sizeof(DynamicSdfParamsGpu);
    const VkDeviceSize characterWordBytes =
        static_cast<VkDeviceSize>(kCharacterSdfMaxWords) * sizeof(glm::vec4);
    const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                       VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    bool ok = true;
    for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
        try {
            DynamicSdfSlot& slot = dynamicSdfSlots_[fi];
            slot.bodies = app->createBuffer(bodyBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, true);
            slot.planes = app->createBuffer(planeBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, true);
            slot.params = app->createBuffer(paramBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, true);
            slot.characterWords = app->createBuffer(characterWordBytes,
                VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, true);
            if (slot.bodies.buffer == VK_NULL_HANDLE ||
                slot.planes.buffer == VK_NULL_HANDLE ||
                slot.params.buffer == VK_NULL_HANDLE ||
                slot.characterWords.buffer == VK_NULL_HANDLE ||
                slot.bodies.mappedData == nullptr ||
                slot.planes.mappedData == nullptr ||
                slot.params.mappedData == nullptr ||
                slot.characterWords.mappedData == nullptr) {
                ok = false;
                break;
            }
        } catch (const std::exception& e) {
            std::cerr << "[OctreeRaymarchRenderer] dynamic SDF buffer allocation "
                         "failed: " << e.what() << std::endl;
            ok = false;
            break;
        }
    }
    if (!ok) destroyDynamicSdfBuffers(app);
    return ok;
}

void OctreeRaymarchRenderer::destroyDynamicSdfBuffers(VulkanApp* app) {
    if (!app) return;
    for (DynamicSdfSlot& slot : dynamicSdfSlots_) {
        if (slot.bodies.buffer != VK_NULL_HANDLE) app->destroyBuffer(slot.bodies);
        if (slot.planes.buffer != VK_NULL_HANDLE) app->destroyBuffer(slot.planes);
        if (slot.params.buffer != VK_NULL_HANDLE) app->destroyBuffer(slot.params);
        if (slot.characterWords.buffer != VK_NULL_HANDLE)
            app->destroyBuffer(slot.characterWords);
        slot = DynamicSdfSlot{};
    }
}

uint32_t OctreeRaymarchRenderer::dynamicSdfBodyCount(uint32_t frameIndex) const {
    return dynamicSdfSlots_[frameIndex % RAYMARCH_FRAMES].bodyCount;
}

uint32_t OctreeRaymarchRenderer::dynamicSdfPlaneCount(uint32_t frameIndex) const {
    return dynamicSdfSlots_[frameIndex % RAYMARCH_FRAMES].planeCount;
}

uint32_t OctreeRaymarchRenderer::dynamicSdfCharacterWordCount(
    uint32_t frameIndex) const {
    return dynamicSdfSlots_[frameIndex % RAYMARCH_FRAMES].characterWordCount;
}

void OctreeRaymarchRenderer::uploadDynamicSdf(uint32_t frameIndex) {
    if (!app_) return;
    DynamicSdfSlot& slot = dynamicSdfSlots_[frameIndex % RAYMARCH_FRAMES];
    if (slot.params.mappedData == nullptr ||
        slot.bodies.mappedData == nullptr ||
        slot.planes.mappedData == nullptr ||
        slot.characterWords.mappedData == nullptr) {
        return;
    }
    slot.bodyCount = 0u;
    slot.planeCount = 0u;
    slot.characterWordCount = 0u;
    DynamicSdfParamsGpu params{};
    if (dynamicSdfBodiesOverride_) {
        auto* bodies = static_cast<DynamicSdfBodyGpu*>(slot.bodies.mappedData);
        const std::vector<DynamicSdfBodyGpu>& src = *dynamicSdfBodiesOverride_;
        const uint32_t count = static_cast<uint32_t>(
            std::min<size_t>(src.size(), kDynamicSdfMaxBodies));
        if (count > 0u) std::memcpy(bodies, src.data(), count * sizeof(DynamicSdfBodyGpu));
        slot.bodyCount = count;
        uint32_t wordCount = 0u;
        if (dynamicSdfCharacterWordsOverride_ &&
            !dynamicSdfCharacterWordsOverride_->empty()) {
            auto* words = static_cast<glm::vec4*>(slot.characterWords.mappedData);
            const std::vector<glm::vec4>& wordSrc =
                *dynamicSdfCharacterWordsOverride_;
            wordCount = static_cast<uint32_t>(
                std::min<size_t>(wordSrc.size(), kCharacterSdfMaxWords));
            if (wordCount > 0u)
                std::memcpy(words, wordSrc.data(),
                            static_cast<size_t>(wordCount) * sizeof(glm::vec4));
        }
        slot.characterWordCount = wordCount;
        params.counts = glm::uvec4(count, 0u, wordCount, 0u);
        std::memcpy(slot.params.mappedData, &params, sizeof(params));
        return;
    }
    const SdfMasonryWallSimulation* masonry = dynamicSdfMasonrySimulation_;
    if (masonry && masonry->settings().enabled && !masonry->bricks().empty()) {
        auto* bodies = static_cast<DynamicSdfBodyGpu*>(slot.bodies.mappedData);
        auto* planes = static_cast<glm::vec4*>(slot.planes.mappedData);
        const SdfRigidBodyWorld& world = masonry->world();
        uint32_t bodyCount = 0u;
        uint32_t planeCount = 0u;
        // Shared recessed mortar backing/carve record (one SDF for the wall).
        {
            DynamicSdfBodyGpu rec{};
            const glm::vec3 wallPos = masonry->wallPosition();
            const glm::vec3 half = masonry->mortarHalfExtents();
            rec.posType = glm::vec4(wallPos, 0.0f);
            rec.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const glm::vec3 boundHalf = masonry->wallHalfExtents() +
                                        glm::vec3(0.015f);
            rec.boundsMin = glm::vec4(wallPos - boundHalf, 0.0f);
            rec.boundsMax = glm::vec4(wallPos + boundHalf, 0.0f);
            rec.shape = glm::vec4(0.003f, half.x, half.y, half.z);
            const uint32_t planeStart = planeCount;
            for (const SdfMasonryWallSimulation::Brick& brick :
                 masonry->bricks()) {
                if (!brick.dynamic || planeCount >= kDynamicSdfMaxPlanes)
                    continue;
                const float radius =
                    glm::length(brick.halfExtents) + 0.006f;
                planes[planeCount++] =
                    glm::vec4(brick.localCenter, radius);
            }
            const uint32_t carveCount = planeCount - planeStart;
            rec.meta = glm::uvec4(masonry->settings().wall.seed,
                                  planeStart, carveCount,
                                  DynamicSdfBodyGpu::kMortarLattice);
            bodies[bodyCount++] = rec;
        }
        constexpr float kBevel = 0.006f;
        for (const SdfMasonryWallSimulation::Brick& brick :
             masonry->bricks()) {
            if (bodyCount >= kDynamicSdfMaxBodies) break;
            const SdfRigidBody* body = world.findBody(brick.bodyId);
            if (!body) continue;
            DynamicSdfBodyGpu rec{};
            rec.posType = glm::vec4(body->position, 0.0f);
            const glm::quat q = glm::normalize(body->orientation);
            rec.rot = glm::vec4(q.x, q.y, q.z, q.w);
            rec.boundsMin = glm::vec4(body->worldBoundsMin, 0.0f);
            rec.boundsMax = glm::vec4(body->worldBoundsMax, 0.0f);
            rec.shape = glm::vec4(kBevel, brick.halfExtents.x,
                                  brick.halfExtents.y, brick.halfExtents.z);
            rec.meta = glm::uvec4(
                brick.seed,
                (static_cast<uint32_t>(brick.row) << 16u) |
                    static_cast<uint32_t>(brick.col & 0xFFFF),
                brick.dynamic ? 1u : 0u,
                DynamicSdfBodyGpu::kBrickBlock);
            bodies[bodyCount++] = rec;
        }
        if (const SdfRigidBody* sphere = world.findBody(masonry->sphereBodyId());
            sphere && bodyCount < kDynamicSdfMaxBodies) {
            DynamicSdfBodyGpu rec{};
            rec.posType = glm::vec4(sphere->position, 0.0f);
            const glm::quat q = glm::normalize(sphere->orientation);
            rec.rot = glm::vec4(q.x, q.y, q.z, q.w);
            rec.boundsMin = glm::vec4(sphere->worldBoundsMin, 0.0f);
            rec.boundsMax = glm::vec4(sphere->worldBoundsMax, 0.0f);
            rec.shape = glm::vec4(masonry->settings().sphere.radius,
                                  0.0f, 0.0f, 0.0f);
            rec.meta = glm::uvec4(0u, 0u, 0u, DynamicSdfBodyGpu::kSphere);
            bodies[bodyCount++] = rec;
        }
        for (const SdfDebrisParticle& p : masonry->debrisParticles()) {
            if (!p.active || bodyCount >= kDynamicSdfMaxBodies) continue;
            if (!masonry->settings().visual.debrisEnabled && p.kind == 1u)
                continue;
            if (!masonry->settings().visual.dustEnabled && p.kind == 0u)
                continue;
            DynamicSdfBodyGpu rec{};
            rec.posType = glm::vec4(p.position, 0.0f);
            rec.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const glm::vec3 r(p.radius * 1.05f);
            rec.boundsMin = glm::vec4(p.position - r, 0.0f);
            rec.boundsMax = glm::vec4(p.position + r, 0.0f);
            rec.shape = glm::vec4(p.radius, 0.0f, 0.0f, 0.0f);
            uint32_t seedBits = 0u;
            std::memcpy(&seedBits, &p.seed, sizeof(seedBits));
            rec.meta = glm::uvec4(
                seedBits, 0u, 0u,
                p.kind == 0u ? DynamicSdfBodyGpu::kDust
                             : DynamicSdfBodyGpu::kChip);
            bodies[bodyCount++] = rec;
        }
        slot.bodyCount = bodyCount;
        slot.planeCount = planeCount;
        params.counts = glm::uvec4(bodyCount, planeCount, 0u, 0u);
        std::memcpy(slot.params.mappedData, &params, sizeof(params));
        return;
    }
    const SdfWallDestructionSimulation* sim = dynamicSdfSimulation_;
    if (sim && sim->settings().enabled && !sim->world().bodies().empty()) {
        auto* bodies = static_cast<DynamicSdfBodyGpu*>(slot.bodies.mappedData);
        auto* planes = static_cast<glm::vec4*>(slot.planes.mappedData);
        const SdfRigidBodyWorld& world = sim->world();
        const SdfGeometryLibrary& lib = world.geometryLibrary();
        uint32_t bodyCount = 0u;
        uint32_t planeCount = 0u;
        for (const SdfRigidBody& body : world.bodies()) {
            if (bodyCount >= kDynamicSdfMaxBodies) break;
            if (body.id == sim->groundBodyId()) continue; // octree floor renders static ground
            const SdfLocalGeometry& g = lib.get(body.geometryId);
            DynamicSdfBodyGpu rec{};
            rec.posType = glm::vec4(body.position, 0.0f);
            const glm::quat q = glm::normalize(body.orientation);
            rec.rot = glm::vec4(q.x, q.y, q.z, q.w);
            rec.boundsMin = glm::vec4(body.worldBoundsMin, 0.0f);
            rec.boundsMax = glm::vec4(body.worldBoundsMax, 0.0f);
            uint32_t type = DynamicSdfBodyGpu::kSphere;
            if (g.type == SdfLocalShapeType::Sphere) {
                type = DynamicSdfBodyGpu::kSphere;
                rec.shape.x = g.radius;
            } else if (g.type == SdfLocalShapeType::Box) {
                type = DynamicSdfBodyGpu::kBox;
                rec.shape = glm::vec4(0.0f, g.halfExtents.x, g.halfExtents.y,
                                      g.halfExtents.z);
            } else {
                type = g.type == SdfLocalShapeType::BrickWall
                    ? DynamicSdfBodyGpu::kBrickWall
                    : DynamicSdfBodyGpu::kBrickWallFragment;
                const SdfWallDestructionSettings::Wall& wall = g.wall;
                rec.wall0 = glm::vec4(wall.width, wall.height, wall.thickness,
                                      wall.brickWidth);
                rec.wall1 = glm::vec4(wall.brickHeight, wall.mortar,
                                      wall.mortarRecess, wall.irregularity);
                rec.home = glm::vec4(g.homeCenter,
                                     g.carveEnabled ? g.carveRadius : 0.0f);
                rec.carveCenter = glm::vec4(g.carveCenterWall,
                                            g.carveEnabled ? 1.0f : 0.0f);
                rec.cutMin = glm::vec4(g.cutMin, g.cutEnabled ? 1.0f : 0.0f);
                rec.cutMax = glm::vec4(g.cutMax, 0.0f);
                uint32_t planeStart = 0u;
                uint32_t planeCountForBody = 0u;
                if (g.type == SdfLocalShapeType::BrickWallFragment &&
                    !g.planes.empty() && planeCount < kDynamicSdfMaxPlanes) {
                    planeStart = planeCount;
                    const uint32_t room = kDynamicSdfMaxPlanes - planeCount;
                    planeCountForBody = static_cast<uint32_t>(
                        std::min<size_t>(g.planes.size(), room));
                    for (uint32_t p = 0; p < planeCountForBody; ++p)
                        planes[planeCount++] = g.planes[p];
                }
                rec.meta = glm::uvec4(wall.seed, planeStart, planeCountForBody,
                                      type);
            }
            if (g.type == SdfLocalShapeType::Sphere ||
                g.type == SdfLocalShapeType::Box) {
                rec.meta = glm::uvec4(0u, 0u, 0u, type);
            }
            bodies[bodyCount++] = rec;
        }
        // Debris particles rendered as small analytic SDF spheres (chips are
        // type 4 stone, dust puffs type 5). They are visual-only dynamic SDF
        // records, never part of the physics contact world.
        for (const SdfDebrisParticle& p : sim->debrisParticles()) {
            if (!p.active || bodyCount >= kDynamicSdfMaxBodies) continue;
            if (!sim->settings().visual.debrisEnabled && p.kind == 1u) continue;
            if (!sim->settings().visual.dustEnabled && p.kind == 0u) continue;
            DynamicSdfBodyGpu rec{};
            rec.posType = glm::vec4(p.position, 0.0f);
            rec.rot = glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
            const glm::vec3 r(p.radius * 1.05f);
            rec.boundsMin = glm::vec4(p.position - r, 0.0f);
            rec.boundsMax = glm::vec4(p.position + r, 0.0f);
            rec.shape = glm::vec4(p.radius, 0.0f, 0.0f, 0.0f);
            uint32_t seedBits = 0u;
            std::memcpy(&seedBits, &p.seed, sizeof(seedBits));
            rec.meta = glm::uvec4(seedBits, 0u, 0u,
                p.kind == 0u ? DynamicSdfBodyGpu::kDust
                             : DynamicSdfBodyGpu::kChip);
            bodies[bodyCount++] = rec;
        }
        slot.bodyCount = bodyCount;
        slot.planeCount = planeCount;
        params.counts = glm::uvec4(bodyCount, planeCount, 0u, 0u);
    }
    std::memcpy(slot.params.mappedData, &params, sizeof(params));
}

void OctreeRaymarchRenderer::upload(uint32_t frameIndex, const OctreeRaymarchTable& table) {
    if (!app_) return;
    waterRootsPresent_ = false;
    for (const OctreeRaymarchRoot& root : table.layerRoots) {
        if (root.kind == 1u) {
            waterRootsPresent_ = true;
            break;
        }
    }
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    ++uploadSerial_;
    slotUploadSerial_[fi] = uploadSerial_;

    if (table.nodes.empty() || table.layerRoots.empty()) {
        refusedVersion_ = 0;
        failedVersion_ = 0;
        if (progressiveGpuStreamingEnabled_)
            resetProgressiveGpuStreamingInternal();
        releaseSlotRevision(fi);
        // A cleared table ends the revision lineage: free the persistent host
        // mirror (the largest single host allocation this renderer owns).
        destroyUploadStaging();
        return;
    }

    // T7 hard budget gate. The shader's RM_MAX_ROOTS is a compile-time array
    // bound: publishing more roots would silently drop the tail. The builder's
    // node cap is equally hard. This is a refusal, not an aborting assert: the
    // app is live and must keep the last valid revision, so the failure is the
    // logged REFUSED line. Refuse the revision (log once), keep whatever the
    // slot already displays, and let the caller fix the budget.
    const size_t tableNodes = table.nodes.size();
    const size_t tableRoots = table.layerRoots.size();
    if (tableRoots > SHADER_MAX_ROOTS || tableNodes > NODE_CAP ||
        tableNodes > maxNodes_) {
        if (refusedVersion_ != table.version) {
            refusedVersion_ = table.version;
            std::cerr << "[OctreeRaymarchRenderer] REFUSED revision "
                      << table.version << ": ";
            if (tableRoots > SHADER_MAX_ROOTS) {
                std::cerr << "roots=" << tableRoots << " > RM_MAX_ROOTS="
                          << SHADER_MAX_ROOTS
                          << " (hard shader limit; raise RM_MAX_ROOTS and "
                             "rebuild the shaders, or page the root table) ";
            }
            if (tableNodes > NODE_CAP) {
                std::cerr << "nodes=" << tableNodes << " > NODE_CAP=" << NODE_CAP
                          << " (raise NODE_CAP or reduce scene content) ";
            } else if (tableNodes > maxNodes_) {
                std::cerr << "nodes=" << tableNodes << " > device maxNodes="
                          << maxNodes_
                          << " (storage-buffer descriptor range) ";
            }
            std::cerr << "table not published; keeping the slot's previous "
                         "revision"
                      << std::endl;
        }
        return;
    }
    refusedVersion_ = 0;

    // Once a Task F progressive GPU representation owns the renderer, ordinary
    // full-table uploads must not overwrite it. Opt-in producers publish via
    // uploadProgressive(); default-off callers never enter this branch.
    if (progressiveGpuStreamingEnabled_ && hasPublishedProgressiveGpuRepresentation())
        return;

    // A failed publish is logged once by publishRevision(); do not retry the
    // same revision every frame (each retry would allocate the whole revision
    // again). A new revision or a table clear re-arms publishing.
    if (failedVersion_ == table.version) return;
    failedVersion_ = 0;

    const int current = slotRevision_[fi];
    if (current >= 0 && revisions_[current].version == table.version) return;

    // Reuse an immutable revision another slot already displays; otherwise
    // publish a new one. The publish may read the revision that owns the
    // staging mirror as its T8 copy base, so that revision is released by
    // bindSlotRevision() only after the new one exists (transient peak: base +
    // new node buffers).
    int revision = -1;
    for (size_t i = 0; i < revisions_.size(); ++i) {
        if (revisions_[i].version == table.version &&
            revisions_[i].node.buffer != VK_NULL_HANDLE) {
            revision = static_cast<int>(i);
            break;
        }
    }

    if (revision < 0) {
        // Publish before touching this slot's binding: when the buffers or the
        // transfer cannot be created, the slot keeps its previous revision
        // instead of falling back to an empty march. The old revision stays
        // alive during the publish so it can serve as the T8 copy base; it is
        // released by bindSlotRevision() once the new one exists.
        revision = publishRevision(table);
        if (revision < 0) {
            failedVersion_ = table.version;
            return;
        }
    }

    if (!bindSlotRevision(fi, revision) &&
        revision >= 0 && static_cast<size_t>(revision) < revisions_.size() &&
        revisions_[revision].users == 0) {
        destroyRevisionBuffers(revisions_[revision]);
    }
}

bool OctreeRaymarchRenderer::ensureProgressiveGpuCoordinator() {
    if (!progressiveGpuStreamingEnabled_) return false;
    if (progressiveGpuCoordinator_) return true;
    ProgressiveGpuStreamingConfig config;
    progressiveGpuCoordinator_ =
        std::make_unique<ProgressiveGpuStreamingCoordinator>(config);
    return true;
}

bool OctreeRaymarchRenderer::hasPublishedProgressiveGpuRepresentation() const {
    if (!progressiveGpuStreamingEnabled_ || !progressiveGpuCoordinator_ ||
        !progressiveGpuCoordinator_->hasPublished())
        return false;
    return progressiveRevisionIndex_ >= 0 &&
           static_cast<size_t>(progressiveRevisionIndex_) < revisions_.size() &&
           revisions_[static_cast<size_t>(progressiveRevisionIndex_)]
               .hasProgressiveMetadata &&
           revisions_[static_cast<size_t>(progressiveRevisionIndex_)]
                   .node.buffer != VK_NULL_HANDLE;
}

void OctreeRaymarchRenderer::resetProgressiveGpuStreamingInternal() {
    if (progressiveGpuCoordinator_) progressiveGpuCoordinator_->reset();
    progressiveGpuSlotTokens_.fill(0u);
    progressiveGpuSlotBoundSequence_.fill(0u);
    progressiveRevisionIndex_ = -1;
    if (nextProgressiveGpuBindingToken_ != 0u)
        progressiveGpuBindingToken_ = nextProgressiveGpuBindingToken_++;
}

void OctreeRaymarchRenderer::resetProgressiveGpuStreaming() {
    resetProgressiveGpuStreamingInternal();
}

void OctreeRaymarchRenderer::invalidateProgressiveGpuSource(
    uint64_t contentEpoch) {
    if (!progressiveGpuStreamingEnabled_ || !progressiveGpuCoordinator_) return;
    ProgressiveGpuStreamingResult result;
    (void)progressiveGpuCoordinator_->invalidateSource(
        progressiveGpuBindingToken_, contentEpoch, &result);
    std::cout << "[OctreeRaymarchRenderer] Task F source invalidation epoch="
              << contentEpoch << " cancelledPending="
              << result.cancelledPending << " retired="
              << progressiveGpuCoordinator_->retiredRepresentationCount()
              << std::endl;
}

bool OctreeRaymarchRenderer::uploadProgressive(
    uint32_t frameIndex, const ProgressiveNodeSet& nodeSet,
    const ProgressiveSourceIdentity& authoritativeSource, bool freshBase) {
    if (!app_ || !progressiveGpuStreamingEnabled_ ||
        !ensureProgressiveGpuCoordinator() || sets_[frameIndex % RAYMARCH_FRAMES] ==
                                                  VK_NULL_HANDLE)
        return false;
    ProgressiveGpuStreamingCoordinator& coordinator =
        *progressiveGpuCoordinator_;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;

    const bool pendingMatches =
        coordinator.hasPending() && coordinator.pendingMetadata() &&
        coordinator.pendingMetadata()->version == nodeSet.version() &&
        coordinator.pendingMetadata()->sourceIdentity ==
            nodeSet.sourceIdentity();
    if (!pendingMatches) {
        ProgressiveGpuStreamingResult submitResult;
        const ProgressiveGpuStreamingStatus submitStatus =
            coordinator.submitNodeSet(nodeSet, authoritativeSource,
                                      progressiveGpuBindingToken_, freshBase,
                                      &submitResult);
        if (submitStatus == ProgressiveGpuStreamingStatus::NoOp) {
            if (progressiveRevisionIndex_ >= 0 &&
                static_cast<size_t>(progressiveRevisionIndex_) <
                    revisions_.size()) {
                SharedRevision& rev =
                    revisions_[static_cast<size_t>(progressiveRevisionIndex_)];
                rev.progressiveMetadata = coordinator.publishedMetadata();
                rev.hasProgressiveMetadata = true;
            }
            std::cout << "[OctreeRaymarchRenderer] Task F progressive GPU "
                         "no-op version="
                      << coordinator.publishedMetadata().version.primary << ":"
                      << coordinator.publishedMetadata().version.secondary
                      << " publicationSeq="
                      << coordinator.publishedMetadata().publicationSequence
                      << std::endl;
            return hasPublishedProgressiveGpuRepresentation();
        }
        if (submitStatus != ProgressiveGpuStreamingStatus::Ok) {
            std::cerr << "[OctreeRaymarchRenderer] Task F rejected progressive "
                         "upload status="
                      << progressiveGpuStreamingStatusName(submitStatus)
                      << " diagnostic=" << coordinator.lastDiagnostic()
                      << std::endl;
            return false;
        }
    }

    const ProgressiveGpuUploadPlan* plan = coordinator.pendingPlan();
    if (!plan || plan->operations.empty()) {
        std::cerr << "[OctreeRaymarchRenderer] Task F pending plan invalid"
                  << std::endl;
        (void)coordinator.cancelPending(nullptr);
        return false;
    }
    ProgressiveGpuStreamingResult pumped;
    const ProgressiveGpuStreamingStatus pumpStatus = coordinator.pump(&pumped);
    if (pumpStatus != ProgressiveGpuStreamingStatus::Ok ||
        pumped.submittedBatchIds.size() != 1u ||
        pumped.operationsSubmitted != plan->operations.size()) {
        std::cerr << "[OctreeRaymarchRenderer] Task F upload pump deferred "
                     "(status="
                  << progressiveGpuStreamingStatusName(pumpStatus)
                  << ", submittedOps=" << pumped.operationsSubmitted << "/"
                  << plan->operations.size() << "); keeping previous revision"
                  << std::endl;
        (void)coordinator.cancelPending(nullptr);
        return false;
    }
    const uint64_t batchId = pumped.submittedBatchIds.front();
    const bool planFullReplacement = plan->fullReplacement;
    const std::uint64_t planChangedBytes = plan->changedBytes;
    const std::uint64_t planAvoidedBytes = plan->avoidedBytes;
    const std::size_t planOperationCount = plan->operations.size();
    const ProgressiveGpuRepresentationMetadata pendingMetadata =
        *coordinator.pendingMetadata();
    const auto publishStart = std::chrono::steady_clock::now();
    const int revisionIndex =
        publishRevision(*coordinator.pendingTargetTable(), &pendingMetadata);
    const double publishMs = std::chrono::duration<double, std::milli>(
        std::chrono::steady_clock::now() - publishStart).count();
    if (revisionIndex < 0) {
        (void)coordinator.completeUpload(batchId, false, uploadSerial_);
        return false;
    }
    ProgressiveGpuStreamingResult completed;
    const ProgressiveGpuStreamingStatus completeStatus =
        coordinator.completeUpload(batchId, true, uploadSerial_, &completed);
    if (completeStatus != ProgressiveGpuStreamingStatus::Ok) {
        std::cerr << "[OctreeRaymarchRenderer] Task F upload completion failed "
                     "status="
                  << progressiveGpuStreamingStatusName(completeStatus)
                  << " diagnostic=" << coordinator.lastDiagnostic()
                  << std::endl;
        if (static_cast<size_t>(revisionIndex) < revisions_.size() &&
            revisions_[static_cast<size_t>(revisionIndex)].users == 0)
            destroyRevisionBuffers(
                revisions_[static_cast<size_t>(revisionIndex)]);
        return false;
    }
    ProgressiveGpuStreamingResult published;
    if (coordinator.publishReady(&published) !=
        ProgressiveGpuStreamingStatus::Ok) {
        if (static_cast<size_t>(revisionIndex) < revisions_.size() &&
            revisions_[static_cast<size_t>(revisionIndex)].users == 0)
            destroyRevisionBuffers(
                revisions_[static_cast<size_t>(revisionIndex)]);
        std::cerr << "[OctreeRaymarchRenderer] Task F publish deferred: "
                  << coordinator.lastDiagnostic() << std::endl;
        return false;
    }
    if (static_cast<size_t>(revisionIndex) >= revisions_.size() ||
        revisions_[static_cast<size_t>(revisionIndex)].node.buffer ==
            VK_NULL_HANDLE) {
        return false;
    }
    SharedRevision& revision = revisions_[static_cast<size_t>(revisionIndex)];
    revision.progressiveMetadata = coordinator.publishedMetadata();
    revision.hasProgressiveMetadata = true;
    progressiveRevisionIndex_ = revisionIndex;

    if (progressiveGpuSlotTokens_[fi] != 0u) {
        (void)coordinator.completeFrameUse(progressiveGpuSlotTokens_[fi]);
        progressiveGpuSlotTokens_[fi] = 0u;
    }
    if (!bindSlotRevision(fi, revisionIndex)) {
        std::cerr << "[OctreeRaymarchRenderer] Task F frame-slot bind failed"
                  << std::endl;
        return false;
    }
    const uint64_t frameToken = nextProgressiveGpuFrameToken_++;
    if (coordinator.bindFrameSlot(fi, frameToken) !=
        ProgressiveGpuStreamingStatus::Ok) {
        std::cerr << "[OctreeRaymarchRenderer] Task F frame-slot use token "
                     "failed: "
                  << coordinator.lastDiagnostic() << std::endl;
        return false;
    }
    progressiveGpuSlotTokens_[fi] = frameToken;
    std::cout << "[OctreeRaymarchRenderer] Task F progressive GPU published "
                 "version="
              << coordinator.publishedMetadata().version.primary << ":"
              << coordinator.publishedMetadata().version.secondary
              << " publicationSeq="
              << coordinator.publishedMetadata().publicationSequence
              << " sourceEpoch="
              << coordinator.publishedMetadata().sourceIdentity.contentEpoch
              << " nodes=" << coordinator.publishedMetadata().nodeCount
              << " roots=" << coordinator.publishedMetadata().rootCount
              << " plan="
              << (planFullReplacement ? "full" : "incremental")
              << " changedBytes=" << planChangedBytes
              << " avoidedBytes=" << planAvoidedBytes
              << " ops=" << planOperationCount
              << " retired=" << coordinator.retiredRepresentationCount()
              << " publishMs=" << publishMs;
    {
        char hashText[24] = {};
        std::snprintf(hashText, sizeof(hashText), "%016llx",
                      static_cast<unsigned long long>(
                          coordinator.publishedMetadata().tableHash));
        std::cout << " tableHash=" << hashText;
    }
    std::cout << std::endl;
    return true;
}

bool OctreeRaymarchRenderer::pumpProgressiveGpuStreaming(uint32_t frameIndex) {
    if (!progressiveGpuStreamingEnabled_ || !progressiveGpuCoordinator_ ||
        !hasPublishedProgressiveGpuRepresentation())
        return false;
    ProgressiveGpuStreamingCoordinator& coordinator =
        *progressiveGpuCoordinator_;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (fi >= RAYMARCH_FRAMES || sets_[fi] == VK_NULL_HANDLE) return false;
    if (progressiveGpuSlotTokens_[fi] != 0u) {
        (void)coordinator.completeFrameUse(progressiveGpuSlotTokens_[fi]);
        progressiveGpuSlotTokens_[fi] = 0u;
    }
    if (slotRevision_[fi] != progressiveRevisionIndex_) {
        if (!bindSlotRevision(fi, progressiveRevisionIndex_)) return false;
    }
    if (static_cast<size_t>(progressiveRevisionIndex_) < revisions_.size()) {
        SharedRevision& revision =
            revisions_[static_cast<size_t>(progressiveRevisionIndex_)];
        revision.progressiveMetadata = coordinator.publishedMetadata();
        revision.hasProgressiveMetadata = true;
    }
    const uint64_t frameToken = nextProgressiveGpuFrameToken_++;
    if (coordinator.bindFrameSlot(fi, frameToken) !=
        ProgressiveGpuStreamingStatus::Ok) {
        std::cerr << "[OctreeRaymarchRenderer] Task F slot pump bind failed: "
                  << coordinator.lastDiagnostic() << std::endl;
        return false;
    }
    progressiveGpuSlotTokens_[fi] = frameToken;
    return true;
}

void OctreeRaymarchRenderer::recordHostWriteBarrier(VkCommandBuffer cmd) {
    // The node/root tables are device-local and uploaded before this frame's
    // command buffer is recorded. createDeviceLocalBuffer records the
    // transfer->shader barrier in the same graphics-queue submission, so there
    // is no host write left to publish here. Kept as a named hook for callers
    // that record the fallback path when no derive pipeline exists.
    (void)cmd;
}

void OctreeRaymarchRenderer::recordDerive(VkCommandBuffer cmd, uint32_t frameIndex) {
    if (cmd == VK_NULL_HANDLE) return;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;

    if (slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size()) {
        recordHostWriteBarrier(cmd);
        return;
    }
    SharedRevision& rev = revisions_[slotRevision_[fi]];
    if (derivePipeline_ == VK_NULL_HANDLE || deriveLayout_ == VK_NULL_HANDLE ||
        sets_[fi] == VK_NULL_HANDLE || rev.nodeCount == 0) {
        recordHostWriteBarrier(cmd);
        return;
    }

    // The node/root buffers are immutable device-local uploads; the transfer
    // barrier is in the upload submission. Derive once per revision, not once
    // per frame slot. Slots that bind an already-derived revision only need the
    // compute->fragment dependency below.
    if (!rev.derived) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, derivePipeline_);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, deriveLayout_,
                                2, 1, &sets_[fi], 0, nullptr);

        struct {
            uint32_t nodeCount;
            uint32_t flags;
        } derivePush{rev.nodeCount, 0u};
        vkCmdPushConstants(cmd, deriveLayout_, VK_SHADER_STAGE_COMPUTE_BIT, 0,
                           sizeof(derivePush), &derivePush);
        vkCmdDispatch(cmd, (rev.nodeCount + 63u) / 64u, 1u, 1u);
        rev.derived = true;
        // T8 copy-source liveness: the next upload() for this frame slot runs
        // after that slot's fence wait, which proves this dispatch completed.
        rev.derivedSlot = fi;
        rev.derivedSerial = uploadSerial_;
    }

    // Publish the derived payload (meta.x / hsv1.z / meta.w) to the fragment
    // march. For an already-derived revision this makes the earlier compute
    // writes visible to this slot's command buffer too.
    VkMemoryBarrier2 deriveBarrier{};
    deriveBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
    deriveBarrier.srcStageMask = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
    deriveBarrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
    deriveBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    deriveBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;

    VkDependencyInfo deriveDep{};
    deriveDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    deriveDep.memoryBarrierCount = 1;
    deriveDep.pMemoryBarriers = &deriveBarrier;
    vkCmdPipelineBarrier2(cmd, &deriveDep);
}

bool OctreeRaymarchRenderer::ensureTelemetryPipeline(VulkanApp* app,
                                                     uint32_t variant) {
    if (variant >= kShaderVariantCount) return false;
    {
        std::lock_guard<std::mutex> lock(telemetryAsyncMutex_);
        if (telemetryAsyncReady_[variant] != VK_NULL_HANDLE) {
            telemetryPipeline_[variant] = telemetryAsyncReady_[variant];
            telemetryAsyncReady_[variant] = VK_NULL_HANDLE;
        }
    }
    if (telemetryPipeline_[variant] != VK_NULL_HANDLE) return true;
    // Queued (or failed): never block the render thread for this optional
    // debug pipeline; the pass is skipped until the worker publishes it.
    if (telemetryPipelineAttempted_[variant]) return false;
    if (!app || pipelineLayout_ == VK_NULL_HANDLE ||
        app->getDescriptorSetLayout() == VK_NULL_HANDLE) {
        if (!loggedTelemetryUnavailable_) {
            loggedTelemetryUnavailable_ = true;
            std::cerr << "[OctreeRaymarchRenderer] march-telemetry pipeline "
                         "unavailable (renderer not initialised); telemetry "
                         "views skipped." << std::endl;
        }
        return false;
    }
    telemetryPipelineAttempted_[variant] = true;

    const std::string asyncKey =
        "OctreeRaymarchRenderer: march telemetry:" + std::to_string(variant);
    const bool queued = app->pipelineManager().asyncCompiler().enqueue(
        asyncKey, PipelinePriority::Low,
        [this, app, variant]() -> bool {
            try {
                ShaderStage vertStage(
                    app->getOrCreateShaderModule(
                        "shaders/renderer/Fullscreen.vert.spv"),
                    VK_SHADER_STAGE_VERTEX_BIT);
                ShaderStage fragStage(
                    app->getOrCreateShaderModule(kTelemetryModulePaths[variant]),
                    VK_SHADER_STAGE_FRAGMENT_BIT);
                if (vertStage.info.module == VK_NULL_HANDLE ||
                    fragStage.info.module == VK_NULL_HANDLE) {
                    std::cerr << "[OctreeRaymarchRenderer] missing "
                              << kTelemetryModulePaths[variant]
                              << " or Fullscreen.vert.spv; telemetry views "
                                 "skipped."
                              << std::endl;
                    return false;
                }
                RendererUtils::FullscreenPipelineOpts opts{};
                opts.depthTestEnable = true;
                opts.depthWriteEnable = true;
                opts.depthCompareOp = VK_COMPARE_OP_LESS;
                opts.colorFormats = {app->getSwapchainImageFormat()};
                VkPipeline pipeline = RendererUtils::buildFullscreenPipeline(
                    app->getDevice(), app, app->getSwapchainImageFormat(),
                    VK_FORMAT_D32_SFLOAT, pipelineLayout_,
                    {vertStage.info, fragStage.info}, opts,
                    "OctreeRaymarchRenderer: march telemetry");
                if (pipeline == VK_NULL_HANDLE) return false;
                {
                    std::lock_guard<std::mutex> lock(telemetryAsyncMutex_);
                    telemetryAsyncReady_[variant] = pipeline;
                }
                std::cout << "[OctreeRaymarchRenderer] march-telemetry pipeline="
                          << pipeline << " (ready asynchronously)"
                          << std::endl;
                return true;
            } catch (const std::exception& e) {
                std::cerr << "[OctreeRaymarchRenderer] march-telemetry "
                             "pipeline failed ("
                          << e.what() << "); telemetry views skipped."
                          << std::endl;
                return false;
            }
        });
    if (queued) {
        std::cout << "[OctreeRaymarchRenderer] march-telemetry pipeline queued "
                     "(low priority, "
                  << shaderVariantName(variant)
                  << "); telemetry views skipped until ready" << std::endl;
    }
    return false;
}

void OctreeRaymarchRenderer::drawTelemetry(VkCommandBuffer cmd, VulkanApp* app,
                                           uint32_t frameIndex, uint32_t width,
                                           uint32_t height, VkDescriptorSet mainSet,
                                           int debugMode) {
    if (!needsMarchTelemetry(debugMode)) return;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0 ||
        sets_[fi] == VK_NULL_HANDLE ||
        slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size() ||
        mainSet == VK_NULL_HANDLE) {
        return;
    }
    const SharedRevision& rev = revisions_[slotRevision_[fi]];
    if (rev.rootCount == 0 || rev.node.buffer == VK_NULL_HANDLE ||
        rev.root.buffer == VK_NULL_HANDLE) {
        return;
    }
    // The telemetry shader runs the same visibility-tested primary march
    // (rmTraversePrimary), so set 3's per-pixel visibility buffer must exist
    // and match the target extent. Skipping here keeps descriptor accesses
    // validation-clean instead of binding an unwritten set-3 buffer.
    if (hitRecordSets_[fi] == VK_NULL_HANDLE ||
        visibilityWidth_ != width || visibilityHeight_ != height ||
        visibilityBuffers_[fi].buffer == VK_NULL_HANDLE) {
        if (!loggedTelemetryUnavailable_) {
            loggedTelemetryUnavailable_ = true;
            std::cerr << "[OctreeRaymarchRenderer] march-telemetry visibility "
                         "targets unavailable; telemetry view skipped."
                      << std::endl;
        }
        return;
    }
    resolveShaderVariants(app, debugMode);
    const uint32_t telemetryVariant = activeTraceVariant_;
    if (!ensureTelemetryPipeline(app, telemetryVariant)) return;

    // Note: the caller records recordDerive() before beginning the solid
    // color pass (host barriers and the derive dispatch are illegal inside a
    // render scope).

    VkDescriptorSet bindSets[3] = { mainSet, sets_[fi], hitRecordSets_[fi] };
    uint32_t primaryMask = 0xFFFFFFFFu;
    bool skyClear = false;
    computePrimaryVisibility(rev, primaryMask, skyClear);
    PushConstants pc = buildPushConstants(
        rev, width, height, skyClear ? kFlagsPrimarySkyClear : 0u,
        primaryMask);

    // Set 0 is bound separately; set 1 (empty layout) is left unbound and the
    // used tail binds at firstSet 2 (octree table + hit record/visibility).
    recordFullscreenDraw(cmd, width, height, telemetryPipeline_[telemetryVariant],
                         pipelineLayout_, 0, 1, bindSets, pc, kBasePushSize,
                         false, 2, 2, &bindSets[1]);
}

void OctreeRaymarchRenderer::recordFullscreenDraw(
        VkCommandBuffer cmd, uint32_t width, uint32_t height,
        VkPipeline pipeline, VkPipelineLayout layout,
        uint32_t firstSet, uint32_t setCount, const VkDescriptorSet* sets,
        const PushConstants& pc, VkDeviceSize pushSize, bool pinDepthToOne,
        uint32_t splitFirstSet, uint32_t splitSetCount,
        const VkDescriptorSet* splitSets, VkShaderStageFlags pushStageFlags,
        uint32_t vertexCount, uint32_t instanceCount) {
    if (cmd == VK_NULL_HANDLE || pipeline == VK_NULL_HANDLE ||
        layout == VK_NULL_HANDLE || setCount == 0 || sets == nullptr)
        return;

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    // The solid pass helper already set this, but the sky renderer between
    // them may have changed it: pin the viewport/scissor to the solid target
    // this pass writes (the pipeline uses dynamic viewport/scissor). The
    // shading passes pin the depth range to [1,1] so their constant fragment
    // depth 1.0 passes GREATER only for stored hit depths (< 1.0) and rejects
    // cleared misses (1.0).
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.minDepth = pinDepthToOne ? 1.0f : 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {width, height};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    auto bindRange = [&](uint32_t first, uint32_t count,
                         const VkDescriptorSet* rangeSets) {
        if (count == 0 || rangeSets == nullptr) return;
        if (cmdState) {
            cmdState->bindGraphicsDescriptorSets(cmd, layout, first, count,
                                                 rangeSets);
        } else {
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                    layout, first, count, rangeSets, 0, nullptr);
        }
    };
    bindRange(firstSet, setCount, sets);
    bindRange(splitFirstSet, splitSetCount, splitSets);

    vkCmdPushConstants(cmd, layout, pushStageFlags, 0,
                       static_cast<uint32_t>(pushSize), &pc);
    vkCmdDraw(cmd, vertexCount, instanceCount, 0, 0);

    // Restore the standard depth range: the solid command buffer keeps
    // recording raster passes (tree impostors, leaf cards, droplets, debug
    // overlays) whose pipelines share dynamic viewport state. Leaving the
    // shading range pinned to [1,1] would collapse their depth to 1.0 and
    // fail the LESS depth test against the cleared far plane.
    if (pinDepthToOne) {
        viewport.minDepth = 0.0f;
        viewport.maxDepth = 1.0f;
        vkCmdSetViewport(cmd, 0, 1, &viewport);
    }
}

// ── R1: split traversal from shading ────────────────────────────────────────

bool OctreeRaymarchRenderer::needsMarchTelemetry(int debugMode) {
    // These views print march-local counters/state that are deliberately not
    // in the hit record (per-invocation debug telemetry, not shading inputs).
    // They use the telemetry-only debug pipeline; every other octree view runs
    // the split pair.
    switch (static_cast<DebugMode>(debugMode)) {
        case DebugMode::OriginalSdfSurface:
        case DebugMode::DisplacementMagnitude:
        case DebugMode::DisplacementBounds:
        case DebugMode::DisplacedNormals:
        case DebugMode::DisplacementIterations:
        case DebugMode::DisplacementStep:
        case DebugMode::DisplacementResidual:
        case DebugMode::DisplacementShadow:
        case DebugMode::PrimaryLod:
        case DebugMode::ShadowLod:
        case DebugMode::ShadowVisibility:
        case DebugMode::ShadowDistance:
        case DebugMode::ShadowLodMissing:
            return true;
        default:
            return false;
    }
}

bool OctreeRaymarchRenderer::createVisibilityTargets(VulkanApp* app,
                                                     uint32_t width,
                                                     uint32_t height) {
    if (!app || width == 0 || height == 0) return false;
    if (visibilityWidth_ == width && visibilityHeight_ == height &&
        visibilityBuffers_[0].buffer != VK_NULL_HANDLE &&
        visibilityStatsBuffer_.buffer != VK_NULL_HANDLE)
        return true;
    if (visibilityStatsBuffer_.buffer == VK_NULL_HANDLE) return false;
    destroyVisibilityTargets(app);

    const VkDevice device = app->getDevice();
    const VkDeviceSize bytes = static_cast<VkDeviceSize>(width) *
                               static_cast<VkDeviceSize>(height) * 8ull;
    try {
        for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
            visibilityBuffers_[fi] = app->createBuffer(
                bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
            DescriptorWriter writer(device);
            writer.writeBuffer(hitRecordSets_[fi], 3,
                               VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               visibilityBuffers_[fi].buffer, 0,
                               app->getClampedWholeSizeRange(
                                   visibilityBuffers_[fi].buffer));
            writer.writeBuffer(hitRecordSets_[fi], 4,
                               VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                               visibilityStatsBuffer_.buffer, 0,
                               app->getClampedWholeSizeRange(
                                   visibilityStatsBuffer_.buffer));
            if (virtualRecordSets_[fi] != VK_NULL_HANDLE) {
                writer.writeBuffer(virtualRecordSets_[fi], 3,
                                   VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                   visibilityBuffers_[fi].buffer, 0,
                                   app->getClampedWholeSizeRange(
                                       visibilityBuffers_[fi].buffer));
                writer.writeBuffer(virtualRecordSets_[fi], 4,
                                   VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                   visibilityStatsBuffer_.buffer, 0,
                                   app->getClampedWholeSizeRange(
                                       visibilityStatsBuffer_.buffer));
            }
            writer.flush();
        }
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] visibility buffer creation failed ("
                  << e.what() << ")" << std::endl;
        destroyVisibilityTargets(app);
        return false;
    }
    visibilityWidth_ = width;
    visibilityHeight_ = height;
    std::cout << "[OctreeRaymarchRenderer] visibility map " << width << "x"
              << height << " (" << 8 << " B/px, " << RAYMARCH_FRAMES
              << " frames in flight, " << (bytes * RAYMARCH_FRAMES) / (1024 * 1024)
              << " MiB)" << std::endl;
    return true;
}

void OctreeRaymarchRenderer::destroyVisibilityTargets(VulkanApp* app) {
    for (Buffer& buffer : visibilityBuffers_) {
        if (buffer.buffer != VK_NULL_HANDLE && app) app->destroyBuffer(buffer);
        buffer = {};
    }
    visibilityWidth_ = 0;
    visibilityHeight_ = 0;
}

void OctreeRaymarchRenderer::readVisibilityStats(VulkanApp* app) {
    if (!app || !visibilityStats_ ||
        visibilityStatsBuffer_.mappedData == nullptr) return;
    const uint32_t* s = static_cast<const uint32_t*>(
        visibilityStatsBuffer_.mappedData);
    static const char* kClassNames[8] = {
        "primary", "reflection", "refraction", "shadow",
        "gi", "waterShadow", "secondary", "reserved"
    };
    uint64_t totalGenerated = 0, totalRejected = 0, totalEntered = 0;
    uint64_t totalTerminated = 0, totalSteps = 0;
    std::cout << "[OctreeRaymarchRenderer] visibility stats: "
              << "tests=" << s[64]
              << " opacityUpdates=" << s[65]
              << " rejectWeight=" << s[66]
              << " rejectState=" << s[67]
              << " transportLayers=" << s[68]
              << " transportTerminated=" << s[69]
              << " transportRejectWeight=" << s[70]
              << " transportEvents=" << s[71]
              << " transportMediumSteps=" << s[72] << std::endl;
    for (uint32_t c = 0; c < 8; ++c) {
        const uint32_t base = c * 8u;
        const uint32_t generated = s[base + 0];
        const uint32_t rejected = s[base + 1];
        const uint32_t entered = s[base + 2];
        const uint32_t early = s[base + 3];
        const uint32_t steps = s[base + 4];
        totalGenerated += generated;
        totalRejected += rejected;
        totalEntered += entered;
        totalTerminated += early;
        totalSteps += steps;
        if (generated == 0 && rejected == 0 && entered == 0 &&
            early == 0 && steps == 0)
            continue;
        const double avg = entered > 0 ? static_cast<double>(steps) / entered : 0.0;
        std::cout << "[OctreeRaymarchRenderer] visibility class=" << kClassNames[c]
                  << " generated=" << generated
                  << " rejected=" << rejected
                  << " entered=" << entered
                  << " terminatedEarly=" << early
                  << " steps=" << steps
                  << " avgStepsPerRay=" << avg << std::endl;
    }
    std::cout << "[OctreeRaymarchRenderer] visibility totals: generated="
              << totalGenerated << " rejected=" << totalRejected
              << " entered=" << totalEntered << " terminatedEarly="
              << totalTerminated << " steps=" << totalSteps
              << " avgStepsPerEnteredRay="
              << (totalEntered ? static_cast<double>(totalSteps) / totalEntered : 0.0)
              << std::endl;
    // Traversal attribution counters (words 80..100; opt-in with stats).
    std::cout << "[OctreeRaymarchRenderer] traversal stats: "
              << "maxIters=" << s[99]
              << " rootTests=" << s[80]
              << " rootMarches=" << s[82]
              << " earlyRoots=" << s[81]
              << " rays=" << s[100]
              << " hits=" << s[89]
              << " nodeVisits=" << s[83]
              << " leafIters=" << s[84]
              << " nonLeafIters=" << s[85]
              << " fieldEvals=" << s[86]
              << " carryHits=" << s[87]
              << " discardSkips=" << s[88]
              << " childSkips=" << s[98]
              << " lodStops=" << s[97]
              << " bisectEvals=" << s[90]
              << " waterSecondary=" << s[91]
              << " ringDescents=" << s[92]
              << " ringCells=" << s[93]
              << " ringDuplicates=" << s[94]
              << " materialClassify=" << s[95]
              << " gradientEvals=" << s[96]
              << std::endl;
}

void OctreeRaymarchRenderer::readVirtualStats(VulkanApp* app) {
    if (!app || virtualStatsBuffer_.mappedData == nullptr) return;
    const uint32_t* s = static_cast<const uint32_t*>(
        virtualStatsBuffer_.mappedData);
    const uint64_t nodeVisits = s[0];
    const uint64_t exactEvals = s[12];
    const uint64_t exactProcEvals = s[13];
    const uint64_t virtualEvals = s[14];
    const uint64_t totalEvals = exactEvals + virtualEvals;
    const uint64_t procGeomEvals = exactProcEvals + virtualEvals;
    const double avgDepth = nodeVisits
        ? static_cast<double>(s[11]) / static_cast<double>(nodeVisits) : 0.0;
    const bool any = nodeVisits != 0 || exactEvals != 0 ||
                     virtualEvals != 0 || s[8] != 0 || s[9] != 0 ||
                     s[4] != 0 || s[5] != 0;
    if (!any && !virtualStatsEnabled_) return;
    std::cout << "[SVSO] stats: total_sdf_evals=" << totalEvals
              << " exact_sdf_evals=" << exactEvals
              << " virtual_sample_evals=" << virtualEvals
              << " proc_geom_evals=" << procGeomEvals
              << " virtual_node_visits=" << nodeVisits
              << " virtual_subdivisions=" << s[1]
              << " pruned_outside=" << s[2]
              << " pruned_inside=" << s[3]
              << " cache_hits=" << s[4]
              << " cache_misses=" << s[5]
              << " cache_collisions=" << s[6]
              << " cache_writes=" << s[7]
              << " fallback=" << s[8]
              << " bounds_unavailable=" << s[9]
              << " avg_subdiv_depth=" << avgDepth
              << " max_subdiv_depth=" << s[10]
              << " field_evals_saved=" << s[15]
              << " rays_with_visits=" << s[16]
              << " cache_entries=" << virtualCacheEntries_
              << std::endl;
}

bool OctreeRaymarchRenderer::createHitRecordTargets(VulkanApp* app, uint32_t width,
                                                    uint32_t height) {
    if (!app || width == 0 || height == 0) return false;
    if (hitRecordWidth_ == width && hitRecordHeight_ == height &&
        hitRecordTargets_[0][0].image != VK_NULL_HANDLE)
        return true;

    // Recreate from scratch: the caller guarantees the GPU is idle (init or
    // swapchain resize), so no in-flight frame references these images.
    destroyHitRecordTargets(app);
    if (hitRecordSets_[0] == VK_NULL_HANDLE || hitRecordSampler_ == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] hit record descriptors missing; "
                     "split traversal/shading disabled (terrain skipped)."
                  << std::endl;
        return false;
    }
    // The visibility map is allocated with the record targets: both the split
    // trace and the telemetry-only march bind and update it.
    if (!createVisibilityTargets(app, width, height)) {
        std::cerr << "[OctreeRaymarchRenderer] visibility targets missing; "
                     "split traversal/shading disabled (terrain skipped)."
                  << std::endl;
    }

    // Feature detection over assumptions: the record needs an RGBA32F colour
    // attachment that is also sampleable by the shading pass. Both bits are
    // guaranteed for this format on any Vulkan 1.0 device, but check anyway so
    // a driver that cannot do it falls back instead of failing validation.
    VkFormatProperties formatProps{};
    vkGetPhysicalDeviceFormatProperties(app->getPhysicalDevice(), HIT_RECORD_FORMAT,
                                        &formatProps);
    const VkFormatFeatureFlags needed =
        VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
    if ((formatProps.optimalTilingFeatures & needed) != needed) {
        std::cerr << "[OctreeRaymarchRenderer] " << HIT_RECORD_FORMAT
                  << " lacks colour-attachment/sampled support; split "
                     "traversal/shading disabled (terrain skipped)." << std::endl;
        return false;
    }

    const VkDevice device = app->getDevice();
    try {
        for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
            for (uint32_t a = 0; a < HIT_RECORD_ATTACHMENTS; ++a) {
                HitRecordTarget& target = hitRecordTargets_[fi][a];
                RendererUtils::createImage2DWithVma(
                    device, app, width, height, HIT_RECORD_FORMAT,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    "OctreeRaymarchRenderer: hit record", target.image,
                    target.allocation, target.memory, target.view);
                target.everTransitioned = false;
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] hit record target creation failed ("
                  << e.what() << "); split traversal/shading disabled (terrain "
                     "skipped)." << std::endl;
        destroyHitRecordTargets(app);
        return false;
    }

    hitRecordWidth_ = width;
    hitRecordHeight_ = height;
    loggedHitRecordSizeMismatch_ = false;

    // Point set 3 at the new views. Descriptor updates happen here (idle) and
    // never again until the next resize.
    for (uint32_t fi = 0; fi < RAYMARCH_FRAMES; ++fi) {
        DescriptorWriter writer(device);
        for (uint32_t a = 0; a < HIT_RECORD_ATTACHMENTS; ++a) {
            writer.writeImage(hitRecordSets_[fi], a,
                              VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                              hitRecordSampler_, hitRecordTargets_[fi][a].view,
                              VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
        writer.flush();
    }

    std::cout << "[OctreeRaymarchRenderer] hit record " << width << "x" << height
              << " (" << HIT_RECORD_ATTACHMENTS * 16 << " B/px, "
              << RAYMARCH_FRAMES << " frames in flight)" << std::endl;
    return true;
}

void OctreeRaymarchRenderer::destroyHitRecordTargets(VulkanApp* app) {
    for (auto& slot : hitRecordTargets_) {
        for (auto& target : slot) {
            if (target.view != VK_NULL_HANDLE && app) {
                if (app->resources.removeImageView(target.view))
                    vkDestroyImageView(app->getDevice(), target.view, nullptr);
            }
            target.view = VK_NULL_HANDLE;
            if (target.image != VK_NULL_HANDLE && app)
                app->destroyImageWithVma(target.image, target.allocation, target.memory);
            target.image = VK_NULL_HANDLE;
            target.allocation = VK_NULL_HANDLE;
            target.memory = VK_NULL_HANDLE;
            target.everTransitioned = false;
        }
    }
    hitRecordWidth_ = 0;
    hitRecordHeight_ = 0;
    destroyVisibilityTargets(app);
}

bool OctreeRaymarchRenderer::buildAuxiliaryPushConstants(
        uint32_t frameIndex, uint32_t width, uint32_t height,
        PushConstants& out) const {
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
        return false;
    const SharedRevision& rev = revisions_[slotRevision_[fi]];
    if (rev.node.buffer == VK_NULL_HANDLE || rev.root.buffer == VK_NULL_HANDLE)
        return false;
    out = buildPushConstants(rev, width, height, 0u, 0xFFFFFFFFu);
    // The auxiliary pass only calls rmShadowMarchRoot(); never touch the
    // per-pixel visibility map or its stats counters from a volume sample.
    out.visibilityFlags = 0u;
    return true;
}

void OctreeRaymarchRenderer::onSwapchainResized(VulkanApp* app, uint32_t width,
                                                uint32_t height) {
    if (!app || width == 0 || height == 0) return;
    if (hitRecordWidth_ == width && hitRecordHeight_ == height) return;
    if (tracePipeline_[kShaderVariantFlat] == VK_NULL_HANDLE ||
        shadingPipeline_[kShaderVariantFlat] == VK_NULL_HANDLE ||
        shadingLayout_ == VK_NULL_HANDLE) {
        // The split pair is unavailable (module missing); only the visibility
        // map used by the telemetry march needs resizing.
        destroyVisibilityTargets(app);
        if (hitRecordSets_[0] != VK_NULL_HANDLE)
            createVisibilityTargets(app, width, height);
        return;
    }
    destroyHitRecordTargets(app);
    if (!createHitRecordTargets(app, width, height)) {
        std::cerr << "[OctreeRaymarchRenderer] hit record resize to " << width << "x"
                  << height << " failed; terrain skipped until the next resize."
                  << std::endl;
    }
}

bool OctreeRaymarchRenderer::splitPathReady(uint32_t fi, uint32_t width,
                                            uint32_t height, int debugMode) const {
    if (fi >= RAYMARCH_FRAMES) return false;
    if (activeTraceVariant_ >= kShaderVariantCount ||
        activeShadeVariant_ >= kShaderVariantCount) return false;
    if (tracePipeline_[activeTraceVariant_] == VK_NULL_HANDLE ||
        shadingPipeline_[activeShadeVariant_] == VK_NULL_HANDLE ||
        shadingLayout_ == VK_NULL_HANDLE || hitRecordSetLayout_ == VK_NULL_HANDLE ||
        hitRecordSampler_ == VK_NULL_HANDLE || hitRecordSets_[fi] == VK_NULL_HANDLE ||
        sets_[fi] == VK_NULL_HANDLE || pipelineLayout_ == VK_NULL_HANDLE)
        return false;
    if (hitRecordWidth_ != width || hitRecordHeight_ != height) return false;
    if (visibilityWidth_ != width || visibilityHeight_ != height) return false;
    if (visibilityBuffers_[fi].buffer == VK_NULL_HANDLE) return false;
    for (uint32_t a = 0; a < HIT_RECORD_ATTACHMENTS; ++a) {
        if (hitRecordTargets_[fi][a].image == VK_NULL_HANDLE ||
            hitRecordTargets_[fi][a].view == VK_NULL_HANDLE)
            return false;
    }
    if (needsMarchTelemetry(debugMode)) return false;
    if (slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
        return false;
    const SharedRevision& rev = revisions_[slotRevision_[fi]];
    return rev.rootCount != 0 && rev.node.buffer != VK_NULL_HANDLE &&
           rev.root.buffer != VK_NULL_HANDLE;
}

bool OctreeRaymarchRenderer::recordTraversalPass(
        VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex, uint32_t width,
        uint32_t height, VkImageView depthView, VkDescriptorSet mainSet,
        int debugMode) {
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0 ||
        depthView == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE)
        return false;

    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    currentDebugMode_ = debugMode;
    if (needsMarchTelemetry(debugMode)) return false;
    resolveShaderVariants(app, debugMode);
    if (!splitPathReady(fi, width, height, debugMode)) {
        // A stale record size means the swapchain resize hook did not run for
        // this size. Never recreate here: in-flight frames may still reference
        // the current images. Skip terrain and log once.
        if (hitRecordWidth_ != 0 &&
            (hitRecordWidth_ != width || hitRecordHeight_ != height) &&
            !loggedHitRecordSizeMismatch_) {
            loggedHitRecordSizeMismatch_ = true;
            std::cerr << "[OctreeRaymarchRenderer] hit record size " << hitRecordWidth_
                      << "x" << hitRecordHeight_ << " does not match the solid target "
                      << width << "x" << height
                      << "; skipping terrain until the next resize."
                      << std::endl;
            return false;
        }
        // No table revision yet is a normal transient state, not an error.
        if (fi >= RAYMARCH_FRAMES || slotRevision_[fi] < 0 ||
            static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
            return false;
        const SharedRevision& rev = revisions_[slotRevision_[fi]];
        if (rev.rootCount == 0 || rev.node.buffer == VK_NULL_HANDLE ||
            rev.root.buffer == VK_NULL_HANDLE)
            return false;
        if (!loggedSplitUnavailable_) {
            loggedSplitUnavailable_ = true;
            std::cerr << "[OctreeRaymarchRenderer] split traversal/shading "
                         "unavailable; skipping terrain (no monolithic fallback)."
                      << std::endl;
        }
        return false;
    }

    const SharedRevision& rev = revisions_[slotRevision_[fi]];

    const bool debugVirtual = isVirtualSdfDebugMode(debugMode);
    const bool useVirtualTrace = virtualTracePipeline_ != VK_NULL_HANDLE &&
        virtualPipelineLayout_ != VK_NULL_HANDLE &&
        virtualRecordSets_[fi] != VK_NULL_HANDLE &&
        (debugVirtual ||
         (virtualLocalEnabled_ && proceduralTraceRequested_.load(
                                      std::memory_order_acquire)));
    if (debugVirtual && virtualTracePipeline_ == VK_NULL_HANDLE) {
        if (!loggedVirtualDebugUnavailable_) {
            loggedVirtualDebugUnavailable_ = true;
            std::cerr << "[OctreeRaymarchRenderer] SVSO virtual trace pipeline "
                         "not ready; skipping terrain for the virtual debug "
                         "view until the asynchronous compile finishes."
                      << std::endl;
        }
        return false;
    }
    if (useVirtualTrace && !loggedVirtualTraceActive_) {
        loggedVirtualTraceActive_ = true;
        std::cout << "[OctreeRaymarchRenderer] SVSO virtual trace active "
                     "(procedural geometry + virtual hierarchy; local="
                  << (virtualLocalEnabled_ ? 1 : 0)
                  << " shared=" << (virtualSharedEnabled_ ? 1 : 0)
                  << " debug=" << (debugVirtual ? 1 : 0) << ")"
                  << std::endl;
    }
    // Task M7 opt-in tile-local primary ordering: eligible only when enabled
    // with the isolated flat-variant pipeline and an extent inside the fixed
    // 7-bit padded tile field. Every other case falls back to the unchanged
    // production fullscreen trace (same descriptors, push payload and math).
    const bool tileLocalPipelineReady =
        tileLocalTracePipeline_ != VK_NULL_HANDLE &&
        tileLocalPipelineLayout_ != VK_NULL_HANDLE &&
        activeTraceVariant_ == kShaderVariantFlat && !useVirtualTrace;
    const bool useTileLocal = TileLocalPrimaryOrder::useTileLocal(
        tileLocalPrimaryEnabled_, tileLocalPipelineReady, width, height);
    if (tileLocalPrimaryEnabled_ && !useTileLocal &&
        !loggedTileLocalFallback_) {
        loggedTileLocalFallback_ = true;
        const char* reason = useVirtualTrace
            ? "virtual-trace"
            : (activeTraceVariant_ != kShaderVariantFlat
                   ? "non-flat-trace-variant"
                   : (!TileLocalPrimaryOrder::supportedDimensions(width, height)
                          ? "unsupported-dimensions"
                          : "pipeline-unavailable"));
        std::cout << "[OctreeRaymarchRenderer] tile-local primary fallback="
                  << reason << " ext=" << width << "x" << height
                  << "; using production fullscreen trace" << std::endl;
    }
    if (useTileLocal && !loggedTileLocalActive_) {
        loggedTileLocalActive_ = true;
        std::cout << "[OctreeRaymarchRenderer] tile-local primary active "
                     "trace=flat"
                  << (tileLocalPrimaryStatsEnabled_ ? "-stats" : "")
                  << " tile=" << TileLocalPrimaryOrder::kTileSize << "x"
                  << TileLocalPrimaryOrder::kTileSize
                  << " ext=" << width << "x" << height
                  << " validTiles="
                  << TileLocalPrimaryOrder::validTileCount(width, height)
                  << " instances="
                  << TileLocalPrimaryOrder::kPaddedInstanceCount
                  << " vertices="
                  << TileLocalPrimaryOrder::vertexInvocationCount()
                  << " order=tile-morton-xy" << std::endl;
    }
    // Opt-in Task M7 traversal-statistics arm (baseline uses the same stats
    // fragment module as the tile-local arm; production modules are untouched).
    const bool useStatsTrace = !useTileLocal && !useVirtualTrace &&
        tileLocalPrimaryStatsEnabled_ && statsTracePipeline_ != VK_NULL_HANDLE &&
        activeTraceVariant_ == kShaderVariantFlat;
    if (tileLocalPrimaryStatsEnabled_ && !useTileLocal && !useStatsTrace &&
        !loggedStatsTraceFallback_) {
        loggedStatsTraceFallback_ = true;
        std::cout << "[OctreeRaymarchRenderer] traversal stats trace fallback "
                     "(production counter-free module)"
                  << std::endl;
    }
    if (useStatsTrace && !loggedStatsTraceActive_) {
        loggedStatsTraceActive_ = true;
        std::cout << "[OctreeRaymarchRenderer] traversal stats trace active "
                     "trace=flat-stats" << std::endl;
    }
    const VkPipeline tracePipeline = useVirtualTrace
        ? virtualTracePipeline_
        : (useTileLocal ? tileLocalTracePipeline_
                        : (useStatsTrace ? statsTracePipeline_
                                         : tracePipeline_[activeTraceVariant_]));
    const VkPipelineLayout traceLayout = useVirtualTrace
        ? virtualPipelineLayout_
        : (useTileLocal ? tileLocalPipelineLayout_ : pipelineLayout_);

    // Shared virtual-cell cache invalidation for this frame slot: a GPU
    // transfer fill clears state to EMPTY, then a TRANSFER_WRITE ->
    // FRAGMENT_SHADER (SHADER_READ/WRITE) barrier publishes the cleared state
    // before any ray reads or claims an entry. The per-slot fence wait in
    // drawFrame() guarantees the previous use of this slot has completed.
    if (useVirtualTrace &&
        (virtualFlags_ & kVirtualSdfFlagShared) != 0u &&
        virtualCacheBuffers_[fi].buffer != VK_NULL_HANDLE &&
        virtualCacheBytes_ > 0) {
        vkCmdFillBuffer(cmd, virtualCacheBuffers_[fi].buffer, 0,
                        virtualCacheBytes_, 0u);
        VkMemoryBarrier2 cacheClearBarrier{};
        cacheClearBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        cacheClearBarrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
        cacheClearBarrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        cacheClearBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        cacheClearBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkDependencyInfo cacheClearDep{};
        cacheClearDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        cacheClearDep.memoryBarrierCount = 1;
        cacheClearDep.pMemoryBarriers = &cacheClearBarrier;
        vkCmdPipelineBarrier2(cmd, &cacheClearDep);
    }

    // Publish this slot's dynamic SDF host-visible buffer writes (written
    // in MyApp::update after the slot fence wait) before the fragment trace.
    {
        VkMemoryBarrier2 hostBarrier{};
        hostBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        hostBarrier.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        hostBarrier.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        hostBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        hostBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        VkDependencyInfo hostDep{};
        hostDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        hostDep.memoryBarrierCount = 1;
        hostDep.pMemoryBarriers = &hostBarrier;
        vkCmdPipelineBarrier2(cmd, &hostDep);
    }

    // ── 1. Hit-record images into attachment layout ──
    // Old layout is SHADER_READ_ONLY (left there by the previous use of this
    // slot) or UNDEFINED on the first frame after creation/recreation.
    for (auto& target : hitRecordTargets_[fi]) {
        RendererUtils::transitionImageLayout(
            cmd, target.image,
            target.everTransitioned ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                    : VK_IMAGE_LAYOUT_UNDEFINED,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            target.everTransitioned ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT
                                    : VK_ACCESS_2_NONE,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            target.everTransitioned ? VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT
                                    : VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT);
        target.everTransitioned = true;
    }

    // ── 2. Traversal scope: 3 cleared record attachments + CLEARed depth ──
    // The all-zero clear is the "no hit" sentinel the shading pass tests
    // (flags bit 0 is written only by a hit), and this scope owns the depth
    // clear. The shading scope later LOADs the depth without writing it.
    {
        VkRenderingAttachmentInfo colorAtts[HIT_RECORD_ATTACHMENTS]{};
        for (uint32_t a = 0; a < HIT_RECORD_ATTACHMENTS; ++a) {
            colorAtts[a].sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            colorAtts[a].imageView = hitRecordTargets_[fi][a].view;
            colorAtts[a].imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            colorAtts[a].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            colorAtts[a].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            colorAtts[a].clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
        }
        VkRenderingAttachmentInfo depthAtt{};
        depthAtt.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
        depthAtt.imageView = depthView;
        depthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        depthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        depthAtt.clearValue.depthStencil = {1.0f, 0};

        VkRenderingInfo renderingInfo{};
        renderingInfo.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
        renderingInfo.renderArea.offset = {0, 0};
        renderingInfo.renderArea.extent = {width, height};
        renderingInfo.layerCount = 1;
        renderingInfo.colorAttachmentCount = HIT_RECORD_ATTACHMENTS;
        renderingInfo.pColorAttachments = colorAtts;
        renderingInfo.pDepthAttachment = &depthAtt;
        vkCmdBeginRendering(cmd, &renderingInfo);
    }

    VkDescriptorSet bindSets[3] = {
        mainSet, sets_[fi],
        useVirtualTrace ? virtualRecordSets_[fi] : hitRecordSets_[fi] };
    uint32_t primaryMask = 0xFFFFFFFFu;
    bool skyClear = false;
    computePrimaryVisibility(rev, primaryMask, skyClear);
    PushConstants pc = buildPushConstants(
        rev, width, height, skyClear ? kFlagsPrimarySkyClear : 0u,
        primaryMask);
    pc.virtualFlags = useVirtualTrace ? virtualFlags_ : 0u;
    recordFullscreenDraw(
        cmd, width, height, tracePipeline, traceLayout, 0, 1, bindSets, pc,
        useVirtualTrace ? sizeof(PushConstants) : kBasePushSize, false, 2, 2,
        &bindSets[1],
        useTileLocal
            ? (VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT)
            : VK_SHADER_STAGE_FRAGMENT_BIT,
        useTileLocal ? TileLocalPrimaryOrder::kVerticesPerTile : 3u,
        useTileLocal ? TileLocalPrimaryOrder::kPaddedInstanceCount : 1u);

    vkCmdEndRendering(cmd);

    // ── 3. Publish the record to the shading pass ──
    // The traversal's colour-attachment writes must be visible to the pass-2
    // fragment samples, and the set-3 descriptors declare SHADER_READ_ONLY, so
    // this barrier both orders the accesses and performs the layout change.
    // It is recorded OUTSIDE any rendering scope: a pipeline barrier inside
    // vkCmdBeginRendering/vkCmdEndRendering is illegal without
    // dynamicRenderingLocalRead (VUID-vkCmdPipelineBarrier2-None-09554).
    for (auto& target : hitRecordTargets_[fi]) {
        RendererUtils::transitionImageLayout(
            cmd, target.image,
            VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
            VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
            VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
            VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT);
    }
    // Publish the traversal pass's per-pixel visibility state to the shading
    // pass. The trace initialises/updates the map with fragment storage writes;
    // shading reads and updates the same pixel with atomic operations.
    {
        VkMemoryBarrier2 visibilityBarrier{};
        visibilityBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        visibilityBarrier.srcStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        visibilityBarrier.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        visibilityBarrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        visibilityBarrier.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT |
                                          VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        VkDependencyInfo visibilityDep{};
        visibilityDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        visibilityDep.memoryBarrierCount = 1;
        visibilityDep.pMemoryBarriers = &visibilityBarrier;
        vkCmdPipelineBarrier2(cmd, &visibilityDep);
    }

    // Depth handoff. Scope A owns the depth clear and the gl_FragDepth writes
    // (late fragment tests); the shading scope's sky, droplets and debug
    // overlays depth-test against that depth, and the water/composite passes
    // sample it later. Both scopes keep the depth in
    // DEPTH_STENCIL_ATTACHMENT_OPTIMAL, so only the memory dependency is
    // required here - no layout transition.
    {
        VkMemoryBarrier2 depthBarrier{};
        depthBarrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2;
        depthBarrier.srcStageMask = VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        depthBarrier.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        depthBarrier.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT |
                                    VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        depthBarrier.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                     VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        VkDependencyInfo depthDep{};
        depthDep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        depthDep.memoryBarrierCount = 1;
        depthDep.pMemoryBarriers = &depthBarrier;
        vkCmdPipelineBarrier2(cmd, &depthDep);
    }
    return true;
}

bool OctreeRaymarchRenderer::ensureVirtualDebugPipeline(VulkanApp* app) {
    if (virtualDebugPipeline_ != VK_NULL_HANDLE) return true;
    if (virtualDebugPipelineAttempted_ || !app || shadingLayout_ == VK_NULL_HANDLE)
        return false;
    virtualDebugPipelineAttempted_ = true;
    const char* vertPath = "shaders/renderer/Fullscreen.vert.spv";
    const char* fragPath =
        "shaders/renderer/octree/OctreeRaymarchVirtualDebug.frag.spv";
    ShaderStage vertStage(app->getOrCreateShaderModule(vertPath),
                          VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage fragStage(app->getOrCreateShaderModule(fragPath),
                          VK_SHADER_STAGE_FRAGMENT_BIT);
    if (vertStage.info.module == VK_NULL_HANDLE ||
        fragStage.info.module == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] missing "
                  << (vertStage.info.module == VK_NULL_HANDLE ? vertPath : fragPath)
                  << "; SVSO debug views unavailable." << std::endl;
        return false;
    }
    const VkFormat colorFormat = app->getSwapchainImageFormat();
    const RendererUtils::FullscreenPipelineOpts opts =
        shadePipelineOpts(colorFormat, shadeDepthReject_);
    const auto start = std::chrono::steady_clock::now();
    try {
        virtualDebugPipeline_ = RendererUtils::buildFullscreenPipeline(
            app->getDevice(), app, colorFormat, VK_FORMAT_D32_SFLOAT,
            shadingLayout_, { vertStage.info, fragStage.info }, opts,
            "OctreeRaymarchRenderer: SVSO debug display");
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] SVSO debug display pipeline "
                     "failed (" << e.what() << ")" << std::endl;
        virtualDebugPipeline_ = VK_NULL_HANDLE;
    }
    vertStage.info.module = VK_NULL_HANDLE;
    fragStage.info.module = VK_NULL_HANDLE;
    if (virtualDebugPipeline_ != VK_NULL_HANDLE) {
        std::cout << "[OctreeRaymarchRenderer] SVSO debug display pipeline="
                  << virtualDebugPipeline_ << " (compiled in "
                  << elapsedMs(start) << " ms)" << std::endl;
    }
    return virtualDebugPipeline_ != VK_NULL_HANDLE;
}

void OctreeRaymarchRenderer::setPrimaryView(
        const glm::mat4& viewProjection, const glm::vec3& viewPosition,
        bool displacementEnabled, bool tessellationEnabled,
        float displacementMaxBound, bool snowActive, float snowHeightBound) {
    primaryViewProjection_ = viewProjection;
    primaryViewPosition_ = viewPosition;
    primaryViewValid_ = true;
    primaryDisplacementEnabled_ = displacementEnabled;
    primaryTessellationEnabled_ = tessellationEnabled;
    primaryDisplacementMaxBound_ = displacementMaxBound;
    primarySnowActive_ = snowActive;
    primarySnowHeightBound_ = snowHeightBound;
}

void OctreeRaymarchRenderer::computePrimaryVisibility(
        const SharedRevision& rev, uint32_t& mask, bool& skyClear) const {
    mask = 0xFFFFFFFFu;
    skyClear = false;
    const bool useMask =
        (exactOptFlags_ & kFlagsPrimaryFrustumMask) != 0u;
    const bool useSky = (exactOptFlags_ & kFlagsPrimarySkyClear) != 0u;
    if (!primaryViewValid_ || rev.rootBounds.empty() || (!useMask && !useSky))
        return;
    const uint32_t count = std::min<uint32_t>(
        std::min<uint32_t>(rev.rootCount, visibleRootCount_),
        static_cast<uint32_t>(std::min<size_t>(
            rev.rootBounds.size(), static_cast<size_t>(SHADER_MAX_ROOTS))));
    uint32_t outMask = 0u;
    bool allAbove = true;
    for (uint32_t r = 0u; r < count; ++r) {
        if ((hiddenRootMask_ & (1u << r)) != 0u) continue;
        const RootBounds& b = rev.rootBounds[r];
        if (!(b.cubeMinSize.w > 0.0f)) {
            // Missing node cube: keep the root conservatively.
            if (useMask) outMask |= (1u << r);
            if (useSky) allAbove = false;
            continue;
        }
        float bound = 0.0f;
        const bool displacedSolid =
            (primaryDisplacementEnabled_ || primaryTessellationEnabled_) &&
            b.kind != 1u;
        if (displacedSolid)
            bound += std::max(primaryDisplacementMaxBound_, 0.0f);
        if (b.kind != 1u && primarySnowActive_)
            bound += std::max(primarySnowHeightBound_, 0.0f);
        const glm::vec3 bnd(bound);
        const glm::vec3 mn = glm::max(glm::vec3(b.surfaceMin) - bnd,
                                      glm::vec3(b.cubeMinSize));
        const glm::vec3 mx = glm::min(glm::vec3(b.surfaceMax) + bnd,
            glm::vec3(b.cubeMinSize) + glm::vec3(b.cubeMinSize.w));
        bool inside = true;
        if (useMask) {
            // Conservative homogeneous AABB-vs-frustum test. The box is
            // rejected only when all eight corners satisfy one outward clip
            // plane inequality with a small relative margin.
            bool allOutside = false;
            // Side/top/bottom clip planes and the behind-camera w plane. The
            // depth-plane range depends on the GLM depth convention; omitting
            // near/far keeps this conservative for either projection while
            // still culling off-screen and behind-camera roots.
            float minPlane[5] = {
                std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity(),
                std::numeric_limits<float>::infinity()};
            for (int c = 0; c < 8; ++c) {
                const glm::vec3 corner((c & 1) ? mx.x : mn.x,
                                       (c & 2) ? mx.y : mn.y,
                                       (c & 4) ? mx.z : mn.z);
                const glm::vec4 p =
                    primaryViewProjection_ * glm::vec4(corner, 1.0f);
                const float scale =
                    std::max(1.0f, std::fabs(p.w));
                const float vals[5] = {
                    (p.x - p.w) / scale, (-p.x - p.w) / scale,
                    (p.y - p.w) / scale, (-p.y - p.w) / scale,
                    (-p.w) / scale};
                for (int k = 0; k < 5; ++k)
                    minPlane[k] = std::min(minPlane[k], vals[k]);
            }
            for (int k = 0; k < 5; ++k) {
                if (minPlane[k] > 1.0e-4f) { allOutside = true; break; }
            }
            inside = !allOutside;
            if (inside) outMask |= (1u << r);
        }
        if (useSky && (!useMask || inside) &&
            !(primaryViewPosition_.y > mx.y)) {
            allAbove = false;
        }
    }
    if (useMask) mask = outMask;
    skyClear = useSky && allAbove;
}

OctreeRaymarchRenderer::PushConstants
OctreeRaymarchRenderer::buildPushConstants(const SharedRevision& rev,
                                           uint32_t width, uint32_t height,
                                           uint32_t extraFlags,
                                           uint32_t primaryMask) const {
    PushConstants pc{};
    pc.viewport = glm::vec4(static_cast<float>(width),
                            static_cast<float>(height), 0.0f, 0.0f);
    pc.rootCount = std::min(rev.rootCount, visibleRootCount_);
    pc.tableVersion = static_cast<uint32_t>(rev.version);
    pc.nodeCount = rev.nodeCount;
    pc.flags = (exactOptFlags_ & ~(kFlagsWaterDistanceCaps |
                                   kFlagsPrimarySkyClear)) |
               (waterDistanceCaps_ ? kFlagsWaterDistanceCaps : 0u) |
               extraFlags;
    pc.hiddenRootMask = hiddenRootMask_;
    pc.primarySteps = primarySteps_;
    pc.opacityThreshold = opacityThreshold_;
    pc.visibilityFlags = (visibilityEnabled_ ? kVisibilityFlagEnabled : 0u) |
                         (visibilityStats_ ? kVisibilityFlagStats : 0u);
    pc.opacityLayers = opacityLayers_;
    pc.visibilityWeightEpsilon = visibilityWeightEpsilon_;
    pc.transportFlags = transportFlags_;
    pc.transportMediumSteps = transportMediumSteps_;
    pc.transportContributionEpsilon = transportContributionEpsilon_;
    pc.primaryRootMask = primaryMask;
    pc.virtualFlags = 0u;
    pc.virtualMaxDepth = virtualMaxDepth_;
    pc.virtualMaxNodes = virtualMaxNodes_;
    pc.virtualMinCellSize = virtualMinCellSize_;
    pc.virtualStrategy = virtualStrategy_;
    pc.virtualTableRevHi = static_cast<uint32_t>(rev.version >> 32u);
    pc.virtualMaterialRevLo =
        static_cast<uint32_t>(virtualMaterialRevision_ & 0xFFFFFFFFull);
    pc.virtualMaterialRevHi =
        static_cast<uint32_t>(virtualMaterialRevision_ >> 32u);
    return pc;
}

void OctreeRaymarchRenderer::recordShadeDraw(
        bool waterPipeline, VkCommandBuffer cmd, VulkanApp* app,
        uint32_t frameIndex, uint32_t width, uint32_t height,
        VkDescriptorSet mainSet, VkDescriptorSet brushSet) {
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0)
        return;
    // Experimental SVSO diagnostic views are displayed once by a tiny
    // passthrough pipeline over the hit record, leaving the normal shading
    // modules independent of the experiment. WaterShade is a no-op there.
    if (isVirtualSdfDebugMode(currentDebugMode_)) {
        if (waterPipeline) return;
        if (shadingLayout_ == VK_NULL_HANDLE ||
            hitRecordSets_[fi] == VK_NULL_HANDLE || slotRevision_[fi] < 0 ||
            static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
            return;
        if (!ensureVirtualDebugPipeline(app)) return;
        // The passthrough shader statically reads only set 3; leave sets 0..2
        // unbound.
        PushConstants pc{};
        pc.viewport = glm::vec4(static_cast<float>(width),
                                static_cast<float>(height), 0.0f, 0.0f);
        recordFullscreenDraw(cmd, width, height, virtualDebugPipeline_,
                             shadingLayout_, 3, 1, &hitRecordSets_[fi], pc,
                             kBasePushSize, shadeDepthReject_);
        return;
    }
    if (mainSet == VK_NULL_HANDLE) return;
    if (!waterPipeline && brushSet == VK_NULL_HANDLE) return;
    if (waterPipeline && !waterRootsPresent_) return;
    const uint32_t shadeVariant = activeShadeVariant_;
    if (waterPipeline && shadeVariant < kShaderVariantCount &&
        waterShadingPipeline_[shadeVariant] == VK_NULL_HANDLE &&
        waterShadingPipeline_[kShaderVariantFlat] == VK_NULL_HANDLE) {
        waterShadingPipeline_[kShaderVariantFlat] = createWaterShadePipeline(
            app, shadingLayout_, app->getSwapchainImageFormat(),
            kShaderVariantFlat, true, shadeDepthReject_);
    }
    const VkPipeline waterPipe =
        shadeVariant < kShaderVariantCount &&
                waterShadingPipeline_[shadeVariant] != VK_NULL_HANDLE
            ? waterShadingPipeline_[shadeVariant]
            : waterShadingPipeline_[kShaderVariantFlat];
    if (shadeVariant >= kShaderVariantCount ||
        shadingPipeline_[shadeVariant] == VK_NULL_HANDLE ||
        (waterPipeline && waterPipe == VK_NULL_HANDLE) ||
        shadingLayout_ == VK_NULL_HANDLE ||
        hitRecordSets_[fi] == VK_NULL_HANDLE || sets_[fi] == VK_NULL_HANDLE ||
        slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
        return;
    const SharedRevision& rev = revisions_[slotRevision_[fi]];
    // Shading rays never use the primary-camera frustum mask; mask all roots.
    const PushConstants pc = buildPushConstants(rev, width, height, 0u,
                                                0xFFFFFFFFu);
    VkPipeline compactFlatPipe = VK_NULL_HANDLE;
    if (!waterPipeline && shadeVariant == kShaderVariantFlat) {
        if (vehicleCompactFlatShaderRequested_.load(
                std::memory_order_acquire)) {
            if (vehicleCompactFlatShadingPipeline_ == VK_NULL_HANDLE &&
                !vehicleCompactFlatShaderAttempted_) {
                vehicleCompactFlatShaderAttempted_ = true;
                vehicleCompactFlatShadingPipeline_ = createSolidShadePipeline(
                    app, shadingLayout_, app->getSwapchainImageFormat(),
                    kShaderVariantFlat, true, shadeDepthReject_,
                    kVehicleCompactFlatShadePath, ", compact-vehicle");
                if (vehicleCompactFlatShadingPipeline_ != VK_NULL_HANDLE) {
                    std::cout << "[OctreeRaymarchRenderer] vehicle compact flat "
                                 "shading pipeline active (module="
                              << kVehicleCompactFlatShadePath << ")"
                              << std::endl;
                } else {
                    std::cerr << "[OctreeRaymarchRenderer] vehicle compact flat "
                                 "shading pipeline unavailable; using standard "
                                 "flat module" << std::endl;
                }
            }
            compactFlatPipe = vehicleCompactFlatShadingPipeline_;
        } else if (characterCompactFlatShaderRequested_.load(
                       std::memory_order_acquire) &&
                   !flatCharacterCompactActive_) {
            if (characterCompactFlatShadingPipeline_ == VK_NULL_HANDLE &&
                !characterCompactFlatShaderAttempted_) {
                characterCompactFlatShaderAttempted_ = true;
                characterCompactFlatShadingPipeline_ = createSolidShadePipeline(
                    app, shadingLayout_, app->getSwapchainImageFormat(),
                    kShaderVariantFlat, true, shadeDepthReject_,
                    kCharacterCompactFlatShadePath, ", compact-character");
                if (characterCompactFlatShadingPipeline_ != VK_NULL_HANDLE) {
                    std::cout << "[OctreeRaymarchRenderer] character compact "
                                 "flat shading pipeline active (module="
                              << kCharacterCompactFlatShadePath << ")"
                              << std::endl;
                } else {
                    std::cerr << "[OctreeRaymarchRenderer] character compact "
                                 "flat shading pipeline unavailable; using "
                                 "standard flat module" << std::endl;
                }
            }
            compactFlatPipe = characterCompactFlatShadingPipeline_;
        }
    }
    const VkPipeline pipeline = waterPipeline
        ? waterPipe
        : (compactFlatPipe != VK_NULL_HANDLE ? compactFlatPipe
                                             : shadingPipeline_[shadeVariant]);
    if (waterPipeline) {
        // Water shade statically ignores set 1; bind set 0 and the set 2/3 tail.
        VkDescriptorSet bindSets[3] = { mainSet, sets_[fi],
                                        hitRecordSets_[fi] };
        recordFullscreenDraw(cmd, width, height, pipeline, shadingLayout_, 0, 1,
                             bindSets, pc, kBasePushSize, shadeDepthReject_,
                             2, 2, &bindSets[1]);
    } else {
        VkDescriptorSet bindSets[4] = { mainSet, brushSet, sets_[fi],
                                        hitRecordSets_[fi] };
        recordFullscreenDraw(cmd, width, height, pipeline, shadingLayout_, 0, 4,
                             bindSets, pc, kBasePushSize, shadeDepthReject_);
    }
}

void OctreeRaymarchRenderer::drawSolidShading(
        VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
        uint32_t width, uint32_t height, VkDescriptorSet mainSet,
        VkDescriptorSet brushSet) {
    recordShadeDraw(false, cmd, app, frameIndex, width, height, mainSet,
                    brushSet);
}

void OctreeRaymarchRenderer::drawWaterShading(
        VkCommandBuffer cmd, VulkanApp* app, uint32_t frameIndex,
        uint32_t width, uint32_t height, VkDescriptorSet mainSet) {
    recordShadeDraw(true, cmd, app, frameIndex, width, height, mainSet,
                    VK_NULL_HANDLE);
}

void OctreeRaymarchRenderer::drawShading(VkCommandBuffer cmd, VulkanApp* app,
                                        uint32_t frameIndex, uint32_t width,
                                        uint32_t height, VkDescriptorSet mainSet,
                                        VkDescriptorSet brushSet) {
    // Virtual-debug views only own the single passthrough draw; recordShadeDraw
    // skips the water call for them.
    drawSolidShading(cmd, app, frameIndex, width, height, mainSet, brushSet);
    drawWaterShading(cmd, app, frameIndex, width, height, mainSet);
}
