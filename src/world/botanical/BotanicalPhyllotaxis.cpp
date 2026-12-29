#include "src/world/botanical/BotanicalPhyllotaxis.hpp"

#include <cstring>

const char* botanicalPhyllotaxisName(BotanicalPhyllotaxis mode) {
    switch (mode) {
        case BotanicalPhyllotaxis::Alternate:      return "Alternate / spiral";
        case BotanicalPhyllotaxis::Opposite:       return "Opposite";
        case BotanicalPhyllotaxis::Whorled:        return "Whorled";
        case BotanicalPhyllotaxis::Fascicle:       return "Fascicle / bundle";
        case BotanicalPhyllotaxis::ScaleImbricate: return "Imbricate scales";
        default:                                   return "?";
    }
}

const char* botanicalPhyllotaxisKey(BotanicalPhyllotaxis mode) {
    switch (mode) {
        case BotanicalPhyllotaxis::Alternate:      return "alternate";
        case BotanicalPhyllotaxis::Opposite:       return "opposite";
        case BotanicalPhyllotaxis::Whorled:        return "whorled";
        case BotanicalPhyllotaxis::Fascicle:       return "fascicle";
        case BotanicalPhyllotaxis::ScaleImbricate: return "scale-imbricate";
        default:                                   return "unknown";
    }
}

bool botanicalPhyllotaxisFromKey(const char* key, BotanicalPhyllotaxis& out) {
    if (!key) return false;
    for (std::size_t i = 0; i < kBotanicalPhyllotaxisCount; ++i) {
        const auto mode = static_cast<BotanicalPhyllotaxis>(i);
        if (std::strcmp(key, botanicalPhyllotaxisKey(mode)) == 0) {
            out = mode;
            return true;
        }
    }
    return false;
}
