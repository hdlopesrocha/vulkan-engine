#include "src/core/character/SkinAppendage.hpp"

#include <cmath>

const char* skinAppendageTypeName(SkinAppendageType type) {
    switch (type) {
        case SkinAppendageType::HairFollicle: return "hair-follicle";
        case SkinAppendageType::SebaceousGland: return "sebaceous-gland";
        case SkinAppendageType::EccrineSweatGland: return "eccrine-sweat-gland";
        case SkinAppendageType::ApocrineSweatGland:
            return "apocrine-sweat-gland";
        case SkinAppendageType::NailBed: return "nail-bed";
        case SkinAppendageType::NailFold: return "nail-fold";
        case SkinAppendageType::Count: break;
    }
    return "unknown";
}

bool SkinAppendage::valid() const {
    if (id.empty() || displayName.empty() || description.empty()) return false;
    if (static_cast<uint32_t>(type) >=
        static_cast<uint32_t>(SkinAppendageType::Count))
        return false;
    if (!std::isfinite(densityPerCm2) || densityPerCm2 < 0.0f ||
        densityPerCm2 > 2000.0f)
        return false;
    if (!std::isfinite(depthMm) || depthMm <= 0.0f || depthMm > 8.0f)
        return false;
    if (!std::isfinite(sizeMm) || sizeMm <= 0.0f || sizeMm > 20.0f)
        return false;
    if (!std::isfinite(orientationDeg) || orientationDeg < -180.0f ||
        orientationDeg > 180.0f)
        return false;
    if (type != SkinAppendageType::HairFollicle && hairBearing &&
        type != SkinAppendageType::SebaceousGland)
        return false;
    return true;
}
