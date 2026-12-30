#include "src/core/character/CardiopulmonaryStructureKind.hpp"

const char* cardiopulmonaryStructureKindName(
    CardiopulmonaryStructureKind kind) {
    switch (kind) {
        case CardiopulmonaryStructureKind::HeartChamber:
            return "heart-chamber";
        case CardiopulmonaryStructureKind::HeartWallLayer:
            return "heart-wall-layer";
        case CardiopulmonaryStructureKind::HeartValve:
            return "heart-valve";
        case CardiopulmonaryStructureKind::HeartSupport:
            return "heart-support";
        case CardiopulmonaryStructureKind::HeartConduction:
            return "heart-conduction";
        case CardiopulmonaryStructureKind::CoronaryArtery:
            return "coronary-artery";
        case CardiopulmonaryStructureKind::CoronaryVein:
            return "coronary-vein";
        case CardiopulmonaryStructureKind::LungLobe:
            return "lung-lobe";
        case CardiopulmonaryStructureKind::LungFissure:
            return "lung-fissure";
        case CardiopulmonaryStructureKind::AirwayTrachea:
            return "airway-trachea";
        case CardiopulmonaryStructureKind::AirwayBronchus:
            return "airway-bronchus";
        case CardiopulmonaryStructureKind::AirwayBronchiole:
            return "airway-bronchiole";
        case CardiopulmonaryStructureKind::AlveolarStructure:
            return "alveolar-structure";
        case CardiopulmonaryStructureKind::AlveolarCapillary:
            return "alveolar-capillary";
        case CardiopulmonaryStructureKind::PleuraPericardium:
            return "pleura-pericardium";
        case CardiopulmonaryStructureKind::PulmonaryArtery:
            return "pulmonary-artery";
        case CardiopulmonaryStructureKind::PulmonaryVein:
            return "pulmonary-vein";
        case CardiopulmonaryStructureKind::SystemicArtery:
            return "systemic-artery";
        case CardiopulmonaryStructureKind::SystemicVein:
            return "systemic-vein";
        case CardiopulmonaryStructureKind::SystemicCapillary:
            return "systemic-capillary";
        case CardiopulmonaryStructureKind::Count: break;
    }
    return "unknown";
}
