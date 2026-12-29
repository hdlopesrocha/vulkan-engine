#pragma once

#include <cstdint>

// Vertical forest/ecosystem structure role. Profiles use this to describe
// where a species contributes to vertical structure; the ecosystem field uses
// it to estimate canopy, understory and forest-floor coverage without
// per-instance global simulation.
enum class EcosystemStructuralLayer : std::uint8_t {
    Emergent = 0,
    Canopy,
    SubCanopy,
    Understory,
    Shrub,
    Ground,
    ForestFloor,
    Count
};

inline constexpr std::size_t kEcosystemStructuralLayerCount =
    static_cast<std::size_t>(EcosystemStructuralLayer::Count);

inline const char* ecosystemStructuralLayerName(
    EcosystemStructuralLayer layer) {
    switch (layer) {
        case EcosystemStructuralLayer::Emergent: return "Emergent";
        case EcosystemStructuralLayer::Canopy: return "Canopy";
        case EcosystemStructuralLayer::SubCanopy: return "Sub-canopy";
        case EcosystemStructuralLayer::Understory: return "Understory";
        case EcosystemStructuralLayer::Shrub: return "Shrub";
        case EcosystemStructuralLayer::Ground: return "Ground";
        case EcosystemStructuralLayer::ForestFloor: return "Forest Floor";
        default: return "?";
    }
}
