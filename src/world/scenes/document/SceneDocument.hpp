#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationAssetManifest.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/scenes/document/SceneDocumentCamera.hpp"
#include "src/world/scenes/document/SceneDocumentLayer.hpp"
#include "src/world/scenes/document/SceneDocumentLight.hpp"
#include "src/world/weather/document/WeatherProfileReference.hpp"
#include "src/world/weather/document/WeatherSimulationConfig.hpp"

class JsonWriter;

// Serializable `.vkscene` scene document (version 1). It is the scene
// counterpart of the `.vkanim` project: a deterministic, validated recipe for
// constructing a scene (scene type/generator, world bounds, configuration,
// dynamic layers, objects, presentation, camera, lights, environment, asset
// manifest and required features). It never stores octree nodes, topology,
// generated SDF arrays, GPU buffers or cached geometry.
class SceneDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-scene";
    static constexpr const char* kCompatibilityFormatIdentifier =
        "vulkan-engine-scene";

    // Document metadata.
    std::string name = "Untitled Scene";
    std::string description;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    int formatVersion = kFormatVersion;

    // Scene recipe (mirrors AnimationSceneRecipe for `.vkanim` interop).
    std::string sceneType = "empty";
    std::string sceneName = "Scene";
    float worldSize = 128.0f;
    float chunkSize = 32.0f;
    uint64_t seed = 0;

    geojson::Value sceneConfiguration;
    geojson::Value terrainConfiguration;
    geojson::Value initialEnvironment;
    geojson::Value proceduralSeeds;
    geojson::Value materials;
    geojson::Value dependencyVersions;
    // Typed external weather/climate reference and scene-level simulation
    // clock (defaults: Mediterranean profile, 24 real minutes per simulated day).
    WeatherProfileReference weatherProfile;
    WeatherSimulationConfig weatherSimulation;
    std::vector<geojson::Value> objects;
    std::vector<SceneDocumentLayer> dynamicLayers;

    // Presentation and registry metadata.
    std::string displayName = "Scene";
    std::string category = "Scenes";
    bool testShapePicker = false;
    bool musicReactive = false;
    bool editable = true;
    bool globalForest = true;
    bool sceneForest = false;

    // Initial look.
    SceneDocumentCamera camera;
    std::vector<SceneDocumentLight> lights;

    // Asset/capability contract.
    AnimationAssetManifest assets;
    std::vector<std::string> requiredFeatures;

    // Unknown top-level fields preserved on round-trip.
    geojson::Value extraFields;

    SceneDocument();

    // Typed accessors for builder configuration in sceneConfiguration.
    const geojson::Value* configMember(const char* key) const;
    bool configNumber(const char* key, double& out) const;
    float configFloat(const char* key, float fallback) const;
    int configInt(const char* key, int fallback) const;
    bool configBool(const char* key, bool fallback) const;
    std::string configString(const char* key, const std::string& fallback) const;
    const geojson::Value* configObject(const char* key) const;

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    bool validateAssetAvailability(const std::string& assetBaseDirectory,
                                   std::string* error = nullptr,
                                   std::vector<std::string>* warnings = nullptr) const;
    bool validateWeatherProfileAvailability(const std::string& sceneDirectory,
                                            std::string* error = nullptr,
                                            std::vector<std::string>* warnings = nullptr) const;
    bool containsForbiddenState(std::string* foundKey = nullptr) const;

    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    bool exportReferenced(const std::string& path,
                          const std::string& assetBaseDirectory,
                          std::string* error = nullptr) const;
    bool exportPortable(const std::string& directory,
                        const std::string& assetBaseDirectory,
                        std::string* documentFilePathOut = nullptr,
                        std::string* error = nullptr) const;

    uint64_t contentHash() const;

private:
    void normalize();
};
