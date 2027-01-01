#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/types/MaterialProperties.hpp"
#include "src/geometry/materials/SceneTextureTriple.hpp"
#include "src/geometry/materials/SceneMixerDesc.hpp"

// The engine's built-in material table, shared by the Vulkan setup
// (MyApp::setupTextures) and offline exporters so both map a vertex brush /
// texture index to the same files and shading parameters.
//
// Vulkan-free on purpose: the Blender exporter (src/core/io/BlenderExport) and the
// headless server use it without linking the renderer.
//
// Index conventions match the texture array layers exactly:
//   [0, triples.size())       source triples, one image set per entry
//   [triples.size(), +33)     terrain-mix brush slots. The runtime no longer
//                             pre-generates combined textures here: each slot
//                             is a Terrain Group Mixer definition evaluated by
//                             the GPU (src/world/scenes/SceneMaterialGroups). The legacy
//                             SceneMixerDesc table remains only for the
//                             exporter's CPU approximation.
//   next two                  editable paint placeholder + spare

constexpr uint32_t kSceneMixerCount = 33;
constexpr uint32_t kScenePaintMargin = 2;  // editable placeholder + spare

// Shared explicit-weight Texture Mixer brush slots placed between the app-only
// extra materials and the secondary-SDF pattern block. MyApp allocates this
// many mixer brushes before the pattern materials.
constexpr uint32_t kSceneTextureMixerBrushCount = 32;

// Dedicated material slots for the Surface Effects Lab scene. They are
// appended after the reserved Lab fallback slot (253) so every existing
// material/brush index stays stable; each slot reuses a source texture layer
// through the brush map and owns its own SurfaceEffectStack.
inline constexpr uint32_t kSurfaceEffectLabMaterialBase = 254;
inline constexpr uint32_t kSurfaceEffectLabMaterialCount = 33;

// Reserved automotive material range appended after the Surface Effects Lab
// slots (287..547). The blocker occupies 287..291 (studio floor / cyclorama /
// plinth / accent) and dynamic vehicle material slots start at 292 (256
// slots, assigned per stamped instance material). Nodes keep only the compact
// material slot index; the shared Material SSBO carries the PBR values.
inline constexpr uint32_t kStudioMaterialBase = 287;
inline constexpr uint32_t kStudioMaterialCount = 5;
inline constexpr uint32_t kVehicleMaterialBase = 292;
inline constexpr uint32_t kVehicleMaterialCount = 256;
inline constexpr uint32_t kAutomotiveMaterialBase = kStudioMaterialBase;
inline constexpr uint32_t kAutomotiveMaterialCount =
    kVehicleMaterialBase + kVehicleMaterialCount - kAutomotiveMaterialBase;
inline constexpr uint32_t kAutomotiveMaterialLimit =
    kVehicleMaterialBase + kVehicleMaterialCount;

// Extra material slots the app appends after the editable paint layer: four
// video materials plus one demo material. The shared texture-mixer brush slots
// and then the secondary-SDF pattern materials follow them, so both ranges
// must stay outside the source/mixer layers.
constexpr uint32_t kSceneVideoMaterialCount = 4;
constexpr uint32_t kSceneExtraMaterialCount = kSceneVideoMaterialCount + 1;

// Stable source-pack layers used by scene content. New packs are appended to
// sceneTextureTriples(), never inserted, so these indices stay valid.
inline constexpr int kSceneLayerBark005 = 28;      // assets/textures/Bark_005
inline constexpr int kSceneLayerBark006 = 29;      // assets/textures/Bark_006
inline constexpr int kSceneLayerBark006Grey = 30;  // assets/textures/Bark_006_Grey
inline constexpr int kSceneLayerBarkPine003 = 31;  // assets/textures/Bark_Pine_003

// Ground-cover packs painted by the OSM terrain brushes (stable because new
// packs append). They are the members of the Forest Floor Material Group
// (src/world/scenes/SceneMaterialGroups), so painting the trio paints that whole group:
// every pack resolves to the same group mixer, and the mapped woodland shows
// all of its variations instead of one tiled pack.
inline constexpr int kSceneLayerForestFloor004 = 67;    // assets/textures/Forest_Floor_004
inline constexpr int kSceneLayerGroundForest002 = 68;   // assets/textures/Ground_Forest_002
inline constexpr int kSceneLayerGroundForest003 = 69;   // assets/textures/Ground_Forest_003

// Source packs used by the Lisbon landmarks (stable because new packs append).
inline constexpr int kSceneLayerMetalPattern008 = 5;     // assets/textures/Metal_Pattern_008
inline constexpr int kSceneLayerConcreteBlocks013 = 12;  // assets/textures/Concrete_Blocks_013
inline constexpr int kSceneLayerAsphalt001 = 13;         // assets/textures/Asphalt_001
inline constexpr int kSceneLayerStoneFloor002 = 14;      // assets/textures/Stone_Floor_002
inline constexpr int kSceneLayerCrystalMetal001 = 18;    // assets/textures/Crystal_Metal_001

// The 113 hard-coded texture triples, in layer order (index = vector position).
std::vector<SceneTextureTriple> sceneTextureTriples();

// The thirty-three legacy blend descriptors. Runtime terrain uses
// SceneMaterialGroups' Terrain Group Mixers at these target indices; the
// descriptors remain as the exporter's CPU fallback.
std::vector<SceneMixerDesc> sceneMixerDescs();

// First secondary-SDF pattern material when the full app material list is
// built (source triples + mixers + paint margin + extra slots + the shared
// texture-mixer brush slots). Scene content that paints the catalogue
// patterns must derive its index from this instead of a literal, or a texture
// import shifts the pattern range.
size_t scenePatternMaterialBase();

// Bit i set = material i seeds grass-blade placement. Covers the LandBrush
// grass-band biomes (shaders/includes/octree/LandBrush.glsl palette) and the
// transition mixer layers between them, so every biome and seam grows the same
// tufts. Two 64-bit words cover material indices 0-127.
std::array<uint64_t, 2> sceneGrassBrushMask();

// Default MaterialProperties for `materialCount` layers, with the same
// per-layer overrides MyApp::setupTextures installs. `patternMaterialBase` is
// the first secondary-SDF pattern slot; 0 skips the pattern block (export
// paths that do not allocate the app-only extra materials).
std::vector<MaterialProperties> sceneMaterialProperties(
    size_t materialCount, size_t patternMaterialBase = 0);
