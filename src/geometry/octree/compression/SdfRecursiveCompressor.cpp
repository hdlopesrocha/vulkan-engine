#include "src/geometry/octree/compression/SdfRecursiveCompressor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

#include "src/geometry/octree/compression/SdfSourceNode.hpp"

namespace {

uint64_t fnvMix(uint64_t h, uint32_t value) {
    h ^= value;
    return h * 1099511628211ull;
}

uint32_t floatBits(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

bool geometryEqualImpl(const SdfSourceNode& a, const SdfSourceNode& b,
                       const int32_t childA[8], const int32_t childB[8]) {
    if (a.geometryFlags() != b.geometryFlags()) return false;
    for (int i = 0; i < 8; ++i) {
        const bool ac = a.children[i] >= 0;
        const bool bc = b.children[i] >= 0;
        if (ac != bc) return false;
        if (ac && childA[i] != childB[i]) return false;
        if (floatBits(a.sdf[i]) != floatBits(b.sdf[i])) return false;
    }
    return true;
}

uint32_t appendDecodedNode(const SdfCompressedOctree& compressed,
                           uint32_t templateId, SdfSourceTree& out,
                           uint32_t depth) {
    if (templateId >= compressed.templates.size() || depth > 64u) return UINT32_MAX;
    const SdfGeometryTemplate& t = compressed.templates[templateId];
    if (!t.structural.valid) return UINT32_MAX;
    const uint32_t index = static_cast<uint32_t>(out.nodes.size());
    SdfSourceNode node;
    for (int i = 0; i < 8; ++i) node.sdf[i] = t.structural.sdf[i];
    node.bits = t.structural.geometryFlags;
    out.nodes.push_back(node);
    for (int slot = 0; slot < 8; ++slot) {
        const int32_t childTemplate = t.structural.children[slot];
        if (childTemplate < 0) continue;
        const uint32_t child = appendDecodedNode(
            compressed, static_cast<uint32_t>(childTemplate), out, depth + 1u);
        if (child == UINT32_MAX) return UINT32_MAX;
        out.nodes[index].children[slot] = static_cast<int32_t>(child);
    }
    return index;
}

} // namespace

uint64_t SdfRecursiveCompressor::structuralHash(const SdfSourceNode& node,
                                                const int32_t childTemplate[8]) {
    uint64_t h = 1469598103934665603ull;
    h = fnvMix(h, node.geometryFlags());
    for (int i = 0; i < 8; ++i) h = fnvMix(h, floatBits(node.sdf[i]));
    uint32_t mask = 0u;
    for (int i = 0; i < 8; ++i) {
        const bool present = node.children[i] >= 0;
        if (present) mask |= 1u << i;
        h = fnvMix(h, present ? static_cast<uint32_t>(childTemplate[i]) + 1u : 0u);
    }
    h = fnvMix(h, mask);
    return h;
}

bool SdfRecursiveCompressor::geometryEqual(const SdfSourceNode& a,
                                           const SdfSourceNode& b,
                                           const int32_t childA[8],
                                           const int32_t childB[8]) {
    return geometryEqualImpl(a, b, childA, childB);
}

SdfCompressedOctree SdfRecursiveCompressor::encode(
    const SdfSourceTree& source, const SdfCompressionConfig& config) {
    SdfCompressedOctree out;
    out.config = config;
    out.stats.sourceNodes = source.nodes.size();
    out.stats.surfaceSourceNodes = source.surfaceNodeCount();
    out.stats.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    if (source.nodes.empty() || !source.containsNode(source.rootIndex)) {
        out.stats.compressionRatio = 1.0;
        return out;
    }
    std::map<uint64_t, std::vector<uint32_t>> buckets;
    std::vector<int32_t> nodeTemplate(source.nodes.size(), -1);
    std::vector<uint32_t> visitState(source.nodes.size(), 0u);
    std::vector<uint32_t> postOrder;
    postOrder.reserve(source.nodes.size());
    std::vector<int32_t> stack{source.rootIndex};
    std::vector<int32_t> order;
    // Iterative post-order DFS without recursion limits.
    while (!stack.empty()) {
        const int32_t index = stack.back();
        stack.pop_back();
        if (!source.containsNode(index)) continue;
        if (visitState[static_cast<size_t>(index)] == 0u) {
            visitState[static_cast<size_t>(index)] = 1u;
            stack.push_back(index);
            for (int slot = 7; slot >= 0; --slot) {
                const int32_t child = source.nodes[static_cast<size_t>(index)].children[slot];
                if (child >= 0 && source.containsNode(child))
                    stack.push_back(child);
            }
        } else {
            postOrder.push_back(static_cast<uint32_t>(index));
        }
    }
    for (uint32_t indexValue : postOrder) {
        const int32_t index = static_cast<int32_t>(indexValue);
        const SdfSourceNode& node = source.nodes[indexValue];
        int32_t childTemplate[8] = {-1, -1, -1, -1, -1, -1, -1, -1};
        for (int slot = 0; slot < 8; ++slot) {
            const int32_t child = node.children[slot];
            if (child >= 0 && source.containsNode(child))
                childTemplate[slot] = nodeTemplate[static_cast<size_t>(child)];
        }
        const uint64_t hash = structuralHash(node, childTemplate);
        uint32_t templateId = UINT32_MAX;
        auto& bucket = buckets[hash];
        for (uint32_t candidateId : bucket) {
            const SdfGeometryTemplate& candidate = out.templates[candidateId];
            int32_t candidateChildren[8];
            for (int i = 0; i < 8; ++i) candidateChildren[i] = candidate.structural.children[i];
            SdfSourceNode candidateNode;
            for (int i = 0; i < 8; ++i) candidateNode.sdf[i] = candidate.structural.sdf[i];
            candidateNode.bits = candidate.structural.geometryFlags;
            for (int i = 0; i < 8; ++i)
                candidateNode.children[i] = candidateChildren[i] >= 0 ? 0 : -1;
            if (geometryEqualImpl(node, candidateNode, childTemplate, candidateChildren)) {
                templateId = candidateId;
                break;
            }
        }
        if (templateId == UINT32_MAX) {
            SdfGeometryTemplate tmpl;
            tmpl.kind = SdfRepresentationKind::Structural;
            tmpl.localMin = glm::vec3(0.0f);
            tmpl.localMax = glm::vec3(1.0f);
            tmpl.structural.valid = true;
            tmpl.structural.geometryFlags = node.geometryFlags();
            tmpl.structural.childMask = 0u;
            for (int i = 0; i < 8; ++i) {
                tmpl.structural.sdf[i] = node.sdf[i];
                tmpl.structural.children[i] = childTemplate[i];
                if (childTemplate[i] >= 0)
                    tmpl.structural.childMask |= static_cast<uint8_t>(1u << i);
            }
            tmpl.structuralHash = hash;
            uint64_t signature = 1469598103934665603ull;
            signature = fnvMix(signature, hash & 0xffffffffu);
            signature = fnvMix(signature, static_cast<uint32_t>(hash >> 32));
            tmpl.geometrySignature = signature;
            tmpl.methodId = static_cast<uint32_t>(SdfCompressionAlgorithm::Recursive);
            tmpl.gpuEvalCost = 1.0f;
            SdfTemplateLod lod;
            lod.level = 0;
            lod.kind = SdfRepresentationKind::Structural;
            lod.maxSdfError = 0.0f;
            lod.rmsSdfError = 0.0f;
            lod.surfaceErrorEstimate = 0.0f;
            lod.normalDeviationDegrees = 0.0f;
            lod.gpuEvalCost = 1.0f;
            tmpl.lods.push_back(lod);
            tmpl.encodedBytes = 0;
            templateId = out.addTemplate(std::move(tmpl));
            out.templates[templateId].encodedBytes = out.templates[templateId].payloadBytes();
            out.templates[templateId].lods[0].memoryBytes =
                out.templates[templateId].encodedBytes;
            bucket.push_back(templateId);
        }
        nodeTemplate[indexValue] = static_cast<int32_t>(templateId);
    }
    const uint32_t rootTemplate = static_cast<uint32_t>(nodeTemplate[source.rootIndex]);
    out.rootTemplate = rootTemplate;
    SdfSpatialInstance rootInstance;
    rootInstance.templateId = rootTemplate;
    const BoundingCube& cube = source.rootCube;
    const SdfSourceNode& rootNode = source.nodes[static_cast<size_t>(source.rootIndex)];
    rootInstance.position = cube.getMin();
    rootInstance.scale = glm::vec3(cube.getLengthX());
    rootInstance.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    rootInstance.brushIndex = rootNode.brushIndex;
    rootInstance.textureType = rootNode.textureType;
    rootInstance.data = rootNode.data;
    rootInstance.hsv = rootNode.hsv;
    rootInstance.hasMaterialOverride = true;
    rootInstance.sourceNode = static_cast<uint32_t>(source.rootIndex);
    out.rootInstance = out.addInstance(rootInstance);

    out.stats.sourceNodes = source.nodes.size();
    out.stats.surfaceSourceNodes = source.surfaceNodeCount();
    out.stats.uniqueTemplates = out.templates.size();
    out.stats.compressedNodes = out.templates.size();
    out.stats.compressedInstances = out.instances.size();
    out.stats.templateBytes = 0u;
    for (const SdfGeometryTemplate& t : out.templates)
        out.stats.templateBytes += t.encodedBytes;
    out.stats.instanceBytes = out.instances.size() * sizeof(SdfSpatialInstance);
    out.stats.compressedBytes = out.stats.templateBytes + out.stats.instanceBytes;
    out.stats.structuralRegions = static_cast<uint32_t>(out.templates.size());
    out.stats.compressionRatio = out.stats.compressedBytes > 0u
        ? static_cast<double>(out.stats.originalBytes) /
          static_cast<double>(out.stats.compressedBytes)
        : 1.0;
    out.stats.maxSdfError = 0.0f;
    out.stats.rmsSdfError = 0.0f;
    out.stats.gpuEvalCostEstimate = 1.0f;
    return out;
}

bool SdfRecursiveCompressor::decode(const SdfCompressedOctree& compressed,
                                    SdfSourceTree& out) {
    std::string error;
    if (!compressed.validate(&error)) return false;
    if (compressed.templates.empty() || compressed.instances.empty()) return false;
    out = SdfSourceTree();
    const uint32_t rootIndex = appendDecodedNode(
        compressed, compressed.rootTemplate, out, 0u);
    if (rootIndex == UINT32_MAX) return false;
    out.rootIndex = static_cast<int32_t>(rootIndex);
    if (compressed.rootInstance < compressed.instances.size()) {
        const SdfSpatialInstance& rootInstance =
            compressed.instances[compressed.rootInstance];
        out.rootCube = BoundingCube(rootInstance.position, rootInstance.maximumScale());
        const auto& rootNode = out.nodes[out.rootIndex];
        (void)rootNode;
        SdfSourceNode& decodedRoot = out.nodes[static_cast<size_t>(out.rootIndex)];
        decodedRoot.brushIndex = rootInstance.brushIndex;
        decodedRoot.textureType = rootInstance.textureType;
        decodedRoot.data = rootInstance.data;
        decodedRoot.hsv = rootInstance.hsv;
    } else {
        out.rootCube = BoundingCube(glm::vec3(0.0f), 1.0f);
    }
    out.refreshCubes();
    return !out.empty();
}
