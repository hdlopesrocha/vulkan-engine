#pragma once

#include <cstdint>

// Adult permanent tooth morphological class.
enum class DentalToothType : uint32_t {
    CentralIncisor = 0,
    LateralIncisor,
    Canine,
    FirstPremolar,
    SecondPremolar,
    FirstMolar,
    SecondMolar,
    ThirdMolar,
    Count
};

const char* dentalToothTypeKey(DentalToothType type);
const char* dentalToothTypeDisplayName(DentalToothType type);
