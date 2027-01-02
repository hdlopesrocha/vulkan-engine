#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/vehicles/AutomotiveBodyCategory.hpp"

class JsonWriter;

// Design parameters of one continuous automotive body. The dimensions are the
// same mechanical envelope as VehicleParametricRecipe; the design fields drive
// the longitudinal/vertical design profiles, cabin placement, roof crown,
// glass rakes, fender sculpting and category-specific rear architecture.
struct AutomotiveBodyDesign {
    AutomotiveBodyCategory category = AutomotiveBodyCategory::Sedan;

    // Mechanical envelope (metres, vehicle-local: +Z front, +Y up, X lateral).
    float length = 4.62f;
    float width = 1.82f;
    float height = 1.46f;
    float wheelbase = 2.75f;
    float frontOverhang = 0.935f;
    float rearOverhang = 0.935f;
    float frontTrack = 1.56f;
    float rearTrack = 1.56f;
    float wheelRadius = 0.34f;
    float tireWidth = 0.235f;
    float groundClearance = 0.18f;

    // Design controls exposed by the Vehicle Creator.
    float hoodLength = 1.30f;             // nose to windshield base along Z
    float cabinPosition = 0.0f;           // cabin Z shift in metres
    float roofCurvature = 0.04f;          // transverse/diagonal crown (m)
    float frontSlope = 34.0f;             // windshield rake from horizontal (deg)
    float rearSlope = 29.0f;              // rear glass/tailgate rake (deg)
    float fenderShape = 0.55f;            // 0..1 fender/haunch sculpting
    float rearBodyArchitecture = 0.55f;   // 0..1 category rear architecture mix

    float lengthFromParts() const {
        return wheelbase + frontOverhang + rearOverhang;
    }
    float frontAxleZ() const { return length * 0.5f - frontOverhang; }
    float rearAxleZ() const { return -length * 0.5f + rearOverhang; }

    static AutomotiveBodyDesign categoryDefaults(AutomotiveBodyCategory category);
    static bool validate(const AutomotiveBodyDesign& design,
                         std::string* error = nullptr);
    static bool readJson(const geojson::Value& node, AutomotiveBodyDesign& out,
                         std::string* error = nullptr);
    void writeJson(JsonWriter& writer) const;
    geojson::Value toJson() const;
    uint64_t contentHash() const;
};

bool automotiveDesignReadVec3(const geojson::Value& object, const char* key,
                              float* out, int count);
