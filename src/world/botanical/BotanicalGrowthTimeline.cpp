#include "src/world/botanical/BotanicalGrowthTimeline.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalPlantBridge.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float seasonalFoliageFactor(float progress, float amplitude) {
    const float y = progress - std::floor(progress);
    // Peak in late spring/summer, low in winter; doubled period for leaf
    // phenology but continuous and deterministic.
    const float wave = 0.5f + 0.5f * std::cos((y - 0.35f) * 6.2831853f);
    return std::clamp(1.0f - amplitude * (1.0f - wave), 0.05f, 1.0f);
}

} // namespace

BotanicalGrowthTimeline::BotanicalGrowthTimeline(
    const BotanicalGrowthProfile& profile, std::uint64_t seed,
    BotanicalGrowthEnvironment environment) {
    configure(profile, seed, environment);
}

void BotanicalGrowthTimeline::configure(const BotanicalGrowthProfile& profile,
                                        std::uint64_t seed,
                                        BotanicalGrowthEnvironment environment) {
    profile_ = profile;
    seed_ = seed != 0u ? seed : 1u;
    environment_ = environment;
    configured_ = true;
}

float BotanicalGrowthTimeline::normalizeTime(float previewSeconds) const {
    if (!configured_) return 0.0f;
    return std::clamp(previewSeconds /
                          std::max(0.1f, profile_.previewDurationSeconds),
                      0.0f, 1.0f);
}

BotanicalGrowthState BotanicalGrowthTimeline::evaluateAtTime(
    float previewSeconds) const {
    return evaluateAtDevelopment(normalizeTime(previewSeconds));
}

BotanicalGrowthState BotanicalGrowthTimeline::evaluateAtDevelopment(
    float development) const {
    BotanicalGrowthState state;
    if (!configured_) return state;
    const float d = clamp01(development);
    state.development = d;
    state.previewSeconds = d * profile_.previewDurationSeconds;
    state.referenceYears = profile_.referenceYearsAt(d);
    state.lifeStage = profile_.lifeStageAt(d);
    state.treeAgeStage = profile_.treeAgeStageAt(d);

    const BotanicalGrowthEnvironment e = environment_;
    const float water = clamp01(e.waterAvailability);
    const float light = clamp01(e.lightExposure);
    const float soil = clamp01(e.soilQuality);
    const float slope = clamp01(e.slope);
    const float temp = clamp01(e.temperatureSuitability);
    const float resource =
        0.25f + 0.22f * water + 0.20f * light + 0.18f * soil +
        0.15f * temp - 0.10f * slope;
    const float sens = profile_.environmentSensitivity;
    // Bounded environment factor in [0.5,1.15]; faster in favourable sites.
    state.environmentFactor = std::clamp(1.0f + (resource - 0.58f) * sens * 0.85f,
                                         0.5f, 1.15f);
    const float effectiveDevelopment = clamp01(
        d * (0.78f + 0.22f * state.environmentFactor));
    const float damage = clamp01(e.damage);
    const float pruning = clamp01(e.pruning);
    state.integrity = clamp01(1.0f - damage * 0.45f - pruning * 0.25f);

    state.heightScale = profile_.heightCurve.evaluate(effectiveDevelopment);
    state.diameterScale = profile_.diameterCurve.evaluate(effectiveDevelopment);
    state.structureScale = profile_.structureCurve.evaluate(effectiveDevelopment);
    state.rootScale = profile_.rootCurve.evaluate(effectiveDevelopment);
    state.branchEmergence = clamp01(
        (effectiveDevelopment - profile_.branchEmergenceAt * 0.35f) /
        std::max(0.15f, 1.0f - profile_.branchEmergenceAt * 0.35f));
    state.rootSpreadScale = state.rootScale *
                            (0.75f + 0.25f * water) * state.integrity;
    state.rootDepthScale = state.rootScale *
                           (0.70f + 0.30f * (1.0f - slope * 0.5f)) *
                           state.integrity;
    state.fineRootDensityScale = state.rootScale *
                                 (0.60f + 0.40f * water + 0.20f * soil) *
                                 state.integrity;
    state.rootSpreadScale = std::clamp(state.rootSpreadScale, 0.0f, 1.35f);
    state.rootDepthScale = std::clamp(state.rootDepthScale, 0.0f, 1.35f);
    state.fineRootDensityScale = std::clamp(state.fineRootDensityScale, 0.0f, 1.35f);

    float foliage = profile_.foliageCurve.evaluate(effectiveDevelopment);
    // Crown density peaks and slightly thins in ancient age.
    const float ageDecline = d > 0.86f ? 1.0f - 0.18f * (d - 0.86f) / 0.14f
                                       : 1.0f;
    state.seasonalFactor = seasonalFoliageFactor(e.seasonProgress,
                                                 profile_.seasonalAmplitude *
                                                     e.seasonStrength);
    state.foliageSeasonScale = state.seasonalFactor;
    state.foliageDensityScale = std::clamp(
        foliage * ageDecline * (0.75f + 0.25f * light) *
            (0.85f + 0.15f * water) * state.integrity,
        0.0f, 1.25f);
    state.foliageSizeScale = clamp01(
        0.35f + 0.65f * profile_.foliageCurve.evaluate(effectiveDevelopment));
    state.reproductiveMaturity = profile_.reproductiveCurve.evaluate(
        effectiveDevelopment);
    const float reproGate = clamp01(
        (state.reproductiveMaturity - profile_.reproductiveMatureAt * 0.5f) /
        std::max(0.15f, 1.0f - profile_.reproductiveMatureAt * 0.5f));
    state.flowerScale = reproGate *
                        (0.55f + 0.45f * seasonalFoliageFactor(
                                           e.seasonProgress + 0.08f, 0.55f));
    state.fruitScale = reproGate *
                       (0.65f + 0.35f * seasonalFoliageFactor(
                                          e.seasonProgress - 0.10f, 0.45f));
    return state;
}

BotanicalInvalidation BotanicalGrowthTimeline::changesBetween(
    const BotanicalGrowthState& previous,
    const BotanicalGrowthState& next) const {
    BotanicalInvalidation inv;
    // Material-only seasonal appearance changes do not rebuild topology.
    const bool seasonalOnly =
        previous.lifeStage == next.lifeStage &&
        std::fabs(previous.heightScale - next.heightScale) < 1e-4f &&
        std::fabs(previous.diameterScale - next.diameterScale) < 1e-4f &&
        std::fabs(previous.structureScale - next.structureScale) < 1e-4f &&
        std::fabs(previous.rootScale - next.rootScale) < 1e-4f &&
        std::fabs(previous.foliageDensityScale - next.foliageDensityScale) < 1e-4f &&
        std::fabs(previous.foliageSeasonScale - next.foliageSeasonScale) > 1e-5f;
    if (seasonalOnly) {
        inv.materialMask = botanicalLayerBit(BotanicalLayerType::Foliage) |
                           botanicalLayerBit(BotanicalLayerType::Reproductive);
        return inv;
    }
    const bool geometryChanged =
        std::fabs(previous.heightScale - next.heightScale) > 1e-4f ||
        std::fabs(previous.diameterScale - next.diameterScale) > 1e-4f ||
        std::fabs(previous.structureScale - next.structureScale) > 1e-4f ||
        previous.lifeStage != next.lifeStage;
    if (geometryChanged) {
        const BotanicalInvalidation structure = botanicalLayerInvalidation(
            BotanicalLayerType::StructuralSystem, BotanicalChange::Geometry);
        inv.geometryMask |= structure.geometryMask;
        inv.materialMask |= structure.materialMask;
    }
    if (std::fabs(previous.rootScale - next.rootScale) > 1e-4f ||
        std::fabs(previous.rootSpreadScale - next.rootSpreadScale) > 1e-4f ||
        std::fabs(previous.rootDepthScale - next.rootDepthScale) > 1e-4f ||
        std::fabs(previous.fineRootDensityScale - next.fineRootDensityScale) > 1e-4f) {
        const BotanicalInvalidation roots = botanicalLayerInvalidation(
            BotanicalLayerType::Roots, BotanicalChange::Geometry);
        inv.geometryMask |= roots.geometryMask & botanicalLayerBit(BotanicalLayerType::Roots);
        inv.materialMask |= roots.materialMask & botanicalLayerBit(BotanicalLayerType::Roots);
    }
    if (std::fabs(previous.foliageDensityScale - next.foliageDensityScale) > 1e-4f ||
        std::fabs(previous.foliageSizeScale - next.foliageSizeScale) > 1e-4f ||
        std::fabs(previous.foliageSeasonScale - next.foliageSeasonScale) > 1e-4f) {
        const BotanicalInvalidation foliage = botanicalLayerInvalidation(
            BotanicalLayerType::Foliage, BotanicalChange::Geometry);
        inv.geometryMask |= foliage.geometryMask & botanicalLayerBit(BotanicalLayerType::Foliage);
        inv.materialMask |= foliage.materialMask & botanicalLayerBit(BotanicalLayerType::Foliage);
    }
    if (std::fabs(previous.reproductiveMaturity - next.reproductiveMaturity) > 1e-4f ||
        std::fabs(previous.flowerScale - next.flowerScale) > 1e-4f ||
        std::fabs(previous.fruitScale - next.fruitScale) > 1e-4f) {
        const BotanicalInvalidation repro = botanicalLayerInvalidation(
            BotanicalLayerType::Reproductive, BotanicalChange::Maturity);
        inv.geometryMask |= repro.geometryMask & botanicalLayerBit(BotanicalLayerType::Reproductive);
        inv.materialMask |= repro.materialMask & botanicalLayerBit(BotanicalLayerType::Reproductive);
    }
    return inv;
}

tree::TreeParameters BotanicalGrowthTimeline::makeTreeParameters(
    const BotanicalGrowthState& state, const BotanicalPlant& plant,
    const BotanicalSpeciesDefinition& species,
    tree::TreeSeason season) const {
    // Existing species age profiles provide continuous morphology; the growth
    // timeline scales the active layer blocks without changing the individual
    // seed/identity. This keeps the existing tree generator/SDF pipeline.
    BotanicalPlant staged = plant;
    staged.growthStage = state.treeAgeStage;
    staged.variationIntensity = plant.variationIntensity;
    tree::TreeParameters p =
        BotanicalPlantBridge::toTreeParameters(staged, species, season);
    // Continuous age interpolation between mature/old/ancient is applied by
    // existing bridge via discrete stage; blend structure curve values around
    // layer inputs smoothly.
    const int treeSeed = BotanicalSeed::toTreeSeed(
        plant.seed != 0u ? plant.seed : seed_);
    p.seed = treeSeed;
    p.rootRadius = std::max(1e-4f, p.rootRadius * state.diameterScale);
    p.crownRadiusXZ = std::max(0.05f, p.crownRadiusXZ *
                                         (0.45f + 0.55f * state.structureScale));
    p.crownRadiusY = std::max(0.05f, p.crownRadiusY *
                                         (0.45f + 0.55f * state.heightScale));
    p.trunkInitialHeight = std::max(0.0f, p.trunkInitialHeight *
                                               state.heightScale);
    p.rootSpread = std::clamp(p.rootSpread * state.rootSpreadScale, 0.02f, 4.0f);
    p.rootDepth = std::clamp(p.rootDepth * state.rootDepthScale, 0.02f, 4.0f);
    p.rootFineDensity = std::clamp(
        p.rootFineDensity * state.fineRootDensityScale, 0.0f, 1.0f);
    p.rootPrimaryCount = std::clamp(
        std::max(1, static_cast<int>(std::lround(
                        static_cast<float>(p.rootPrimaryCount) *
                        (0.35f + 0.65f * state.rootScale)))),
        1, 24);
    p.foliage.enabled = p.foliage.enabled && state.foliageDensityScale > 0.02f;
    p.foliage.density = std::clamp(
        p.foliage.density * state.foliageDensityScale, 0.02f, 1.0f);
    p.foliage.size = std::clamp(
        p.foliage.size * state.foliageSizeScale, 0.005f, 0.8f);
    p.flowersEnabled = p.flowersEnabled && state.flowerScale > 0.05f;
    p.fruitsEnabled = p.fruitsEnabled && state.fruitScale > 0.05f;
    p.flowerDensity = std::clamp(
        p.flowerDensity * state.flowerScale, 0.0f, 1.0f);
    p.fruitDensity = std::clamp(
        p.fruitDensity * state.fruitScale, 0.0f, 1.0f);
    p.branching.branchingFrequency = std::clamp(
        p.branching.branchingFrequency *
            (0.35f + 0.65f * state.branchEmergence),
        0.02f, 1.0f);
    p.branching.maxBranchOrder = std::clamp(
        static_cast<int>(std::lround(
            static_cast<float>(std::max(1, p.branching.maxBranchOrder)) *
            (0.35f + 0.65f * state.structureScale))),
        1, 6);
    return p;
}
