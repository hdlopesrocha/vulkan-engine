#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/character/ReferenceCorrelationMatrix.hpp"
#include "src/core/character/ReferenceDatasetMetadata.hpp"
#include "src/core/character/ReferenceTraitDistribution.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Versioned population reference dataset: bibliographic/cohort metadata,
// explicit per-trait marginal distributions and a validated correlation matrix.
// The object is pure data; loading validates everything deterministically and
// rejects malformed/unsupported datasets. Instances are immutable after load
// and may be shared by reference across sampler/generator instances.
class ReferenceDataset {
public:
    static constexpr uint32_t kSchemaVersion = 1u;

    uint32_t schemaVersion = kSchemaVersion;
    ReferenceDatasetMetadata metadata;
    std::vector<ReferenceTraitDistribution> traits;
    ReferenceCorrelationMatrix correlations;

    bool validate(std::string* error = nullptr) const;
    int traitIndex(const std::string& id) const;
    const ReferenceTraitDistribution* trait(const std::string& id) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    std::string canonicalJson() const;
    uint64_t contentHash() const;
    std::string contentHashHex() const;
};
