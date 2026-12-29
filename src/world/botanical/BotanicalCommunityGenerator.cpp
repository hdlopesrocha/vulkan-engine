#include "src/world/botanical/BotanicalCommunityGenerator.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalEcologicalCatalog.hpp"

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float gauss(float x, float center, float width) {
    const float d = (x - center) / std::max(width, 1e-4f);
    return std::exp(-0.5f * d * d);
}

float band(float x, float lo, float hi, float softness = 0.12f) {
    if (x < lo - softness || x > hi + softness) return 0.0f;
    if (x >= lo && x <= hi) return 1.0f;
    if (x < lo) return clamp01((x - (lo - softness)) / softness);
    return clamp01(((hi + softness) - x) / softness);
}

float wave(float x, float z, float seed) {
    return 0.5f + 0.5f * (0.55f * std::sin(x * 0.37f + z * 0.19f + seed) +
                          0.30f * std::cos(x * 0.71f - z * 0.43f + seed * 1.7f) +
                          0.15f * std::sin(z * 1.13f + x * 0.29f - seed * 0.7f));
}

float stageIndex(BotanicalSuccessionStage stage) {
    return static_cast<float>(static_cast<int>(stage));
}

} // namespace

std::array<float, kBotanicalBiomeCount>
BotanicalCommunityGenerator::biomeWeights(
    const BotanicalHabitatSample& h) {
    std::array<float, kBotanicalBiomeCount> w{};
    const float temp = h.temperatureC;
    const float precip = h.annualPrecipitationMm;
    const float moist = h.soilMoisture;
    const float canopy = h.canopyCoverage;
    const float rock = h.rockCoverage;
    const float fertility = h.soilFertility;
    const float depth = h.soilDepth;
    const float water = h.waterProximity;

    // Continuous suitability bands; overlapping weights create transitions
    // rather than hard threshold biomes.
    w[static_cast<int>(BotanicalBiome::CorkOakWoodland)] =
        gauss(temp, 19.0f, 8.0f) * band(precip, 350.0f, 1050.0f, 250.0f) *
        band(moist, 0.15f, 0.62f, 0.18f) * band(h.slope, 0.0f, 0.42f) *
        (0.65f + 0.35f * canopy) * (0.6f + 0.4f * band(fertility, 0.2f, 0.9f));
    w[static_cast<int>(BotanicalBiome::HolmOakWoodland)] =
        gauss(temp, 21.0f, 9.0f) * band(precip, 240.0f, 900.0f, 220.0f) *
        band(moist, 0.10f, 0.55f, 0.16f) * band(h.slope, 0.0f, 0.55f) *
        (0.60f + 0.40f * band(rock, 0.0f, 0.4f)) * (0.6f + 0.4f * canopy);
    w[static_cast<int>(BotanicalBiome::MaritimePineForest)] =
        gauss(temp, 15.5f, 7.0f) * band(precip, 600.0f, 1400.0f, 200.0f) *
        band(moist, 0.28f, 0.76f, 0.15f) *
        (0.55f + 0.45f * band(h.slope, 0.05f, 0.75f)) *
        (0.6f + 0.4f * band(depth, 0.25f, 1.0f)) *
        (0.35f + 0.65f * band(canopy, 0.20f, 0.65f)) *
        (1.0f - 0.65f * band(water, 0.45f, 1.0f, 0.20f)) * 0.85f;
    w[static_cast<int>(BotanicalBiome::StonePineWoodland)] =
        gauss(temp, 20.0f, 5.5f) * band(precip, 280.0f, 800.0f, 160.0f) *
        band(moist, 0.10f, 0.36f, 0.10f) *
        (0.55f + 0.45f * band(rock, 0.0f, 0.35f)) *
        band(h.slope, 0.0f, 0.32f) * (0.6f + 0.4f * band(depth, 0.3f, 1.0f)) *
        (0.55f + 0.45f * band(canopy, 0.25f, 0.70f)) *
        (1.0f - 0.65f * band(water, 0.45f, 1.0f, 0.20f)) * 0.82f;
    w[static_cast<int>(BotanicalBiome::MediterraneanWoodland)] =
        gauss(temp, 18.0f, 9.0f) * band(precip, 300.0f, 1100.0f, 250.0f) *
        band(moist, 0.18f, 0.68f, 0.18f) * band(h.elevationMeters, 0.0f, 850.0f) *
        (0.35f + 0.65f * canopy);
    w[static_cast<int>(BotanicalBiome::MediterraneanScrubland)] =
        gauss(temp, 21.0f, 10.0f) * band(precip, 200.0f, 800.0f, 220.0f) *
        band(moist, 0.06f, 0.45f, 0.14f) * (1.0f - 0.55f * canopy) *
        (0.65f + 0.35f * band(rock, 0.0f, 0.6f));
    w[static_cast<int>(BotanicalBiome::Grassland)] =
        gauss(temp, 16.0f, 10.0f) * band(precip, 300.0f, 1100.0f, 250.0f) *
        band(moist, 0.20f, 0.72f, 0.18f) * (1.0f - 0.75f * canopy) *
        (0.65f + 0.35f * band(h.slope, 0.0f, 0.35f));
    w[static_cast<int>(BotanicalBiome::RiparianWoodland)] =
        gauss(temp, 17.0f, 11.0f) * band(precip, 300.0f, 1800.0f, 400.0f) *
        band(moist, 0.42f, 0.98f, 0.16f) * band(water, 0.35f, 1.0f, 0.22f) *
        band(h.slope, 0.0f, 0.30f, 0.12f) * (0.55f + 0.45f * canopy) * 1.15f;
    w[static_cast<int>(BotanicalBiome::MoistWoodland)] =
        gauss(temp, 13.0f, 9.0f) * band(precip, 500.0f, 1700.0f, 350.0f) *
        band(moist, 0.35f, 0.90f, 0.18f) * band(depth, 0.25f, 1.0f, 0.15f) *
        (0.45f + 0.55f * canopy) * (0.6f + 0.4f * band(fertility, 0.3f, 1.0f)) *
        1.25f;
    w[static_cast<int>(BotanicalBiome::RockyVegetation)] =
        gauss(temp, 18.0f, 11.0f) * band(precip, 150.0f, 900.0f, 300.0f) *
        (0.35f + 0.65f * band(rock, 0.35f, 1.0f, 0.15f)) *
        (0.4f + 0.6f * band(h.slope, 0.25f, 1.0f, 0.18f)) *
        (1.0f - 0.45f * canopy) * (1.0f - 0.25f * band(depth, 0.4f, 1.0f));
    // Disturbance favours early/open communities.
    const float disturb = clamp01(h.disturbance);
    w[static_cast<int>(BotanicalBiome::Grassland)] *= 1.0f + 0.6f * disturb;
    w[static_cast<int>(BotanicalBiome::MediterraneanScrubland)] *= 1.0f + 0.35f * disturb;
    for (int i = 0; i < static_cast<int>(kBotanicalBiomeCount); ++i) {
        // Mild elevation clipping for all biomes; alpine not a listed biome,
        // so very high elevation reduces forest weights.
        if (h.elevationMeters > 1200.0f)
            w[static_cast<std::size_t>(i)] *= std::max(0.15f,
                gauss(h.elevationMeters, 700.0f, 900.0f) + 0.20f);
    }
    float sum = 0.0f;
    for (float value : w) sum += std::max(0.0f, value);
    if (sum <= 1e-6f) {
        w.fill(1.0f / static_cast<float>(kBotanicalBiomeCount));
        return w;
    }
    for (float& value : w) value = std::max(0.0f, value) / sum;
    return w;
}

BotanicalBiome BotanicalCommunityGenerator::dominantBiome(
    const BotanicalHabitatSample& habitat) {
    const auto w = biomeWeights(habitat);
    int best = 0;
    for (int i = 1; i < static_cast<int>(w.size()); ++i)
        if (w[static_cast<std::size_t>(i)] > w[static_cast<std::size_t>(best)])
            best = i;
    return static_cast<BotanicalBiome>(best);
}

BotanicalSuccessionState BotanicalCommunityGenerator::evaluateSuccession(
    const BotanicalHabitatSample& habitat, float yearsSinceDisturbance,
    const BotanicalSuccessionState* previous) {
    BotanicalSuccessionState state;
    if (previous) {
        state = *previous;
        state.lastDisturbance = previous->lastDisturbance;
        state.lastDisturbanceSeverity = previous->lastDisturbanceSeverity;
    }
    const float years = std::max(0.0f, yearsSinceDisturbance);
    state.yearsSinceDisturbance = years;
    const float weightsWater =
        biomeWeights(habitat)[static_cast<int>(BotanicalBiome::RiparianWoodland)] +
        biomeWeights(habitat)[static_cast<int>(BotanicalBiome::MoistWoodland)] *
            0.7f;
    const float weightsRock =
        biomeWeights(habitat)[static_cast<int>(BotanicalBiome::RockyVegetation)];
    const float weightsGrass =
        biomeWeights(habitat)[static_cast<int>(BotanicalBiome::Grassland)];
    // Site productivity speeds or slows succession: moist/riparian dynamics
    // are faster, rocky shallow slopes slower; no single global clock.
    const float speed = std::clamp(
        0.75f + 0.55f * weightsWater + 0.25f * weightsGrass -
            0.28f * weightsRock +
            0.10f * band(habitat.soilDepth, 0.3f, 1.0f) -
            0.10f * habitat.slope,
        0.45f, 1.65f);
    const float effective = years * speed;
    const BotanicalSuccessionStage stages[] = {
        BotanicalSuccessionStage::Bare, BotanicalSuccessionStage::Pioneer,
        BotanicalSuccessionStage::Herbaceous, BotanicalSuccessionStage::Shrub,
        BotanicalSuccessionStage::YoungWoodland,
        BotanicalSuccessionStage::MatureWoodland,
        BotanicalSuccessionStage::OldWoodland};
    const float thresholds[] = {0.0f, 0.5f, 2.0f, 6.0f, 15.0f, 35.0f, 80.0f};
    int idx = 0;
    for (int i = 1; i < 7; ++i)
        if (effective >= thresholds[i]) idx = i;
    state.stage = stages[idx];
    const float canopyBase = clamp01(
        (idx <= 2 ? 0.02f * idx : 0.06f + 0.14f * (idx - 2)) *
        (0.55f + 0.45f * (1.0f - weightsRock)) *
        (0.75f + 0.25f * band(habitat.soilMoisture, 0.15f, 0.9f)));
    const float disturbancePenalty =
        0.55f * state.lastDisturbanceSeverity *
        (state.lastDisturbance == BotanicalDisturbanceType::Fire ? 1.0f :
         state.lastDisturbance == BotanicalDisturbanceType::Drought ? 0.45f :
         state.lastDisturbance == BotanicalDisturbanceType::Storm ? 0.70f :
         state.lastDisturbance == BotanicalDisturbanceType::Clearing ? 0.90f :
         0.35f);
    state.canopyCoverage = clamp01(canopyBase * (1.0f - disturbancePenalty * 0.85f));
    state.shrubCoverage = clamp01(
        (idx == 0 ? 0.02f : idx == 1 ? 0.22f : idx == 2 ? 0.35f :
         idx == 3 ? 0.62f : 0.42f) *
        (1.0f - 0.35f * disturbancePenalty));
    state.herbaceousCoverage = clamp01(
        (idx == 0 ? 0.08f : idx == 1 ? 0.65f : idx == 2 ? 0.82f :
         idx == 3 ? 0.55f : 0.38f) *
        (1.0f - 0.20f * habitat.canopyCoverage));
    state.regenerationPotential = clamp01(
        (0.35f + 0.35f * weightsWater +
         0.25f * band(habitat.soilMoisture, 0.2f, 0.8f) +
         0.20f * habitat.soilFertility - 0.20f * weightsRock) *
        (1.0f - 0.5f * disturbancePenalty));
    return state;
}

BotanicalSuccessionState BotanicalCommunityGenerator::applyDisturbance(
    BotanicalSuccessionState state, const BotanicalHabitatSample& habitat,
    BotanicalDisturbanceType disturbance, float severity) {
    const float s = clamp01(severity);
    if (disturbance == BotanicalDisturbanceType::None || s <= 0.0f) return state;
    state.lastDisturbance = disturbance;
    state.lastDisturbanceSeverity = s;
    float reduction = 0.5f;
    switch (disturbance) {
        case BotanicalDisturbanceType::Fire: reduction = 0.95f; break;
        case BotanicalDisturbanceType::Clearing: reduction = 0.88f; break;
        case BotanicalDisturbanceType::Drought: reduction = 0.48f; break;
        case BotanicalDisturbanceType::Storm: reduction = 0.62f; break;
        case BotanicalDisturbanceType::Trampling: reduction = 0.35f; break;
        default: break;
    }
    const float loss = reduction * s;
    state.canopyCoverage = clamp01(state.canopyCoverage * (1.0f - loss));
    state.shrubCoverage = clamp01(state.shrubCoverage *
                                  (1.0f - loss * (disturbance == BotanicalDisturbanceType::Fire ? 0.9f : 0.65f)));
    state.herbaceousCoverage = clamp01(
        state.herbaceousCoverage * (1.0f - loss * 0.5f) +
            (disturbance == BotanicalDisturbanceType::Fire ? 0.15f * s : 0.0f));
    state.regenerationPotential = clamp01(
        state.regenerationPotential * (1.0f - loss * 0.35f) +
            (disturbance == BotanicalDisturbanceType::Fire ? 0.20f * s :
             disturbance == BotanicalDisturbanceType::Drought ? 0.08f * s : 0.12f * s));
    state.yearsSinceDisturbance = 0.0f;
    state.stage = (disturbance == BotanicalDisturbanceType::Fire ||
                   disturbance == BotanicalDisturbanceType::Clearing)
                      ? BotanicalSuccessionStage::Bare
                      : BotanicalSuccessionStage::Pioneer;
    // Recovery trajectory follows site-specific speed rather than resetting
    // all sites identically.
    BotanicalSuccessionState recovered = evaluateSuccession(habitat, 0.0f, &state);
    recovered.lastDisturbance = disturbance;
    recovered.lastDisturbanceSeverity = s;
    recovered.stage = state.stage;
    return recovered;
}

void BotanicalCommunityGenerator::updateSuccession(
    BotanicalSuccessionState& state, const BotanicalHabitatSample& habitat,
    float yearsDelta) {
    if (!(yearsDelta > 0.0f)) return;
    const float lastSeverity = state.lastDisturbanceSeverity;
    const auto lastType = state.lastDisturbance;
    state = evaluateSuccession(habitat, state.yearsSinceDisturbance + yearsDelta,
                               &state);
    state.lastDisturbance = lastType;
    state.lastDisturbanceSeverity = lastSeverity;
}

BotanicalCommunitySample BotanicalCommunityGenerator::sampleCommunity(
    const BotanicalHabitatSample& habitat,
    const BotanicalSuccessionState& succession, float worldX, float worldZ,
    std::uint64_t seed) {
    BotanicalCommunitySample out;
    out.biomeWeights = biomeWeights(habitat);
    int best = 0, second = 0;
    for (int i = 1; i < static_cast<int>(kBotanicalBiomeCount); ++i) {
        if (out.biomeWeights[static_cast<std::size_t>(i)] >
            out.biomeWeights[static_cast<std::size_t>(best)]) {
            second = best;
            best = i;
        } else if (i != best &&
                   out.biomeWeights[static_cast<std::size_t>(i)] >
                       out.biomeWeights[static_cast<std::size_t>(second)]) {
            second = i;
        }
    }
    out.dominantBiome = static_cast<BotanicalBiome>(best);
    out.secondaryBiome = static_cast<BotanicalBiome>(second);

    const auto profiles = BotanicalEcologicalCatalog::profiles();
    float canopySum = 0.0f;
    for (std::size_t i = 0; i < profiles.size(); ++i) {
        const BotanicalEcologicalProfile& p = profiles[i];
        const float baseSuit = p.suitability(habitat);
        if (baseSuit <= 1e-4f) continue;
        const float stage = stageIndex(succession.stage);
        // Stage gating by stratum + life-history affinity.
        float stageFactor = 1.0f;
        switch (p.stratum) {
            case BotanicalStratum::Canopy:
                stageFactor = stage <= 1.0f ? 0.03f
                              : stage == 2.0f ? 0.12f
                              : stage == 3.0f ? 0.45f
                              : stage == 4.0f ? 0.80f : 1.0f;
                stageFactor *= (0.70f + 0.45f * p.pioneerAffinity * (1.0f - stage / 6.0f)) *
                               (0.75f + 0.45f * p.climaxAffinity * (stage / 6.0f));
                break;
            case BotanicalStratum::Subcanopy:
                stageFactor = stage <= 1.0f ? 0.10f
                              : stage == 2.0f ? 0.35f
                              : stage == 3.0f ? 0.65f : 1.0f;
                break;
            case BotanicalStratum::UnderstoryShrub:
                stageFactor = stage <= 1.0f ? 0.10f
                              : stage == 2.0f ? 0.35f
                              : stage == 3.0f ? 0.85f
                              : stage <= 5.0f ? 1.0f : 0.72f;
                break;
            case BotanicalStratum::Herbaceous:
                stageFactor = stage <= 1.0f ? 0.30f
                              : stage == 2.0f ? 1.0f
                              : stage == 3.0f ? 0.85f
                              : stage <= 5.0f ? 0.62f : 0.48f;
                break;
            case BotanicalStratum::Ground:
            case BotanicalStratum::Litter:
                stageFactor = 0.65f + 0.25f * (1.0f - succession.canopyCoverage);
                break;
            default:
                break;
        }
        // Light competition: dense canopy suppresses light-demanding plants;
        // shade-tolerant species gain shelter/facilitation.
        const float canopy = clamp01(succession.canopyCoverage);
        const float lightAvailable = clamp01(1.0f - canopy * (1.0f - p.shadeTolerance) * 0.75f);
        const float competition = lightAvailable;
        const float shelter = 1.0f + 0.25f * canopy * p.shadeTolerance +
                              0.12f * clamp01(succession.shrubCoverage) *
                                  (p.stratum != BotanicalStratum::Canopy ? 1.0f : 0.2f);
        const float moistureStress = 1.0f - 0.20f * clamp01(1.0f - habitat.soilMoisture) *
                                               (1.0f - p.droughtTolerance);
        // Deterministic smooth world-space variation.
        const float local = 0.82f + 0.36f * wave(worldX + static_cast<float>(i) * 3.1f,
                                                  worldZ - static_cast<float>(i) * 1.7f,
                                                  static_cast<float>(seed % 1000u) + 1.0f);
        const float adjusted = clamp01(baseSuit * stageFactor * competition *
                                       shelter * moistureStress * local *
                                       (0.75f + 0.35f * succession.regenerationPotential));
        const float density = adjusted * p.baseDensity;
        if (density < 1e-4f) continue;
        BotanicalSpeciesSuitability entry;
        entry.speciesId = p.speciesId;
        entry.stratum = p.stratum;
        entry.suitability = baseSuit;
        entry.adjustedSuitability = adjusted;
        entry.density = density;
        out.species.push_back(entry);
        out.stratumDensity[static_cast<std::size_t>(p.stratum)] += density;
        if (p.stratum == BotanicalStratum::Canopy) {
            const float cover = density * p.matureCrownRadiusMeters *
                                p.matureCrownRadiusMeters * 0.32f;
            canopySum += cover;
        }
    }
    std::sort(out.species.begin(), out.species.end(),
              [](const BotanicalSpeciesSuitability& a,
                 const BotanicalSpeciesSuitability& b) {
                  if (a.density != b.density) return a.density > b.density;
                  return a.speciesId < b.speciesId;
              });
    out.canopyCoverage = clamp01(canopySum * 0.55f +
                                 succession.canopyCoverage * 0.35f);
    out.litterCoverage = clamp01(out.canopyCoverage * 0.75f +
                                 out.stratumDensity[static_cast<int>(
                                     BotanicalStratum::Canopy)] *
                                     0.10f);
    out.totalDensity = 0.0f;
    for (float& d : out.stratumDensity) {
        if (!std::isfinite(d) || d < 0.0f) d = 0.0f;
        out.totalDensity += d;
    }
    out.competitionPressure = clamp01(succession.canopyCoverage * 0.55f +
                                      out.canopyCoverage * 0.45f);
    out.facilitationBoost = clamp01(0.20f * succession.canopyCoverage +
                                    0.25f * succession.shrubCoverage);
    for (const auto& s : out.species)
        if (s.density > 0.01f) ++out.speciesRichness;
    return out;
}
