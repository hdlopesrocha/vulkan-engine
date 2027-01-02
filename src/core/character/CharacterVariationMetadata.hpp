#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Persistent generation metadata (anatomy schemaVersion 3): identifies the
// deterministic generator algorithm/version, the reference dataset id/version/
// content hash (empty when using the neutral/custom path), seed, variation
// intensity and the explicit request options that affect output. It records
// how a profile was generated without embedding any reference dataset values.
struct CharacterVariationMetadata {
    bool generated = false;
    std::string algorithmId;
    uint32_t algorithmVersion = 0u;
    std::string referenceDatasetId;
    std::string referenceDatasetVersion;
    std::string referenceDatasetHash;
    uint64_t seed = 0u;
    float variationIntensity = 1.0f;
    bool hasAgeOverride = false;
    float ageYears = 30.0f;
    bool hasStatureOverride = false;
    float statureMeters = 1.75f;
    bool hasBodyCompositionOverride = false;
    float bodyMassIndex = 22.0f;
    std::map<std::string, float> fieldOverrides;

    void sanitize();
    bool valid(std::string* error = nullptr) const;
    bool operator==(const CharacterVariationMetadata& other) const;
    bool operator!=(const CharacterVariationMetadata& other) const {
        return !(*this == other);
    }

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
