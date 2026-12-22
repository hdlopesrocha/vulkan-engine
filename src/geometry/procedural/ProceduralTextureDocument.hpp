#pragma once

#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralTextureEntry.hpp"

// Versioned `.vkprocedural` procedural-material document (format
// "vulkan-procedural", v1). Holds the full procedural texture catalogue and
// every ProceduralTextureSettings variable (palette, pattern, micro-detail,
// shading response, SDF composition, technique and switch) for each base.
class ProceduralTextureDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-procedural";
    static constexpr const char* kExtension = ".vkprocedural";

    std::string name = "Procedural Materials";
    std::string description;
    std::string engineVersion = "0.1.0";
    int formatVersion = kFormatVersion;
    std::vector<ProceduralTextureEntry> entries;
    std::string sourcePath;

    bool validate(std::string* error = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);

    const ProceduralTextureEntry* find(uint32_t baseIndex) const;
    const ProceduralTextureEntry* findByName(const std::string& entryName) const;

    // Cached load of the built-in `assets/materials/scene.vkprocedural`.
    static const ProceduralTextureDocument& builtin();
    static std::string resolvePath(const std::string& configured);
};
