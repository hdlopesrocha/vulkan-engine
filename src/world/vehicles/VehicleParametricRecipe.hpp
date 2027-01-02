#pragma once

#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/vehicles/AutomotiveBodyCategory.hpp"
#include "src/world/vehicles/AutomotiveBodyDesign.hpp"

class JsonWriter;

// Versioned parametric vehicle recipe (stored under
// configuration.parametric of a `.vkvehicle` user document). The dimensions
// are the supported first-release mechanical parameters; every field maps to
// real regenerated component geometry/placements in
// VehicleParametricGenerator. Constraints are validated before regeneration.
struct VehicleParametricRecipe {
    static constexpr int kVersion = 2;

    int version = kVersion;
    float wheelbase = 2.75f;       // m, axle to axle
    float frontOverhang = 0.935f;  // m, front axle to front bumper
    float rearOverhang = 0.935f;   // m, rear axle to rear bumper
    float width = 1.82f;           // m, body width
    float height = 1.46f;          // m, roof height
    float frontTrack = 1.56f;      // m, front wheel centre to centre
    float rearTrack = 1.56f;       // m, rear wheel centre to centre
    float groundClearance = 0.18f; // m, chassis underside above ground
    float wheelRadius = 0.34f;     // m, tyre radius
    float tireWidth = 0.235f;      // m, tyre section width

    // Phase 14 automotive design controls (category-specific profiles).
    AutomotiveBodyCategory bodyCategory = AutomotiveBodyCategory::Sedan;
    float hoodLength = 1.30f;           // m, nose to windshield base
    float cabinPosition = 0.0f;         // m, cabin longitudinal shift
    float roofCurvature = 0.04f;        // m, roof/hood crown
    float frontSlope = 38.0f;           // deg, windshield rake from horizontal
    float rearSlope = 34.0f;            // deg, rear glass/tailgate rake
    float fenderShape = 0.55f;          // 0..1 fender/haunch sculpting
    float rearBodyArchitecture = 0.55f; // 0..1 trunk/deck/bed/hatch mix

    AutomotiveBodyDesign bodyDesign() const;
    void applyBodyDefaults(AutomotiveBodyCategory category);

    float length() const { return wheelbase + frontOverhang + rearOverhang; }
    // Axle Z positions in vehicle-local coordinates (front +Z).
    float frontAxleZ() const { return length() * 0.5f - frontOverhang; }
    float rearAxleZ() const { return -length() * 0.5f + rearOverhang; }

    static bool validate(const VehicleParametricRecipe& recipe,
                         std::string* error = nullptr);
    static bool readJson(const geojson::Value& node,
                         VehicleParametricRecipe& out,
                         std::string* error = nullptr);
    void writeJson(JsonWriter& writer) const;
    // Writes/updates `configuration.parametric` and synchronizes
    // `configuration.dimensions` (used by compatibility rules and view presets).
    void writeToConfiguration(geojson::Value& configuration) const;
    // Reads configuration.parametric, or derives a recipe from the existing
    // configuration.dimensions for legacy documents.
    static bool fromConfiguration(const geojson::Value& configuration,
                                  VehicleParametricRecipe& out,
                                  std::string* error = nullptr);

    static void parameterSpecs(); // documentation anchor (see spec markdown)
};

// Sets/replaces a numeric member of a JSON object (helper shared with the
// controller/UI and tests). Returns false if the object is invalid or value
// is non-finite.
bool vehicleJsonSetNumber(geojson::Value& object, const std::string& key,
                          double value);
bool vehicleJsonSetString(geojson::Value& object, const std::string& key,
                          const std::string& value);
