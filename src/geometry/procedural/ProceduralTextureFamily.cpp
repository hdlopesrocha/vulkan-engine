#include "src/geometry/procedural/ProceduralTextureFamily.hpp"

#include <array>

namespace {

using Family = ProceduralTextureFamily;

struct SubtypeTable {
    std::array<const char*, 16> names{};
    uint32_t count = 0;
};

const std::array<SubtypeTable, kProceduralTextureFamilyCount>& subtypeTables() {
    static const std::array<SubtypeTable, kProceduralTextureFamilyCount> tables = {
        SubtypeTable{{{"Soil", "Dirt", "Forest Floor", "Leaf Litter",
                       "Wet Ground", "Snow", "Mossy Ground", "Peat",
                       "Compacted Soil", "Loose Soil", "Sandy Soil",
                       "Stony Soil", "Organic Debris", "Roots", "Ice",
                       "Frozen Ice"}}, 16},
        SubtypeTable{{{"Lush Grass", "Dry Grass", "Short Turf", "Tall Grass",
                       "Forest Grass", "Wet Grass", "Root-bound Turf"}}, 7},
        SubtypeTable{{{"Stratified Rock", "Granite", "Basalt Columns",
                       "Layered Sandstone", "Slate", "Pitted Limestone",
                       "Canyon Strata", "Mossy Rock", "Wet Rock",
                       "Chipped Boulder", "Marble", "Weathered Rock",
                       "Eroded Rock", "Cracked Rock", "Embedded Pebbles",
                       "Mossy Limestone"}}, 16},
        SubtypeTable{{{"Dune Ripples", "Fine Sand", "Coarse Beach",
                       "Wet Tidal Sand", "Pebbled Sand", "Desert Sand",
                       "Stony Sand", "Fine Sediment", "Wet Rippled Sand"}}, 9},
        SubtypeTable{{{"Wet Smooth Mud", "Dry Cracked Mud", "Rocky Mud",
                       "Clay", "Slurry", "Compacted Mud", "Loose Mud",
                       "Deep Cracked Mud", "Organic Mud"}}, 9},
        SubtypeTable{{{"Rounded Pebbles", "Angular Gravel", "Wet Pebbles",
                       "Mixed Cobble", "Fine Gravel", "Stony Sediment",
                       "Wet Gravel", "Loose Stones"}}, 8},
        SubtypeTable{{{"Running Bond Brick", "Herringbone Brick",
                       "Basket Weave Brick", "Stacked Stone Block",
                       "Rubble Stone", "Cobblestone", "Flagstone",
                       "Concrete Block", "Portuguese Wave Paving",
                       "Brick Pavers", "Hex Concrete Pavers",
                       "Rough Concrete", "Cracked Concrete", "Mortar",
                       "Worn Brick", "Weathered Brick"}}, 16},
        SubtypeTable{{{"Square Tile", "Terracotta Floor", "Curved Roof Tile",
                       "Flat Roof Tile", "Japanese Roof Tile",
                       "Wood Roof Shingle", "Blue Azulejo",
                       "Patterned Azulejo", "Hex Tile", "Octagon Tile",
                       "Glazed Quarry Tile", "Terracotta Wall Tile",
                       "Patchwork Tile", "Glazed Ceramic", "Worn Ceramic"}}, 15},
        SubtypeTable{{{"Horizontal Planks", "Vertical Planks", "Parquet",
                       "Weathered Wood", "Polished Wood", "Rough Timber",
                       "Wood Shingles", "Raw Wood Grain",
                       "Hex Wood Tiles", "Smooth Wood", "Mossy Wood",
                       "Lichen Wood", "Weathered Roots"}}, 13},
        SubtypeTable{{{"Furrowed Bark", "Ridged Bark", "Smooth Bark",
                       "Peeling Bark", "Pine Plate Bark", "Cork Bark",
                       "Grey Weathered Bark", "Mossy Bark", "Lichen Bark",
                       "Root Bark"}}, 10},
        SubtypeTable{{{"Brushed Metal", "Patterned Metal", "Riveted Plates",
                       "Metal Panels", "Greeble Tech", "Sci-Fi Armor",
                       "Sci-Fi Floor", "Sci-Fi Wall", "Diamond Plate",
                       "Rusted Steel", "Plastic Mesh", "Painted Metal",
                       "Corroded Metal", "Worn Metal"}}, 14},
        SubtypeTable{{{"Smooth Plaster", "Rough Stucco", "Cracked Plaster",
                       "Asphalt", "Linoleum", "Terrazzo Floor",
                       "Painted Concrete", "Pavement Stone", "Concrete",
                       "Rough Concrete", "Cracked Concrete", "Mortar",
                       "Worn Paint"}}, 13},
        SubtypeTable{{{"Swirling Abstract", "Cellular Abstract",
                       "Wavy Abstract", "Flesh", "Lava Crust",
                       "Sapphire Crystal", "Crystal Metal", "Marble Vein",
                       "Plaid Abstract", "Concentric Rings"}}, 10},
    };
    return tables;
}

}  // namespace

uint32_t proceduralTextureSubtypeCount(ProceduralTextureFamily family) {
    const uint32_t index = static_cast<uint32_t>(family);
    if (index >= kProceduralTextureFamilyCount) return 0u;
    return subtypeTables()[index].count;
}

const char* proceduralTextureSubtypeName(ProceduralTextureFamily family,
                                         uint32_t subtype) {
    const uint32_t index = static_cast<uint32_t>(family);
    if (index >= kProceduralTextureFamilyCount) return "Unknown";
    const SubtypeTable& table = subtypeTables()[index];
    if (subtype >= table.count) return "Unknown";
    return table.names[subtype];
}
