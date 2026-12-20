#pragma once

#include <cstdint>
#include <string>

#include "src/core/io/GeoJsonValue.hpp"
#include <vector>

#include "src/core/animation/AnimationAsset.hpp"

// Asset manifest with referenced and portable export support. The manifest
// never describes octree nodes, GPU buffers or cached geometry.
class AnimationAssetManifest {
public:
    std::vector<AnimationAsset> assets;

    AnimationAsset* find(const std::string& key);
    const AnimationAsset* find(const std::string& key) const;
    AnimationAsset& ensure(const std::string& key, const std::string& type,
                           const std::string& path);
    bool remove(const std::string& key);
    void normalize();

    // Validates every entry against `baseDirectory`. Required missing/invalid
    // assets fail validation; optional missing assets are reported in warnings.
    bool validateEntries(std::string* error = nullptr) const;
    bool validate(const std::string& baseDirectory, std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    // Portable export: copies file-backed assets under `packageAssetDir` and
    // returns a rewritten manifest with relative `assets/<key>/<file>` paths.
    bool copyPortable(const std::string& sourceBaseDirectory,
                      const std::string& packageAssetDir,
                      AnimationAssetManifest& out,
                      std::string* error = nullptr) const;

    uint64_t contentHash() const;
    void writeJson(class JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, AnimationAssetManifest& out,
                         std::string* error = nullptr);
};
