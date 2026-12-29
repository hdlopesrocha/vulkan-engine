#pragma once

#include <array>
#include <cstdint>

#include "src/world/botanical/BotanicalChange.hpp"
#include "src/world/botanical/BotanicalInvalidation.hpp"
#include "src/world/botanical/BotanicalLayerRuntime.hpp"
#include "src/world/botanical/BotanicalLayerType.hpp"
#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"

// Runtime companion of one BotanicalPlant configuration. Tracks per-layer
// revisions and dirty flags, and applies edits through the explicit
// invalidation matrix. A material-only layer edit increments only the
// material revision/dirty flag and leaves geometry revision/dirty state clean.
class BotanicalPlantRuntime {
public:
    void reset(const BotanicalPlant& plant,
               const BotanicalSpeciesDefinition& species);
    bool initialized() const { return initialized_; }

    BotanicalInvalidation applyLayerConfig(BotanicalPlant& plant,
                                           BotanicalLayerConfig updated);
    BotanicalInvalidation notifyChange(BotanicalLayerType source,
                                       BotanicalChange change);
    BotanicalInvalidation applyPlantSeed(BotanicalPlant& plant,
                                         std::uint64_t newSeed);
    BotanicalInvalidation applyGrowthStage(BotanicalPlant& plant,
                                           tree::TreeAgeStage newStage);

    void markGeometryGenerated(BotanicalLayerType layer);
    void markMaterialGenerated(BotanicalLayerType layer);

    bool geometryDirty(BotanicalLayerType layer) const;
    bool materialDirty(BotanicalLayerType layer) const;
    std::uint64_t geometryRevision(BotanicalLayerType layer) const;
    std::uint64_t materialRevision(BotanicalLayerType layer) const;
    std::uint32_t appliedLayerVersion(BotanicalLayerType layer) const;
    const BotanicalLayerRuntime& layerRuntime(BotanicalLayerType layer) const;
    bool anyGeometryDirty() const;
    bool anyMaterialDirty() const;

private:
    BotanicalInvalidation applyMatrix(BotanicalLayerType source,
                                      BotanicalChange change);
    void markLayers(const BotanicalInvalidation& invalidation);

    std::array<BotanicalLayerRuntime, kBotanicalLayerTypeCount> layers_{};
    bool initialized_ = false;
};
