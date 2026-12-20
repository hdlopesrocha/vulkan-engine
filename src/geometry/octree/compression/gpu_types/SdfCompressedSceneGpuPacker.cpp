#include "src/geometry/octree/compression/gpu_types/SdfCompressedSceneGpuPacker.hpp"

#include <algorithm>
#include <cstring>

#include "src/geometry/octree/compression/gpu_types/SdfCompressedGpuPacker.hpp"

namespace {

float bitsFloat(uint32_t bits) {
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

} // namespace

SdfCompressedGpuTable SdfCompressedSceneGpuPacker::pack(
    const std::vector<const SdfCompressedOctree*>& documents,
    const std::vector<uint32_t>& rootIndices,
    uint32_t rootCount,
    const SdfCompressionConfig& rawConfig) {
    SdfCompressionConfig config = rawConfig;
    config.sanitize();
    for (size_t i = 0; i < documents.size() &&
                       i < rootIndices.size(); ++i) {
        if (documents[i] && !documents[i]->empty()) {
            rootCount = std::max(rootCount, rootIndices[i] + 1u);
        }
    }
    SdfCompressedGpuTable scene;
    scene.header.magic = 0x53434750u;
    scene.header.version = 2u;
    scene.roots.assign(rootCount, SdfCompressedGpuSceneRoot{});
    float maxError = 0.0f, rmsError = 0.0f;
    float maxDisp = 0.0f, maxNormal = 0.0f;

    for (size_t input = 0; input < documents.size() &&
                           input < rootIndices.size(); ++input) {
        const SdfCompressedOctree* doc = documents[input];
        const uint32_t rootIndex = rootIndices[input];
        if (!doc || doc->empty() || rootIndex >= rootCount) continue;
        const SdfCompressedGpuTable sub =
            SdfCompressedGpuPacker::pack(*doc, config);
        if (!sub.valid() || sub.templates.empty() || sub.instances.empty())
            continue;

        const uint32_t templateBase = static_cast<uint32_t>(scene.templates.size());
        const uint32_t instanceBase = static_cast<uint32_t>(scene.instances.size());
        const uint32_t lodBase = static_cast<uint32_t>(scene.lods.size());
        const uint32_t payloadBase = static_cast<uint32_t>(scene.payload.size());

        scene.payload.insert(scene.payload.end(), sub.payload.begin(),
                             sub.payload.end());

        for (uint32_t ti = 0; ti < sub.templates.size(); ++ti) {
            SdfCompressedGpuTemplate t = sub.templates[ti];
            t.payloadOffsetWords += payloadBase;
            t.lodOffset += lodBase;
            scene.templates.push_back(t);
            // Structural payloads store absolute child template ids (8 words
            // after the 8 corner floats). Remap them into the merged table.
            if (t.encoding == static_cast<uint32_t>(SdfCompressedGpuEncoding::Structural)) {
                // payloadOffsetWords is already rebased into scene.payload.
                const uint32_t childWord = t.payloadOffsetWords + 8u;
                for (uint32_t c = 0u; c < 8u; ++c) {
                    if (childWord + c >= scene.payload.size()) break;
                    const uint32_t child = scene.payload[childWord + c];
                    if (child != 0xFFFFFFFFu) {
                        scene.payload[childWord + c] = child + templateBase;
                    }
                }
            } else if (t.encoding == static_cast<uint32_t>(
                           SdfCompressedGpuEncoding::CompactStructural)) {
                const uint32_t maskWord = t.payloadOffsetWords + 8u;
                if (maskWord < scene.payload.size()) {
                    const uint32_t mask = scene.payload[maskWord];
                    uint32_t childIndex = 0u;
                    for (uint32_t slot = 0u; slot < 8u; ++slot) {
                        if ((mask & (1u << slot)) == 0u) continue;
                        const uint32_t wordIndex = maskWord + 1u + childIndex / 2u;
                        if (wordIndex >= scene.payload.size()) break;
                        uint32_t word = scene.payload[wordIndex];
                        const uint32_t shift = (childIndex & 1u) * 16u;
                        const uint32_t child = (word >> shift) & 0xFFFFu;
                        const uint32_t remapped = child + templateBase;
                        word = (word & ~(0xFFFFu << shift)) |
                               ((remapped & 0xFFFFu) << shift);
                        scene.payload[wordIndex] = word;
                        ++childIndex;
                    }
                }
            }
        }
        for (SdfCompressedGpuLod lod : sub.lods) {
            lod.payloadOffsetWords += payloadBase;
            scene.lods.push_back(lod);
        }
        for (SdfCompressedGpuInstance inst : sub.instances) {
            inst.templateId += templateBase;
            scene.instances.push_back(inst);
        }

        bool structuralRoot = false;
        if (doc->rootTemplate < doc->templates.size() &&
            doc->templates[doc->rootTemplate].kind == SdfRepresentationKind::Structural) {
            structuralRoot = true;
        }
        SdfCompressedGpuSceneRoot& root = scene.roots[rootIndex];
        root.instanceBase = instanceBase;
        root.instanceCount = static_cast<uint32_t>(sub.instances.size());
        root.rootInstance = instanceBase +
            std::min(doc->rootInstance,
                     static_cast<uint32_t>(sub.instances.size() - 1u));
        root.flags = 1u | (structuralRoot ? 2u : 0u);

        maxError = std::max(maxError, doc->stats.maxSdfError);
        rmsError = std::max(rmsError, doc->stats.rmsSdfError);
        maxDisp = std::max(maxDisp, doc->stats.maxSurfaceDisplacement);
        maxNormal = std::max(maxNormal, doc->stats.maxNormalDeviationDegrees);
    }

    scene.header.templateCount = static_cast<uint32_t>(scene.templates.size());
    scene.header.instanceCount = static_cast<uint32_t>(scene.instances.size());
    scene.header.lodCount = static_cast<uint32_t>(scene.lods.size());
    scene.header.payloadWordCount = static_cast<uint32_t>(scene.payload.size());
    scene.header.payloadOffsetWords = scene.expectedPayloadOffsetWords();
    scene.header.flags = 1u;
    if (config.explicitLod) scene.header.flags |= 2u;
    if (config.automaticLod) scene.header.flags |= 4u;
    if (config.lodHysteresis) scene.header.flags |= 8u;
    // Debug view selector rides in flags bits 8..15; the shader uses it to
    // choose the compressed diagnostic colouring and to keep the exact
    // original-node field for OriginalOctree (view 0).
    scene.header.flags |= (static_cast<uint32_t>(config.debugView) & 0xFFu) << 8u;
    scene.header.errorBounds = glm::vec4(maxError, rmsError, maxDisp, maxNormal);
    scene.header.reserved = glm::vec4(
        bitsFloat(rootCount), bitsFloat(static_cast<uint32_t>(
            std::max(0, config.explicitLodLevel))),
        config.maxScreenSpaceError, config.lodHysteresisBand);
    return scene;
}
