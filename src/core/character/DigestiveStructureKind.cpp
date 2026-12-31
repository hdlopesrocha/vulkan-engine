#include "src/core/character/DigestiveStructureKind.hpp"

const char* digestiveStructureKindName(DigestiveStructureKind kind) {
    switch (kind) {
        case DigestiveStructureKind::MouthStructure: return "mouth-structure";
        case DigestiveStructureKind::PalateStructure: return "palate-structure";
        case DigestiveStructureKind::TongueRegion: return "tongue-region";
        case DigestiveStructureKind::ToothGroup: return "tooth-group";
        case DigestiveStructureKind::Gingiva: return "gingiva";
        case DigestiveStructureKind::SalivaryGland: return "salivary-gland";
        case DigestiveStructureKind::SalivaryDuct: return "salivary-duct";
        case DigestiveStructureKind::PharynxRegion: return "pharynx-region";
        case DigestiveStructureKind::PharyngealConstrictor:
            return "pharyngeal-constrictor";
        case DigestiveStructureKind::EsophagusSegment:
            return "esophagus-segment";
        case DigestiveStructureKind::Sphincter: return "sphincter";
        case DigestiveStructureKind::GastroesophagealJunction:
            return "gastroesophageal-junction";
        case DigestiveStructureKind::StomachRegion: return "stomach-region";
        case DigestiveStructureKind::StomachCurvature: return "stomach-curvature";
        case DigestiveStructureKind::StomachFold: return "stomach-fold";
        case DigestiveStructureKind::StomachOutlet: return "stomach-outlet";
        case DigestiveStructureKind::SmallIntestineSegment:
            return "small-intestine-segment";
        case DigestiveStructureKind::SmallIntestineFlexure:
            return "small-intestine-flexure";
        case DigestiveStructureKind::IntestinalFold: return "intestinal-fold";
        case DigestiveStructureKind::IntestinalVillus: return "intestinal-villus";
        case DigestiveStructureKind::IntestinalMicrovillus:
            return "intestinal-microvillus";
        case DigestiveStructureKind::IleocecalJunction:
            return "ileocecal-junction";
        case DigestiveStructureKind::LargeIntestineSegment:
            return "large-intestine-segment";
        case DigestiveStructureKind::ColonFlexure: return "colon-flexure";
        case DigestiveStructureKind::Appendix: return "appendix";
        case DigestiveStructureKind::RectumAnalCanal: return "rectum-anal-canal";
        case DigestiveStructureKind::AnalSphincter: return "anal-sphincter";
        case DigestiveStructureKind::Haustrum: return "haustrum";
        case DigestiveStructureKind::TaeniaColi: return "taenia-coli";
        case DigestiveStructureKind::EpiploicAppendage:
            return "epiploic-appendage";
        case DigestiveStructureKind::LiverLobe: return "liver-lobe";
        case DigestiveStructureKind::LiverSurface: return "liver-surface";
        case DigestiveStructureKind::LiverLandmark: return "liver-landmark";
        case DigestiveStructureKind::HepaticLobule: return "hepatic-lobule";
        case DigestiveStructureKind::HepaticDuct: return "hepatic-duct";
        case DigestiveStructureKind::BileDuct: return "bile-duct";
        case DigestiveStructureKind::GallbladderRegion:
            return "gallbladder-region";
        case DigestiveStructureKind::PancreasRegion: return "pancreas-region";
        case DigestiveStructureKind::PancreaticDuct: return "pancreatic-duct";
        case DigestiveStructureKind::PeritoneumMembrane:
            return "peritoneum-membrane";
        case DigestiveStructureKind::Mesentery: return "mesentery";
        case DigestiveStructureKind::Omentum: return "omentum";
        case DigestiveStructureKind::PeritonealSpace: return "peritoneal-space";
        case DigestiveStructureKind::DigestiveFlowStage:
            return "digestive-flow-stage";
        case DigestiveStructureKind::Count: break;
    }
    return "unknown";
}
