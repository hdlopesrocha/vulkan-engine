#include "src/core/character/DigestiveStructure.hpp"

#include <cmath>

bool DigestiveStructure::valid() const {
    if (id.empty() || displayName.empty() || description.empty())
        return false;
    if (static_cast<uint32_t>(kind) >=
        static_cast<uint32_t>(DigestiveStructureKind::Count))
        return false;
    if (side > 2u) return false;
    if (!std::isfinite(wallThicknessMm) || wallThicknessMm < 0.0f ||
        wallThicknessMm > 40.0f)
        return false;
    return true;
}
