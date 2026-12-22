#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"
#include "src/geometry/octree/Octree.hpp"

// Versioned `.vkmodel` landmark model document (format "vulkan-model", v1).
// A model is a deterministic, Vulkan-free recipe for stamping procedural SDF
// primitives into a scene landmark layer plus canonical impostor solids for
// far-distance baking. The execution geometry is authored entirely in the
// document (operations + materials); C++ only provides the generic interpreter.
class ModelDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-model";
    static constexpr const char* kExtension = ".vkmodel";

    std::string name = "Untitled Model";
    std::string description;
    std::string engineVersion = "0.1.0";
    std::string createdUtc;
    int formatVersion = kFormatVersion;
    std::string modelType;

    std::map<std::string, double> dimensions;
    glm::vec3 rootOffset{-128.0f, -128.0f, -128.0f};
    float rootLength = 256.0f;
    float simplifier = 0.05f;
    float defaultPainterScale = 0.25f;
    float defaultTile = 1.0f;

    // Raw validated schema blocks. `materials` maps name -> {base, hsv,
    // procedural?}; `operations` is the ordered add/cut list; `impostor`
    // carries seed/height/tint/handoffDistance/solids.
    geojson::Value materials;
    std::vector<geojson::Value> operations;
    geojson::Value impostor;
    geojson::Value extraFields;
    std::string sourcePath;

    ModelDocument();

    double dimension(const char* key, double fallback = 0.0) const;
    uint32_t impostorSeed() const;
    float impostorHeight() const;
    glm::vec3 impostorFallbackTint() const;
    float impostorHandoffDistance() const;

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    uint64_t contentHash() const;

    // Rebases `octree` to the document root (translated to `base`), resets it
    // and applies all SDF operations in document order in the model's local
    // frame (base translation + yawRadians about Y).
    bool stamp(Octree& octree,
               Octree::OctreeNodeDataHandler& updateHandler,
               Octree::OctreeNodeDataHandler& deleteHandler,
               const glm::vec3& base, float yawRadians = 0.0f,
               std::string* error = nullptr) const;

    // Canonical far-impostor solids in the model's local frame.
    std::vector<treeimpostor::Solid> impostorSolids(
        std::string* error = nullptr) const;

    static std::string formatExtension() { return kExtension; }
};
