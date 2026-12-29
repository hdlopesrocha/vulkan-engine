#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"

#include <algorithm>
#include <cmath>

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnvString(uint64_t hash, const std::string& value) {
    const uint32_t size = static_cast<uint32_t>(value.size());
    hash = fnvMix(hash, &size, sizeof(size));
    return fnvMix(hash, value.data(), value.size());
}

}  // namespace

void GarmentGeometryTemplate::buildModel() {
    // Assign a compact per-template material slot index (0..31) into each
    // primitive's surfaceSubId. The dynamic SDF shader uses the low 5 bits of
    // the winning primitive's sub-id to select the garment fabric record.
    materialSlotNames.clear();
    for (const std::string& slot : componentMaterialSlots) {
        if (slot.empty()) continue;
        if (std::find(materialSlotNames.begin(), materialSlotNames.end(),
                      slot) == materialSlotNames.end())
            materialSlotNames.push_back(slot);
    }
    if (materialSlotNames.empty() && !componentMaterialSlots.empty() &&
        !componentMaterialSlots[0].empty())
        materialSlotNames.push_back(componentMaterialSlots[0]);
    for (CharacterPrimitive& p : primitives) {
        const uint32_t group = p.surfaceGroup;
        uint32_t slotIndex = 0u;
        if (group > 0u && group <= componentMaterialSlots.size()) {
            const std::string& slot = componentMaterialSlots[group - 1u];
            for (size_t i = 0; i < materialSlotNames.size(); ++i)
                if (materialSlotNames[i] == slot) {
                    slotIndex = static_cast<uint32_t>(i);
                    break;
                }
        }
        p.surfaceSubId = slotIndex & 31u;
    }
    model.build(primitives, 1.0f);
    if (model.valid()) {
        valid_ = true;
        boundsMin = model.boundsMin();
        boundsMax = model.boundsMax();
    } else {
        valid_ = false;
        boundsMin = glm::vec3(0.0f);
        boundsMax = glm::vec3(0.0f);
    }
}

float GarmentGeometryTemplate::evaluate(const glm::vec3& point,
                                        CharacterSdfQueryStats* stats) const {
    if (!valid()) return 1.0e30f;
    return model.evaluate(point, kAllAnatomicalLayersMask, stats);
}

bool GarmentGeometryTemplate::evaluateNormal(const glm::vec3& point,
                                             glm::vec3& outNormal,
                                             float epsilon) const {
    if (!valid()) return false;
    return model.evaluateNormal(point, outNormal, kAllAnatomicalLayersMask,
                                epsilon);
}

float GarmentGeometryTemplate::conservativeStep(
    float approximateDistance) const {
    // Existing character primitives already return conservative distances;
    // this helper keeps the conservative call site explicit for garment
    // ray-march integration (never treat an arbitrary approximation as exact).
    return approximateDistance;
}

void GarmentGeometryTemplate::packGpuWords(
    std::vector<glm::vec4>& outWords,
    CharacterSdfPackedField& outField) const {
    if (!valid()) {
        outField = CharacterSdfPackedField{};
        outWords.clear();
        return;
    }
    model.packGpuWords(outWords, outField);
}

std::vector<CharacterPrimitive> GarmentGeometryTemplate::primitivesWithGroupBase(
    uint32_t groupBase) const {
    std::vector<CharacterPrimitive> out = primitives;
    for (CharacterPrimitive& p : out)
        p.surfaceGroup += groupBase;
    return out;
}

uint32_t GarmentGeometryTemplate::groupForComponent(
    const std::string& componentId) const {
    for (size_t i = 0; i < componentIds.size(); ++i) {
        if (componentIds[i] == componentId)
            return static_cast<uint32_t>(i + 1u);
    }
    return 0u;
}

const std::string& GarmentGeometryTemplate::componentIdForGroup(
    uint32_t group) const {
    static const std::string kEmpty;
    if (group == 0u || group > componentIds.size()) return kEmpty;
    return componentIds[group - 1u];
}

const std::string& GarmentGeometryTemplate::materialSlotForGroup(
    uint32_t group) const {
    static const std::string kEmpty;
    if (group == 0u || group > componentMaterialSlots.size()) return kEmpty;
    return componentMaterialSlots[group - 1u];
}

const std::vector<GarmentBoneBinding>*
GarmentGeometryTemplate::bindingsForGroup(uint32_t group) const {
    if (group == 0u || group > componentBindings.size()) return nullptr;
    return &componentBindings[group - 1u];
}

uint32_t GarmentGeometryTemplate::materialSlotIndexForSlot(
    const std::string& slot) const {
    for (size_t i = 0; i < materialSlotNames.size(); ++i)
        if (materialSlotNames[i] == slot) return static_cast<uint32_t>(i);
    return 0u;
}

uint32_t GarmentGeometryTemplate::materialSlotIndexForGroup(
    uint32_t group) const {
    if (group == 0u || group > componentMaterialSlots.size()) return 0u;
    return materialSlotIndexForSlot(componentMaterialSlots[group - 1u]);
}

uint64_t GarmentGeometryTemplate::computeContentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvString(hash, garmentId);
    hash = fnvMix(hash, &schemaVersion, sizeof(schemaVersion));
    const uint32_t primCount = static_cast<uint32_t>(primitives.size());
    hash = fnvMix(hash, &primCount, sizeof(primCount));
    for (const CharacterPrimitive& p : primitives) {
        const uint32_t kind = static_cast<uint32_t>(p.kind);
        const uint32_t style = static_cast<uint32_t>(p.style);
        const uint32_t layer = static_cast<uint32_t>(p.layer);
        const uint32_t region = static_cast<uint32_t>(p.region);
        const uint32_t bone = static_cast<uint32_t>(p.bone);
        hash = fnvMix(hash, &kind, sizeof(kind));
        hash = fnvMix(hash, &style, sizeof(style));
        hash = fnvMix(hash, &layer, sizeof(layer));
        hash = fnvMix(hash, &region, sizeof(region));
        hash = fnvMix(hash, &bone, sizeof(bone));
        hash = fnvMix(hash, &p.center, sizeof(p.center));
        hash = fnvMix(hash, &p.rotation, sizeof(p.rotation));
        hash = fnvMix(hash, &p.radii, sizeof(p.radii));
        hash = fnvMix(hash, &p.blendRadius, sizeof(p.blendRadius));
        hash = fnvMix(hash, &p.bevel, sizeof(p.bevel));
        hash = fnvMix(hash, &p.profilePower, sizeof(p.profilePower));
        hash = fnvMix(hash, &p.sweepCapScale, sizeof(p.sweepCapScale));
        hash = fnvMix(hash, &p.curvature, sizeof(p.curvature));
        hash = fnvMix(hash, &p.surfaceGroup, sizeof(p.surfaceGroup));
        hash = fnvMix(hash, &p.surfaceSubId, sizeof(p.surfaceSubId));
        hash = fnvMix(hash, &p.subtractive, sizeof(p.subtractive));
        const uint32_t sweepCount = static_cast<uint32_t>(p.sweep.size());
        hash = fnvMix(hash, &sweepCount, sizeof(sweepCount));
        for (const CharacterSweepSample& sample : p.sweep) {
            hash = fnvMix(hash, &sample.position, sizeof(sample.position));
            hash = fnvMix(hash, &sample.radii, sizeof(sample.radii));
            hash = fnvMix(hash, &sample.normal, sizeof(sample.normal));
        }
    }
    const uint32_t groupCount = static_cast<uint32_t>(componentIds.size());
    hash = fnvMix(hash, &groupCount, sizeof(groupCount));
    for (size_t i = 0; i < componentIds.size(); ++i) {
        hash = fnvString(hash, componentIds[i]);
        hash = fnvString(hash, i < componentMaterialSlots.size()
                                   ? componentMaterialSlots[i]
                                   : std::string());
        if (i < componentBindings.size()) {
            const uint32_t count =
                static_cast<uint32_t>(componentBindings[i].size());
            hash = fnvMix(hash, &count, sizeof(count));
            for (const GarmentBoneBinding& binding : componentBindings[i]) {
                const uint64_t bindingHash = binding.contentHash();
                hash = fnvMix(hash, &bindingHash, sizeof(bindingHash));
            }
        }
    }
    return hash;
}
