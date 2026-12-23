#include "src/core/character/BodyTypePreset.hpp"

#include <cstring>

const char* bodyTypePresetKey(BodyTypePreset preset) {
    switch (preset) {
        case BodyTypePreset::VeryLean: return "very-lean";
        case BodyTypePreset::Athletic: return "athletic";
        case BodyTypePreset::Muscular: return "muscular";
        case BodyTypePreset::Average: return "average";
        case BodyTypePreset::Overweight: return "overweight";
        case BodyTypePreset::Obese: return "obese";
        case BodyTypePreset::NaturallyBroad: return "naturally-broad";
        case BodyTypePreset::NaturallyNarrow: return "naturally-narrow";
        case BodyTypePreset::Count: break;
    }
    return "unknown";
}

const char* bodyTypePresetDisplayName(BodyTypePreset preset) {
    switch (preset) {
        case BodyTypePreset::VeryLean: return "Very Lean";
        case BodyTypePreset::Athletic: return "Athletic";
        case BodyTypePreset::Muscular: return "Muscular";
        case BodyTypePreset::Average: return "Average";
        case BodyTypePreset::Overweight: return "Overweight";
        case BodyTypePreset::Obese: return "Obese";
        case BodyTypePreset::NaturallyBroad: return "Naturally Broad";
        case BodyTypePreset::NaturallyNarrow: return "Naturally Narrow";
        case BodyTypePreset::Count: break;
    }
    return "Unknown";
}

bool bodyTypePresetFromKey(const char* key, BodyTypePreset& out) {
    if (!key) return false;
    for (size_t i = 0; i < kBodyTypePresetCount; ++i) {
        const auto preset = static_cast<BodyTypePreset>(i);
        if (std::strcmp(key, bodyTypePresetKey(preset)) == 0) {
            out = preset;
            return true;
        }
    }
    return false;
}
