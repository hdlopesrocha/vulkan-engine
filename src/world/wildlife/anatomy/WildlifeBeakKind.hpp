#pragma once
#include <cstdint>

enum class WildlifeBeakKind : std::uint8_t {
    Tapered = 0u,   // short pointed galliform beak
    FlatBill = 1u,  // broad flattened anseriform bill
    Hooked = 2u     // curved raptor beak with down-turned hook
};
