// CPU-only tests for the unified pipeline management subsystem.
//
// Covers canonical description hashing/equality, registry deduplication
// (including concurrent requests), shader-module content reuse, descriptor and
// pipeline layout reuse, asynchronous priority compilation, failure handling,
// worker shutdown, scene-aware prewarming, graphics-pipeline-library component
// caching/fallback, persistent cache device separation/corruption recovery and
// optional pipeline binary persistence.
//
// Build/run: scripts/test_pipelines.sh (no Vulkan device or window required).

#include "src/render/gpu/pipeline/AsyncPipelineCompiler.hpp"
#include "src/render/gpu/pipeline/ComputePipelineDesc.hpp"
#include "src/render/gpu/pipeline/DescriptorSetLayoutDesc.hpp"
#include "src/render/gpu/pipeline/DescriptorSetLayoutRegistry.hpp"
#include "src/render/gpu/pipeline/GraphicsPipelineDesc.hpp"
#include "src/render/gpu/pipeline/GraphicsPipelineLibrary.hpp"
#include "src/render/gpu/pipeline/PipelineBinaryCache.hpp"
#include "src/render/gpu/pipeline/PipelineCacheIdentity.hpp"
#include "src/render/gpu/pipeline/PipelineCacheStore.hpp"
#include "src/render/gpu/pipeline/PipelineHash.hpp"
#include "src/render/gpu/pipeline/PipelineLayoutDesc.hpp"
#include "src/render/gpu/pipeline/PipelineLayoutRegistry.hpp"
#include "src/render/gpu/pipeline/PipelineManager.hpp"
#include "src/render/gpu/pipeline/PipelinePrewarmer.hpp"
#include "src/render/gpu/pipeline/PipelineRegistry.hpp"
#include "src/render/gpu/pipeline/ShaderModuleCache.hpp"
#include "src/render/gpu/pipeline/ShaderStageKey.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <unistd.h>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

template <typename T>
T fakeHandle(uintptr_t value) {
    return reinterpret_cast<T>(value);
}

std::vector<char> bytesOf(const char* text) {
    return std::vector<char>(text, text + std::strlen(text));
}

GraphicsPipelineDesc makeGraphicsDesc(const char* fragBytes = "frag-a") {
    GraphicsPipelineDesc desc;
    desc.layoutKey = {1, 2, 3, 4};
    ShaderStageKey vert;
    vert.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vert.entryPoint = "main";
    vert.moduleHash = 0x1111;
    vert.moduleSize = 10;
    ShaderStageKey frag;
    frag.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    frag.entryPoint = "main";
    frag.moduleHash = PipelineHash::fnv1a64(fragBytes, std::strlen(fragBytes));
    frag.moduleSize = static_cast<uint64_t>(std::strlen(fragBytes));
    desc.stages = {vert, frag};
    desc.vertexBindings = {{0, sizeof(float) * 3, VK_VERTEX_INPUT_RATE_VERTEX}};
    desc.vertexAttributes = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}};
    desc.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    desc.dynamicStates = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    desc.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    desc.colorAttachments = {GraphicsPipelineDesc::ColorBlendAttachment{}};
    desc.colorFormats = {VK_FORMAT_B8G8R8A8_UNORM};
    desc.depthFormat = VK_FORMAT_D32_SFLOAT;
    return desc;
}

ComputePipelineDesc makeComputeDesc(const char* bytes = "compute-a") {
    ComputePipelineDesc desc;
    desc.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    desc.stage.entryPoint = "main";
    desc.stage.moduleHash =
        PipelineHash::fnv1a64(bytes, std::strlen(bytes));
    desc.stage.moduleSize = static_cast<uint64_t>(std::strlen(bytes));
    desc.layoutKey = {9, 9};
    return desc;
}

void testHashAndCanonicalDescriptions() {
    check(PipelineHash::fnv1a64("a", 1) == 0xaf63dc4c8601ec8cull,
          "FNV-1a 64 known vector");
    check(PipelineHash::fnv1a64("a", 1) != PipelineHash::fnv1a64("b", 1),
          "FNV-1a distinguishes bytes");

    GraphicsPipelineDesc a = makeGraphicsDesc();
    GraphicsPipelineDesc b = a;
    check(a == b, "copied description equal");
    check(a.serialize() == b.serialize(), "serialization deterministic");

    // Stage and vertex declaration order must not create distinct keys.
    GraphicsPipelineDesc reordered = a;
    std::swap(reordered.stages[0], reordered.stages[1]);
    std::swap(reordered.dynamicStates[0], reordered.dynamicStates[1]);
    reordered.dynamicStates.push_back(VK_DYNAMIC_STATE_DEPTH_BIAS);
    reordered.dynamicStates.push_back(VK_DYNAMIC_STATE_SCISSOR);
    reordered.vertexBindings.push_back({1, 16, VK_VERTEX_INPUT_RATE_INSTANCE});
    reordered.vertexBindings[0] = {0, sizeof(float) * 3,
                                   VK_VERTEX_INPUT_RATE_VERTEX};
    auto sorted = reordered;
    std::swap(sorted.vertexBindings[0], sorted.vertexBindings[1]);
    std::swap(sorted.vertexBindings[0], sorted.vertexBindings[1]);
    // Rebuild sorted copy explicitly.
    sorted.vertexBindings = {reordered.vertexBindings[2],
                             reordered.vertexBindings[1]};
    GraphicsPipelineDesc reordered2 = a;
    std::swap(reordered2.stages[0], reordered2.stages[1]);
    std::swap(reordered2.dynamicStates[0], reordered2.dynamicStates[1]);
    check(reordered2.serialize() == a.serialize(),
          "stage and dynamic-state order canonicalized");

    GraphicsPipelineDesc changed = a;
    changed.blendConstants[0] = 0.5f;
    check(changed.serialize() != a.serialize(),
          "blend constants affect canonical key");
    changed = a;
    changed.colorFormats.push_back(VK_FORMAT_R32G32B32A32_SFLOAT);
    check(changed.serialize() != a.serialize(),
          "color attachment formats affect canonical key");
    changed = a;
    changed.stages[1].moduleHash ^= 1;
    check(changed.serialize() != a.serialize(),
          "shader stage module content affects canonical key");
    changed = a;
    changed.stages[1].entryPoint = "other";
    check(changed.serialize() != a.serialize(),
          "shader entry point affects canonical key");
    changed = a;
    changed.stages[1].specialization = {1, 2};
    check(changed.serialize() != a.serialize(),
          "specialization data affects canonical key");
    changed = a;
    changed.dynamicStates = {VK_DYNAMIC_STATE_VIEWPORT};
    check(changed.serialize() != a.serialize(),
          "dynamic state list affects canonical key");

    ComputePipelineDesc ca = makeComputeDesc();
    ComputePipelineDesc cb = makeComputeDesc();
    check(ca == cb && ca.serialize() == cb.serialize(),
          "compute description deterministic");
    cb.flags = VK_PIPELINE_CREATE_DISABLE_OPTIMIZATION_BIT;
    check(ca.serialize() != cb.serialize(),
          "compute create flags affect canonical key");

    PipelineLayoutDesc l1;
    l1.setLayouts = {fakeHandle<VkDescriptorSetLayout>(0x100),
                     fakeHandle<VkDescriptorSetLayout>(0x200)};
    l1.setLayoutContentKeys = {{1, 2}, {3, 4}};
    l1.pushConstantRanges = {{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16},
                             {VK_SHADER_STAGE_VERTEX_BIT, 0, 8}};
    PipelineLayoutDesc l2;
    l2.setLayouts = {fakeHandle<VkDescriptorSetLayout>(0x900),
                     fakeHandle<VkDescriptorSetLayout>(0x901)};
    l2.setLayoutContentKeys = {{1, 2}, {3, 4}};
    l2.pushConstantRanges = {{VK_SHADER_STAGE_VERTEX_BIT, 0, 8},
                             {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 16}};
    check(l1.serialize() == l2.serialize(),
          "layout canonical key uses content keys, ignores handles/range order");
    l2.flags = VK_PIPELINE_LAYOUT_CREATE_INDEPENDENT_SETS_BIT_EXT;
    check(l1.serialize() != l2.serialize(),
          "layout create flags affect canonical key");
}

void testShaderModuleCache() {
    std::atomic<int> creates{0};
    std::atomic<int> destroys{0};
    ShaderModuleCache cache(
        [&](const std::vector<char>&) {
            return fakeHandle<VkShaderModule>(
                0x5000 + static_cast<uintptr_t>(creates.fetch_add(1)));
        },
        [&](VkShaderModule) { ++destroys; },
        [&](const std::string& path) {
            if (path == "same-bytes-other-path")
                return bytesOf("spirv-bytes");
            return bytesOf(path.c_str());
        });

    VkShaderModule a = cache.getOrCreate("spirv-bytes");
    VkShaderModule b = cache.getOrCreate("spirv-bytes");
    VkShaderModule c = cache.getOrCreate("same-bytes-other-path");
    check(a != VK_NULL_HANDLE && a == b && b == c,
          "identical SPIR-V content reuses one module across paths");
    check(creates.load() == 1, "shader module created once");
    check(cache.counters().reused >= 2, "shader module reuse counted");

    VkShaderModule d = cache.getOrCreate("different");
    check(d != VK_NULL_HANDLE && d != a, "different content creates module");
    check(creates.load() == 2, "second content created once");

    ShaderModuleCache::Identity identity;
    check(cache.getIdentity(a, identity),
          "identity available for cached module");
    check(identity.contentSize == std::strlen("spirv-bytes") &&
              identity.contentHash ==
                  PipelineHash::fnv1a64("spirv-bytes",
                                        std::strlen("spirv-bytes")),
          "module identity is content hash + size");
    check(!cache.getIdentity(fakeHandle<VkShaderModule>(0x7777), identity),
          "unknown module has no identity");

    // Concurrent by-path requests for the same content must not duplicate.
    ShaderModuleCache concurrent(
        [&](const std::vector<char>&) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            return fakeHandle<VkShaderModule>(
                0x7000 + static_cast<uintptr_t>(creates.fetch_add(1)));
        },
        [&](VkShaderModule) { ++destroys; },
        [&](const std::string&) { return bytesOf("concurrent-bytes"); });
    const int before = creates.load();
    std::vector<VkShaderModule> results(8, VK_NULL_HANDLE);
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
            results[static_cast<size_t>(i)] =
                concurrent.getOrCreate("shader-" + std::to_string(i));
        });
    }
    for (auto& t : threads) t.join();
    check(creates.load() == before + 1,
          "concurrent identical module bytes created once");
    bool same = true;
    for (VkShaderModule m : results)
        if (m != results[0] || m == VK_NULL_HANDLE) same = false;
    check(same, "all concurrent callers receive the same module");

    const int liveModules = 2 + 1; // a,d in first cache; one in concurrent
    cache.destroyAll();
    concurrent.destroyAll();
    check(destroys.load() == liveModules,
          "destroyAll destroys each live module exactly once");
}

void testDescriptorAndPipelineLayoutRegistries() {
    int dslCreates = 0;
    int dslDestroys = 0;
    DescriptorSetLayoutRegistry dsls(
        [&](const DescriptorSetLayoutDesc&) {
            return fakeHandle<VkDescriptorSetLayout>(
                0x8000 + static_cast<uintptr_t>(dslCreates++));
        },
        [&](VkDescriptorSetLayout) { ++dslDestroys; });

    DescriptorSetLayoutDesc desc;
    desc.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
    desc.bindings = {{1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1,
                      VK_SHADER_STAGE_COMPUTE_BIT, {}, 1},
                     {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1,
                      VK_SHADER_STAGE_VERTEX_BIT, {}, 0}};
    DescriptorSetLayoutDesc swapped = desc;
    std::swap(swapped.bindings[0], swapped.bindings[1]);
    VkDescriptorSetLayout l1 = dsls.getOrCreate(desc);
    VkDescriptorSetLayout l2 = dsls.getOrCreate(swapped);
    check(l1 != VK_NULL_HANDLE && l1 == l2,
          "descriptor bindings order canonicalized");
    check(dslCreates == 1, "one descriptor set layout created");
    DescriptorSetLayoutDesc flagged = desc;
    flagged.bindings[0].bindingFlags = 0;
    flagged.flags = 0;
    VkDescriptorSetLayout l3 = dsls.getOrCreate(flagged);
    check(l3 != VK_NULL_HANDLE && l3 != l1,
          "descriptor layout flags/stage bindings distinguish layouts");
    check(dslCreates == 2, "two distinct descriptor set layouts");

    std::vector<uint8_t> key;
    check(dsls.getKey(l1, key) && key == desc.serialize(),
          "descriptor layout canonical key query");
    check(dsls.release(l1) == false, "release keeps shared layout alive");
    check(dslDestroys == 0, "shared descriptor layout not destroyed early");
    check(dsls.release(l2) == true, "last release destroys descriptor layout");
    check(dslDestroys == 1, "descriptor layout destroy counted");
    dsls.release(l3);
    check(dslDestroys == 2, "second descriptor layout destroyed");

    int plCreates = 0;
    int plDestroys = 0;
    PipelineLayoutRegistry layouts(
        [&](const PipelineLayoutDesc&) {
            return fakeHandle<VkPipelineLayout>(
                0x9000 + static_cast<uintptr_t>(plCreates++));
        },
        [&](VkPipelineLayout) { ++plDestroys; });
    PipelineLayoutDesc pl;
    pl.setLayouts = {fakeHandle<VkDescriptorSetLayout>(0x11)};
    pl.setLayoutContentKeys = {{7, 8}};
    pl.pushConstantRanges = {{VK_SHADER_STAGE_FRAGMENT_BIT, 0, 32}};
    VkPipelineLayout p1 = layouts.getOrCreate(pl);
    VkPipelineLayout p2 = layouts.getOrCreate(pl);
    check(p1 != VK_NULL_HANDLE && p1 == p2,
          "identical pipeline layouts shared");
    check(plCreates == 1, "one pipeline layout created");
    PipelineLayoutDesc plDifferentHandle = pl;
    plDifferentHandle.setLayouts = {fakeHandle<VkDescriptorSetLayout>(0x22)};
    check(layouts.getOrCreate(plDifferentHandle) == p1,
          "pipeline layout keyed by descriptor content not handle address");
    check(layouts.getKey(p1, key) && key == pl.serialize(),
          "pipeline layout canonical key query");
    check(layouts.release(p1) == false && layouts.release(p2) == false &&
              layouts.release(p1) == true,
          "pipeline layout reference count");
    check(plCreates == 1 && plDestroys == 1,
          "pipeline layout destroyed on last reference");
}

void testPipelineRegistryDedupAndFailure() {
    std::atomic<int> destroys{0};
    PipelineRegistry registry(
        [&](VkPipeline) { ++destroys; }, 4);

    GraphicsPipelineDesc desc = makeGraphicsDesc();
    std::atomic<int> compiles{0};
    auto creator = [&](VkPipeline* out) -> VkResult {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        *out = fakeHandle<VkPipeline>(
            0xa000 + static_cast<uintptr_t>(compiles.fetch_add(1)));
        return VK_SUCCESS;
    };

    std::vector<VkPipeline> results(8, VK_NULL_HANDLE);
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i) {
        threads.emplace_back([&, i] {
            results[static_cast<size_t>(i)] =
                registry.getOrCreateGraphics(desc, creator, "dedupe");
        });
    }
    for (auto& t : threads) t.join();
    VkPipeline first = VK_NULL_HANDLE;
    bool allSame = true;
    for (VkPipeline p : results) {
        if (p == VK_NULL_HANDLE) allSame = false;
        if (first == VK_NULL_HANDLE) first = p;
        if (p != first) allSame = false;
    }
    check(compiles.load() == 1, "concurrent identical requests compile once");
    check(allSame, "all concurrent requesters receive same pipeline");
    check(registry.counters().totalRequests == 8 &&
              registry.counters().graphicsRequests == 8,
          "request counters include every request");
    check(registry.counters().uniquePipelines == 1 &&
              registry.counters().graphicsUnique == 1,
          "unique pipeline counted once");
    check(registry.counters().deduplicatedRequests == 7,
          "deduplicated request count");
    check(registry.findGraphics(desc) == first,
          "findGraphics returns published pipeline");
    check(registry.graphicsState(desc) == PipelineState::Ready,
          "pipeline state Ready");

    // Compute descriptions deduplicate independently.
    ComputePipelineDesc cdesc = makeComputeDesc();
    VkPipeline c1 = registry.getOrCreateCompute(cdesc, creator, "compute");
    VkPipeline c2 = registry.getOrCreateCompute(cdesc, creator, "compute");
    check(c1 != VK_NULL_HANDLE && c1 == c2 && compiles.load() == 2,
          "compute pipeline deduplicated");
    check(registry.counters().computeUnique == 1 &&
              registry.counters().computeDeduplicated == 1,
          "compute counters");
    check(registry.counters().activeCompileSlots == 0,
          "compile credit released after creation");

    check(registry.release(first) == false && destroys.load() == 0,
          "shared pipeline not destroyed while refs remain");
    for (int i = 0; i < 6; ++i) registry.release(first);
    // 1 initial ref + 7 dedup refs = 8 total; 7 releases done (1 + 6).
    check(registry.release(first) == true, "last release destroys pipeline");
    check(destroys.load() == 1, "pipeline destroy callback invoked once");
    check(registry.liveCount() == 1, "compute pipeline still live");

    // Failure handling: no partial publication, error reported, retry works.
    GraphicsPipelineDesc badDesc = makeGraphicsDesc("frag-bad");
    std::string error;
    VkPipeline failed = registry.getOrCreateGraphics(
        badDesc,
        [](VkPipeline*) -> VkResult {
            return VK_ERROR_INITIALIZATION_FAILED;
        },
        "failing", &error);
    check(failed == VK_NULL_HANDLE, "failed creation returns null");
    check(!error.empty(), "failed creation reports error");
    check(registry.graphicsState(badDesc) == PipelineState::Failed,
          "failed pipeline state Failed");
    check(registry.findGraphics(badDesc) == VK_NULL_HANDLE,
          "failed pipeline is not published");
    check(registry.counters().creationFailures == 1 &&
              registry.counters().uniquePipelines == 2,
          "failure counted and not registered as unique");
    std::string retryError;
    VkPipeline retried = registry.getOrCreateGraphics(
        badDesc,
        [](VkPipeline* out) -> VkResult {
            *out = fakeHandle<VkPipeline>(0xbeef);
            return VK_SUCCESS;
        },
        "retry", &retryError);
    check(retried != VK_NULL_HANDLE && retryError.empty(),
          "retry after failure can succeed");
    check(registry.graphicsState(badDesc) == PipelineState::Ready,
          "retried pipeline state Ready");

    // Exception from creator behaves as failure.
    GraphicsPipelineDesc exceptionDesc = makeGraphicsDesc("frag-exc");
    VkPipeline exc = registry.getOrCreateGraphics(
        exceptionDesc,
        [](VkPipeline*) -> VkResult {
            throw std::runtime_error("driver exploded");
        },
        "exception");
    check(exc == VK_NULL_HANDLE &&
              registry.graphicsState(exceptionDesc) == PipelineState::Failed,
          "creator exception handled as failure");

    registry.destroyAll();
    check(registry.liveCount() == 0, "destroyAll clears live pipelines");
}

void testAsyncCompiler() {
    AsyncPipelineCompiler compiler(1);
    std::mutex mutex;
    std::condition_variable cv;
    bool releaseFirst = false;
    bool firstStarted = false;
    std::vector<int> order;

    bool ok = compiler.enqueue(
        "first", PipelinePriority::High, [&]() {
            std::unique_lock<std::mutex> lock(mutex);
            firstStarted = true;
            cv.notify_all();
            cv.wait(lock, [&] { return releaseFirst; });
            order.push_back(0);
            return true;
        });
    check(ok, "enqueue first job");
    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return firstStarted; });
    }
    check(!compiler.enqueue("first", PipelinePriority::High,
                            [] { return true; }),
          "duplicate queued key suppressed");
    compiler.enqueue("low", PipelinePriority::Low, [&] {
        std::lock_guard<std::mutex> lock(mutex);
        order.push_back(3);
        return true;
    });
    compiler.enqueue("medium", PipelinePriority::Medium, [&] {
        std::lock_guard<std::mutex> lock(mutex);
        order.push_back(2);
        return true;
    });
    compiler.enqueue("high", PipelinePriority::High, [&] {
        std::lock_guard<std::mutex> lock(mutex);
        order.push_back(1);
        return true;
    });
    compiler.enqueue("cancel-me", PipelinePriority::High,
                     [] { return true; });
    check(compiler.cancel("cancel-me"), "cancel queued job");
    check(compiler.queueSize() >= 3, "queued jobs accounted");
    {
        std::lock_guard<std::mutex> lock(mutex);
        releaseFirst = true;
    }
    cv.notify_all();
    compiler.waitIdle();
    check(order == (std::vector<int>{0, 1, 2, 3}),
          "priority order high > medium > low");
    check(compiler.state("cancel-me") == PipelineState::NotRequested,
          "cancelled job not run");
    check(compiler.counters().cancelled == 1, "cancellation counted");
    check(compiler.counters().completed == 4, "completed job count");
    check(compiler.isReady("high") && !compiler.isReady("cancel-me"),
          "ready state query");
    check(!compiler.enqueue("high", PipelinePriority::High,
                            [] { return true; }),
          "completed key request suppressed");

    bool failedOk = compiler.enqueue("fail", PipelinePriority::Medium,
                                     [] { return false; });
    check(failedOk && !compiler.waitFor("fail"), "failed job waits false");
    check(compiler.state("fail") == PipelineState::Failed,
          "failed job state Failed");
    check(compiler.waitFor("missing") == false,
          "waitFor missing key returns false");
    check(compiler.enqueue("fail", PipelinePriority::Medium,
                           [] { return true; }),
          "failed key may be retried");

    // Shutdown joins workers and does not hang waiters on queued tasks.
    check(compiler.enqueue("blocked", PipelinePriority::Low,
                           [] {
                               std::this_thread::sleep_for(
                                   std::chrono::milliseconds(10));
                               return true;
                           }),
          "enqueue before shutdown");
    compiler.shutdown();
    check(compiler.queueSize() == 0, "queue empty after shutdown");
    check(!compiler.enqueue("after", PipelinePriority::High,
                            [] { return true; }),
          "enqueue rejected after shutdown");

    // Destructor with pending work must join cleanly.
    {
        AsyncPipelineCompiler scoped(2);
        scoped.enqueue("a", PipelinePriority::High,
                       [] { return true; });
        scoped.enqueue("b", PipelinePriority::Low,
                       [] { return true; });
    }
    check(true, "compiler destructor joins workers");
}

void testPrewarmerSceneSwitching() {
    AsyncPipelineCompiler compiler(1);
    PipelinePrewarmer prewarmer(compiler);
    std::mutex mutex;
    std::condition_variable cv;
    bool blockWorker = true;
    bool workerStarted = false;
    int eA = 0, eB = 0, shared = 0, stale = 0, optionalB = 0;

    auto blockingJob = [&](int* counter, bool block) {
        return [&, counter, block]() {
            if (block) {
                std::unique_lock<std::mutex> lock(mutex);
                workerStarted = true;
                cv.notify_all();
                cv.wait(lock, [&] { return !blockWorker; });
            }
            ++(*counter);
            return true;
        };
    };

    // Scene A: essential blocks the single worker; optional/stale queued.
    prewarmer.declareScene(
        "A", {{"a-essential", PipelinePriority::High, true,
               blockingJob(&eA, true)},
              {"a-stale", PipelinePriority::Low, false,
               blockingJob(&stale, false)},
              {"shared", PipelinePriority::Low, false,
               blockingJob(&shared, false)}});
    check(prewarmer.activateScene("A", false), "activate A without waiting");
    {
        std::unique_lock<std::mutex> lock(mutex);
        cv.wait(lock, [&] { return workerStarted; });
    }
    check(prewarmer.isActive("A") && prewarmer.activeScene() == "A",
          "active scene tracked");

    // Scene B does not need a-stale: switch while worker is blocked; stale
    // queued work is cancelled, shared is deduplicated and essential queued.
    prewarmer.declareScene(
        "B", {{"b-essential", PipelinePriority::High, true,
               blockingJob(&eB, false)},
              {"shared", PipelinePriority::Low, false,
               blockingJob(&shared, false)},
              {"b-optional", PipelinePriority::Low, false,
               blockingJob(&optionalB, false)}});
    check(prewarmer.activateScene("B", false), "activate B without waiting");
    {
        std::lock_guard<std::mutex> lock(mutex);
        blockWorker = false;
    }
    cv.notify_all();
    compiler.waitIdle();
    prewarmer.activateScene("B", true); // waits; B jobs already ready
    check(eA == 1 && eB == 1, "both essential pipelines compiled");
    check(stale == 0, "stale queued optional cancelled across scene switch");
    check(shared == 1, "shared pipeline compiled once across scenes");
    check(optionalB == 1, "new scene optional compiled");
    check(prewarmer.counters().cancelled >= 1,
          "prewarmer cancellation counted");
    check(prewarmer.counters().queued >= 4, "prewarmer queued count");
    check(prewarmer.counters().reused >= 1,
          "prewarmer reused already-ready requirement");
    check(prewarmer.counters().sceneSwitches >= 2,
          "scene switch counted");
    prewarmer.clearScene("A");
    check(!prewarmer.activateScene("A", true),
          "cleared scene activation returns false");
}

void testGraphicsPipelineLibrary() {
    GraphicsPipelineDesc desc = makeGraphicsDesc();
    check(GraphicsPipelineLibrary::componentKey(
              desc, GraphicsPipelineLibrary::kVertexInputInterface) ==
              GraphicsPipelineLibrary::componentKey(
                  desc, GraphicsPipelineLibrary::kVertexInputInterface),
          "component key deterministic");
    GraphicsPipelineDesc other = desc;
    other.stages[1].moduleHash ^= 0x55;
    check(GraphicsPipelineLibrary::componentKey(
              desc, GraphicsPipelineLibrary::kVertexInputInterface) ==
              GraphicsPipelineLibrary::componentKey(
                  other, GraphicsPipelineLibrary::kVertexInputInterface),
          "fragment change does not alter vertex-input component key");
    check(GraphicsPipelineLibrary::componentKey(
              desc, GraphicsPipelineLibrary::kPreRasterizationShaders) ==
              GraphicsPipelineLibrary::componentKey(
                  other,
                  GraphicsPipelineLibrary::kPreRasterizationShaders),
          "fragment change does not alter pre-raster component key");
    check(GraphicsPipelineLibrary::componentKey(
              desc, GraphicsPipelineLibrary::kFragmentShader) !=
              GraphicsPipelineLibrary::componentKey(
                  other, GraphicsPipelineLibrary::kFragmentShader),
          "fragment change alters fragment component key");
    check(GraphicsPipelineLibrary::fullPipelineKey(desc) !=
              GraphicsPipelineLibrary::fullPipelineKey(other),
          "full library key sees fragment change");

    GraphicsPipelineLibrary unavailable(false, true);
    check(!unavailable.supported() && !unavailable.enabled() &&
              !unavailable.shouldUse(),
          "unsupported device disables libraries");
    check(unavailable.getOrCreateComponent(
              GraphicsPipelineLibrary::kVertexInputInterface, {1, 2},
              [] { return fakeHandle<VkPipeline>(0x1); }) == VK_NULL_HANDLE,
          "unsupported libraries fall back (no component created)");

    GraphicsPipelineLibrary disabled(true, false);
    check(disabled.supported() && !disabled.shouldUse(),
          "supported but not enabled keeps conventional path");

    GraphicsPipelineLibrary libs(true, true);
    check(libs.shouldUse(), "supported+enabled enables libraries");
    int creates = 0;
    bool reused = false;
    const auto keyV = GraphicsPipelineLibrary::componentKey(
        desc, GraphicsPipelineLibrary::kVertexInputInterface);
    VkPipeline v1 = libs.getOrCreateComponent(
        GraphicsPipelineLibrary::kVertexInputInterface, keyV,
        [&] { return fakeHandle<VkPipeline>(0x10 + creates++); }, &reused);
    check(v1 != VK_NULL_HANDLE && !reused, "component created first time");
    VkPipeline v2 = libs.getOrCreateComponent(
        GraphicsPipelineLibrary::kVertexInputInterface, keyV,
        [&] { return fakeHandle<VkPipeline>(0x10 + creates++); }, &reused);
    check(v2 == v1 && reused && creates == 1,
          "compatible component reused");
    check(libs.counters().componentsCreated == 1 &&
              libs.counters().componentsReused == 1,
          "library component counters");
    bool linked = false;
    VkPipeline finalPipeline = libs.linkComponents(
        {v1}, [&] { return fakeHandle<VkPipeline>(0x99); }, &linked);
    check(finalPipeline != VK_NULL_HANDLE && linked &&
              libs.counters().linkedPipelines == 1,
          "component libraries link into final pipeline");
    VkPipeline failedLink = libs.linkComponents(
        {v1}, [&] { return VK_NULL_HANDLE; }, &linked);
    check(failedLink == VK_NULL_HANDLE && !linked &&
              libs.counters().linkFailures == 1,
          "library link failure counted");
    libs.noteFallback();
    check(libs.counters().fallbacks == 1, "fallback counter");
    int destroyed = 0;
    libs.destroyAll([&](VkPipeline) { ++destroyed; });
    check(destroyed == 1 && libs.componentCount() == 0,
          "library components destroyed once");
}

void testPipelineCacheStore() {
    namespace fs = std::filesystem;
    const std::string dir =
        (fs::temp_directory_path() /
         ("vulk_pipeline_cache_test_" + std::to_string(::getpid())))
            .string();
    fs::remove_all(dir);
    fs::create_directories(dir);

    PipelineCacheIdentity a;
    a.vendorId = 0x1002;
    a.deviceId = 0x1681;
    a.driverVersion = 0x123456;
    a.apiVersion = VK_API_VERSION_1_4;
    a.pipelineCacheUUID.fill(0x11);
    a.deviceUUID.fill(0x22);
    a.driverUUID.fill(0x33);
    a.hasDeviceUUID = true;
    a.hasDriverUUID = true;
    PipelineCacheIdentity b = a;
    b.deviceId = 0x9999;
    PipelineCacheIdentity c = a;
    c.driverVersion += 1;

    check(a != b && a != c, "cache identities distinguish devices/drivers");
    check(a.toString().find("ven_1002-dev_1681") != std::string::npos,
          "cache identity string carries vendor/device");
    check(a.fileName().find("1681") != std::string::npos &&
              a.fileName().find("9999") == std::string::npos,
          "cache filename derives from device identity");

    const std::vector<char> payload = bytesOf("raw-vk-pipeline-cache-data");
    const std::vector<uint8_t> blob =
        PipelineCacheStore::encodeBlob(a, payload);
    std::vector<char> decoded;
    std::string error;
    check(PipelineCacheStore::decodeBlob(blob, a, decoded, &error) &&
              decoded == payload,
          "cache blob round-trips");
    check(!PipelineCacheStore::decodeBlob(blob, b, decoded, &error),
          "cache blob rejected for another device");
    check(!error.empty(), "identity mismatch reports error");

    std::vector<uint8_t> corrupted = blob;
    corrupted.back() ^= 0xff;
    check(!PipelineCacheStore::decodeBlob(corrupted, a, decoded, &error),
          "checksum detects corrupted payload");
    corrupted = blob;
    corrupted[0] = 'X';
    check(!PipelineCacheStore::decodeBlob(corrupted, a, decoded, &error),
          "bad magic rejected");
    std::vector<uint8_t> truncated = blob;
    truncated.resize(blob.size() / 2);
    check(!PipelineCacheStore::decodeBlob(truncated, a, decoded, &error),
          "truncated cache rejected");

    const std::string legacyPath = dir + "/pipeline_cache.bin";
    PipelineCacheStore store(a, dir + "/cache/pipelines", legacyPath);
    std::string saveError;
    check(store.save(payload, &saveError), "cache save succeeds");
    check(fs::exists(store.cacheFilePath()), "device-specific cache file written");
    check(store.cacheFilePath().find("cache/pipelines") != std::string::npos,
          "cache file lives under cache/pipelines");
    check(fs::exists(legacyPath), "legacy cache mirror written");
    check(fs::exists(legacyPath) &&
              !fs::exists(legacyPath + ".tmp"),
          "atomic save leaves no temp file");

    auto loaded = store.load();
    check(loaded.found && loaded.valid && !loaded.loadedLegacy &&
              loaded.data == payload,
          "saved cache loaded with validation");

    // Separate identity must not read another device's file.
    PipelineCacheStore otherStore(b, dir + "/cache/pipelines", "");
    auto otherLoaded = otherStore.load();
    check(!otherLoaded.found && !otherLoaded.valid,
          "device-specific cache separation");

    // Corrupted device-specific cache: found but invalid, no startup crash.
    {
        std::ofstream file(store.cacheFilePath(),
                           std::ios::binary | std::ios::trunc);
        file << "garbage-not-a-cache";
    }
    auto corruptLoaded = store.load();
    check(corruptLoaded.found && !corruptLoaded.valid &&
              !corruptLoaded.error.empty() && corruptLoaded.data.empty(),
          "corrupted cache reported invalid and discarded");

    // Missing device-specific cache falls back to legacy raw data.
    fs::remove(store.cacheFilePath());
    auto legacyLoaded = store.load();
    check(legacyLoaded.found && legacyLoaded.valid && legacyLoaded.loadedLegacy &&
              legacyLoaded.data == payload,
          "legacy cache fallback loads");

    // save() validates non-empty input.
    check(!store.save({}, &saveError), "empty cache save rejected");
    fs::remove_all(dir);
}

void testPipelineBinaryCache() {
    namespace fs = std::filesystem;
    const std::string dir =
        (fs::temp_directory_path() /
         ("vulk_pipeline_binary_test_" + std::to_string(::getpid())))
            .string();
    fs::remove_all(dir);
    fs::create_directories(dir);

    PipelineCacheIdentity identity;
    identity.vendorId = 0x1002;
    identity.deviceId = 0x1681;
    identity.pipelineCacheUUID.fill(0x44);

    PipelineBinaryCache unavailable;
    check(!unavailable.available(), "default binary cache unavailable");
    PipelineBinaryCache::Blob extracted;
    check(!unavailable.extract(VK_NULL_HANDLE, extracted),
          "unavailable binary cache does not extract");
    PipelineBinaryCache::Blob dummy;
    std::vector<VkPipelineBinaryKHR> restored;
    check(!unavailable.restore(dummy, restored),
          "unavailable binary cache does not restore");

    PipelineBinaryCache cache(VK_NULL_HANDLE, identity, true, dir);
    check(!cache.available(),
          "missing Vulkan entry points disable binary cache gracefully");
    PipelineBinaryCache::Blob blob;
    blob.key = {1, 2, 3, 4};
    blob.data = {9, 8, 7, 6, 5};
    check(cache.store("graphics:abc", blob), "binary blob store");
    PipelineBinaryCache::Blob loaded;
    check(cache.load("graphics:abc", loaded) && loaded.key == blob.key &&
              loaded.data == blob.data,
          "binary blob load roundtrip");
    check(!cache.load("graphics:missing", loaded),
          "missing binary blob reported");

    // Corrupt stored binary data.
    {
        std::ofstream file(cache.filePath("graphics:abc"),
                           std::ios::binary | std::ios::trunc);
        file << "corrupt";
    }
    check(!cache.load("graphics:abc", loaded),
          "corrupt binary blob rejected");

    check(!cache.store("graphics:abc", PipelineBinaryCache::Blob{}),
          "empty binary blob rejected");
    fs::remove_all(dir);
}

void testPipelineManager() {
    int shaderCreates = 0;
    int shaderDestroys = 0;
    int dslCreates = 0;
    int plCreates = 0;
    int pipelineCreates = 0;
    int pipelineDestroys = 0;

    PipelineManager::Hooks hooks;
    hooks.createShaderModule = [&](const std::vector<char>&) {
        return fakeHandle<VkShaderModule>(
            0x1000 + static_cast<uintptr_t>(shaderCreates++));
    };
    hooks.destroyShaderModule = [&](VkShaderModule) { ++shaderDestroys; };
    hooks.readShaderFile = [](const std::string& path) {
        return bytesOf(path.c_str());
    };
    hooks.createDescriptorSetLayout =
        [&](const DescriptorSetLayoutDesc&) {
            return fakeHandle<VkDescriptorSetLayout>(
                0x2000 + static_cast<uintptr_t>(dslCreates++));
        };
    hooks.destroyDescriptorSetLayout = [](VkDescriptorSetLayout) {};
    hooks.createPipelineLayout = [&](const PipelineLayoutDesc&) {
        return fakeHandle<VkPipelineLayout>(
            0x3000 + static_cast<uintptr_t>(plCreates++));
    };
    hooks.destroyPipelineLayout = [](VkPipelineLayout) {};
    hooks.destroyPipeline = [&](VkPipeline) { ++pipelineDestroys; };
    hooks.asyncWorkers = 1;
    hooks.maxConcurrentCompiles = 1;

    PipelineManager manager(std::move(hooks));
    VkShaderModule m1 = manager.getOrCreateShaderModule("shader/foo.spv");
    VkShaderModule m2 = manager.getOrCreateShaderModule("shader/foo.spv");
    check(m1 != VK_NULL_HANDLE && m1 == m2 && shaderCreates == 1,
          "manager shader module reuse");
    VkShaderModule m3 =
        manager.getOrCreateShaderModuleByContent(bytesOf("shader/foo.spv"));
    check(m3 == m1 && shaderCreates == 1,
          "manager content-based shader reuse across API");

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    VkDescriptorSetLayout dsl1 =
        manager.getOrCreateDescriptorSetLayout(&binding, 1);
    VkDescriptorSetLayout dsl2 =
        manager.getOrCreateDescriptorSetLayout(&binding, 1);
    check(dsl1 != VK_NULL_HANDLE && dsl1 == dsl2 && dslCreates == 1,
          "manager descriptor layout reuse");

    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT, 0, 16};
    VkPipelineLayout pl1 = manager.getOrCreatePipelineLayout(
        &dsl1, 1, &range, 1);
    VkPipelineLayout pl2 = manager.getOrCreatePipelineLayout(
        &dsl2, 1, &range, 1);
    check(pl1 != VK_NULL_HANDLE && pl1 == pl2 && plCreates == 1,
          "manager pipeline layout reuse");

    // Stage key includes specialization constants; order-independent.
    VkShaderModule stageModule = m1;
    uint32_t valueA = 7;
    uint32_t valueB = 42;
    VkSpecializationMapEntry entriesA[2] = {{7, sizeof(uint32_t), 0},
                                            {3, sizeof(uint32_t), 4}};
    uint32_t dataA[2] = {valueA, valueB};
    VkSpecializationMapEntry entriesB[2] = {{7, sizeof(uint32_t), 0},
                                            {3, sizeof(uint32_t), 4}};
    VkSpecializationInfo specA{2, entriesA, sizeof(dataA), dataA};
    VkSpecializationInfo specB{2, entriesB, sizeof(dataA), dataA};
    VkPipelineShaderStageCreateInfo stageInfo{};
    stageInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stageInfo.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stageInfo.module = stageModule;
    stageInfo.pName = "main";
    stageInfo.pSpecializationInfo = &specA;
    ShaderStageKey keyA, keyB;
    manager.shaderStageKeyFromCreateInfo(stageInfo, keyA);
    stageInfo.pSpecializationInfo = &specB;
    manager.shaderStageKeyFromCreateInfo(stageInfo, keyB);
    check(keyA == keyB && keyA.moduleHash != 0 && keyA.moduleSize > 0,
          "stage key canonicalizes identical specialization info");
    uint32_t dataDifferent[2] = {valueA, valueB + 1};
    VkSpecializationInfo specC{2, entriesA, sizeof(dataDifferent),
                               dataDifferent};
    stageInfo.pSpecializationInfo = &specC;
    ShaderStageKey keyC;
    manager.shaderStageKeyFromCreateInfo(stageInfo, keyC);
    check(keyA != keyC, "specialization value affects stage key");

    GraphicsPipelineDesc gdesc = makeGraphicsDesc("frag-manager");
    gdesc.stages[0].moduleHash = 0x1234;
    gdesc.layoutKey.clear();
    std::atomic<int> compileCount{0};
    auto creator = [&](VkPipeline* out) -> VkResult {
        *out = fakeHandle<VkPipeline>(
            0x4000 + static_cast<uintptr_t>(compileCount.fetch_add(1)));
        return VK_SUCCESS;
    };
    VkPipeline p1 = manager.getOrCreateGraphics(gdesc, pl1, creator, "g");
    VkPipeline p2 = manager.getOrCreateGraphics(gdesc, pl1, creator, "g");
    check(p1 != VK_NULL_HANDLE && p1 == p2 && compileCount.load() == 1,
          "manager graphics pipeline deduplication");
    check(pipelineCreates == 0, "unused counter sanity");
    PipelineStats stats = manager.stats();
    check(stats.uniquePipelines == 1 &&
              stats.deduplicatedRequests == 1,
          "manager aggregates registry stats");
    check(stats.shaderModuleReuses >= 2 &&
              stats.descriptorSetLayoutReuses >= 1 &&
              stats.pipelineLayoutReuses >= 1,
          "manager aggregates reuse stats");
    check(stats.compileWorkers == 1,
          "manager reports configured workers");

    ComputePipelineDesc cdesc = makeComputeDesc("comp-manager");
    cdesc.layoutKey.clear();
    VkPipeline c1 = manager.getOrCreateCompute(cdesc, pl1, creator, "c");
    VkPipeline c2 = manager.getOrCreateCompute(cdesc, pl1, creator, "c");
    check(c1 != VK_NULL_HANDLE && c1 == c2 && compileCount.load() == 2,
          "manager compute pipeline deduplication");
    check(manager.computeState(cdesc) == PipelineState::NotRequested ||
              manager.computeState(cdesc) == PipelineState::Ready,
          "manager compute state query safe");

    // Async enqueue through manager (with fake creator) and wait.
    GraphicsPipelineDesc adesc = makeGraphicsDesc("frag-async");
    adesc.layoutKey.clear();
    std::atomic<int> asyncCompiles{0};
    auto asyncCreator = [&](VkPipeline* out) -> VkResult {
        *out = fakeHandle<VkPipeline>(
            0x5000 + static_cast<uintptr_t>(asyncCompiles.fetch_add(1)));
        return VK_SUCCESS;
    };
    check(manager.enqueueGraphics(adesc, pl1, asyncCreator,
                                  PipelinePriority::Medium, "async"),
          "manager enqueue graphics");
    check(!manager.enqueueGraphics(adesc, pl1, asyncCreator,
                                   PipelinePriority::Medium, "async"),
          "duplicate async request suppressed");
    // std::function closure copy works; wait via manager key requires exact
    // layoutKey-filled key, so poll stats/registry state with a sleep.
    const auto deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (asyncCompiles.load() == 0 &&
           std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    check(asyncCompiles.load() == 1,
          "async manager request compiled once");

    manager.releasePipeline(p1);
    manager.releasePipeline(c1);
    manager.shutdown();
    check(pipelineDestroys >= 2, "manager shutdown destroys registered pipelines");
    check(shaderDestroys == 1, "manager shutdown destroys shader modules");
}

void runMicrobenchmark() {
    constexpr int kRequests = 20000;
    auto benchRegistry = [&](bool dedup) {
        PipelineRegistry registry(nullptr,
                                  static_cast<unsigned>(dedup ? 1 : 1),
                                  dedup);
        GraphicsPipelineDesc desc = makeGraphicsDesc("bench-frag");
        uint64_t creatorCalls = 0;
        VkPipeline last = VK_NULL_HANDLE;
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < kRequests; ++i) {
            last = registry.getOrCreateGraphics(
                desc,
                [&](VkPipeline* out) -> VkResult {
                    ++creatorCalls;
                    *out = fakeHandle<VkPipeline>(
                        0x10000 + static_cast<uintptr_t>(creatorCalls));
                    return VK_SUCCESS;
                });
            (void)last;
        }
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - start)
                              .count();
        std::printf(
            "[BenchCPU] registry_%s requests=%d creator_calls=%llu "
            "elapsed_ms=%.3f ns_per_request=%.1f\n",
            dedup ? "dedupe" : "disabled", kRequests,
            static_cast<unsigned long long>(creatorCalls), ms,
            ms * 1e6 / double(kRequests));
    };
    benchRegistry(true);
    benchRegistry(false);
}

} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "--bench") {
        runMicrobenchmark();
        return 0;
    }
    testHashAndCanonicalDescriptions();
    testShaderModuleCache();
    testDescriptorAndPipelineLayoutRegistries();
    testPipelineRegistryDedupAndFailure();
    testAsyncCompiler();
    testPrewarmerSceneSwitching();
    testGraphicsPipelineLibrary();
    testPipelineCacheStore();
    testPipelineBinaryCache();
    testPipelineManager();

    std::printf("pipeline_test: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
