#pragma once

#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/materials/SurfaceEffectStack.hpp"

class JsonWriter;

// Data-driven surface-effect preset. Applying a preset appends its layers to
// a stack with fresh stable IDs (it never overwrites the base material data).
struct SurfaceEffectPreset {
    static constexpr int kSchemaVersion = 1;
    std::string name;
    std::string description;
    std::vector<SurfaceEffectLayer> layers;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SurfaceEffectPreset& out,
                         std::string* error = nullptr);
};

const std::vector<SurfaceEffectPreset>& builtInSurfaceEffectPresets();
const SurfaceEffectPreset* findBuiltInSurfaceEffectPreset(const std::string& name);
bool applySurfaceEffectPreset(SurfaceEffectStack& stack,
                              const SurfaceEffectPreset& preset,
                              bool replaceExisting = false);
bool applySurfaceEffectPreset(SurfaceEffectStack& stack, const std::string& name,
                              bool replaceExisting = false,
                              std::string* error = nullptr);

bool saveSurfaceEffectPresetFile(const std::string& path,
                                 const SurfaceEffectPreset& preset,
                                 std::string* error = nullptr);
bool loadSurfaceEffectPresetFile(const std::string& path,
                                 SurfaceEffectPreset& preset,
                                 std::string* error = nullptr);
std::vector<std::string> listUserSurfaceEffectPresets(const std::string& directory);
