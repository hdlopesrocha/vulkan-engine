#include "SceneMaterialTable.hpp"

#include <iostream>

#include "../types/SecondarySdfPattern.hpp"

// Source-pack layers are also mirrored by LAND_SOURCE_COUNT in
// shaders/includes/octree/LandBrush.glsl and kSourceCount in
// utils/LandBrush.cpp; bump both when appending a pack.
std::vector<SceneTextureTriple> sceneTextureTriples() {
    return {
        { "textures/Wall_Stone_010/COLOR.jpg", "textures/Wall_Stone_010/NORMAL.jpg", "textures/Wall_Stone_010/HEIGHT.jpg", "textures/Wall_Stone_010/ROUGH.jpg", "textures/Wall_Stone_010/OCC.jpg" },
        { "textures/Ground_Dirt_007/COLOR.jpg", "textures/Ground_Dirt_007/NORMAL.jpg", "textures/Ground_Dirt_007/HEIGHT.jpg", "textures/Ground_Dirt_007/ROUGH.jpg", "textures/Ground_Dirt_007/OCC.jpg" },
        { "textures/Dead_leaves_001/COLOR.jpg", "textures/Dead_leaves_001/NORMAL.jpg", "textures/Dead_leaves_001/HEIGHT.jpg", "textures/Dead_leaves_001/ROUGH.jpg", "textures/Dead_leaves_001/OCC.jpg" },
        { "textures/Grass_001/COLOR.jpg", "textures/Grass_001/NORMAL.jpg", "textures/Grass_001/HEIGHT.jpg", "textures/Grass_001/ROUGH.jpg", "textures/Grass_001/OCC.jpg" },
        { "textures/Lava_005/COLOR.jpg", "textures/Lava_005/NORMAL.jpg", "textures/Lava_005/HEIGHT.jpg", "textures/Lava_005/ROUGH.jpg", "textures/Lava_005/OCC.jpg" },
        { "textures/Metal_Pattern_008/COLOR.jpg", "textures/Metal_Pattern_008/NORMAL.jpg", "textures/Metal_Pattern_008/HEIGHT.jpg", "textures/Metal_Pattern_008/ROUGH.jpg", "textures/Metal_Pattern_008/OCC.jpg" },
        { "textures/Linoleum_Floor_001/COLOR.jpg", "textures/Linoleum_Floor_001/NORMAL.jpg", "textures/Linoleum_Floor_001/HEIGHT.jpg", "textures/Linoleum_Floor_001/ROUGH.jpg", "textures/Linoleum_Floor_001/OCC.jpg" },
        { "textures/Rough_rock_021/COLOR.jpg", "textures/Rough_rock_021/NORMAL.jpg", "textures/Rough_rock_021/HEIGHT.jpg", "textures/Rough_rock_021/ROUGH.jpg", "textures/Rough_rock_021/OCC.jpg" },
        { "textures/Sand_007/COLOR.jpg", "textures/Sand_007/NORMAL.jpg", "textures/Sand_007/HEIGHT.jpg", "textures/Sand_007/ROUGH.jpg", "textures/Sand_007/OCC.jpg" },
        { "textures/Snow_001/COLOR.jpg", "textures/Snow_001/NORMAL.jpg", "textures/Snow_001/HEIGHT.jpg", "textures/Snow_001/ROUGH.jpg", "textures/Snow_001/OCC.jpg" },
        { "textures/Sand_002/COLOR.jpg", "textures/Sand_002/NORMAL.jpg", "textures/Sand_002/HEIGHT.jpg", "textures/Sand_002/ROUGH.jpg", "textures/Sand_002/OCC.jpg" },
        { "textures/Bark_001/COLOR.jpg", "textures/Bark_001/NORMAL.jpg", "textures/Bark_001/HEIGHT.jpg", "textures/Bark_001/ROUGH.jpg", "textures/Bark_001/OCC.jpg" },
        { "textures/Concrete_Blocks_013/COLOR.jpg", "textures/Concrete_Blocks_013/NORMAL.jpg", "textures/Concrete_Blocks_013/HEIGHT.jpg", "textures/Concrete_Blocks_013/ROUGH.jpg", "textures/Concrete_Blocks_013/OCC.jpg" },
        { "textures/Asphalt_001/COLOR.jpg", "textures/Asphalt_001/NORMAL.jpg", "textures/Asphalt_001/HEIGHT.jpg", "textures/Asphalt_001/ROUGH.jpg", "textures/Asphalt_001/OCC.jpg" },
        { "textures/Stone_Floor_002/COLOR.jpg", "textures/Stone_Floor_002/NORMAL.jpg", "textures/Stone_Floor_002/HEIGHT.jpg", "textures/Stone_Floor_002/ROUGH.jpg", "textures/Stone_Floor_002/OCC.jpg" },
        { "textures/Canyon_Rock_001/COLOR.jpg", "textures/Canyon_Rock_001/NORMAL.jpg", "textures/Canyon_Rock_001/HEIGHT.jpg", "textures/Canyon_Rock_001/ROUGH.jpg", "textures/Canyon_Rock_001/OCC.jpg" },
        { "textures/Sapphire_001/COLOR.jpg", "textures/Sapphire_001/NORMAL.jpg", "textures/Sapphire_001/HEIGHT.jpg", "textures/Sapphire_001/ROUGH.jpg", "textures/Sapphire_001/OCC.jpg" },
        { "textures/Rough_rock_006/COLOR.jpg", "textures/Rough_rock_006/NORMAL.jpg", "textures/Rough_rock_006/HEIGHT.jpg", "textures/Rough_rock_006/ROUGH.jpg", "textures/Rough_rock_006/OCC.jpg" },
        { "textures/Crystal_Metal_001/COLOR.jpg", "textures/Crystal_Metal_001/NORMAL.jpg", "textures/Crystal_Metal_001/HEIGHT.jpg", "textures/Crystal_Metal_001/ROUGH.jpg", "textures/Crystal_Metal_001/OCC.jpg" },
        { "textures/Sci-fi_Armor_001/COLOR.jpg", "textures/Sci-fi_Armor_001/NORMAL.jpg", "textures/Sci-fi_Armor_001/HEIGHT.jpg", "textures/Sci-fi_Armor_001/ROUGH.jpg", "textures/Sci-fi_Armor_001/OCC.jpg" },
        { "textures/Greeble_Techno_002/COLOR.jpg", "textures/Greeble_Techno_002/NORMAL.jpg", "textures/Greeble_Techno_002/HEIGHT.jpg", "textures/Greeble_Techno_002/ROUGH.jpg", "textures/Greeble_Techno_002/OCC.jpg" },
        { "textures/Ground_Dirt_008/COLOR.jpg", "textures/Ground_Dirt_008/NORMAL.jpg", "textures/Ground_Dirt_008/HEIGHT.jpg", "textures/Ground_Dirt_008/ROUGH.jpg", "textures/Ground_Dirt_008/OCC.jpg" },
        { "textures/Ground_Grass_001/COLOR.jpg", "textures/Ground_Grass_001/NORMAL.jpg", "textures/Ground_Grass_001/HEIGHT.jpg", "textures/Ground_Grass_001/ROUGH.jpg", "textures/Ground_Grass_001/OCC.jpg" },
        { "textures/Terracotta_Floor_Tiles_005/COLOR.jpg", "textures/Terracotta_Floor_Tiles_005/NORMAL.jpg", "textures/Terracotta_Floor_Tiles_005/HEIGHT.jpg", "textures/Terracotta_Floor_Tiles_005/ROUGH.jpg", "textures/Terracotta_Floor_Tiles_005/OCC.jpg" },
        { "textures/Rough_rock_018/COLOR.jpg", "textures/Rough_rock_018/NORMAL.jpg", "textures/Rough_rock_018/HEIGHT.jpg", "textures/Rough_rock_018/ROUGH.jpg", "textures/Rough_rock_018/OCC.jpg" },
        { "textures/Rough_rock_001/COLOR.jpg", "textures/Rough_rock_001/NORMAL.jpg", "textures/Rough_rock_001/HEIGHT.jpg", "textures/Rough_rock_001/ROUGH.jpg", "textures/Rough_rock_001/OCC.jpg" },
        // Bark imports. Existing layer indices (terrain biomes, mixers, tree
        // test objects) are part of the scene contract, so new packs append.
        { "textures/Bark_003/COLOR.jpg", "textures/Bark_003/NORMAL.jpg", "textures/Bark_003/HEIGHT.jpg", "textures/Bark_003/ROUGH.jpg", "textures/Bark_003/OCC.jpg" },
        { "textures/Bark_004/COLOR.jpg", "textures/Bark_004/NORMAL.jpg", "textures/Bark_004/HEIGHT.jpg", "textures/Bark_004/ROUGH.jpg", "textures/Bark_004/OCC.jpg" },
        { "textures/Bark_005/COLOR.jpg", "textures/Bark_005/NORMAL.jpg", "textures/Bark_005/HEIGHT.jpg", "textures/Bark_005/ROUGH.jpg", "textures/Bark_005/OCC.jpg" },
        { "textures/Bark_006/COLOR.jpg", "textures/Bark_006/NORMAL.jpg", "textures/Bark_006/HEIGHT.jpg", "textures/Bark_006/ROUGH.jpg", "textures/Bark_006/OCC.jpg" },
        { "textures/Bark_006_Grey/COLOR.jpg", "textures/Bark_006_Grey/NORMAL.jpg", "textures/Bark_006_Grey/HEIGHT.jpg", "textures/Bark_006_Grey/ROUGH.jpg", "textures/Bark_006_Grey/OCC.jpg" },
        { "textures/Bark_Pine_003/COLOR.jpg", "textures/Bark_Pine_003/NORMAL.jpg", "textures/Bark_Pine_003/HEIGHT.jpg", "textures/Bark_Pine_003/ROUGH.jpg", "textures/Bark_Pine_003/OCC.jpg" },
        { "textures/Wood_015/COLOR.jpg", "textures/Wood_015/NORMAL.jpg", "textures/Wood_015/HEIGHT.jpg", "textures/Wood_015/ROUGH.jpg", "textures/Wood_015/OCC.jpg" },
        { "textures/Bark_Pine_002/COLOR.jpg", "textures/Bark_Pine_002/NORMAL.jpg", "textures/Bark_Pine_002/HEIGHT.jpg", "textures/Bark_Pine_002/ROUGH.jpg", "textures/Bark_Pine_002/OCC.jpg" },
        { "textures/Bark_Pine_001/COLOR.jpg", "textures/Bark_Pine_001/NORMAL.jpg", "textures/Bark_Pine_001/HEIGHT.jpg", "textures/Bark_Pine_001/ROUGH.jpg", "textures/Bark_Pine_001/OCC.jpg" },
        // Roof-tile and plank imports. Appended after the bark packs so the
        // existing layer indices stay stable.
        { "textures/Stylized_Roof_Tiles_001/COLOR.jpg", "textures/Stylized_Roof_Tiles_001/NORMAL.jpg", "textures/Stylized_Roof_Tiles_001/HEIGHT.jpg", "textures/Stylized_Roof_Tiles_001/ROUGH.jpg", "textures/Stylized_Roof_Tiles_001/OCC.jpg" },
        { "textures/Roof_Tiles_Terracotta_003/COLOR.jpg", "textures/Roof_Tiles_Terracotta_003/NORMAL.jpg", "textures/Roof_Tiles_Terracotta_003/HEIGHT.jpg", "textures/Roof_Tiles_Terracotta_003/ROUGH.jpg", "textures/Roof_Tiles_Terracotta_003/OCC.jpg" },
        { "textures/Roof_Tiles_Terracota_002/COLOR.jpg", "textures/Roof_Tiles_Terracota_002/NORMAL.jpg", "textures/Roof_Tiles_Terracota_002/HEIGHT.jpg", "textures/Roof_Tiles_Terracota_002/ROUGH.jpg", "textures/Roof_Tiles_Terracota_002/OCC.jpg" },
        { "textures/Wood_007/COLOR.jpg", "textures/Wood_007/NORMAL.jpg", "textures/Wood_007/HEIGHT.jpg", "textures/Wood_007/ROUGH.jpg", "textures/Wood_007/OCC.jpg" },
        // December 2026 roof-tile, stone, pavement and wood import. Appended
        // after the previous packs so the existing layer indices stay stable.
        { "textures/Roof_Tiles_Terracotta_005/COLOR.jpg", "textures/Roof_Tiles_Terracotta_005/NORMAL.jpg", "textures/Roof_Tiles_Terracotta_005/HEIGHT.jpg", "textures/Roof_Tiles_Terracotta_005/ROUGH.jpg", "textures/Roof_Tiles_Terracotta_005/OCC.jpg" },
        { "textures/Roof_Tiles_Terracotta_004/COLOR.jpg", "textures/Roof_Tiles_Terracotta_004/NORMAL.jpg", "textures/Roof_Tiles_Terracotta_004/HEIGHT.jpg", "textures/Roof_Tiles_Terracotta_004/ROUGH.jpg", "textures/Roof_Tiles_Terracotta_004/OCC.jpg" },
        { "textures/Terracotta_Tiles_002/COLOR.jpg", "textures/Terracotta_Tiles_002/NORMAL.jpg", "textures/Terracotta_Tiles_002/HEIGHT.jpg", "textures/Terracotta_Tiles_002/ROUGH.jpg", "textures/Terracotta_Tiles_002/OCC.jpg" },
        { "textures/Wood_012_Tiles/COLOR.jpg", "textures/Wood_012_Tiles/NORMAL.jpg", "textures/Wood_012_Tiles/HEIGHT.jpg", "textures/Wood_012_Tiles/ROUGH.jpg", "textures/Wood_012_Tiles/OCC.jpg" },
        { "textures/Terracota_floor_tiles_001/COLOR.jpg", "textures/Terracota_floor_tiles_001/NORMAL.jpg", "textures/Terracota_floor_tiles_001/HEIGHT.jpg", "textures/Terracota_floor_tiles_001/ROUGH.jpg", "textures/Terracota_floor_tiles_001/OCC.jpg" },
        { "textures/Tiles_002/COLOR.jpg", "textures/Tiles_002/NORMAL.jpg", "textures/Tiles_002/HEIGHT.jpg", "textures/Tiles_002/ROUGH.jpg", "textures/Tiles_002/OCC.jpg" },
        { "textures/Stylized_Roof_Tiles_002/COLOR.jpg", "textures/Stylized_Roof_Tiles_002/NORMAL.jpg", "textures/Stylized_Roof_Tiles_002/HEIGHT.jpg", "textures/Stylized_Roof_Tiles_002/ROUGH.jpg", "textures/Stylized_Roof_Tiles_002/OCC.jpg" },
        { "textures/Terracotta_Tiles_007/COLOR.jpg", "textures/Terracotta_Tiles_007/NORMAL.jpg", "textures/Terracotta_Tiles_007/HEIGHT.jpg", "textures/Terracotta_Tiles_007/ROUGH.jpg", "textures/Terracotta_Tiles_007/OCC.jpg" },
        { "textures/Ground_Wet_Rocks_001/COLOR.jpg", "textures/Ground_Wet_Rocks_001/NORMAL.jpg", "textures/Ground_Wet_Rocks_001/HEIGHT.jpg", "textures/Ground_Wet_Rocks_001/ROUGH.jpg", "textures/Ground_Wet_Rocks_001/OCC.jpg" },
        { "textures/Mud_Rocks_001/COLOR.jpg", "textures/Mud_Rocks_001/NORMAL.jpg", "textures/Mud_Rocks_001/HEIGHT.jpg", "textures/Mud_Rocks_001/ROUGH.jpg", "textures/Mud_Rocks_001/OCC.jpg" },
        { "textures/Pebbles_005/COLOR.jpg", "textures/Pebbles_005/NORMAL.jpg", "textures/Pebbles_005/HEIGHT.jpg", "textures/Pebbles_005/ROUGH.jpg", "textures/Pebbles_005/OCC.jpg" },
        { "textures/Pebbles_006/COLOR.jpg", "textures/Pebbles_006/NORMAL.jpg", "textures/Pebbles_006/HEIGHT.jpg", "textures/Pebbles_006/ROUGH.jpg", "textures/Pebbles_006/OCC.jpg" },
        { "textures/Stone_Tiles_003/COLOR.jpg", "textures/Stone_Tiles_003/NORMAL.jpg", "textures/Stone_Tiles_003/HEIGHT.jpg", "textures/Stone_Tiles_003/ROUGH.jpg", "textures/Stone_Tiles_003/OCC.jpg" },
        { "textures/Stone_Floor_003/COLOR.jpg", "textures/Stone_Floor_003/NORMAL.jpg", "textures/Stone_Floor_003/HEIGHT.jpg", "textures/Stone_Floor_003/ROUGH.jpg", "textures/Stone_Floor_003/OCC.jpg" },
        { "textures/Wood_Planks_009/COLOR.jpg", "textures/Wood_Planks_009/NORMAL.jpg", "textures/Wood_Planks_009/HEIGHT.jpg", "textures/Wood_Planks_009/ROUGH.jpg", "textures/Wood_Planks_009/OCC.jpg" },
        { "textures/Wood_Planks_008/COLOR.jpg", "textures/Wood_Planks_008/NORMAL.jpg", "textures/Wood_Planks_008/HEIGHT.jpg", "textures/Wood_Planks_008/ROUGH.jpg", "textures/Wood_Planks_008/OCC.jpg" },
        { "textures/Wood_Planks_010/COLOR.jpg", "textures/Wood_Planks_010/NORMAL.jpg", "textures/Wood_Planks_010/HEIGHT.jpg", "textures/Wood_Planks_010/ROUGH.jpg", "textures/Wood_Planks_010/OCC.jpg" },
        { "textures/Plastic_Mesh_001/COLOR.jpg", "textures/Plastic_Mesh_001/NORMAL.jpg", "textures/Plastic_Mesh_001/HEIGHT.jpg", "textures/Plastic_Mesh_001/ROUGH.jpg", "textures/Plastic_Mesh_001/OCC.jpg" },
        { "textures/Pavement_Brick_001/COLOR.jpg", "textures/Pavement_Brick_001/NORMAL.jpg", "textures/Pavement_Brick_001/HEIGHT.jpg", "textures/Pavement_Brick_001/ROUGH.jpg", "textures/Pavement_Brick_001/OCC.jpg" },
        { "textures/Portuguese_Floor_001/COLOR.jpg", "textures/Portuguese_Floor_001/NORMAL.jpg", "textures/Portuguese_Floor_001/HEIGHT.jpg", "textures/Portuguese_Floor_001/ROUGH.jpg", "textures/Portuguese_Floor_001/OCC.jpg" },
        { "textures/Pavement_005/COLOR.jpg", "textures/Pavement_005/NORMAL.jpg", "textures/Pavement_005/HEIGHT.jpg", "textures/Pavement_005/ROUGH.jpg", "textures/Pavement_005/OCC.jpg" },
        { "textures/Pavement_006/COLOR.jpg", "textures/Pavement_006/NORMAL.jpg", "textures/Pavement_006/HEIGHT.jpg", "textures/Pavement_006/ROUGH.jpg", "textures/Pavement_006/OCC.jpg" },
        { "textures/Wood_floor_004/COLOR.jpg", "textures/Wood_floor_004/NORMAL.jpg", "textures/Wood_floor_004/HEIGHT.jpg", "textures/Wood_floor_004/ROUGH.jpg", "textures/Wood_floor_004/OCC.jpg" },
        { "textures/Wood_floor_002/COLOR.jpg", "textures/Wood_floor_002/NORMAL.jpg", "textures/Wood_floor_002/HEIGHT.jpg", "textures/Wood_floor_002/ROUGH.jpg", "textures/Wood_floor_002/OCC.jpg" },
        // Ground cover imports used by the LandBrush palettes. Appended so the
        // existing terrain, landmark and bark indices stay stable.
        { "textures/Grass_003/COLOR.jpg", "textures/Grass_003/NORMAL.jpg", "textures/Grass_003/HEIGHT.jpg", "textures/Grass_003/ROUGH.jpg", "textures/Grass_003/OCC.jpg" },
        { "textures/Grass_004/COLOR.jpg", "textures/Grass_004/NORMAL.jpg", "textures/Grass_004/HEIGHT.jpg", "textures/Grass_004/ROUGH.jpg", "textures/Grass_004/OCC.jpg" },
        { "textures/Grass_005/COLOR.jpg", "textures/Grass_005/NORMAL.jpg", "textures/Grass_005/HEIGHT.jpg", "textures/Grass_005/ROUGH.jpg", "textures/Grass_005/OCC.jpg" },
        { "textures/Dirt_006/COLOR.jpg", "textures/Dirt_006/NORMAL.jpg", "textures/Dirt_006/HEIGHT.jpg", "textures/Dirt_006/ROUGH.jpg", "textures/Dirt_006/OCC.jpg" },
        { "textures/Forest_Floor_004/COLOR.jpg", "textures/Forest_Floor_004/NORMAL.jpg", "textures/Forest_Floor_004/HEIGHT.jpg", "textures/Forest_Floor_004/ROUGH.jpg", "textures/Forest_Floor_004/OCC.jpg" },
        { "textures/Ground_Forest_002/COLOR.jpg", "textures/Ground_Forest_002/NORMAL.jpg", "textures/Ground_Forest_002/HEIGHT.jpg", "textures/Ground_Forest_002/ROUGH.jpg", "textures/Ground_Forest_002/OCC.jpg" },
        { "textures/Ground_Forest_003/COLOR.jpg", "textures/Ground_Forest_003/NORMAL.jpg", "textures/Ground_Forest_003/HEIGHT.jpg", "textures/Ground_Forest_003/ROUGH.jpg", "textures/Ground_Forest_003/OCC.jpg" },
        { "textures/Mud_001/COLOR.jpg", "textures/Mud_001/NORMAL.jpg", "textures/Mud_001/HEIGHT.jpg", "textures/Mud_001/ROUGH.jpg", "textures/Mud_001/OCC.jpg" },
        { "textures/Ground_Wet_002/COLOR.jpg", "textures/Ground_Wet_002/NORMAL.jpg", "textures/Ground_Wet_002/HEIGHT.jpg", "textures/Ground_Wet_002/ROUGH.jpg", "textures/Ground_Wet_002/OCC.jpg" },
        { "textures/Ground_Wet_Pebbles_001/COLOR.jpg", "textures/Ground_Wet_Pebbles_001/NORMAL.jpg", "textures/Ground_Wet_Pebbles_001/HEIGHT.jpg", "textures/Ground_Wet_Pebbles_001/ROUGH.jpg", "textures/Ground_Wet_Pebbles_001/OCC.jpg" },
        { "textures/Ground_Wet_003/COLOR.jpg", "textures/Ground_Wet_003/NORMAL.jpg", "textures/Ground_Wet_003/HEIGHT.jpg", "textures/Ground_Wet_003/ROUGH.jpg", "textures/Ground_Wet_003/OCC.jpg" },
        { "textures/Rock_Moss_001/COLOR.jpg", "textures/Rock_Moss_001/NORMAL.jpg", "textures/Rock_Moss_001/HEIGHT.jpg", "textures/Rock_Moss_001/ROUGH.jpg", "textures/Rock_Moss_001/OCC.jpg" },
        { "textures/Stone_Path_001/COLOR.jpg", "textures/Stone_Path_001/NORMAL.jpg", "textures/Stone_Path_001/HEIGHT.jpg", "textures/Stone_Path_001/ROUGH.jpg", "textures/Stone_Path_001/OCC.jpg" },
        { "textures/Stone_Path_002/COLOR.jpg", "textures/Stone_Path_002/NORMAL.jpg", "textures/Stone_Path_002/HEIGHT.jpg", "textures/Stone_Path_002/ROUGH.jpg", "textures/Stone_Path_002/OCC.jpg" },
        { "textures/Stone_Path_003/COLOR.jpg", "textures/Stone_Path_003/NORMAL.jpg", "textures/Stone_Path_003/HEIGHT.jpg", "textures/Stone_Path_003/ROUGH.jpg", "textures/Stone_Path_003/OCC.jpg" },
        // Roof/shingle, abstract, plaster, sci-fi and azulejo import. Appended
        // after the previous packs so the existing layer indices stay stable.
        { "textures/Roof_Tiles_Terracotta_007/COLOR.jpg", "textures/Roof_Tiles_Terracotta_007/NORMAL.jpg", "textures/Roof_Tiles_Terracotta_007/HEIGHT.jpg", "textures/Roof_Tiles_Terracotta_007/ROUGH.jpg", "textures/Roof_Tiles_Terracotta_007/OCC.jpg" },
        { "textures/Roof_Tiles_Japanese_001/COLOR.jpg", "textures/Roof_Tiles_Japanese_001/NORMAL.jpg", "textures/Roof_Tiles_Japanese_001/HEIGHT.jpg", "textures/Roof_Tiles_Japanese_001/ROUGH.jpg", "textures/Roof_Tiles_Japanese_001/OCC.jpg" },
        { "textures/Roof_Tiles_Japanese_002/COLOR.jpg", "textures/Roof_Tiles_Japanese_002/NORMAL.jpg", "textures/Roof_Tiles_Japanese_002/HEIGHT.jpg", "textures/Roof_Tiles_Japanese_002/ROUGH.jpg", "textures/Roof_Tiles_Japanese_002/OCC.jpg" },
        { "textures/Wood_Roof_Tiles_001/COLOR.jpg", "textures/Wood_Roof_Tiles_001/NORMAL.jpg", "textures/Wood_Roof_Tiles_001/HEIGHT.jpg", "textures/Wood_Roof_Tiles_001/ROUGH.jpg", "textures/Wood_Roof_Tiles_001/OCC.jpg" },
        { "textures/Abstract_Organic_004/COLOR.jpg", "textures/Abstract_Organic_004/NORMAL.jpg", "textures/Abstract_Organic_004/HEIGHT.jpg", "textures/Abstract_Organic_004/ROUGH.jpg", "textures/Abstract_Organic_004/OCC.jpg" },
        { "textures/Abstract_Organic_005/COLOR.jpg", "textures/Abstract_Organic_005/NORMAL.jpg", "textures/Abstract_Organic_005/HEIGHT.jpg", "textures/Abstract_Organic_005/ROUGH.jpg", "textures/Abstract_Organic_005/OCC.jpg" },
        { "textures/Abstract_005/COLOR.jpg", "textures/Abstract_005/NORMAL.jpg", "textures/Abstract_005/HEIGHT.jpg", "textures/Abstract_005/ROUGH.jpg", "textures/Abstract_005/OCC.jpg" },
        { "textures/Abstract_006/COLOR.jpg", "textures/Abstract_006/NORMAL.jpg", "textures/Abstract_006/HEIGHT.jpg", "textures/Abstract_006/ROUGH.jpg", "textures/Abstract_006/OCC.jpg" },
        { "textures/Abstract_004/COLOR.jpg", "textures/Abstract_004/NORMAL.jpg", "textures/Abstract_004/HEIGHT.jpg", "textures/Abstract_004/ROUGH.jpg", "textures/Abstract_004/OCC.jpg" },
        { "textures/Alien_Flesh_002/COLOR.jpg", "textures/Alien_Flesh_002/NORMAL.jpg", "textures/Alien_Flesh_002/HEIGHT.jpg", "textures/Alien_Flesh_002/ROUGH.jpg", "textures/Alien_Flesh_002/OCC.jpg" },
        { "textures/Metal_Alien_001/COLOR.jpg", "textures/Metal_Alien_001/NORMAL.jpg", "textures/Metal_Alien_001/HEIGHT.jpg", "textures/Metal_Alien_001/ROUGH.jpg", "textures/Metal_Alien_001/OCC.jpg" },
        { "textures/Wall_Stone_027/COLOR.jpg", "textures/Wall_Stone_027/NORMAL.jpg", "textures/Wall_Stone_027/HEIGHT.jpg", "textures/Wall_Stone_027/ROUGH.jpg", "textures/Wall_Stone_027/OCC.jpg" },
        { "textures/Wall_Plaster_001/COLOR.jpg", "textures/Wall_Plaster_001/NORMAL.jpg", "textures/Wall_Plaster_001/HEIGHT.jpg", "textures/Wall_Plaster_001/ROUGH.jpg", "textures/Wall_Plaster_001/OCC.jpg" },
        { "textures/Plaster_Rough_001/COLOR.jpg", "textures/Plaster_Rough_001/NORMAL.jpg", "textures/Plaster_Rough_001/HEIGHT.jpg", "textures/Plaster_Rough_001/ROUGH.jpg", "textures/Plaster_Rough_001/OCC.jpg" },
        { "textures/Plaster_002/COLOR.jpg", "textures/Plaster_002/NORMAL.jpg", "textures/Plaster_002/HEIGHT.jpg", "textures/Plaster_002/ROUGH.jpg", "textures/Plaster_002/OCC.jpg" },
        { "textures/Plaster_001/COLOR.jpg", "textures/Plaster_001/NORMAL.jpg", "textures/Plaster_001/HEIGHT.jpg", "textures/Plaster_001/ROUGH.jpg", "textures/Plaster_001/OCC.jpg" },
        { "textures/Sci-fi_Floor_002/COLOR.jpg", "textures/Sci-fi_Floor_002/NORMAL.jpg", "textures/Sci-fi_Floor_002/HEIGHT.jpg", "textures/Sci-fi_Floor_002/ROUGH.jpg", "textures/Sci-fi_Floor_002/OCC.jpg" },
        { "textures/Sci-fi_Floor_001/COLOR.jpg", "textures/Sci-fi_Floor_001/NORMAL.jpg", "textures/Sci-fi_Floor_001/HEIGHT.jpg", "textures/Sci-fi_Floor_001/ROUGH.jpg", "textures/Sci-fi_Floor_001/OCC.jpg" },
        { "textures/Metal_Plate_Sci-fi_002/COLOR.jpg", "textures/Metal_Plate_Sci-fi_002/NORMAL.jpg", "textures/Metal_Plate_Sci-fi_002/HEIGHT.jpg", "textures/Metal_Plate_Sci-fi_002/ROUGH.jpg", "textures/Metal_Plate_Sci-fi_002/OCC.jpg" },
        { "textures/Metal_Plate_011/COLOR.jpg", "textures/Metal_Plate_011/NORMAL.jpg", "textures/Metal_Plate_011/HEIGHT.jpg", "textures/Metal_Plate_011/ROUGH.jpg", "textures/Metal_Plate_011/OCC.jpg" },
        { "textures/Sci-Fi_Wall_014/COLOR.jpg", "textures/Sci-Fi_Wall_014/NORMAL.jpg", "textures/Sci-Fi_Wall_014/HEIGHT.jpg", "textures/Sci-Fi_Wall_014/ROUGH.jpg", "textures/Sci-Fi_Wall_014/OCC.jpg" },
        { "textures/Metal_Panels_009/COLOR.jpg", "textures/Metal_Panels_009/NORMAL.jpg", "textures/Metal_Panels_009/HEIGHT.jpg", "textures/Metal_Panels_009/ROUGH.jpg", "textures/Metal_Panels_009/OCC.jpg" },
        { "textures/Tiles_Stone_006/COLOR.jpg", "textures/Tiles_Stone_006/NORMAL.jpg", "textures/Tiles_Stone_006/HEIGHT.jpg", "textures/Tiles_Stone_006/ROUGH.jpg", "textures/Tiles_Stone_006/OCC.jpg" },
        { "textures/Wall_Stone_031/COLOR.jpg", "textures/Wall_Stone_031/NORMAL.jpg", "textures/Wall_Stone_031/HEIGHT.jpg", "textures/Wall_Stone_031/ROUGH.jpg", "textures/Wall_Stone_031/OCC.jpg" },
        { "textures/Portuguese_Tiles_006/COLOR.jpg", "textures/Portuguese_Tiles_006/NORMAL.jpg", "textures/Portuguese_Tiles_006/HEIGHT.jpg", "textures/Portuguese_Tiles_006/ROUGH.jpg", "textures/Portuguese_Tiles_006/OCC.jpg" },
        { "textures/Stone_Tiles_004/COLOR.jpg", "textures/Stone_Tiles_004/NORMAL.jpg", "textures/Stone_Tiles_004/HEIGHT.jpg", "textures/Stone_Tiles_004/ROUGH.jpg", "textures/Stone_Tiles_004/OCC.jpg" },
        { "textures/Tiles_028/COLOR.jpg", "textures/Tiles_028/NORMAL.jpg", "textures/Tiles_028/HEIGHT.jpg", "textures/Tiles_028/ROUGH.jpg", "textures/Tiles_028/OCC.jpg" },
        { "textures/Azulejos_005/COLOR.jpg", "textures/Azulejos_005/NORMAL.jpg", "textures/Azulejos_005/HEIGHT.jpg", "textures/Azulejos_005/ROUGH.jpg", "textures/Azulejos_005/OCC.jpg" },
        { "textures/Tiles_027/COLOR.jpg", "textures/Tiles_027/NORMAL.jpg", "textures/Tiles_027/HEIGHT.jpg", "textures/Tiles_027/ROUGH.jpg", "textures/Tiles_027/OCC.jpg" },
        { "textures/Tiles_Azulejos_004/COLOR.jpg", "textures/Tiles_Azulejos_004/NORMAL.jpg", "textures/Tiles_Azulejos_004/HEIGHT.jpg", "textures/Tiles_Azulejos_004/ROUGH.jpg", "textures/Tiles_Azulejos_004/OCC.jpg" },
        { "textures/Tiles_Azulejos_004a/COLOR.jpg", "textures/Tiles_Azulejos_004a/NORMAL.jpg", "textures/Tiles_Azulejos_004a/HEIGHT.jpg", "textures/Tiles_Azulejos_004a/ROUGH.jpg", "textures/Tiles_Azulejos_004a/OCC.jpg" },
        { "textures/Tiles_015/COLOR.jpg", "textures/Tiles_015/NORMAL.jpg", "textures/Tiles_015/HEIGHT.jpg", "textures/Tiles_015/ROUGH.jpg", "textures/Tiles_015/OCC.jpg" },
        { "textures/Azulejos_003/COLOR.jpg", "textures/Azulejos_003/NORMAL.jpg", "textures/Azulejos_003/HEIGHT.jpg", "textures/Azulejos_003/ROUGH.jpg", "textures/Azulejos_003/OCC.jpg" },
        { "textures/Azulejos_001/COLOR.jpg", "textures/Azulejos_001/NORMAL.jpg", "textures/Azulejos_001/HEIGHT.jpg", "textures/Azulejos_001/ROUGH.jpg", "textures/Azulejos_001/OCC.jpg" },
        { "textures/Azulejos_002/COLOR.jpg", "textures/Azulejos_002/NORMAL.jpg", "textures/Azulejos_002/HEIGHT.jpg", "textures/Azulejos_002/ROUGH.jpg", "textures/Azulejos_002/OCC.jpg" },
    };
}

size_t scenePatternMaterialBase() {
    // Source + generated mixers, then the editable paint layer, the spare and
    // the app-only video/demo slots. Mirrors MyApp::setupTexturesFinish().
    return sceneTextureTriples().size() + kSceneMixerCount + 1 +
           kSceneExtraMaterialCount;
}

std::vector<SceneMixerDesc> sceneMixerDescs() {
    const uint32_t firstTarget = static_cast<uint32_t>(sceneTextureTriples().size());
    std::vector<SceneMixerDesc> mixers;
    mixers.reserve(kSceneMixerCount);
    // LandBrush uses these mixer slots for the slope/height transition bands
    // (grass/sand, grass/snow, rock/grass, rock/snow, rock/sand); runtime
    // resolves them as Terrain Group Mixers, then the dry highland ground
    // seams, the shore (mud/wet) seams and the rock seams. Positions are kept
    // stable so brush indices do not move:
    //
    // highland: Grass_001, Grass_003, Grass_004, Grass_005, Ground_Grass_001,
    //           Ground_Forest_003, Ground_Forest_002, Forest_Floor_004,
    //           Dead_leaves_001, Ground_Dirt_007, Dirt_006, Ground_Dirt_008,
    //           Pebbles_005, Pebbles_006, Canyon_Rock_001
    // shore:    Mud_001, Ground_Wet_002, Ground_Wet_003, Mud_Rocks_001,
    //           Ground_Wet_Pebbles_001, Pebbles_005, Sand_007, Sand_002
    // rock:     Rough_rock_021, Rough_rock_006, Rough_rock_018,
    //           Rough_rock_001, Rock_Moss_001, Ground_Wet_Rocks_001,
    //           Canyon_Rock_001
    // Stone paths stay in the material table but are no longer classified by
    // the Land Brush.
    const uint32_t sources[kSceneMixerCount][2] = {
        {3u, 8u}, // grassMixSand
        {3u, 9u}, // grassMixSnow
        {7u, 3u}, // rockMixGrass
        {7u, 9u}, // rockMixSnow
        {7u, 8u}, // rockMixSand
        // Ground seams.
        {3u, 63u}, {63u, 64u}, {64u, 65u}, {65u, 22u},
        {22u, 69u}, {69u, 68u}, {68u, 67u}, {67u, 2u},
        {2u, 1u}, {1u, 66u}, {66u, 21u}, {21u, 49u},
        {70u, 71u}, {71u, 73u}, {73u, 48u}, {48u, 72u},
        {72u, 49u}, {49u, 50u}, {50u, 15u}, {49u, 8u},
        {8u, 10u}, {77u, 15u},
        // Rock seams.
        {7u, 17u}, {17u, 24u}, {24u, 25u}, {25u, 74u},
        {74u, 47u}, {47u, 15u},
    };
    for (uint32_t i = 0; i < kSceneMixerCount; ++i) {
        SceneMixerDesc d;
        d.target = firstTarget + i;
        d.primary = sources[i][0];
        d.secondary = sources[i][1];
        mixers.push_back(d);
    }
    return mixers;
}

std::array<uint64_t, 2> sceneGrassBrushMask() {
    // The table is fixed at bring-up; cache the mask so per-chunk/per-frame
    // callers do not rebuild the vectors.
    static const std::array<uint64_t, 2> mask = [] {
        // Vegetation-bearing palette in LandBrush.glsl order. Keep in sync
        // with the LAND_GROUND_* / LAND_ROCK_* constants there. Grass,
        // ground-grass, forest-floor, dirt and leaf litter carry the dense
        // tufts; rock and sand are included so their Material Group rules
        // (sparse moss / dry grass) can place the occasional plant instead of
        // leaving those families completely bare. Mud, wet ground, pebbles and
        // stone paths still stay out.
        static constexpr uint32_t kBiomeMaterials[] = {
            3u,  // Grass_001
            63u, // Grass_003
            64u, // Grass_004
            65u, // Grass_005
            22u, // Ground_Grass_001
            69u, // Ground_Forest_003
            68u, // Ground_Forest_002
            67u, // Forest_Floor_004
            2u,  // Dead_leaves_001
            1u,  // Ground_Dirt_007
            21u, // Ground_Dirt_008
            // Sparse material-driven vegetation (density comes from the
            // group rules, not from the mask).
            7u,  // Rough_rock_021
            17u, // Rough_rock_006
            24u, // Rough_rock_018
            25u, // Rough_rock_001
            74u, // Rock_Moss_001
            8u,  // Sand_007
            10u, // Sand_002
        };
        constexpr uint32_t kMaskBits = 128;
        std::array<uint64_t, 2> bits{};
        auto set = [&](uint32_t material) {
            if (material >= kMaskBits) return;
            bits[material / 64] |= uint64_t{1} << (material % 64);
        };
        auto has = [&](uint32_t material) {
            return material < kMaskBits &&
                   ((bits[material / 64] >> (material % 64)) & uint64_t{1}) != 0ull;
        };
        for (uint32_t material : kBiomeMaterials) set(material);
        // Every generated mix of two grass biomes is a biome seam; those
        // layers seed the same blades. The older sand/snow/rock transitions
        // have a non-grass source and stay out of the mask.
        for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
            if (mixer.primary >= kMaskBits || mixer.secondary >= kMaskBits) continue;
            if (has(mixer.primary) && has(mixer.secondary)) set(mixer.target);
        }
        return bits;
    }();
    return mask;
}

std::vector<MaterialProperties> sceneMaterialProperties(size_t materialCount,
                                                       size_t patternMaterialBase) {
    std::vector<MaterialProperties> materials(materialCount, MaterialProperties{});

    // Table-driven overrides: every entry shares the same mapping/invert
    // defaults and only the listed values differ. Kept index-identical
    // to MyApp::setupTextures (this is the same table the GPU upload uses).
    struct MaterialInit {
        uint32_t index;
        float tessLevel;
        float tessMinLevel;
        float tessMaxLevel;
        float tessHeightScale;
        float reflectionStrength;
    };
    static constexpr MaterialInit kMaterialInits[] = {
        {  0u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        {  5u, 5.0f, 2.0f, 16.0f,  2.0f, 0.8f },
        {  6u, 1.0f, 1.0f,  1.0f,  0.0f, 1.0f },
        {  7u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 12u, 6.0f, 2.0f, 16.0f, 32.0f, 0.3f },
        { 14u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        { 15u, 5.0f, 2.0f, 16.0f,  8.0f, 0.0f },
        { 16u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 17u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 18u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 20u, 5.0f, 2.0f, 16.0f, 32.0f, 0.0f },
        { 24u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
        { 25u, 2.0f, 2.0f, 16.0f,  8.0f, 0.2f },
    };
    for (const MaterialInit& mi : kMaterialInits) {
        if (mi.index >= materials.size()) continue;
        MaterialProperties& mat = materials[mi.index];
        mat.mappingMode = true;
        mat.tessLevel = mi.tessLevel;
        mat.tessMinLevel = mi.tessMinLevel;
        mat.tessMaxLevel = mi.tessMaxLevel;
        mat.tessHeightScale = mi.tessHeightScale;
        mat.invertHeight = true;
        mat.reflectionStrength = mi.reflectionStrength;
    }
    // GPU-only secondary SDF patterns for the swept directional sphere test
    // objects. The primary SDF and its material index are stored in the octree;
    // these scale patterns are re-evaluated by the raymarcher every frame.
    // The block is skipped for export tables that do not allocate the app-only
    // video/pattern materials (patternMaterialBase == 0).
    if (patternMaterialBase > 0) {
        auto setPattern = [&](size_t offset, int type, const char* label) {
            const size_t index = patternMaterialBase + offset;
            if (index >= materials.size()) return;
            MaterialProperties& mat = materials[index];
            mat.displacementPattern = type;
            // Pattern 4 is the live animated 3D cell field: cells are solid,
            // the borders are carved gaps.
            mat.voronoiGeometric = (type == 4);
            // Catalogue examples demonstrate the secondary SDF as an
            // intersection against the primary swept-sphere SDF. Voronoi uses a
            // wider border gap so the carved cell gaps read clearly.
            mat.displacementPatternOperation = SecondarySdfOperation::Intersection;
            mat.displacementPatternDisplacement =
                (type == secondary_sdf::kVoronoi) ? 8.0f : 4.0f;
            mat.displacementPatternRepeat = 48.0f;
            mat.displacementSegmentTime = 0.0f;
            mat.displacementSegmentVelocity = glm::vec3(0.0f, 48.0f, 0.0f);
            mat.displacementSegmentIntensity = 1.0f;
            mat.displacementPatternRadius = 16.0f;
            mat.displacementPatternHeight = 36.0f;
            mat.displacementPatternTopRadius = type == secondary_sdf::kCone ? 0.0f : 16.0f;
            mat.displacementPatternVariation = 0.15f;
            mat.displacementPatternAxis = glm::vec3(0.0f, 1.0f, 0.0f);
            mat.displacementPatternAxisMode = 0;
            mat.displacementPatternCaps = true;
            mat.displacementStrength = 1.0f;
            mat.mappingMode = true;
            mat.textureIndex = 6; // neutral linoleum: pattern relief is readable
            mat.reflectionStrength = 0.05f;
            std::cout << "[SceneMaterialTable] material " << index
                      << " secondary SDF: " << label
                      << " (intersection)" << std::endl;
        };
        setPattern( 0u, secondary_sdf::kTriangles, "triangular scales");
        setPattern( 1u, secondary_sdf::kHexagons, "hexagonal scales");
        setPattern( 2u, secondary_sdf::kPerlin, "perlin noise");
        setPattern( 3u, secondary_sdf::kVoronoi, "voronoi cells");
        setPattern( 4u, secondary_sdf::kTetrahedron, "tetrahedron");
        setPattern( 5u, secondary_sdf::kCube, "cube");
        setPattern( 6u, secondary_sdf::kOctahedron, "octahedron");
        setPattern( 7u, secondary_sdf::kDodecahedron, "dodecahedron");
        setPattern( 8u, secondary_sdf::kIcosahedron, "icosahedron");
        setPattern( 9u, secondary_sdf::kSphere, "sphere");
        setPattern(10u, secondary_sdf::kCone, "cone");
        setPattern(11u, secondary_sdf::kCylinder, "cylinder");
        setPattern(12u, secondary_sdf::kStarIcosahedron,
                   "stellated icosahedron");
    }

    // Grass/foliage biome layers receive the weather/season foliage tint in
    // addition to their authored texture. Mark the two grass sources and the
    // grass-grass biome seam so SolidSurface can blend the tint by material
    // weight (the tree foliage uses Grass_001 as well).
    for (uint32_t index : {3u, 22u}) {
        if (index < materials.size()) materials[index].kind = MaterialKind::Foliage;
    }
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= materials.size()) continue;
        const bool primaryGrass = (mixer.primary == 3u || mixer.primary == 22u);
        const bool secondaryGrass = (mixer.secondary == 3u || mixer.secondary == 22u);
        if (primaryGrass && secondaryGrass) {
            materials[mixer.target].kind = MaterialKind::Foliage;
        }
    }

    // The rock biome seam layers must displace like the rock sources they
    // blend, otherwise the tessellation/bump detail drops out exactly at the
    // biome boundaries. Derive their layer indices from the mixer table so a
    // future texture import cannot desynchronise them.
    constexpr uint64_t kRockMask = (uint64_t{1} << 7) | (uint64_t{1} << 17) |
                                   (uint64_t{1} << 24) | (uint64_t{1} << 25);
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= materials.size()) continue;
        if (mixer.primary >= 64 || mixer.secondary >= 64) continue;
        const bool primaryRock = ((kRockMask >> mixer.primary) & 1ull) != 0ull;
        const bool secondaryRock = ((kRockMask >> mixer.secondary) & 1ull) != 0ull;
        if (!primaryRock || !secondaryRock) continue;
        MaterialProperties& mat = materials[mixer.target];
        mat.mappingMode = true;
        mat.tessLevel = 2.0f;
        mat.tessMinLevel = 2.0f;
        mat.tessMaxLevel = 16.0f;
        mat.tessHeightScale = 8.0f;
        mat.invertHeight = true;
        mat.reflectionStrength = 0.2f;
    }
    return materials;
}
