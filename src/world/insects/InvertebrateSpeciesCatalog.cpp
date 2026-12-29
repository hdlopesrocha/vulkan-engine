#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"

#include <string>

namespace {
InvertebrateSpeciesProfile baseProfile(
    const char* id, const char* common, const char* scientific,
    InvertebrateCategory category, InvertebrateRepresentation representation) {
    InvertebrateSpeciesProfile p;
    p.id = id;
    p.commonName = common;
    p.scientificName = scientific;
    p.category = category;
    p.representation = representation;
    return p;
}

std::vector<InvertebrateSpeciesProfile> buildCatalogue() {
    std::vector<InvertebrateSpeciesProfile> p;

    // 1. Honeybee colony pollinator.
    InvertebrateSpeciesProfile honeybee = baseProfile(
        "honeybee", "Western Honeybee", "Apis mellifera",
        InvertebrateCategory::Bee, InvertebrateRepresentation::Colony);
    honeybee.activityPattern = InvertebrateActivityPattern::Diurnal;
    honeybee.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "alpine_heath",
        "riparian_willow", "temperate_broadleaf_oak", "holm_oak_scrub"};
    honeybee.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "red_fox", "mallard_duck"};
    honeybee.bodyLengthMeters = 0.014f;
    honeybee.bodyHeightMeters = 0.008f;
    honeybee.bodyMassKg = 0.00011f;
    honeybee.wingSpanMeters = 0.022f;
    honeybee.hasWings = true;
    honeybee.bodyColor = {0.72f, 0.48f, 0.12f};
    honeybee.secondaryColor = {0.18f, 0.14f, 0.08f};
    honeybee.accentColor = {0.88f, 0.76f, 0.30f};
    honeybee.minActivityTemperatureC = 9.0f;
    honeybee.preferredMinTemperatureC = 18.0f;
    honeybee.preferredMaxTemperatureC = 30.0f;
    honeybee.maxActivityTemperatureC = 40.0f;
    honeybee.maxWindExposure = 0.55f;
    honeybee.maxPrecipitation = 0.45f;
    honeybee.activitySeasonStart = 0.18f;
    honeybee.activitySeasonEnd = 0.82f;
    honeybee.overwinteringSurvival = 0.75f;
    honeybee.flightSpeedMps = 6.0f;
    honeybee.forageRangeMeters = 260.0f;
    honeybee.colonyForagingRadiusMeters = 260.0f;
    honeybee.nectarPreference = 0.90f;
    honeybee.pollenPreference = 0.75f;
    honeybee.pollinationEfficiency = 0.95f;
    honeybee.flowerConstancy = 0.85f;
    honeybee.colonyFoundingWorkers = 55.0f;
    honeybee.colonyMaxWorkers = 900.0f;
    honeybee.colonyForageRate = 0.18f;
    honeybee.colonyFoodCapacity = 60.0f;
    honeybee.colonyBroodRate = 0.11f;
    honeybee.colonyMortalityRate = 0.04f;
    honeybee.colonySwarmThreshold = 0.80f;
    honeybee.baseDensityPerSquareKm = 1.2f;
    honeybee.generationYears = 0.20f;
    honeybee.maturityYears = 0.06f;
    honeybee.fecundity = 4.0f;
    honeybee.sanitize();
    p.push_back(honeybee);

    // 2. Bumblebee colony pollinator.
    InvertebrateSpeciesProfile bumblebee = baseProfile(
        "bumblebee", "Buff-tailed Bumblebee", "Bombus terrestris",
        InvertebrateCategory::Bee, InvertebrateRepresentation::Colony);
    bumblebee.activityPattern = InvertebrateActivityPattern::Diurnal;
    bumblebee.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "alpine_heath",
        "riparian_willow"};
    bumblebee.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "red_fox"};
    bumblebee.bodyLengthMeters = 0.020f;
    bumblebee.bodyHeightMeters = 0.012f;
    bumblebee.bodyMassKg = 0.00022f;
    bumblebee.wingSpanMeters = 0.035f;
    bumblebee.hasWings = true;
    bumblebee.bodyColor = {0.78f, 0.56f, 0.12f};
    bumblebee.secondaryColor = {0.15f, 0.12f, 0.08f};
    bumblebee.accentColor = {0.95f, 0.90f, 0.75f};
    bumblebee.minActivityTemperatureC = 4.0f;
    bumblebee.preferredMinTemperatureC = 12.0f;
    bumblebee.preferredMaxTemperatureC = 25.0f;
    bumblebee.maxActivityTemperatureC = 37.0f;
    bumblebee.maxWindExposure = 0.65f;
    bumblebee.maxPrecipitation = 0.50f;
    bumblebee.activitySeasonStart = 0.12f;
    bumblebee.activitySeasonEnd = 0.88f;
    bumblebee.overwinteringSurvival = 0.20f;
    bumblebee.flightSpeedMps = 4.5f;
    bumblebee.forageRangeMeters = 220.0f;
    bumblebee.colonyForagingRadiusMeters = 220.0f;
    bumblebee.nectarPreference = 0.85f;
    bumblebee.pollenPreference = 0.95f;
    bumblebee.pollinationEfficiency = 0.92f;
    bumblebee.flowerConstancy = 0.75f;
    bumblebee.colonyFoundingWorkers = 18.0f;
    bumblebee.colonyMaxWorkers = 260.0f;
    bumblebee.colonyForageRate = 0.14f;
    bumblebee.colonyFoodCapacity = 24.0f;
    bumblebee.colonyBroodRate = 0.14f;
    bumblebee.colonyMortalityRate = 0.06f;
    bumblebee.colonySwarmThreshold = 0.85f;
    bumblebee.baseDensityPerSquareKm = 2.0f;
    bumblebee.generationYears = 0.25f;
    bumblebee.maturityYears = 0.07f;
    bumblebee.fecundity = 5.0f;
    bumblebee.sanitize();
    p.push_back(bumblebee);

    // 3. Meadow butterfly individual pollinator.
    InvertebrateSpeciesProfile butterfly = baseProfile(
        "meadow_butterfly", "Meadow Butterfly", "Maniola jurtina",
        InvertebrateCategory::ButterflyMoth,
        InvertebrateRepresentation::Individual);
    butterfly.activityPattern = InvertebrateActivityPattern::Diurnal;
    butterfly.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "alpine_heath"};
    butterfly.consumedByWildlifeSpeciesIds = {
        "pheasant", "mallard_duck", "hedgehog", "common_frog",
        "common_lizard", "common_hawk", "red_fox"};
    butterfly.bodyLengthMeters = 0.028f;
    butterfly.bodyHeightMeters = 0.012f;
    butterfly.bodyMassKg = 0.00028f;
    butterfly.wingSpanMeters = 0.055f;
    butterfly.hasWings = true;
    butterfly.bodyColor = {0.72f, 0.42f, 0.14f};
    butterfly.secondaryColor = {0.42f, 0.26f, 0.12f};
    butterfly.accentColor = {0.92f, 0.78f, 0.30f};
    butterfly.minActivityTemperatureC = 10.0f;
    butterfly.preferredMinTemperatureC = 17.0f;
    butterfly.preferredMaxTemperatureC = 29.0f;
    butterfly.maxActivityTemperatureC = 38.0f;
    butterfly.maxWindExposure = 0.55f;
    butterfly.maxPrecipitation = 0.35f;
    butterfly.activitySeasonStart = 0.22f;
    butterfly.activitySeasonEnd = 0.78f;
    butterfly.flightSpeedMps = 2.6f;
    butterfly.walkSpeedMps = 0.12f;
    butterfly.maxFlightAltitudeMeters = 3.0f;
    butterfly.forageRangeMeters = 120.0f;
    butterfly.nectarPreference = 0.95f;
    butterfly.pollenPreference = 0.25f;
    butterfly.pollinationEfficiency = 0.62f;
    butterfly.flowerConstancy = 0.55f;
    butterfly.feedingRateKgPerDay = 0.0002f;
    butterfly.baseDensityPerSquareKm = 160.0f;
    butterfly.maxPopulationPerCell = 120.0f;
    butterfly.growthRate = 0.55f;
    butterfly.mortalityRate = 0.22f;
    butterfly.generationYears = 0.35f;
    butterfly.maturityYears = 0.10f;
    butterfly.fecundity = 18.0f;
    butterfly.sanitize();
    p.push_back(butterfly);

    // 4. Nocturnal hawkmoth pollinator.
    InvertebrateSpeciesProfile hawkmoth = baseProfile(
        "hawkmoth", "Hummingbird Hawkmoth", "Macroglossum stellatarum",
        InvertebrateCategory::ButterflyMoth,
        InvertebrateRepresentation::Individual);
    hawkmoth.activityPattern = InvertebrateActivityPattern::Crepuscular;
    hawkmoth.hostPlantSpeciesIds = {
        "mediterranean_scrub", "alpine_heath", "riparian_willow"};
    hawkmoth.consumedByWildlifeSpeciesIds = {
        "common_hawk", "red_fox", "hedgehog"};
    hawkmoth.bodyLengthMeters = 0.045f;
    hawkmoth.bodyHeightMeters = 0.020f;
    hawkmoth.bodyMassKg = 0.00065f;
    hawkmoth.wingSpanMeters = 0.095f;
    hawkmoth.hasWings = true;
    hawkmoth.bodyColor = {0.42f, 0.38f, 0.30f};
    hawkmoth.secondaryColor = {0.72f, 0.60f, 0.42f};
    hawkmoth.accentColor = {0.92f, 0.72f, 0.38f};
    hawkmoth.minActivityTemperatureC = 12.0f;
    hawkmoth.preferredMinTemperatureC = 18.0f;
    hawkmoth.preferredMaxTemperatureC = 30.0f;
    hawkmoth.maxActivityTemperatureC = 39.0f;
    hawkmoth.maxWindExposure = 0.45f;
    hawkmoth.maxPrecipitation = 0.30f;
    hawkmoth.activitySeasonStart = 0.25f;
    hawkmoth.activitySeasonEnd = 0.80f;
    hawkmoth.flightSpeedMps = 5.0f;
    hawkmoth.forageRangeMeters = 180.0f;
    hawkmoth.nectarPreference = 1.0f;
    hawkmoth.pollenPreference = 0.20f;
    hawkmoth.pollinationEfficiency = 0.78f;
    hawkmoth.flowerConstancy = 0.70f;
    hawkmoth.feedingRateKgPerDay = 0.0004f;
    hawkmoth.baseDensityPerSquareKm = 40.0f;
    hawkmoth.maxPopulationPerCell = 50.0f;
    hawkmoth.growthRate = 0.50f;
    hawkmoth.mortalityRate = 0.20f;
    hawkmoth.generationYears = 0.40f;
    hawkmoth.maturityYears = 0.12f;
    hawkmoth.fecundity = 22.0f;
    hawkmoth.sanitize();
    p.push_back(hawkmoth);

    // 5. Hoverfly pollinating insect.
    InvertebrateSpeciesProfile hoverfly = baseProfile(
        "hoverfly", "Marmalade Hoverfly", "Episyrphus balteatus",
        InvertebrateCategory::PollinatingInsect,
        InvertebrateRepresentation::Individual);
    hoverfly.activityPattern = InvertebrateActivityPattern::Diurnal;
    hoverfly.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "alpine_heath"};
    hoverfly.consumedByWildlifeSpeciesIds = {
        "common_frog", "common_lizard", "pheasant", "common_hawk"};
    hoverfly.bodyLengthMeters = 0.012f;
    hoverfly.bodyHeightMeters = 0.006f;
    hoverfly.bodyMassKg = 0.00005f;
    hoverfly.wingSpanMeters = 0.020f;
    hoverfly.hasWings = true;
    hoverfly.bodyColor = {0.85f, 0.45f, 0.10f};
    hoverfly.secondaryColor = {0.15f, 0.12f, 0.08f};
    hoverfly.accentColor = {0.95f, 0.85f, 0.40f};
    hoverfly.minActivityTemperatureC = 8.0f;
    hoverfly.preferredMinTemperatureC = 15.0f;
    hoverfly.preferredMaxTemperatureC = 28.0f;
    hoverfly.maxActivityTemperatureC = 38.0f;
    hoverfly.maxWindExposure = 0.60f;
    hoverfly.maxPrecipitation = 0.45f;
    hoverfly.activitySeasonStart = 0.15f;
    hoverfly.activitySeasonEnd = 0.85f;
    hoverfly.flightSpeedMps = 3.2f;
    hoverfly.forageRangeMeters = 110.0f;
    hoverfly.nectarPreference = 0.85f;
    hoverfly.pollenPreference = 0.70f;
    hoverfly.pollinationEfficiency = 0.58f;
    hoverfly.flowerConstancy = 0.45f;
    hoverfly.feedingRateKgPerDay = 0.00008f;
    hoverfly.baseDensityPerSquareKm = 260.0f;
    hoverfly.maxPopulationPerCell = 160.0f;
    hoverfly.growthRate = 0.90f;
    hoverfly.mortalityRate = 0.25f;
    hoverfly.generationYears = 0.20f;
    hoverfly.maturityYears = 0.05f;
    hoverfly.fecundity = 35.0f;
    hoverfly.sanitize();
    p.push_back(hoverfly);

    // 6. Flower beetle pollinator (Beetle category).
    InvertebrateSpeciesProfile flowerBeetle = baseProfile(
        "flower_beetle", "Rose Chafer", "Cetonia aurata",
        InvertebrateCategory::Beetle,
        InvertebrateRepresentation::Individual);
    flowerBeetle.activityPattern = InvertebrateActivityPattern::Diurnal;
    flowerBeetle.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "alpine_heath",
        "riparian_willow"};
    flowerBeetle.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "common_frog", "common_lizard", "red_fox"};
    flowerBeetle.bodyLengthMeters = 0.022f;
    flowerBeetle.bodyHeightMeters = 0.014f;
    flowerBeetle.bodyMassKg = 0.00045f;
    flowerBeetle.wingSpanMeters = 0.045f;
    flowerBeetle.hasWings = true;
    flowerBeetle.bodyColor = {0.22f, 0.52f, 0.24f};
    flowerBeetle.secondaryColor = {0.72f, 0.66f, 0.28f};
    flowerBeetle.accentColor = {0.85f, 0.78f, 0.40f};
    flowerBeetle.minActivityTemperatureC = 10.0f;
    flowerBeetle.preferredMinTemperatureC = 17.0f;
    flowerBeetle.preferredMaxTemperatureC = 29.0f;
    flowerBeetle.maxActivityTemperatureC = 38.0f;
    flowerBeetle.maxWindExposure = 0.65f;
    flowerBeetle.maxPrecipitation = 0.45f;
    flowerBeetle.activitySeasonStart = 0.22f;
    flowerBeetle.activitySeasonEnd = 0.78f;
    flowerBeetle.flightSpeedMps = 2.8f;
    flowerBeetle.walkSpeedMps = 0.15f;
    flowerBeetle.forageRangeMeters = 100.0f;
    flowerBeetle.nectarPreference = 0.65f;
    flowerBeetle.pollenPreference = 0.95f;
    flowerBeetle.pollinationEfficiency = 0.66f;
    flowerBeetle.flowerConstancy = 0.50f;
    flowerBeetle.flowerHerbivoryRate = 0.18f;
    flowerBeetle.feedingRateKgPerDay = 0.00025f;
    flowerBeetle.baseDensityPerSquareKm = 90.0f;
    flowerBeetle.maxPopulationPerCell = 70.0f;
    flowerBeetle.growthRate = 0.60f;
    flowerBeetle.mortalityRate = 0.20f;
    flowerBeetle.generationYears = 0.45f;
    flowerBeetle.maturityYears = 0.15f;
    flowerBeetle.fecundity = 16.0f;
    flowerBeetle.sanitize();
    p.push_back(flowerBeetle);

    // 7. Ant colony forager/scavenger/predator.
    InvertebrateSpeciesProfile ant = baseProfile(
        "ant_colony", "Red Wood Ant", "Formica rufa",
        InvertebrateCategory::Ant, InvertebrateRepresentation::Colony);
    ant.activityPattern = InvertebrateActivityPattern::Diurnal;
    ant.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "temperate_broadleaf_oak",
        "holm_oak_scrub"};
    ant.preySpeciesIds = {"aphid"};
    ant.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "common_lizard", "common_frog", "red_fox",
        "wild_boar"};
    ant.bodyLengthMeters = 0.008f;
    ant.bodyHeightMeters = 0.005f;
    ant.bodyMassKg = 0.000025f;
    ant.hasWings = false;
    ant.bodyColor = {0.36f, 0.20f, 0.10f};
    ant.secondaryColor = {0.20f, 0.12f, 0.07f};
    ant.accentColor = {0.62f, 0.34f, 0.16f};
    ant.minActivityTemperatureC = 7.0f;
    ant.preferredMinTemperatureC = 15.0f;
    ant.preferredMaxTemperatureC = 28.0f;
    ant.maxActivityTemperatureC = 36.0f;
    ant.maxWindExposure = 0.65f;
    ant.maxPrecipitation = 0.50f;
    ant.activitySeasonStart = 0.16f;
    ant.activitySeasonEnd = 0.82f;
    ant.overwinteringSurvival = 0.70f;
    ant.flightSpeedMps = 0.0f;
    ant.walkSpeedMps = 0.25f;
    ant.forageRangeMeters = 130.0f;
    ant.colonyForagingRadiusMeters = 130.0f;
    ant.nectarPreference = 0.35f;
    ant.pollenPreference = 0.05f;
    ant.predationRate = 0.20f;
    ant.decompositionRate = 0.22f;
    ant.feedingRateKgPerDay = 0.00008f;
    ant.colonyFoundingWorkers = 90.0f;
    ant.colonyMaxWorkers = 2200.0f;
    ant.colonyForageRate = 0.16f;
    ant.colonyFoodCapacity = 35.0f;
    ant.colonyBroodRate = 0.09f;
    ant.colonyMortalityRate = 0.04f;
    ant.colonySwarmThreshold = 0.85f;
    ant.baseDensityPerSquareKm = 3.0f;
    ant.generationYears = 0.30f;
    ant.maturityYears = 0.10f;
    ant.fecundity = 6.0f;
    ant.sanitize();
    p.push_back(ant);

    // 8. Aphid spatial herbivore population.
    InvertebrateSpeciesProfile aphid = baseProfile(
        "aphid", "Black Bean Aphid", "Aphis fabae",
        InvertebrateCategory::HerbivorousInsect,
        InvertebrateRepresentation::SpatialPopulation);
    aphid.activityPattern = InvertebrateActivityPattern::Cathemeral;
    aphid.hostPlantSpeciesIds = {
        "grassland_meadow", "mediterranean_scrub", "riparian_willow",
        "temperate_broadleaf_oak", "holm_oak_scrub"};
    aphid.consumedByWildlifeSpeciesIds = {};
    aphid.bodyLengthMeters = 0.0025f;
    aphid.bodyHeightMeters = 0.0015f;
    aphid.bodyMassKg = 0.0000007f;
    aphid.bodyColor = {0.16f, 0.18f, 0.10f};
    aphid.secondaryColor = {0.26f, 0.30f, 0.16f};
    aphid.accentColor = {0.30f, 0.34f, 0.18f};
    aphid.minActivityTemperatureC = 6.0f;
    aphid.preferredMinTemperatureC = 16.0f;
    aphid.preferredMaxTemperatureC = 28.0f;
    aphid.maxActivityTemperatureC = 36.0f;
    aphid.maxWindExposure = 0.85f;
    aphid.maxPrecipitation = 0.75f;
    aphid.activitySeasonStart = 0.12f;
    aphid.activitySeasonEnd = 0.90f;
    aphid.overwinteringSurvival = 0.15f;
    aphid.leafHerbivoryRate = 0.42f;
    aphid.rootHerbivoryRate = 0.10f;
    aphid.feedingRateKgPerDay = 0.0000008f;
    aphid.baseDensityPerSquareKm = 45000.0f;
    aphid.maxPopulationPerCell = 60000.0f;
    aphid.growthRate = 2.6f;
    aphid.mortalityRate = 0.55f;
    aphid.generationYears = 0.06f;
    aphid.maturityYears = 0.02f;
    aphid.fecundity = 12.0f;
    aphid.sanitize();
    p.push_back(aphid);

    // 9. Grasshopper herbivore individual.
    InvertebrateSpeciesProfile grasshopper = baseProfile(
        "grasshopper", "Common Grasshopper", "Chorthippus parallelus",
        InvertebrateCategory::HerbivorousInsect,
        InvertebrateRepresentation::Individual);
    grasshopper.activityPattern = InvertebrateActivityPattern::Diurnal;
    grasshopper.hostPlantSpeciesIds = {
        "grassland_meadow", "alpine_heath", "mediterranean_scrub"};
    grasshopper.consumedByWildlifeSpeciesIds = {
        "pheasant", "mallard_duck", "hedgehog", "common_frog",
        "common_lizard", "common_hawk", "red_fox"};
    grasshopper.bodyLengthMeters = 0.022f;
    grasshopper.bodyHeightMeters = 0.010f;
    grasshopper.bodyMassKg = 0.00035f;
    grasshopper.wingSpanMeters = 0.035f;
    grasshopper.hasWings = true;
    grasshopper.bodyColor = {0.34f, 0.46f, 0.16f};
    grasshopper.secondaryColor = {0.54f, 0.60f, 0.24f};
    grasshopper.accentColor = {0.22f, 0.26f, 0.10f};
    grasshopper.minActivityTemperatureC = 12.0f;
    grasshopper.preferredMinTemperatureC = 18.0f;
    grasshopper.preferredMaxTemperatureC = 31.0f;
    grasshopper.maxActivityTemperatureC = 40.0f;
    grasshopper.maxWindExposure = 0.70f;
    grasshopper.maxPrecipitation = 0.45f;
    grasshopper.activitySeasonStart = 0.25f;
    grasshopper.activitySeasonEnd = 0.78f;
    grasshopper.flightSpeedMps = 2.0f;
    grasshopper.walkSpeedMps = 0.25f;
    grasshopper.forageRangeMeters = 70.0f;
    grasshopper.leafHerbivoryRate = 0.55f;
    grasshopper.flowerHerbivoryRate = 0.25f;
    grasshopper.feedingRateKgPerDay = 0.0009f;
    grasshopper.baseDensityPerSquareKm = 220.0f;
    grasshopper.maxPopulationPerCell = 100.0f;
    grasshopper.growthRate = 0.70f;
    grasshopper.mortalityRate = 0.22f;
    grasshopper.generationYears = 0.45f;
    grasshopper.maturityYears = 0.12f;
    grasshopper.fecundity = 14.0f;
    grasshopper.sanitize();
    p.push_back(grasshopper);

    // 10. Ladybird predatory insect.
    InvertebrateSpeciesProfile ladybird = baseProfile(
        "ladybird", "Seven-spot Ladybird", "Coccinella septempunctata",
        InvertebrateCategory::PredatoryInsect,
        InvertebrateRepresentation::Individual);
    ladybird.activityPattern = InvertebrateActivityPattern::Diurnal;
    ladybird.preySpeciesIds = {"aphid"};
    ladybird.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "common_frog", "common_lizard", "common_hawk",
        "red_fox"};
    ladybird.bodyLengthMeters = 0.008f;
    ladybird.bodyHeightMeters = 0.005f;
    ladybird.bodyMassKg = 0.000035f;
    ladybird.wingSpanMeters = 0.016f;
    ladybird.hasWings = true;
    ladybird.bodyColor = {0.78f, 0.12f, 0.08f};
    ladybird.secondaryColor = {0.12f, 0.10f, 0.10f};
    ladybird.accentColor = {0.95f, 0.88f, 0.72f};
    ladybird.minActivityTemperatureC = 10.0f;
    ladybird.preferredMinTemperatureC = 16.0f;
    ladybird.preferredMaxTemperatureC = 29.0f;
    ladybird.maxActivityTemperatureC = 37.0f;
    ladybird.maxWindExposure = 0.65f;
    ladybird.maxPrecipitation = 0.40f;
    ladybird.activitySeasonStart = 0.18f;
    ladybird.activitySeasonEnd = 0.80f;
    ladybird.flightSpeedMps = 2.5f;
    ladybird.walkSpeedMps = 0.15f;
    ladybird.forageRangeMeters = 60.0f;
    ladybird.predationRate = 0.75f;
    ladybird.feedingRateKgPerDay = 0.00006f;
    ladybird.baseDensityPerSquareKm = 70.0f;
    ladybird.maxPopulationPerCell = 40.0f;
    ladybird.growthRate = 0.55f;
    ladybird.mortalityRate = 0.18f;
    ladybird.generationYears = 0.35f;
    ladybird.maturityYears = 0.10f;
    ladybird.fecundity = 18.0f;
    ladybird.sanitize();
    p.push_back(ladybird);

    // 11. Ground beetle predator.
    InvertebrateSpeciesProfile groundBeetle = baseProfile(
        "ground_beetle", "Common Ground Beetle", "Carabus nemoralis",
        InvertebrateCategory::PredatoryInsect,
        InvertebrateRepresentation::Individual);
    groundBeetle.activityPattern = InvertebrateActivityPattern::Nocturnal;
    groundBeetle.preySpeciesIds = {"aphid", "woodlouse"};
    groundBeetle.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "common_frog", "common_lizard", "red_fox"};
    groundBeetle.bodyLengthMeters = 0.026f;
    groundBeetle.bodyHeightMeters = 0.012f;
    groundBeetle.bodyMassKg = 0.00055f;
    groundBeetle.wingSpanMeters = 0.0f;
    groundBeetle.hasWings = false;
    groundBeetle.bodyColor = {0.14f, 0.16f, 0.12f};
    groundBeetle.secondaryColor = {0.30f, 0.24f, 0.14f};
    groundBeetle.accentColor = {0.42f, 0.36f, 0.18f};
    groundBeetle.minActivityTemperatureC = 6.0f;
    groundBeetle.preferredMinTemperatureC = 13.0f;
    groundBeetle.preferredMaxTemperatureC = 25.0f;
    groundBeetle.maxActivityTemperatureC = 34.0f;
    groundBeetle.maxWindExposure = 0.80f;
    groundBeetle.maxPrecipitation = 0.70f;
    groundBeetle.activitySeasonStart = 0.12f;
    groundBeetle.activitySeasonEnd = 0.88f;
    groundBeetle.flightSpeedMps = 0.0f;
    groundBeetle.walkSpeedMps = 0.30f;
    groundBeetle.forageRangeMeters = 80.0f;
    groundBeetle.predationRate = 0.65f;
    groundBeetle.feedingRateKgPerDay = 0.00035f;
    groundBeetle.baseDensityPerSquareKm = 45.0f;
    groundBeetle.maxPopulationPerCell = 30.0f;
    groundBeetle.growthRate = 0.45f;
    groundBeetle.mortalityRate = 0.16f;
    groundBeetle.generationYears = 0.55f;
    groundBeetle.maturityYears = 0.18f;
    groundBeetle.fecundity = 12.0f;
    groundBeetle.sanitize();
    p.push_back(groundBeetle);

    // 12. Dung beetle decomposer.
    InvertebrateSpeciesProfile dungBeetle = baseProfile(
        "dung_beetle", "Dung Beetle", "Geotrupes stercorarius",
        InvertebrateCategory::DecomposerInsect,
        InvertebrateRepresentation::Individual);
    dungBeetle.activityPattern = InvertebrateActivityPattern::Crepuscular;
    dungBeetle.hostPlantSpeciesIds = {
        "grassland_meadow", "temperate_broadleaf_oak"};
    dungBeetle.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "red_fox", "wild_boar", "common_hawk"};
    dungBeetle.bodyLengthMeters = 0.018f;
    dungBeetle.bodyHeightMeters = 0.011f;
    dungBeetle.bodyMassKg = 0.00030f;
    dungBeetle.hasWings = true;
    dungBeetle.wingSpanMeters = 0.035f;
    dungBeetle.bodyColor = {0.12f, 0.14f, 0.10f};
    dungBeetle.secondaryColor = {0.22f, 0.26f, 0.16f};
    dungBeetle.accentColor = {0.30f, 0.34f, 0.20f};
    dungBeetle.minActivityTemperatureC = 8.0f;
    dungBeetle.preferredMinTemperatureC = 15.0f;
    dungBeetle.preferredMaxTemperatureC = 27.0f;
    dungBeetle.maxActivityTemperatureC = 36.0f;
    dungBeetle.maxWindExposure = 0.70f;
    dungBeetle.maxPrecipitation = 0.55f;
    dungBeetle.activitySeasonStart = 0.20f;
    dungBeetle.activitySeasonEnd = 0.82f;
    dungBeetle.flightSpeedMps = 2.2f;
    dungBeetle.walkSpeedMps = 0.12f;
    dungBeetle.forageRangeMeters = 90.0f;
    dungBeetle.decompositionRate = 0.70f;
    dungBeetle.soilProcessingRate = 0.30f;
    dungBeetle.decompositionEfficiency = 0.55f;
    dungBeetle.mineralizationFraction = 0.07f;
    dungBeetle.organicCarbonFraction = 0.24f;
    dungBeetle.feedingRateKgPerDay = 0.0005f;
    dungBeetle.baseDensityPerSquareKm = 90.0f;
    dungBeetle.maxPopulationPerCell = 60.0f;
    dungBeetle.growthRate = 0.55f;
    dungBeetle.mortalityRate = 0.18f;
    dungBeetle.generationYears = 0.40f;
    dungBeetle.maturityYears = 0.12f;
    dungBeetle.fecundity = 10.0f;
    dungBeetle.sanitize();
    p.push_back(dungBeetle);

    // 13. Woodlouse decomposer spatial population.
    InvertebrateSpeciesProfile woodlouse = baseProfile(
        "woodlouse", "Common Woodlouse", "Oniscus asellus",
        InvertebrateCategory::DecomposerInsect,
        InvertebrateRepresentation::SpatialPopulation);
    woodlouse.activityPattern = InvertebrateActivityPattern::Nocturnal;
    woodlouse.hostPlantSpeciesIds = {
        "temperate_broadleaf_oak", "holm_oak_scrub",
        "mediterranean_scrub", "grassland_meadow"};
    woodlouse.consumedByWildlifeSpeciesIds = {
        "pheasant", "hedgehog", "common_frog", "common_lizard", "red_fox",
        "wild_boar"};
    woodlouse.bodyLengthMeters = 0.012f;
    woodlouse.bodyHeightMeters = 0.006f;
    woodlouse.bodyMassKg = 0.00012f;
    woodlouse.bodyColor = {0.40f, 0.38f, 0.32f};
    woodlouse.secondaryColor = {0.52f, 0.50f, 0.42f};
    woodlouse.accentColor = {0.24f, 0.22f, 0.18f};
    woodlouse.minActivityTemperatureC = 5.0f;
    woodlouse.preferredMinTemperatureC = 12.0f;
    woodlouse.preferredMaxTemperatureC = 24.0f;
    woodlouse.maxActivityTemperatureC = 32.0f;
    woodlouse.maxWindExposure = 0.80f;
    woodlouse.maxPrecipitation = 0.80f;
    woodlouse.activitySeasonStart = 0.10f;
    woodlouse.activitySeasonEnd = 0.90f;
    woodlouse.overwinteringSurvival = 0.45f;
    woodlouse.decompositionRate = 0.65f;
    woodlouse.decompositionEfficiency = 0.50f;
    woodlouse.mineralizationFraction = 0.06f;
    woodlouse.organicCarbonFraction = 0.28f;
    woodlouse.feedingRateKgPerDay = 0.00010f;
    woodlouse.baseDensityPerSquareKm = 2600.0f;
    woodlouse.maxPopulationPerCell = 3000.0f;
    woodlouse.growthRate = 0.80f;
    woodlouse.mortalityRate = 0.30f;
    woodlouse.generationYears = 0.30f;
    woodlouse.maturityYears = 0.10f;
    woodlouse.fecundity = 12.0f;
    woodlouse.sanitize();
    p.push_back(woodlouse);

    // 14. Carrion fly decomposer/scavenger.
    InvertebrateSpeciesProfile carrionFly = baseProfile(
        "carrion_fly", "Blue Bottle Fly", "Calliphora vicina",
        InvertebrateCategory::Fly,
        InvertebrateRepresentation::Individual);
    carrionFly.activityPattern = InvertebrateActivityPattern::Diurnal;
    carrionFly.hostPlantSpeciesIds.clear();
    carrionFly.consumedByWildlifeSpeciesIds = {
        "pheasant", "mallard_duck", "hedgehog", "common_frog",
        "common_lizard", "red_fox", "common_hawk"};
    carrionFly.bodyLengthMeters = 0.010f;
    carrionFly.bodyHeightMeters = 0.006f;
    carrionFly.bodyMassKg = 0.00006f;
    carrionFly.wingSpanMeters = 0.020f;
    carrionFly.hasWings = true;
    carrionFly.bodyColor = {0.10f, 0.18f, 0.24f};
    carrionFly.secondaryColor = {0.20f, 0.26f, 0.32f};
    carrionFly.accentColor = {0.36f, 0.42f, 0.46f};
    carrionFly.minActivityTemperatureC = 8.0f;
    carrionFly.preferredMinTemperatureC = 16.0f;
    carrionFly.preferredMaxTemperatureC = 29.0f;
    carrionFly.maxActivityTemperatureC = 38.0f;
    carrionFly.maxWindExposure = 0.60f;
    carrionFly.maxPrecipitation = 0.50f;
    carrionFly.activitySeasonStart = 0.16f;
    carrionFly.activitySeasonEnd = 0.86f;
    carrionFly.flightSpeedMps = 4.0f;
    carrionFly.forageRangeMeters = 140.0f;
    carrionFly.decompositionRate = 0.72f;
    carrionFly.decompositionEfficiency = 0.48f;
    carrionFly.mineralizationFraction = 0.065f;
    carrionFly.organicCarbonFraction = 0.22f;
    carrionFly.feedingRateKgPerDay = 0.00012f;
    carrionFly.baseDensityPerSquareKm = 180.0f;
    carrionFly.maxPopulationPerCell = 100.0f;
    carrionFly.growthRate = 0.95f;
    carrionFly.mortalityRate = 0.30f;
    carrionFly.generationYears = 0.16f;
    carrionFly.maturityYears = 0.04f;
    carrionFly.fecundity = 40.0f;
    carrionFly.sanitize();
    p.push_back(carrionFly);

    // 15. Earthworm soil organism field.
    InvertebrateSpeciesProfile earthworm = baseProfile(
        "earthworm", "Common Earthworm", "Lumbricus terrestris",
        InvertebrateCategory::Earthworm,
        InvertebrateRepresentation::SoilField);
    earthworm.activityPattern = InvertebrateActivityPattern::Cathemeral;
    earthworm.hostPlantSpeciesIds = {
        "grassland_meadow", "temperate_broadleaf_oak",
        "mediterranean_scrub", "holm_oak_scrub"};
    earthworm.consumedByWildlifeSpeciesIds = {
        "pheasant", "mallard_duck", "hedgehog", "red_fox", "wild_boar",
        "common_frog"};
    earthworm.bodyLengthMeters = 0.12f;
    earthworm.bodyHeightMeters = 0.01f;
    earthworm.bodyMassKg = 0.0035f;
    earthworm.bodyColor = {0.46f, 0.32f, 0.28f};
    earthworm.secondaryColor = {0.58f, 0.44f, 0.38f};
    earthworm.accentColor = {0.32f, 0.22f, 0.18f};
    earthworm.minActivityTemperatureC = 2.0f;
    earthworm.preferredMinTemperatureC = 8.0f;
    earthworm.preferredMaxTemperatureC = 20.0f;
    earthworm.maxActivityTemperatureC = 29.0f;
    earthworm.preferredMoistureMin = 0.25f;
    earthworm.preferredMoistureMax = 0.95f;
    earthworm.droughtTolerance = 0.15f;
    earthworm.frostTolerance = 0.35f;
    earthworm.activitySeasonStart = 0.08f;
    earthworm.activitySeasonEnd = 0.92f;
    earthworm.overwinteringSurvival = 0.55f;
    earthworm.decompositionRate = 0.55f;
    earthworm.soilProcessingRate = 0.85f;
    earthworm.decompositionEfficiency = 0.45f;
    earthworm.mineralizationFraction = 0.08f;
    earthworm.organicCarbonFraction = 0.30f;
    earthworm.soilDisturbanceRate = 0.65f;
    earthworm.baseSoilBiomassKgPerCell = 2.8f;
    earthworm.earthwormActivityRate = 1.0f;
    earthworm.baseDensityPerSquareKm = 35000.0f;
    earthworm.growthRate = 0.35f;
    earthworm.mortalityRate = 0.18f;
    earthworm.generationYears = 0.80f;
    earthworm.maturityYears = 0.45f;
    earthworm.fecundity = 4.0f;
    earthworm.sanitize();
    p.push_back(earthworm);

    // 16. Soil bacteria aggregate field.
    InvertebrateSpeciesProfile bacteria = baseProfile(
        "soil_bacteria", "Soil Bacteria", "Bacillus spp.",
        InvertebrateCategory::SoilMicroorganism,
        InvertebrateRepresentation::SoilField);
    bacteria.activityPattern = InvertebrateActivityPattern::Cathemeral;
    bacteria.hostPlantSpeciesIds.clear();
    bacteria.consumedByWildlifeSpeciesIds.clear();
    bacteria.bodyLengthMeters = 0.000002f;
    bacteria.bodyHeightMeters = 0.000002f;
    bacteria.bodyMassKg = 1.0e-15f;
    bacteria.bodyColor = {0.55f, 0.46f, 0.36f};
    bacteria.secondaryColor = {0.66f, 0.58f, 0.42f};
    bacteria.accentColor = {0.42f, 0.34f, 0.26f};
    bacteria.minActivityTemperatureC = 1.0f;
    bacteria.preferredMinTemperatureC = 12.0f;
    bacteria.preferredMaxTemperatureC = 32.0f;
    bacteria.maxActivityTemperatureC = 48.0f;
    bacteria.preferredMoistureMin = 0.15f;
    bacteria.preferredMoistureMax = 0.90f;
    bacteria.droughtTolerance = 0.30f;
    bacteria.frostTolerance = 0.25f;
    bacteria.activitySeasonStart = 0.0f;
    bacteria.activitySeasonEnd = 1.0f;
    bacteria.overwinteringSurvival = 0.55f;
    bacteria.decompositionRate = 0.90f;
    bacteria.decompositionEfficiency = 0.55f;
    bacteria.mineralizationFraction = 0.10f;
    bacteria.organicCarbonFraction = 0.22f;
    bacteria.baseSoilBiomassKgPerCell = 4.0f;
    bacteria.microbeActivityRate = 1.0f;
    bacteria.growthRate = 0.65f;
    bacteria.mortalityRate = 0.25f;
    bacteria.generationYears = 0.02f;
    bacteria.maturityYears = 0.005f;
    bacteria.fecundity = 2.0f;
    bacteria.sanitize();
    p.push_back(bacteria);

    // 17. Saprotrophic soil fungi aggregate field.
    InvertebrateSpeciesProfile fungi = baseProfile(
        "soil_fungi", "Saprotrophic Soil Fungi", "Penicillium spp.",
        InvertebrateCategory::FungiMycorrhiza,
        InvertebrateRepresentation::SoilField);
    fungi.activityPattern = InvertebrateActivityPattern::Cathemeral;
    fungi.hostPlantSpeciesIds = {
        "temperate_broadleaf_oak", "mediterranean_cork_oak",
        "mediterranean_scrub", "grassland_meadow"};
    fungi.consumedByWildlifeSpeciesIds = {
        "wild_boar", "red_fox", "hedgehog"};
    fungi.bodyLengthMeters = 0.0001f;
    fungi.bodyHeightMeters = 0.0001f;
    fungi.bodyMassKg = 1.0e-9f;
    fungi.bodyColor = {0.72f, 0.66f, 0.54f};
    fungi.secondaryColor = {0.82f, 0.76f, 0.62f};
    fungi.accentColor = {0.54f, 0.46f, 0.36f};
    fungi.minActivityTemperatureC = 1.0f;
    fungi.preferredMinTemperatureC = 10.0f;
    fungi.preferredMaxTemperatureC = 26.0f;
    fungi.maxActivityTemperatureC = 38.0f;
    fungi.preferredMoistureMin = 0.20f;
    fungi.preferredMoistureMax = 0.95f;
    fungi.droughtTolerance = 0.20f;
    fungi.frostTolerance = 0.30f;
    fungi.activitySeasonStart = 0.0f;
    fungi.activitySeasonEnd = 1.0f;
    fungi.overwinteringSurvival = 0.60f;
    fungi.decompositionRate = 0.85f;
    fungi.decompositionEfficiency = 0.62f;
    fungi.mineralizationFraction = 0.075f;
    fungi.organicCarbonFraction = 0.34f;
    fungi.baseSoilBiomassKgPerCell = 1.8f;
    fungi.fungalActivityRate = 1.0f;
    fungi.growthRate = 0.55f;
    fungi.mortalityRate = 0.20f;
    fungi.generationYears = 0.10f;
    fungi.maturityYears = 0.03f;
    fungi.fecundity = 3.0f;
    fungi.sanitize();
    p.push_back(fungi);

    // 18. Mycorrhizal fungi spatial network.
    InvertebrateSpeciesProfile mycorrhiza = baseProfile(
        "mycorrhizal_fungi", "Mycorrhizal Fungi", "Glomus spp.",
        InvertebrateCategory::FungiMycorrhiza,
        InvertebrateRepresentation::FungalNetwork);
    mycorrhiza.activityPattern = InvertebrateActivityPattern::Cathemeral;
    mycorrhiza.hostPlantSpeciesIds = {
        "mediterranean_cork_oak", "temperate_broadleaf_oak",
        "montane_conifer", "riparian_willow", "holm_oak_scrub",
        "mediterranean_scrub", "grassland_meadow", "alpine_heath"};
    mycorrhiza.consumedByWildlifeSpeciesIds = {};
    mycorrhiza.bodyLengthMeters = 0.00005f;
    mycorrhiza.bodyHeightMeters = 0.00005f;
    mycorrhiza.bodyMassKg = 1.0e-10f;
    mycorrhiza.bodyColor = {0.70f, 0.58f, 0.48f};
    mycorrhiza.secondaryColor = {0.84f, 0.76f, 0.64f};
    mycorrhiza.accentColor = {0.52f, 0.42f, 0.32f};
    mycorrhiza.minActivityTemperatureC = 1.0f;
    mycorrhiza.preferredMinTemperatureC = 8.0f;
    mycorrhiza.preferredMaxTemperatureC = 24.0f;
    mycorrhiza.maxActivityTemperatureC = 35.0f;
    mycorrhiza.preferredMoistureMin = 0.18f;
    mycorrhiza.preferredMoistureMax = 0.95f;
    mycorrhiza.droughtTolerance = 0.18f;
    mycorrhiza.frostTolerance = 0.28f;
    mycorrhiza.activitySeasonStart = 0.0f;
    mycorrhiza.activitySeasonEnd = 1.0f;
    mycorrhiza.overwinteringSurvival = 0.60f;
    mycorrhiza.mycorrhizalGrowthRate = 0.45f;
    mycorrhiza.nutrientExchangeRate = 0.30f;
    mycorrhiza.mycorrhizalCompatibility = 0.85f;
    mycorrhiza.networkEdgeRadiusMeters = 72.0f;
    mycorrhiza.networkGrowthRate = 0.20f;
    mycorrhiza.networkDecayRate = 0.025f;
    mycorrhiza.baseSoilBiomassKgPerCell = 1.2f;
    mycorrhiza.fungalActivityRate = 0.85f;
    mycorrhiza.growthRate = 0.30f;
    mycorrhiza.mortalityRate = 0.12f;
    mycorrhiza.generationYears = 0.60f;
    mycorrhiza.maturityYears = 0.25f;
    mycorrhiza.fecundity = 2.0f;
    mycorrhiza.sanitize();
    p.push_back(mycorrhiza);

    return p;
}
} // namespace

const std::vector<InvertebrateSpeciesProfile>&
defaultInvertebrateSpeciesProfiles() {
    static const std::vector<InvertebrateSpeciesProfile> profiles =
        buildCatalogue();
    return profiles;
}

std::size_t invertebrateSpeciesIndexById(const char* id) {
    if (id == nullptr) return defaultInvertebrateSpeciesProfiles().size();
    const auto& profiles = defaultInvertebrateSpeciesProfiles();
    for (std::size_t i = 0; i < profiles.size(); ++i)
        if (profiles[i].id == id) return i;
    return profiles.size();
}
