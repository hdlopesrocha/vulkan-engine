#include "src/core/clothing/GarmentInstanceConfig.hpp"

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
    const uint32_t len = static_cast<uint32_t>(value.size());
    hash = fnvMix(hash, &len, sizeof(len));
    return fnvMix(hash, value.data(), value.size());
}

}  // namespace

void GarmentInstanceConfig::sanitize() {
    if (garmentId.empty()) garmentId = "garment.unnamed";
    if (instanceId.empty()) instanceId = garmentId;
    if (static_cast<uint32_t>(fitProfile) >=
        static_cast<uint32_t>(GarmentFitProfile::Count))
        fitProfile = GarmentFitProfile::Regular;
    for (auto& [key, value] : fitOverrides) {
        (void)key;
        if (!std::isfinite(value)) value = 0.0f;
    }
    for (auto& [key, value] : geometryOverrides) {
        (void)key;
        if (!std::isfinite(value)) value = 0.0f;
    }
    layerPriorityOffset = std::clamp(layerPriorityOffset, -100, 100);
    if (!std::isfinite(interGarmentClearance) || interGarmentClearance < 0.0f)
        interGarmentClearance = 0.0025f;
    interGarmentClearance = std::clamp(interGarmentClearance, 0.0f, 0.05f);
    for (GarmentMaterialOverride& override : materialOverrides)
        override.sanitize();
}

bool GarmentInstanceConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (instanceId.empty()) return fail("garment instance id is empty");
    if (garmentId.empty()) return fail("garment instance has no garmentId");
    if (static_cast<uint32_t>(fitProfile) >=
        static_cast<uint32_t>(GarmentFitProfile::Count))
        return fail("invalid garment instance fit profile");
    for (const auto& [key, value] : fitOverrides) {
        if (garmentFitParameterIndex(key.c_str()) < 0)
            return fail("unknown fit override parameter: " + key);
        if (!std::isfinite(value))
            return fail("non-finite fit override: " + key);
    }
    for (const auto& [key, value] : fitOverrides) {
        (void)key;
        if (!std::isfinite(value))
            return fail("non-finite fit override value");
    }
    for (const auto& [key, value] : geometryOverrides) {
        if (key.find('/') == std::string::npos ||
            key.find('/') == 0 || key.find('/') + 1 >= key.size())
            return fail("invalid geometry override key: " + key);
        if (!std::isfinite(value))
            return fail("non-finite geometry override: " + key);
    }
    if (layerPriorityOffset < -100 || layerPriorityOffset > 100)
        return fail("layerPriorityOffset out of range");
    if (!std::isfinite(interGarmentClearance) ||
        interGarmentClearance < 0.0f || interGarmentClearance > 0.05f)
        return fail("interGarmentClearance out of range");
    bool hasBodyOverride = false;
    for (const GarmentMaterialOverride& override : materialOverrides) {
        if (!override.validate(error)) return false;
        if (override.slot == "body") hasBodyOverride = true;
    }
    (void)hasBodyOverride;
    return true;
}

const GarmentMaterialOverride* GarmentInstanceConfig::findMaterialOverride(
    const std::string& slot) const {
    for (const GarmentMaterialOverride& override : materialOverrides)
        if (override.slot == slot) return &override;
    return nullptr;
}

GarmentMaterialOverride& GarmentInstanceConfig::ensureMaterialOverride(
    const std::string& slot, bool* created) {
    for (GarmentMaterialOverride& override : materialOverrides) {
        if (override.slot == slot) {
            if (created) *created = false;
            return override;
        }
    }
    GarmentMaterialOverride override;
    override.slot = slot;
    materialOverrides.push_back(override);
    if (created) *created = true;
    return materialOverrides.back();
}

uint64_t GarmentInstanceConfig::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvString(hash, instanceId);
    hash = fnvString(hash, garmentId);
    hash = fnvMix(hash, &fitProfile, sizeof(fitProfile));
    hash = fnvMix(hash, &fitProfileExplicit, sizeof(fitProfileExplicit));
    for (const auto& [key, value] : fitOverrides) {
        hash = fnvString(hash, key);
        hash = fnvMix(hash, &value, sizeof(value));
    }
    for (const auto& [key, value] : geometryOverrides) {
        hash = fnvString(hash, key);
        hash = fnvMix(hash, &value, sizeof(value));
    }
    for (const GarmentMaterialOverride& override : materialOverrides) {
        hash = fnvString(hash, override.slot);
        hash = fnvString(hash, override.profile);
        hash = fnvMix(hash, &override.hasBaseColor, sizeof(override.hasBaseColor));
        hash = fnvMix(hash, &override.baseColor, sizeof(override.baseColor));
        hash = fnvMix(hash, &override.roughness, sizeof(override.roughness));
        hash = fnvMix(hash, &override.surfaceDetail, sizeof(override.surfaceDetail));
        hash = fnvMix(hash, &override.textileScale, sizeof(override.textileScale));
        hash = fnvMix(hash, &override.bumpStrength, sizeof(override.bumpStrength));
        hash = fnvMix(hash, &override.normalStrength, sizeof(override.normalStrength));
        hash = fnvString(hash, override.pattern);
        hash = fnvMix(hash, &override.wearEnabled, sizeof(override.wearEnabled));
    }
    hash = fnvMix(hash, &layerPriorityOffset, sizeof(layerPriorityOffset));
    hash = fnvMix(hash, &interGarmentClearance, sizeof(interGarmentClearance));
    hash = fnvMix(hash, &enabled, sizeof(enabled));
    hash = fnvMix(hash, &visible, sizeof(visible));
    return hash;
}
