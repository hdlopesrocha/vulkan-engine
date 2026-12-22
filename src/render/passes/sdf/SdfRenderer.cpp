#include "src/render/passes/sdf/SdfRenderer.hpp"
#include "src/geometry/sdf/types/SdfProxyVertex.hpp"
#include "src/geometry/sdf/types/SdfProfileCounters.hpp"
#include "src/render/scene/DescriptorAllocator.hpp"
#include "src/render/scene/DescriptorWriter.hpp"
#include "src/render/scene/RendererUtils.hpp"
#include "src/render/gpu/pipeline/ShaderStage.hpp"
#include "src/render/gpu/includes/shader/locations.hpp"
#include "src/core/math/geometry/Geometry.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <random>
#include <set>
#include "src/render/gpu/core/VmaConfig.hpp"

// Shape ids shared with SdfSmokeConfig + the shaders: 0 cloud, 1 sphere,
// 2 cube, 3 fire (one generic flame instance on the volumetric fire path).
static constexpr int kSmokeShapeFire = 3;

SdfRenderer::SdfRenderer() = default;

SdfRenderer::~SdfRenderer() { cleanup(nullptr); }

void SdfRenderer::init(VulkanApp* app) {
    app_ = app;
    createCubeBuffers(app);
    createDescriptorSet(app);
    depthSampler = app->createSamplerLinearClamp("SdfRenderer: sceneDepthSampler");
    glyphAtlasSampler = app->createSamplerLinearClamp("SdfRenderer: glyphAtlasSampler");
    // Params UBOs: one per slot, created once (fixed size, never regrown).
    // SdfParamsUBO natural fields; defaults match the fragment shader
    // fallbacks so a zero time still raymarches sanely.
    params_.time = 0.0f;
    params_.maxSteps = 64.0f;
    params_.safety = 0.7f;
    params_.minStep = 0.05f;
    params_.maxStep = std::clamp(config_.lava.scale, 1.0f, 32.0f);
    params_.epsilon = 0.01f;
    params_.earlyTerm = 0.99f;
    // Group C distance-tiered LOD defaults (C3 noise LOD + H7 normal tier):
    // full detail inside 120 m, far LOD beyond 360 m. Tunable; A/B against
    // 0/0 (= LOD off); see docs/handbook/chapters/quality/25-performance-method-and-measurements.tex for the ray-march audit.
    params_.sdfLodNear = 120.0f;
    params_.sdfLodFar = 360.0f;
    repackDebugMode();
    renderMode_ = RenderMode::Volume; // fire-first default; generic modes via setRenderMode
    repackDebugMode();
    for (uint32_t s = 0; s < SDF_FRAMES; ++s) {
        SdfFrameSlot& slot = slots[s];
        slot.params = app->createBuffer(sizeof(SdfParamsUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        writeSlotBinding(s, 6, slot.params, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER);
        // Smoke state: fixed size, created once, streamed on demand.
        slot.smoke = app->createBuffer(sizeof(SmokeFragBullet), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        writeSlotBinding(s, 8, slot.smoke, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        // March counters (SdfProfileCounters): fixed size, host-visible so
        // readProfile() can snapshot the previous completed use of the slot
        // without a separate readback path. render() resets + gates them.
        profileBuffers_[s] = app->createBuffer(sizeof(SdfProfileCounters),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        if (profileBuffers_[s].mappedData)
            std::memset(profileBuffers_[s].mappedData, 0, sizeof(SdfProfileCounters));
        writeSlotBinding(s, 10, profileBuffers_[s], VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
        // Binding 12 must be valid before the first draw even when no text is
        // enabled: use a 1x1 "surface everywhere" placeholder atlas.
        createGlyphAtlasPlaceholder(s);
    }
    profileCountersSupported_ = app->fragmentStoresAndAtomicsSupported;
    sceneDirtySlots_.fill(true);
    paramsDirtySlots_.fill(true);
    smokeDirtySlots_.fill(true);
    // M9: fresh frames have staged/copied nothing yet; 0xFFFFFFFF never
    // equals a real frame index, so the first frame's barriers are recorded.
    // copiesPendingSlots_/stagedBytes_ are value-initialized (false/zero).
    sceneCopiedFrame_.fill(0xFFFFFFFFu);
    paramsFlushedFrame_.fill(0xFFFFFFFFu);
    smokeFlushedFrame_.fill(0xFFFFFFFFu);
    // Default smoke tuning mirrors SdfEffectConfig defaults (single source:
    // SdfSmokeConfig for the cloud, SdfBulletConfig for bullet FX/gold); the
    // state block uses the canonical natural fields, packed once here.
    Smoke& st = smokeState_.tuning;
    st.growthDuration = config_.smoke.growthDuration;
    st.loopDuration = config_.smoke.loopDuration;
    st.dissipation = config_.smoke.dissipation;
    st.noiseScale = config_.smoke.noiseScale;
    st.noiseStrength = config_.smoke.noiseStrength;
    st.noiseWarp = config_.smoke.noiseWarp;
    {
        const float rad = glm::radians(config_.smoke.windAngleDeg);
        st.wind = glm::vec2(config_.smoke.windSpeed * std::cos(rad),
                            config_.smoke.windSpeed * std::sin(rad));
    }
    st.densityScale = config_.smoke.densityScale;
    st.tunnelStrength = config_.bullet.tunnelStrength;
    st.tunnelFalloff = config_.bullet.tunnelFalloff;
    st.wakeStrength = config_.bullet.wakeStrength;
    st.wakeDissipation = config_.bullet.wakeDissipation;
    st.wakeRadius = config_.bullet.wakeRadius;
    st.wakeExpansion = config_.bullet.wakeExpansion;
    st.wakeLength = config_.bullet.wakeLength;
    st.pressureRadius = config_.bullet.pressureRadius;
    st.pressureStrength = config_.bullet.pressureStrength;
    st.rippleAmp = config_.bullet.rippleAmp;
    st.rippleFreq = config_.bullet.rippleFreq;
    st.turbScale = config_.bullet.turbScale;
    st.turbStrength = config_.bullet.turbStrength;
    st.turbSpeed = config_.bullet.turbSpeed;
    st.shadowSamples = static_cast<uint32_t>(config_.smoke.shadowSamples);
    st.shadowStrength = config_.smoke.shadowStrength;
    st.heatStrength = config_.smoke.heatStrength;
    // Placement/rotation live in the generic SdfModel (instance transform),
    // never in the tuning block.
    st.shape = static_cast<uint32_t>(config_.smoke.shape);
    st.smokeColor = config_.smoke.smokeColor;
    st.goldDeep = config_.bullet.goldDeep;
    st.goldSpecPower = config_.bullet.goldSpecPower;
    st.goldBright = config_.bullet.goldBright;
    st.goldPatternScale = config_.bullet.goldPatternScale;
    st.goldSpecStrength = config_.bullet.goldSpecStrength;
    st.goldFresnelBoost = config_.bullet.goldFresnelBoost;
    st.goldWarmFloor = config_.bullet.goldWarmFloor;
    st.goldNormalDistort = config_.bullet.goldNormalDistort;
    refreshAutoBulletLocked();
    ensureSmokeScene();
    refreshMergedLocked();
    createPipeline(app);
}

void SdfRenderer::createCubeBuffers(VulkanApp* app) {
    // Unit proxy cube in [0,1]^3; per-instance model matrix maps it onto the
    // container AABB. Position-only vertex input (ATTR_POS).
    const std::vector<SdfProxyVertex> vertices = {
        {{0.0f, 0.0f, 0.0f}}, {{0.0f, 0.0f, 1.0f}}, {{0.0f, 1.0f, 1.0f}}, {{0.0f, 1.0f, 0.0f}},
        {{1.0f, 0.0f, 0.0f}}, {{1.0f, 1.0f, 0.0f}}, {{1.0f, 1.0f, 1.0f}}, {{1.0f, 0.0f, 1.0f}},
        {{0.0f, 0.0f, 0.0f}}, {{1.0f, 0.0f, 0.0f}}, {{1.0f, 0.0f, 1.0f}}, {{0.0f, 0.0f, 1.0f}},
        {{0.0f, 1.0f, 0.0f}}, {{0.0f, 1.0f, 1.0f}}, {{1.0f, 1.0f, 1.0f}}, {{1.0f, 1.0f, 0.0f}},
        {{0.0f, 0.0f, 0.0f}}, {{0.0f, 1.0f, 0.0f}}, {{1.0f, 1.0f, 0.0f}}, {{1.0f, 0.0f, 0.0f}},
        {{0.0f, 0.0f, 1.0f}}, {{1.0f, 0.0f, 1.0f}}, {{1.0f, 1.0f, 1.0f}}, {{0.0f, 1.0f, 1.0f}}
    };

    std::vector<uint32_t> indices;
    appendCubeQuadIndices(indices);

    // Device-local via the async transfer path (same as DebugSDFRenderer).
    vertexBuffer = app->createDeviceLocalBufferAsync(vertices.data(),
        vertices.size() * sizeof(SdfProxyVertex),
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, nullptr);
    indexBuffer = app->createDeviceLocalBufferAsync(indices.data(),
        indices.size() * sizeof(uint32_t),
        VK_BUFFER_USAGE_INDEX_BUFFER_BIT, nullptr);
    indexCount = static_cast<uint32_t>(indices.size());
}

void SdfRenderer::createGlyphAtlasPlaceholder(uint32_t slot) {
    if (!app_ || slot >= SDF_FRAMES) return;
    SdfFrameSlot& f = slots[slot];
    VkDeviceMemory memory = VK_NULL_HANDLE;
    RendererUtils::createImage2DWithVma(
        app_->getDevice(), app_, 1u, 1u, VK_FORMAT_R16_UNORM,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, "SdfRenderer: glyphAtlasPlaceholder",
        f.glyphAtlasImage, f.glyphAtlasAllocation, memory, f.glyphAtlasView);
    f.glyphAtlasWidth = 1u;
    f.glyphAtlasHeight = 1u;
    f.glyphAtlasLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    f.glyphAtlasRevision = 0u;
    // 0 encodes +range (empty space): a slot whose real atlas has not been
    // staged yet must not render a solid placeholder box.
    const uint16_t value = 0u;
    Buffer staging = app_->createBuffer(sizeof(value), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (staging.mappedData) std::memcpy(staging.mappedData, &value, sizeof(value));
    app_->transitionImageLayout(f.glyphAtlasImage, VK_FORMAT_R16_UNORM,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 1);
    app_->copyBufferToImage(staging.buffer, f.glyphAtlasImage, 1u, 1u);
    app_->transitionImageLayout(f.glyphAtlasImage, VK_FORMAT_R16_UNORM,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 1);
    f.glyphAtlasLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    app_->destroyBuffer(staging);
    if (f.glyphAtlasView != VK_NULL_HANDLE && sdfSets[slot] != VK_NULL_HANDLE &&
        glyphAtlasSampler != VK_NULL_HANDLE) {
        DescriptorWriter writer(app_->getDevice());
        writer.writeImage(sdfSets[slot], 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            glyphAtlasSampler, f.glyphAtlasView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writer.flush();
    }
}

void SdfRenderer::ensureGlyphAtlasSlot(uint32_t slot, uint32_t width, uint32_t height) {
    if (!app_ || slot >= SDF_FRAMES || width == 0u || height == 0u) return;
    SdfFrameSlot& f = slots[slot];
    if (f.glyphAtlasImage != VK_NULL_HANDLE &&
        f.glyphAtlasWidth == width && f.glyphAtlasHeight == height) {
        return;
    }
    // The slot's previous frame is fenced before prepareCull/flush runs, so
    // the old per-slot image and view can be released immediately.
    if (f.glyphAtlasView != VK_NULL_HANDLE) {
        app_->resources.removeImageView(f.glyphAtlasView);
        vkDestroyImageView(app_->getDevice(), f.glyphAtlasView, nullptr);
        f.glyphAtlasView = VK_NULL_HANDLE;
    }
    if (f.glyphAtlasImage != VK_NULL_HANDLE) {
        app_->resources.removeImageVma(f.glyphAtlasImage);
        vmaDestroyImage(app_->getVmaAllocator(), f.glyphAtlasImage, f.glyphAtlasAllocation);
        f.glyphAtlasImage = VK_NULL_HANDLE;
        f.glyphAtlasAllocation = VK_NULL_HANDLE;
    }
    if (f.glyphAtlasStaging.buffer != VK_NULL_HANDLE) app_->destroyBuffer(f.glyphAtlasStaging);
    f.glyphAtlasStagingSize = 0u;

    VkDeviceMemory memory = VK_NULL_HANDLE;
    RendererUtils::createImage2DWithVma(
        app_->getDevice(), app_, width, height, VK_FORMAT_R16_UNORM,
        VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
        VK_IMAGE_ASPECT_COLOR_BIT, "SdfRenderer: glyphAtlas",
        f.glyphAtlasImage, f.glyphAtlasAllocation, memory, f.glyphAtlasView);
    f.glyphAtlasWidth = width;
    f.glyphAtlasHeight = height;
    f.glyphAtlasLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    f.glyphAtlasRevision = 0u;
    f.glyphAtlasStagingSize = static_cast<VkDeviceSize>(width) * height * sizeof(uint16_t);
    f.glyphAtlasStaging = app_->createBuffer(
        f.glyphAtlasStagingSize, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    if (f.glyphAtlasView != VK_NULL_HANDLE && sdfSets[slot] != VK_NULL_HANDLE &&
        glyphAtlasSampler != VK_NULL_HANDLE) {
        DescriptorWriter writer(app_->getDevice());
        writer.writeImage(sdfSets[slot], 12, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            glyphAtlasSampler, f.glyphAtlasView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        writer.flush();
    }
}

void SdfRenderer::createDescriptorSet(VulkanApp* app) {
    DescriptorAllocator descAlloc{app->getDevice(), app};

    // set=1 bindings 0..12: 0 instances, 1 definitions, 2 materials,
    // 3 containers, 4 gridCells, 5 gridIndices, 6 params UBO, 7 sceneDepth,
    // 8 smoke state (tuning + bullets + H4 tracer sphere, fragment only), 9 waterDepth
    // (rasterized water surface, fragment only), 10 march counters
    // (SdfProfileCounters, fragment atomics, gated by counters[5]),
    // 11 glyph records (SdfGlyphRecord), 12 glyph SDF atlas (R16_UNORM).
    VkDescriptorSetLayoutBinding bindings[13]{};
    auto storage = [&](uint32_t b, VkShaderStageFlags stages) {
        bindings[b].binding = b;
        bindings[b].descriptorCount = 1;
        bindings[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[b].stageFlags = stages;
    };
    constexpr VkShaderStageFlags kVertFrag = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    storage(0, kVertFrag); // instances read by vertex (transform) + fragment (container ref)
    storage(1, VK_SHADER_STAGE_FRAGMENT_BIT);
    storage(2, VK_SHADER_STAGE_FRAGMENT_BIT);
    storage(3, kVertFrag); // containers read by vertex (proxy transform fallback) + fragment
    storage(4, VK_SHADER_STAGE_FRAGMENT_BIT);
    storage(5, VK_SHADER_STAGE_FRAGMENT_BIT);
    storage(8, VK_SHADER_STAGE_FRAGMENT_BIT); // smoke tuning + bullets
    storage(11, VK_SHADER_STAGE_FRAGMENT_BIT); // per-glyph atlas records
    bindings[6].binding = 6;
    bindings[6].descriptorCount = 1;
    bindings[6].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[6].stageFlags = kVertFrag;
    bindings[7].binding = 7;
    bindings[7].descriptorCount = 1;
    bindings[7].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[7].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // Water-surface depth: same kind of clamp as binding 7, gated by
    // SdfParamsUBO::waterDepthEnabled.
    bindings[9].binding = 9;
    bindings[9].descriptorCount = 1;
    bindings[9].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[9].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    // March counters (SdfProfileCounters): fragment-stage atomic target,
    // gated by the CPU-written `enabled` word so the default path pays only
    // a cached load + uniform branch.
    storage(10, VK_SHADER_STAGE_FRAGMENT_BIT);
    // Glyph SDF atlas: one R16_UNORM texture per frame slot.
    bindings[12].binding = 12;
    bindings[12].descriptorCount = 1;
    bindings[12].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[12].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    descriptorSetLayout = descAlloc.createLayout(
        bindings, 13, 0, nullptr, "SdfRenderer: descriptorSetLayout");

    VkDescriptorPoolSize poolSizes[3] = {
        {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 9 * SDF_FRAMES},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1 * SDF_FRAMES},
        {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * SDF_FRAMES},
    };
    descriptorPool = descAlloc.createPool(
        poolSizes, 3, SDF_FRAMES, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        "SdfRenderer: descriptorPool");

    descAlloc.allocateSets(descriptorPool, descriptorSetLayout, SDF_FRAMES, sdfSets.data(),
        "SdfRenderer: sdfSet");
}

void SdfRenderer::createPipeline(VulkanApp* app) {
    // Shaders implement the set=1 bindings 0..7 contract above. They may not
    // exist yet (parallel work); leave the pipeline null so render() cleanly
    // no-ops (clear-only) instead of crashing init.
    try {
        vertModule = app->getOrCreateShaderModule("shaders/renderer/sdf/SdfRenderer.vert.spv");
        fragModule = app->getOrCreateShaderModule("shaders/renderer/sdf/SdfRenderer.frag.spv");
    } catch (const std::exception& e) {
        std::cerr << "[SdfRenderer] shaders not available yet (" << e.what()
                  << "); pipeline deferred, render() will clear-only." << std::endl;
        return;
    }

    ShaderStage vertStage(vertModule, VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage fragStage(fragModule, VK_SHADER_STAGE_FRAGMENT_BIT);

    std::vector<VkDescriptorSetLayout> setLayouts = {
        app->getDescriptorSetLayout(),
        descriptorSetLayout
    };

    GraphicsPipelineConfig cfg{};
    cfg.cullMode = VK_CULL_MODE_NONE; // proxy cubes viewed from inside+outside
    cfg.depthTestEnable = true;
    cfg.depthWriteEnable = true; // own depth is written for PostProcess composite-by-depth
    cfg.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    cfg.colorFormats = {app->getSwapchainImageFormat()};
    cfg.depthFormat = VK_FORMAT_D32_SFLOAT;
    // L14 (report 27): profiler-gate push constant (SdfRenderer.frag
    // sdfProfiler, FRAGMENT only). Shared by the generic + surface pipelines
    // through pipelineLayout (same source, same block).
    VkPushConstantRange profRange{};
    profRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    profRange.offset = 0;
    profRange.size = sizeof(uint32_t);
    auto [pipelineHandle, layoutHandle] = app->createGraphicsPipeline(
        {vertStage.info, fragStage.info},
        std::vector<VkVertexInputBindingDescription>{
            VkVertexInputBindingDescription{0, sizeof(SdfProxyVertex), VK_VERTEX_INPUT_RATE_VERTEX}
        },
        {
            VkVertexInputAttributeDescription{ATTR_POS, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SdfProxyVertex, position)}
        },
        setLayouts,
        &profRange,
        cfg);

    pipeline = pipelineHandle;
    pipelineLayout = layoutHandle;

    // C1 surface variant: same vertex stage + descriptor sets, fragment
    // compiled with -DSDF_VARIANT=1 (smoke resolve compiled out). Reuses
    // pipelineLayout via createGraphicsPipelineWithLayout (the SolidRenderer
    // RT-variant precedent), so no duplicate layout is created. Separate
    // try/catch: a missing variant SPIR-V must NOT take down the generic
    // pipeline above — render() falls back to it. L13: vertModule is shared,
    // not duplicated.
    try {
        fragSurfaceModule = app->getOrCreateShaderModule("shaders/renderer/sdf/SdfRendererSurface.frag.spv");
    } catch (const std::exception& e) {
        std::cerr << "[SdfRenderer] surface variant not available yet (" << e.what()
                  << "); using the generic pipeline for all modes." << std::endl;
        return;
    }
    ShaderStage vertStageSurface(vertModule, VK_SHADER_STAGE_VERTEX_BIT);
    ShaderStage fragStageSurface(fragSurfaceModule, VK_SHADER_STAGE_FRAGMENT_BIT);
    pipelineSurface = app->createGraphicsPipelineWithLayout(
        {vertStageSurface.info, fragStageSurface.info},
        std::vector<VkVertexInputBindingDescription>{
            VkVertexInputBindingDescription{0, sizeof(SdfProxyVertex), VK_VERTEX_INPUT_RATE_VERTEX}
        },
        std::vector<VkVertexInputAttributeDescription>{
            VkVertexInputAttributeDescription{ATTR_POS, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(SdfProxyVertex, position)}
        },
        setLayouts,
        nullptr,
        cfg,
        pipelineLayout);
}


// ─── Scene input ─────────────────────────────────────────────────────────────

void SdfRenderer::repackDebugMode() {
    params_.renderMode = static_cast<uint32_t>(renderMode_);
    params_.debugFlags = debugFlags_;
}

void SdfRenderer::refreshMergedLocked() {
    // pendingScene_ is always the merge: independent emitters (lava fire,
    // smoke shapes, future effects) share one GPU upload and one march. It
    // stores the canonical GPU-layout structs, so rebuild() only refreshes
    // AABBs/grids and the upload memcpys the vectors verbatim.
    pendingScene_ = sdf_gpu::SdfScene::merge(
        sdf_gpu::SdfScene::merge(
            sdf_gpu::SdfScene::merge(lavaScene_, smokeScene_),
            vegetationScene_),
        textObject_.scene());
    pendingScene_.rebuild();
    vegetationMarching_.store(!vegetationScene_.containers().empty(),
                              std::memory_order_relaxed);
    stats_.containerCount = static_cast<uint32_t>(pendingScene_.containers().size());
    stats_.textGlyphs = textObject_.stats().glyphCount;
    stats_.definitionCount = static_cast<uint32_t>(pendingScene_.definitions().size());
    stats_.materialCount = static_cast<uint32_t>(pendingScene_.materials().size());
    stats_.gridCellCount = static_cast<uint32_t>(pendingScene_.cells().size());
    // H3 (perf report 28): exact upper bound of |turbulence| over the merged
    // materials, streamed through the params-dirty path. The march tier-1 far
    // reject uses it with NO material fetch (beyond maxStep + 0.1 + bound no
    // material could accept); tier-2 keeps the exact per-material skipR test
    // after the fetch. Every structural rebuild funnels through here, so the
    // bound is re-scanned; the H6 material-only patch returns early without
    // re-merging and reuses the last scan (it never touches turbulence).
    {
        float maxTurb = 0.0f;
        for (const SdfMaterial& m : pendingScene_.materials()) {
            const float a = std::fabs(m.turbulence);
            if (a > maxTurb) maxTurb = a;
        }
        params_.maxTurbulence = maxTurb;
        paramsDirtySlots_.fill(true);
    }
    sceneDirtySlots_.fill(true);
    // One-time proof of what the merged scene holds (instances per type).
    // Extended with the exact smoke-side values that decide visibility, so
    // a "sky where the cloud should be" report can be bisected from the log
    // alone (CPU state sane here + sky on screen = GPU delivery failure).
    static bool loggedOnce = false;
    if (!loggedOnce) {
        loggedOnce = true;
        size_t smokeCount = smokeScene_.instances().size();
        size_t lavaCount = lavaScene_.instances().size();
        if (!smokeScene_.containers().empty()) {
            const glm::vec3 mn = smokeScene_.containers().front().boundsMin;
            const glm::vec3 mx = smokeScene_.containers().front().boundsMax;
            fprintf(stderr, "[SdfRenderer] scene: smoke instances=%zu "
                "container=[(%.0f,%.0f,%.0f)-(%.0f,%.0f,%.0f)] lava instances=%zu\n",
                smokeCount, mn.x, mn.y, mn.z,
                mx.x, mx.y, mx.z, lavaCount);
        } else {
            fprintf(stderr, "[SdfRenderer] scene: smoke DISABLED/empty, lava instances=%zu\n",
                lavaCount);
        }
        const Smoke& st = smokeState_.tuning;
        const Bullet& b0 = smokeState_.bullets[0];
        float mden = -1.0f, mabs = -1.0f;
        if (!smokeScene_.materials().empty()) {
            mden = smokeScene_.materials()[0].density;
            mabs = smokeScene_.materials()[0].absorption;
        }
        fprintf(stderr, "[SdfRenderer] smoke state: timing=(%.2f,%.2f,%.2f) "
            "noise=(%.4f,%.2f,%.2f) wind=(%.2f,%.2f,%.2f) mat(d=%.2f,a=%.2f) "
            "march(maxStep=%.2f,maxSteps=%.0f) mode=%u flags=%u\n",
            st.growthDuration, st.loopDuration, st.dissipation,
            st.noiseScale, st.noiseStrength, st.noiseWarp,
            st.wind.x, st.wind.y, st.densityScale, mden, mabs,
            params_.maxStep, params_.maxSteps,
            static_cast<uint32_t>(renderMode_), debugFlags_);
        fprintf(stderr, "[SdfRenderer] bullet0: a=(%.0f,%.0f,%.0f,r%.1f) "
            "vel=(%.0f,%.0f,%.0f) len=%.0f c=(rEnd%.1f,loop%.1f,int%.1f,ph%.1f)\n",
            b0.start.x, b0.start.y, b0.start.z, b0.radiusStart,
            b0.velocity.x, b0.velocity.y, b0.velocity.z, b0.pathLength,
            b0.radiusEnd, b0.loopDuration, b0.intensity, b0.phase);
    }
}

void SdfRenderer::applyText() {
    std::lock_guard<std::mutex> lock(sceneMutex);
    textObject_.markDirty();
    rebuildTextLocked();
}

void SdfRenderer::rebuildTextLocked() {
    const bool ok = textObject_.ensureBuilt();
    if (!ok && !textObject_.error().empty()) {
        std::cerr << "[SdfRenderer] text: " << textObject_.error() << std::endl;
    }
    const text::TextStats& st = textObject_.stats();
    textMarching_.store(textObject_.config().enabled && st.glyphCount > 0u,
                        std::memory_order_relaxed);
    fprintf(stderr, "[SdfRenderer] text: enabled=%d glyphs=%u unique=%u atlas=%ux%u "
        "containers=%zu instances=%zu glyphRecords=%zu\n",
        textObject_.config().enabled ? 1 : 0, st.glyphCount, st.uniqueGlyphCount,
        st.atlasWidth, st.atlasHeight, textObject_.scene().containers().size(),
        textObject_.scene().instances().size(), textObject_.scene().glyphs().size());
    refreshMergedLocked();
}

void SdfRenderer::ensureSmokeScene() {
    // Static topology: 1 def/mat/container/instance (Cloud/Sphere/Cube) or
    // one flame instance (Fire). All behavior streams through the smoke
    // SSBO/instance model, so widget tweaks below never come here — only
    // position/scale/rotation/base material reshape the scene.
    if (config_.smoke.enabled) {
        // Shape rotation is part of the generic SdfModel: the instance euler
        // is the single source of rotation for the smoke shader.
        const glm::vec3 euler(glm::radians(config_.smoke.pitchDeg),
                              glm::radians(config_.smoke.yawDeg),
                              glm::radians(config_.smoke.rollDeg));
        if (config_.smoke.shape == kSmokeShapeFire) {
            // Fire shape: the shared generic flame definition, one instance,
            // rendered by the generic volumetric fire path (the same GPU path
            // as the lava-anchored flames).
            sdf_gpu::SdfScene::FlameAnchor a;
            a.pos = config_.smoke.pos;
            a.euler = euler;
            a.scale = std::max(config_.smoke.scale, 0.05f);
            a.heightScale = 1.0f;
            a.seed = config_.smoke.seed;
            a.intensity = 1.0f;
            sdf_gpu::SdfScene::FlameShape fs;
            fs.baseRadius = config_.lava.baseRadius;
            fs.height = config_.lava.height;
            fs.tipRadius = config_.lava.tipRadius;
            fs.spikiness = config_.lava.spikiness;
            fs.spikeFreq = config_.lava.spikeFreq;
            fs.density = config_.lava.flameDensity;
            smokeScene_ = sdf_gpu::SdfScene::createFireFromAnchors({a}, fs);
            // The generic anchor container pads ~3x scale above the base, but
            // the flame itself reaches (height + baseRadius) x scale plus
            // spikes. Grow the container to the instance's (rotated) bounds so
            // the single fire shape is never clipped at the container walls.
            if (!smokeScene_.containers().empty() && !smokeScene_.instances().empty()) {
                const BoundingBox ib = smokeScene_.computeInstanceBounds(smokeScene_.instances()[0]);
                auto& c = smokeScene_.containers()[0];
                c.boundsMin = glm::min(c.boundsMin, ib.getMin());
                c.boundsMax = glm::max(c.boundsMax, ib.getMax());
            }
        } else {
            smokeScene_ = sdf_gpu::SdfScene::createSmokeBomb(config_.smoke.pos, config_.smoke.scale, config_.smoke.seed);
            if (!smokeScene_.instances().empty()) {
                smokeScene_.instances()[0].rotation = euler;
            }
            // Cover the full tracer flight path for any launch angle: the
            // round starts one smoke radius out and flies bullet.length meters,
            // plus its own radius. Sized for the maxima (scale 1024 + path
            // 2560 + radius 100) so slider edits never rebuild the scene; cells
            // outside the smoke AABB stay empty and march at DDA-skip cost
            // only. XZ only: bullets fly in the shape's local XZ plane, and a
            // Y margin would overlap the terrain/lava containers below.
            if (!smokeScene_.containers().empty()) {
                auto& c = smokeScene_.containers()[0];
                const float ext = 3700.0f;
                c.boundsMin -= glm::vec3(ext, 0.0f, ext);
                c.boundsMax += glm::vec3(ext, 0.0f, ext);
            }
        }
    } else {
        smokeScene_.clear();
    }
    // Smoke material tweaks only apply to the smoke-bomb scene; the Fire
    // shape carries the flame material (density from the flame shape).
    if (config_.smoke.shape != kSmokeShapeFire && !smokeScene_.materials().empty()) {
        auto& m = smokeScene_.materials()[0];
        m.density = config_.smoke.density;
        m.absorption = config_.smoke.absorption;
        m.scattering = config_.smoke.scattering;
    }
}

void SdfRenderer::setOcclusionViewProj(const glm::mat4& vp) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    occlusionViewProj_ = vp;
    occlusionViewProjValid_ = true;
}

bool SdfRenderer::containersOverlapScreen() {
    // M10: cheap CPU 2D bounds test from the merged container AABBs. Each
    // box projects 8 corners to clip space; overlap needs one corner with
    // w > 0 inside the (margined) NDC box, or straddled near-plane signs
    // (box enclosing the camera). Fully-behind boxes cover no pixels.
    // Conservative by construction: any doubt returns true (copy runs).
    glm::mat4 vp(1.0f);
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes;
    {
        std::lock_guard<std::mutex> lock(sceneMutex);
        if (!occlusionViewProjValid_) return true;
        vp = occlusionViewProj_;
        boxes.reserve(pendingScene_.containers().size());
        for (const SdfContainer& c : pendingScene_.containers())
            boxes.emplace_back(c.boundsMin, c.boundsMax);
    }
    if (boxes.empty()) return false;
    for (const auto& [mn, mx] : boxes) {
        bool hasFront = false, hasBehind = false;
        for (int k = 0; k < 8; ++k) {
            const glm::vec3 p((k & 1) ? mx.x : mn.x,
                              (k & 2) ? mx.y : mn.y,
                              (k & 4) ? mx.z : mn.z);
            const glm::vec4 clip = vp * glm::vec4(p, 1.0f);
            if (clip.w <= 1e-4f) {
                hasBehind = true;
                continue;
            }
            hasFront = true;
            if (std::abs(clip.x) <= 1.05f * clip.w &&
                std::abs(clip.y) <= 1.05f * clip.w) return true;
        }
        // Straddles the near plane (camera inside or box crossing it):
        // the proxy can cover pixels.
        if (hasFront && hasBehind) return true;
    }
    return false;
}

void SdfRenderer::updateParams(float timeSec, uint32_t frameIndex) {
    setFrame(frameIndex);
    std::lock_guard<std::mutex> lock(sceneMutex);
    params_.time = timeSec;
    lastTime_ = timeSec; // bullet birth clock (fireBullet stamps this)
    syncAutoBulletLocked(); // re-arm auto when a manual round dies (transition-only write)
    refreshTracerLocked(); // H4: bullet heads are a function of time: re-pack every frame
    repackDebugMode();
    paramsDirtySlots_.fill(true);
}

void SdfRenderer::setRenderMode(RenderMode mode) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    renderMode_ = mode;
    repackDebugMode();
    paramsDirtySlots_.fill(true);
}

void SdfRenderer::setDebugFlags(uint32_t flags) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    // Preserve the smoke debug nibble (bits 4-7, owned by setSmokeDebug).
    debugFlags_ = (debugFlags_ & ~0x0Fu) | (flags & 0x0Fu);
    repackDebugMode();
    paramsDirtySlots_.fill(true);
}

void SdfRenderer::setSmokeDebug(uint32_t v) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.debugView = v & 0x0Fu;
    // Preserve the fire debug nibble (bits 0-3, owned by setDebugFlags).
    debugFlags_ = (debugFlags_ & 0x0Fu) | ((v & 0x0Fu) << 4u);
    repackDebugMode();
    paramsDirtySlots_.fill(true);
}


// March-tier setters (perf report 25 M12). Clamp to the shader-meaningful
// ranges (16..256 steps: the frag hard-caps at SDF_MAX_STEPS_HARD = 256;
// 4..12 smoke samples: the phase-B loop keeps trip count 12 with a break).
// Unchanged values are deduped so the per-frame MyApp wiring stays cheap.
void SdfRenderer::setMaxSteps(int steps) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = static_cast<float>(std::clamp(steps, 16, 256));
    if (v == params_.maxSteps) return;
    params_.maxSteps = v;
    paramsDirtySlots_.fill(true);
}

void SdfRenderer::setSmokeSamples(int n) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = static_cast<float>(std::clamp(n, 4, 12));
    if (v == params_.smokeSamples) return;
    params_.smokeSamples = v;
    paramsDirtySlots_.fill(true);
}

void SdfRenderer::setSceneDepth(VkImageView view, VkImageLayout layout,
                                VkImage image, uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    pendingDepthView_ = view;
    pendingDepthLayout_ = layout;
    pendingDepthImage_ = image;
    pendingDepthWidth_ = width;
    pendingDepthHeight_ = height;
}

void SdfRenderer::setWaterDepth(VkImageView view, VkImageLayout layout, bool enabled) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    pendingWaterDepthView_ = view;
    pendingWaterDepthLayout_ = layout;
    if (pendingWaterDepthEnabled_ != enabled) {
        pendingWaterDepthEnabled_ = enabled;
        params_.waterDepthEnabled = enabled ? 1.0f : 0.0f;
        paramsDirtySlots_.fill(true);
    }
}

void SdfRenderer::ingestLavaAnchors(uintptr_t nid, std::span<const LavaAnchor> anchors) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    auto it = lavaByChunk_.find(nid);
    const bool had = (it != lavaByChunk_.end());
    lavaByChunk_.erase(nid);
    if (anchors.empty() || config_.lava.density <= 0.0f) {
        if (had) lavaDirty_ = true;
        return;
    }

    std::vector<sdf_gpu::SdfScene::FlameAnchor> out;
    out.reserve(std::min(anchors.size(), kMaxLavaPerChunk));
    size_t total = 0;
    for (const auto& kv : lavaByChunk_) total += kv.second.size();
    std::mt19937 rng(static_cast<uint32_t>(nid ^ (nid >> 32)) ^ 0x9e3779b9u);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (const LavaAnchor& a : anchors) {
        if (out.size() >= kMaxLavaPerChunk) break;
        if (total + out.size() >= kMaxLavaAnchors) break;
        glm::vec3 nrm = a.normal;
        const float n2 = glm::dot(nrm, nrm);
        nrm = (n2 > 1e-8f) ? nrm * (1.0f / std::sqrt(n2)) : glm::vec3(0.0f, 1.0f, 0.0f);
        const float scale = config_.lava.scale * (0.7f + 0.6f * unit(rng));
        sdf_gpu::SdfScene::FlameAnchor fa;
        // Plant the flame base on the surface: the tapered flame starts at
        // the anchor (local y=0) and rises +Y.
        fa.pos = a.position + nrm * (0.3f * scale);
        fa.euler = sdf_gpu::SdfScene::eulerAlignYToNormal(nrm);
        fa.scale = scale;
        fa.heightScale = 0.8f + 0.6f * unit(rng);
        fa.seed = (a.seed != 0.0f) ? a.seed : unit(rng) * 100.0f;
        fa.intensity = 1.0f;
        out.push_back(fa);
    }
    if (out.empty()) {
        if (had) lavaDirty_ = true;
        return;
    }
    lavaByChunk_[nid] = std::move(out);
    lavaDirty_ = true;
}

void SdfRenderer::removeLavaChunk(uintptr_t nid) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (lavaByChunk_.erase(nid) > 0) lavaDirty_ = true;
}

void SdfRenderer::clearLava() {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (!lavaByChunk_.empty()) {
        lavaByChunk_.clear();
        lavaDirty_ = true;
    }
}

bool SdfRenderer::rebuildLavaIfDirty() {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (!lavaDirty_) return false;
    lavaDirty_ = false;
    std::vector<sdf_gpu::SdfScene::FlameAnchor> all;
    size_t total = 0;
    for (const auto& kv : lavaByChunk_) total += kv.second.size();
    all.reserve(total);
    // Same type on both sides now (collector stores FlameAnchors directly):
    // concatenation only, no field-by-field conversion.
    for (const auto& kv : lavaByChunk_) {
        all.insert(all.end(), kv.second.begin(), kv.second.end());
    }
    // Nested LoD rungs cover the same lava region at different resolutions,
    // so the same patch can emit several near-coincident anchors. Keep one per
    // 8 m cell; far-field flames are much larger than that, and the SDF scene
    // cap stays bounded.
    if (all.size() > 1) {
        std::set<std::array<int, 3>> seen;
        std::vector<sdf_gpu::SdfScene::FlameAnchor> unique;
        unique.reserve(all.size());
        for (auto& a : all) {
            const std::array<int, 3> key = {
                static_cast<int>(std::lround(a.pos.x * 0.125f)),
                static_cast<int>(std::lround(a.pos.y * 0.125f)),
                static_cast<int>(std::lround(a.pos.z * 0.125f))
            };
            if (seen.insert(key).second) unique.push_back(a);
        }
        all.swap(unique);
    }
    pendingScene_ = [&] {
        sdf_gpu::SdfScene::FlameShape shape;
        shape.baseRadius = config_.lava.baseRadius;
        shape.height = config_.lava.height;
        shape.tipRadius = config_.lava.tipRadius;
        shape.spikiness = config_.lava.spikiness;
        shape.spikeFreq = config_.lava.spikeFreq;
        shape.density = config_.lava.flameDensity;
        return sdf_gpu::SdfScene::createFireFromAnchors(all, shape);
    }();
    lavaScene_ = pendingScene_;
    // The Fire shape reuses the shared flame definition: keep its scene in
    // sync whenever the lava flame shape changes while Fire is selected.
    if (config_.smoke.enabled && config_.smoke.shape == kSmokeShapeFire) {
        ensureSmokeScene();
    }
    refreshMergedLocked();
    stats_.lavaAnchors = static_cast<uint32_t>(all.size());
    stats_.lavaChunks = static_cast<uint32_t>(lavaByChunk_.size());
    {
        const auto& cs = lavaScene_.containers();
        if (cs.empty()) {
            fprintf(stderr, "[SdfRenderer] lava rebuild: anchors=%zu chunks=%zu (no lava containers)\n",
                all.size(), lavaByChunk_.size());
        } else {
            const glm::vec3 mn = cs.front().boundsMin;
            const glm::vec3 mx = cs.front().boundsMax;
            fprintf(stderr, "[SdfRenderer] lava rebuild: anchors=%zu chunks=%zu "
                "container=[(%.1f,%.1f,%.1f)-(%.1f,%.1f,%.1f)] grid=%ux%ux%u\n",
                all.size(), lavaByChunk_.size(),
                mn.x, mn.y, mn.z, mx.x, mx.y, mx.z,
                cs.front().resX, cs.front().resY, cs.front().resZ);
        }
    }
    return true;
}

void SdfRenderer::setLavaDensity(float d) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.lava.density = std::max(0.0f, d);
}


void SdfRenderer::setLavaScale(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.lava.scale = std::clamp(s, 0.1f, 1024.0f);
    // Keep raymarching efficient for big flames: the adaptive step is
    // dt = clamp(d*safety, minStep, maxStep), so a 1 m maxStep would burn
    // all 64 steps just approaching a 100 m flame. Scale the ceiling with
    // the flames (sphere tracing stays conservative); interior steps stay
    // small because d is small there.
    params_.maxStep = std::clamp(config_.lava.scale, 1.0f, 32.0f);
    paramsDirtySlots_.fill(true);
}


void SdfRenderer::setLavaSpikiness(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(s, 0.0f, 1.5f);
    if (v == config_.lava.spikiness) return;
    config_.lava.spikiness = v;
    lavaDirty_ = true; // def params changed -> scene rebuild on next frame
}


void SdfRenderer::setLavaTipRadius(float r) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(r, 0.0f, 32.0f);
    if (v == config_.lava.tipRadius) return;
    config_.lava.tipRadius = v;
    lavaDirty_ = true;
}


void SdfRenderer::setLavaBaseRadius(float r) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(r, 0.05f, 32.0f);
    if (v == config_.lava.baseRadius) return;
    config_.lava.baseRadius = v;
    lavaDirty_ = true;
}


void SdfRenderer::setLavaHeight(float h) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(h, 0.5f, 10.0f);
    if (v == config_.lava.height) return;
    config_.lava.height = v;
    lavaDirty_ = true;
}


void SdfRenderer::setLavaSpikeFreq(float f) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(f, 0.5f, 6.0f);
    if (v == config_.lava.spikeFreq) return;
    config_.lava.spikeFreq = v;
    lavaDirty_ = true;
}


void SdfRenderer::setLavaFlameDensity(float d) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(d, 0.05f, 1.5f);
    if (v == config_.lava.flameDensity) return;
    config_.lava.flameDensity = v;
    lavaDirty_ = true;
}

// ─── SDF-repetition vegetation scene ────────────────────────────────────────
// Replaces the merged vegetation scene (grass patches, flowers/small plants,
// leaf clusters). Called from the main thread when biome samples or tree
// foliage anchors change; the next frame uploads the relinked scene vectors.
void SdfRenderer::setVegetationScene(sdf_gpu::SdfScene scene) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    vegetationScene_ = std::move(scene);
    refreshMergedLocked();
}

void SdfRenderer::clearVegetationScene() {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (vegetationScene_.containers().empty() &&
        vegetationScene_.instances().empty()) {
        return;
    }
    vegetationScene_.clear();
    refreshMergedLocked();
}

size_t SdfRenderer::vegetationInstanceCount() const {
    std::lock_guard<std::mutex> lock(sceneMutex);
    return vegetationScene_.instances().size();
}

void SdfRenderer::setRaycastPixelSize(int px) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const int v = std::clamp(px, 1, 8);
    if (v == raycastPixelSize_) return;
    raycastPixelSize_ = v;
    params_.raycastPixelSize = static_cast<float>(v);
    paramsDirtySlots_.fill(true);
}

// ─── Smoke bomb + bullets ─────────────────────────────────────────────────
// Scene-affecting setters rebuild the static smoke topology (cheap: 1 def /
// mat / container / instance) and re-merge; tuning setters only stream the
// smoke SSBO (no re-flatten).

void SdfRenderer::markSmokeSSBO() {
    smokeDirtySlots_.fill(true);
}

void SdfRenderer::refreshAutoBulletLocked() {
    const float rad = glm::radians(config_.bullet.angleDeg);
    const glm::vec3 dirW(std::cos(rad), 0.0f, std::sin(rad));
    const glm::vec3 startW = config_.smoke.pos - dirW * config_.smoke.scale;
    // The smoke effect is evaluated in the shape's local frame (the generic
    // SdfModel owns the transform), so bullets are packed there too: the
    // shader never transforms a bullet. World behavior is unchanged — the
    // stored local direction/start map back onto the world direction via the
    // instance rotation.
    const glm::mat3 rot = smokeRotLocked();
    const glm::mat3 rInv = glm::transpose(rot);
    const glm::vec3 dir = rInv * dirW;
    const glm::vec3 start = rInv * (startW - config_.smoke.pos);
    // Pack the same instance transform the bullets live in: the fragment
    // shader's analytic gold-tracer test runs in this local frame (world
    // camera and local bullet coordinates never meet).
    smokeState_.worldPos = config_.smoke.pos;
    smokeState_.worldScale = 1.0f; // createSmokeBomb bakes `scale` into params0
    smokeState_.rotCol0 = rot[0];
    smokeState_.rotCol1 = rot[1];
    smokeState_.rotCol2 = rot[2];
    // The analytic tracer only exists for the smoke-bomb shapes; Fire has no
    // bullets and disabled smoke has no scene to composite against.
    smokeState_.tracerActive =
        (config_.smoke.enabled && config_.smoke.shape != kSmokeShapeFire) ? 1.0f : 0.0f;
    // Canonical Bullet: the round starts on the smoke surface (one radius
    // out) and is PARKED there for the whole expansion; phase = growth
    // duration is the movement start within each loop. intensity 0 = empty.
    Bullet& b = smokeState_.bullets[0];
    b.start = start;
    b.radiusStart = config_.bullet.radius;
    b.velocity = dir * config_.bullet.speed;
    b.pathLength = config_.bullet.length;
    b.radiusEnd = config_.bullet.finalRadius;
    b.loopDuration = config_.bullet.loopDuration;
    b.intensity = 1.0f;
    b.phase = config_.smoke.growthDuration;
    syncAutoBulletLocked(); // applies autoFire + single-flight (marks dirty on change)
    markSmokeSSBO();
    refreshTracerLocked(); // H4: re-pack the tracer sphere after the template changed
}

glm::mat3 SdfRenderer::smokeRotLocked() const {
    // Mirrors sdfEulerMat (R = Rx * Ry * Rz) in sdf_ops.glsl; the widget's
    // yaw/pitch/roll map to the Y/X/Z euler angles. Caller holds sceneMutex.
    const float yaw = glm::radians(config_.smoke.yawDeg);
    const float pitch = glm::radians(config_.smoke.pitchDeg);
    const float roll = glm::radians(config_.smoke.rollDeg);
    const float cx = std::cos(pitch);
    const float sx = std::sin(pitch);
    const float cy = std::cos(yaw);
    const float sy = std::sin(yaw);
    const float cz = std::cos(roll);
    const float sz = std::sin(roll);
    const glm::mat3 rx(1.0f, 0.0f, 0.0f, 0.0f, cx, sx, 0.0f, -sx, cx);
    const glm::mat3 ry(cy, 0.0f, -sy, 0.0f, 1.0f, 0.0f, sy, 0.0f, cy);
    const glm::mat3 rz(cz, sz, 0.0f, -sz, cz, 0.0f, 0.0f, 0.0f, 1.0f);
    return rx * ry * rz;
}

bool SdfRenderer::anyManualBulletLiveLocked() const {
    for (uint32_t i = 1; i < kSmokeMaxBullets; ++i) {
        const Bullet& b = smokeState_.bullets[i];
        if (b.intensity <= 0.0f) continue;
        const float speed = std::max(glm::length(b.velocity), 1e-3f);
        const float travelTime = std::max(b.pathLength, 1e-3f) / speed;
        const float age = (b.loopDuration > 0.0f)
            ? std::fmod(lastTime_ - b.phase, b.loopDuration)
            : (lastTime_ - b.phase);
        // Same live window as the shader (flight + 8 s wake grace).
        if (age >= 0.0f && age <= travelTime + 8.0f) return true;
    }
    return false;
}

void SdfRenderer::syncAutoBulletLocked() {
    // Single-flight: a live manual round suppresses the auto bullet until
    // it dies, so at most one bullet (auto XOR manual) is ever in flight.
    // Only writes on transitions, so steady state costs nothing.
    const float want = (config_.bullet.autoFire && !anyManualBulletLiveLocked()) ? 1.0f : 0.0f;
    if (smokeState_.bullets[0].intensity != want) {
        smokeState_.bullets[0].intensity = want;
        markSmokeSSBO();
    }
}

// H4: CPU side of the proxy-granularity tracer. Mirrors smokeBulletState()
// (SdfSmoke.glsl) per slot at the current lastTime_: looping rounds use the
// GLSL mod() convention (C++ fmod differs for negative arguments), one-shots
// use max(t - phase, 0). Bullets are already stored in the smoke-local frame,
// so the head needs no transform. Single-flight (auto XOR manual, slots 2..7
// always empty) guarantees at most one live head-on-path round: the first
// such slot wins, which is also the nearest along any ray. The fragment then
// tests this ONE sphere instead of looping 8 bullets; tracer-off/miss pixels
// pay one cached load + uniform branch. Caller holds sceneMutex.
// TODO: if multi-live rounds are ever allowed, stream the first N live heads
// (extend tracerMeta/tracerSphere to an array) instead of the first only.
void SdfRenderer::refreshTracerLocked() {
    const float t = lastTime_;
    bool found = false;
    glm::vec3 head{0.0f};
    float radius = 0.0f;
    for (uint32_t i = 0; i < kSmokeMaxBullets; ++i) {
        const Bullet& b = smokeState_.bullets[i];
        if (b.intensity <= 0.0f) continue;
        const float len = glm::length(b.velocity);
        const float speed = std::max(len, 1e-3f);
        const float pathLen = std::max(b.pathLength, 1e-3f);
        const float travelTime = pathLen / speed;
        float age = 0.0f;
        if (b.loopDuration > 0.0f) {
            const float loopDur = std::max(b.loopDuration, 1e-3f);
            const float loopT = t - std::floor(t / loopDur) * loopDur; // == GLSL mod()
            age = std::max(loopT - b.phase, 0.0f);
        } else {
            age = std::max(t - b.phase, 0.0f);
        }
        const float traveled = std::clamp(speed * age, 0.0f, pathLen);
        const bool headOnPath = (age <= travelTime + 0.05f);
        const bool live = (age <= travelTime + 8.0f);
        if (!live || !headOnPath) continue;
        const glm::vec3 dir = b.velocity / std::max(len, 1e-6f);
        head = b.start + dir * traveled;
        radius = std::max(std::max(b.radiusStart, b.radiusEnd), 0.3f);
        found = true;
        break; // single-flight: at most one live round
    }
    const glm::vec4 newSphere(head, radius);
    const float newValid = found ? 1.0f : 0.0f;
    if (smokeState_.tracerMeta.x != newValid || smokeState_.tracerSphere != newSphere) {
        smokeState_.tracerSphere = newSphere;
        smokeState_.tracerMeta = glm::vec4(newValid, 0.0f, 0.0f, 0.0f);
        markSmokeSSBO();
    }
}

void SdfRenderer::setSmokeEnabled(bool e) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (e == config_.smoke.enabled) return;
    config_.smoke.enabled = e;
    ensureSmokeScene();
    // Re-pack the tracer transform/gate: a disabled smoke has no scene to
    // composite the gold round against, so tracerActive drops to 0.
    refreshAutoBulletLocked();
    refreshMergedLocked();
}


void SdfRenderer::setSmokePosition(const glm::vec3& p) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    if (p == config_.smoke.pos) return;
    config_.smoke.pos = p;
    ensureSmokeScene();
    refreshAutoBulletLocked();
    refreshMergedLocked();
}


void SdfRenderer::setSmokeScale(float r) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(r, 8.0f, 1024.0f);
    if (v == config_.smoke.scale) return;
    config_.smoke.scale = v;
    ensureSmokeScene();
    refreshAutoBulletLocked();
    refreshMergedLocked();
}


void SdfRenderer::setSmokeGrowthDuration(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    // Growth must fit inside the loop, or expansion never completes and the
    // bullet-start invariant below cannot hold.
    config_.smoke.growthDuration = std::clamp(std::min(s, config_.smoke.loopDuration), 0.5f, 60.0f);
    smokeState_.tuning.growthDuration = config_.smoke.growthDuration;
    // The auto round starts only after expansion: its phase IS the growth
    // duration, so re-stamp it whenever growth changes (otherwise a tuned
    // growth leaves the bullet crossing an unformed cloud).
    refreshAutoBulletLocked();
    markSmokeSSBO();
}


void SdfRenderer::setSmokeLoopDuration(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.loopDuration = std::clamp(s, 2.0f, 120.0f);
    smokeState_.tuning.loopDuration = config_.smoke.loopDuration;
    // Keep growth inside the shortened loop for the same invariant.
    if (config_.smoke.growthDuration > config_.smoke.loopDuration) {
        config_.smoke.growthDuration = config_.smoke.loopDuration;
        smokeState_.tuning.growthDuration = config_.smoke.growthDuration;
        refreshAutoBulletLocked();
    }
    markSmokeSSBO();
}


void SdfRenderer::setSmokeDissipation(float d) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.dissipation = std::clamp(d, 0.0f, 2.0f);
    smokeState_.tuning.dissipation = config_.smoke.dissipation;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeNoiseScale(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.noiseScale = std::clamp(s, 0.001f, 0.2f);
    smokeState_.tuning.noiseScale = config_.smoke.noiseScale;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeNoiseStrength(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.noiseStrength = std::clamp(s, 0.0f, 2.0f);
    smokeState_.tuning.noiseStrength = config_.smoke.noiseStrength;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeNoiseWarp(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.noiseWarp = std::clamp(s, 0.0f, 2.0f);
    smokeState_.tuning.noiseWarp = config_.smoke.noiseWarp;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeWind(float speed, float angleDeg) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.windSpeed = std::clamp(speed, 0.0f, 60.0f);
    config_.smoke.windAngleDeg = angleDeg;
    const float rad = glm::radians(config_.smoke.windAngleDeg);
    smokeState_.tuning.wind.x = config_.smoke.windSpeed * std::cos(rad);
    smokeState_.tuning.wind.y = config_.smoke.windSpeed * std::sin(rad);
    markSmokeSSBO();
}



void SdfRenderer::setSmokeDensityScale(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.densityScale = std::clamp(s, 0.0f, 3.0f);
    smokeState_.tuning.densityScale = config_.smoke.densityScale;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeDensity(float d) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(d, 0.05f, 2.0f);
    if (v == config_.smoke.density) return;
    config_.smoke.density = v;
    ensureSmokeScene();
    refreshMergedLocked();
}


void SdfRenderer::setSmokeAbsorption(float a) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(a, 0.0f, 3.0f);
    if (v == config_.smoke.absorption) return;
    config_.smoke.absorption = v;
    ensureSmokeScene();
    refreshMergedLocked();
}


void SdfRenderer::setSmokeScattering(float s) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float v = std::clamp(s, 0.0f, 8.0f);
    if (v == config_.smoke.scattering) return;
    config_.smoke.scattering = v;
    ensureSmokeScene();
    refreshMergedLocked();
}


void SdfRenderer::setSmokeTunnel(float strength, float falloff) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.tunnelStrength = std::clamp(strength, 0.0f, 1.0f);
    smokeState_.tuning.tunnelStrength = config_.bullet.tunnelStrength;
    config_.bullet.tunnelFalloff = std::clamp(falloff, 0.5f, 100.0f);
    smokeState_.tuning.tunnelFalloff = config_.bullet.tunnelFalloff;
    markSmokeSSBO();
}



void SdfRenderer::setSmokeWake(float strength, float radius, float expansion, float length, float dissipation) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.wakeStrength = std::clamp(strength, 0.0f, 2.0f);
    smokeState_.tuning.wakeStrength = config_.bullet.wakeStrength;
    config_.bullet.wakeRadius = std::clamp(radius, 0.5f, 100.0f);
    smokeState_.tuning.wakeRadius = config_.bullet.wakeRadius;
    config_.bullet.wakeExpansion = std::clamp(expansion, 0.0f, 1.0f);
    smokeState_.tuning.wakeExpansion = config_.bullet.wakeExpansion;
    config_.bullet.wakeLength = std::clamp(length, 1.0f, 500.0f);
    smokeState_.tuning.wakeLength = config_.bullet.wakeLength;
    config_.bullet.wakeDissipation = std::clamp(dissipation, 0.05f, 3.0f);
    smokeState_.tuning.wakeDissipation = config_.bullet.wakeDissipation;
    markSmokeSSBO();
}






void SdfRenderer::setSmokeShock(float radius, float strength, float rippleAmp, float rippleFreq) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.pressureRadius = std::clamp(radius, 0.5f, 150.0f);
    smokeState_.tuning.pressureRadius = config_.bullet.pressureRadius;
    config_.bullet.pressureStrength = std::clamp(strength, 0.0f, 30.0f);
    smokeState_.tuning.pressureStrength = config_.bullet.pressureStrength;
    config_.bullet.rippleAmp = std::clamp(rippleAmp, 0.0f, 0.5f);
    smokeState_.tuning.rippleAmp = config_.bullet.rippleAmp;
    config_.bullet.rippleFreq = std::clamp(rippleFreq, 0.5f, 40.0f);
    smokeState_.tuning.rippleFreq = config_.bullet.rippleFreq;
    markSmokeSSBO();
}

void SdfRenderer::setSmokeHeatStrength(float strength) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.heatStrength = std::clamp(strength, 0.0f, 3.0f);
    smokeState_.tuning.heatStrength = config_.smoke.heatStrength;
    markSmokeSSBO();
}






void SdfRenderer::setSmokeTurbulence(float scale, float strength, float speed) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.turbScale = std::clamp(scale, 0.001f, 1.0f);
    smokeState_.tuning.turbScale = config_.bullet.turbScale;
    config_.bullet.turbStrength = std::clamp(strength, 0.0f, 10.0f);
    smokeState_.tuning.turbStrength = config_.bullet.turbStrength;
    config_.bullet.turbSpeed = std::clamp(speed, 0.0f, 10.0f);
    smokeState_.tuning.turbSpeed = config_.bullet.turbSpeed;
    markSmokeSSBO();
}


void SdfRenderer::setBulletGold(const glm::vec3& deep, const glm::vec3& bright,
                                float specPower, float specStrength, float fresnelBoost,
                                float warmFloor, float patternScale, float normalDistort) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.goldDeep = glm::clamp(deep, glm::vec3(0.0f), glm::vec3(4.0f));
    config_.bullet.goldBright = glm::clamp(bright, glm::vec3(0.0f), glm::vec3(4.0f));
    config_.bullet.goldSpecPower = std::clamp(specPower, 1.0f, 512.0f);
    config_.bullet.goldSpecStrength = std::clamp(specStrength, 0.0f, 10.0f);
    config_.bullet.goldFresnelBoost = std::clamp(fresnelBoost, 0.0f, 4.0f);
    config_.bullet.goldWarmFloor = std::clamp(warmFloor, 0.0f, 1.0f);
    config_.bullet.goldPatternScale = std::clamp(patternScale, 0.05f, 8.0f);
    config_.bullet.goldNormalDistort = std::clamp(normalDistort, 0.0f, 2.0f);
    smokeState_.tuning.goldDeep = config_.bullet.goldDeep;
    smokeState_.tuning.goldSpecPower = config_.bullet.goldSpecPower;
    smokeState_.tuning.goldBright = config_.bullet.goldBright;
    smokeState_.tuning.goldPatternScale = config_.bullet.goldPatternScale;
    smokeState_.tuning.goldSpecStrength = config_.bullet.goldSpecStrength;
    smokeState_.tuning.goldFresnelBoost = config_.bullet.goldFresnelBoost;
    smokeState_.tuning.goldWarmFloor = config_.bullet.goldWarmFloor;
    smokeState_.tuning.goldNormalDistort = config_.bullet.goldNormalDistort;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeColor(const glm::vec3& rgb) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.smokeColor = glm::clamp(rgb, glm::vec3(0.0f), glm::vec3(4.0f));
    smokeState_.tuning.smokeColor = config_.smoke.smokeColor;
    markSmokeSSBO();
}


void SdfRenderer::setSmokeShape(int shape) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const int v = std::clamp(shape, 0, kSmokeShapeFire);
    if (v == config_.smoke.shape) return;
    const bool wasFire = (config_.smoke.shape == kSmokeShapeFire);
    const bool isFire = (v == kSmokeShapeFire);
    config_.smoke.shape = v;
    smokeState_.tuning.shape = static_cast<uint32_t>(v);
    // Cloud/Sphere/Cube only change the shader-side envelope/density; the
    // Fire shape swaps the scene primitive (flame instead of smoke bomb), so
    // rebuild the smoke scene on either side of that transition.
    if (isFire || wasFire) {
        ensureSmokeScene();
        refreshMergedLocked();
    }
    // The tracer gate follows the shape (Fire has no bullets).
    refreshAutoBulletLocked();
    markSmokeSSBO();
}


void SdfRenderer::setSmokeRotation(float yawDeg, float pitchDeg, float rollDeg) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.yawDeg = yawDeg;
    config_.smoke.pitchDeg = pitchDeg;
    config_.smoke.rollDeg = rollDeg;
    // Rotation lives in the generic SdfModel (instance euler): rebuild the
    // instance and re-pack the local-space bullets so the world behavior is
    // unchanged. No shapeParams writes here anymore.
    ensureSmokeScene();
    refreshAutoBulletLocked();
    refreshMergedLocked();
}




void SdfRenderer::applySmokeEffectConfig(const SdfSmokeConfig& smoke,
                                         const SdfBulletConfig& bullet) {
    // Scene-affecting smoke shape/transform first (while still disabled or
    // rebuilding each change), then tuning, bullet template and finally the
    // enable gate so a disabled main scene stays empty and an enabled
    // Animation Studio sequence gets one final consistent scene rebuild.
    setSmokeShape(smoke.shape);
    setSmokePosition(smoke.pos);
    setSmokeScale(smoke.scale);
    setSmokeRotation(smoke.yawDeg, smoke.pitchDeg, smoke.rollDeg);
    setSmokeDensity(smoke.density);
    setSmokeAbsorption(smoke.absorption);
    setSmokeScattering(smoke.scattering);
    setSmokeLoopDuration(smoke.loopDuration);
    setSmokeGrowthDuration(smoke.growthDuration);
    setSmokeDissipation(smoke.dissipation);
    setSmokeNoiseScale(smoke.noiseScale);
    setSmokeNoiseStrength(smoke.noiseStrength);
    setSmokeNoiseWarp(smoke.noiseWarp);
    setSmokeWind(smoke.windSpeed, smoke.windAngleDeg);
    setSmokeDensityScale(smoke.densityScale);
    setSmokeTunnel(bullet.tunnelStrength, bullet.tunnelFalloff);
    setSmokeWake(bullet.wakeStrength, bullet.wakeRadius, bullet.wakeExpansion,
                 bullet.wakeLength, bullet.wakeDissipation);
    setSmokeShock(bullet.pressureRadius, bullet.pressureStrength, bullet.rippleAmp,
                  bullet.rippleFreq);
    setSmokeTurbulence(bullet.turbScale, bullet.turbStrength, bullet.turbSpeed);
    setSmokeShadow(smoke.shadowSamples, smoke.shadowStrength);
    setSmokeHeatStrength(smoke.heatStrength);
    setSmokeColor(smoke.smokeColor);
    setSmokeDebug(static_cast<uint32_t>(smoke.debugView));
    setBulletDefaults(bullet.radius, bullet.finalRadius, bullet.speed,
                      bullet.length, bullet.angleDeg, bullet.loopDuration);
    setBulletGold(bullet.goldDeep, bullet.goldBright, bullet.goldSpecPower,
                  bullet.goldSpecStrength, bullet.goldFresnelBoost,
                  bullet.goldWarmFloor, bullet.goldPatternScale,
                  bullet.goldNormalDistort);
    setAutoFire(bullet.autoFire);
    setSmokeEnabled(smoke.enabled);
}

void SdfRenderer::setSmokeShadow(int samples, float strength) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.smoke.shadowSamples = std::clamp(samples, 1, 8);
    smokeState_.tuning.shadowSamples = static_cast<uint32_t>(config_.smoke.shadowSamples);
    config_.smoke.shadowStrength = std::clamp(strength, 0.0f, 1.0f);
    smokeState_.tuning.shadowStrength = config_.smoke.shadowStrength;
    markSmokeSSBO();
}



void SdfRenderer::setBulletDefaults(float radiusStart, float radiusEnd, float speed,
                                    float length, float angleDeg, float loopDuration) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.radius = std::clamp(radiusStart, 0.5f, 100.0f);
    config_.bullet.finalRadius = std::clamp(radiusEnd, 0.5f, 100.0f);
    config_.bullet.speed = std::clamp(speed, 1.0f, 1000.0f);
    config_.bullet.length = std::clamp(length, 10.0f, 2000.0f);
    config_.bullet.angleDeg = angleDeg;
    config_.bullet.loopDuration = std::clamp(loopDuration, 1.0f, 60.0f);
    refreshAutoBulletLocked();
}





void SdfRenderer::setAutoFire(bool on) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    config_.bullet.autoFire = on;
    refreshAutoBulletLocked();
}


void SdfRenderer::fireBullet(float angleDeg) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    const float rad = glm::radians(angleDeg);
    const glm::vec3 dirW(std::cos(rad), 0.0f, std::sin(rad));
    const glm::vec3 startW = config_.smoke.pos - dirW * config_.smoke.scale;
    // Packed in the shape's local frame, like the auto round above.
    const glm::mat3 rInv = glm::transpose(smokeRotLocked());
    const glm::vec3 dir = rInv * dirW;
    const glm::vec3 start = rInv * (startW - config_.smoke.pos);
    // Single-flight: exactly one bullet at a time. Clear any previous manual
    // round (rapid firing can't stack tunnels) and stamp the single manual
    // slot; slot 0 stays the auto-loop template, suppressed below while the
    // manual round lives.
    for (uint32_t i = 1; i < kSmokeMaxBullets; ++i)
        smokeState_.bullets[i].intensity = 0.0f;
    Bullet& m = smokeState_.bullets[1];
    m.start = start;
    // One-shot: loopDuration 0 disables the per-bullet loop in the shader, so
    // the round flies once (born now: phase = lastTime_) and disappears;
    // intensity 1 marks it in flight.
    m.radiusStart = config_.bullet.radius;
    m.velocity = dir * config_.bullet.speed;
    m.pathLength = config_.bullet.length;
    m.radiusEnd = config_.bullet.finalRadius;
    m.loopDuration = 0.0f;
    m.intensity = 1.0f;
    m.phase = lastTime_;
    syncAutoBulletLocked();
    markSmokeSSBO();
    refreshTracerLocked(); // H4: the new round's head parks at traveled 0
}

void SdfRenderer::clearBullets() {
    std::lock_guard<std::mutex> lock(sceneMutex);
    for (uint32_t i = 1; i < kSmokeMaxBullets; ++i) {
        smokeState_.bullets[i].intensity = 0.0f; // intensity 0 = empty
    }
    markSmokeSSBO();
    refreshTracerLocked(); // H4: invalidate the packed sphere
}

uint32_t SdfRenderer::bulletSlotsUsed() const {
    std::lock_guard<std::mutex> lock(sceneMutex);
    // Count only bullets still in flight (or within the wake grace window):
    // one-shot manual bullets stay in their slot after the pass, so a raw
    // intensity test would over-report forever.
    uint32_t n = 0;
    for (uint32_t i = 1; i < kSmokeMaxBullets; ++i) {
        const Bullet& b = smokeState_.bullets[i];
        if (b.intensity <= 0.0f) continue;
        const float speed = std::max(glm::length(b.velocity), 1e-3f);
        const float pathLen = std::max(b.pathLength, 1e-3f);
        const float travelTime = pathLen / speed;
        const float age = (b.loopDuration > 0.0f)
            ? std::fmod(lastTime_ - b.phase, b.loopDuration)
            : (lastTime_ - b.phase);
        if (age <= travelTime + 8.0f) ++n;
    }
    return n;
}

// ─── Upload + barrier ────────────────────────────────────────────────────────

void SdfRenderer::writeSlotBinding(uint32_t slot, uint32_t binding, const Buffer& buf, VkDescriptorType type) {
    DescriptorWriter writer(app_->getDevice());
    writer.writeBuffer(sdfSets[slot], binding, type, buf.buffer, 0, VK_WHOLE_SIZE);
    writer.flush();
}

void SdfRenderer::ensureSlotCapacity(uint32_t slot) {
    SdfFrameSlot& f = slots[slot];
    const size_t maxRange = static_cast<size_t>(app_->getMaxStorageBufferRange());
    // M9: each scene vector is a staging/device-local pair. The staging twin
    // is the host-visible memcpy source (TRANSFER_SRC); the gpu twin is the
    // device-local march source (TRANSFER_DST + STORAGE) the descriptors
    // point at. Both grow together with headroom (mirrors
    // DebugSDFRenderer::ensureCullCapacity); clamps keep VK_WHOLE_SIZE under
    // maxStorageBufferRange. Rewritten only on (re)allocation, never per
    // frame, so the write cannot race a pending CB in steady state
    // (VUID-03047 discipline the depth refresh below also respects).
    auto growPair = [&](Buffer& stage, Buffer& gpu, uint32_t& cap, size_t elemSize,
                        size_t need, uint32_t binding) {
        if (need < 1) need = 1; // keep bindings valid even when the scene is empty
        if (need <= cap) return;
        // Grow with headroom (mirrors DebugSDFRenderer::ensureCullCapacity);
        // clamp so VK_WHOLE_SIZE never exceeds maxStorageBufferRange.
        size_t newCap = need + need / 4 + 64;
        const size_t maxFit = maxRange / elemSize;
        if (newCap > maxFit) newCap = maxFit;
        if (newCap < need) newCap = need; // single huge scene: validation may warn, still bind fully
        if (stage.buffer != VK_NULL_HANDLE)
            app_->resources.removeBufferVma(stage.buffer, stage.allocation);
        if (gpu.buffer != VK_NULL_HANDLE)
            app_->resources.removeBufferVma(gpu.buffer, gpu.allocation);
        stage = app_->createBuffer(static_cast<VkDeviceSize>(newCap * elemSize),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        // Device-local march source: createBuffer adds TRANSFER_DST for
        // non-host-visible buffers itself (VulkanApp::createBuffer), so the
        // copy target flag is covered by STORAGE here.
        gpu = app_->createBuffer(static_cast<VkDeviceSize>(newCap * elemSize),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        cap = static_cast<uint32_t>(newCap);
        // Bind the DEVICE-LOCAL twin: the march never reads host-visible.
        // Rewritten only on (re)allocation, never per frame, so the write
        // cannot race a pending CB in steady state.
        writeSlotBinding(slot, binding, gpu, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    };
    growPair(f.instance, f.gpuInstance, f.instanceCap, sizeof(SdfInstance), pendingScene_.instances().size(), 0);
    growPair(f.definition, f.gpuDefinition, f.definitionCap, sizeof(SdfDefinition), pendingScene_.definitions().size(), 1);
    growPair(f.material, f.gpuMaterial, f.materialCap, sizeof(SdfMaterial), pendingScene_.materials().size(), 2);
    growPair(f.container, f.gpuContainer, f.containerCap, sizeof(SdfContainer), pendingScene_.containers().size(), 3);
    growPair(f.gridCell, f.gpuGridCell, f.gridCellCap, sizeof(SdfGridCell), pendingScene_.cells().size(), 4);
    growPair(f.gridIndex, f.gpuGridIndex, f.gridIndexCap, sizeof(uint32_t), pendingScene_.indices().size(), 5);
    growPair(f.glyph, f.gpuGlyph, f.glyphCap, sizeof(SdfGlyphRecord), pendingScene_.glyphs().size(), 11);
}

void SdfRenderer::flushSlotUploads(uint32_t slot) {
    if (slot >= SDF_FRAMES) return;
    SdfFrameSlot& f = slots[slot];
    if (sceneDirtySlots_[slot]) {
        ensureSlotCapacity(slot);
        // M9: memcpy into the STAGING twins only (the march reads the gpu
        // twins). Byte counts are staged alongside so recordSlotCopies can
        // size the vkCmdCopyBuffer copies after the mutex is released.
        auto copy = [](Buffer& dst, const void* src, size_t bytes) {
            if (bytes == 0 || dst.mappedData == nullptr || src == nullptr) return;
            std::memcpy(dst.mappedData, src, bytes);
        };
        copy(f.instance, pendingScene_.instances().data(), pendingScene_.instances().size() * sizeof(SdfInstance));
        copy(f.definition, pendingScene_.definitions().data(), pendingScene_.definitions().size() * sizeof(SdfDefinition));
        copy(f.material, pendingScene_.materials().data(), pendingScene_.materials().size() * sizeof(SdfMaterial));
        copy(f.container, pendingScene_.containers().data(), pendingScene_.containers().size() * sizeof(SdfContainer));
        copy(f.gridCell, pendingScene_.cells().data(), pendingScene_.cells().size() * sizeof(SdfGridCell));
        copy(f.gridIndex, pendingScene_.indices().data(), pendingScene_.indices().size() * sizeof(uint32_t));
        copy(f.glyph, pendingScene_.glyphs().data(), pendingScene_.glyphs().size() * sizeof(SdfGlyphRecord));
        stagedBytes_[slot] = {
            static_cast<VkDeviceSize>(pendingScene_.instances().size() * sizeof(SdfInstance)),
            static_cast<VkDeviceSize>(pendingScene_.definitions().size() * sizeof(SdfDefinition)),
            static_cast<VkDeviceSize>(pendingScene_.materials().size() * sizeof(SdfMaterial)),
            static_cast<VkDeviceSize>(pendingScene_.containers().size() * sizeof(SdfContainer)),
            static_cast<VkDeviceSize>(pendingScene_.cells().size() * sizeof(SdfGridCell)),
            static_cast<VkDeviceSize>(pendingScene_.indices().size() * sizeof(uint32_t)),
            static_cast<VkDeviceSize>(pendingScene_.glyphs().size() * sizeof(SdfGlyphRecord)),
        };
        copiesPendingSlots_[slot] = true;
        sceneDirtySlots_[slot] = false;
        // (Grass material-only patch retired with SDF grass.)
    }
    if (paramsDirtySlots_[slot]) {
        if (f.params.mappedData != nullptr)
            std::memcpy(f.params.mappedData, &params_, sizeof(params_));
        paramsFlushedFrame_[slot] = currentFrameIndex_;
        paramsDirtySlots_[slot] = false;
    }
    // Glyph atlas: copy the complete R16_UNORM image into this slot's staging
    // buffer only when the text build produced a new revision. The actual
    // image copy is recorded in recordSlotCopies() (transfer queue stage).
    if (const std::shared_ptr<const SdfGlyphAtlas>& atlas = pendingScene_.glyphAtlas()) {
        if (atlas->width > 0u && atlas->height > 0u &&
            f.glyphAtlasRevision != atlas->revision) {
            ensureGlyphAtlasSlot(slot, atlas->width, atlas->height);
            const size_t bytes = static_cast<size_t>(atlas->width) *
                                 static_cast<size_t>(atlas->height) * sizeof(uint16_t);
            if (f.glyphAtlasStaging.mappedData != nullptr &&
                f.glyphAtlasStagingSize >= bytes &&
                atlas->pixels.size() >= bytes / sizeof(uint16_t)) {
                std::memcpy(f.glyphAtlasStaging.mappedData, atlas->pixels.data(), bytes);
                f.glyphAtlasCopyPending = true;
                f.glyphAtlasRevision = atlas->revision;
            }
        }
    }
}

void SdfRenderer::flushSmokeUpload(uint32_t slot) {
    if (slot >= SDF_FRAMES) return;
    SdfFrameSlot& f = slots[slot];
    if (!smokeDirtySlots_[slot]) return;
    if (f.smoke.mappedData != nullptr)
        std::memcpy(f.smoke.mappedData, &smokeState_, sizeof(smokeState_));
    smokeFlushedFrame_[slot] = currentFrameIndex_;
    smokeDirtySlots_[slot] = false;
}

// M9: stage -> device-local copies for this slot, recorded once per frame
// (the first command buffer consumes copiesPendingSlots_; later CBs the same
// frame only re-record the visibility barrier in
// recordHostToShaderBarrier). Two Sync2 barriers bracket the copies, each
// documented: (1) HOST writes (the flush memcpys above, same-thread
// writes happen-before submit) -> TRANSFER reads, so the copy sees staged
// bytes even on non-coherent heaps; (2) TRANSFER writes -> shader reads, so
// the draws below sample copied bytes. Called OUTSIDE a render pass (buffer
// barriers are illegal inside vkCmdBeginRendering scope).
void SdfRenderer::recordSlotCopies(VkCommandBuffer cmd, uint32_t slot) {
    if (slot >= SDF_FRAMES || cmd == VK_NULL_HANDLE) return;
    SdfFrameSlot& f = slots[slot];
    const bool sceneCopy = copiesPendingSlots_[slot];
    const bool atlasCopy = f.glyphAtlasCopyPending &&
        f.glyphAtlasStaging.buffer != VK_NULL_HANDLE &&
        f.glyphAtlasImage != VK_NULL_HANDLE;
    if (!sceneCopy && !atlasCopy) return;
    if (sceneCopy) copiesPendingSlots_[slot] = false;

    const VkBuffer stages[7] = {f.instance.buffer, f.definition.buffer, f.material.buffer,
                                f.container.buffer, f.gridCell.buffer, f.gridIndex.buffer,
                                f.glyph.buffer};
    const VkBuffer gpus[7] = {f.gpuInstance.buffer, f.gpuDefinition.buffer, f.gpuMaterial.buffer,
                              f.gpuContainer.buffer, f.gpuGridCell.buffer, f.gpuGridIndex.buffer,
                              f.gpuGlyph.buffer};
    // (1) HOST -> TRANSFER availability for the staging sources just memcpyd.
    if (sceneCopy) {
        VkBufferMemoryBarrier2 avail[7]{};
        uint32_t n = 0;
        for (int i = 0; i < 7; ++i) {
            if (stages[i] == VK_NULL_HANDLE || stagedBytes_[slot][i] == 0) continue;
            avail[n].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            avail[n].srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
            avail[n].srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
            avail[n].dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            avail[n].dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
            avail[n].buffer = stages[i];
            avail[n].offset = 0;
            avail[n].size = VK_WHOLE_SIZE;
            ++n;
        }
        if (n > 0) {
            VkDependencyInfo dep{};
            dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
            dep.bufferMemoryBarrierCount = n;
            dep.pBufferMemoryBarriers = avail;
            vkCmdPipelineBarrier2(cmd, &dep);
        }
        // The copies themselves (staged byte counts captured under sceneMutex).
        for (int i = 0; i < 7; ++i) {
            if (stages[i] == VK_NULL_HANDLE || gpus[i] == VK_NULL_HANDLE) continue;
            const VkDeviceSize bytes = stagedBytes_[slot][i];
            if (bytes == 0) continue;
            VkBufferCopy region{};
            region.srcOffset = 0;
            region.dstOffset = 0;
            region.size = bytes;
            vkCmdCopyBuffer(cmd, stages[i], gpus[i], 1, &region);
        }
        sceneCopiedFrame_[slot] = currentFrameIndex_;
    }

    if (atlasCopy) {
        // HOST -> TRANSFER for the atlas staging buffer, then layout
        // transitions bracket the buffer->image copy. The final transition
        // also provides the TRANSFER -> FRAGMENT dependency for the sample.
        VkBufferMemoryBarrier2 avail{};
        avail.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        avail.srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        avail.srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        avail.dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
        avail.dstAccessMask = VK_ACCESS_2_TRANSFER_READ_BIT;
        avail.buffer = f.glyphAtlasStaging.buffer;
        avail.offset = 0;
        avail.size = VK_WHOLE_SIZE;
        VkDependencyInfo dep{};
        dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
        dep.bufferMemoryBarrierCount = 1;
        dep.pBufferMemoryBarriers = &avail;
        vkCmdPipelineBarrier2(cmd, &dep);

        app_->recordTransitionImageLayoutLayer(cmd, f.glyphAtlasImage,
            VK_FORMAT_R16_UNORM, f.glyphAtlasLayout,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 0, 1);
        f.glyphAtlasLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;

        VkBufferImageCopy region{};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {f.glyphAtlasWidth, f.glyphAtlasHeight, 1};
        vkCmdCopyBufferToImage(cmd, f.glyphAtlasStaging.buffer, f.glyphAtlasImage,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        app_->recordTransitionImageLayoutLayer(cmd, f.glyphAtlasImage,
            VK_FORMAT_R16_UNORM, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        f.glyphAtlasLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        f.glyphAtlasCopyPending = false;
    }
    // (2) TRANSFER -> SHADER visibility for the scene buffers is recorded in
    // recordHostToShaderBarrier below (same CB, right after the copies), and
    // re-recorded by every later CB of this frame from copiedFrame_. The atlas
    // copy carries its own final transition.
}

void SdfRenderer::refreshDepthBinding(uint32_t slot) {
    if (depthSampler == VK_NULL_HANDLE) return;
    DescriptorWriter writer(app_->getDevice());
    bool wrote = false;
    if (pendingDepthView_ != VK_NULL_HANDLE && boundDepthViews_[slot] != pendingDepthView_) {
        writer.writeImage(sdfSets[slot], 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            depthSampler, pendingDepthView_, pendingDepthLayout_);
        boundDepthViews_[slot] = pendingDepthView_;
        wrote = true;
    }
    // Binding 9 is rewritten only when the water view handle changes (the
    // enabled flag lives in the params UBO, not the descriptor).
    if (pendingWaterDepthView_ != VK_NULL_HANDLE &&
        boundWaterDepthViews_[slot] != pendingWaterDepthView_) {
        writer.writeImage(sdfSets[slot], 9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
            depthSampler, pendingWaterDepthView_, pendingWaterDepthLayout_);
        boundWaterDepthViews_[slot] = pendingWaterDepthView_;
        wrote = true;
    }
    if (wrote) writer.flush();
}

void SdfRenderer::recordHostToShaderBarrier(VkCommandBuffer cmd, uint32_t slot) const {
    // M9: barrier ONLY for payload written/copied this frame (tracked by
    // paramsFlushedFrame_/smokeFlushedFrame_/sceneCopiedFrame_). Steady-state
    // frames record nothing: the old code emitted an unconditional 8-entry
    // HOST_WRITE -> VERTEX|FRAGMENT barrier (VK_WHOLE_SIZE on all 8 buffers)
    // up to 3x per frame per slot (shadow cascades + cull CB + SDF CB).
    // Same-thread writes happen-before submit; this Sync2 barrier makes them
    // visible to the shader stages on the recording queue. NULL handles are
    // skipped (a slot whose buffers were never allocated must not emit a
    // barrier entry — VUID forbids VK_NULL_HANDLE there). Each CB/queue
    // records its own: a barrier on the cull CB does not order the SDF CB.
    if (slot >= SDF_FRAMES || cmd == VK_NULL_HANDLE) return;
    const bool paramsFresh = (paramsFlushedFrame_[slot] == currentFrameIndex_);
    const bool smokeFresh = (smokeFlushedFrame_[slot] == currentFrameIndex_);
    const bool sceneFresh = (sceneCopiedFrame_[slot] == currentFrameIndex_);
    if (!paramsFresh && !smokeFresh && !sceneFresh) return;
    const SdfFrameSlot& f = slots[slot];
    // 2 small host-visible entries (params UBO + smoke SSBO) + 7
    // device-local scene entries (transfer copies, not host writes).
    VkBuffer hostBufs[2] = {f.params.buffer, f.smoke.buffer};
    const bool hostFresh[2] = {paramsFresh, smokeFresh};
    VkBuffer gpuBufs[7] = {f.gpuInstance.buffer, f.gpuDefinition.buffer, f.gpuMaterial.buffer,
                           f.gpuContainer.buffer, f.gpuGridCell.buffer, f.gpuGridIndex.buffer,
                           f.gpuGlyph.buffer};
    VkBufferMemoryBarrier2 barriers[9]{};
    uint32_t n = 0;
    for (int i = 0; i < 2; ++i) {
        if (!hostFresh[i] || hostBufs[i] == VK_NULL_HANDLE) continue;
        barriers[n].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
        barriers[n].srcStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        barriers[n].srcAccessMask = VK_ACCESS_2_HOST_WRITE_BIT;
        barriers[n].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
        barriers[n].dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
        barriers[n].buffer = hostBufs[i];
        barriers[n].offset = 0;
        barriers[n].size = VK_WHOLE_SIZE;
        ++n;
    }
    if (sceneFresh) {
        for (int i = 0; i < 7; ++i) {
            if (gpuBufs[i] == VK_NULL_HANDLE) continue;
            // H6 (report 27): only vectors copied this frame need the
            // TRANSFER -> shader barrier (material-only uploads copy one
            // twin); full uploads stage all seven, so they are unaffected.
            if (stagedBytes_[slot][i] == 0) continue;
            barriers[n].sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2;
            barriers[n].srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
            barriers[n].srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            barriers[n].dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            barriers[n].dstAccessMask = VK_ACCESS_2_SHADER_READ_BIT;
            barriers[n].buffer = gpuBufs[i];
            barriers[n].offset = 0;
            barriers[n].size = VK_WHOLE_SIZE;
            ++n;
        }
    }
    if (n == 0) return;
    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.bufferMemoryBarrierCount = n;
    dep.pBufferMemoryBarriers = barriers;
    vkCmdPipelineBarrier2(cmd, &dep);
}

void SdfRenderer::prepareCull(VkCommandBuffer cmd) {
    if (app_ == nullptr) return;
    const uint32_t slot = currentFrame_ % SDF_FRAMES;
    {
        std::lock_guard<std::mutex> lock(sceneMutex);
        flushSlotUploads(slot);
        flushSmokeUpload(slot);
        // Depth-binding refresh (bindings 7/9): normally done on the main
        // thread by refreshFrameBindings BEFORE the grass shadow pass records
        // (the shadow CB binds this set; vkUpdateDescriptorSets is illegal
        // while a pending CB references it — VUID 03047). Only refresh here
        // when that did not run this frame (shadows disabled).
        if (bindingsFrame_ != currentFrameIndex_) {
            bindingsFrame_ = currentFrameIndex_;
            refreshDepthBinding(slot);
        }
    }
    if (stats_.containerCount == 0) return;
    // M9: copies once per frame (first CB consumes copiesPending), then this
    // CB's own visibility barrier (early-outs when nothing staged/copied or
    // flushed this frame).
    recordSlotCopies(cmd, slot);
    recordHostToShaderBarrier(cmd, slot);
}

void SdfRenderer::refreshFrameBindings(uint32_t frameIdx) {
    std::lock_guard<std::mutex> lock(sceneMutex);
    setFrame(frameIdx);
    const uint32_t slot = currentFrame_ % SDF_FRAMES;
    if (bindingsFrame_ == currentFrameIndex_) return;
    bindingsFrame_ = currentFrameIndex_;
    refreshDepthBinding(slot);
}

// Grass-only shadow cascade retired (no-op stubs in header).

// ─── Draw ────────────────────────────────────────────────────────────────────

void SdfRenderer::readProfile(uint32_t frameIdx) {
    const uint32_t slot = frameIdx % SDF_FRAMES;
    if (profileBuffers_[slot].mappedData == nullptr) return;
    const auto* pc = static_cast<const SdfProfileCounters*>(profileBuffers_[slot].mappedData);
    if (pc->enabled == 0u) return; // counters off: keep the last snapshot
    stats_.lastFragments = pc->rays;
    stats_.lastMarchSteps = pc->steps;
    stats_.lastCellVisits = pc->cellVisits;
    stats_.lastCandidateEvals = pc->candidates;
    stats_.lastHits = pc->hits;
}

void SdfRenderer::render(VulkanApp* app, VkCommandBuffer& cmd, VkDescriptorSet mainDescriptorSet, uint32_t frameIdx, bool enabled) {
    const uint32_t slot = frameIdx % SDF_FRAMES;
    currentFrame_ = slot;

    // March counters: reset this slot's buffer and gate the shader atomics.
    // The slot's previous use is fenced (frame-slot wait in drawFrame), so the
    // mapped reset never races the GPU atomics or readProfile()'s snapshot
    // (readProfile runs on the frame thread before this frame's task).
    if (profileBuffers_[slot].mappedData != nullptr) {
        auto* pc = static_cast<SdfProfileCounters*>(profileBuffers_[slot].mappedData);
        *pc = SdfProfileCounters{};
        pc->enabled = (profileCountersSupported_ &&
                       profileCountersEnabled_.load(std::memory_order_relaxed)) ? 1u : 0u;
    }

    VkImageView colorView = getSdfColorView(frameIdx);
    VkImageView depthView = getSdfDepthView(frameIdx);
    if (colorView == VK_NULL_HANDLE || depthView == VK_NULL_HANDLE) return;

    VkImage colorImg = getSdfColorImage(frameIdx);
    VkImage depthImg = getSdfDepthImage(frameIdx);
    VkImageLayout colorOld = getSdfColorLayout(frameIdx);
    VkImageLayout depthOld = getSdfDepthLayout(frameIdx);
    app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), colorOld, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
    setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    // ── Solid depth pre-load (hardware depth test against rasterized solid) ──
    // Copy this frame's rasterized solid depth into the SDF depth attachment
    // before the pass. The SDF pipeline keeps depth test/write on with
    // LESS_OR_EQUAL, so any SDF fragment whose marched hit (gl_FragDepth) is
    // behind the solid surface is rejected at raster time: grass/fire/smoke
    // cannot draw through terrain even if the in-shader tExit clamp or the
    // composite depth test were bypassed. The same solid depth is sampled
    // (set=1 binding 7) by the shader afterwards, so it is transitioned back
    // to SHADER_READ_ONLY before the draws. Fallback (no solid depth image):
    // clear the SDF depth exactly as before.
    VkImage solidDepthImage = VK_NULL_HANDLE;
    uint32_t solidDepthW = 0, solidDepthH = 0;
    {
        std::lock_guard<std::mutex> lock(sceneMutex);
        solidDepthImage = pendingDepthImage_;
        solidDepthW = pendingDepthWidth_;
        solidDepthH = pendingDepthHeight_;
    }
    // M11: coverage decision BEFORE any transition or copy, so an idle pass
    // (disabled, gated, no pipeline, empty scene, missing buffers) skips the
    // solid-depth preload below and records clear-only (see the !marching
    // early-out after beginRendering). Folds both legacy early-outs,
    // including the slot-buffer null check.
    const uint32_t instanceCount = stats_.containerCount;
    SdfFrameSlot& f = slots[slot];
    const bool marching = enabled &&
        (rayMarchingEnabled_.load(std::memory_order_relaxed) ||
         textMarching_.load(std::memory_order_relaxed) ||
         vegetationMarching_.load(std::memory_order_relaxed)) &&
        pipeline != VK_NULL_HANDLE && instanceCount > 0 &&
        vertexBuffer.buffer != VK_NULL_HANDLE && indexBuffer.buffer != VK_NULL_HANDLE && indexCount > 0 &&
        f.gpuInstance.buffer != VK_NULL_HANDLE;
    // M10: pay the full-screen solid-depth copy only when it can reject
    // fragments — i.e. we will march AND at least one container projects
    // onto the screen (cheap CPU 2D NDC test from merged container AABBs).
    // The in-shader tExit clamp + composite depth test stay as backstops.
    // TODO(M10-step2, report 25): copy at raycastPixelSize resolution
    // instead of full (needs target resize + shader UV remap; not attempted
    // without a running A/B).
    const bool depthPreloaded = marching &&
        (solidDepthImage != VK_NULL_HANDLE && solidDepthW > 0 && solidDepthH > 0) &&
        containersOverlapScreen();
    if (depthPreloaded) {
        // solid: SHADER_READ_ONLY -> TRANSFER_SRC
        app->recordTransitionImageLayoutLayer(cmd, solidDepthImage, VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, 1, 0, 1);
        // sdf: previous layout -> TRANSFER_DST
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT,
            depthOld, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, 0, 1);
        VkImageCopy region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        region.dstSubresource = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1};
        region.extent = {std::min(sdfRenderWidth, solidDepthW), std::min(sdfRenderHeight, solidDepthH), 1};
        vkCmdCopyImage(cmd, solidDepthImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                       depthImg, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        // solid: back to SHADER_READ_ONLY for the binding-7 sampling below.
        app->recordTransitionImageLayoutLayer(cmd, solidDepthImage, VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        // sdf: TRANSFER_DST -> depth attachment (loaded, not cleared).
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
    } else {
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT,
            depthOld, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
    }
    setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL);

    VkClearValue colorClear{}; colorClear.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
    if (depthPreloaded) {
        RendererUtils::beginColorDepthPassLoadDepth(cmd, colorView, depthView,
            sdfRenderWidth, sdfRenderHeight, colorClear);
    } else {
        VkClearValue depthClear{}; depthClear.depthStencil = {1.0f, 0};
        RendererUtils::beginColorDepthPass(cmd, colorView, depthView,
            sdfRenderWidth, sdfRenderHeight, colorClear, depthClear);
    }

    // Nothing to march (disabled, gated, no pipeline yet, empty scene):
    // clear only, then SRO. End-state layouts match the draw path exactly,
    // and the solid-depth preload above was already skipped (M10/M11), so a
    // skipped frame leaves stable clear + SHADER_READ_ONLY targets.
    if (!marching) {
        vkCmdEndRendering(cmd);
        app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
        setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        stats_.lastDrawInstances = 0;
        return;
    }

    // HOST -> shader barrier, repeated here even though prepareCull recorded
    // one: prepareCull's barrier lives on the cull CB, which may be a
    // different command buffer/queue; without this the draw can read
    // pre-upload state. Same pattern as DebugSDFRenderer::render.
    // M9: copies were already recorded by prepareCull
    // (copiesPending consumed there, so this records no second copy); this
    // barrier covers cross-CB visibility for the payload staged/copied or
    // flushed this frame and early-outs in steady state. The device-local
    // gpu twins are what the draw reads (descriptors were repointed there in
    // ensureSlotCapacity), so march samples never touch the host-visible
    // heap. TODO(M12-distance): per-container step scaling needs a draw
    // split (one instanced draw, one global budget) — tier-only until then.
    recordSlotCopies(cmd, slot);
    recordHostToShaderBarrier(cmd, slot);

    // C1: bind the surface variant for surface/transparent modes when it
    // exists (same layout + descriptor sets, so the bind is interchangeable;
    // generic stays the fallback for volume/emissive and for a missing
    // variant module). renderMode_ is written under sceneMutex — copy it out
    // under the same lock (short critical section, as above).
    VkPipeline activePipeline = pipeline;
    {
        std::lock_guard<std::mutex> lock(sceneMutex);
        if ((renderMode_ == RenderMode::Surface || renderMode_ == RenderMode::Transparent) &&
            pipelineSurface != VK_NULL_HANDLE) {
            activePipeline = pipelineSurface;
        }
    }

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, activePipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, activePipeline);

    VkDescriptorSet descriptorSets[] = {mainDescriptorSet, sdfSets[slot]};
    if (cmdState) cmdState->bindGraphicsDescriptorSets(cmd, pipelineLayout, 0, 2, descriptorSets, 0, nullptr);
    else vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout,
        0, 2, descriptorSets, 0, nullptr);

    // L14 (report 27): push the profiler gate (the same 0/1 written into the
    // counters buffer above); the fragment reads it instead of loading
    // sdfCounters[5] per invocation. Raw push: push constants are layout
    // state, valid on any command buffer.
    {
        uint32_t profGate = 0u;
        if (profileBuffers_[slot].mappedData != nullptr)
            profGate = static_cast<const SdfProfileCounters*>(profileBuffers_[slot].mappedData)->enabled;
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(uint32_t), &profGate);
    }

    const VkBuffer vertexBuffers[] = {vertexBuffer.buffer};
    const VkDeviceSize offsets[] = {0};
    vkCmdBindVertexBuffers(cmd, 0, 1, vertexBuffers, offsets);
    vkCmdBindIndexBuffer(cmd, indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);

    // One proxy cube per container; the vertex shader maps [0,1]^3 onto
    // containers[gl_InstanceIndex].boundsMin/Max (instance buffer carries the
    // traversal payload for the fragment stage).
    vkCmdDrawIndexed(cmd, indexCount, instanceCount, 0, 0, 0);
    stats_.lastDrawInstances = instanceCount;
    // lastCellVisits / lastFragments stay 0 (stubs until a query pool is wired).

    vkCmdEndRendering(cmd);
    app->recordTransitionImageLayoutLayer(cmd, colorImg, app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    app->recordTransitionImageLayoutLayer(cmd, depthImg, VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
    setSdfColorLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    setSdfDepthLayout(frameIdx, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// Grass-only shadow draw retired (no-op stub in header).

// ─── Targets / lifecycle ─────────────────────────────────────────────────────

void SdfRenderer::createRenderTargets(VulkanApp* app, uint32_t width, uint32_t height) {
    if (sdfRenderWidth == width && sdfRenderHeight == height && sdfColorImages[0] != VK_NULL_HANDLE) {
        return; // Already created at this size
    }

    destroyRenderTargets(app);

    sdfRenderWidth = width;
    sdfRenderHeight = height;
    {
        // Ray-cast quality needs gl_FragCoord -> UV: stream the target's
        // inverse size with the other params (write-on-change via the dirty
        // flags; resize is the only writer besides init).
        std::lock_guard<std::mutex> lock(sceneMutex);
        params_.invScreenSize = glm::vec2(
            width > 0 ? 1.0f / static_cast<float>(width) : 0.0f,
            height > 0 ? 1.0f / static_cast<float>(height) : 0.0f);
        paramsDirtySlots_.fill(true);
    }

    VkDevice device = app->getDevice();

    auto createImage = [&](VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect,
                           VkImage& image, VmaAllocation& allocation, VkDeviceMemory& memory, VkImageView& view) {
        RendererUtils::createImage2DWithVma(device, app, width, height, format, usage, aspect,
                                            "SdfRenderer: offscreen", image, allocation, memory, view);
    };

    for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
        createImage(app->getSwapchainImageFormat(),
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT,
                    sdfColorImages[i], sdfColorAllocations[i], sdfColorMemories[i], sdfColorImageViews[i]);
        if (sdfColorImages[i] != VK_NULL_HANDLE && app) {
            app->transitionImageLayoutLayer(sdfColorImages[i], app->getSwapchainImageFormat(),
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->setImageLayoutTracked(sdfColorImages[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 0, 1);
            sdfColorImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }

        createImage(VK_FORMAT_D32_SFLOAT,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
                    VK_IMAGE_ASPECT_DEPTH_BIT,
                    sdfDepthImages[i], sdfDepthAllocations[i], sdfDepthMemories[i], sdfDepthImageViews[i]);
        if (sdfDepthImages[i] != VK_NULL_HANDLE && app) {
            app->transitionImageLayoutLayer(sdfDepthImages[i], VK_FORMAT_D32_SFLOAT,
                VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 1, 0, 1);
            app->setImageLayoutTracked(sdfDepthImages[i], VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL, 0, 1);
            sdfDepthImageLayouts[i] = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        }

        // Binding 7 placeholder: sample our own depth until setSceneDepth()
        // provides the main scene depth. Written once here (not per frame).
        boundDepthViews_[i] = VK_NULL_HANDLE;
        if (sdfDepthImageViews[i] != VK_NULL_HANDLE && depthSampler != VK_NULL_HANDLE &&
            sdfSets[i] != VK_NULL_HANDLE) {
            DescriptorWriter writer(app->getDevice());
            writer.writeImage(sdfSets[i], 7, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                depthSampler, sdfDepthImageViews[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            // Binding 9 (water depth) placeholder: same self-depth view so the
            // set is complete before the first setWaterDepth(); the shader
            // only samples it while params_.waterDepthEnabled > 0.5, so the
            // placeholder is never read as water.
            writer.writeImage(sdfSets[i], 9, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                depthSampler, sdfDepthImageViews[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
            writer.flush();
            boundDepthViews_[i] = sdfDepthImageViews[i];
            boundWaterDepthViews_[i] = sdfDepthImageViews[i];
            // A later setSceneDepth() with a different view replaces this via refreshDepthBinding().
            if (pendingDepthView_ != VK_NULL_HANDLE && pendingDepthView_ != sdfDepthImageViews[i])
                boundDepthViews_[i] = VK_NULL_HANDLE; // force refresh to the pending view
            if (pendingWaterDepthView_ != VK_NULL_HANDLE &&
                pendingWaterDepthView_ != sdfDepthImageViews[i])
                boundWaterDepthViews_[i] = VK_NULL_HANDLE;
        }
    }

    // The placeholder writes above (re)point bindings 7/9 at the SDF's own
    // depth for every slot. Invalidate the per-frame refresh gate so the next
    // refreshFrameBindings() re-points them at the real solid/water views even
    // when the app frame index did not advance: recreateSwapchain() returns
    // before incrementing currentFrame on the present path, so the next frame
    // reuses the same index and would otherwise skip the refresh, drawing with
    // the placeholders while the SDF depth is the depth attachment
    // (VUID-00344 layout mismatch).
    {
        std::lock_guard<std::mutex> lock(sceneMutex);
        bindingsFrame_ = 0xFFFFFFFFu;
    }

    // The composite samples the SDF volume colour/depth targets every frame, even
    // when the SDF task is elided (idle/disabled). Clear freshly created
    // targets once and leave them in SHADER_READ_ONLY so an elided first frame
    // never samples undefined image memory.
    app->runSingleTimeCommands([&](VkCommandBuffer cmd) {
        for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
            if (sdfColorImages[i] == VK_NULL_HANDLE || sdfDepthImages[i] == VK_NULL_HANDLE) continue;
            app->recordTransitionImageLayoutLayer(cmd, sdfColorImages[i],
                app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, 1, 0, 1);
            VkRenderingAttachmentInfo color{};
            color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            color.imageView = sdfColorImageViews[i];
            color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            color.clearValue.color = {{0.0f, 0.0f, 0.0f, 0.0f}};
            VkRenderingAttachmentInfo depth{};
            depth.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
            depth.imageView = sdfDepthImageViews[i];
            depth.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
            depth.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            depth.clearValue.depthStencil = {1.0f, 0};
            VkRenderingInfo info{};
            info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
            info.renderArea.offset = {0, 0};
            info.renderArea.extent = {width, height};
            info.layerCount = 1;
            info.colorAttachmentCount = 1;
            info.pColorAttachments = &color;
            info.pDepthAttachment = &depth;
            vkCmdBeginRendering(cmd, &info);
            vkCmdEndRendering(cmd);
            app->recordTransitionImageLayoutLayer(cmd, sdfColorImages[i],
                app->getSwapchainImageFormat(), VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            app->recordTransitionImageLayoutLayer(cmd, sdfDepthImages[i],
                VK_FORMAT_D32_SFLOAT, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, 1, 0, 1);
            sdfColorImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            sdfDepthImageLayouts[i] = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
    });

    std::cout << "[SdfRenderer] Created offscreen render targets " << width << "x" << height << std::endl;
}

void SdfRenderer::destroyRenderTargets(VulkanApp* app) {
    (void)app;
    for (uint32_t i = 0; i < SDF_FRAMES; ++i) {
        sdfColorImages[i] = VK_NULL_HANDLE;
        sdfColorAllocations[i] = VK_NULL_HANDLE;
        sdfColorMemories[i] = VK_NULL_HANDLE;
        sdfColorImageViews[i] = VK_NULL_HANDLE;
        sdfDepthImages[i] = VK_NULL_HANDLE;
        sdfDepthAllocations[i] = VK_NULL_HANDLE;
        sdfDepthMemories[i] = VK_NULL_HANDLE;
        sdfDepthImageViews[i] = VK_NULL_HANDLE;
        boundDepthViews_[i] = VK_NULL_HANDLE;
        boundWaterDepthViews_[i] = VK_NULL_HANDLE;
    }
}

void SdfRenderer::cleanup(VulkanApp* app) {
    (void)app;
    vertexBuffer = {};
    indexBuffer = {};
    indexCount = 0;
    for (auto& s : slots) {
        s.instance = {};
        s.definition = {};
        s.material = {};
        s.container = {};
        s.gridCell = {};
        s.gridIndex = {};
        s.glyph = {};
        s.gpuGlyph = {};
        s.params = {};
        s.smoke = {};
        s.glyphAtlasStaging = {};
        s.glyphAtlasImage = VK_NULL_HANDLE;
        s.glyphAtlasAllocation = VK_NULL_HANDLE;
        s.glyphAtlasView = VK_NULL_HANDLE;
        s.glyphAtlasWidth = s.glyphAtlasHeight = 0u;
        s.glyphAtlasRevision = 0u;
        s.glyphAtlasStagingSize = 0u;
        s.glyphAtlasCopyPending = false;
        s.instanceCap = s.definitionCap = s.materialCap = 0;
        s.containerCap = s.gridCellCap = s.gridIndexCap = s.glyphCap = 0;
    }
    depthSampler = VK_NULL_HANDLE;
    glyphAtlasSampler = VK_NULL_HANDLE;
    for (auto& pb : profileBuffers_) pb = {};
    stats_ = SdfStats{};
    app_ = nullptr;
}
