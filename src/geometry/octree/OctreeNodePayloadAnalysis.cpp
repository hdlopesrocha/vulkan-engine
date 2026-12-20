#include "src/geometry/octree/OctreeNodePayloadAnalysis.hpp"

#include <array>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/OctreeNode.hpp"
#include "src/geometry/octree/OctreeNodePayload.hpp"
#include "src/geometry/octree/OctreeAllocator.hpp"

namespace {

uint32_t canon(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    if ((bits & 0x7FFFFFFFu) == 0u) return 0u;
    if ((bits & 0x7FFFFFFFu) > 0x7F800000u) return 0x7FC00000u;
    return bits;
}

struct SdfKey {
    std::array<uint32_t, 8> bits{};
    bool operator==(const SdfKey& other) const { return bits == other.bits; }
};
struct SdfKeyHash {
    size_t operator()(const SdfKey& k) const {
        uint64_t h = 1469598103934665603ull;
        for (uint32_t b : k.bits) { h ^= b; h *= 1099511628211ull; }
        return static_cast<size_t>(h);
    }
};
struct MaterialKey {
    int32_t brush = 0;
    int32_t texture = 0;
    std::array<uint32_t, 5> values{};
    bool operator==(const MaterialKey& other) const {
        return brush == other.brush && texture == other.texture &&
               values == other.values;
    }
};
struct MaterialKeyHash {
    size_t operator()(const MaterialKey& k) const {
        uint64_t h = 1469598103934665603ull;
        h ^= static_cast<uint32_t>(k.brush); h *= 1099511628211ull;
        h ^= static_cast<uint32_t>(k.texture); h *= 1099511628211ull;
        for (uint32_t v : k.values) { h ^= v; h *= 1099511628211ull; }
        return static_cast<size_t>(h);
    }
};
struct FullKey {
    SdfKey sdf;
    MaterialKey material;
    bool operator==(const FullKey& other) const {
        return sdf == other.sdf && material == other.material;
    }
};
struct FullKeyHash {
    size_t operator()(const FullKey& k) const {
        SdfKeyHash sh;
        MaterialKeyHash mh;
        return sh(k.sdf) ^ (mh(k.material) * 1099511628211ull);
    }
};

} // namespace

OctreeNodePayloadAnalysisResult OctreeNodePayloadAnalysis::analyze(
    const Octree& tree) {
    OctreeNodePayloadAnalysisResult result;
    if (!tree.allocator || !tree.root) return result;
    std::unordered_set<FullKey, FullKeyHash> full;
    std::unordered_set<SdfKey, SdfKeyHash> sdFs;
    std::unordered_set<MaterialKey, MaterialKeyHash> materials;
    std::vector<OctreeNode*> stack{tree.root};
    while (!stack.empty()) {
        OctreeNode* node = stack.back();
        stack.pop_back();
        if (!node) continue;
        ++result.nodes;
        SdfKey sdfKey;
        const float* sdf = node->sdfData();
        for (int i = 0; i < 8; ++i) sdfKey.bits[i] = canon(sdf[i]);
        MaterialKey matKey;
        matKey.brush = node->getBrush();
        matKey.texture = node->getTextureType();
        const glm::vec2 data = node->getData();
        const glm::vec3 hsv = node->getHSV();
        matKey.values = {canon(data.x), canon(data.y),
                         canon(hsv.x), canon(hsv.y), canon(hsv.z)};
        FullKey fullKey{sdfKey, matKey};
        full.insert(fullKey);
        sdFs.insert(sdfKey);
        materials.insert(matKey);
        OctreeNode* children[8] = {};
        node->getChildren(*tree.allocator, children);
        for (OctreeNode* child : children)
            if (child) stack.push_back(child);
    }
    result.uniqueFullPayloads = full.size();
    result.uniqueSdfLattices = sdFs.size();
    result.uniqueMaterialStates = materials.size();
    const OctreeNodePayloadPoolStats pool = tree.allocator->payloadPoolStats();
    result.inlineNodeBytes = result.nodes * 72u; // pre-dedup OctreeNode size
    result.dedupNodeBytes = result.nodes * sizeof(OctreeNode) +
                            pool.uniquePayloads * sizeof(OctreeNodePayload);
    result.poolEntryBytes = sizeof(OctreeNodePayload);
    result.uniqueInlinePayloadBytes =
        result.nodes * (sizeof(OctreeNodePayload) - sizeof(uint32_t));
    result.separateSdfBytes =
        result.uniqueSdfLattices * (sizeof(float) * 8u + 4u);
    result.separateMaterialBytes =
        result.uniqueMaterialStates * 28u;
    const uint64_t alwaysInlineControl = result.nodes * (72u - 60u);
    const uint64_t separatePayloadBytes =
        result.separateSdfBytes + result.separateMaterialBytes;
    const uint64_t separateBytes = alwaysInlineControl + separatePayloadBytes;
    result.fullDedupSavedBytes = result.inlineNodeBytes > result.dedupNodeBytes
        ? result.inlineNodeBytes - result.dedupNodeBytes : 0u;
    result.separateDedupSavedBytes = result.inlineNodeBytes > separateBytes
        ? result.inlineNodeBytes - separateBytes : 0u;
    return result;
}
