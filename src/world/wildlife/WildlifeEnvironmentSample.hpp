#pragma once

#include <glm/glm.hpp>

// Cached/sampled environmental and resource context used by animal needs,
// movement, decision-making and diagnostics. Values derive from the existing
// EnvironmentalField/ClimateField/HydrologyField and optional EcologicalWorld.
struct WildlifeEnvironmentSample {
    bool valid = false;
    float elevationMeters = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float slope = 0.0f;
    float moisture = 0.5f;
    float temperatureC = 12.0f;
    float precipitationMmPerYear = 800.0f;
    float snowCoverage = 0.0f;
    float windExposure = 0.3f;
    float waterProximity = 0.0f;
    float wetland = 0.0f;
    float floodSusceptibility = 0.0f;
    bool waterBody = false;
    bool hydrologyAvailable = false;
    bool climateAvailable = false;
    bool ecologyAvailable = false;
    float grassCover = 0.0f;
    float shrubCover = 0.0f;
    float canopyCover = 0.0f;
    float groundCover = 0.0f;
    float seedBank = 0.0f;
    float soilFertility = 0.5f;
    float deadwoodKg = 0.0f;
    float forageGrassKg = 0.0f;
    float forageBrowseKg = 0.0f;
    float forageFruitKg = 0.0f;
    float forageSeedKg = 0.0f;
    float forageInsectKg = 0.0f;
    float forageAquaticKg = 0.0f;
    float waterAvailability = 0.0f;
    float shelterCover = 0.0f;
    float habitatSuitability = 0.0f;
};
