#include "src/geometry/octree/compression/SdfCompressedOctree.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/geometry/sdf/core/SDF.hpp"

namespace {
bool templateReferencesCycle(const std::vector<SdfGeometryTemplate>& templates,
                             uint32_t id, std::vector<uint8_t>& state) {
    if (id >= templates.size()) return true;
    if (state[id] == 1) return true;
    if (state[id] == 2) return false;
    state[id] = 1;
    const SdfGeometryTemplate& t = templates[id];
    if (t.kind == SdfRepresentationKind::Structural) {
        for (int32_t child : t.structural.children) {
            if (child < 0) continue;
            if (static_cast<size_t>(child) >= templates.size()) return true;
            if (templateReferencesCycle(templates, static_cast<uint32_t>(child), state))
                return true;
        }
    }
    state[id] = 2;
    return false;
}
} // namespace

uint64_t SdfCompressedOctree::payloadBytes() const {
    uint64_t bytes = sizeof(SdfCompressedOctree);
    for (const SdfGeometryTemplate& t : templates) bytes += t.payloadBytes();
    bytes += instances.size() * sizeof(SdfSpatialInstance);
    return bytes;
}

uint64_t SdfCompressedOctree::memoryBytes() const {
    return payloadBytes();
}

bool SdfCompressedOctree::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (templates.size() > 1u << 20u) return fail("template count out of range");
    if (instances.size() > 1u << 24u) return fail("instance count out of range");
    auto finiteNonNegative = [](float v) {
        return std::isfinite(v) && v >= 0.0f;
    };
    for (size_t i = 0; i < templates.size(); ++i) {
        const SdfGeometryTemplate& t = templates[i];
        if (!t.valid()) return fail("invalid template " + std::to_string(i));
        if (!std::isfinite(t.localMin.x) || !std::isfinite(t.localMin.y) ||
            !std::isfinite(t.localMin.z) || !std::isfinite(t.localMax.x) ||
            !std::isfinite(t.localMax.y) || !std::isfinite(t.localMax.z) ||
            t.localMax.x <= t.localMin.x || t.localMax.y <= t.localMin.y ||
            t.localMax.z <= t.localMin.z)
            return fail("invalid template local bounds");
        if (!finiteNonNegative(t.errorBounds.maxSdfError) ||
            !finiteNonNegative(t.errorBounds.rmsSdfError) ||
            !finiteNonNegative(t.errorBounds.normalizedError) ||
            !finiteNonNegative(t.errorBounds.surfaceSensitiveError) ||
            !finiteNonNegative(t.errorBounds.surfaceDisplacement) ||
            !finiteNonNegative(t.errorBounds.normalDeviationDegrees) ||
            !std::isfinite(t.errorBounds.lipschitzEstimate) ||
            t.errorBounds.lipschitzEstimate < 1.0f ||
            !finiteNonNegative(t.errorBounds.conservativeError) ||
            t.errorBounds.conservativeError + 1.0e-6f < t.errorBounds.maxSdfError)
            return fail("invalid template error bounds");
        if (!std::isfinite(t.gpuEvalCost) || t.gpuEvalCost <= 0.0f)
            return fail("invalid template GPU cost");
        if (t.structural.valid) {
            for (int32_t child : t.structural.children)
                if (child >= 0 && static_cast<size_t>(child) >= templates.size())
                    return fail("template child reference out of range");
        }
        if (t.kind == SdfRepresentationKind::Fourier) {
            if (!t.fourier.valid()) return fail("invalid Fourier payload");
            const int n = t.fourier.gridResolution;
            for (size_t k = 0; k < t.fourier.frequencies.size(); ++k) {
                const uint16_t f = t.fourier.frequencies[k];
                if ((f & 63u) >= static_cast<uint32_t>(n) ||
                    ((f >> 6u) & 63u) >= static_cast<uint32_t>(n) ||
                    ((f >> 12u) & 63u) >= static_cast<uint32_t>(n) ||
                    !std::isfinite(t.fourier.coefficients[k]))
                    return fail("invalid Fourier term");
            }
        } else if (t.kind == SdfRepresentationKind::Wavelet) {
            if (!t.wavelet.valid()) return fail("invalid wavelet payload");
            if (t.wavelet.levelOffsets.front() != 0u ||
                t.wavelet.levelOffsets.back() != t.wavelet.positions.size())
                return fail("invalid wavelet level offsets");
            const uint64_t samples = static_cast<uint64_t>(t.wavelet.gridResolution) *
                                     t.wavelet.gridResolution *
                                     t.wavelet.gridResolution;
            for (uint32_t p : t.wavelet.positions)
                if (p >= samples) return fail("invalid wavelet position");
            for (float c : t.wavelet.coefficients)
                if (!std::isfinite(c)) return fail("non-finite wavelet coefficient");
        } else if (t.kind == SdfRepresentationKind::LowRank) {
            if (!t.lowRank.valid()) return fail("invalid low-rank payload");
            for (float v : t.lowRank.left)
                if (!std::isfinite(v)) return fail("non-finite low-rank factor");
            for (float v : t.lowRank.right)
                if (!std::isfinite(v)) return fail("non-finite low-rank factor");
        } else if (t.kind == SdfRepresentationKind::Lorenzo) {
            if (!t.lorenzo.valid()) return fail("invalid Lorenzo payload");
        } else if (t.kind == SdfRepresentationKind::BlockFloat) {
            if (!t.blockFloat.valid()) return fail("invalid BlockFloat payload");
        } else if (t.kind == SdfRepresentationKind::AdaptiveQuant) {
            if (!t.adaptiveQuant.valid()) return fail("invalid AdaptiveQuant payload");
        }
    }
    std::vector<uint8_t> state(templates.size(), 0);
    for (size_t i = 0; i < templates.size(); ++i)
        if (templateReferencesCycle(templates, static_cast<uint32_t>(i), state))
            return fail("cyclic template reference");
    for (const SdfSpatialInstance& instance : instances) {
        if (instance.templateId >= templates.size())
            return fail("instance template reference out of range");
        if (!std::isfinite(instance.scale.x) || !std::isfinite(instance.scale.y) ||
            !std::isfinite(instance.scale.z) || instance.minimumScale() <= 0.0f)
            return fail("invalid instance scale");
        if (!std::isfinite(instance.position.x) || !std::isfinite(instance.position.y) ||
            !std::isfinite(instance.position.z))
            return fail("invalid instance position");
        if (!std::isfinite(instance.errorBounds.maxSdfError) ||
            instance.errorBounds.maxSdfError < 0.0f ||
            !std::isfinite(instance.errorBounds.rmsSdfError) ||
            instance.errorBounds.rmsSdfError < 0.0f ||
            !std::isfinite(instance.errorBounds.conservativeError) ||
            instance.errorBounds.conservativeError < 0.0f)
            return fail("invalid instance error bounds");
    }
    return true;
}

const SdfGeometryTemplate* SdfCompressedOctree::templateById(uint32_t id) const {
    return id < templates.size() ? &templates[id] : nullptr;
}

SdfGeometryTemplate* SdfCompressedOctree::mutableTemplateById(uint32_t id) {
    return id < templates.size() ? &templates[id] : nullptr;
}

uint32_t SdfCompressedOctree::addTemplate(SdfGeometryTemplate tmpl) {
    const uint32_t id = static_cast<uint32_t>(templates.size());
    tmpl.id = id;
    templates.push_back(std::move(tmpl));
    return id;
}

uint32_t SdfCompressedOctree::addInstance(SdfSpatialInstance instance) {
    const uint32_t id = static_cast<uint32_t>(instances.size());
    instance.id = id;
    instances.push_back(std::move(instance));
    return id;
}

int32_t SdfCompressedOctree::findRegionInstance(const glm::vec3& world) const {
    int32_t best = -1;
    float bestVolume = std::numeric_limits<float>::max();
    for (size_t i = 0; i < instances.size(); ++i) {
        const SdfSpatialInstance& inst = instances[i];
        const glm::vec3 local = inst.worldToLocal(world);
        if (local.x < 0.0f || local.y < 0.0f || local.z < 0.0f ||
            local.x > 1.0f || local.y > 1.0f || local.z > 1.0f)
            continue;
        const float volume = inst.scale.x * inst.scale.y * inst.scale.z;
        if (best < 0 || volume < bestVolume) {
            best = static_cast<int32_t>(i);
            bestVolume = volume;
        }
    }
    return best;
}

float SdfCompressedOctree::evaluateInstance(const SdfSpatialInstance& instance,
                                            const glm::vec3& world,
                                            int lodLevel) const {
    const SdfGeometryTemplate* tmpl = templateById(instance.templateId);
    if (!tmpl || !tmpl->valid()) return INFINITY;
    if (tmpl->kind == SdfRepresentationKind::Structural) {
        // Recursive structural DAG evaluation.
        uint32_t id = instance.templateId;
        glm::vec3 local = instance.worldToLocal(world);
        for (int depth = 0; depth < 64; ++depth) {
            const SdfGeometryTemplate* current = templateById(id);
            if (!current || !current->structural.valid) return INFINITY;
            const glm::vec3 l = glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f));
            const int x = l.x >= 0.5f ? 4 : 0;
            const int y = l.y >= 0.5f ? 2 : 0;
            const int z = l.z >= 0.5f ? 1 : 0;
            const int slot = x + y + z;
            const int32_t child = current->structural.children[slot];
            if (child >= 0) {
                local = glm::clamp(local * 2.0f - glm::vec3(x ? 1.0f : 0.0f,
                                                             y ? 1.0f : 0.0f,
                                                             z ? 1.0f : 0.0f),
                                   glm::vec3(0.0f), glm::vec3(1.0f));
                id = static_cast<uint32_t>(child);
                continue;
            }
            float sdf[8];
            for (int i = 0; i < 8; ++i) sdf[i] = current->structural.sdf[i];
            const BoundingCube cube(glm::vec3(0.0f), 1.0f);
            return SDF::interpolate(sdf, l, cube);
        }
        return INFINITY;
    }
    const glm::vec3 local = instance.worldToLocal(world);
    if (local.x < -1.0e-4f || local.y < -1.0e-4f || local.z < -1.0e-4f ||
        local.x > 1.0f + 1.0e-4f || local.y > 1.0f + 1.0e-4f ||
        local.z > 1.0f + 1.0e-4f)
        return INFINITY;
    const float localValue = tmpl->evaluateLocal(glm::clamp(local, glm::vec3(0.0f), glm::vec3(1.0f)),
                                                  lodLevel);
    return instance.conservativeWorldDistance(localValue);
}

float SdfCompressedOctree::evaluate(const glm::vec3& world, int lodLevel) const {
    if (!templates.empty() && rootTemplate < templates.size() &&
        !instances.empty() && templates[rootTemplate].kind == SdfRepresentationKind::Structural) {
        return evaluateInstance(instances[rootInstance], world, lodLevel);
    }
    const int32_t found = findRegionInstance(world);
    if (found < 0) return INFINITY;
    return evaluateInstance(instances[static_cast<size_t>(found)], world, lodLevel);
}

SdfVolume SdfCompressedOctree::reconstructRegion(uint32_t instanceId, int resolution,
                                                 int lodLevel) const {
    if (instanceId >= instances.size()) return SdfVolume();
    const SdfSpatialInstance& inst = instances[instanceId];
    const SdfGeometryTemplate* tmpl = templateById(inst.templateId);
    if (!tmpl) return SdfVolume();
    return tmpl->reconstructVolume(resolution, lodLevel);
}

uint64_t SdfCompressedOctree::geometryHash() const {
    uint64_t h = 1469598103934665603ull;
    for (const SdfGeometryTemplate& t : templates) {
        h ^= t.structuralHash;
        h *= 1099511628211ull;
        h ^= t.geometrySignature;
        h *= 1099511628211ull;
        h ^= static_cast<uint64_t>(t.kind);
        h *= 1099511628211ull;
    }
    for (const SdfSpatialInstance& i : instances) {
        h ^= (static_cast<uint64_t>(i.templateId) << 32) ^ i.id;
        h *= 1099511628211ull;
    }
    return h;
}
