#include "src/world/worldgen/WorldGenerationQuality.hpp"

#include <cctype>
#include <string>

const char* worldGenerationQualityName(WorldGenerationQuality quality) {
    switch (quality) {
        case WorldGenerationQuality::Draft: return "Draft";
        case WorldGenerationQuality::Standard: return "Standard";
        case WorldGenerationQuality::High: return "High";
        default: return "?";
    }
}

WorldGenerationQuality worldGenerationQualityFromName(const char* name) {
    if (name == nullptr) return WorldGenerationQuality::Standard;
    std::string key;
    for (const char* p = name; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (std::isalnum(c)) key.push_back(static_cast<char>(std::tolower(c)));
    }
    if (key == "draft" || key == "low") return WorldGenerationQuality::Draft;
    if (key == "high" || key == "ultra") return WorldGenerationQuality::High;
    return WorldGenerationQuality::Standard;
}

float worldGenerationQualityResolutionScale(WorldGenerationQuality quality) {
    switch (quality) {
        case WorldGenerationQuality::Draft: return 2.0f;
        case WorldGenerationQuality::Standard: return 1.0f;
        case WorldGenerationQuality::High: return 0.5f;
        default: return 1.0f;
    }
}
