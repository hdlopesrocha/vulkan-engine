#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/expr/ExpressionLimits.hpp"
#include "src/core/expr/ExpressionValue.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/geometry/sdf/types/ContourRainbowConfig.hpp"

// Internal parsed representation of one sceneConfiguration.program object.
// Shared between SceneProgram (validation/accessors) and SceneProgramScene
// (execution); not part of the public API.
struct SceneProgramMaterialData {
    std::string name;
    int base = 0;
    bool procedural = true;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    bool hasImpostorTint = false;
    glm::vec3 impostorTint{1.0f};
    bool hasContourRainbow = false;
    ContourRainbowConfig contourRainbow;
};

struct SceneProgramBrushData {
    std::string name;
    BrushEntry entry;
};

struct SceneProgramFunctionData {
    std::string name;
    std::vector<std::string> params;
    bool expressionBody = false;
    std::string expression;
    geojson::Value steps; // Array value when expressionBody == false
};

struct SceneProgramImpostorData {
    std::string name;
    std::string layer;
    geojson::Value model;
    geojson::Value boundsMin;
    geojson::Value boundsMax;
    geojson::Value linearAlbedo;
    geojson::Value seed;
    geojson::Value maxSteps;
    geojson::Value surfaceEpsilon;
    geojson::Value tileResolution;
    geojson::Value handoffDistance;
};

struct SceneProgramDetailBucket {
    double maxRequested = 0.0;
    bool hasMax = false;
    double minSize = 0.0;
};

struct SceneProgramThicknessBucket {
    double minThickness = 0.0;
    double minSize = 0.0;
};

struct SceneProgramData {
    bool valid = false;
    std::string error;
    geojson::Value raw;

    glm::vec3 rootMin{-190.0f, -160.0f, -190.0f};
    float rootLength = 380.0f;

    std::string defaultLayer = "Opaque";
    double simplifier = 0.035;
    // Real-world default: uvScale 1.0 -> one triplanar texture cycle per
    // metre (OpenWorldTerrainConfig::kTextureUvScale).
    double painterScale = 1.0;
    double sdfBias = 0.25;
    double defaultTile = 1.0;
    bool hasDefaultMaterial = false;
    std::string defaultMaterial;

    std::vector<SceneProgramDetailBucket> detailBuckets;
    std::vector<SceneProgramThicknessBucket> thicknessBuckets;

    ExpressionLimits expressionLimits;
    std::size_t maxLoopIterations = 1000000;
    std::size_t maxStamps = 100000;
    std::size_t maxInstances = 2000000;

    ExpressionValue constants; // Record

    std::vector<SceneProgramMaterialData> materials;
    std::vector<SceneProgramBrushData> brushes;
    std::vector<SceneProgramFunctionData> functions;
    std::vector<SceneProgramImpostorData> impostors;
    geojson::Value steps; // Array
    bool stepsPresent = false;

    bool hasGraphicsPolicy = false;
    geojson::Value graphicsPolicy;
    std::vector<int> proceduralMaterialBases;
};
