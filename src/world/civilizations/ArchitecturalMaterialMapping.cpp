#include "src/world/civilizations/ArchitecturalMaterialMapping.hpp"

ArchitecturalMaterialMapping architecturalMaterialMappingForHistorical(
    const std::string& id, bool whitewashed, bool volcanic) {
    using Role = ArchitecturalMaterialRole;
    ArchitecturalMaterialMapping m;
    m.requestedId = id;
    auto set = [&](Role role, bool known, const std::string& reason,
                   const std::string& limitation = std::string()) {
        m.role = role;
        m.known = known;
        m.fallback = !known;
        m.reason = reason;
        m.limitation = limitation;
        return m;
    };
    if (id == "granite" || id == "limestone" || id == "sandstone" || id == "schist") {
        if (whitewashed)
            return set(Role::Whitewash, true,
                       "Whitewashed stone maps to the lime-wash role.");
        return set(Role::StoneWall, true,
                   "Stone masonry maps to stone-wall.");
    }
    if (id == "marble") {
        return set(Role::Marble, true,
                   "Marble maps to the explicit marble role.",
                   "No source texture binds the procedural Marble rock subtype; "
                   "pale Rough_rock_006 approximation.");
    }
    if (id == "basalt-volcanic") {
        return set(Role::DarkStone, true,
                   "Volcanic stone maps to dark-stone.");
    }
    if (id == "brick") {
        if (whitewashed)
            return set(Role::Plaster, true,
                       "Whitewashed brick maps to plaster/whitewash render.");
        return set(Role::Brick, true,
                   "Exposed brick maps to the explicit brick role.");
    }
    if (id == "adobe" || id == "rammed-earth") {
        if (whitewashed)
            return set(Role::Whitewash, true,
                       "Whitewashed earth wall maps to whitewash.");
        return set(Role::AdobeEarth, true,
                   "Earth wall maps to adobe-earth.");
    }
    if (id == "lime-plaster") {
        return set(Role::Whitewash, true,
                   "Lime plaster and whitewash map to whitewash.");
    }
    if (id == "terracotta-tile") {
        return set(Role::RoofTile, true, "Terracotta roof tile maps to roof-tile.");
    }
    if (id == "slate") {
        return set(Role::RoofSlate, true, "Slate maps to roof-slate.");
    }
    if (id == "thatch") {
        return set(Role::Thatch, true, "Thatch maps to the explicit thatch role.");
    }
    if (id == "timber") {
        return set(Role::Timber, true, "Timber maps to the explicit timber role.");
    }
    if (id == "cork") {
        return set(Role::Cork, true,
                   "Cork maps to the explicit cork role.",
                   "Fissured bark source base approximates cork sheeting.");
    }
    if (id == "azulejo") {
        return set(Role::Azulejo, true, "Azulejo maps to the azulejo tile role.");
    }
    if (id == "glass") {
        return set(Role::Glass, true,
                   "Glass maps to the explicit glass role.",
                   "Sapphire crystal base approximates glazing; no transparent "
                   "source base exists in 0..112.");
    }
    if (id == "glass-curtain-wall") {
        return set(Role::Glass, true,
                   "Glass curtain wall maps to Glass (glazing component) rather "
                   "than generic stone.",
                   "Curtain-wall framing/mullion system is not modelled; it is "
                   "represented by the Glass role until a curtain-wall "
                   "component/material recipe exists.");
    }
    if (id == "wrought-iron" || id == "steel") {
        return set(Role::Metal, true, "Iron/steel maps to the metal role.");
    }
    if (id == "corrugated-iron") {
        return set(Role::CorrugatedIron, true,
                   "Corrugated iron maps to the explicit corrugated-iron role.",
                   "Patterned-metal base approximates corrugation.");
    }
    if (id == "concrete") {
        return set(Role::ModernConcrete, true,
                   "Roman concrete maps to the shared concrete role.",
                   "Role name is modern-concrete; the concrete material base is "
                   "shared by Roman and modern concrete, differentiated by "
                   "historical style context.");
    }
    if (id == "reinforced-concrete") {
        return set(Role::ModernConcrete, true,
                   "Reinforced concrete maps to modern-concrete.");
    }
    return set(volcanic ? Role::DarkStone : Role::StoneWall, false,
               "Unknown historical material '" + id +
                   "'; controlled fallback to " +
                   (volcanic ? std::string("dark-stone") : std::string("stone-wall")) +
                   " (documented fallback, not a verified mapping).");
}

bool architecturalMaterialIsKnownHistorical(const std::string& historicalMaterialId) {
    const auto m = architecturalMaterialMappingForHistorical(
        historicalMaterialId, false, false);
    return m.known;
}
