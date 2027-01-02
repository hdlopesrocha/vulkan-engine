#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

#include "src/world/civilizations/ArchitecturalMaterialMapping.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRecipe.hpp"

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
        case ArchitecturalMaterialRole::Brick: return "brick";
        case ArchitecturalMaterialRole::Marble: return "marble";
        case ArchitecturalMaterialRole::Cork: return "cork";
        case ArchitecturalMaterialRole::CorrugatedIron: return "corrugated-iron";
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
    return architecturalMaterialRecipe(role).base;
}

void architecturalMaterialHsv(ArchitecturalMaterialRole role, float& h, float& s,
                              float& v) {
    const auto& hsv = architecturalMaterialRecipe(role).hsv;
    h = hsv.x;
    s = hsv.y;
    v = hsv.z;
}

ArchitecturalMaterialRole architecturalMaterialRoleForHistorical(
    const std::string& id, bool whitewashed, bool volcanic) {
    return architecturalMaterialMappingForHistorical(id, whitewashed, volcanic).role;
}
