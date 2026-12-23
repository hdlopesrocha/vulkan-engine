#pragma once

#include <cstdint>

#include "src/core/character/AnatomicalLayer.hpp"

// Anatomy visualization mode. Each mode selects a layer mask; region
// visibility and per-layer toggles are applied on top by the controller.
enum class CharacterVisualizationMode : uint32_t {
    Complete = 0,
    Skeleton,
    Muscles,
    Tendons,
    Fascia,
    Fat,
    Skin,
    Facial,
    Hand,
    Foot,
    Sdf,
    SdfNormals,
    Octree,
    Lod,
    JointDeformation,
    Count
};

inline constexpr size_t kCharacterVisualizationModeCount =
    static_cast<size_t>(CharacterVisualizationMode::Count);

const char* characterVisualizationModeKey(CharacterVisualizationMode mode);
const char* characterVisualizationModeDisplayName(
    CharacterVisualizationMode mode);
bool characterVisualizationModeFromKey(const char* key,
                                       CharacterVisualizationMode& out);
uint32_t characterVisualizationLayerMask(CharacterVisualizationMode mode);
inline bool characterVisualizationShowsLayer(CharacterVisualizationMode mode,
                                             AnatomicalLayer layer) {
    return (characterVisualizationLayerMask(mode) & anatomicalLayerBit(layer)) != 0u;
}
