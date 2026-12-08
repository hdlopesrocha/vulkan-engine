#pragma once

#include <imgui.h>

#include <algorithm>

#include "../../../materials/GroupMixerSettings.hpp"
#include "BumpMixControls.hpp"
#include "../../components/ImGuiHelpers.hpp"
#include "PerlinMixControls.hpp"
#include "VoronoiMixControls.hpp"

// One function selector for the three ways a mixer can decide which texture
// wins: Perlin noise, Voronoi noise or bump-height dominance. The settings keep
// `noiseType` and `blendMode` as the underlying fields; the UI presents them as
// a single 3-way choice and shows only that function's parameters.
// Both mixing levels (MaterialGroup and TerrainGroupMixer) use it.
namespace MixerNoiseControls {

// 0 = Perlin, 1 = Voronoi, 2 = Bump height.
inline int mixingFunction(const GroupMixerSettings& s) {
    if (s.blendMode == MixerBlendMode::Bump) return 2;
    return s.noiseType == MixingNoiseType::Voronoi ? 1 : 0;
}

inline bool draw(const char* id, GroupMixerSettings& s) {
    ImGui::PushID(id);
    bool changed = false;
    ImGui::SeparatorText("Mixing Function");

    int function = mixingFunction(s);
    static const char* kFunctions[] = {"Perlin", "Voronoi", "Bump height"};
    if (ImGui::Combo("Function", &function, kFunctions, 3)) {
        function = std::clamp(function, 0, 2);
        if (function == 2) {
            s.blendMode = MixerBlendMode::Bump;
            // The chosen noise is kept so switching back restores it.
        } else {
            s.blendMode = MixerBlendMode::Noise;
            s.noiseType = function == 1 ? MixingNoiseType::Voronoi
                                        : MixingNoiseType::Perlin;
        }
        changed = true;
    }

    if (function == 2)
        changed |= BumpMixControls::draw("bump", s);
    else if (function == 1)
        changed |= VoronoiMixControls::draw("voronoi", s);
    else
        changed |= PerlinMixControls::draw("perlin", s);

    ImGui::SeparatorText("World Height Gate");
    changed |= ImGui::SliderFloat("Height Influence", &s.heightInfluence, 0.0f, 1.0f);
    changed |= ImGui::DragFloat2("Height Range", &s.heightMin, 1.0f);
    ImGui::PopID();
    return changed;
}

} // namespace MixerNoiseControls
