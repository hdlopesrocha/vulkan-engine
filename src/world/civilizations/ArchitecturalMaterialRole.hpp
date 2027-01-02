#pragma once

#include <string>

// Semantic material roles used by procedural architectural components.
// Each role maps to an existing engine procedural texture base (0..112) and
// default HSV tint; historical material IDs from src/world/history are
// mapped to roles by ArchitecturalMaterialRole helpers.
enum class ArchitecturalMaterialRole {
    StoneWall = 0,
    Whitewash,
    Plaster,
    AdobeEarth,
    RoofTile,
    RoofSlate,
    Thatch,
    Timber,
    TimberFloor,
    Paving,
    StoneTrim,
    Glass,
    Metal,
    Azulejo,
    DarkStone,
    ModernConcrete,
    Hedge,
    Lawn,
    Water,
    FlowerBed,
    Brick,
    Marble,
    Cork,
    CorrugatedIron,
    Count
};

const char* architecturalMaterialRoleName(ArchitecturalMaterialRole role);
ArchitecturalMaterialRole architecturalMaterialRoleFromName(const std::string& name);
int architecturalMaterialBase(ArchitecturalMaterialRole role);
void architecturalMaterialHsv(ArchitecturalMaterialRole role, float& h, float& s, float& v);
ArchitecturalMaterialRole architecturalMaterialRoleForHistorical(
    const std::string& historicalMaterialId, bool whitewashed, bool volcanic);
