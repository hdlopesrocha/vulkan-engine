#pragma once

#include <string>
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
    std::string key;
    for (const char* p = name; *p; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c == ' ' || c == '-') key.push_back('_');
        else key.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
    if (key == "preview") { out = RenderQualityPreset::Preview; return true; }
    if (key == "standard") { out = RenderQualityPreset::Standard; return true; }
    if (key == "high_quality" || key == "highquality") { out = RenderQualityPreset::HighQuality; return true; }
    if (key == "ultra") { out = RenderQualityPreset::Ultra; return true; }
    if (key == "custom") { out = RenderQualityPreset::Custom; return true; }
    return false;
}
