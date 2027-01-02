#include "src/core/character/SkinRegionModifiers.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clampModifier(float value) {
    if (!std::isfinite(value)) return 1.0f;
    return std::clamp(value, 0.2f, 2.5f);
}

}  // namespace

void SkinRegionModifiers::sanitize() {
    elasticity = clampModifier(elasticity);
    tension = clampModifier(tension);
    roughness = clampModifier(roughness);
    pore = clampModifier(pore);
    wrinkle = clampModifier(wrinkle);
    sss = clampModifier(sss);
    oiliness = clampModifier(oiliness);
    melanin = clampModifier(melanin);
    thickness = clampModifier(thickness);
    poreFrequency = clampModifier(poreFrequency);
    poreIntensity = clampModifier(poreIntensity);
    microNormal = clampModifier(microNormal);
    fineDetail = clampModifier(fineDetail);
    macroColour = clampModifier(macroColour);
    follicle = clampModifier(follicle);
    freckle = clampModifier(freckle);
    eumelanin = clampModifier(eumelanin);
    pheomelanin = clampModifier(pheomelanin);
    oxyHaemoglobin = clampModifier(oxyHaemoglobin);
    deoxyHaemoglobin = clampModifier(deoxyHaemoglobin);
    carotenoid = clampModifier(carotenoid);
}
