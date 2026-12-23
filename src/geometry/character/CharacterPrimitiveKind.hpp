#pragma once

#include <cstdint>

// Values 0..2 preserve the original organic primitive kinds; RoundedBox
// appends for anatomical blocks (teeth, nails, phalanges, palms, etc.).
enum class CharacterPrimitiveKind : uint32_t {
    TaperedCapsule = 0,
    Ellipsoid = 1,
    Sphere = 2,
    RoundedBox = 3,
    Count
};
