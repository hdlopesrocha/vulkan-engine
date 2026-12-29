#pragma once

#include <cstdint>

#include "src/world/botanical/BotanicalChange.hpp"
#include "src/world/botanical/BotanicalLayerType.hpp"

// Result of one botanical change: exact layer masks whose generated geometry
// and/or material data become stale. This is intentionally a small typed
// matrix, not a generic dependency graph.
struct BotanicalInvalidation {
    std::uint32_t geometryMask = 0;
    std::uint32_t materialMask = 0;

    bool empty() const { return (geometryMask | materialMask) == 0u; }
    bool invalidatesGeometry(BotanicalLayerType layer) const {
        return (geometryMask & botanicalLayerBit(layer)) != 0u;
    }
    bool invalidatesMaterial(BotanicalLayerType layer) const {
        return (materialMask & botanicalLayerBit(layer)) != 0u;
    }
};

// Layers whose geometry/material depends on `layer` (reverse dependencies).
std::uint32_t botanicalLayerDependentMask(BotanicalLayerType layer);

// Forward dependency mask stored on each layer configuration.
std::uint32_t botanicalLayerDependencyMask(BotanicalLayerType layer);

// Concrete invalidation matrix applied whenever `changed` changes. Material
// changes only touch material on the changed layer; geometry changes also
// invalidate material on the affected layers because regenerated geometry
// needs its shading bindings refreshed.
BotanicalInvalidation botanicalLayerInvalidation(BotanicalLayerType changed,
                                                 BotanicalChange change);
