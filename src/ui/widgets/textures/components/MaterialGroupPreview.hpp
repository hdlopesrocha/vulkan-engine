#pragma once

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

#include "src/geometry/materials/MaterialGroup.hpp"

// Small 2D preview of one MaterialGroup: its variations' albedo layers stacked
// with alpha derived from their authored participation (weight * 2^(2*bias)).
// Textures are borrowed from TextureArrayManager through the provider.
namespace MaterialGroupPreview {

using AlbedoProvider = std::function<ImTextureID(uint32_t)>;

inline void draw(const char* id, const MaterialGroup& group,
                 const AlbedoProvider& albedo, float size = 128.0f) {
    const float dim = std::max(32.0f, size);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + dim, pos.y + dim);
    ImGui::InvisibleButton(id, ImVec2(dim, dim));

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(pos, max, true);
    const float cell = dim / 8.0f;
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            const ImU32 color = ((x + y) & 1) ? IM_COL32(52, 56, 64, 255)
                                              : IM_COL32(76, 82, 92, 255);
            drawList->AddRectFilled(ImVec2(pos.x + x * cell, pos.y + y * cell),
                                    ImVec2(pos.x + (x + 1) * cell,
                                           pos.y + (y + 1) * cell), color);
        }
    }

    float accumulated = 0.0f;
    bool any = false;
    if (albedo) {
        for (const MaterialVariation& variation : group.variations) {
            const float participation = std::max(0.0f, variation.weight) *
                std::exp2(std::clamp(variation.bias, -1.0f, 1.0f) * 2.0f);
            if (participation <= 0.0f) continue;
            const ImTextureID tex = albedo(variation.materialIndex);
            if (!tex) continue;
            const float alpha = accumulated > 0.0f
                ? participation / (accumulated + participation) : 1.0f;
            accumulated += participation;
            const int a = std::clamp(static_cast<int>(alpha * 255.0f + 0.5f), 0, 255);
            drawList->AddImage(tex, pos, max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                               IM_COL32(255, 255, 255, a));
            any = true;
        }
    }
    drawList->PopClipRect();

    if (!any) ImGui::TextDisabled("No variation albedos available");
    ImGui::Text("%s", group.name.empty() ? "unnamed group" : group.name.c_str());
    ImGui::TextDisabled("%zu variation(s)  id %u", group.variations.size(), group.id);
}

} // namespace MaterialGroupPreview
