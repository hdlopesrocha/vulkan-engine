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
        case AnatomicalLayer::DeepSubcutaneousFat:
            return "layer.fat.deep.subcutaneous";
        case AnatomicalLayer::AdiposeSeptum: return "layer.fat.septum";
        case AnatomicalLayer::SkinDermisPapillary:
            return "layer.skin.dermis.papillary";
        case AnatomicalLayer::SkinDermisReticular:
            return "layer.skin.dermis.reticular";
        case AnatomicalLayer::EpidermisBasale:
            return "layer.skin.epidermis.basale";
        case AnatomicalLayer::EpidermisSpinosum:
            return "layer.skin.epidermis.spinosum";
        case AnatomicalLayer::EpidermisGranulosum:
            return "layer.skin.epidermis.granulosum";
        case AnatomicalLayer::EpidermisLucidum:
            return "layer.skin.epidermis.lucidum";
        case AnatomicalLayer::EpidermisCorneum:
            return "layer.skin.epidermis.corneum";
        case AnatomicalLayer::SkinAppendage:
            return "layer.skin.appendage";
        case AnatomicalLayer::TracheaBronchi: return "layer.airway.trachea_bronchi";
        case AnatomicalLayer::Bronchioles: return "layer.airway.bronchioles";
        case AnatomicalLayer::Alveoli: return "layer.lung.alveoli";
        case AnatomicalLayer::LungParenchyma: return "layer.lung.parenchyma";
        case AnatomicalLayer::Pleura: return "layer.lung.pleura";
        case AnatomicalLayer::HeartMyocardium: return "layer.heart.myocardium";
        case AnatomicalLayer::HeartEndocardium: return "layer.heart.endocardium";
        case AnatomicalLayer::HeartEpicardium: return "layer.heart.epicardium";
        case AnatomicalLayer::Pericardium: return "layer.heart.pericardium";
        case AnatomicalLayer::HeartValve: return "layer.heart.valve";
        case AnatomicalLayer::HeartConduction: return "layer.heart.conduction";
        case AnatomicalLayer::CoronaryArtery: return "layer.vessel.coronary_artery";
        case AnatomicalLayer::CoronaryVein: return "layer.vessel.coronary_vein";
        case AnatomicalLayer::PulmonaryArtery: return "layer.vessel.pulmonary_artery";
        case AnatomicalLayer::PulmonaryVein: return "layer.vessel.pulmonary_vein";
        case AnatomicalLayer::SystemicArtery: return "layer.vessel.systemic_artery";
        case AnatomicalLayer::SystemicVein: return "layer.vessel.systemic_vein";
        case AnatomicalLayer::CirculationFlow:
            return "layer.circulation.flow";
        case AnatomicalLayer::OralDigestive:
            return "layer.digestive.oral";
        case AnatomicalLayer::SalivaryGlands:
            return "layer.digestive.salivary_glands";
        case AnatomicalLayer::PharynxEsophagus:
            return "layer.digestive.pharynx_esophagus";
        case AnatomicalLayer::Stomach: return "layer.digestive.stomach";
        case AnatomicalLayer::SmallIntestine:
            return "layer.digestive.small_intestine";
        case AnatomicalLayer::LargeIntestine:
            return "layer.digestive.large_intestine";
        case AnatomicalLayer::Liver: return "layer.digestive.liver";
        case AnatomicalLayer::BiliaryTree:
            return "layer.digestive.biliary_tree";
        case AnatomicalLayer::Pancreas: return "layer.digestive.pancreas";
        case AnatomicalLayer::PeritoneumMesentery:
            return "layer.digestive.peritoneum_mesentery";
        case AnatomicalLayer::DigestiveMucosa:
            return "layer.digestive.mucosa";
        case AnatomicalLayer::DigestiveFlow:
            return "layer.digestive.flow";
        case AnatomicalLayer::PeritoneumParietal:
            return "layer.digestive.peritoneum_parietal";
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
        case AnatomicalLayer::DeepSubcutaneousFat:
            return "Deep Subcutaneous Fat";
        case AnatomicalLayer::AdiposeSeptum: return "Adipose Fibrous Septa";
        case AnatomicalLayer::SkinDermisPapillary:
            return "Dermis Papillary";
        case AnatomicalLayer::SkinDermisReticular:
            return "Dermis Reticular";
        case AnatomicalLayer::EpidermisBasale: return "Epidermis Basale";
        case AnatomicalLayer::EpidermisSpinosum: return "Epidermis Spinosum";
        case AnatomicalLayer::EpidermisGranulosum:
            return "Epidermis Granulosum";
        case AnatomicalLayer::EpidermisLucidum: return "Epidermis Lucidum";
        case AnatomicalLayer::EpidermisCorneum: return "Epidermis Corneum";
        case AnatomicalLayer::SkinAppendage: return "Skin Appendages";
        case AnatomicalLayer::TracheaBronchi: return "Trachea and Bronchi";
        case AnatomicalLayer::Bronchioles: return "Bronchioles";
        case AnatomicalLayer::Alveoli: return "Alveoli and Capillaries";
        case AnatomicalLayer::LungParenchyma: return "Lung Parenchyma";
        case AnatomicalLayer::Pleura: return "Pleura";
        case AnatomicalLayer::HeartMyocardium: return "Heart Myocardium";
        case AnatomicalLayer::HeartEndocardium: return "Heart Endocardium";
        case AnatomicalLayer::HeartEpicardium: return "Heart Epicardium";
        case AnatomicalLayer::Pericardium: return "Pericardium";
        case AnatomicalLayer::HeartValve: return "Heart Valves";
        case AnatomicalLayer::HeartConduction: return "Cardiac Conduction";
        case AnatomicalLayer::CoronaryArtery: return "Coronary Arteries";
        case AnatomicalLayer::CoronaryVein: return "Coronary Veins";
        case AnatomicalLayer::PulmonaryArtery: return "Pulmonary Arteries";
        case AnatomicalLayer::PulmonaryVein: return "Pulmonary Veins";
        case AnatomicalLayer::SystemicArtery: return "Systemic Arteries";
        case AnatomicalLayer::SystemicVein: return "Systemic Veins";
        case AnatomicalLayer::CirculationFlow:
            return "Circulation Flow Markers";
        case AnatomicalLayer::OralDigestive: return "Oral Cavity / Palate / Tongue";
        case AnatomicalLayer::SalivaryGlands: return "Salivary Glands and Ducts";
        case AnatomicalLayer::PharynxEsophagus:
            return "Pharynx and Oesophagus";
        case AnatomicalLayer::Stomach: return "Stomach";
        case AnatomicalLayer::SmallIntestine: return "Small Intestine";
        case AnatomicalLayer::LargeIntestine: return "Large Intestine";
        case AnatomicalLayer::Liver: return "Liver";
        case AnatomicalLayer::BiliaryTree: return "Gallbladder and Biliary Tree";
        case AnatomicalLayer::Pancreas: return "Pancreas";
        case AnatomicalLayer::PeritoneumMesentery:
            return "Peritoneum and Mesenteries";
        case AnatomicalLayer::DigestiveMucosa:
            return "Digestive Mucosa / Internal Detail";
        case AnatomicalLayer::DigestiveFlow:
            return "Digestive Process Flow Markers";
        case AnatomicalLayer::PeritoneumParietal:
            return "Parietal and Visceral Peritoneum";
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
