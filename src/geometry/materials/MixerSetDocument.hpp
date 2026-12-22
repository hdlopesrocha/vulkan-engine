#pragma once

#include <string>
#include <vector>

#include "src/geometry/materials/SceneMixerDesc.hpp"

// Versioned `.vkmixers` terrain-mixer document (format "vulkan-mixers", v1).
// One document lists the ordered legacy/export mixer descriptors that occupy
// the terrain-mix brush slots after the source texture groups.
class MixerSetDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-mixers";
    static constexpr const char* kExtension = ".vkmixers";

    std::string name = "Scene Mixers";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;
    std::vector<SceneMixerDesc> mixers;
    std::string sourcePath;

    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    static std::string resolvePath(const std::string& configured);
};
