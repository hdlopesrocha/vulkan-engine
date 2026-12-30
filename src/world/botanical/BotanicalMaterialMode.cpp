#include "src/world/botanical/BotanicalMaterialMode.hpp"

#include <cstring>

const char* botanicalMaterialModeKey(BotanicalMaterialMode mode) {
    switch (mode) {
        case BotanicalMaterialMode::Procedural: return "procedural";
        case BotanicalMaterialMode::LegacyImage: return "legacy-image";
        default: return "unknown";
    }
}

bool botanicalMaterialModeFromKey(const char* key, BotanicalMaterialMode& out) {
    if (!key) return false;
    for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(BotanicalMaterialMode::Count); ++i) {
        const auto mode = static_cast<BotanicalMaterialMode>(i);
        if (std::strcmp(key, botanicalMaterialModeKey(mode)) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}
