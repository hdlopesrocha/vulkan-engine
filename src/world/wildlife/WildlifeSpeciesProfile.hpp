#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/wildlife/WildlifeActivityPattern.hpp"
#include "src/world/wildlife/WildlifeDietClass.hpp"
#include "src/world/wildlife/WildlifeSocialStructure.hpp"
#include "src/world/wildlife/WildlifeSpeciesCategory.hpp"

// Data-driven, immutable species definition for the Phase 15 wildlife
// simulation. Profiles are supplied as a catalogue and sanitized once; the
// simulation core never hard-codes a particular species.
struct WildlifeSpeciesProfile {
    std::string id;
    std::string commonName;
    std::string scientificName;
    WildlifeSpeciesCategory category = WildlifeSpeciesCategory::Herbivore;
    WildlifeDietClass dietClass = WildlifeDietClass::Herbivore;
    WildlifeActivityPattern activityPattern = WildlifeActivityPattern::Diurnal;
    WildlifeSocialStructure socialStructure = WildlifeSocialStructure::Solitary;

    // Body, growth and life history.
    float bodyLengthMeters = 1.0f;
    float bodyHeightMeters = 0.8f;
    float bodyMassKg = 20.0f;
    float maxLifespanYears = 12.0f;
    float growthRate = 0.35f;
    float maturityAgeYears = 2.0f;
    float gestationYears = 0.5f;
    float offspringPerBirth = 1.0f;
    float reproductionCooldownYears = 0.8f;
    float reproductionEnergyThreshold = 0.55f;
    float juvenileMortalityRate = 0.10f;

    // Diet fractions (normalized on sanitize).
    float plantDiet = 1.0f;
    float meatDiet = 0.0f;
    float insectDiet = 0.0f;
    float fruitDiet = 0.0f;
    float scavengeDiet = 0.0f;
    float foodRequirementKgPerKgDay = 0.06f;
    float waterRequirementLitersPerKgDay = 0.08f;
    float energyPerKgFood = 3.2f;
    float maxEnergy = 1.0f;
    float maxHydration = 1.0f;

    // Climate and habitat tolerances.
    float minTemperatureC = -15.0f;
    float preferredMinTemperatureC = 2.0f;
    float preferredMaxTemperatureC = 26.0f;
    float maxTemperatureC = 38.0f;
    float minPrecipitationMm = 80.0f;
    float preferredMinPrecipitationMm = 250.0f;
    float preferredMaxPrecipitationMm = 1800.0f;
    float maxPrecipitationMm = 3200.0f;
    float preferredMoistureMin = 0.15f;
    float preferredMoistureMax = 0.85f;
    float preferredElevationMinMeters = 0.0f;
    float preferredElevationMaxMeters = 1800.0f;
    float maxSlope = 0.65f;
    float minGrassCover = 0.0f;
    float minShrubCover = 0.0f;
    float minCanopyCover = 0.0f;
    float shelterCoverPreference = 0.5f;
    float waterProximityPreference = 0.5f;
    float wetlandAffinity = 0.0f;
    float maxWaterDepthMeters = 0.2f;
    bool canSwim = false;
    bool canClimb = false;
    bool canFly = false;
    float flightAltitudeMeters = 12.0f;

    // Locomotion.
    float walkSpeedMps = 0.8f;
    float runSpeedMps = 2.4f;
    float maxSpeedMps = 2.4f;
    float accelerationMps2 = 2.0f;
    float turnRateRadPerSec = 2.5f;
    float swimSpeedMps = 0.6f;
    float climbSpeedMps = 0.4f;
    float flightSpeedMps = 6.0f;

    // Perception (species-specific ranges and update interval).
    float visionRangeMeters = 90.0f;
    float hearingRangeMeters = 70.0f;
    float smellRangeMeters = 55.0f;
    float threatDetectionRangeMeters = 80.0f;
    float foodDetectionRangeMeters = 70.0f;
    float groupAwarenessRangeMeters = 90.0f;
    float perceptionIntervalYears = 0.015f;

    // Social behavior and grouping.
    float fleeDistanceMeters = 18.0f;
    float alarmCallRangeMeters = 120.0f;
    int groupMinSize = 1;
    int groupMaxSize = 1;
    float groupCohesion = 0.5f;
    float groupSeparationMeters = 2.5f;
    float groupAlignment = 0.5f;
    float groupAlarmResponse = 0.7f;
    float defenseCapability = 0.0f;

    // Predator/prey relationships (resolved by species id at world init).
    std::vector<std::string> preySpeciesIds;
    std::vector<std::string> predatorSpeciesIds;
    float baseHuntSuccess = 0.0f;
    float huntingEnergyThreshold = 0.35f;
    float huntingTimeoutYears = 0.03f;
    float escapeSpeedBonus = 0.0f;
    float injuryRisk = 0.05f;

    // Space use, migration and ecosystem effects.
    float homeRangeRadiusMeters = 120.0f;
    float territoryRadiusMeters = 0.0f;
    float dispersalDistanceMeters = 180.0f;
    bool migratory = false;
    float migrationSeasonStart = 0.25f;
    float migrationSeasonEnd = 0.75f;
    float migrationDistanceMeters = 800.0f;
    float migrationStressThreshold = 0.55f;
    float seedDispersalAmount = 0.0f;
    std::string dispersedPlantSpeciesId = "temperate_broadleaf_oak";
    float pollinationFactor = 0.0f;
    float soilDisturbanceFactor = 0.0f;
    float nutrientDepositionFactor = 0.02f;
    float rootingFactor = 0.0f;
    float aquaticForageFactor = 0.0f;
    float baseDensityPerSquareKm = 4.0f;

    // Explicit anatomical presence flags (independent of simulation ability):
    // - hasWings: wing anatomy is generated (folded when not flying; may be
    //   true for a flightless species).
    // - hasTail: external tail anatomy is generated.
    // - hasEars: external ear pinnae are generated.
    // - hasAntlers / hasHorns: mutually exclusive cranial appendages; antlers
    //   take precedence if both are set on an unsanitized profile.
    // Simulation flight capability is the separate canFly flag: flight pose
    // and wing flap require both canFly and hasWings, while wing geometry is
    // controlled only by hasWings. sanitize() repairs canFly without hasWings
    // by enabling hasWings.
    bool hasWings = false;
    bool hasTail = true;
    bool hasEars = true;
    bool hasAntlers = false;
    bool hasHorns = false;
    // Legacy CharacterMaterialStyle ids kept for serialization/debug metadata.
    // Wildlife albedo is resolved from the RGB palette colours below into the
    // shared dynamic-SDF body record (the ids are not used as human style
    // lookups for wildlife shading).
    std::uint8_t bodyMaterialStyle = 0u;
    std::uint8_t secondaryMaterialStyle = 4u;
    std::uint8_t accentMaterialStyle = 6u;
    glm::vec3 bodyColor{0.46f, 0.36f, 0.24f};
    glm::vec3 secondaryColor{0.70f, 0.64f, 0.52f};
    glm::vec3 accentColor{0.18f, 0.15f, 0.12f};

    void sanitize();
};
