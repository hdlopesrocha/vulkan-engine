#pragma once

#include <cstddef>
#include <cstdint>

// Compact procedural leaf construction model. One set of analytic outline,
// margin and venation functions covers all shapes; species profiles choose a
// model and parameters rather than adding per-species geometry systems.
enum class BotanicalLeafShape : std::uint8_t {
    Elliptic = 0,
    Lanceolate,
    Ovate,
    Cordate,
    Lobed,
    Serrated,
    Needle,
    Scale,
    Triangular,
    Palmate,
    Count
};

inline constexpr std::size_t kBotanicalLeafShapeCount =
    static_cast<std::size_t>(BotanicalLeafShape::Count);

const char* botanicalLeafShapeName(BotanicalLeafShape shape);
const char* botanicalLeafShapeKey(BotanicalLeafShape shape);
bool botanicalLeafShapeFromKey(const char* key, BotanicalLeafShape& out);
