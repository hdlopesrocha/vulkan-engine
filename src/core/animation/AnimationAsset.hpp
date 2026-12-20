#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"

// One logical runtime asset referenced by an animation project. Paths are
// stored relative to the project/asset root; generated octree state is never a
// valid asset type.
struct AnimationAsset {
    std::string key;
    std::string type;
    std::string path;
    std::string hash;
    uint64_t size = 0;
    bool required = true;

    bool validateBasic(std::string* error = nullptr) const;
    bool validateAgainst(const std::string& baseDirectory, bool& missing,
                         std::string& warning) const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationAsset& out,
                         std::string* error = nullptr);
};
