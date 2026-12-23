#pragma once

namespace tree {

// Standard Tree Lab validation viewpoints used by the comparison catalogue and
// the tree-lab-validation scene.
enum class TreeValidationCameraKind {
    Front = 0,
    Side,
    ThreeQuarter,
    TrunkCloseup,
    FoliageCloseup,
    RootCloseup,
    CrownSilhouette,
    Count
};

inline const char* treeValidationCameraKindName(TreeValidationCameraKind kind) {
    switch (kind) {
        case TreeValidationCameraKind::Front: return "Front";
        case TreeValidationCameraKind::Side: return "Side";
        case TreeValidationCameraKind::ThreeQuarter: return "Three-quarter";
        case TreeValidationCameraKind::TrunkCloseup: return "Trunk close-up";
        case TreeValidationCameraKind::FoliageCloseup: return "Foliage close-up";
        case TreeValidationCameraKind::RootCloseup: return "Root close-up";
        case TreeValidationCameraKind::CrownSilhouette: return "Crown silhouette";
        default: return "?";
    }
}

} // namespace tree
