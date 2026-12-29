#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/vehicles/VehicleAssembly.hpp"
#include "src/world/vehicles/VehiclePartDefinition.hpp"

// Practical compatibility checks between a component-library definition and
// a concrete vehicle instance. The rules are declarative metadata on the part
// (`vehicleCategories` plus `constraints.requires` with exact keys, `*Min` and
// `*Max` numeric bounds); there is no constraint solver.
struct VehicleCompatibilityResult {
    bool compatible = true;
    std::string reason;
};

class VehicleCompatibility {
public:
    static VehicleCompatibilityResult check(const VehiclePartDefinition& part,
                                            const VehicleAssembly& vehicle);

    static const geojson::Value* findConfigValue(const geojson::Value& config,
                                                 const std::string& key);
    static bool configString(const geojson::Value& config, const std::string& key,
                             std::string& out);
    static bool configNumber(const geojson::Value& config, const std::string& key,
                             float& out);
};
