#pragma once

#include <string_view>

enum class RenderQualityPreset {
    Preview = 0,
    Standard,
    HighQuality,
    Ultra,
    Custom
};

inline const char* renderQualityPresetName(RenderQualityPreset preset) {
    switch (preset) {
        case RenderQualityPreset::Preview: return "Preview";
        case RenderQualityPreset::Standard: return "Standard";
        case RenderQualityPreset::HighQuality: return "high_quality";
        case RenderQualityPreset::Ultra: return "Ultra";
        case RenderQualityPreset::Custom: return "Custom";
    }
    return "Standard";
}

inline bool renderQualityPresetFromName(const char* name, RenderQualityPreset& out) {
    if (!name) return false;
    if (std::string_view(name) == "preview") { out = RenderQualityPreset::Preview; return true; }
    if (std::string_view(name) == "standard") { out = RenderQualityPreset::Standard; return true; }
    if (std::string_view(name) == "high_quality") { out = RenderQualityPreset::HighQuality; return true; }
    if (std::string_view(name) == "ultra") { out = RenderQualityPreset::Ultra; return true; }
    if (std::string_view(name) == "custom") { out = RenderQualityPreset::Custom; return true; }
    return false;
}
