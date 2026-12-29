#pragma once

#include <cstddef>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentFabricProfile.hpp"

// Built-in/loadable reusable fabric profile library. Profiles are data; no
// shader per fabric. Catalogue material slots reference profile IDs resolved
// here and can override parameters per garment instance.
class GarmentFabricLibrary {
public:
    static GarmentFabricLibrary createBuiltin();

    bool registerProfile(const GarmentFabricProfile& profile,
                         std::string* error = nullptr);
    const GarmentFabricProfile* find(const std::string& id) const;
    std::vector<const GarmentFabricProfile*> profiles() const;
    std::vector<std::string> ids() const;
    size_t size() const { return profiles_.size(); }
    void clear() { profiles_.clear(); }

private:
    std::map<std::string, GarmentFabricProfile> profiles_;
};
