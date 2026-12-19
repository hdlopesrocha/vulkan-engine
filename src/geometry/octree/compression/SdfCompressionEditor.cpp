#include "src/geometry/octree/compression/SdfCompressionEditor.hpp"

#include <algorithm>
#include <limits>
#include <map>
#include <vector>

#include "src/geometry/octree/compression/SdfCompressionEngine.hpp"

namespace {

bool instanceIntersectsCube(const SdfSpatialInstance& instance, const BoundingCube& cube) {
    glm::vec3 mn(std::numeric_limits<float>::max());
    glm::vec3 mx(std::numeric_limits<float>::lowest());
    for (int corner = 0; corner < 8; ++corner) {
        const glm::vec3 local((corner & 4) ? 1.0f : 0.0f,
                              (corner & 2) ? 1.0f : 0.0f,
                              (corner & 1) ? 1.0f : 0.0f);
        const glm::vec3 world = instance.localToWorld(local);
        mn = glm::min(mn, world);
        mx = glm::max(mx, world);
    }
    const glm::vec3 cubeMin = cube.getMin();
    const glm::vec3 cubeMax = cube.getMax();
    const float eps = 1.0e-4f * std::max(cube.getLengthX(), 1.0f);
    for (int a = 0; a < 3; ++a) {
        if (mx[a] < cubeMin[a] - eps || mn[a] > cubeMax[a] + eps) return false;
    }
    return true;
}

void refreshStats(SdfCompressedOctree& document) {
    const uint64_t originalBytes = document.stats.originalBytes;
    const uint64_t sourceNodes = document.stats.sourceNodes;
    const uint64_t surfaceNodes = document.stats.surfaceSourceNodes;
    document.stats = SdfCompressionEngine::summarize(document);
    document.stats.originalBytes = originalBytes;
    document.stats.sourceNodes = sourceNodes;
    document.stats.surfaceSourceNodes = surfaceNodes;
    document.stats.compressionRatio = document.stats.compressedBytes > 0u
        ? static_cast<double>(originalBytes) /
          static_cast<double>(document.stats.compressedBytes) : 1.0;
}

} // namespace

uint32_t SdfCompressionEditor::referenceCount(const SdfCompressedOctree& document,
                                              uint32_t templateId) {
    uint32_t count = 0u;
    for (const SdfSpatialInstance& instance : document.instances)
        if (instance.templateId == templateId) ++count;
    return count;
}

uint32_t SdfCompressionEditor::detachInstanceTemplate(SdfCompressedOctree& document,
                                                      uint32_t instanceId) {
    if (instanceId >= document.instances.size()) return UINT32_MAX;
    const uint32_t oldTemplate = document.instances[instanceId].templateId;
    if (oldTemplate >= document.templates.size()) return UINT32_MAX;
    if (referenceCount(document, oldTemplate) <= 1u) return oldTemplate;
    SdfGeometryTemplate copy = document.templates[oldTemplate];
    copy.id = static_cast<uint32_t>(document.templates.size());
    const uint32_t newTemplate = document.addTemplate(std::move(copy));
    document.instances[instanceId].templateId = newTemplate;
    refreshStats(document);
    return newTemplate;
}

bool SdfCompressionEditor::updateInstanceTemplate(SdfCompressedOctree& document,
                                                  uint32_t instanceId,
                                                  const SdfGeometryTemplate& updated) {
    if (instanceId >= document.instances.size() || !updated.valid()) return false;
    uint32_t templateId = document.instances[instanceId].templateId;
    if (referenceCount(document, templateId) > 1u) {
        templateId = detachInstanceTemplate(document, instanceId);
        if (templateId == UINT32_MAX) return false;
    }
    if (templateId >= document.templates.size()) return false;
    document.templates[templateId] = updated;
    document.templates[templateId].id = templateId;
    refreshStats(document);
    return document.validate();
}

uint32_t SdfCompressionEditor::recompressRegion(SdfCompressedOctree& document,
                                                const SdfSourceTree& source,
                                                int32_t nodeIndex,
                                                const SdfCompressionConfig& config) {
    if (!source.containsNode(nodeIndex) ||
        static_cast<size_t>(nodeIndex) >= source.nodeCubes.size())
        return 0u;
    const BoundingCube dirtyCube = source.nodeCubes[static_cast<size_t>(nodeIndex)];
    SdfCompressedOctree next;
    next.formatVersion = document.formatVersion;
    next.config = config;
    next.rootTemplate = document.rootTemplate;
    next.rootInstance = document.rootInstance;
    next.templates = document.templates;
    std::map<uint32_t, uint32_t> templateMap;
    uint32_t affected = 0u;
    for (const SdfSpatialInstance& instance : document.instances) {
        if (instanceIntersectsCube(instance, dirtyCube)) {
            ++affected;
            continue;
        }
        SdfSpatialInstance kept = instance;
        next.instances.push_back(kept);
    }
    const SdfCompressedOctree region =
        SdfCompressionEngine::compressRegion(source, nodeIndex, config);
    const uint32_t templateBase = static_cast<uint32_t>(next.templates.size());
    for (const SdfGeometryTemplate& t : region.templates) {
        SdfGeometryTemplate copy = t;
        copy.id = static_cast<uint32_t>(next.templates.size());
        next.templates.push_back(std::move(copy));
    }
    for (const SdfSpatialInstance& inst : region.instances) {
        SdfSpatialInstance copy = inst;
        copy.templateId += templateBase;
        next.instances.push_back(std::move(copy));
    }
    if (next.rootInstance >= next.instances.size())
        next.rootInstance = next.instances.empty() ? 0u
            : static_cast<uint32_t>(next.instances.size() - 1u);
    next.stats = document.stats;
    next.stats.originalBytes = source.nodes.size() * sizeof(SdfSourceNode);
    next.stats.sourceNodes = source.nodes.size();
    next.stats.surfaceSourceNodes = source.surfaceNodeCount();
    document = std::move(next);
    refreshStats(document);
    (void)templateMap;
    return affected > 0u ? affected : static_cast<uint32_t>(region.instances.size());
}

void SdfCompressionEditor::compactTemplates(SdfCompressedOctree& document) {
    std::vector<int32_t> remap(document.templates.size(), -1);
    std::vector<SdfGeometryTemplate> templates;
    for (SdfSpatialInstance& instance : document.instances) {
        if (instance.templateId >= document.templates.size()) continue;
        int32_t& mapped = remap[instance.templateId];
        if (mapped < 0) {
            mapped = static_cast<int32_t>(templates.size());
            SdfGeometryTemplate copy = document.templates[instance.templateId];
            copy.id = static_cast<uint32_t>(mapped);
            templates.push_back(std::move(copy));
        }
        instance.templateId = static_cast<uint32_t>(mapped);
    }
    document.templates = std::move(templates);
    if (document.rootTemplate < remap.size() && remap[document.rootTemplate] >= 0)
        document.rootTemplate = static_cast<uint32_t>(remap[document.rootTemplate]);
    refreshStats(document);
}
