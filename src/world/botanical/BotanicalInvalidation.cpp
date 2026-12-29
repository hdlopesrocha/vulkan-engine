#include "src/world/botanical/BotanicalInvalidation.hpp"

std::uint32_t botanicalLayerDependencyMask(BotanicalLayerType layer) {
    switch (layer) {
        case BotanicalLayerType::Roots:
            // Root collar/anchoring dimensions follow the trunk/structural
            // system; material-only structural edits do not propagate.
            return botanicalLayerBit(BotanicalLayerType::StructuralSystem);
        case BotanicalLayerType::StructuralSystem:
            return 0u;
        case BotanicalLayerType::BarkSurface:
            // Bark covers the structural surface.
            return botanicalLayerBit(BotanicalLayerType::StructuralSystem);
        case BotanicalLayerType::Foliage:
            // Foliage attaches to the branch topology.
            return botanicalLayerBit(BotanicalLayerType::StructuralSystem);
        case BotanicalLayerType::Reproductive:
            // Flowers/fruits attach to branch topology and depend on
            // species + reproductive maturity (the latter via change matrix).
            return botanicalLayerBit(BotanicalLayerType::StructuralSystem);
        case BotanicalLayerType::SecondaryVegetation:
            return botanicalLayerBit(BotanicalLayerType::StructuralSystem) |
                   botanicalLayerBit(BotanicalLayerType::Foliage);
        default:
            return 0u;
    }
}

namespace {

std::uint32_t closedDependencyMask(BotanicalLayerType changed) {
    std::uint32_t mask = botanicalLayerBit(changed);
    // Add direct dependents; the layer graph is a shallow DAG (depth <= 2).
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        if ((botanicalLayerDependencyMask(layer) &
             botanicalLayerBit(changed)) != 0u) {
            mask |= botanicalLayerBit(layer);
            mask |= botanicalLayerDependentMask(layer) &
                    ~botanicalLayerBit(changed);
        }
    }
    return mask;
}

BotanicalInvalidation geometryChange(BotanicalLayerType layer) {
    const std::uint32_t mask = closedDependencyMask(layer);
    return BotanicalInvalidation{mask, mask};
}

} // namespace

std::uint32_t botanicalLayerDependentMask(BotanicalLayerType layer) {
    std::uint32_t mask = 0u;
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto candidate = static_cast<BotanicalLayerType>(i);
        if ((botanicalLayerDependencyMask(candidate) &
             botanicalLayerBit(layer)) != 0u) {
            mask |= botanicalLayerBit(candidate);
        }
    }
    return mask;
}

BotanicalInvalidation botanicalLayerInvalidation(BotanicalLayerType changed,
                                                 BotanicalChange change) {
    const std::uint32_t changedBit = botanicalLayerBit(changed);
    switch (change) {
        case BotanicalChange::Material: {
            // Material-only: never affects any geometry layer.
            return BotanicalInvalidation{0u, changedBit};
        }
        case BotanicalChange::Season: {
            // Seasonal appearance/state is material on foliage and
            // reproductive structures; geometry stays valid.
            return BotanicalInvalidation{
                0u,
                botanicalLayerBit(BotanicalLayerType::Foliage) |
                    botanicalLayerBit(BotanicalLayerType::Reproductive)};
        }
        case BotanicalChange::Maturity: {
            const std::uint32_t mask =
                botanicalLayerBit(BotanicalLayerType::Reproductive);
            return BotanicalInvalidation{mask, mask};
        }
        case BotanicalChange::Environment: {
            // Environment modifies branch/root growth bias only.
            const std::uint32_t mask =
                botanicalLayerBit(BotanicalLayerType::Roots) |
                botanicalLayerBit(BotanicalLayerType::StructuralSystem);
            const std::uint32_t closed =
                closedDependencyMask(BotanicalLayerType::StructuralSystem) |
                botanicalLayerBit(BotanicalLayerType::Roots);
            (void)mask;
            return BotanicalInvalidation{closed, closed};
        }
        case BotanicalChange::Geometry:
        case BotanicalChange::ConfigurationVersion:
        case BotanicalChange::Seed:
        case BotanicalChange::EnableState:
        case BotanicalChange::Damage:
            return geometryChange(changed);
        case BotanicalChange::Species:
            return BotanicalInvalidation{kBotanicalAllLayersMask,
                                         kBotanicalAllLayersMask};
        default:
            return geometryChange(changed);
    }
}
