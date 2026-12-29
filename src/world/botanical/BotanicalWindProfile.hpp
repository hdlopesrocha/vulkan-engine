#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species wind-response profile: structural stiffness at branch levels, mass/
// drag proxies, damping, effector flexibility, leaf/needle flutter and
// crown-level shelter/response. Not a single global movement multiplier.
struct BotanicalWindProfile {
    std::string speciesId;
    std::string scientificName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;

    float trunkStiffness = 0.78f;
    float primaryStiffness = 0.62f;
    float secondaryStiffness = 0.44f;
    float twigStiffness = 0.28f;
    float branchDamping = 0.42f;
    float branchFlexibility = 0.38f;
    float leafFlexibility = 0.55f;
    float needleStiffness = 0.0f;
    float flutterFrequency = 3.2f;
    float flutterAmplitude = 0.25f;
    float clusterFlexibility = 0.45f;
    float dragCoefficient = 0.45f;
    float crownShelter = 0.25f;
    float massProxy = 0.55f;
    float leafMass = 0.5f;

    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
