#pragma once

#include <cstddef>
#include <cstdint>

// Stable botanical layer identifiers. The numeric values are serialized only
// through their stable string keys, so reordering future values never breaks
// saved botanical documents. Every species may support a subset of these
// layers; presence in a definition means "supported", enable state is separate.
enum class BotanicalLayerType : std::uint8_t {
    Roots = 0,
    StructuralSystem,
    BarkSurface,
    Foliage,
    Reproductive,
    SecondaryVegetation,
    Count
};

inline constexpr std::size_t kBotanicalLayerTypeCount =
    static_cast<std::size_t>(BotanicalLayerType::Count);
inline constexpr std::uint32_t kBotanicalAllLayersMask =
    (1u << static_cast<unsigned>(BotanicalLayerType::Count)) - 1u;

inline constexpr std::uint32_t botanicalLayerBit(BotanicalLayerType layer) {
    return 1u << static_cast<unsigned>(layer);
}

inline constexpr bool botanicalLayerValid(BotanicalLayerType layer) {
    return static_cast<unsigned>(layer) <
           static_cast<unsigned>(BotanicalLayerType::Count);
}

const char* botanicalLayerTypeName(BotanicalLayerType layer);
const char* botanicalLayerStableKey(BotanicalLayerType layer);
bool botanicalLayerTypeFromKey(const char* key, BotanicalLayerType& out);
