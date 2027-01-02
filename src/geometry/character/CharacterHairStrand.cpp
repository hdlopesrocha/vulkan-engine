#include "src/geometry/character/CharacterHairStrand.hpp"

#include <cmath>

bool CharacterHairStrand::valid() const {
    auto finiteVec = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    auto finite = [](float v) { return std::isfinite(v); };
    if (!finiteVec(root) || !finiteVec(mid) || !finiteVec(tip) ||
        !finiteVec(rootNormal))
        return false;
    if (!finite(rootRadius) || !finite(midRadius) || !finite(tipRadius) ||
        rootRadius <= 0.0f || midRadius <= 0.0f || tipRadius <= 0.0f)
        return false;
    if (rootRadius > 0.002f || midRadius > 0.002f || tipRadius > 0.002f)
        return false;
    if (!finite(curlRadiusMm) || curlRadiusMm < 3.0f ||
        curlRadiusMm > 500.0f)
        return false;
    if (!finite(waviness) || waviness < 0.0f || waviness > 1.0f ||
        !finite(roughness) || roughness < 0.0f || roughness > 1.0f ||
        !finite(specularStrength) || specularStrength < 0.0f ||
        specularStrength > 1.0f)
        return false;
    if (!finite(clumping) || clumping < 0.0f || clumping > 1.0f ||
        !finite(asymmetry) || asymmetry < 0.0f || asymmetry > 1.0f)
        return false;
    if (!finite(eumelanin) || eumelanin < 0.0f || eumelanin > 1.5f ||
        !finite(pheomelanin) || pheomelanin < 0.0f || pheomelanin > 1.5f ||
        !finite(greyWhite) || greyWhite < 0.0f || greyWhite > 1.0f ||
        !finite(tone) || tone < 0.0f || tone > 1.0f)
        return false;
    if (static_cast<uint32_t>(domain) >= kHairDomainCount)
        return false;
    if (static_cast<uint32_t>(material) >=
        static_cast<uint32_t>(CharacterMaterialStyle::Count))
        return false;
    if (variantRank > 127u) return false;
    return true;
}
