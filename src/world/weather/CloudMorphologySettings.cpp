#include "src/world/weather/CloudMorphologySettings.hpp"

#include <algorithm>

namespace {

CloudMorphologySettings make(CloudMorphologyProfile profile,
                             float formationScale,
                             float verticalDevelopment,
                             float lobeScale,
                             float structuralComplexity,
                             float anvilDevelopment,
                             float edgeErosion,
                             float internalDensityVariation) {
    CloudMorphologySettings settings;
    settings.profile = profile;
    settings.formationScale = formationScale;
    settings.verticalDevelopment = verticalDevelopment;
    settings.lobeScale = lobeScale;
    settings.structuralComplexity = structuralComplexity;
    settings.anvilDevelopment = anvilDevelopment;
    settings.edgeErosion = edgeErosion;
    settings.internalDensityVariation = internalDensityVariation;
    settings.sanitize();
    return settings;
}

} // namespace

CloudMorphologySettings CloudMorphologySettings::forProfile(
    CloudMorphologyProfile profile) {
    switch (profile) {
        case CloudMorphologyProfile::Cumulus:
            return make(profile, 1.00f, 0.45f, 1.00f, 0.60f, 0.00f, 0.45f, 0.55f);
        case CloudMorphologyProfile::ToweringCumulus:
            return make(profile, 0.90f, 0.85f, 0.92f, 0.75f, 0.00f, 0.40f, 0.62f);
        case CloudMorphologyProfile::Cumulonimbus:
            return make(profile, 1.05f, 1.05f, 1.00f, 0.90f, 0.85f, 0.35f, 0.68f);
        case CloudMorphologyProfile::Stratocumulus:
            return make(profile, 1.15f, 0.25f, 1.15f, 0.50f, 0.00f, 0.45f, 0.45f);
        case CloudMorphologyProfile::Stratus:
            return make(profile, 1.20f, 0.12f, 1.30f, 0.25f, 0.00f, 0.35f, 0.35f);
        case CloudMorphologyProfile::Cirrus:
            return make(profile, 1.00f, 0.10f, 1.10f, 0.40f, 0.00f, 0.65f, 0.40f);
        case CloudMorphologyProfile::Count:
            break;
    }
    return make(CloudMorphologyProfile::Cumulus,
                1.00f, 0.45f, 1.00f, 0.60f, 0.00f, 0.45f, 0.55f);
}

void CloudMorphologySettings::sanitize() {
    int profileIndex = static_cast<int>(profile);
    if (profileIndex < 0 || profileIndex >= kCloudMorphologyProfileCount) {
        profile = CloudMorphologyProfile::Cumulus;
    }
    formationScale = std::clamp(formationScale, 0.35f, 2.0f);
    verticalDevelopment = std::clamp(verticalDevelopment, 0.0f, 1.5f);
    lobeScale = std::clamp(lobeScale, 0.4f, 1.8f);
    structuralComplexity = std::clamp(structuralComplexity, 0.0f, 1.0f);
    anvilDevelopment = std::clamp(anvilDevelopment, 0.0f, 1.0f);
    edgeErosion = std::clamp(edgeErosion, 0.0f, 1.0f);
    internalDensityVariation = std::clamp(internalDensityVariation, 0.0f, 1.0f);
}
