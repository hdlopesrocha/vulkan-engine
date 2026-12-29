#include "src/core/character/DentalToothId.hpp"

#include <cstring>

namespace {

struct ToothInfo {
    const char* key;
    const char* display;
    int fdi;
    bool upper;
    bool left;
    DentalToothType type;
};

const ToothInfo kTeeth[] = {
    {"tooth.upper.right.central-incisor", "Upper Right Central Incisor", 11, true, false, DentalToothType::CentralIncisor},
    {"tooth.upper.right.lateral-incisor", "Upper Right Lateral Incisor", 12, true, false, DentalToothType::LateralIncisor},
    {"tooth.upper.right.canine", "Upper Right Canine", 13, true, false, DentalToothType::Canine},
    {"tooth.upper.right.first-premolar", "Upper Right First Premolar", 14, true, false, DentalToothType::FirstPremolar},
    {"tooth.upper.right.second-premolar", "Upper Right Second Premolar", 15, true, false, DentalToothType::SecondPremolar},
    {"tooth.upper.right.first-molar", "Upper Right First Molar", 16, true, false, DentalToothType::FirstMolar},
    {"tooth.upper.right.second-molar", "Upper Right Second Molar", 17, true, false, DentalToothType::SecondMolar},
    {"tooth.upper.right.third-molar", "Upper Right Third Molar", 18, true, false, DentalToothType::ThirdMolar},
    {"tooth.upper.left.central-incisor", "Upper Left Central Incisor", 21, true, true, DentalToothType::CentralIncisor},
    {"tooth.upper.left.lateral-incisor", "Upper Left Lateral Incisor", 22, true, true, DentalToothType::LateralIncisor},
    {"tooth.upper.left.canine", "Upper Left Canine", 23, true, true, DentalToothType::Canine},
    {"tooth.upper.left.first-premolar", "Upper Left First Premolar", 24, true, true, DentalToothType::FirstPremolar},
    {"tooth.upper.left.second-premolar", "Upper Left Second Premolar", 25, true, true, DentalToothType::SecondPremolar},
    {"tooth.upper.left.first-molar", "Upper Left First Molar", 26, true, true, DentalToothType::FirstMolar},
    {"tooth.upper.left.second-molar", "Upper Left Second Molar", 27, true, true, DentalToothType::SecondMolar},
    {"tooth.upper.left.third-molar", "Upper Left Third Molar", 28, true, true, DentalToothType::ThirdMolar},
    {"tooth.lower.left.central-incisor", "Lower Left Central Incisor", 31, false, true, DentalToothType::CentralIncisor},
    {"tooth.lower.left.lateral-incisor", "Lower Left Lateral Incisor", 32, false, true, DentalToothType::LateralIncisor},
    {"tooth.lower.left.canine", "Lower Left Canine", 33, false, true, DentalToothType::Canine},
    {"tooth.lower.left.first-premolar", "Lower Left First Premolar", 34, false, true, DentalToothType::FirstPremolar},
    {"tooth.lower.left.second-premolar", "Lower Left Second Premolar", 35, false, true, DentalToothType::SecondPremolar},
    {"tooth.lower.left.first-molar", "Lower Left First Molar", 36, false, true, DentalToothType::FirstMolar},
    {"tooth.lower.left.second-molar", "Lower Left Second Molar", 37, false, true, DentalToothType::SecondMolar},
    {"tooth.lower.left.third-molar", "Lower Left Third Molar", 38, false, true, DentalToothType::ThirdMolar},
    {"tooth.lower.right.central-incisor", "Lower Right Central Incisor", 41, false, false, DentalToothType::CentralIncisor},
    {"tooth.lower.right.lateral-incisor", "Lower Right Lateral Incisor", 42, false, false, DentalToothType::LateralIncisor},
    {"tooth.lower.right.canine", "Lower Right Canine", 43, false, false, DentalToothType::Canine},
    {"tooth.lower.right.first-premolar", "Lower Right First Premolar", 44, false, false, DentalToothType::FirstPremolar},
    {"tooth.lower.right.second-premolar", "Lower Right Second Premolar", 45, false, false, DentalToothType::SecondPremolar},
    {"tooth.lower.right.first-molar", "Lower Right First Molar", 46, false, false, DentalToothType::FirstMolar},
    {"tooth.lower.right.second-molar", "Lower Right Second Molar", 47, false, false, DentalToothType::SecondMolar},
    {"tooth.lower.right.third-molar", "Lower Right Third Molar", 48, false, false, DentalToothType::ThirdMolar},
};

static_assert(sizeof(kTeeth) / sizeof(kTeeth[0]) == kDentalToothCount,
              "Tooth table must cover every DentalToothId");

}  // namespace

const char* dentalToothKey(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount ? kTeeth[i].key : "tooth.unknown";
}

const char* dentalToothDisplayName(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount ? kTeeth[i].display : "Unknown Tooth";
}

bool dentalToothFromKey(const char* key, DentalToothId& out) {
    if (!key) return false;
    for (size_t i = 0; i < kDentalToothCount; ++i) {
        if (std::strcmp(key, kTeeth[i].key) == 0) {
            out = static_cast<DentalToothId>(i);
            return true;
        }
    }
    return false;
}

int dentalToothFdiNumber(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount ? kTeeth[i].fdi : 0;
}

bool dentalToothIsUpper(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount && kTeeth[i].upper;
}

bool dentalToothIsLeft(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount && kTeeth[i].left;
}

DentalToothType dentalToothType(DentalToothId tooth) {
    const size_t i = static_cast<size_t>(tooth);
    return i < kDentalToothCount ? kTeeth[i].type
                                 : DentalToothType::CentralIncisor;
}

DentalToothId dentalToothAt(int quadrant, int position) {
    const int q = ((quadrant % 4) + 4) % 4;
    const int p = ((position % 8) + 8) % 8;
    return static_cast<DentalToothId>(static_cast<uint32_t>(q * 8 + p));
}
