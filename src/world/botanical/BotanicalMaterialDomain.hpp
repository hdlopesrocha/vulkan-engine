#pragma once

#include <optional>
#include <variant>

#include "src/world/botanical/BotanicalLegacyImageLayer.hpp"
#include "src/world/botanical/BotanicalMaterialMode.hpp"
#include "src/world/botanical/BotanicalProceduralBase.hpp"

// Discriminated material domain: either a validated procedural base or a
// validated loaded-image layer. Default-constructed means known-but-
// unavailable. There is no implicit or generic integer accessor.
class BotanicalMaterialDomain {
public:
    using Value =
        std::variant<BotanicalProceduralBase, BotanicalLegacyImageLayer>;

    BotanicalMaterialDomain() = default;
    explicit BotanicalMaterialDomain(BotanicalProceduralBase base);
    explicit BotanicalMaterialDomain(BotanicalLegacyImageLayer layer);

    bool hasValue() const { return value_.has_value(); }
    BotanicalMaterialMode mode() const;
    const BotanicalProceduralBase* procedural() const;
    const BotanicalLegacyImageLayer* legacy() const;

    friend bool operator==(const BotanicalMaterialDomain&,
                           const BotanicalMaterialDomain&) = default;

private:
    std::optional<Value> value_;
};
