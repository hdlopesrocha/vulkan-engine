#include "src/core/clothing/GarmentCatalogueEntry.hpp"

#include <algorithm>

bool GarmentCatalogueEntry::validate(std::string* error) const {
    if (!definition.validate(error)) return false;
    if (compatibleMaterialProfiles.empty()) {
        if (error) *error = "catalogue entry has no compatible material profiles";
        return false;
    }
    for (const std::string& profile : compatibleMaterialProfiles) {
        if (profile.empty()) {
            if (error) *error = "catalogue entry has empty material profile";
            return false;
        }
    }
    return true;
}

uint64_t GarmentCatalogueEntry::contentHash() const {
    uint64_t hash = definition.contentHash();
    for (const std::string& profile : compatibleMaterialProfiles) {
        for (unsigned char c : profile) {
            hash ^= c;
            hash *= 1099511628211ull;
        }
        hash ^= 0xffu;
        hash *= 1099511628211ull;
    }
    return hash;
}

std::vector<std::string> GarmentCatalogueEntry::optionalDetailTypes() const {
    std::vector<std::string> out;
    for (const GarmentComponent& component : definition.components) {
        const std::string key = garmentComponentTypeKey(component.type);
        if (std::find(out.begin(), out.end(), key) == out.end())
            out.push_back(key);
    }
    return out;
}
