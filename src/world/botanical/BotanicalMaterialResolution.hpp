#pragma once

#include <string>

#include "src/world/botanical/BotanicalMaterialDomain.hpp"
#include "src/world/botanical/BotanicalMaterialMode.hpp"

// Result of deterministic semantic material resolution. The domain is the
// authoritative discriminated value: an empty domain is known-but-
// unavailable, a procedural domain holds BotanicalProceduralBase and a legacy
// domain holds BotanicalLegacyImageLayer. Mode and availability are derived;
// no raw base/brush integer is stored here. Conversion to an octree brush must
// go through BotanicalMaterialCatalog::toOctreeBrush.
struct BotanicalMaterialResolution {
    std::string semanticId;
    BotanicalMaterialDomain domain;
    std::string profileSpeciesId;
    std::string fallbackReason;
    std::string unavailableReason;

    bool available() const { return domain.hasValue(); }
    bool resolved() const { return available(); }
    BotanicalMaterialMode mode() const { return domain.mode(); }
    bool operator==(const BotanicalMaterialResolution&) const = default;
};
