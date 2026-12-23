#include "src/core/character/CharacterVisualizationMode.hpp"

#include <cstring>

namespace {

constexpr uint32_t kSurfaceMask =
    anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
    anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
    anatomicalLayerBit(AnatomicalLayer::Eye) |
    anatomicalLayerBit(AnatomicalLayer::TeethGums) |
    anatomicalLayerBit(AnatomicalLayer::Nails) |
    anatomicalLayerBit(AnatomicalLayer::HairClothing);

constexpr uint32_t kFacialMask =
    anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
    anatomicalLayerBit(AnatomicalLayer::SkinDermis) |
    anatomicalLayerBit(AnatomicalLayer::FacialFatCartilage) |
    anatomicalLayerBit(AnatomicalLayer::Eye) |
    anatomicalLayerBit(AnatomicalLayer::TeethGums) |
    anatomicalLayerBit(AnatomicalLayer::Nails);

constexpr uint32_t kExtremityMask = kSurfaceMask |
    anatomicalLayerBit(AnatomicalLayer::Muscle) |
    anatomicalLayerBit(AnatomicalLayer::Tendon) |
    anatomicalLayerBit(AnatomicalLayer::Bone) |
    anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);

}  // namespace

const char* characterVisualizationModeKey(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete: return "complete";
        case CharacterVisualizationMode::Skeleton: return "skeleton";
        case CharacterVisualizationMode::Muscles: return "muscles";
        case CharacterVisualizationMode::Tendons: return "tendons";
        case CharacterVisualizationMode::Fascia: return "fascia";
        case CharacterVisualizationMode::Fat: return "fat";
        case CharacterVisualizationMode::Skin: return "skin";
        case CharacterVisualizationMode::Facial: return "facial";
        case CharacterVisualizationMode::Hand: return "hand";
        case CharacterVisualizationMode::Foot: return "foot";
        case CharacterVisualizationMode::Sdf: return "sdf";
        case CharacterVisualizationMode::SdfNormals: return "sdf-normals";
        case CharacterVisualizationMode::Octree: return "octree";
        case CharacterVisualizationMode::Lod: return "lod";
        case CharacterVisualizationMode::JointDeformation:
            return "joint-deformation";
        case CharacterVisualizationMode::Count: break;
    }
    return "unknown";
}

const char* characterVisualizationModeDisplayName(
    CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete: return "Complete";
        case CharacterVisualizationMode::Skeleton: return "Skeleton";
        case CharacterVisualizationMode::Muscles: return "Muscles";
        case CharacterVisualizationMode::Tendons: return "Tendons";
        case CharacterVisualizationMode::Fascia: return "Fascia / Ligaments";
        case CharacterVisualizationMode::Fat: return "Fat Distribution";
        case CharacterVisualizationMode::Skin: return "Skin";
        case CharacterVisualizationMode::Facial: return "Facial Anatomy";
        case CharacterVisualizationMode::Hand: return "Hand Anatomy";
        case CharacterVisualizationMode::Foot: return "Foot Anatomy";
        case CharacterVisualizationMode::Sdf: return "SDF Field";
        case CharacterVisualizationMode::SdfNormals: return "SDF Normals";
        case CharacterVisualizationMode::Octree: return "Octree Integration";
        case CharacterVisualizationMode::Lod: return "LOD";
        case CharacterVisualizationMode::JointDeformation:
            return "Joint Deformation";
        case CharacterVisualizationMode::Count: break;
    }
    return "Unknown";
}

bool characterVisualizationModeFromKey(const char* key,
                                       CharacterVisualizationMode& out) {
    if (!key) return false;
    for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
        const auto mode = static_cast<CharacterVisualizationMode>(i);
        if (std::strcmp(key, characterVisualizationModeKey(mode)) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}

uint32_t characterVisualizationLayerMask(CharacterVisualizationMode mode) {
    switch (mode) {
        case CharacterVisualizationMode::Complete:
        case CharacterVisualizationMode::Sdf:
        case CharacterVisualizationMode::SdfNormals:
        case CharacterVisualizationMode::Octree:
        case CharacterVisualizationMode::Lod:
            return kSurfaceMask;
        case CharacterVisualizationMode::Skeleton:
            return anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::Muscles:
            return anatomicalLayerBit(AnatomicalLayer::Muscle);
        case CharacterVisualizationMode::Tendons:
            return anatomicalLayerBit(AnatomicalLayer::Tendon);
        case CharacterVisualizationMode::Fascia:
            return anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
        case CharacterVisualizationMode::Fat:
            return anatomicalLayerBit(AnatomicalLayer::SubcutaneousFat) |
                   anatomicalLayerBit(AnatomicalLayer::VisceralFat) |
                   anatomicalLayerBit(AnatomicalLayer::FacialFatCartilage);
        case CharacterVisualizationMode::Skin:
            return anatomicalLayerBit(AnatomicalLayer::SkinEpidermis) |
                   anatomicalLayerBit(AnatomicalLayer::SkinDermis);
        case CharacterVisualizationMode::Facial:
            return kFacialMask;
        case CharacterVisualizationMode::Hand:
        case CharacterVisualizationMode::Foot:
            return kExtremityMask;
        case CharacterVisualizationMode::JointDeformation:
            return kSurfaceMask |
                   anatomicalLayerBit(AnatomicalLayer::Muscle) |
                   anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::Bone);
        case CharacterVisualizationMode::Count: break;
    }
    return kSurfaceMask;
}
