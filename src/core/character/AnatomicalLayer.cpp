#include "src/core/character/AnatomicalLayer.hpp"

#include <cstring>

const char* anatomicalLayerKey(AnatomicalLayer layer) {
    switch (layer) {
        case AnatomicalLayer::Bone: return "layer.bone";
        case AnatomicalLayer::Muscle: return "layer.muscle";
        case AnatomicalLayer::Tendon: return "layer.tendon";
        case AnatomicalLayer::FasciaSuperficial:
            return "layer.fascia.superficial";
        case AnatomicalLayer::FasciaDeep: return "layer.fascia.deep";
        case AnatomicalLayer::LigamentCapsule:
            return "layer.ligament.capsule";
        case AnatomicalLayer::SubcutaneousFat:
            return "layer.fat.subcutaneous";
        case AnatomicalLayer::VisceralFat: return "layer.fat.visceral";
        case AnatomicalLayer::SkinEpidermis: return "layer.skin.epidermis";
        case AnatomicalLayer::SkinDermis: return "layer.skin.dermis";
        case AnatomicalLayer::FacialFatCartilage:
            return "layer.facial.fat_cartilage";
        case AnatomicalLayer::Eye: return "layer.eye";
        case AnatomicalLayer::TeethGums: return "layer.teeth_gums";
        case AnatomicalLayer::Nails: return "layer.nails";
        case AnatomicalLayer::HairClothing: return "layer.hair_clothing";
        case AnatomicalLayer::Count: break;
    }
    return "layer.unknown";
}

const char* anatomicalLayerDisplayName(AnatomicalLayer layer) {
    switch (layer) {
        case AnatomicalLayer::Bone: return "Bone";
        case AnatomicalLayer::Muscle: return "Muscle";
        case AnatomicalLayer::Tendon: return "Tendon";
        case AnatomicalLayer::FasciaSuperficial: return "Superficial Fascia";
        case AnatomicalLayer::FasciaDeep: return "Deep Fascia";
        case AnatomicalLayer::LigamentCapsule: return "Ligament / Capsule";
        case AnatomicalLayer::SubcutaneousFat: return "Subcutaneous Fat";
        case AnatomicalLayer::VisceralFat: return "Visceral Fat";
        case AnatomicalLayer::SkinEpidermis: return "Skin Epidermis";
        case AnatomicalLayer::SkinDermis: return "Skin Dermis";
        case AnatomicalLayer::FacialFatCartilage:
            return "Facial Fat / Cartilage";
        case AnatomicalLayer::Eye: return "Eye";
        case AnatomicalLayer::TeethGums: return "Teeth / Gums";
        case AnatomicalLayer::Nails: return "Nails";
        case AnatomicalLayer::HairClothing: return "Hair / Clothing";
        case AnatomicalLayer::Count: break;
    }
    return "Unknown";
}

bool anatomicalLayerFromKey(const char* key, AnatomicalLayer& out) {
    if (!key) return false;
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        const auto layer = static_cast<AnatomicalLayer>(i);
        if (std::strcmp(key, anatomicalLayerKey(layer)) == 0) {
            out = layer;
            return true;
        }
    }
    return false;
}
