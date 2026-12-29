#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/botanical/BotanicalLeafMargin.hpp"
#include "src/world/botanical/BotanicalLeafShape.hpp"
#include "src/world/botanical/BotanicalPhyllotaxis.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"

// Species-specific procedural leaf construction profile. All species share one
// analytic outline/margin/vein model parameterized by this compact profile.
// Lengths use the normalized procedural tree space unless suffixed Meters.
struct BotanicalLeafProfile {
    std::string id;            // stable botanical slug, e.g. "quercus-suber"
    std::string scientificName;
    std::string commonName;
    tree::TreeSpeciesId legacySpecies = tree::TreeSpeciesId::GenericBroadleaf;

    BotanicalLeafShape shape = BotanicalLeafShape::Elliptic;
    BotanicalLeafMargin margin = BotanicalLeafMargin::Entire;
    BotanicalPhyllotaxis phyllotaxis = BotanicalPhyllotaxis::Alternate;

    // Morphology (normalized tree space; lengths are leaf/blade lengths).
    float length = 0.060f;
    float width = 0.032f;
    float shapePower = 1.0f;
    float shapeVariation = 0.20f;
    float lobeCount = 0.0f;
    float lobeDepth = 0.0f;
    float marginDepth = 0.0f;
    float marginFrequency = 12.0f;
    float tipPointedness = 0.35f;
    float baseTaper = 0.0f;
    float petioleLength = 0.015f;
    float petioleAngleDeg = 38.0f;
    float curvature = 0.10f;
    float droop = 0.0f;
    float thickness = 0.25f;
    float leafAngleDeg = 35.0f;
    float phyllotaxisAngleDeg = 137.5f;
    int leavesPerCluster = 12;
    int needleBundleCount = 1;
    float clusterRadius = 0.05f;
    float clusterDensity = 0.72f;
    float surfaceRoughness = 0.45f;
    float waxiness = 0.2f;
    float hairiness = 0.0f;
    float translucency = 0.25f;
    bool evergreen = true;

    // Venation.
    int secondaryVeinCount = 5;
    float veinAngleDeg = 50.0f;
    float veinVisibility = 0.35f;
    float midribWidth = 0.12f;
    float midribDepth = 0.15f;

    // Palette (linear RGB).
    glm::vec3 upperColor{0.16f, 0.36f, 0.08f};
    glm::vec3 lowerColor{0.30f, 0.46f, 0.18f};
    glm::vec3 youngColor{0.28f, 0.52f, 0.14f};
    glm::vec3 autumnColor{0.58f, 0.36f, 0.08f};
    glm::vec3 senescenceColor{0.42f, 0.31f, 0.14f};
    glm::vec3 dryColor{0.36f, 0.25f, 0.12f};
    glm::vec3 veinColor{0.36f, 0.45f, 0.20f};

    // Seasonal windows in normalized year [0,1); start==end means inactive.
    float budStart = 0.10f;
    float emergenceStart = 0.16f;
    float fullStart = 0.26f;
    float senescenceStart = 0.72f;
    float dropStart = 0.84f;
    float dropEnd = 0.96f;
    float winterRetention = 0.72f;

    // Analytic construction queries.
    float halfWidthAt(float t) const;
    float marginOffsetAt(float t) const;
    glm::vec3 colorAt(float seasonProgress, tree::TreeSeason season,
                      float drying = 0.0f) const;

    bool validate(std::string* error = nullptr) const;
    void applyToFoliage(tree::FoliageParameters& foliage) const;
    void applyToTreeParameters(tree::TreeParameters& parameters) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
};
