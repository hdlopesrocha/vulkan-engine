#pragma once

#include <imgui.h>

#include <algorithm>

#include "../../../materials/GroupMixerSettings.hpp"
#include "BumpMixControls.hpp"
#include "../../components/ImGuiHelpers.hpp"
#include "PerlinMixControls.hpp"
#include "VoronoiMixControls.hpp"

// Dispatches to the noise-specific components and exposes the shared height
// gate. Both mixing levels (MaterialGroup and TerrainGroupMixer) use it.
namespace MixerNoiseControls {

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Material Mixer Noise");

    int type = static_cast<int>(s.noiseType);
    static const char* kNoiseTypes[] = {"Perlin", "Voronoi"};
    if (ImGui::Combo("Noise Type", &type, kNoiseTypes, 2)) {
        s.noiseType = static_cast<MixingNoiseType>(std::clamp(type, 0, 1));
        changed = true;
    }
    int mode = static_cast<int>(s.blendMode);
    static const char* kBlendModes[] = {"Noise", "Bump height"};
    if (ImGui::Combo("Blend Mode", &mode, kBlendModes, 2)) {
        s.blendMode = static_cast<MixerBlendMode>(std::clamp(mode, 0, 1));
        changed = true;
    }

    if (s.noiseType == MixingNoiseType::Voronoi)
        changed |= VoronoiMixControls::draw("voronoi", s);
    else
        changed |= PerlinMixControls::draw("perlin", s);
    if (s.blendMode == MixerBlendMode::Bump)
        changed |= BumpMixControls::draw("bump", s);

    ImGui::SeparatorText("World Height Gate");
    changed |= ImGui::SliderFloat("Height Influence", &s.heightInfluence, 0.0f, 1.0f);
    changed |= ImGui::DragFloat2("Height Range", &s.heightMin, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace MixerNoiseControls
