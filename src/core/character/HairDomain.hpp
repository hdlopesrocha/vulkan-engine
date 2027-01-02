#pragma once

#include <cstddef>
#include <cstdint>

#include "src/core/character/CharacterRegion.hpp"

// Hair-region partition used for authoring and regional density/length/
// pigmentation. It is a refinement over the existing stable CharacterRegion /
// SkinAppendageCatalogue mapping, not a parallel anatomical region system:
// every domain maps to one or more existing CharacterRegion ids and existing
// appendage ids (scalp/beard/brow/lash/trunk/limb entries). Stable values and
// canonical ordering are append-only.
enum class HairDomain : uint32_t {
    ScalpFrontal = 0,
    ScalpTemporal,
    ScalpVertex,
    ScalpCrown,
    ScalpOccipital,
    Sideburns,
    Eyebrows,
    Eyelashes,
    Moustache,
    Chin,
    Jaw,
    Cheeks,
    Chest,
    Abdomen,
    Back,
    UpperArms,
    Forearms,
    Legs,
    DorsalHands,
    DorsalFeet,
    Count
};

inline constexpr size_t kHairDomainCount =
    static_cast<size_t>(HairDomain::Count);
inline constexpr uint64_t kAllHairDomainsMask =
    (uint64_t{1} << kHairDomainCount) - uint64_t{1};

const char* hairDomainKey(HairDomain domain);
const char* hairDomainDisplayName(HairDomain domain);
bool hairDomainFromKey(const char* key, HairDomain& out);

// Primary existing anatomical region for the domain (used for attribution and
// docs; paired limbs resolve to the left-region id with right derived by
// characterRegionIsLeft mirroring).
CharacterRegion hairDomainPrimaryRegion(HairDomain domain);
bool hairDomainIsScalp(HairDomain domain);
bool hairDomainIsFacial(HairDomain domain);
bool hairDomainIsBody(HairDomain domain);
// Existing SDF generators own eyebrow and eyelash geometry; these domains
// carry pigmentation/material/readout parameters only and are never emitted as
// duplicate compact fibre strands.
bool hairDomainUsesExistingGeometry(HairDomain domain);
// Default anatomical terminalisation (0 vellus-like .. 1 terminal) authoring
// value, independent of individual seed and population statistics.
float hairDomainDefaultTerminalisation(HairDomain domain);
