#pragma once

#include <string>
#include <vector>

#include "src/geometry/materials/SceneTextureTriple.hpp"

// Versioned `.vktextures` texture-group document (format "vulkan-textures",
// v1). One document lists the ordered source texture sets loaded into the
// scene texture arrays. Layer indices follow array order, so existing entries
// are never reordered; new packs append.
class TextureSetDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-textures";
    static constexpr const char* kExtension = ".vktextures";

    std::string name = "Scene Textures";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;
    std::vector<SceneTextureTriple> textures;
    std::string sourcePath;

    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    static std::string resolvePath(const std::string& configured);
};
