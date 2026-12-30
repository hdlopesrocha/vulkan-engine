#include "src/geometry/character/CharacterMaterialStyle.hpp"

#include <cstring>

const char* characterMaterialStyleKey(CharacterMaterialStyle style) {
    switch (style) {
        case CharacterMaterialStyle::Skin: return "style.skin";
        case CharacterMaterialStyle::Shirt: return "style.shirt";
        case CharacterMaterialStyle::Pants: return "style.pants";
        case CharacterMaterialStyle::Shoes: return "style.shoes";
        case CharacterMaterialStyle::Hair: return "style.hair";
        case CharacterMaterialStyle::Eye: return "style.eye";
        case CharacterMaterialStyle::Bone: return "style.bone";
        case CharacterMaterialStyle::Muscle: return "style.muscle";
        case CharacterMaterialStyle::Tendon: return "style.tendon";
        case CharacterMaterialStyle::Fascia: return "style.fascia";
        case CharacterMaterialStyle::Fat: return "style.fat";
        case CharacterMaterialStyle::VisceralFat: return "style.fat.visceral";
        case CharacterMaterialStyle::Teeth: return "style.teeth";
        case CharacterMaterialStyle::Gums: return "style.gums";
        case CharacterMaterialStyle::Nail: return "style.nail";
        case CharacterMaterialStyle::Cartilage: return "style.cartilage";
        case CharacterMaterialStyle::EyeSclera: return "style.eye.sclera";
        case CharacterMaterialStyle::EyeIris: return "style.eye.iris";
        case CharacterMaterialStyle::EyePupil: return "style.eye.pupil";
        case CharacterMaterialStyle::SkinEpidermis:
            return "style.skin.epidermis";
        case CharacterMaterialStyle::SkinDermis: return "style.skin.dermis";
        case CharacterMaterialStyle::Mucosa: return "style.mucosa";
        case CharacterMaterialStyle::Tongue: return "style.tongue";
        case CharacterMaterialStyle::Ligament: return "style.ligament";
        case CharacterMaterialStyle::EyeCornea: return "style.eye.cornea";
        case CharacterMaterialStyle::Eyelash: return "style.eyelash";
        case CharacterMaterialStyle::LipVermilion:
            return "style.lip.vermilion";
        case CharacterMaterialStyle::Brain: return "style.brain";
        case CharacterMaterialStyle::DentalEnamel: return "style.dental.enamel";
        case CharacterMaterialStyle::DentalDentin: return "style.dental.dentin";
        case CharacterMaterialStyle::DentalPulp: return "style.dental.pulp";
        case CharacterMaterialStyle::DentalCementum: return "style.dental.cementum";
        case CharacterMaterialStyle::PeriodontalLigament:
            return "style.dental.ligament";
        case CharacterMaterialStyle::AlveolarBone: return "style.bone.alveolar";
        case CharacterMaterialStyle::NucleusPulposus:
            return "style.disc.nucleus";
        case CharacterMaterialStyle::Count: break;
    }
    return "style.unknown";
}

const char* characterMaterialStyleDisplayName(CharacterMaterialStyle style) {
    switch (style) {
        case CharacterMaterialStyle::Skin: return "Skin";
        case CharacterMaterialStyle::Shirt: return "Shirt";
        case CharacterMaterialStyle::Pants: return "Pants";
        case CharacterMaterialStyle::Shoes: return "Shoes";
        case CharacterMaterialStyle::Hair: return "Hair";
        case CharacterMaterialStyle::Eye: return "Eye";
        case CharacterMaterialStyle::Bone: return "Bone";
        case CharacterMaterialStyle::Muscle: return "Muscle";
        case CharacterMaterialStyle::Tendon: return "Tendon";
        case CharacterMaterialStyle::Fascia: return "Fascia";
        case CharacterMaterialStyle::Fat: return "Subcutaneous Fat";
        case CharacterMaterialStyle::VisceralFat: return "Visceral Fat";
        case CharacterMaterialStyle::Teeth: return "Teeth";
        case CharacterMaterialStyle::Gums: return "Gums";
        case CharacterMaterialStyle::Nail: return "Nail";
        case CharacterMaterialStyle::Cartilage: return "Cartilage";
        case CharacterMaterialStyle::EyeSclera: return "Eye Sclera";
        case CharacterMaterialStyle::EyeIris: return "Eye Iris";
        case CharacterMaterialStyle::EyePupil: return "Eye Pupil";
        case CharacterMaterialStyle::SkinEpidermis: return "Skin Epidermis";
        case CharacterMaterialStyle::SkinDermis: return "Skin Dermis";
        case CharacterMaterialStyle::Mucosa: return "Mucosa";
        case CharacterMaterialStyle::Tongue: return "Tongue";
        case CharacterMaterialStyle::Ligament: return "Ligament";
        case CharacterMaterialStyle::EyeCornea: return "Eye Cornea";
        case CharacterMaterialStyle::Eyelash: return "Eyelash";
        case CharacterMaterialStyle::LipVermilion: return "Lip Vermilion";
        case CharacterMaterialStyle::Brain: return "Brain";
        case CharacterMaterialStyle::DentalEnamel: return "Dental Enamel";
        case CharacterMaterialStyle::DentalDentin: return "Dental Dentin";
        case CharacterMaterialStyle::DentalPulp: return "Dental Pulp";
        case CharacterMaterialStyle::DentalCementum: return "Dental Cementum";
        case CharacterMaterialStyle::PeriodontalLigament:
            return "Periodontal Ligament";
        case CharacterMaterialStyle::AlveolarBone: return "Alveolar Bone";
        case CharacterMaterialStyle::NucleusPulposus:
            return "Nucleus Pulposus";
        case CharacterMaterialStyle::Count: break;
    }
    return "Unknown";
}

bool characterMaterialStyleFromKey(const char* key,
                                   CharacterMaterialStyle& out) {
    if (!key) return false;
    for (size_t i = 0; i < kCharacterMaterialStyleCount; ++i) {
        const auto style = static_cast<CharacterMaterialStyle>(i);
        if (std::strcmp(key, characterMaterialStyleKey(style)) == 0) {
            out = style;
            return true;
        }
    }
    return false;
}

CharacterMaterialStyle characterMaterialStyleForLayer(
    AnatomicalLayer layer) {
    switch (layer) {
        case AnatomicalLayer::Bone: return CharacterMaterialStyle::Bone;
        case AnatomicalLayer::Muscle: return CharacterMaterialStyle::Muscle;
        case AnatomicalLayer::Tendon: return CharacterMaterialStyle::Tendon;
        case AnatomicalLayer::FasciaSuperficial:
        case AnatomicalLayer::FasciaDeep:
            return CharacterMaterialStyle::Fascia;
        case AnatomicalLayer::LigamentCapsule:
            return CharacterMaterialStyle::Ligament;
        case AnatomicalLayer::VisceralFat:
            return CharacterMaterialStyle::VisceralFat;
        case AnatomicalLayer::SkinEpidermis:
            return CharacterMaterialStyle::SkinEpidermis;
        case AnatomicalLayer::SkinDermis:
        case AnatomicalLayer::SkinDermisPapillary:
        case AnatomicalLayer::SkinDermisReticular:
        case AnatomicalLayer::SkinAppendage:
            return CharacterMaterialStyle::SkinDermis;
        case AnatomicalLayer::SubcutaneousFat:
        case AnatomicalLayer::DeepSubcutaneousFat:
            return CharacterMaterialStyle::Fat;
        case AnatomicalLayer::AdiposeSeptum:
            return CharacterMaterialStyle::Fascia;
        case AnatomicalLayer::EpidermisBasale:
        case AnatomicalLayer::EpidermisSpinosum:
        case AnatomicalLayer::EpidermisGranulosum:
        case AnatomicalLayer::EpidermisLucidum:
        case AnatomicalLayer::EpidermisCorneum:
            return CharacterMaterialStyle::SkinEpidermis;
        case AnatomicalLayer::FacialFatCartilage:
            return CharacterMaterialStyle::Fat;
        case AnatomicalLayer::Eye: return CharacterMaterialStyle::EyeIris;
        case AnatomicalLayer::TeethGums: return CharacterMaterialStyle::Teeth;
        case AnatomicalLayer::Nails: return CharacterMaterialStyle::Nail;
        case AnatomicalLayer::HairClothing: return CharacterMaterialStyle::Hair;
        case AnatomicalLayer::Brain: return CharacterMaterialStyle::Brain;
        case AnatomicalLayer::DentalEnamel:
            return CharacterMaterialStyle::DentalEnamel;
        case AnatomicalLayer::DentalDentin:
            return CharacterMaterialStyle::DentalDentin;
        case AnatomicalLayer::DentalPulp:
            return CharacterMaterialStyle::DentalPulp;
        case AnatomicalLayer::DentalCementum:
            return CharacterMaterialStyle::DentalCementum;
        case AnatomicalLayer::DentalLigament:
            return CharacterMaterialStyle::PeriodontalLigament;
        case AnatomicalLayer::Count: break;
    }
    return CharacterMaterialStyle::Skin;
}
