#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/trees/BotanicalFeature.hpp"
#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/RootNode.hpp"
#include "src/world/trees/TreeCavity.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/world/trees/TreeNode.hpp"
#include "src/world/trees/document/FoliageDocument.hpp"

namespace tree {
class TreeHandler;
}

// Versioned `.vktree` authored tree document (format "vulkan-tree", v3; v1/v2
// documents load transparently with neutral defaults and an empty semantic
// material binding). A tree asset stores its typed growth/botanical parameters
// (foliage externalised to a referenced `.vkfoliage`, semantic six-slot
// `parameters.materials` inline in v3), the authored skeleton/root/feature/
// cavity snapshot exported from the Tree Lab (so scenes load it without
// re-simulating space colonization or botanical passes), optional rendered
// `.vkmodel` reference and impostor metadata.
class TreeDocument {
public:
    static constexpr int kFormatVersion = 3;
    static constexpr const char* kFormatIdentifier = "vulkan-tree";
    static constexpr const char* kExtension = ".vktree";

    std::string name = "Untitled Tree";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;

    std::string treeType;
    std::string layerName;
    std::string family = "cork-oak";
    float worldHeight = 10.0f;
    int trunkMaterial = 30;
    std::vector<int> placementMaterials;
    uint32_t impostorSeed = 0;
    float impostorHandoffDistance = 120.0f;
    glm::vec3 impostorFallbackTint{0.32f, 0.42f, 0.22f};

    // Referenced `.vkfoliage` document (resolved by loadFromFile) and its
    // authored relative path.
    std::string foliagePath;
    FoliageDocument foliage;
    bool hasFoliage = false;

    // Optional relative/asset path to the generated `.vkmodel`.
    std::string modelPath;

    tree::TreeParameters parameters;
    std::vector<tree::TreeNode> nodes;
    std::vector<tree::FoliageCluster> clusters;
    std::vector<tree::RootNode> roots;
    std::vector<tree::BotanicalFeature> features;
    std::vector<tree::TreeCavity> cavities;
    std::vector<tree::TreeSegment> detailSegments;

    std::string sourcePath;

    // Runtime provenance captured by loadFromFile for cache freshness checks.
    // These fields are not serialized and do not affect document identity or
    // validation; they identify the resolved `.vkfoliage` dependency and the
    // metadata observed at load time.
    std::string resolvedFoliagePath;
    std::uint64_t resolvedFoliageSize = 0;
    std::int64_t resolvedFoliageWriteTimeTicks = 0;
    bool hasResolvedFoliageMetadata = false;

    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    // Builds a TreeHandler directly from the authored skeleton (no generator).
    tree::TreeHandler buildHandler() const;
    void applyToHandler(tree::TreeHandler& handler) const;

    // Generates the procedural-model description (branch capsules, leaf
    // cluster blobs, comments, procedural materials and impostor solids).
    ModelDocument toModel() const;

    // Captures a TreeHandler's generated skeleton for authoring/export.
    static TreeDocument fromHandler(const tree::TreeHandler& handler,
                                    const std::string& treeType,
                                    const std::string& layerName,
                                    const std::string& family,
                                    float worldHeight, int trunkMaterial,
                                    const std::vector<int>& placementMaterials,
                                    const std::string& foliagePath);
};
