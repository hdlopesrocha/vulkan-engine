#pragma once

#include <imgui.h>

#include "../../../materials/GroupMixerSettings.hpp"
#include "../../components/ImGuiHelpers.hpp"

// Controls for the bump-height mixing mode. The per-texture bump scale/bias and
// transition live on MaterialProperties (TextureViewerWidget); this component
// owns the shared blend region that decides which texture wins.
namespace BumpMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Bump Height Blend");
    ImGuiHelpers::SetTooltipIfHovered("Uses the height/bump maps to decide which texture is visibly higher.");
    changed |= ImGui::SliderFloat("Region Centre", &s.regionCenter, 0.0f, 1.0f);
    ImGuiHelpers::SetTooltipIfHovered("Below 0.5 favours the incoming texture; above 0.5 favours the existing one.");
    changed |= ImGui::SliderFloat("Region Width", &s.regionWidth, 0.01f, 1.0f);
    changed |= ImGui::SliderFloat("Bump Influence", &s.bumpInfluence, 0.0f, 1.0f);
    ImGuiHelpers::SetTooltipIfHovered("0 disables the bump override and restores the noise weights.");
    ImGui::TextDisabled("Per-texture bump scale/bias/transition are on the material page.");
    ImGui::PopID();
    return changed;
}

} // namespace BumpMixControls
