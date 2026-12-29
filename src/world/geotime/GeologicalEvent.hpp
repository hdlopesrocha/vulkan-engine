#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/geotime/GeologicalDepositType.hpp"
#include "src/world/geotime/GeologicalEventType.hpp"
#include "src/world/geotime/GeologicalFaultType.hpp"
#include "src/world/geotime/GeologicalFoldStyle.hpp"
#include "src/world/geotime/GeologicalSpatialInfluence.hpp"

// Data-driven geological event. Times are elapsed years from timeline start
// (canonical double precision years; UI/report convert to Ma via the parent
// timeline). All parameters are deterministic, bounded approximations; only
// the fields relevant to `type` are interpreted by the simulator.
struct GeologicalEvent {
    std::string id;
    std::string label;
    GeologicalEventType type = GeologicalEventType::TectonicUplift;
    double startTimeYears = 0.0;
    double durationYears = 1.0e6;
    bool enabled = true;
    float intensity = 1.0f;
    std::uint32_t seed = 0u;
    std::vector<std::string> dependencies;
    GeologicalSpatialInfluence influence;

    // Tectonic / deformation / fold / fault parameters.
    float verticalDisplacementMeters = 250.0f;
    float deformationWavelengthMeters = 4096.0f;
    float foldAmplitudeMeters = 120.0f;
    float foldWavelengthMeters = 2048.0f;
    float orientationDegrees = 0.0f;
    float foldPhaseRadians = 0.0f;
    float foldSharpness = 0.5f;
    GeologicalFoldStyle foldStyle = GeologicalFoldStyle::Anticline;
    GeologicalFaultType faultType = GeologicalFaultType::Normal;
    float faultThrowMeters = 90.0f;
    float faultZoneWidthMeters = 96.0f;
    float faultLengthMeters = 4096.0f;
    float faultStrikeDegrees = 0.0f;
    float strikeSlipMeters = 40.0f;
    float faultDipDegrees = 60.0f;

    // Sedimentation / strata / compaction.
    GeologicalDepositType depositType = GeologicalDepositType::Sedimentary;
    float depositThicknessMeters = 45.0f;
    float compactionFraction = 0.18f;
    float layerDipDegrees = 0.0f;
    float layerStrikeDegrees = 0.0f;
    bool unconformity = false;

    // Volcanic landforms (cone/crater/caldera/lava flow/plateau).
    float volcanicConeHeightMeters = 280.0f;
    float volcanicConeRadiusMeters = 1100.0f;
    float volcanicCraterRadiusMeters = 170.0f;
    float volcanicCraterDepthMeters = 55.0f;
    float volcanicCalderaRadiusMeters = 480.0f;
    float volcanicCalderaCollapseMeters = 90.0f;
    float lavaFlowLengthMeters = 2200.0f;
    float lavaFlowWidthMeters = 320.0f;
    float lavaFlowThicknessMeters = 24.0f;
    float lavaFlowDirectionDegrees = 0.0f;

    // Glacial approximation.
    float glacierTemperatureThresholdC = 0.0f;
    float snowAccumulationScale = 1.0f;
    float glacierFlowDirectionDegrees = 0.0f;
    float glacierErosionIntensity = 1.0f;
    float glacierFlowIterations = 3.0f;
    float glacierMoraineFraction = 0.35f;
    float glacierTillThicknessMeters = 18.0f;
    float glacierLakeBasinDepthMeters = 24.0f;
    float glacierTemperatureLapseCPerKm = 6.5f;

    // Sea-level / coastal response.
    float targetSeaLevelMeters = 0.0f;
    float coastalErosionStrength = 0.6f;
    float coastalDepositionStrength = 0.6f;
    float shorelineBandMeters = 350.0f;
    float coastalDepositThicknessMeters = 6.0f;

    // Existing ErosionField solver controls for erosion/weathering events.
    int erosionIterations = 3;
    float erosionIntensity = 1.0f;
    float hydraulicStrength = 1.0f;
    float thermalStrength = 0.6f;
    float weatheringStrength = 0.5f;
    float sedimentTransportCapacity = 1.0f;
    float depositionStrength = 0.8f;
    float maxErosionDepthMeters = 18.0f;
    float maxDepositionHeightMeters = 10.0f;
    float slopeStabilityThreshold = 0.85f;
    float rockResistanceScale = 1.0f;
    float erosionRateScale = 1.0f;

    void sanitize();
    double endTimeYears() const;
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    void fromJson(const geojson::Value& node);
};
