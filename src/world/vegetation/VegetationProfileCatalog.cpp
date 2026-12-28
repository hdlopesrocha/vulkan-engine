#include "src/world/vegetation/VegetationProfileCatalog.hpp"

#include <algorithm>
#include <array>

namespace {

constexpr std::size_t kGeoCount =
    static_cast<std::size_t>(GeologicalClass::Count);
constexpr std::size_t kSoilCount =
    static_cast<std::size_t>(SoilClass::Count);
constexpr std::size_t kFormationCount =
    static_cast<std::size_t>(GeologicalFormationClass::Count);

using GeoWeights = std::array<float, kGeoCount>;
using SoilWeights = std::array<float, kSoilCount>;
using FormationWeights = std::array<float, kFormationCount>;

// Order: Unknown, ExposedRock, Sedimentary, Soil, Sand, Gravel, Alluvial.
constexpr GeoWeights geo(float unknown, float rock, float sedimentary,
                         float soil, float sand, float gravel,
                         float alluvial) {
    return {{unknown, rock, sedimentary, soil, sand, gravel, alluvial}};
}

// Order: Bedrock, ThinSoil, Sandy, Gravelly, Alluvial, Loam.
constexpr SoilWeights soil(float bedrock, float thin, float sandy,
                           float gravelly, float alluvial, float loam) {
    return {{bedrock, thin, sandy, gravelly, alluvial, loam}};
}

// Order: Unknown, Lowland, Basin, MountainRange, RidgeBelt, Escarpment,
// Valley, StrataBench.
constexpr FormationWeights formation(float unknown, float lowland,
                                     float basin, float mountain,
                                     float ridge, float escarpment,
                                     float valley, float strata) {
    return {{unknown, lowland, basin, mountain, ridge, escarpment, valley,
             strata}};
}

VegetationProfile makeProfile() {
    return VegetationProfile{};
}

std::vector<VegetationProfile> buildCatalog() {
    std::vector<VegetationProfile> profiles;

    VegetationProfile cork = makeProfile();
    cork.id = "cork_oak";
    cork.displayName = "Cork Oak Woodland";
    cork.layer = VegetationLayer::Tree;
    cork.treeFamily = 0;
    cork.minElevationMeters = 2.0f;
    cork.preferredMinElevationMeters = 15.0f;
    cork.preferredMaxElevationMeters = 240.0f;
    cork.maxElevationMeters = 520.0f;
    cork.preferredSlope = 0.25f;
    cork.slopeTolerance = 0.75f;
    cork.moisturePreference = 0.62f;
    cork.moistureTolerance = 0.55f;
    cork.waterProximityPreference = 0.65f;
    cork.waterProximityTolerance = 0.80f;
    cork.rockExposurePreference = 0.05f;
    cork.rockExposureTolerance = 0.45f;
    cork.soilDepthPreference = 1.8f;
    cork.soilDepthTolerance = 3.0f;
    cork.ridgeValleyPreference = -0.25f;
    cork.ridgeValleyTolerance = 1.0f;
    cork.rockHardnessPreference = 0.45f;
    cork.rockHardnessTolerance = 0.8f;
    cork.geologicalClassWeights =
        geo(0.75f, 0.12f, 0.55f, 1.0f, 0.45f, 0.30f, 0.90f);
    cork.soilClassWeights =
        soil(0.05f, 0.55f, 0.35f, 0.25f, 0.95f, 1.0f);
    cork.formationClassWeights =
        formation(0.80f, 1.0f, 0.85f, 0.35f, 0.25f, 0.15f, 0.95f, 0.65f);
    cork.baseDensity = 0.78f;
    cork.maxDensity = 1.0f;
    cork.minSpacing = 8.0f;
    cork.clustering = 0.55f;
    cork.temperaturePreferenceC = 16.0f;
    cork.temperatureToleranceC = 22.0f;
    cork.precipitationPreference = 0.42f;
    cork.precipitationTolerance = 0.80f;
    cork.windExposurePreference = 0.45f;
    cork.windExposureTolerance = 0.95f;
    cork.snowTolerance = 0.35f;
    cork.climateInfluence = 0.70f;
    cork.preferredScaleMeters = 220.0f;
    cork.sanitize();
    profiles.push_back(cork);

    VegetationProfile eucalyptus = makeProfile();
    eucalyptus.id = "eucalyptus";
    eucalyptus.displayName = "Eucalyptus Woodland";
    eucalyptus.layer = VegetationLayer::Tree;
    eucalyptus.treeFamily = 1;
    eucalyptus.minElevationMeters = 3.0f;
    eucalyptus.preferredMinElevationMeters = 20.0f;
    eucalyptus.preferredMaxElevationMeters = 300.0f;
    eucalyptus.maxElevationMeters = 650.0f;
    eucalyptus.preferredSlope = 0.35f;
    eucalyptus.slopeTolerance = 0.90f;
    eucalyptus.moisturePreference = 0.55f;
    eucalyptus.moistureTolerance = 0.55f;
    eucalyptus.waterProximityPreference = 0.50f;
    eucalyptus.waterProximityTolerance = 0.90f;
    eucalyptus.rockExposurePreference = 0.12f;
    eucalyptus.rockExposureTolerance = 0.50f;
    eucalyptus.soilDepthPreference = 1.5f;
    eucalyptus.soilDepthTolerance = 2.8f;
    eucalyptus.ridgeValleyPreference = 0.05f;
    eucalyptus.ridgeValleyTolerance = 1.1f;
    eucalyptus.rockHardnessPreference = 0.45f;
    eucalyptus.rockHardnessTolerance = 0.8f;
    eucalyptus.geologicalClassWeights =
        geo(0.80f, 0.15f, 0.65f, 0.95f, 0.55f, 0.40f, 0.85f);
    eucalyptus.soilClassWeights =
        soil(0.04f, 0.65f, 0.55f, 0.40f, 0.85f, 0.95f);
    eucalyptus.formationClassWeights =
        formation(0.80f, 1.0f, 0.80f, 0.50f, 0.55f, 0.30f, 0.90f, 0.70f);
    eucalyptus.baseDensity = 0.72f;
    eucalyptus.maxDensity = 1.0f;
    eucalyptus.minSpacing = 7.0f;
    eucalyptus.clustering = 0.45f;
    eucalyptus.temperaturePreferenceC = 18.0f;
    eucalyptus.temperatureToleranceC = 20.0f;
    eucalyptus.precipitationPreference = 0.58f;
    eucalyptus.precipitationTolerance = 0.75f;
    eucalyptus.windExposurePreference = 0.50f;
    eucalyptus.windExposureTolerance = 0.95f;
    eucalyptus.snowTolerance = 0.15f;
    eucalyptus.climateInfluence = 0.70f;
    eucalyptus.preferredScaleMeters = 180.0f;
    eucalyptus.sanitize();
    profiles.push_back(eucalyptus);

    VegetationProfile pine = makeProfile();
    pine.id = "pine";
    pine.displayName = "Maritime Pine Ridge Stand";
    pine.layer = VegetationLayer::Tree;
    pine.treeFamily = 2;
    pine.minElevationMeters = 30.0f;
    pine.preferredMinElevationMeters = 120.0f;
    pine.preferredMaxElevationMeters = 500.0f;
    pine.maxElevationMeters = 850.0f;
    pine.preferredSlope = 0.60f;
    pine.slopeTolerance = 1.05f;
    pine.moisturePreference = 0.32f;
    pine.moistureTolerance = 0.45f;
    pine.waterProximityPreference = 0.25f;
    pine.waterProximityTolerance = 0.70f;
    pine.rockExposurePreference = 0.35f;
    pine.rockExposureTolerance = 0.55f;
    pine.soilDepthPreference = 1.0f;
    pine.soilDepthTolerance = 2.5f;
    pine.ridgeValleyPreference = 0.45f;
    pine.ridgeValleyTolerance = 1.0f;
    pine.rockHardnessPreference = 0.60f;
    pine.rockHardnessTolerance = 0.7f;
    pine.geologicalClassWeights =
        geo(0.75f, 0.65f, 0.80f, 0.60f, 0.40f, 0.75f, 0.30f);
    pine.soilClassWeights =
        soil(0.25f, 0.80f, 0.55f, 0.80f, 0.30f, 0.65f);
    pine.formationClassWeights =
        formation(0.75f, 0.45f, 0.30f, 0.95f, 1.0f, 0.75f, 0.40f, 0.80f);
    pine.baseDensity = 0.65f;
    pine.maxDensity = 1.0f;
    pine.minSpacing = 9.0f;
    pine.clustering = 0.50f;
    pine.temperaturePreferenceC = 9.0f;
    pine.temperatureToleranceC = 27.0f;
    pine.precipitationPreference = 0.38f;
    pine.precipitationTolerance = 0.90f;
    pine.windExposurePreference = 0.68f;
    pine.windExposureTolerance = 0.90f;
    pine.snowTolerance = 0.80f;
    pine.climateInfluence = 0.72f;
    pine.preferredScaleMeters = 240.0f;
    pine.sanitize();
    profiles.push_back(pine);

    VegetationProfile shrub = makeProfile();
    shrub.id = "shrub_scrub";
    shrub.displayName = "Mediterranean Scrub";
    shrub.layer = VegetationLayer::Shrub;
    shrub.minElevationMeters = 0.0f;
    shrub.preferredMinElevationMeters = 10.0f;
    shrub.preferredMaxElevationMeters = 350.0f;
    shrub.maxElevationMeters = 650.0f;
    shrub.preferredSlope = 0.45f;
    shrub.slopeTolerance = 0.95f;
    shrub.moisturePreference = 0.45f;
    shrub.moistureTolerance = 0.60f;
    shrub.waterProximityPreference = 0.45f;
    shrub.waterProximityTolerance = 0.90f;
    shrub.rockExposurePreference = 0.35f;
    shrub.rockExposureTolerance = 0.65f;
    shrub.soilDepthPreference = 1.0f;
    shrub.soilDepthTolerance = 2.6f;
    shrub.ridgeValleyPreference = 0.0f;
    shrub.ridgeValleyTolerance = 1.2f;
    shrub.rockHardnessPreference = 0.55f;
    shrub.rockHardnessTolerance = 0.9f;
    shrub.geologicalClassWeights =
        geo(0.80f, 0.55f, 0.70f, 0.85f, 0.65f, 0.70f, 0.75f);
    shrub.soilClassWeights =
        soil(0.25f, 0.75f, 0.65f, 0.75f, 0.75f, 0.85f);
    shrub.formationClassWeights =
        formation(0.80f, 0.90f, 0.85f, 0.55f, 0.60f, 0.55f, 0.85f, 0.95f);
    shrub.baseDensity = 0.50f;
    shrub.maxDensity = 1.0f;
    shrub.minSpacing = 3.0f;
    shrub.clustering = 0.60f;
    shrub.temperaturePreferenceC = 14.0f;
    shrub.temperatureToleranceC = 30.0f;
    shrub.precipitationPreference = 0.35f;
    shrub.precipitationTolerance = 1.05f;
    shrub.windExposurePreference = 0.55f;
    shrub.windExposureTolerance = 1.05f;
    shrub.snowTolerance = 0.55f;
    shrub.climateInfluence = 0.62f;
    shrub.preferredScaleMeters = 80.0f;
    shrub.sanitize();
    profiles.push_back(shrub);

    VegetationProfile meadow = makeProfile();
    meadow.id = "grass_meadow";
    meadow.displayName = "Open Grass Meadow";
    meadow.layer = VegetationLayer::Grass;
    meadow.minElevationMeters = 0.0f;
    meadow.preferredMinElevationMeters = 4.0f;
    meadow.preferredMaxElevationMeters = 260.0f;
    meadow.maxElevationMeters = 520.0f;
    meadow.preferredSlope = 0.22f;
    meadow.slopeTolerance = 0.80f;
    meadow.moisturePreference = 0.58f;
    meadow.moistureTolerance = 0.55f;
    meadow.waterProximityPreference = 0.55f;
    meadow.waterProximityTolerance = 0.90f;
    meadow.rockExposurePreference = 0.04f;
    meadow.rockExposureTolerance = 0.38f;
    meadow.soilDepthPreference = 1.8f;
    meadow.soilDepthTolerance = 3.0f;
    meadow.ridgeValleyPreference = -0.10f;
    meadow.ridgeValleyTolerance = 1.0f;
    meadow.rockHardnessPreference = 0.40f;
    meadow.rockHardnessTolerance = 0.8f;
    meadow.geologicalClassWeights =
        geo(0.75f, 0.03f, 0.35f, 1.0f, 0.55f, 0.25f, 0.95f);
    meadow.soilClassWeights =
        soil(0.03f, 0.50f, 0.65f, 0.30f, 1.0f, 1.0f);
    meadow.formationClassWeights =
        formation(0.75f, 1.0f, 0.90f, 0.28f, 0.22f, 0.10f, 0.95f, 0.55f);
    meadow.baseDensity = 0.90f;
    meadow.maxDensity = 1.0f;
    meadow.minSpacing = 0.70f;
    meadow.clustering = 0.35f;
    meadow.temperaturePreferenceC = 12.0f;
    meadow.temperatureToleranceC = 26.0f;
    meadow.precipitationPreference = 0.48f;
    meadow.precipitationTolerance = 0.85f;
    meadow.windExposurePreference = 0.38f;
    meadow.windExposureTolerance = 0.95f;
    meadow.snowTolerance = 0.25f;
    meadow.climateInfluence = 0.75f;
    meadow.preferredScaleMeters = 28.0f;
    meadow.sanitize();
    profiles.push_back(meadow);

    VegetationProfile wetland = makeProfile();
    wetland.id = "wetland_sedge";
    wetland.displayName = "Wetland Sedge and Riparian Grass";
    wetland.layer = VegetationLayer::Grass;
    wetland.minElevationMeters = -0.5f;
    wetland.preferredMinElevationMeters = 0.0f;
    wetland.preferredMaxElevationMeters = 6.0f;
    wetland.maxElevationMeters = 30.0f;
    wetland.preferredSlope = 0.04f;
    wetland.slopeTolerance = 0.35f;
    wetland.moisturePreference = 0.75f;
    wetland.moistureTolerance = 0.40f;
    wetland.waterProximityPreference = 0.88f;
    wetland.waterProximityTolerance = 0.38f;
    wetland.rockExposurePreference = 0.0f;
    wetland.rockExposureTolerance = 0.20f;
    wetland.soilDepthPreference = 1.2f;
    wetland.soilDepthTolerance = 2.2f;
    wetland.ridgeValleyPreference = -0.45f;
    wetland.ridgeValleyTolerance = 0.80f;
    wetland.rockHardnessPreference = 0.35f;
    wetland.rockHardnessTolerance = 0.8f;
    wetland.geologicalClassWeights =
        geo(0.60f, 0.0f, 0.20f, 0.45f, 0.75f, 0.25f, 1.0f);
    wetland.soilClassWeights =
        soil(0.0f, 0.20f, 0.80f, 0.25f, 1.0f, 0.60f);
    wetland.formationClassWeights =
        formation(0.60f, 0.85f, 1.0f, 0.05f, 0.0f, 0.05f, 1.0f, 0.15f);
    wetland.baseDensity = 0.95f;
    wetland.maxDensity = 1.0f;
    wetland.minSpacing = 0.80f;
    wetland.clustering = 0.30f;
    wetland.temperaturePreferenceC = 14.0f;
    wetland.temperatureToleranceC = 25.0f;
    wetland.precipitationPreference = 0.78f;
    wetland.precipitationTolerance = 0.85f;
    wetland.windExposurePreference = 0.32f;
    wetland.windExposureTolerance = 0.95f;
    wetland.snowTolerance = 0.20f;
    wetland.climateInfluence = 0.78f;
    wetland.preferredScaleMeters = 20.0f;
    wetland.sanitize();
    profiles.push_back(wetland);

    VegetationProfile ground = makeProfile();
    ground.id = "ground_cover";
    ground.displayName = "Ground Cover and Low Herbs";
    ground.layer = VegetationLayer::GroundCover;
    ground.minElevationMeters = 0.0f;
    ground.preferredMinElevationMeters = 5.0f;
    ground.preferredMaxElevationMeters = 350.0f;
    ground.maxElevationMeters = 620.0f;
    ground.preferredSlope = 0.32f;
    ground.slopeTolerance = 0.90f;
    ground.moisturePreference = 0.62f;
    ground.moistureTolerance = 0.55f;
    ground.waterProximityPreference = 0.55f;
    ground.waterProximityTolerance = 0.95f;
    ground.rockExposurePreference = 0.08f;
    ground.rockExposureTolerance = 0.45f;
    ground.soilDepthPreference = 1.5f;
    ground.soilDepthTolerance = 2.8f;
    ground.ridgeValleyPreference = -0.10f;
    ground.ridgeValleyTolerance = 1.1f;
    ground.rockHardnessPreference = 0.40f;
    ground.rockHardnessTolerance = 0.8f;
    ground.geologicalClassWeights =
        geo(0.75f, 0.06f, 0.50f, 0.95f, 0.45f, 0.40f, 0.90f);
    ground.soilClassWeights =
        soil(0.05f, 0.70f, 0.55f, 0.45f, 0.95f, 0.95f);
    ground.formationClassWeights =
        formation(0.75f, 1.0f, 0.90f, 0.45f, 0.40f, 0.25f, 0.95f, 0.80f);
    ground.baseDensity = 0.65f;
    ground.maxDensity = 1.0f;
    ground.minSpacing = 1.2f;
    ground.clustering = 0.40f;
    ground.temperaturePreferenceC = 12.0f;
    ground.temperatureToleranceC = 28.0f;
    ground.precipitationPreference = 0.55f;
    ground.precipitationTolerance = 0.90f;
    ground.windExposurePreference = 0.42f;
    ground.windExposureTolerance = 1.00f;
    ground.snowTolerance = 0.35f;
    ground.climateInfluence = 0.68f;
    ground.preferredScaleMeters = 36.0f;
    ground.sanitize();
    profiles.push_back(ground);

    VegetationProfile lichen = makeProfile();
    lichen.id = "rock_lichen";
    lichen.displayName = "Exposed Rock Lichen and Scrub";
    lichen.layer = VegetationLayer::Rock;
    lichen.minElevationMeters = 0.0f;
    lichen.preferredMinElevationMeters = 100.0f;
    lichen.preferredMaxElevationMeters = 800.0f;
    lichen.maxElevationMeters = 1200.0f;
    lichen.preferredSlope = 0.90f;
    lichen.slopeTolerance = 1.50f;
    lichen.moisturePreference = 0.25f;
    lichen.moistureTolerance = 0.70f;
    lichen.waterProximityPreference = 0.20f;
    lichen.waterProximityTolerance = 1.0f;
    lichen.rockExposurePreference = 0.80f;
    lichen.rockExposureTolerance = 0.55f;
    lichen.soilDepthPreference = 0.15f;
    lichen.soilDepthTolerance = 0.70f;
    lichen.ridgeValleyPreference = 0.55f;
    lichen.ridgeValleyTolerance = 1.2f;
    lichen.rockHardnessPreference = 0.65f;
    lichen.rockHardnessTolerance = 0.8f;
    lichen.geologicalClassWeights =
        geo(0.70f, 1.0f, 0.70f, 0.05f, 0.15f, 0.50f, 0.05f);
    lichen.soilClassWeights =
        soil(0.95f, 0.40f, 0.15f, 0.60f, 0.05f, 0.08f);
    lichen.formationClassWeights =
        formation(0.70f, 0.35f, 0.30f, 0.95f, 1.0f, 1.0f, 0.25f, 0.85f);
    lichen.baseDensity = 0.28f;
    lichen.maxDensity = 0.60f;
    lichen.minSpacing = 4.0f;
    lichen.clustering = 0.65f;
    lichen.temperaturePreferenceC = 2.0f;
    lichen.temperatureToleranceC = 34.0f;
    lichen.precipitationPreference = 0.28f;
    lichen.precipitationTolerance = 1.10f;
    lichen.windExposurePreference = 0.72f;
    lichen.windExposureTolerance = 1.10f;
    lichen.snowTolerance = 0.90f;
    lichen.climateInfluence = 0.60f;
    lichen.preferredScaleMeters = 70.0f;
    lichen.sanitize();
    profiles.push_back(lichen);

    return profiles;
}

} // namespace

const std::vector<VegetationProfile>& defaultVegetationProfiles() {
    static const std::vector<VegetationProfile> profiles = buildCatalog();
    return profiles;
}

std::size_t vegetationProfileIndexById(const char* id) {
    if (id == nullptr) return defaultVegetationProfiles().size();
    const auto& profiles = defaultVegetationProfiles();
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        if (profiles[i].id == id) return i;
    }
    return profiles.size();
}
