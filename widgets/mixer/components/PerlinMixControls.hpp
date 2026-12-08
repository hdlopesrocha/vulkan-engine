#pragma once

#include <imgui.h>

#include <algorithm>

#include "../../../materials/GroupMixerSettings.hpp"
#include "../../components/ImGuiHelpers.hpp"

// Perlin-specific controls for one mixing level. Header-only and stateless:
// the caller owns the settings and the dirty flag.
namespace PerlinMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Perlin Noise");
    ImGuiHelpers::SetTooltipIfHovered("Precomputed seamless fBm slices sampled by world position.");
    changed |= ImGui::DragFloat("Scale", &s.noiseScale, 0.0005f, 0.0001f, 1.0f, "%.5f");
    ImGuiHelpers::SetTooltipIfHovered("World-space frequency (1 / feature wavelength in metres).");
    changed |= ImGui::DragFloat2("Offset", &s.noiseOffset.x, 0.5f);
    int slice = static_cast<int>(s.noiseLayer);
    if (ImGui::SliderInt("Noise Slice", &slice, 0, 31)) {
        s.noiseLayer = static_cast<uint32_t>(std::max(0, slice));
        changed = true;
    }
    int octaves = static_cast<int>(s.octaves);
    if (ImGui::SliderInt("Octaves", &octaves, 1, 4)) {
        s.octaves = static_cast<uint32_t>(std::clamp(octaves, 1, 4));
        changed = true;
    }
    ImGuiHelpers::SetTooltipIfHovered("fBm octaves sampled from the same slice at detuned frequencies.");
    changed |= ImGui::SliderFloat("Persistence", &s.persistence, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Intensity", &s.blendIntensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Contrast", &s.blendContrast, 0.0f, 4.0f);
    changed |= ImGui::SliderFloat("Transition Width", &s.blendWidth, 0.01f, 1.0f);
    ImGuiHelpers::SetTooltipIfHovered("Small = crisp seam, large = soft interpenetration.");
    ImGui::PopID();
    return changed;
}

} // namespace PerlinMixControls
