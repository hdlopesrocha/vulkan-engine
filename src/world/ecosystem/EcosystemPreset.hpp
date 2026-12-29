#pragma once

#include <cstdint>

// Deterministic ecosystem parameter presets for validation and demonstration.
// They are ecological configuration bundles, not geographic biome maps.
enum class EcosystemPreset : std::uint8_t {
    MediterraneanWoodland = 0,
    TemperateMixedForest,
    ConiferousForest,
    Alpine,
    Grassland,
    Shrubland,
    RiparianWoodland,
    Wetland,
    SemiArid,
    Count
};

inline constexpr int kEcosystemPresetCount =
    static_cast<int>(EcosystemPreset::Count);

inline constexpr const char* kEcosystemPresetNames[] = {
    "Mediterranean Woodland", "Temperate Mixed Forest",
    "Coniferous Forest", "Alpine", "Grassland", "Shrubland",
    "Riparian Woodland", "Wetland", "Semi-arid"};

struct EcosystemConfig;

EcosystemPreset ecosystemPresetFromName(const char* name);
const char* ecosystemPresetName(EcosystemPreset preset);
void applyEcosystemPreset(EcosystemPreset preset, EcosystemConfig& config);
// Maps a preset's three renderer tree families to existing TreeSpeciesId
// numeric values (kept as int here so this module does not depend on the tree
// renderer/asset layer). -1 when no mapping is available.
int ecosystemPresetTreeSpeciesId(EcosystemPreset preset, int family);
