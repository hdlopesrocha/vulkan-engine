#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// Stable identity and generator binding of one shared building programme.
struct BuildingProgramDescriptor {
    std::string programId;
    std::string generatorId;
    std::string displayName;
    std::string description;

    bool valid() const;
    geojson::Value toJson() const;
};
