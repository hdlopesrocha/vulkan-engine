#pragma once

#include <string>
#include <vector>

#include "src/core/character/TendonDefinition.hpp"

// Deterministic catalogue of major human tendons, finger flexor/extensor
// bundles, rotator-cuff tendons and plantar structures.
class TendonCatalogue {
public:
    static std::vector<TendonDefinition> createDefaultHuman();
    static const TendonDefinition* find(
        const std::vector<TendonDefinition>& tendons, const char* id);
    static bool validate(const std::vector<TendonDefinition>& tendons,
                         std::string* error = nullptr);
};
