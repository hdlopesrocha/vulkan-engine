#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureDocument.hpp"

#include <array>

namespace {

using F = ProceduralTextureFamily;

struct RawInfo {
    const char* name;
    F family;
    uint32_t subtype;
};

// Order is the source-texture order in src/world/scenes/SceneMaterialTable.cpp.
// Existing entries are never reordered; new texture packs append to both files.
const std::array<RawInfo, kProceduralTextureBaseCount> kTable = {{
    {"Wall_Stone_010", F::Masonry, 0},
    {"Ground_Dirt_007", F::Ground, 0},
    {"Dead_leaves_001", F::Ground, 3},
    {"Grass_001", F::Grass, 0},
    {"Lava_005", F::Organic, 4},
    {"Metal_Pattern_008", F::Metal, 1},
    {"Linoleum_Floor_001", F::Coating, 4},
    {"Rough_rock_021", F::Rock, 0},
    {"Sand_007", F::Sand, 0},
    {"Snow_001", F::Ground, 5},
    {"Sand_002", F::Sand, 2},
    {"Bark_001", F::Bark, 0},
    {"Concrete_Blocks_013", F::Masonry, 10},
    {"Asphalt_001", F::Coating, 3},
    {"Stone_Floor_002", F::Masonry, 6},
    {"Canyon_Rock_001", F::Rock, 6},
    {"Sapphire_001", F::Organic, 5},
    {"Rough_rock_006", F::Rock, 1},
    {"Crystal_Metal_001", F::Organic, 6},
    {"Sci-fi_Armor_001", F::Metal, 5},
    {"Greeble_Techno_002", F::Metal, 4},
    {"Ground_Dirt_008", F::Ground, 1},
    {"Ground_Grass_001", F::Grass, 2},
    {"Terracotta_Floor_Tiles_005", F::Tile, 1},
    {"Rough_rock_018", F::Rock, 5},
    {"Rough_rock_001", F::Rock, 9},
    {"Bark_003", F::Bark, 1},
    {"Bark_004", F::Bark, 2},
    {"Bark_005", F::Bark, 3},
    {"Bark_006", F::Bark, 0},
    {"Bark_006_Grey", F::Bark, 6},
    {"Bark_Pine_003", F::Bark, 4},
    {"Wood_015", F::Wood, 7},
    {"Bark_Pine_002", F::Bark, 4},
    {"Bark_Pine_001", F::Bark, 4},
    {"Stylized_Roof_Tiles_001", F::Tile, 2},
    {"Roof_Tiles_Terracotta_003", F::Tile, 2},
    {"Roof_Tiles_Terracota_002", F::Tile, 2},
    {"Wood_007", F::Wood, 7},
    {"Roof_Tiles_Terracotta_005", F::Tile, 3},
    {"Roof_Tiles_Terracotta_004", F::Tile, 3},
    {"Terracotta_Tiles_002", F::Tile, 11},
    {"Wood_012_Tiles", F::Wood, 8},
    {"Terracota_floor_tiles_001", F::Tile, 1},
    {"Tiles_002", F::Tile, 0},
    {"Stylized_Roof_Tiles_002", F::Tile, 3},
    {"Terracotta_Tiles_007", F::Masonry, 6},
    {"Ground_Wet_Rocks_001", F::Rock, 8},
    {"Mud_Rocks_001", F::Mud, 2},
    {"Pebbles_005", F::Gravel, 0},
    {"Pebbles_006", F::Gravel, 1},
    {"Stone_Tiles_003", F::Masonry, 6},
    {"Stone_Floor_003", F::Masonry, 6},
    {"Wood_Planks_009", F::Wood, 1},
    {"Wood_Planks_008", F::Wood, 1},
    {"Wood_Planks_010", F::Wood, 1},
    {"Plastic_Mesh_001", F::Metal, 10},
    {"Pavement_Brick_001", F::Masonry, 2},
    {"Portuguese_Floor_001", F::Masonry, 8},
    {"Pavement_005", F::Masonry, 5},
    {"Pavement_006", F::Masonry, 9},
    {"Wood_floor_004", F::Wood, 1},
    {"Wood_floor_002", F::Wood, 1},
    {"Grass_003", F::Grass, 1},
    {"Grass_004", F::Grass, 3},
    {"Grass_005", F::Grass, 4},
    {"Dirt_006", F::Ground, 1},
    {"Forest_Floor_004", F::Ground, 2},
    {"Ground_Forest_002", F::Ground, 2},
    {"Ground_Forest_003", F::Ground, 6},
    {"Mud_001", F::Mud, 1},
    {"Ground_Wet_002", F::Ground, 4},
    {"Ground_Wet_Pebbles_001", F::Gravel, 2},
    {"Ground_Wet_003", F::Ground, 4},
    {"Rock_Moss_001", F::Rock, 7},
    {"Stone_Path_001", F::Masonry, 6},
    {"Stone_Path_002", F::Masonry, 5},
    {"Stone_Path_003", F::Masonry, 4},
    {"Roof_Tiles_Terracotta_007", F::Tile, 3},
    {"Roof_Tiles_Japanese_001", F::Tile, 4},
    {"Roof_Tiles_Japanese_002", F::Tile, 4},
    {"Wood_Roof_Tiles_001", F::Tile, 5},
    {"Abstract_Organic_004", F::Organic, 1},
    {"Abstract_Organic_005", F::Organic, 2},
    {"Abstract_005", F::Organic, 0},
    {"Abstract_006", F::Organic, 8},
    {"Abstract_004", F::Organic, 9},
    {"Alien_Flesh_002", F::Organic, 3},
    {"Metal_Alien_001", F::Organic, 1},
    {"Wall_Stone_027", F::Masonry, 6},
    {"Wall_Plaster_001", F::Coating, 0},
    {"Plaster_Rough_001", F::Coating, 1},
    {"Plaster_002", F::Coating, 1},
    {"Plaster_001", F::Coating, 2},
    {"Sci-fi_Floor_002", F::Metal, 6},
    {"Sci-fi_Floor_001", F::Metal, 6},
    {"Metal_Plate_Sci-fi_002", F::Metal, 2},
    {"Metal_Plate_011", F::Metal, 2},
    {"Sci-Fi_Wall_014", F::Metal, 7},
    {"Metal_Panels_009", F::Metal, 3},
    {"Tiles_Stone_006", F::Tile, 0},
    {"Wall_Stone_031", F::Masonry, 4},
    {"Portuguese_Tiles_006", F::Tile, 7},
    {"Stone_Tiles_004", F::Masonry, 0},
    {"Tiles_028", F::Tile, 12},
    {"Azulejos_005", F::Tile, 7},
    {"Tiles_027", F::Tile, 12},
    {"Tiles_Azulejos_004", F::Tile, 7},
    {"Tiles_Azulejos_004a", F::Tile, 7},
    {"Tiles_015", F::Tile, 7},
    {"Azulejos_003", F::Tile, 6},
    {"Azulejos_001", F::Tile, 6},
    {"Azulejos_002", F::Tile, 7},
}};

}  // namespace

const ProceduralTextureInfo* proceduralTextureInfo(uint32_t baseIndex) {
    if (baseIndex >= kProceduralTextureBaseCount) return nullptr;
    static std::array<ProceduralTextureInfo, kProceduralTextureBaseCount> infos =
        [] {
            std::array<ProceduralTextureInfo, kProceduralTextureBaseCount> out{};
            const ProceduralTextureDocument& document =
                ProceduralTextureDocument::builtin();
            bool loadedAny = false;
            for (const ProceduralTextureEntry& entry : document.entries) {
                if (entry.baseIndex >= kProceduralTextureBaseCount) continue;
                out[entry.baseIndex].name = entry.name.c_str();
                out[entry.baseIndex].family = entry.family;
                out[entry.baseIndex].defaultSubtype = entry.settings.subtype;
                loadedAny = true;
            }
            if (loadedAny) return out;
            // Fallback catalogue table if the `.vkprocedural` asset is missing.
            for (uint32_t i = 0; i < kProceduralTextureBaseCount; ++i) {
                out[i].name = kTable[i].name;
                out[i].family = kTable[i].family;
                out[i].defaultSubtype = kTable[i].subtype;
            }
            return out;
        }();
    return &infos[baseIndex];
}

const char* proceduralTextureMaterialName(uint32_t baseIndex) {
    const ProceduralTextureInfo* info = proceduralTextureInfo(baseIndex);
    return info ? info->name : "Unknown";
}
