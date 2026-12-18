#pragma once

#include <cstdint>

#include "src/geometry/materials/MaterialMixLibrary.hpp"

// Built-in Material Group library for the terrain palette. It groups the
// existing scene material layers into families (Grass, Rock, Soil, Sand, Mud,
// Forest Floor, Moss, Gravel, Wet Gravel, Wet Rock, Leaves, Snow, Paving,
// Canyon Rock, Ground Grass)
// and replaces the 33 pre-generated TextureMixer layers with Terrain Group
// Mixer definitions at the same brush indices, so LandBrush, scenes and exports
// keep working unchanged.
//
// `materialCount` is the allocated material/brush count (source layers + mixer
// slots + app-only extras). `firstMixerLayer` is the brush index of mixer slot
// 0 (sceneTextureTriples().size()); the definitions are registered in
// sceneMixerDescs() order on [firstMixerLayer, firstMixerLayer + kSceneMixerCount).
MaterialMixLibrary buildSceneMaterialMixLibrary(uint32_t materialCount,
                                                uint32_t firstMixerLayer,
                                                uint32_t mixerCount);

// Noise slices used by the built-in library; the NoiseTextureLibrary allocates
// at least this many.
constexpr uint32_t kSceneNoiseSliceCount = 8;
