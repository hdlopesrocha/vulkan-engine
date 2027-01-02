#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"

// Explicit typology/style/region/period choice for deterministic settlement
// distributions. The planner never invents a fallback house; every site uses
// one configured choice and is dispatched through the existing A1 resolver.
struct SettlementTypologyChoice {
    std::string typologyId;
    std::string styleId;
    std::string regionId;
    std::string periodId;
    std::vector<std::string> cultureIds;
    int year = -1000000;
    int detailLevel = -1; // -1 = keep existing generator/default
    int weight = 1;       // deterministic cycle repetitions, > 0

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& value);
};
