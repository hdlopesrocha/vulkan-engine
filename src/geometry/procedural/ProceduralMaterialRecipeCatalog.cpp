#include "src/geometry/procedural/ProceduralMaterialRecipeCatalog.hpp"

#include <array>
#include <string>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"

namespace {

std::string sanitizeName(const char* text) {
    std::string out;
    for (const char* p = text; p && *p; ++p) {
        const char c = *p;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
            (c >= '0' && c <= '9'))
            out.push_back(c);
        else if (!out.empty() && out.back() != '_')
            out.push_back('_');
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

const char* categoryFolder(ProceduralTextureFamily family, uint32_t subtype) {
    switch (family) {
        case ProceduralTextureFamily::Ground:
            if (subtype == 5 || subtype == 14 || subtype == 15)
                return "snow_ice";
            return "ground";
        case ProceduralTextureFamily::Grass: return "grass";
        case ProceduralTextureFamily::Rock: return "rock";
        case ProceduralTextureFamily::Sand: return "sand";
        case ProceduralTextureFamily::Mud: return "mud";
        case ProceduralTextureFamily::Gravel: return "gravel";
        case ProceduralTextureFamily::Masonry: return "masonry";
        case ProceduralTextureFamily::Tile: return "tile";
        case ProceduralTextureFamily::Wood: return "wood";
        case ProceduralTextureFamily::Bark: return "bark";
        case ProceduralTextureFamily::Metal: return "metal";
        case ProceduralTextureFamily::Coating: return "coating";
        case ProceduralTextureFamily::Organic: return "organic";
        default: return "ground";
    }
}

uint32_t oldSubtypeCount(ProceduralTextureFamily family) {
    switch (family) {
        case ProceduralTextureFamily::Ground: return 8u;
        case ProceduralTextureFamily::Grass: return 5u;
        case ProceduralTextureFamily::Rock: return 10u;
        case ProceduralTextureFamily::Sand: return 5u;
        case ProceduralTextureFamily::Mud: return 5u;
        case ProceduralTextureFamily::Gravel: return 5u;
        case ProceduralTextureFamily::Masonry: return 11u;
        case ProceduralTextureFamily::Tile: return 13u;
        case ProceduralTextureFamily::Wood: return 9u;
        case ProceduralTextureFamily::Bark: return 7u;
        case ProceduralTextureFamily::Metal: return 11u;
        case ProceduralTextureFamily::Coating: return 9u;
        case ProceduralTextureFamily::Organic: return 10u;
        default: return 0u;
    }
}

std::vector<ProceduralMaterialRecipe> buildRecipes() {
    std::vector<ProceduralMaterialRecipe> out;
    // 1. All expanded subtype materials (each has its own categorized GLSL
    //    file and is rendered through proc3Evaluate*Category -> Recipe.glsl).
    for (uint32_t fi = 0; fi < kProceduralTextureFamilyCount; ++fi) {
        const auto family = static_cast<ProceduralTextureFamily>(fi);
        const uint32_t oldCount = oldSubtypeCount(family);
        const uint32_t count = proceduralTextureSubtypeCount(family);
        for (uint32_t sub = oldCount; sub < count; ++sub) {
            const char* subtypeName = proceduralTextureSubtypeName(family, sub);
            ProceduralMaterialRecipe r;
            r.category = categoryFolder(family, sub);
            const std::string clean = sanitizeName(subtypeName);
            r.id = std::string("new_") + r.category + "_" + clean;
            r.name = subtypeName;
            r.family = family;
            r.subtype = sub;
            r.baseProfile = 0;
            r.shaderFile = std::string("shaders/includes/procedural/materials/") +
                           r.category + "/" + clean + ".glsl";
            r.newSubtype = true;
            r.description = std::string("Expanded ") + r.category +
                            " recipe: " + subtypeName +
                            " (dedicated subtype recipe, geometry + shading).";
            out.push_back(std::move(r));
        }
    }
    // 2. Representative existing catalogue profiles for the requested
    //    categories (no new files: each profile already owns its base file).
    const struct {
        const char* id;
        const char* name;
        uint32_t base;
        const char* description;
    } existing[] = {
        {"soil_dark_compacted", "Dark Compacted Soil", 1, "Dark organic-rich compacted soil with fine clod structure."},
        {"soil_dry_loose", "Dry Loose Soil", 66, "Dry loose soil with porous crumbly breakup."},
        {"soil_sandy", "Sandy Loam", 21, "Sandy soil blend with anisotropic grain ripples."},
        {"soil_stony", "Stony Ground", 49, "Stony soil with embedded rounded pebbles."},
        {"mud_wet_cracked", "Wet Cracked Mud", 70, "Wet desiccation-cracked mud with puddles."},
        {"mud_dry_cracked", "Dry Cracked Mud", 48, "Dry rocky mud with deep crack network."},
        {"mud_clay", "Wet Clay", 70, "Smooth clay with glossy sheen."},
        {"rock_granite", "Granite", 17, "Coarse crystalline granite with embedded mineral grains."},
        {"rock_limestone", "Pitted Limestone", 24, "Porous pitted limestone with weathering."},
        {"rock_sandstone_layered", "Layered Sandstone", 15, "Horizontally stratified sandstone."},
        {"rock_basalt_columns", "Basalt Columns", 17, "Dark fractured basalt-style rock."},
        {"rock_slate", "Slate", 24, "Thin platy slate with fine strata."},
        {"rock_marble", "Marble", 17, "Metamorphic marble with folded veins."},
        {"rock_weathered", "Weathered Rock", 7, "Rounded weathered rock with mossy patches."},
        {"rock_eroded_cracked", "Eroded Cracked Rock", 25, "Eroded fractured rock with chips."},
        {"rock_wet", "Wet Rock", 47, "Wet dark rock with water film."},
        {"rock_mossy", "Mossy Rock", 74, "Rough rock with moss growth in crevices."},
        {"rock_embedded_pebbles", "Pebble Conglomerate", 24, "Rock with embedded rounded pebbles."},
        {"bark_furrowed", "Furrowed Bark", 11, "Deep vertical bark ridges and furrows."},
        {"bark_ridged", "Ridged Bark", 26, "Ridged bark with peeling layers."},
        {"bark_smooth", "Smooth Bark", 27, "Smooth young bark with shallow ridges."},
        {"bark_mossy", "Mossy Bark", 26, "Bark with moss-filled crevices."},
        {"bark_lichen", "Lichen Bark", 30, "Weathered bark with crustose lichen."},
        {"bark_roots", "Root Bark", 27, "Thicker root bark ridges."},
        {"wood_rough", "Rough Wood", 38, "Rough raw wood grain with fibre breakup."},
        {"wood_smooth", "Smooth Planks", 54, "Smooth horizontal wood planks with fine grain."},
        {"wood_weathered", "Weathered Wood", 32, "Grey weathered wood with cracks."},
        {"wood_mossy", "Mossy Wood", 54, "Damp weathered wood with moss."},
        {"wood_lichen", "Lichen Wood", 53, "Weathered wood with lichen patches."},
        {"wood_roots", "Weathered Roots", 55, "Twisted root growth pattern."},
        {"grass_lush", "Lush Grass", 3, "Dense green grass tufts over soil."},
        {"grass_dry", "Dry Grass", 63, "Dry yellow grass tufts."},
        {"leaves_fallen", "Fallen Leaves", 2, "Flattened dead leaf litter cards."},
        {"forest_floor", "Forest Floor", 67, "Leaf litter, humus and twig debris."},
        {"sand_fine", "Fine Sand", 8, "Fine rippled sand."},
        {"sand_coarse", "Coarse Beach Sand", 10, "Coarse beach sand with grains."},
        {"sand_wet", "Wet Tidal Sand", 8, "Wet rippled tidal sand."},
        {"sand_desert", "Desert Sand", 8, "Wind-rippled desert sand."},
        {"sediment_fine", "Fine Sediment", 8, "Low-amplitude fine sediment bed."},
        {"gravel_pebbles", "Rounded Pebbles", 49, "Rounded river pebbles in a union field."},
        {"gravel_stony", "Stony Sediment", 50, "Mixed stony sediment."},
        {"gravel_wet", "Wet Gravel", 72, "Wet gravel with water-filled gaps."},
        {"snow_fresh", "Fresh Snow", 9, "Soft fresh snow drift crust."},
        {"snow_compacted", "Compacted Snow", 9, "Wind-compacted snow surface."},
        {"snow_dirty", "Dirty Snow", 9, "Grey dirty snow with debris."},
        {"snow_wet", "Wet Snow", 9, "Melting wet snow with sheen."},
        {"concrete_rough", "Rough Concrete", 92, "Rough cast concrete with pores."},
        {"concrete_cracked", "Cracked Plaster", 93, "Coating surface with a crack network and recessed pores."},
        {"masonry_bricks", "Weathered Brick", 0, "Brick masonry with mortar joints."},
        {"masonry_mortar", "Mortar", 0, "Fine granular mortar surface."},
        {"ceramic_glazed", "Glazed Ceramic", 44, "Glossy glazed ceramic tile."},
        {"metal_painted", "Painted Metal Plates", 97, "Metal plate panels with painted gloss and wear."},
        {"metal_corroded", "Patterned Metal", 5, "Patterned metal with recessed corrosion-like detail."},
        {"metal_rust", "Worn Armor Steel", 19, "Dark sci-fi armor steel with wear and pitting."},
        {"metal_worn", "Worn Metal", 99, "Edge-worn metal plates."},
        {"water_shallow_wet", "Shallow Wet Ground", 71, "Wet ground with shallow puddles."},
        {"water_deep_wet", "Saturated Wet Ground", 73, "Saturated ground with standing water."},
        {"water_ripples", "Wet Rippled Sand", 10, "Wet rippled sand with water film."},
        {"water_foam_wet", "Wet Pebbles", 72, "Wet pebbles with crevice water."},
        {"organic_lava_crust", "Lava Crust", 4, "Organic lava crust with glowing fissure accents."},
        {"organic_sapphire", "Sapphire Crystal", 16, "Faceted sapphire crystal with glossy highlights."},
        {"organic_crystal_metal", "Crystal Metal", 18, "Crystalline metal matrix with sharp facets."},
        {"organic_alien_flesh", "Alien Flesh", 87, "Wet organic flesh with cellular detail."},
        {"organic_abstract_rings", "Concentric Rings", 82, "Layered organic rings with terraced relief."},
    };
    for (const auto& e : existing) {
        ProceduralMaterialRecipe r;
        r.id = e.id;
        r.name = e.name;
        r.baseProfile = e.base;
        r.description = e.description;
        if (const ProceduralTextureInfo* info = proceduralTextureInfo(e.base)) {
            r.family = info->family;
            r.subtype = info->defaultSubtype;
            const char* subtypeName =
                proceduralTextureSubtypeName(info->family, info->defaultSubtype);
            r.category = categoryFolder(info->family, info->defaultSubtype);
            // Existing profile files use the exact catalogue material name
            // (including hyphens, e.g. Sci-fi_Armor_001.glsl); only expanded
            // subtype materials derive a sanitized identifier filename.
            r.shaderFile =
                std::string("shaders/includes/procedural/materials/") +
                r.category + "/" + info->name + ".glsl";
            (void)subtypeName;
        }
        r.newSubtype = false;
        out.push_back(std::move(r));
    }
    return out;
}

}  // namespace

const std::vector<ProceduralMaterialRecipe>& proceduralMaterialRecipes() {
    static const std::vector<ProceduralMaterialRecipe> recipes = buildRecipes();
    return recipes;
}

const ProceduralMaterialRecipe* findProceduralMaterialRecipe(
    std::string_view id) {
    for (const ProceduralMaterialRecipe& r : proceduralMaterialRecipes())
        if (r.id == id) return &r;
    return nullptr;
}

bool applyProceduralMaterialRecipe(uint32_t recipeIndex, uint32_t baseProfile,
                                   ProceduralTextureSettings& out) {
    const auto& recipes = proceduralMaterialRecipes();
    if (recipeIndex >= recipes.size()) return false;
    const ProceduralMaterialRecipe& r = recipes[recipeIndex];
    if (r.newSubtype) {
        applyProceduralTextureSubtypeDefaults(r.family, r.subtype, out);
        out.seed = 1337u + (baseProfile + 1u) * 7919u + recipeIndex * 101u;
    } else {
        resetProceduralTextureSettings(r.baseProfile, out);
        out.subtype = r.subtype;
    }
    return true;
}
