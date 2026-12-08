#pragma once

#include <imgui.h>

#include <algorithm>
#include <functional>
#include <string>

#include "../../../materials/TextureMaterialMixer.hpp"

// Small 2D preview of an explicit-weight Texture Mixer. Each contribution's
// albedo is drawn over the previous ones with alpha = weight / accumulated
// weight, which produces their weighted average (the first visible layer is
// drawn opaque). Textures are borrowed from TextureArrayManager through the
// supplied provider; no GPU resources are owned here.
namespace MixerTexturePreview {

using AlbedoProvider = std::function<ImTextureID(uint32_t)>;

inline void draw(const char* id, const TextureMaterialMixer& mixer,
                 const AlbedoProvider& albedo, float size = 140.0f) {
    const float dim = std::max(32.0f, size);
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const ImVec2 max(pos.x + dim, pos.y + dim);
    ImGui::InvisibleButton(id, ImVec2(dim, dim));

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->PushClipRect(pos, max, true);

    // Neutral checkerboard so partially transparent or missing layers are
    // visible instead of blending against an arbitrary window colour.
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
    for (const TextureMaterialMixer::Entry& entry : mixer.entries) {
        const float weight = std::max(0.0f, entry.weight);
        if (weight <= 0.0f || !albedo) continue;
        const ImTextureID tex = albedo(entry.material);
        if (!tex) continue;
        const float alpha = accumulated > 0.0f
            ? weight / (accumulated + weight) : 1.0f;
        accumulated += weight;
        const int a = std::clamp(static_cast<int>(alpha * 255.0f + 0.5f), 0, 255);
        drawList->AddImage(tex, pos, max, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f),
                           IM_COL32(255, 255, 255, a));
        any = true;
    }
    drawList->PopClipRect();

    if (!any) ImGui::TextDisabled("No albedo textures for this mixer");
    ImGui::Text("%s", mixer.name.empty() ? "unnamed mixer" : mixer.name.c_str());
    ImGui::TextDisabled("Weighted albedo blend (%zu material(s))", mixer.entries.size());
}

} // namespace MixerTexturePreview
