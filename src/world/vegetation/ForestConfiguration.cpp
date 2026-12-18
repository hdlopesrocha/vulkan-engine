#include "src/world/vegetation/ForestConfiguration.hpp"

#include <algorithm>

float ForestConfiguration::speciesTotal() const {
    float total = 0.0f;
    for (const ForestSpecies& s : species) total += std::max(s.proportion, 0.0f);
    return total;
}

int ForestConfiguration::speciesFor(float pick) const {
    const float total = speciesTotal();
    if (species.empty() || total <= 1.0e-6f) return -1;
    const float target = std::clamp(pick, 0.0f, 0.999999f) * total;
    float accumulated = 0.0f;
    for (size_t i = 0; i < species.size(); ++i) {
        accumulated += std::max(species[i].proportion, 0.0f);
        if (target < accumulated) return static_cast<int>(i);
    }
    return static_cast<int>(species.size()) - 1;
}

namespace {

ForestConfiguration baseForest(const char* name, float density, float minSpacing,
                               float maxSpacing, float clustering, float canopy) {
    ForestConfiguration f;
    f.name = name;
    f.treeDensity = density;
    f.minSpacing = minSpacing;
    f.maxSpacing = maxSpacing;
    f.clustering = clustering;
    f.canopyCoverage = canopy;
    f.species = {
        {"Cork Oak", 0, 0.45f, 1.05f, 1.0f},
        {"Eucalyptus", 1, 0.35f, 1.00f, 1.0f},
        {"Pine", 2, 0.20f, 1.10f, 0.9f},
    };
    return f;
}

} // namespace

ForestConfiguration sparseForestConfiguration() {
    ForestConfiguration f = baseForest("Sparse Forest", 0.30f, 16.0f, 30.0f, 0.25f, 0.30f);
    f.bushDensity = 0.35f;
    f.groundDensity = 0.55f;
    f.grassDensity = 1.0f;
    f.forestFloorCoverage = 0.35f;
    f.canopyAttenuation = 0.25f;
    f.clearingChance = 0.20f;
    return f;
}

ForestConfiguration mediumForestConfiguration() {
    ForestConfiguration f = baseForest("Medium Forest", 0.60f, 9.0f, 22.0f, 0.45f, 0.55f);
    f.bushDensity = 0.60f;
    f.groundDensity = 0.75f;
    f.grassDensity = 0.60f;
    f.forestFloorCoverage = 0.65f;
    f.canopyAttenuation = 0.45f;
    f.clearingChance = 0.12f;
    return f;
}

ForestConfiguration denseForestConfiguration() {
    ForestConfiguration f = baseForest("Dense Forest", 0.90f, 5.0f, 14.0f, 0.60f, 0.80f);
    f.bushDensity = 0.70f;
    f.groundDensity = 0.90f;
    f.grassDensity = 0.30f;
    f.forestFloorCoverage = 0.90f;
    f.canopyAttenuation = 0.65f;
    f.clearingChance = 0.07f;
    return f;
}

ForestConfiguration veryDenseForestConfiguration() {
    ForestConfiguration f = baseForest("Very Dense Forest", 1.0f, 3.0f, 9.0f, 0.75f, 0.95f);
    f.bushDensity = 0.55f;
    f.groundDensity = 1.0f;
    f.grassDensity = 0.12f;
    f.forestFloorCoverage = 1.0f;
    f.canopyAttenuation = 0.80f;
    f.clearingChance = 0.04f;
    f.scaleMin = 0.9f;
    f.scaleMax = 1.4f;
    return f;
}
