#pragma once

#include <cstdint>
#include <map>
#include <string>

#include "src/core/character/BodyProportions.hpp"
#include "src/core/character/BodyTypePreset.hpp"
#include "src/core/character/CardiopulmonaryProfile.hpp"
#include "src/core/character/CharacterAnatomySchema.hpp"
#include "src/core/character/CharacterBiomechanicsProfile.hpp"
#include "src/core/character/CharacterVariationMetadata.hpp"
#include "src/core/character/CharacterDentalProfile.hpp"
#include "src/core/character/CharacterInteractionProfile.hpp"
#include "src/core/character/CharacterMorphologyProfile.hpp"
#include "src/core/character/SkeletalMorphology.hpp"
#include "src/core/character/CharacterMovementProfile.hpp"
#include "src/core/character/CharacterSocialProfile.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/DigestiveProfile.hpp"
#include "src/core/character/FacialParameters.hpp"
#include "src/core/character/FatDistribution.hpp"
#include "src/core/character/HairBiologyProfile.hpp"
#include "src/core/character/FootParameters.hpp"
#include "src/core/character/HandParameters.hpp"
#include "src/core/character/PostureParameters.hpp"
#include "src/core/character/SkinParameters.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Persistent aggregate of all anatomical parameters. The current schema is
// version 5 (schema 4 dermatological pigmentation plus the dedicated hair
// biology profile); fromJson() migrates supported historical schemas
// (missing/1 -> 2 -> 3 -> 4 -> 5 chains) before parsing, defaults missing
// fields and validates the current schema. Deterministic canonical serialization hashes
// into CharacterAnatomyProfile::contentHash() and
// CharacterDefinition::contentHash().
class CharacterAnatomyProfile {
public:
    uint32_t schemaVersion = CharacterAnatomySchema::kCurrentVersion;
    CharacterVariationMetadata variation;
    BodyTypePreset bodyType = BodyTypePreset::Average;
    BodyProportions proportions;
    FatDistribution fat;
    SkinParameters skin;
    HairBiologyProfile hair;
    FacialParameters face;
    HandParameters leftHand;
    HandParameters rightHand;
    FootParameters leftFoot;
    FootParameters rightFoot;
    PostureParameters posture;
    CharacterMorphologyProfile morphology;
    SkeletalMorphology skeletal;
    CharacterDentalProfile dental;
    CharacterBiomechanicsProfile biomechanics;
    CardiopulmonaryProfile cardiopulmonary;
    DigestiveProfile digestive;
    CharacterMovementProfile movement;

    std::map<std::string, float> muscleVolumeOverrides;
    std::map<std::string, float> muscleRadiusOverrides;
    std::map<std::string, float> muscleContractionOverrides;
    float muscleTone = 0.50f;
    float restingMuscleActivation = 0.06f;
    // Global musculature architecture controls (all drive generated geometry
    // or skin deformation directly).
    float muscleBellyLengthScale = 1.00f;  // 0.75..1.30 profile belly length
    float musclePennationScale = 1.00f;    // 0.50..1.50 pennation geometry
    float muscleSkinInfluence = 1.00f;     // 0.00..1.50 skin contour response
    float breathingRateHz = 0.25f;
    float breathingAmplitude = 0.60f;
    float heartbeatRateHz = 1.20f;
    float heartbeatAmplitude = 0.15f;
    float posturalSwayAmplitude = 0.25f;
    float anatomyDetail = 1.0f;  // 0.25 coarse .. 1.0 full detail
    bool microMotionEnabled = true;

    CharacterVisualizationMode visualizationMode =
        CharacterVisualizationMode::Complete;
    uint64_t visibleLayerMask = kAllAnatomicalLayersMask;
    // Task 12: tendon/fascia/ligament id isolated by ConnectiveIsolation mode.
    std::string isolatedConnectiveStructure;
    // Task 14: optional cardiopulmonary structure id for isolated inspection.
    std::string isolatedCardiopulmonaryStructure;
    // Task 15: optional digestive structure id for isolated inspection.
    std::string isolatedDigestiveStructure;

    CharacterInteractionProfile interaction;
    CharacterSocialProfile social;

    CharacterAnatomyProfile();

    static CharacterAnatomyProfile defaultHuman();
    void applyBodyType(BodyTypePreset preset);
    void applySkeletalPreset(SkeletalProfilePreset preset);
    void sanitize();
    bool validate(std::string* error = nullptr) const;

    float muscleVolumeScaleFor(const std::string& id, float fallback) const;
    float muscleRadiusScaleFor(const std::string& id) const;
    float muscleContractionRangeFor(const std::string& id,
                                    float fallback) const;
    bool layerVisible(AnatomicalLayer layer) const;
    void setLayerVisible(AnatomicalLayer layer, bool visible);
    uint64_t effectiveLayerMask() const;

    geojson::Value toJson() const;
    std::string canonicalJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
};
