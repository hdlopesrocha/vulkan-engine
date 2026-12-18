#pragma once

#include <string>
#include <vector>

#include "src/geometry/materials/GroupMixerSettings.hpp"
#include "src/geometry/materials/TerrainGroupEntry.hpp"

// Level 2 mixer: blends the final contributions produced by several Material
// Group mixers. It never bypasses a group mixer: every participating group is
// evaluated with its own GroupMixerSettings first, and the terrain mixer only
// combines those results with a second, independent noise field.
struct TerrainGroupMixer {
    std::string name;

    // Up to four participating groups are uploaded (kMaxGroups).
    std::vector<TerrainGroupEntry> groups;

    // Independent noise configuration for level 2.
    GroupMixerSettings mixer;

    // Stable id assigned by MaterialMixLibrary::addTerrainMixer.
    uint32_t id = 0;

    static constexpr uint32_t kMaxGroups = 4;
};
