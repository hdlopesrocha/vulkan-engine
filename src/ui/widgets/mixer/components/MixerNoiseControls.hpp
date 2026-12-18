#pragma once

#include <imgui.h>

#include <algorithm>

#include "src/geometry/materials/GroupMixerSettings.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

// Mask controls for one GroupMixerSettings. The 3-way selector maps onto
// noiseType + blendMode; only the matching type's knobs are drawn.
namespace PerlinMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Perlin Noise");
    changed |= ImGui::DragFloat("Scale", &s.noiseScale, 0.0005f, 0.0001f, 1.0f, "%.5f");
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
    changed |= ImGui::SliderFloat("Persistence", &s.persistence, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Intensity", &s.blendIntensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Contrast", &s.blendContrast, 0.0f, 4.0f);
    changed |= ImGui::SliderFloat("Transition Width", &s.blendWidth, 0.01f, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace PerlinMixControls

namespace VoronoiMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Voronoi Noise");
    changed |= ImGui::SliderFloat("Cell Scale", &s.voronoiCellScale, 0.01f, 8.0f, "%.3f");
    changed |= ImGui::SliderFloat("Jitter", &s.voronoiJitter, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Border Width", &s.voronoiBorder, 0.01f, 1.0f);
    int metric = static_cast<int>(s.voronoiMetric);
    static const char* kMetrics[] = {"Euclidean", "Manhattan"};
    if (ImGui::Combo("Distance Metric", &metric, kMetrics, 2)) {
        s.voronoiMetric = static_cast<uint32_t>(std::clamp(metric, 0, 1));
        changed = true;
    }
    changed |= ImGui::SliderFloat("Intensity", &s.blendIntensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Contrast", &s.blendContrast, 0.0f, 4.0f);
    changed |= ImGui::SliderFloat("Transition Width", &s.blendWidth, 0.01f, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace VoronoiMixControls

namespace BumpMixControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Bump Height Blend");
    changed |= ImGui::SliderFloat("Region Centre", &s.regionCenter, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Region Width", &s.regionWidth, 0.01f, 1.0f);
    changed |= ImGui::SliderFloat("Bump Influence", &s.bumpInfluence, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Intensity", &s.blendIntensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Contrast", &s.blendContrast, 0.0f, 4.0f);
    changed |= ImGui::SliderFloat("Transition Width", &s.blendWidth, 0.01f, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace BumpMixControls

namespace MixerNoiseControls {

inline int maskType(const GroupMixerSettings& s) {
    if (s.blendMode == MixerBlendMode::Bump) return 2;
    return s.noiseType == MixingNoiseType::Voronoi ? 1 : 0;
}

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    int type = maskType(s);
    static const char* kTypes[] = {"Perlin", "Voronoi", "Bump height"};
    if (ImGui::Combo("Mask", &type, kTypes, 3)) {
        type = std::clamp(type, 0, 2);
        s.blendMode = type == 2 ? MixerBlendMode::Bump : MixerBlendMode::Noise;
        s.noiseType = type == 1 ? MixingNoiseType::Voronoi : MixingNoiseType::Perlin;
        changed = true;
    }
    if (type == 2) changed |= BumpMixControls::draw("bump", s);
    else if (type == 1) changed |= VoronoiMixControls::draw("voronoi", s);
    else changed |= PerlinMixControls::draw("perlin", s);

    ImGui::SeparatorText("World Height Gate");
    changed |= ImGui::SliderFloat("Height Influence", &s.heightInfluence, 0.0f, 1.0f);
    changed |= ImGui::DragFloat2("Height Range", &s.heightMin, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace MixerNoiseControls
