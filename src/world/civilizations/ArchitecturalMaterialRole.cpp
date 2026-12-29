#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

const char* architecturalMaterialRoleName(ArchitecturalMaterialRole role) {
    switch (role) {
        case ArchitecturalMaterialRole::StoneWall: return "stone-wall";
        case ArchitecturalMaterialRole::Whitewash: return "whitewash";
        case ArchitecturalMaterialRole::Plaster: return "plaster";
        case ArchitecturalMaterialRole::AdobeEarth: return "adobe-earth";
        case ArchitecturalMaterialRole::RoofTile: return "roof-tile";
        case ArchitecturalMaterialRole::RoofSlate: return "roof-slate";
        case ArchitecturalMaterialRole::Thatch: return "thatch";
        case ArchitecturalMaterialRole::Timber: return "timber";
        case ArchitecturalMaterialRole::TimberFloor: return "timber-floor";
        case ArchitecturalMaterialRole::Paving: return "paving";
        case ArchitecturalMaterialRole::StoneTrim: return "stone-trim";
        case ArchitecturalMaterialRole::Glass: return "glass";
        case ArchitecturalMaterialRole::Metal: return "metal";
        case ArchitecturalMaterialRole::Azulejo: return "azulejo";
        case ArchitecturalMaterialRole::DarkStone: return "dark-stone";
        case ArchitecturalMaterialRole::ModernConcrete: return "modern-concrete";
        case ArchitecturalMaterialRole::Hedge: return "hedge";
        case ArchitecturalMaterialRole::Lawn: return "lawn";
        case ArchitecturalMaterialRole::Water: return "water";
        case ArchitecturalMaterialRole::FlowerBed: return "flower-bed";
        default: return "unknown";
    }
}

ArchitecturalMaterialRole architecturalMaterialRoleFromName(const std::string& name) {
    for (int i = 0; i < static_cast<int>(ArchitecturalMaterialRole::Count); ++i) {
        const auto role = static_cast<ArchitecturalMaterialRole>(i);
        if (name == architecturalMaterialRoleName(role)) return role;
    }
    return ArchitecturalMaterialRole::StoneWall;
}

int architecturalMaterialBase(ArchitecturalMaterialRole role) {
    // Stable indices in assets/materials/scene.vktextures (never reorder).
    switch (role) {
        case ArchitecturalMaterialRole::StoneWall: return 0;      // Wall_Stone_010
        case ArchitecturalMaterialRole::Whitewash: return 90;     // Wall_Plaster_001
        case ArchitecturalMaterialRole::Plaster: return 93;       // Plaster_001
        case ArchitecturalMaterialRole::AdobeEarth: return 91;    // Plaster_Rough_001
        case ArchitecturalMaterialRole::RoofTile: return 36;      // Roof_Tiles_Terracotta_003
        case ArchitecturalMaterialRole::RoofSlate: return 103;    // Stone_Tiles_004
        case ArchitecturalMaterialRole::Thatch: return 3;         // Grass_001 (dry straw tint)
        case ArchitecturalMaterialRole::Timber: return 32;        // Wood_015
        case ArchitecturalMaterialRole::TimberFloor: return 53;   // Wood_Planks_009
        case ArchitecturalMaterialRole::Paving: return 58;        // Portuguese_Floor_001
        case ArchitecturalMaterialRole::StoneTrim: return 89;     // Wall_Stone_027
        case ArchitecturalMaterialRole::Glass: return 0;          // tinted procedural stone/glass approximation
        case ArchitecturalMaterialRole::Metal: return 97;         // Metal_Plate_011
        case ArchitecturalMaterialRole::Azulejo: return 107;      // Tiles_Azulejos_004
        case ArchitecturalMaterialRole::DarkStone: return 101;    // Wall_Stone_031
        case ArchitecturalMaterialRole::ModernConcrete: return 12;// Concrete_Blocks_013
        case ArchitecturalMaterialRole::Hedge: return 3;          // Grass_001 (green hedge)
        case ArchitecturalMaterialRole::Lawn: return 22;          // Ground_Grass_001
        case ArchitecturalMaterialRole::Water: return 0;          // dark-blue tinted water
        case ArchitecturalMaterialRole::FlowerBed: return 3;      // Grass_001 (planted bed)
        default: return 0;
    }
}

void architecturalMaterialHsv(ArchitecturalMaterialRole role, float& h, float& s,
                              float& v) {
    h = 0.0f; s = 0.5f; v = 0.5f;
    switch (role) {
        case ArchitecturalMaterialRole::StoneWall: h = 0.09f; s = 0.18f; v = 0.55f; break;
        case ArchitecturalMaterialRole::Whitewash: h = 0.12f; s = 0.05f; v = 0.92f; break;
        case ArchitecturalMaterialRole::Plaster: h = 0.11f; s = 0.22f; v = 0.78f; break;
        case ArchitecturalMaterialRole::AdobeEarth: h = 0.07f; s = 0.42f; v = 0.66f; break;
        case ArchitecturalMaterialRole::RoofTile: h = 0.04f; s = 0.62f; v = 0.55f; break;
        case ArchitecturalMaterialRole::RoofSlate: h = 0.62f; s = 0.18f; v = 0.32f; break;
        case ArchitecturalMaterialRole::Thatch: h = 0.12f; s = 0.45f; v = 0.62f; break;
        case ArchitecturalMaterialRole::Timber: h = 0.08f; s = 0.52f; v = 0.38f; break;
        case ArchitecturalMaterialRole::TimberFloor: h = 0.07f; s = 0.42f; v = 0.42f; break;
        case ArchitecturalMaterialRole::Paving: h = 0.09f; s = 0.25f; v = 0.48f; break;
        case ArchitecturalMaterialRole::StoneTrim: h = 0.10f; s = 0.12f; v = 0.48f; break;
        case ArchitecturalMaterialRole::Glass: h = 0.55f; s = 0.18f; v = 0.62f; break;
        case ArchitecturalMaterialRole::Metal: h = 0.60f; s = 0.10f; v = 0.28f; break;
        case ArchitecturalMaterialRole::Azulejo: h = 0.58f; s = 0.55f; v = 0.72f; break;
        case ArchitecturalMaterialRole::DarkStone: h = 0.08f; s = 0.14f; v = 0.34f; break;
        case ArchitecturalMaterialRole::ModernConcrete: h = 0.10f; s = 0.05f; v = 0.62f; break;
        case ArchitecturalMaterialRole::Hedge: h = 0.30f; s = 0.55f; v = 0.28f; break;
        case ArchitecturalMaterialRole::Lawn: h = 0.30f; s = 0.48f; v = 0.38f; break;
        case ArchitecturalMaterialRole::Water: h = 0.57f; s = 0.65f; v = 0.42f; break;
        case ArchitecturalMaterialRole::FlowerBed: h = 0.08f; s = 0.42f; v = 0.36f; break;
        default: break;
    }
}

ArchitecturalMaterialRole architecturalMaterialRoleForHistorical(
    const std::string& id, bool whitewashed, bool volcanic) {
    if (id == "granite" || id == "limestone" || id == "sandstone" || id == "schist")
        return whitewashed ? ArchitecturalMaterialRole::Whitewash
                           : ArchitecturalMaterialRole::StoneWall;
    if (id == "basalt-volcanic") return ArchitecturalMaterialRole::DarkStone;
    if (id == "brick") return whitewashed ? ArchitecturalMaterialRole::Plaster
                                           : ArchitecturalMaterialRole::StoneWall;
    if (id == "adobe" || id == "rammed-earth") return whitewashed
                                                        ? ArchitecturalMaterialRole::Whitewash
                                                        : ArchitecturalMaterialRole::AdobeEarth;
    if (id == "lime-plaster") return ArchitecturalMaterialRole::Whitewash;
    if (id == "terracotta-tile") return ArchitecturalMaterialRole::RoofTile;
    if (id == "slate") return ArchitecturalMaterialRole::RoofSlate;
    if (id == "thatch") return ArchitecturalMaterialRole::Thatch;
    if (id == "timber") return ArchitecturalMaterialRole::Timber;
    if (id == "azulejo") return ArchitecturalMaterialRole::Azulejo;
    if (id == "glass") return ArchitecturalMaterialRole::Glass;
    if (id == "reinforced-concrete") return ArchitecturalMaterialRole::ModernConcrete;
    if (id == "wrought-iron" || id == "steel") return ArchitecturalMaterialRole::Metal;
    return volcanic ? ArchitecturalMaterialRole::DarkStone
                    : ArchitecturalMaterialRole::StoneWall;
}
