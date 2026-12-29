#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/core/clothing/GarmentFitProfile.hpp"
#include "src/core/clothing/GarmentMaterialOverride.hpp"
#include "src/core/clothing/GarmentMaterialSlot.hpp"

// Per-equipped-garment instance configuration stored in outfit definitions.
// References an immutable catalogue garment definition plus body-relative fit
// and appearance overrides; never stores world transforms or generated SDF.
struct GarmentInstanceConfig {
    std::string instanceId;
    std::string garmentId;
    GarmentFitProfile fitProfile = GarmentFitProfile::Regular;
    bool fitProfileExplicit = false;
    std::map<std::string, float> fitOverrides;
    // Geometry/detail component parameter overrides keyed by
    // "<componentId>/<parameter>" (component ids may contain dots). Values
    // are validated against the garment's component types at runtime.
    std::map<std::string, float> geometryOverrides;
    std::vector<GarmentMaterialOverride> materialOverrides;
    int layerPriorityOffset = 0;
    float interGarmentClearance = 0.0025f;
    bool enabled = true;
    bool visible = true;

    void sanitize();
    bool validate(std::string* error = nullptr) const;
    const GarmentMaterialOverride* findMaterialOverride(
        const std::string& slot) const;
    GarmentMaterialOverride& ensureMaterialOverride(const std::string& slot,
                                                    bool* created = nullptr);
    uint64_t contentHash() const;
};
