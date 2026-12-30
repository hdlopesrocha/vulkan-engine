#include "src/world/botanical/BotanicalMaterialDomain.hpp"

#include <type_traits>

BotanicalMaterialDomain::BotanicalMaterialDomain(BotanicalProceduralBase base)
    : value_(Value(std::in_place_type<BotanicalProceduralBase>, base)) {}

BotanicalMaterialDomain::BotanicalMaterialDomain(BotanicalLegacyImageLayer layer)
    : value_(Value(std::in_place_type<BotanicalLegacyImageLayer>, layer)) {}

BotanicalMaterialMode BotanicalMaterialDomain::mode() const {
    if (!value_.has_value()) return BotanicalMaterialMode::Count;
    if (std::holds_alternative<BotanicalProceduralBase>(*value_)) {
        return BotanicalMaterialMode::Procedural;
    }
    return BotanicalMaterialMode::LegacyImage;
}

const BotanicalProceduralBase* BotanicalMaterialDomain::procedural() const {
    if (!value_.has_value()) return nullptr;
    return std::get_if<BotanicalProceduralBase>(&*value_);
}

const BotanicalLegacyImageLayer* BotanicalMaterialDomain::legacy() const {
    if (!value_.has_value()) return nullptr;
    return std::get_if<BotanicalLegacyImageLayer>(&*value_);
}
