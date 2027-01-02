#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

class JsonWriter;

// Serializable reference to the persistent lunar body owned by the engine /
// Animation Lab runtime. It stores only stable physical/terrain identity
// parameters and the starting geodetic coordinate; the camera trajectory lives
// in AnimationSequence::planetaryTrajectory. Generated octree nodes, chunk
// payloads, SDF corner arrays and GPU buffers are never serialized into
// .vkanim documents.
class LunarBodyReference {
public:
    bool enabled = false;
    std::string persistentBodyId = "moon";
    PlanetaryBodyId body = PlanetaryBodyId::Moon;
    double radiusMeters = kMoonPhysicalRadiusMeters;
    std::uint64_t terrainSeed = 1;
    int largeCraterCount = 6;
    int mediumCraterCount = 24;
    int smallCraterCount = 72;
    float baseReliefScale = 1.0f;
    float roughReliefScale = 1.0f;
    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 4096.0f;
    float maximumCellSizeMeters = 32.0f;
    PlanetaryGeodeticCoordinate startCoordinate{
        0.0, 0.0, 0.0, kMoonPhysicalRadiusMeters};

    bool isValid(std::string* error = nullptr) const;
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, LunarBodyReference& out,
                         std::string* error = nullptr);
};
