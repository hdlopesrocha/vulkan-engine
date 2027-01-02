#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/planetary/CelestialBodyState.hpp"
#include "src/core/planetary/PlanetaryBodyId.hpp"
#include "src/core/planetary/PlanetaryGeodeticCoordinate.hpp"

class JsonWriter;

// Serializable reference to the persistent Earth body owned by the engine /
// Animation Lab runtime. It stores only stable physical/terrain identity,
// orientation and rotation state, destination geodetic coordinate and terrain
// refinement requirements; the camera approach trajectory lives in
// AnimationSequence::planetaryTrajectory. Generated octree nodes, chunk
// payloads, SDF corner arrays, global map textures and GPU buffers are never
// serialized into .vkanim documents.
class EarthBodyReference {
public:
    bool enabled = false;
    std::string persistentBodyId = "earth";
    PlanetaryBodyId body = PlanetaryBodyId::Earth;
    double radiusMeters = kEarthPhysicalRadiusMeters;
    std::uint64_t terrainSeed = 1;

    float continentReliefScale = 1.0f;
    float mountainReliefScale = 1.0f;
    float detailReliefScale = 1.0f;
    float oceanDepthScale = 1.0f;

    float globalCellSizeMeters = 131072.0f;
    float regionalCellSizeMeters = 32768.0f;
    float localCellSizeMeters = 2048.0f;
    float maximumCellSizeMeters = 32.0f;
    float regionalRegionRadiusMeters = 131072.0f;
    float localRegionRadiusMeters = 16384.0f;
    float maximumRegionRadiusMeters = 1024.0f;
    bool requireCameraVicinityRefinement = true;

    // Planet-fixed base orientation mapping body-fixed axes to astronomical
    // axes, plus deterministic rotation state about the body-fixed +Y spin
    // axis: R(t) = baseOrientation * R_y(angle + rate * t).
    glm::dquat baseOrientation{1.0, 0.0, 0.0, 0.0};
    double rotationAngleRad = 0.0;
    double rotationRateRadPerSec = 7.2921159e-5;

    PlanetaryGeodeticCoordinate destinationCoordinate{
        38.7, -9.1, 0.0, kEarthPhysicalRadiusMeters};
    PlanetaryGeodeticCoordinate startCoordinate{
        0.0, 0.0, 0.0, kEarthPhysicalRadiusMeters};

    // Optional deterministic Earth atmosphere/cloud parameters (serialized
    // only when non-default; generated cloud volumes/caches are never stored).
    float atmosphereDensity = 1.0f;
    float atmosphereVisibilityKm = -1.0f; // < 0 automatic from AtmosphereSettings
    float cloudCoverageScale = 1.0f;
    float cloudAltitudeOffsetMeters = 0.0f;
    float cloudDensityScale = 1.0f;
    float weatherState = -1.0f; // < 0 automatic; 0..7 EarthWeatherState coordinate

    bool hasAtmosphereOverrides() const;

    bool isValid(std::string* error = nullptr) const;
    glm::dquat orientationAtTime(double seconds) const;
    CelestialBodyState bodyStateAtTime(const glm::dvec3& centreAstronomical,
                                       double seconds) const;
    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, EarthBodyReference& out,
                         std::string* error = nullptr);
};
