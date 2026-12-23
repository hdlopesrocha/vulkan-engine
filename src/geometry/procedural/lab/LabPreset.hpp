#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/procedural/lab/ProceduralTextureLabState.hpp"

// One named lab preset. Built-in presets are generated in code; user presets
// are stored as versioned binary files with the magic "PTLABP01".
struct LabPreset {
    std::string name;
    ProceduralTextureLabState state;
    bool builtIn = false;
};

// v2 appended the per-entry SDF graph document; v3 appends each entry's
// longitudinal biome region (start/end/intensity/softness). v2 files still
// load with full-plane default regions.
inline constexpr uint32_t kLabPresetVersion = 4u;

const std::vector<LabPreset>& builtInLabPresets();
const LabPreset* findBuiltInLabPreset(const std::string& name);

// Explicit, versioned serialization. Returns false and fills `error` (when
// non-null) for bad magic, unsupported future versions or truncated/corrupt
// payloads. Unknown trailing data is rejected conservatively.
bool serializeLabPreset(const LabPreset& preset, std::vector<uint8_t>& out,
                        std::string* error = nullptr);
bool deserializeLabPreset(const uint8_t* data, size_t size, LabPreset& out,
                          std::string* error = nullptr);
bool saveLabPreset(const LabPreset& preset, const std::string& path,
                   std::string* error = nullptr);
bool loadLabPreset(LabPreset& out, const std::string& path,
                   std::string* error = nullptr);

// Deterministic randomizer used by the widget's Randomize action and tests.
void randomizeLabPreset(ProceduralTextureLabState& state, uint32_t seed);
