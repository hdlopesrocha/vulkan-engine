#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/BodyTypePreset.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FacialParameters.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/FootParameters.hpp"
#include "src/core/character/HandParameters.hpp"
#include "src/core/character/PostureParameters.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Persistent aggregate of all anatomical parameters. Deterministic JSON codec
// defaults missing fields for backwards compatibility with earlier character
// definitions and hashes into CharacterDefinition::contentHash().
class CharacterAnatomyProfile {
public:
    uint32_t schemaVersion = 1;
    BodyTypePreset bodyType = BodyTypePreset::Average;
    BodyProportions proportions;
    FatDistribution fat;
    SkinParameters skin;
    FacialParameters face;
    HandParameters leftHand;
    HandParameters rightHand;
    FootParameters leftFoot;
    FootParameters rightFoot;
    PostureParameters posture;

    std::map<std::string, float> muscleVolumeOverrides;
    std::map<std::string, float> muscleRadiusOverrides;
    std::map<std::string, float> muscleContractionOverrides;
    float muscleTone = 0.50f;
    float restingMuscleActivation = 0.06f;
    float breathingRateHz = 0.25f;
    float breathingAmplitude = 0.60f;
    float heartbeatRateHz = 1.20f;
    float heartbeatAmplitude = 0.15f;
    float posturalSwayAmplitude = 0.25f;
    bool microMotionEnabled = true;

    CharacterVisualizationMode visualizationMode =
        CharacterVisualizationMode::Complete;
    uint32_t visibleLayerMask = kAllAnatomicalLayersMask;

    CharacterAnatomyProfile();

    static CharacterAnatomyProfile defaultHuman();
    void applyBodyType(BodyTypePreset preset);
    void sanitize();
    bool validate(std::string* error = nullptr) const;

    float muscleVolumeScaleFor(const std::string& id, float fallback) const;
    float muscleRadiusScaleFor(const std::string& id) const;
    float muscleContractionRangeFor(const std::string& id,
                                    float fallback) const;
    bool layerVisible(AnatomicalLayer layer) const;
    void setLayerVisible(AnatomicalLayer layer, bool visible);
    uint32_t effectiveLayerMask() const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
};
