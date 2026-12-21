#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/materials/SurfaceEffectStack.hpp"

class JsonWriter;

// Per-material SurfaceEffectStack store with revision tracking, versioned JSON
// persistence and cross-material reference/cycle validation.
struct SurfaceEffectStore {
    std::vector<SurfaceEffectStack> stacks;
    uint64_t revision = 0;

    void resize(size_t materialCount);
    size_t size() const { return stacks.size(); }
    SurfaceEffectStack& stack(size_t index);
    const SurfaceEffectStack& stack(size_t index) const;
    bool hasEffects(size_t index) const;
    bool hasAnyEffects() const;
    bool hasGeometry() const;
    float maxGeometryBound() const;
    bool hasGraphLayer() const;
    bool hasProceduralMaterialSource(const std::vector<bool>& proceduralMask) const;
    void clear();
    void markChanged() { ++revision; }
    uint64_t contentHash() const;

    bool validate(size_t materialCount = 0,
                  size_t definitionGraphCount = 113,
                  size_t entryGraphCount = 8,
                  std::string* error = nullptr) const;

    void writeJson(JsonWriter& writer) const;
    std::string toJsonString() const;
    static bool readJson(const geojson::Value& node, SurfaceEffectStore& out,
                         std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, size_t materialCount = 0,
                      std::string* error = nullptr);
    bool loadFromJsonString(const std::string& json, size_t materialCount = 0,
                            std::string* error = nullptr);
};
