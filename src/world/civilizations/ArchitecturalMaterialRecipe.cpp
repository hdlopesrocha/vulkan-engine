#include "src/world/civilizations/ArchitecturalMaterialRecipe.hpp"

#include <set>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"

namespace {

std::vector<ArchitecturalMaterialRecipe> buildRecipes() {
    using Role = ArchitecturalMaterialRole;
    const auto make = [](Role role, const char* name, int base,
                         const char* baseName, const char* family,
                         const char* category, glm::vec3 hsv,
                         const char* limitation = "") {
        ArchitecturalMaterialRecipe r;
        r.role = role;
        r.name = name;
        r.base = base;
        r.baseMaterialName = baseName;
        r.family = family;
        r.category = category;
        r.procedural = true;
        r.isPlaceholderBase = false;
        r.hsv = hsv;
        r.rendererLimitation = limitation;
        return r;
    };
    return {
        make(Role::StoneWall, "stone-wall", 0, "Wall_Stone_010", "Masonry",
             "stone", {0.09f, 0.18f, 0.55f}),
        make(Role::Whitewash, "whitewash", 90, "Wall_Plaster_001", "Coating",
             "whitewash", {0.12f, 0.05f, 0.92f}),
        make(Role::Plaster, "plaster", 93, "Plaster_001", "Coating",
             "plaster", {0.11f, 0.22f, 0.78f}),
        make(Role::AdobeEarth, "adobe-earth", 91, "Plaster_Rough_001", "Coating",
             "earth", {0.07f, 0.42f, 0.66f}),
        make(Role::RoofTile, "roof-tile", 36, "Roof_Tiles_Terracotta_003",
             "Tile / Roof / Ceramic", "roof-tile", {0.04f, 0.62f, 0.55f}),
        make(Role::RoofSlate, "roof-slate", 103, "Stone_Tiles_004", "Masonry",
             "roof-slate", {0.62f, 0.18f, 0.32f}),
        make(Role::Thatch, "thatch", 64, "Grass_004", "Grass", "thatch",
             {0.12f, 0.45f, 0.62f},
             "No dedicated straw/reed procedural material exists in the 113 "
             "source bases; dry-grass base Grass_004 with a straw HSV pigment "
             "is used instead of lush grass or generic stone."),
        make(Role::Timber, "timber", 32, "Wood_015", "Wood", "timber",
             {0.08f, 0.52f, 0.38f}),
        make(Role::TimberFloor, "timber-floor", 53, "Wood_Planks_009", "Wood",
             "timber", {0.07f, 0.42f, 0.42f}),
        make(Role::Paving, "paving", 58, "Portuguese_Floor_001", "Masonry",
             "paving", {0.09f, 0.25f, 0.48f}),
        make(Role::StoneTrim, "stone-trim", 89, "Wall_Stone_027", "Masonry",
             "stone", {0.10f, 0.12f, 0.48f}),
        make(Role::Glass, "glass", 16, "Sapphire_001", "Organic / Crystal",
             "glass", {0.55f, 0.18f, 0.62f},
             "Sapphire crystalline base is the closest existing glazing-like "
             "source material; source bases 0..112 carry no glass "
             "surfaceOpacity, and architectural plans stamp into the opaque "
             "octree layer, so this is glossy blue crystal rather than "
             "physically transparent glazing."),
        make(Role::Metal, "metal", 97, "Metal_Plate_011", "Metal / Tech",
             "metal", {0.60f, 0.10f, 0.28f}),
        make(Role::Azulejo, "azulejo", 107, "Tiles_Azulejos_004",
             "Tile / Roof / Ceramic", "azulejo", {0.58f, 0.55f, 0.72f}),
        make(Role::DarkStone, "dark-stone", 101, "Wall_Stone_031", "Masonry",
             "stone", {0.08f, 0.14f, 0.34f}),
        make(Role::ModernConcrete, "modern-concrete", 12, "Concrete_Blocks_013",
             "Masonry", "concrete", {0.10f, 0.05f, 0.62f}),
        make(Role::Hedge, "hedge", 3, "Grass_001", "Grass", "hedge",
             {0.30f, 0.55f, 0.28f},
             "Clipped hedge is represented by the dense green-grass source "
             "base with a dark green HSV pigment; no dedicated foliage/hedge "
             "shader exists in the architectural path."),
        make(Role::Lawn, "lawn", 22, "Ground_Grass_001", "Grass", "grass",
             {0.30f, 0.48f, 0.38f}),
        make(Role::Water, "water", 71, "Ground_Wet_002", "Ground", "water",
             {0.57f, 0.65f, 0.42f},
             "No water material exists in source bases 0..112. Ground_Wet_002 "
             "is a wet-ground profile with standing-water response and a "
             "blue HSV pigment; it is not the dedicated transparent water "
             "renderer/layer, which requires a separate water root and is not "
             "stamped by ModelDocument into the opaque architectural layer."),
        make(Role::FlowerBed, "flower-bed", 82, "Abstract_Organic_004",
             "Organic / Crystal", "flower-bed", {0.08f, 0.42f, 0.36f},
             "No flower/petal source material exists outside the reserved "
             "stadium profile range; bright organic cellular base "
             "Abstract_Organic_004 with a warm pigment is used for planted "
             "flower beds."),
        make(Role::Brick, "brick", 57, "Pavement_Brick_001", "Masonry",
             "brick", {0.04f, 0.55f, 0.62f},
             "Brick uses a basket-weave brick masonry source base; no separate "
             "bond-pattern parameter is authored in `.vkmodel` yet."),
        make(Role::Marble, "marble", 17, "Rough_rock_006", "Rock", "stone",
             {0.10f, 0.05f, 0.95f},
             "No source texture base currently binds the procedural rock "
             "Marble subtype (rock subtype 10); pale rock base Rough_rock_006 "
             "with a low-saturation, high-value pigment approximates polished "
             "marble."),
        make(Role::Cork, "cork", 29, "Bark_006", "Bark", "organic",
             {0.08f, 0.35f, 0.75f},
             "No dedicated cork-sheet source base is bound (bark subtype 5 "
             "Cork Bark has no texture layer); fissured bark base Bark_006 "
             "with a warm tan pigment approximates cork."),
        make(Role::CorrugatedIron, "corrugated-iron", 5, "Metal_Pattern_008",
             "Metal / Tech", "metal", {0.60f, 0.10f, 0.48f},
             "Patterned-metal base Metal_Pattern_008 approximates corrugated "
             "sheet; no corrugation profile parameter exists in the source "
             "catalogue."),
    };
}

}  // namespace

bool ArchitecturalMaterialRecipe::valid() const {
    if (role == ArchitecturalMaterialRole::Count ||
        static_cast<int>(role) < 0) {
        return false;
    }
    if (name.empty() || baseMaterialName.empty() || family.empty() ||
        category.empty()) {
        return false;
    }
    if (!procedural) return false;
    if (base < 0 || base >= static_cast<int>(kProceduralTextureBaseCount)) {
        return false;
    }
    if (hsv.x < 0.0f || hsv.x > 1.0f || hsv.y < 0.0f || hsv.y > 1.0f ||
        hsv.z < 0.0f || hsv.z > 1.0f) {
        return false;
    }
    return true;
}

geojson::Value ArchitecturalMaterialRecipe::toJson() const {
    geojson::Value o;
    o.type = geojson::Value::Type::Object;
    auto str = [](const std::string& s) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = s;
        return v;
    };
    auto num = [](double n) {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = n;
        return v;
    };
    auto set = [&](const char* key, geojson::Value v) {
        o.object.push_back({key, std::move(v)});
    };
    set("role", str(name));
    set("base", num(static_cast<double>(base)));
    set("baseMaterialName", str(baseMaterialName));
    set("family", str(family));
    set("category", str(category));
    geojson::Value proc;
    proc.type = geojson::Value::Type::Bool;
    proc.boolean = procedural;
    set("procedural", std::move(proc));
    geojson::Value hsvArr;
    hsvArr.type = geojson::Value::Type::Array;
    for (int i = 0; i < 3; ++i) {
        geojson::Value n;
        n.type = geojson::Value::Type::Number;
        n.number = hsv[i];
        hsvArr.array.push_back(std::move(n));
    }
    set("hsv", std::move(hsvArr));
    if (!rendererLimitation.empty())
        set("rendererLimitation", str(rendererLimitation));
    return o;
}

const std::vector<ArchitecturalMaterialRecipe>& architecturalMaterialRecipes() {
    static const std::vector<ArchitecturalMaterialRecipe> recipes = buildRecipes();
    return recipes;
}

const ArchitecturalMaterialRecipe& architecturalMaterialRecipe(
    ArchitecturalMaterialRole role) {
    const auto& recipes = architecturalMaterialRecipes();
    for (const auto& r : recipes)
        if (r.role == role) return r;
    return recipes.front();
}

bool architecturalMaterialValidateRecipe(const ArchitecturalMaterialRecipe& recipe,
                                         std::string* error) {
    if (!recipe.valid()) {
        if (error) *error = std::string("invalid recipe for material role '") +
                            architecturalMaterialRoleName(recipe.role) + "'";
        return false;
    }
    const auto& canonical = architecturalMaterialRecipe(recipe.role);
    if (canonical.base != recipe.base ||
        canonical.baseMaterialName != recipe.baseMaterialName) {
        if (error) *error = "recipe base does not match canonical role recipe";
        return false;
    }
    return true;
}

bool architecturalMaterialValidateAll(std::string* error) {
    const auto& recipes = architecturalMaterialRecipes();
    const int expected = static_cast<int>(ArchitecturalMaterialRole::Count);
    if (static_cast<int>(recipes.size()) != expected) {
        if (error) *error = "material recipe count does not match role count";
        return false;
    }
    std::set<int> bases;
    std::set<int> roles;
    for (const auto& r : recipes) {
        if (!r.valid()) {
            if (error) *error = "invalid material recipe '" + r.name + "'";
            return false;
        }
        if (!roles.insert(static_cast<int>(r.role)).second) {
            if (error) *error = "duplicate material recipe role '" + r.name + "'";
            return false;
        }
        if (!bases.insert(r.base).second) {
            if (error) *error = "duplicate material base for role '" + r.name + "'";
            return false;
        }
    }
    return true;
}
