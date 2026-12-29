#include "src/core/clothing/GarmentMaterialSet.hpp"

#include <algorithm>
#include <cmath>

bool GarmentMaterialSet::resolve(const GarmentDefinition& definition,
                                 const GarmentFabricLibrary& library,
                                 std::string* error) {
    std::map<std::string, GarmentFabricMaterial> resolved;
    for (const GarmentMaterialSlot& slot : definition.materialSlots) {
        GarmentFabricMaterial material;
        std::string profileError;
        if (!material.configureFromProfile(library, slot.profile,
                                           &profileError)) {
            if (error)
                *error = "material slot '" + slot.slot + "': " + profileError;
            return false;
        }
        material.setBaseColor(slot.baseColor);
        material.setSurfaceDetailIntensity(slot.surfaceDetail);
        material.colorVariationScale = std::clamp(slot.colorVariation * 2.5f,
                                                  0.0f, 2.0f);
        if (!slot.pattern.empty() && slot.pattern != "solid") {
            GarmentFabricPattern pattern;
            if (garmentFabricPatternFromKey(slot.pattern.c_str(), pattern))
                material.setPattern(pattern);
        }
        material.wearEnabled = slot.wearEnabled;
        if (!material.validate(error)) return false;
        resolved.emplace(slot.slot, std::move(material));
    }
    slots_ = std::move(resolved);
    return true;
}

bool GarmentMaterialSet::setSlotProfile(const std::string& slot,
                                        const std::string& profileId,
                                        const GarmentFabricLibrary& library,
                                        std::string* error) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) {
        if (error) *error = "unknown garment material slot: " + slot;
        return false;
    }
    const glm::vec3 color = material->baseColor;
    const float detail = material->surfaceDetailIntensity;
    const float colorScale = material->colorVariationScale;
    const bool wear = material->wearEnabled;
    if (!material->configureFromProfile(library, profileId, error))
        return false;
    // Keep explicit per-instance colour/detail overrides when switching fabric.
    if (!colorOverride_.empty()) material->setBaseColor(color);
    material->setSurfaceDetailIntensity(detail);
    material->colorVariationScale = colorScale;
    material->wearEnabled = wear;
    return true;
}

bool GarmentMaterialSet::setSlotColor(const std::string& slot,
                                      const glm::vec3& color) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setBaseColor(color);
    colorOverride_[slot] = color;
    return true;
}

bool GarmentMaterialSet::setSlotRoughness(const std::string& slot,
                                          float roughness) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setRoughness(roughness);
    return true;
}

bool GarmentMaterialSet::setSlotSurfaceDetail(const std::string& slot,
                                              float intensity) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setSurfaceDetailIntensity(intensity);
    return true;
}

bool GarmentMaterialSet::setSlotTextileScale(const std::string& slot,
                                             float scale) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setTextileScale(scale);
    return true;
}

bool GarmentMaterialSet::setSlotPattern(const std::string& slot,
                                        GarmentFabricPattern pattern) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setPattern(pattern);
    return true;
}

bool GarmentMaterialSet::setSlotBumpStrength(const std::string& slot,
                                             float strength) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setBumpStrength(strength);
    return true;
}

bool GarmentMaterialSet::setSlotNormalStrength(const std::string& slot,
                                               float strength) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setNormalStrength(strength);
    return true;
}

bool GarmentMaterialSet::setSlotWearEnabled(const std::string& slot,
                                            bool enabled) {
    GarmentFabricMaterial* material = find(slot);
    if (!material) return false;
    material->setWearEnabled(enabled);
    return true;
}

const GarmentFabricMaterial* GarmentMaterialSet::find(
    const std::string& slot) const {
    const auto it = slots_.find(slot);
    return it != slots_.end() ? &it->second : nullptr;
}

GarmentFabricMaterial* GarmentMaterialSet::find(const std::string& slot) {
    const auto it = slots_.find(slot);
    return it != slots_.end() ? &it->second : nullptr;
}

std::vector<std::string> GarmentMaterialSet::slotNames() const {
    std::vector<std::string> names;
    names.reserve(slots_.size());
    for (const auto& [name, material] : slots_) {
        (void)material;
        names.push_back(name);
    }
    return names;
}

size_t GarmentMaterialSet::packGpuRecords(
    std::vector<GarmentFabricGpuRecord>& out) const {
    out.clear();
    out.reserve(slots_.size());
    for (const auto& [slot, material] : slots_) {
        (void)slot;
        out.push_back(material.packGpuRecord());
    }
    return out.size();
}

size_t GarmentMaterialSet::packGpuWords(std::vector<glm::vec4>& out) const {
    out.clear();
    out.reserve(slots_.size() * 6u);
    for (const auto& [slot, material] : slots_) {
        (void)slot;
        const GarmentFabricGpuRecord record = material.packGpuRecord();
        out.push_back(record.colorRoughness);
        out.push_back(record.surfaceParams);
        out.push_back(record.patternParams);
        out.push_back(record.detailParams);
        out.push_back(record.lodParams);
        out.push_back(record.reserved);
    }
    return out.size();
}

uint64_t GarmentMaterialSet::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    for (const auto& [slot, material] : slots_) {
        for (unsigned char c : slot) {
            hash ^= c;
            hash *= 1099511628211ull;
        }
        const uint64_t materialHash = material.contentHash();
        hash ^= materialHash + 0x9e3779b97f4a7c15ull + (hash << 6) + (hash >> 2);
    }
    return hash;
}
