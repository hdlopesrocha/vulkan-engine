#include "src/core/clothing/GarmentComponent.hpp"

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

}  // namespace

float GarmentComponent::parameter(const std::string& key, float fallback) const {
    const auto it = parameters.find(key);
    if (it == parameters.end() || !std::isfinite(it->second)) return fallback;
    return it->second;
}

bool GarmentComponent::hasParameter(const std::string& key) const {
    return parameters.find(key) != parameters.end();
}

void GarmentComponent::setParameter(const std::string& key, float value) {
    if (std::isfinite(value)) parameters[key] = value;
}

void GarmentComponent::sanitize() {
    if (id.empty()) id = garmentComponentTypeKey(type);
    if (materialSlot.empty()) materialSlot = "body";
    if (attachmentRegion.empty()) attachmentRegion = "torso";
    if (static_cast<uint32_t>(type) >=
        static_cast<uint32_t>(GarmentComponentType::Count))
        type = GarmentComponentType::TorsoShell;
    if (!std::isfinite(localOffset.x) || !std::isfinite(localOffset.y) ||
        !std::isfinite(localOffset.z))
        localOffset = glm::vec3(0.0f);
    if (!std::isfinite(localRotationDeg.x) ||
        !std::isfinite(localRotationDeg.y) ||
        !std::isfinite(localRotationDeg.z))
        localRotationDeg = glm::vec3(0.0f);
    for (auto& [key, value] : parameters) {
        (void)key;
        if (!std::isfinite(value)) value = 0.0f;
    }
    for (GarmentBoneBinding& binding : boneBindings) binding.sanitize();
}

bool GarmentComponent::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("component id is empty");
    if (static_cast<uint32_t>(type) >=
        static_cast<uint32_t>(GarmentComponentType::Count))
        return fail("component '" + id + "' has invalid type");
    if (materialSlot.empty())
        return fail("component '" + id + "' has no material slot");
    if (attachmentRegion.empty())
        return fail("component '" + id + "' has no attachment region");
    if (garmentComponentIsCutOnly(type) && parentComponent.empty())
        return fail("cut component '" + id + "' requires parentComponent");
    for (const auto& [key, value] : parameters) {
        if (key.empty()) return fail("component '" + id + "' has empty parameter key");
        if (!std::isfinite(value))
            return fail("component '" + id + "' parameter '" + key +
                        "' is not finite");
    }
    for (const GarmentBoneBinding& binding : boneBindings) {
        std::string bindingError;
        if (!binding.validate(&bindingError))
            return fail("component '" + id + "': " + bindingError);
    }
    return true;
}

uint64_t GarmentComponent::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvMix(hash, id.data(), id.size());
    const uint32_t typeId = static_cast<uint32_t>(type);
    hash = fnvMix(hash, &typeId, sizeof(typeId));
    hash = fnvMix(hash, materialSlot.data(), materialSlot.size());
    hash = fnvMix(hash, attachmentRegion.data(), attachmentRegion.size());
    hash = fnvMix(hash, parentComponent.data(), parentComponent.size());
    hash = fnvMix(hash, &mirrored, sizeof(mirrored));
    hash = fnvMix(hash, &enabled, sizeof(enabled));
    hash = fnvMix(hash, &localOffset, sizeof(localOffset));
    hash = fnvMix(hash, &localRotationDeg, sizeof(localRotationDeg));
    for (const auto& [key, value] : parameters) {
        hash = fnvMix(hash, key.data(), key.size());
        hash = fnvMix(hash, &value, sizeof(value));
    }
    for (const GarmentBoneBinding& binding : boneBindings)
        hash ^= binding.contentHash() + 0x9e3779b97f4a7c15ull +
                (hash << 6) + (hash >> 2);
    return hash;
}
