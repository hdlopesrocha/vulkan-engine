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
        case AnatomicalLayer::Brain: return "layer.brain";
        case AnatomicalLayer::DentalEnamel: return "layer.dental.enamel";
        case AnatomicalLayer::DentalDentin: return "layer.dental.dentin";
        case AnatomicalLayer::DentalPulp: return "layer.dental.pulp";
        case AnatomicalLayer::DentalCementum: return "layer.dental.cementum";
        case AnatomicalLayer::DentalLigament: return "layer.dental.ligament";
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
        case AnatomicalLayer::Brain: return "Brain";
        case AnatomicalLayer::DentalEnamel: return "Dental Enamel";
        case AnatomicalLayer::DentalDentin: return "Dental Dentin";
        case AnatomicalLayer::DentalPulp: return "Dental Pulp";
        case AnatomicalLayer::DentalCementum: return "Dental Cementum";
        case AnatomicalLayer::DentalLigament: return "Periodontal Ligament";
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
