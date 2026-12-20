#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationAssetManifest.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Describes how to construct the initial scene. It must never contain
// serialized octree nodes/topology, generated SDF arrays, GPU buffers or
// cached geometry.
class AnimationSceneRecipe {
public:
    std::string sceneType = "empty";
    std::string sceneName = "Scene";
    float worldSize = 128.0f;
    float chunkSize = 32.0f;
    uint64_t seed = 0;

    // Structured recipe extension blocks (objects; empty = {}).
    geojson::Value sceneConfiguration;
    geojson::Value terrainConfiguration;
    geojson::Value initialEnvironment;
    geojson::Value proceduralSeeds;
    geojson::Value materials;
    geojson::Value dependencyVersions;

    // Dynamic layer declarations and object/vegetation declarations. Objects
    // and vegetation are also accepted in sceneConfiguration; these arrays are
    // the canonical top-level declarations in v2 documents.
    std::vector<geojson::Value> dynamicLayers;
    std::vector<geojson::Value> objects;

    // Asset manifest and engine capability contract.
    AnimationAssetManifest assets;
    std::vector<std::string> requiredFeatures;

    AnimationSceneRecipe();
    bool validate(std::string* error = nullptr) const;
    bool containsForbiddenState(std::string* foundKey = nullptr) const;
    uint64_t contentHash() const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationSceneRecipe& out,
                         std::string* error = nullptr);
};
