#pragma once

#include <imgui.h>

#include <algorithm>

#include "../../../materials/GroupMixerSettings.hpp"
#include "../../components/ImGuiHelpers.hpp"

// Voronoi-specific controls, shown only when the mixer selects Voronoi noise.
namespace VoronoiMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Voronoi Noise");
    ImGuiHelpers::SetTooltipIfHovered("Analytic cell mask; every knob is evaluated in the shader.");
    changed |= ImGui::SliderFloat("Cell Scale", &s.voronoiCellScale, 0.01f, 8.0f, "%.3f");
    ImGuiHelpers::SetTooltipIfHovered("Cells per world unit. Larger = smaller cells.");
    changed |= ImGui::SliderFloat("Jitter", &s.voronoiJitter, 0.0f, 1.0f);
    ImGuiHelpers::SetTooltipIfHovered("How far each cell seed moves from its centre.");
    changed |= ImGui::SliderFloat("Border Width", &s.voronoiBorder, 0.01f, 1.0f);
    ImGuiHelpers::SetTooltipIfHovered("Width of the cell-boundary transition.");
    int metric = static_cast<int>(s.voronoiMetric);
    static const char* kMetrics[] = {"Euclidean", "Manhattan"};
    if (ImGui::Combo("Distance Metric", &metric, kMetrics, 2)) {
        s.voronoiMetric = static_cast<uint32_t>(std::clamp(metric, 0, 1));
        changed = true;
    }
    // Shared shaping knobs still apply to the Voronoi mask.
    changed |= ImGui::SliderFloat("Intensity", &s.blendIntensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Contrast", &s.blendContrast, 0.0f, 4.0f);
    changed |= ImGui::SliderFloat("Transition Width", &s.blendWidth, 0.01f, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace VoronoiMixControls
