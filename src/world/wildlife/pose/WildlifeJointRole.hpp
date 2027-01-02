#pragma once

#include <cstdint>

// Stable semantic joint roles for the bounded Task 04 pose hierarchy. Limb
// joints additionally carry wildlifeLimbPairId/limbPair/segment/side so every
// joint has a stable semantic identity without allocating strings.
enum class WildlifeJointRole : std::uint8_t {
    Root = 0,
    Torso,
    Neck,
    Head,
    Muzzle,
    Jaw,
    Beak,
    Eye,
    Ear,
    Antenna,
    Tusk,
    Antler,
    Horn,
    Limb,
    Foot,
    Tail,
    Wing,
    WingFeather,
    Spine,
    InsectHead,
    InsectThorax,
    InsectAbdomen,
    Count
};

inline const char* wildlifeJointRoleName(WildlifeJointRole role) {
    switch (role) {
        case WildlifeJointRole::Root: return "root";
        case WildlifeJointRole::Torso: return "torso";
        case WildlifeJointRole::Neck: return "neck";
        case WildlifeJointRole::Head: return "head";
        case WildlifeJointRole::Muzzle: return "muzzle";
        case WildlifeJointRole::Jaw: return "jaw";
        case WildlifeJointRole::Beak: return "beak";
        case WildlifeJointRole::Eye: return "eye";
        case WildlifeJointRole::Ear: return "ear";
        case WildlifeJointRole::Antenna: return "antenna";
        case WildlifeJointRole::Tusk: return "tusk";
        case WildlifeJointRole::Antler: return "antler";
        case WildlifeJointRole::Horn: return "horn";
        case WildlifeJointRole::Limb: return "limb";
        case WildlifeJointRole::Foot: return "foot";
        case WildlifeJointRole::Tail: return "tail";
        case WildlifeJointRole::Wing: return "wing";
        case WildlifeJointRole::WingFeather: return "wing_feather";
        case WildlifeJointRole::Spine: return "spine";
        case WildlifeJointRole::InsectHead: return "insect_head";
        case WildlifeJointRole::InsectThorax: return "insect_thorax";
        case WildlifeJointRole::InsectAbdomen: return "insect_abdomen";
        default: return "?";
    }
}
