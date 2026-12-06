#include "OctreeRaymarchRenderer.hpp"

#include <chrono>

#include "../RendererUtils.hpp"
#include "../DescriptorAllocator.hpp"
#include "../DescriptorWriter.hpp"
#include "../CommandBufferState.hpp"
#include "../../pipeline/ShaderStage.hpp"
#include "../../includes/debug/DebugMode.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {
constexpr size_t kNodeBytes = sizeof(OctreeRaymarchNode);
constexpr size_t kPayloadBytes = sizeof(OctreeRaymarchPayload);
} // namespace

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
    app_ = app;
    revisions_.reserve(4);

    DescriptorAllocator descAlloc{app->getDevice(), app};

    // Set=2: binding 0 = node table, binding 1 = layer roots, binding 2 =
    // derived QEF payload. Bindings 0 and 2 are read by the fragment march and
    // written by the payload derive compute pass, so their stage masks span
    // both stages; binding 1 stays fragment-only.
    VkDescriptorSetLayoutBinding bindings[3]{};
    for (uint32_t b = 0; b < 3; ++b) {
        bindings[b].binding = b;
        bindings[b].descriptorCount = 1;
        bindings[b].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        bindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[0].stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
    bindings[2].stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
    setLayout_ = descAlloc.createLayout(bindings, 3, 0, nullptr,
                                        "OctreeRaymarchRenderer: set2 layout");

    VkDescriptorPoolSize poolSize{};
    poolSize.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    poolSize.descriptorCount = 3u * RAYMARCH_FRAMES;
    VkDescriptorPool pool = descAlloc.createPool(
        &poolSize, 1, RAYMARCH_FRAMES, 0, "OctreeRaymarchRenderer: pool");
    descAlloc.allocateSets(pool, setLayout_, RAYMARCH_FRAMES, sets_.data(),
                           "OctreeRaymarchRenderer: set");

    // The revision buffers are allocated lazily in upload(): a slot costs
    // ~64 MB at the full cap, so nothing is reserved until a table needs it.

    // Fullscreen raymarch pipeline. Set order matches the shader: 0 = main
    // scene, 1 = brush params (PAINT/REMOVE tint), 2 = octree node table.
    if (app->getDescriptorSetLayout() == VK_NULL_HANDLE ||
        app->getBrushParamsDescriptorSetLayout() == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] scene descriptor layouts unavailable; "
                     "SDF raymarch disabled" << std::endl;
        return;
    }

    // Escape hatch / A/B control: VULKAN_OCTREE_SINGLE_PASS=1 forces the
    // original single-pass pipeline for every view, so the split can be
    // compared against it frame-for-frame (report R1 validation) and disabled
    // without a rebuild if a driver misbehaves.
    if (std::getenv("VULKAN_OCTREE_SINGLE_PASS") != nullptr) {
        forceSinglePass_ = true;
        std::cout << "[OctreeRaymarchRenderer] VULKAN_OCTREE_SINGLE_PASS set: "
                     "using the single-pass raymarch" << std::endl;
    }

    // T1 step-budget A/B: VULKAN_PRIMARY_STEPS bounds the primary camera march
    // at run time, so 1024/512/256/128 can be compared without editing the
    // shader (a shader edit invalidates the RADV pipeline cache and can cost
    // minutes of recompilation). Read once here; the value travels in
    // PushConstants::primarySteps. The compiled-in default is 1024, which is
    // the shader's RM_MAX_STEPS, so an unset environment marches exactly like
    // the historical build. Shadow rays keep their separate budget.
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

    try {
        ShaderStage vertStage(
            app->getOrCreateShaderModule("shaders/renderer/Fullscreen.vert.spv"),
            VK_SHADER_STAGE_VERTEX_BIT);
        ShaderStage fragStage(
            app->getOrCreateShaderModule("shaders/renderer/octree/OctreeRaymarch.frag.spv"),
            VK_SHADER_STAGE_FRAGMENT_BIT);

        std::vector<VkDescriptorSetLayout> setLayouts = {
            app->getDescriptorSetLayout(),
            app->getBrushParamsDescriptorSetLayout(),
            setLayout_
        };

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(PushConstants);

        // One pipeline layout shared by the single-pass fallback and the R1
        // traversal pass (same sets 0/1/2 and the same push-constant block).
        {
            VkPipelineLayoutCreateInfo layoutInfo{};
            layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            layoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
            layoutInfo.pSetLayouts = setLayouts.data();
            layoutInfo.pushConstantRangeCount = 1;
            layoutInfo.pPushConstantRanges = &pushRange;
            if (vkCreatePipelineLayout(app->getDevice(), &layoutInfo, nullptr,
                                       &pipelineLayout_) != VK_SUCCESS) {
                throw std::runtime_error("vkCreatePipelineLayout failed (raymarch)");
            }
            app->resources.addPipelineLayout(pipelineLayout_,
                                             "OctreeRaymarchRenderer: pipelineLayout");
        }

        GraphicsPipelineConfig cfg{};
        cfg.cullMode = VK_CULL_MODE_NONE;
        cfg.depthTestEnable = true;
        cfg.depthWriteEnable = true;
        cfg.depthCompareOp = VK_COMPARE_OP_LESS;
        cfg.colorFormats = { app->getSwapchainImageFormat() };
        cfg.depthFormat = VK_FORMAT_D32_SFLOAT;

        // This fragment is the engine's largest module (octree march + SDF
        // shadows + water lobes + solid shading). The driver inlines every
        // call site, so duplicate march/shade helpers multiply the compiled
        // size; keep helper call sites single (see the shader's loop comments).
        // The first pipeline build after a shader edit can take minutes on
        // RADV, so announce it before the call instead of only reporting the
        // elapsed time afterwards: a run log that stops here otherwise looks
        // like a hang (see the split pair below).
        std::cout << "[OctreeRaymarchRenderer] compiling single-pass raymarch "
                     "pipeline..." << std::endl;
        const auto compileStart = std::chrono::steady_clock::now();
        pipeline_ = app->createGraphicsPipelineWithLayout(
            { vertStage.info, fragStage.info },
            std::vector<VkVertexInputBindingDescription>{},
            std::vector<VkVertexInputAttributeDescription>{},
            setLayouts, &pushRange, cfg, pipelineLayout_);
        const double compileMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - compileStart).count();

        std::cout << "[OctreeRaymarchRenderer] pipeline=" << pipeline_
                  << " layout=" << pipelineLayout_
                  << " (compiled in " << compileMs << " ms)" << std::endl;

        // ── R1 pass 1: traversal (march -> hit record + depth) ─────────────
        // Its fragment writes the three RGBA32F record attachments (locations
        // 0..2) and gl_FragDepth, so the pipeline declares three identical
        // colour formats and the solid depth format. Depth test/write stay on:
        // this pass owns the depth contract, exactly like the single pass did.
        // Announce the compile first: on a cold cache (or after a shader edit
        // that defeats RADV's optimizer) the driver can sit here for minutes,
        // and without this line the run log simply stops at the single-pass
        // report above.
        std::cout << "[OctreeRaymarchRenderer] compiling split traversal/shading "
                     "pipelines..." << std::endl;
        const auto splitCompileStart = std::chrono::steady_clock::now();
        ShaderStage traceStage(
            app->getOrCreateShaderModule(
                "shaders/renderer/octree/OctreeRaymarchTrace.frag.spv"),
            VK_SHADER_STAGE_FRAGMENT_BIT);

        RendererUtils::FullscreenPipelineOpts traceOpts{};
        traceOpts.depthTestEnable = true;
        traceOpts.depthWriteEnable = true;
        traceOpts.depthCompareOp = VK_COMPARE_OP_LESS;
        traceOpts.colorFormats.assign(HIT_RECORD_ATTACHMENTS, HIT_RECORD_FORMAT);
        tracePipeline_ = RendererUtils::buildFullscreenPipeline(
            app->getDevice(), app, HIT_RECORD_FORMAT, VK_FORMAT_D32_SFLOAT,
            pipelineLayout_, { vertStage.info, traceStage.info }, traceOpts,
            "OctreeRaymarchRenderer: hit record traversal");

        // ── R1 pass 2: shading (hit record -> final colour) ───────────────
        // Set 3 holds the record textures. It is a separate layout/pool/set so
        // the existing sets 0/1/2 (including the bindless main set) are
        // untouched.
        DescriptorAllocator hitAlloc{app->getDevice(), app};
        VkDescriptorSetLayoutBinding hitBindings[HIT_RECORD_ATTACHMENTS]{};
        for (uint32_t b = 0; b < HIT_RECORD_ATTACHMENTS; ++b) {
            hitBindings[b].binding = b;
            hitBindings[b].descriptorCount = 1;
            hitBindings[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            hitBindings[b].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        }
        hitRecordSetLayout_ = hitAlloc.createLayout(
            hitBindings, HIT_RECORD_ATTACHMENTS, 0, nullptr,
            "OctreeRaymarchRenderer: hit record set layout");

        VkDescriptorPoolSize hitPoolSize{};
        hitPoolSize.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        hitPoolSize.descriptorCount = HIT_RECORD_ATTACHMENTS * RAYMARCH_FRAMES;
        VkDescriptorPool hitPool = hitAlloc.createPool(
            &hitPoolSize, 1, RAYMARCH_FRAMES, 0,
            "OctreeRaymarchRenderer: hit record pool");
        hitAlloc.allocateSets(hitPool, hitRecordSetLayout_, RAYMARCH_FRAMES,
                              hitRecordSets_.data(),
                              "OctreeRaymarchRenderer: hit record set");

        hitRecordSampler_ = app->createSamplerLinearClamp(
            "OctreeRaymarchRenderer: hit record sampler");

        std::vector<VkDescriptorSetLayout> shadingSetLayouts = setLayouts;
        shadingSetLayouts.push_back(hitRecordSetLayout_);
        {
            VkPipelineLayoutCreateInfo layoutInfo{};
            layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
            layoutInfo.setLayoutCount = static_cast<uint32_t>(shadingSetLayouts.size());
            layoutInfo.pSetLayouts = shadingSetLayouts.data();
            layoutInfo.pushConstantRangeCount = 1;
            layoutInfo.pPushConstantRanges = &pushRange;
            if (vkCreatePipelineLayout(app->getDevice(), &layoutInfo, nullptr,
                                       &shadingLayout_) != VK_SUCCESS) {
                throw std::runtime_error("vkCreatePipelineLayout failed (shading)");
            }
            app->resources.addPipelineLayout(shadingLayout_,
                                             "OctreeRaymarchRenderer: shadingLayout");
        }

        ShaderStage shadeStage(
            app->getOrCreateShaderModule(
                "shaders/renderer/octree/OctreeRaymarchShade.frag.spv"),
            VK_SHADER_STAGE_FRAGMENT_BIT);

        RendererUtils::FullscreenPipelineOpts shadeOpts{};
        // Pass 1 already wrote the depth of every shaded pixel; a LESS test
        // against that equal value would reject every fragment, so the shading
        // pass neither tests nor writes depth (the scope still carries the
        // depth attachment for the droplets/debug draws that follow).
        shadeOpts.depthTestEnable = false;
        shadeOpts.depthWriteEnable = false;
        shadeOpts.depthCompareOp = VK_COMPARE_OP_ALWAYS;
        shadeOpts.colorFormats = { app->getSwapchainImageFormat() };
        shadingPipeline_ = RendererUtils::buildFullscreenPipeline(
            app->getDevice(), app, app->getSwapchainImageFormat(),
            VK_FORMAT_D32_SFLOAT, shadingLayout_, { vertStage.info, shadeStage.info },
            shadeOpts, "OctreeRaymarchRenderer: hit record shading");

        const double splitCompileMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - splitCompileStart).count();
        std::cout << "[OctreeRaymarchRenderer] split pipelines trace=" << tracePipeline_
                  << " shading=" << shadingPipeline_
                  << " (compiled in " << splitCompileMs << " ms)" << std::endl;

        // The app owns the modules; do not destroy them with the stage holder.
        vertStage.info.module = VK_NULL_HANDLE;
        fragStage.info.module = VK_NULL_HANDLE;
        traceStage.info.module = VK_NULL_HANDLE;
        shadeStage.info.module = VK_NULL_HANDLE;

        // Per-frame-in-flight hit records at the solid target size. Failure is
        // non-fatal: splitPathReady() then keeps the single-pass pipeline.
        if (forceSinglePass_) {
            std::cout << "[OctreeRaymarchRenderer] single-pass forced; hit record "
                         "targets not allocated" << std::endl;
        } else if (!createHitRecordTargets(app, app->getWidth(), app->getHeight())) {
            std::cerr << "[OctreeRaymarchRenderer] hit record targets unavailable; "
                         "using the single-pass raymarch." << std::endl;
        }
    } catch (const std::exception& e) {
        std::cerr << "[OctreeRaymarchRenderer] shader/pipeline setup failed ("
                  << e.what() << ")"
                  << (pipeline_ != VK_NULL_HANDLE
                          ? "; using the single-pass raymarch."
                          : "; SDF raymarch disabled.")
                  << std::endl;
    }
    if (pipeline_ != VK_NULL_HANDLE &&
        (tracePipeline_ == VK_NULL_HANDLE || shadingPipeline_ == VK_NULL_HANDLE ||
         shadingLayout_ == VK_NULL_HANDLE)) {
        std::cerr << "[OctreeRaymarchRenderer] split traversal/shading unavailable; "
                     "using the single-pass raymarch." << std::endl;
    }

    // Once-per-revision payload derive pass (OctreeDerive.comp). It reuses the
    // set-2 layout (sets 0/1 are declared only for index compatibility with the
    // shader's set=2 binding and are never accessed) and carries an 8-byte
    // compute push constant. A missing module or pipeline is non-fatal: the
    // fragment march keeps its QEF / fixed-0.5 fallback.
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
                    app->getDescriptorSetLayout(),
                    app->getBrushParamsDescriptorSetLayout(),
                    setLayout_
                };
                VkPipelineLayoutCreateInfo layoutInfo{};
                layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
                layoutInfo.setLayoutCount = static_cast<uint32_t>(deriveSetLayouts.size());
                layoutInfo.pSetLayouts = deriveSetLayouts.data();
                layoutInfo.pushConstantRangeCount = 1;
                layoutInfo.pPushConstantRanges = &derivePush;

                if (vkCreatePipelineLayout(app->getDevice(), &layoutInfo, nullptr,
                                           &deriveLayout_) != VK_SUCCESS) {
                    std::cerr << "[OctreeRaymarchRenderer] failed to create the derive "
                                 "pipeline layout; using the fragment fallback."
                              << std::endl;
                    deriveLayout_ = VK_NULL_HANDLE;
                } else {
                    app->resources.addPipelineLayout(
                        deriveLayout_, "OctreeRaymarchRenderer: deriveLayout");

                    VkComputePipelineCreateInfo info{};
                    info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
                    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
                    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
                    info.stage.module = deriveModule;
                    info.stage.pName = "main";
                    info.layout = deriveLayout_;
                    if (vkCreateComputePipelines(app->getDevice(), app->getPipelineCache(),
                                                 1, &info, nullptr,
                                                 &derivePipeline_) != VK_SUCCESS) {
                        std::cerr << "[OctreeRaymarchRenderer] failed to create the derive "
                                     "pipeline; using the fragment fallback." << std::endl;
                        derivePipeline_ = VK_NULL_HANDLE;
                    } else {
                        app->resources.addPipeline(
                            derivePipeline_, "OctreeRaymarchRenderer: derivePipeline");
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

void OctreeRaymarchRenderer::cleanup(VulkanApp* app) {
    if (app) {
        for (auto& revision : revisions_)
            destroyRevisionBuffers(revision);
        revisions_.clear();
        // R1 record targets are owned by this renderer (not the resource
        // manager): release them in reverse order of creation, after the
        // revisions and before the device goes away.
        destroyHitRecordTargets(app);
        // The derive pipeline/layout are registered with VulkanResourceManager
        // at creation; remove before destroying so shutdown does not free them
        // twice.
        if (derivePipeline_ != VK_NULL_HANDLE) {
            if (app->resources.removePipeline(derivePipeline_))
                vkDestroyPipeline(app->getDevice(), derivePipeline_, nullptr);
        }
        if (deriveLayout_ != VK_NULL_HANDLE) {
            if (app->resources.removePipelineLayout(deriveLayout_))
                vkDestroyPipelineLayout(app->getDevice(), deriveLayout_, nullptr);
        }
    }
    derivePipeline_ = VK_NULL_HANDLE;
    deriveLayout_ = VK_NULL_HANDLE;
    sets_.fill(VK_NULL_HANDLE);
    slotRevision_.fill(-1);
    app_ = nullptr;
    // The layout/pool/pipeline are registered with VulkanResourceManager at
    // creation and destroyed by it at shutdown (same contract as the other
    // renderers).
    setLayout_ = VK_NULL_HANDLE;
    pipeline_ = VK_NULL_HANDLE;
    pipelineLayout_ = VK_NULL_HANDLE;
    tracePipeline_ = VK_NULL_HANDLE;
    shadingPipeline_ = VK_NULL_HANDLE;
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

    SharedRevision& rev = revisions_[revision];
    if (rev.node.buffer == VK_NULL_HANDLE || rev.root.buffer == VK_NULL_HANDLE ||
        rev.payload.buffer == VK_NULL_HANDLE)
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
        .writeBuffer(sets_[fi], 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                     rev.payload.buffer, 0,
                     app_->getClampedWholeSizeRange(rev.payload.buffer))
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
    if (revision.version != 0)
        std::cout << "[OctreeRaymarchRenderer] revision " << revision.version
                  << " released" << std::endl;
    if (app_) {
        if (revision.node.buffer != VK_NULL_HANDLE) app_->destroyBuffer(revision.node);
        if (revision.root.buffer != VK_NULL_HANDLE) app_->destroyBuffer(revision.root);
        if (revision.payload.buffer != VK_NULL_HANDLE) app_->destroyBuffer(revision.payload);
    }
    revision.node = Buffer{};
    revision.root = Buffer{};
    revision.payload = Buffer{};
    revision.version = 0;
    revision.nodeCount = 0;
    revision.rootCount = 0;
    revision.users = 0;
    revision.derived = false;
}

void OctreeRaymarchRenderer::upload(uint32_t frameIndex, const OctreeRaymarchTable& table) {
    if (!app_) return;
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (table.nodes.empty() || table.layerRoots.empty()) {
        releaseSlotRevision(fi);
        return;
    }

    const int current = slotRevision_[fi];
    if (current >= 0 && revisions_[current].version == table.version) return;

    // Reuse an immutable revision another slot already displays; otherwise
    // publish a new one. The current slot's old revision is released before
    // allocating, so a new revision never peaks above the three-slot budget.
    int revision = -1;
    for (size_t i = 0; i < revisions_.size(); ++i) {
        if (revisions_[i].version == table.version &&
            revisions_[i].node.buffer != VK_NULL_HANDLE) {
            revision = static_cast<int>(i);
            break;
        }
    }

    if (revision < 0) {
        releaseSlotRevision(fi);
        revision = acquireRevision();
        SharedRevision& rev = revisions_[revision];
        const size_t nodeCount = std::min(table.nodes.size(), maxNodes_);
        const size_t rootCount = std::min(table.layerRoots.size(), ROOT_CAP);
        // Node/root are device-local and uploaded through the engine's staging
        // path. They are immutable after upload; only the QEF payload is
        // rewritten by OctreeDerive.comp. createDeviceLocalBuffer submits the
        // copy and the transfer->shader barrier on the graphics queue, so the
        // marshal wait below is the only synchronous part of a revision.
        const auto uploadStart = std::chrono::steady_clock::now();
        rev.node = app_->createDeviceLocalBuffer(
            table.nodes.data(),
            static_cast<VkDeviceSize>(nodeCount * kNodeBytes),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        rev.root = app_->createDeviceLocalBuffer(
            table.layerRoots.data(),
            static_cast<VkDeviceSize>(rootCount * sizeof(OctreeRaymarchRoot)),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        const size_t payloadNodes =
            (derivePipeline_ != VK_NULL_HANDLE && deriveLayout_ != VK_NULL_HANDLE)
                ? nodeCount : 1;
        rev.payload = app_->createBuffer(
            static_cast<VkDeviceSize>(payloadNodes * kPayloadBytes),
            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, false);
        if (rev.node.buffer == VK_NULL_HANDLE || rev.root.buffer == VK_NULL_HANDLE ||
            rev.payload.buffer == VK_NULL_HANDLE) {
            std::cerr << "[OctreeRaymarchRenderer] failed to create revision buffers"
                      << std::endl;
            destroyRevisionBuffers(rev);
            return;
        }
        rev.version = table.version;
        rev.nodeCount = static_cast<uint32_t>(nodeCount);
        rev.rootCount = static_cast<uint32_t>(rootCount);
        rev.users = 0;
        rev.derived = false;
        const double uploadMs = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - uploadStart).count();
        std::cout << "[OctreeRaymarchRenderer] revision " << rev.version
                  << " shared: " << rev.nodeCount << " nodes, " << rev.rootCount
                  << " roots, " << revisions_.size() << " pool entries, "
                  << "device-local upload " << uploadMs << " ms" << std::endl;
    }

    if (!bindSlotRevision(fi, revision) &&
        revision >= 0 && static_cast<size_t>(revision) < revisions_.size() &&
        revisions_[revision].users == 0) {
        destroyRevisionBuffers(revisions_[revision]);
    }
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
        sets_[fi] == VK_NULL_HANDLE || rev.payload.buffer == VK_NULL_HANDLE ||
        rev.nodeCount == 0) {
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

void OctreeRaymarchRenderer::draw(VkCommandBuffer cmd, VulkanApp* app,
                                  uint32_t frameIndex, uint32_t width,
                                  uint32_t height, VkDescriptorSet mainSet,
                                  VkDescriptorSet brushSet) {
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0 ||
        pipeline_ == VK_NULL_HANDLE || sets_[fi] == VK_NULL_HANDLE ||
        slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size() ||
        mainSet == VK_NULL_HANDLE || brushSet == VK_NULL_HANDLE) {
        return;
    }
    const SharedRevision& rev = revisions_[slotRevision_[fi]];
    if (rev.rootCount == 0 || rev.node.buffer == VK_NULL_HANDLE ||
        rev.root.buffer == VK_NULL_HANDLE) {
        return;
    }

    // Note: the caller records recordDerive() before beginning the solid
    // color pass (host barriers and the derive dispatch are illegal inside a
    // render scope).

    VkDescriptorSet bindSets[3] = { mainSet, brushSet, sets_[fi] };
    PushConstants pc{};
    pc.viewport = glm::vec4(static_cast<float>(width),
                            static_cast<float>(height), 0.0f, 0.0f);
    pc.rootCount = std::min(rev.rootCount, visibleRootCount_);
    pc.tableVersion = static_cast<uint32_t>(rev.version);
    pc.nodeCount = rev.nodeCount;
    pc.flags = waterDistanceCaps_ ? kFlagsWaterDistanceCaps : 0u;
    pc.hiddenRootMask = hiddenRootMask_;
    pc.primarySteps = primarySteps_;

    recordFullscreenDraw(cmd, width, height, pipeline_, pipelineLayout_,
                         3, bindSets, pc);
}

void OctreeRaymarchRenderer::recordFullscreenDraw(
        VkCommandBuffer cmd, uint32_t width, uint32_t height,
        VkPipeline pipeline, VkPipelineLayout layout, uint32_t setCount,
        const VkDescriptorSet* sets, const PushConstants& pc) {
    if (cmd == VK_NULL_HANDLE || pipeline == VK_NULL_HANDLE ||
        layout == VK_NULL_HANDLE || setCount == 0 || sets == nullptr)
        return;

    if (cmdState) cmdState->bindGraphicsPipeline(cmd, pipeline);
    else vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    // The solid pass helper already set this, but the sky renderer between
    // them may have changed it: pin the viewport/scissor to the solid target
    // this pass writes (the pipeline uses dynamic viewport/scissor).
    VkViewport viewport{};
    viewport.x = 0.0f;
    viewport.y = 0.0f;
    viewport.width = static_cast<float>(width);
    viewport.height = static_cast<float>(height);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{};
    scissor.offset = {0, 0};
    scissor.extent = {width, height};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    if (cmdState) {
        cmdState->bindGraphicsDescriptorSets(cmd, layout, 0, setCount, sets);
    } else {
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                layout, 0, setCount, sets, 0, nullptr);
    }

    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                       sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

// ── R1: split traversal from shading ────────────────────────────────────────

bool OctreeRaymarchRenderer::needsMarchTelemetry(int debugMode) {
    // These five views print march-local counters that are deliberately not in
    // the hit record (they are per-invocation debug telemetry, not shading
    // inputs). They keep the single-pass pipeline; every other octree view runs
    // the split pair.
    switch (static_cast<DebugMode>(debugMode)) {
        case DebugMode::DisplacementMagnitude:
        case DebugMode::DisplacementBounds:
        case DebugMode::DisplacementIterations:
        case DebugMode::DisplacementStep:
        case DebugMode::DisplacementResidual:
            return true;
        default:
            return false;
    }
}

bool OctreeRaymarchRenderer::createHitRecordTargets(VulkanApp* app, uint32_t width,
                                                    uint32_t height) {
    if (!app || width == 0 || height == 0) return false;
    if (hitRecordWidth_ == width && hitRecordHeight_ == height &&
        hitRecordTargets_[0][0].image != VK_NULL_HANDLE)
        return true;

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
                  << " lacks colour-attachment/sampled support; using the "
                     "single-pass raymarch." << std::endl;
        return false;
    }

    // Recreate from scratch: the caller guarantees the GPU is idle (init or
    // swapchain resize), so no in-flight frame references these images.
    destroyHitRecordTargets(app);
    if (hitRecordSets_[0] == VK_NULL_HANDLE || hitRecordSampler_ == VK_NULL_HANDLE) {
        std::cerr << "[OctreeRaymarchRenderer] hit record descriptors missing; "
                     "using the single-pass raymarch." << std::endl;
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
                  << e.what() << "); using the single-pass raymarch." << std::endl;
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
}

void OctreeRaymarchRenderer::onSwapchainResized(VulkanApp* app, uint32_t width,
                                                uint32_t height) {
    if (!app || width == 0 || height == 0) return;
    if (hitRecordWidth_ == width && hitRecordHeight_ == height) return;
    if (tracePipeline_ == VK_NULL_HANDLE || shadingPipeline_ == VK_NULL_HANDLE ||
        shadingLayout_ == VK_NULL_HANDLE) {
        // The split pair is unavailable (module missing); nothing to resize.
        return;
    }
    destroyHitRecordTargets(app);
    if (!createHitRecordTargets(app, width, height)) {
        std::cerr << "[OctreeRaymarchRenderer] hit record resize to " << width << "x"
                  << height << " failed; using the single-pass raymarch." << std::endl;
    }
}

bool OctreeRaymarchRenderer::splitPathReady(uint32_t fi, uint32_t width,
                                            uint32_t height, int debugMode) const {
    if (fi >= RAYMARCH_FRAMES) return false;
    if (forceSinglePass_) return false;
    if (tracePipeline_ == VK_NULL_HANDLE || shadingPipeline_ == VK_NULL_HANDLE ||
        shadingLayout_ == VK_NULL_HANDLE || hitRecordSetLayout_ == VK_NULL_HANDLE ||
        hitRecordSampler_ == VK_NULL_HANDLE || hitRecordSets_[fi] == VK_NULL_HANDLE ||
        sets_[fi] == VK_NULL_HANDLE || pipelineLayout_ == VK_NULL_HANDLE)
        return false;
    if (hitRecordWidth_ != width || hitRecordHeight_ != height) return false;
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
        VkDescriptorSet brushSet, int debugMode) {
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0 ||
        depthView == VK_NULL_HANDLE || mainSet == VK_NULL_HANDLE ||
        brushSet == VK_NULL_HANDLE)
        return false;

    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (!splitPathReady(fi, width, height, debugMode)) {
        // A stale record size means the swapchain resize hook did not run for
        // this size. Never recreate here: in-flight frames may still reference
        // the current images. Keep the single-pass path and log once.
        if (hitRecordWidth_ != 0 &&
            (hitRecordWidth_ != width || hitRecordHeight_ != height) &&
            !loggedHitRecordSizeMismatch_) {
            loggedHitRecordSizeMismatch_ = true;
            std::cerr << "[OctreeRaymarchRenderer] hit record size " << hitRecordWidth_
                      << "x" << hitRecordHeight_ << " does not match the solid target "
                      << width << "x" << height
                      << "; keeping the single-pass raymarch until the next resize."
                      << std::endl;
        }
        return false;
    }

    const SharedRevision& rev = revisions_[slotRevision_[fi]];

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

    VkDescriptorSet bindSets[3] = { mainSet, brushSet, sets_[fi] };
    PushConstants pc{};
    pc.viewport = glm::vec4(static_cast<float>(width),
                            static_cast<float>(height), 0.0f, 0.0f);
    pc.rootCount = std::min(rev.rootCount, visibleRootCount_);
    pc.tableVersion = static_cast<uint32_t>(rev.version);
    pc.nodeCount = rev.nodeCount;
    pc.flags = waterDistanceCaps_ ? kFlagsWaterDistanceCaps : 0u;
    pc.hiddenRootMask = hiddenRootMask_;
    pc.primarySteps = primarySteps_;
    recordFullscreenDraw(cmd, width, height, tracePipeline_, pipelineLayout_,
                         3, bindSets, pc);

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

void OctreeRaymarchRenderer::drawShading(VkCommandBuffer cmd, VulkanApp* app,
                                        uint32_t frameIndex, uint32_t width,
                                        uint32_t height, VkDescriptorSet mainSet,
                                        VkDescriptorSet brushSet) {
    const uint32_t fi = frameIndex % RAYMARCH_FRAMES;
    if (!app || cmd == VK_NULL_HANDLE || width == 0 || height == 0 ||
        mainSet == VK_NULL_HANDLE || brushSet == VK_NULL_HANDLE)
        return;
    // The caller records drawShading() only when recordTraversalPass() returned
    // true for this frame; re-check the renderer state defensively so a stale
    // call can never sample an unbound record.
    if (shadingPipeline_ == VK_NULL_HANDLE || shadingLayout_ == VK_NULL_HANDLE ||
        hitRecordSets_[fi] == VK_NULL_HANDLE || sets_[fi] == VK_NULL_HANDLE ||
        slotRevision_[fi] < 0 ||
        static_cast<size_t>(slotRevision_[fi]) >= revisions_.size())
        return;
    const SharedRevision& rev = revisions_[slotRevision_[fi]];

    VkDescriptorSet bindSets[4] = { mainSet, brushSet, sets_[fi], hitRecordSets_[fi] };
    PushConstants pc{};
    pc.viewport = glm::vec4(static_cast<float>(width),
                            static_cast<float>(height), 0.0f, 0.0f);
    pc.rootCount = std::min(rev.rootCount, visibleRootCount_);
    pc.tableVersion = static_cast<uint32_t>(rev.version);
    pc.nodeCount = rev.nodeCount;
    pc.flags = waterDistanceCaps_ ? kFlagsWaterDistanceCaps : 0u;
    pc.hiddenRootMask = hiddenRootMask_;
    pc.primarySteps = primarySteps_;
    recordFullscreenDraw(cmd, width, height, shadingPipeline_, shadingLayout_,
                         4, bindSets, pc);
}
