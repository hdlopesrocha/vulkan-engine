#include "src/world/botanical/BotanicalPlantRuntime.hpp"

#include "src/world/botanical/BotanicalSeed.hpp"

namespace {

const BotanicalLayerConfig* findLayer(const BotanicalPlant& plant,
                                      BotanicalLayerType type) {
    return plant.layer(type);
}

} // namespace

void BotanicalPlantRuntime::reset(const BotanicalPlant& plant,
                                  const BotanicalSpeciesDefinition&) {
    layers_.fill(BotanicalLayerRuntime{});
    initialized_ = true;
    for (const BotanicalLayerConfig& config : plant.layers) {
        BotanicalLayerRuntime& runtime = layers_[static_cast<std::size_t>(config.type)];
        runtime.appliedLayerVersion = config.version;
        runtime.geometryDirty = config.enabled;
        runtime.materialDirty = config.enabled;
    }
}

BotanicalInvalidation BotanicalPlantRuntime::applyMatrix(
    BotanicalLayerType source, BotanicalChange change) {
    const BotanicalInvalidation invalidation =
        botanicalLayerInvalidation(source, change);
    markLayers(invalidation);
    return invalidation;
}

void BotanicalPlantRuntime::markLayers(
    const BotanicalInvalidation& invalidation) {
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        BotanicalLayerRuntime& runtime = layers_[i];
        if (invalidation.invalidatesGeometry(layer)) {
            ++runtime.geometryRevision;
            runtime.geometryDirty = true;
        }
        if (invalidation.invalidatesMaterial(layer)) {
            ++runtime.materialRevision;
            runtime.materialDirty = true;
        }
    }
}

BotanicalInvalidation BotanicalPlantRuntime::applyLayerConfig(
    BotanicalPlant& plant, BotanicalLayerConfig updated) {
    const BotanicalLayerConfig* old = findLayer(plant, updated.type);
    const bool geometryChanged =
        old == nullptr || !old->sameGeometry(updated);
    const bool materialChanged =
        old == nullptr || !old->sameMaterial(updated);
    if (old) {
        *plant.layer(updated.type) = updated;
    } else {
        plant.layers.push_back(updated);
    }
    layers_[static_cast<std::size_t>(updated.type)].appliedLayerVersion =
        updated.version;
    if (!geometryChanged && !materialChanged) {
        return BotanicalInvalidation{};
    }
    const BotanicalChange change = geometryChanged
                                       ? BotanicalChange::Geometry
                                       : BotanicalChange::Material;
    return applyMatrix(updated.type, change);
}

BotanicalInvalidation BotanicalPlantRuntime::notifyChange(
    BotanicalLayerType source, BotanicalChange change) {
    return applyMatrix(source, change);
}

BotanicalInvalidation BotanicalPlantRuntime::applyPlantSeed(
    BotanicalPlant& plant, std::uint64_t newSeed) {
    const std::uint64_t previous = plant.seed;
    plant.setSeed(newSeed);
    if (plant.seed == previous) return BotanicalInvalidation{};
    const BotanicalInvalidation invalidation =
        botanicalLayerInvalidation(BotanicalLayerType::StructuralSystem,
                                   BotanicalChange::Seed);
    // Seed changes also invalidate foliage/reproductive layers because their
    // deterministic distributions derive from the plant seed.
    BotanicalInvalidation combined = invalidation;
    const BotanicalInvalidation extra = botanicalLayerInvalidation(
        BotanicalLayerType::Foliage, BotanicalChange::Seed);
    combined.geometryMask |= extra.geometryMask;
    combined.materialMask |= extra.materialMask;
    const BotanicalInvalidation reproductive = botanicalLayerInvalidation(
        BotanicalLayerType::Reproductive, BotanicalChange::Seed);
    combined.geometryMask |= reproductive.geometryMask;
    combined.materialMask |= reproductive.materialMask;
    const BotanicalInvalidation roots = botanicalLayerInvalidation(
        BotanicalLayerType::Roots, BotanicalChange::Seed);
    combined.geometryMask |= roots.geometryMask;
    combined.materialMask |= roots.materialMask;
    markLayers(combined);
    return combined;
}

BotanicalInvalidation BotanicalPlantRuntime::applyGrowthStage(
    BotanicalPlant& plant, tree::TreeAgeStage newStage) {
    if (plant.growthStage == newStage) return BotanicalInvalidation{};
    plant.growthStage = newStage;
    const BotanicalInvalidation invalidation = botanicalLayerInvalidation(
        BotanicalLayerType::StructuralSystem, BotanicalChange::Maturity);
    const BotanicalInvalidation reproductive = botanicalLayerInvalidation(
        BotanicalLayerType::Reproductive, BotanicalChange::Maturity);
    BotanicalInvalidation combined = invalidation;
    combined.geometryMask |= reproductive.geometryMask;
    combined.materialMask |= reproductive.materialMask;
    markLayers(combined);
    return combined;
}

void BotanicalPlantRuntime::markGeometryGenerated(BotanicalLayerType layer) {
    if (!botanicalLayerValid(layer)) return;
    layers_[static_cast<std::size_t>(layer)].geometryDirty = false;
}

void BotanicalPlantRuntime::markMaterialGenerated(BotanicalLayerType layer) {
    if (!botanicalLayerValid(layer)) return;
    layers_[static_cast<std::size_t>(layer)].materialDirty = false;
}

bool BotanicalPlantRuntime::geometryDirty(BotanicalLayerType layer) const {
    return botanicalLayerValid(layer) &&
           layers_[static_cast<std::size_t>(layer)].geometryDirty;
}

bool BotanicalPlantRuntime::materialDirty(BotanicalLayerType layer) const {
    return botanicalLayerValid(layer) &&
           layers_[static_cast<std::size_t>(layer)].materialDirty;
}

std::uint64_t BotanicalPlantRuntime::geometryRevision(
    BotanicalLayerType layer) const {
    return botanicalLayerValid(layer)
               ? layers_[static_cast<std::size_t>(layer)].geometryRevision
               : 0u;
}

std::uint64_t BotanicalPlantRuntime::materialRevision(
    BotanicalLayerType layer) const {
    return botanicalLayerValid(layer)
               ? layers_[static_cast<std::size_t>(layer)].materialRevision
               : 0u;
}

std::uint32_t BotanicalPlantRuntime::appliedLayerVersion(
    BotanicalLayerType layer) const {
    return botanicalLayerValid(layer)
               ? layers_[static_cast<std::size_t>(layer)].appliedLayerVersion
               : 0u;
}

const BotanicalLayerRuntime& BotanicalPlantRuntime::layerRuntime(
    BotanicalLayerType layer) const {
    static const BotanicalLayerRuntime empty{};
    if (!botanicalLayerValid(layer)) return empty;
    return layers_[static_cast<std::size_t>(layer)];
}

bool BotanicalPlantRuntime::anyGeometryDirty() const {
    for (const BotanicalLayerRuntime& runtime : layers_)
        if (runtime.geometryDirty) return true;
    return false;
}

bool BotanicalPlantRuntime::anyMaterialDirty() const {
    for (const BotanicalLayerRuntime& runtime : layers_)
        if (runtime.materialDirty) return true;
    return false;
}
