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
        case CharacterMaterialStyle::LungParenchyma:
            return "style.lung.parenchyma";
        case CharacterMaterialStyle::Bronchus: return "style.airway.bronchus";
        case CharacterMaterialStyle::Bronchiole: return "style.airway.bronchiole";
        case CharacterMaterialStyle::Alveolus: return "style.lung.alveolus";
        case CharacterMaterialStyle::Pleura: return "style.lung.pleura";
        case CharacterMaterialStyle::Myocardium: return "style.heart.myocardium";
        case CharacterMaterialStyle::Endocardium: return "style.heart.endocardium";
        case CharacterMaterialStyle::Epicardium: return "style.heart.epicardium";
        case CharacterMaterialStyle::Pericardium: return "style.heart.pericardium";
        case CharacterMaterialStyle::HeartValve: return "style.heart.valve";
        case CharacterMaterialStyle::Conduction: return "style.heart.conduction";
        case CharacterMaterialStyle::CoronaryArtery:
            return "style.vessel.coronary.artery";
        case CharacterMaterialStyle::CoronaryVein:
            return "style.vessel.coronary.vein";
        case CharacterMaterialStyle::PulmonaryArtery:
            return "style.vessel.pulmonary.artery";
        case CharacterMaterialStyle::PulmonaryVein:
            return "style.vessel.pulmonary.vein";
        case CharacterMaterialStyle::SystemicArtery:
            return "style.vessel.systemic.artery";
        case CharacterMaterialStyle::SystemicVein:
            return "style.vessel.systemic.vein";
        case CharacterMaterialStyle::Capillary: return "style.vessel.capillary";
        case CharacterMaterialStyle::FlowMarker: return "style.flow.marker";
        case CharacterMaterialStyle::OralMucosa: return "style.digestive.oral.mucosa";
        case CharacterMaterialStyle::SalivaryGland:
            return "style.digestive.salivary.gland";
        case CharacterMaterialStyle::PharynxEsophagus:
            return "style.digestive.pharynx.esophagus";
        case CharacterMaterialStyle::StomachWall:
            return "style.digestive.stomach.wall";
        case CharacterMaterialStyle::StomachMucosa:
            return "style.digestive.stomach.mucosa";
        case CharacterMaterialStyle::IntestinalWall:
            return "style.digestive.intestinal.wall";
        case CharacterMaterialStyle::IntestinalMucosa:
            return "style.digestive.intestinal.mucosa";
        case CharacterMaterialStyle::Liver: return "style.digestive.liver";
        case CharacterMaterialStyle::BiliaryTree:
            return "style.digestive.biliary.tree";
        case CharacterMaterialStyle::Pancreas:
            return "style.digestive.pancreas";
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
        case CharacterMaterialStyle::LungParenchyma:
            return "Lung Parenchyma";
        case CharacterMaterialStyle::Bronchus: return "Bronchus";
        case CharacterMaterialStyle::Bronchiole: return "Bronchiole";
        case CharacterMaterialStyle::Alveolus: return "Alveolus";
        case CharacterMaterialStyle::Pleura: return "Pleura";
        case CharacterMaterialStyle::Myocardium: return "Myocardium";
        case CharacterMaterialStyle::Endocardium: return "Endocardium";
        case CharacterMaterialStyle::Epicardium: return "Epicardium";
        case CharacterMaterialStyle::Pericardium: return "Pericardium";
        case CharacterMaterialStyle::HeartValve: return "Heart Valve";
        case CharacterMaterialStyle::Conduction: return "Cardiac Conduction";
        case CharacterMaterialStyle::CoronaryArtery:
            return "Coronary Artery";
        case CharacterMaterialStyle::CoronaryVein: return "Coronary Vein";
        case CharacterMaterialStyle::PulmonaryArtery:
            return "Pulmonary Artery";
        case CharacterMaterialStyle::PulmonaryVein: return "Pulmonary Vein";
        case CharacterMaterialStyle::SystemicArtery:
            return "Systemic Artery";
        case CharacterMaterialStyle::SystemicVein: return "Systemic Vein";
        case CharacterMaterialStyle::Capillary: return "Capillary";
        case CharacterMaterialStyle::FlowMarker: return "Circulation Flow";
        case CharacterMaterialStyle::OralMucosa: return "Oral Mucosa";
        case CharacterMaterialStyle::SalivaryGland: return "Salivary Gland";
        case CharacterMaterialStyle::PharynxEsophagus:
            return "Pharynx / Oesophagus";
        case CharacterMaterialStyle::StomachWall: return "Stomach Wall";
        case CharacterMaterialStyle::StomachMucosa: return "Stomach Mucosa";
        case CharacterMaterialStyle::IntestinalWall: return "Intestinal Wall";
        case CharacterMaterialStyle::IntestinalMucosa: return "Intestinal Mucosa";
        case CharacterMaterialStyle::Liver: return "Liver";
        case CharacterMaterialStyle::BiliaryTree: return "Biliary Tree";
        case CharacterMaterialStyle::Pancreas: return "Pancreas";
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

CharacterMaterialStyle characterMaterialShaderStyle(CharacterMaterialStyle style) {
    switch (style) {
        case CharacterMaterialStyle::LungParenchyma:
        case CharacterMaterialStyle::Alveolus:
            return CharacterMaterialStyle::Brain;
        case CharacterMaterialStyle::Bronchus:
        case CharacterMaterialStyle::Bronchiole:
            return CharacterMaterialStyle::Tendon;
        case CharacterMaterialStyle::Pleura:
            return CharacterMaterialStyle::Cartilage;
        case CharacterMaterialStyle::Myocardium:
            return CharacterMaterialStyle::Muscle;
        case CharacterMaterialStyle::Endocardium:
        case CharacterMaterialStyle::CoronaryArtery:
        case CharacterMaterialStyle::PulmonaryVein:
        case CharacterMaterialStyle::SystemicArtery:
        case CharacterMaterialStyle::Capillary:
            return CharacterMaterialStyle::Gums;
        case CharacterMaterialStyle::Epicardium:
            return CharacterMaterialStyle::VisceralFat;
        case CharacterMaterialStyle::Pericardium:
            return CharacterMaterialStyle::Fascia;
        case CharacterMaterialStyle::HeartValve:
            return CharacterMaterialStyle::Teeth;
        case CharacterMaterialStyle::Conduction:
        case CharacterMaterialStyle::FlowMarker:
            return CharacterMaterialStyle::Fat;
        case CharacterMaterialStyle::CoronaryVein:
        case CharacterMaterialStyle::PulmonaryArtery:
        case CharacterMaterialStyle::SystemicVein:
            return CharacterMaterialStyle::Shirt;
        case CharacterMaterialStyle::OralMucosa:
        case CharacterMaterialStyle::StomachMucosa:
        case CharacterMaterialStyle::IntestinalMucosa:
            return CharacterMaterialStyle::Gums;
        case CharacterMaterialStyle::SalivaryGland:
        case CharacterMaterialStyle::Pancreas:
            return CharacterMaterialStyle::VisceralFat;
        case CharacterMaterialStyle::PharynxEsophagus:
        case CharacterMaterialStyle::StomachWall:
        case CharacterMaterialStyle::IntestinalWall:
            return CharacterMaterialStyle::Muscle;
        case CharacterMaterialStyle::Liver:
            return CharacterMaterialStyle::LipVermilion;
        case CharacterMaterialStyle::BiliaryTree:
            return CharacterMaterialStyle::Fat;
        default:
            return style;
    }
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
        case AnatomicalLayer::TracheaBronchi:
            return CharacterMaterialStyle::Bronchus;
        case AnatomicalLayer::Bronchioles:
            return CharacterMaterialStyle::Bronchiole;
        case AnatomicalLayer::Alveoli:
            return CharacterMaterialStyle::Alveolus;
        case AnatomicalLayer::LungParenchyma:
            return CharacterMaterialStyle::LungParenchyma;
        case AnatomicalLayer::Pleura:
            return CharacterMaterialStyle::Pleura;
        case AnatomicalLayer::HeartMyocardium:
            return CharacterMaterialStyle::Myocardium;
        case AnatomicalLayer::HeartEndocardium:
            return CharacterMaterialStyle::Endocardium;
        case AnatomicalLayer::HeartEpicardium:
            return CharacterMaterialStyle::Epicardium;
        case AnatomicalLayer::Pericardium:
            return CharacterMaterialStyle::Pericardium;
        case AnatomicalLayer::HeartValve:
            return CharacterMaterialStyle::HeartValve;
        case AnatomicalLayer::HeartConduction:
            return CharacterMaterialStyle::Conduction;
        case AnatomicalLayer::CoronaryArtery:
            return CharacterMaterialStyle::CoronaryArtery;
        case AnatomicalLayer::CoronaryVein:
            return CharacterMaterialStyle::CoronaryVein;
        case AnatomicalLayer::PulmonaryArtery:
            return CharacterMaterialStyle::PulmonaryArtery;
        case AnatomicalLayer::PulmonaryVein:
            return CharacterMaterialStyle::PulmonaryVein;
        case AnatomicalLayer::SystemicArtery:
            return CharacterMaterialStyle::SystemicArtery;
        case AnatomicalLayer::SystemicVein:
            return CharacterMaterialStyle::SystemicVein;
        case AnatomicalLayer::CirculationFlow:
            return CharacterMaterialStyle::FlowMarker;
        case AnatomicalLayer::OralDigestive:
            return CharacterMaterialStyle::OralMucosa;
        case AnatomicalLayer::SalivaryGlands:
            return CharacterMaterialStyle::SalivaryGland;
        case AnatomicalLayer::PharynxEsophagus:
            return CharacterMaterialStyle::PharynxEsophagus;
        case AnatomicalLayer::Stomach:
            return CharacterMaterialStyle::StomachWall;
        case AnatomicalLayer::SmallIntestine:
        case AnatomicalLayer::LargeIntestine:
            return CharacterMaterialStyle::IntestinalWall;
        case AnatomicalLayer::Liver:
            return CharacterMaterialStyle::Liver;
        case AnatomicalLayer::BiliaryTree:
            return CharacterMaterialStyle::BiliaryTree;
        case AnatomicalLayer::Pancreas:
            return CharacterMaterialStyle::Pancreas;
        case AnatomicalLayer::PeritoneumMesentery:
            return CharacterMaterialStyle::Fascia;
        case AnatomicalLayer::DigestiveMucosa:
            return CharacterMaterialStyle::IntestinalMucosa;
        case AnatomicalLayer::DigestiveFlow:
            return CharacterMaterialStyle::FlowMarker;
        case AnatomicalLayer::PeritoneumParietal:
            return CharacterMaterialStyle::Fascia;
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
