#include "src/world/botanical/BotanicalLeafShape.hpp"

#include <cstring>

const char* botanicalLeafShapeName(BotanicalLeafShape shape) {
    switch (shape) {
        case BotanicalLeafShape::Elliptic:   return "Elliptic";
        case BotanicalLeafShape::Lanceolate: return "Lanceolate";
        case BotanicalLeafShape::Ovate:      return "Ovate";
        case BotanicalLeafShape::Cordate:    return "Cordate / heart";
        case BotanicalLeafShape::Lobed:      return "Lobed";
        case BotanicalLeafShape::Serrated:   return "Serrated";
        case BotanicalLeafShape::Needle:     return "Needle";
        case BotanicalLeafShape::Scale:      return "Scale";
        case BotanicalLeafShape::Triangular: return "Triangular / deltoid";
        case BotanicalLeafShape::Palmate:    return "Palmately lobed";
        default:                             return "?";
    }
}

const char* botanicalLeafShapeKey(BotanicalLeafShape shape) {
    switch (shape) {
        case BotanicalLeafShape::Elliptic:   return "elliptic";
        case BotanicalLeafShape::Lanceolate: return "lanceolate";
        case BotanicalLeafShape::Ovate:      return "ovate";
        case BotanicalLeafShape::Cordate:    return "cordate";
        case BotanicalLeafShape::Lobed:      return "lobed";
        case BotanicalLeafShape::Serrated:   return "serrated";
        case BotanicalLeafShape::Needle:     return "needle";
        case BotanicalLeafShape::Scale:      return "scale";
        case BotanicalLeafShape::Triangular: return "triangular";
        case BotanicalLeafShape::Palmate:    return "palmate";
        default:                             return "unknown";
    }
}

bool botanicalLeafShapeFromKey(const char* key, BotanicalLeafShape& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalLeafShapeCount; ++i) {
        const auto shape = static_cast<BotanicalLeafShape>(i);
        if (std::strcmp(key, botanicalLeafShapeKey(shape)) == 0) {
            out = shape;
            return true;
        }
    }
    return false;
}
