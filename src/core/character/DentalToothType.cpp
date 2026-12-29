#include "src/core/character/DentalToothType.hpp"

const char* dentalToothTypeKey(DentalToothType type) {
    switch (type) {
        case DentalToothType::CentralIncisor: return "central-incisor";
        case DentalToothType::LateralIncisor: return "lateral-incisor";
        case DentalToothType::Canine: return "canine";
        case DentalToothType::FirstPremolar: return "first-premolar";
        case DentalToothType::SecondPremolar: return "second-premolar";
        case DentalToothType::FirstMolar: return "first-molar";
        case DentalToothType::SecondMolar: return "second-molar";
        case DentalToothType::ThirdMolar: return "third-molar";
        case DentalToothType::Count: break;
    }
    return "unknown";
}

const char* dentalToothTypeDisplayName(DentalToothType type) {
    switch (type) {
        case DentalToothType::CentralIncisor: return "Central Incisor";
        case DentalToothType::LateralIncisor: return "Lateral Incisor";
        case DentalToothType::Canine: return "Canine";
        case DentalToothType::FirstPremolar: return "First Premolar";
        case DentalToothType::SecondPremolar: return "Second Premolar";
        case DentalToothType::FirstMolar: return "First Molar";
        case DentalToothType::SecondMolar: return "Second Molar";
        case DentalToothType::ThirdMolar: return "Third Molar";
        case DentalToothType::Count: break;
    }
    return "Unknown";
}
