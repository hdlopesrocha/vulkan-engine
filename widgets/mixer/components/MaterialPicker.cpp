#include "MaterialPicker.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "../../../materials/MaterialGroup.hpp"
#include "../../../materials/MaterialMixLibrary.hpp"
#include "../../../vulkan/resources/TextureArrayManager.hpp"

namespace MaterialPicker {

bool draw(const char* id, TextureArrayManager& textures, MaterialMixLibrary& library,
          uint32_t& material, uint32_t& group, bool& isGroup, float thumb) {
    ImGui::PushID(id);
    bool changed = false;

    const char* kinds[] = {"Single texture", "Material group"};
    int kind = isGroup ? 1 : 0;
    if (ImGui::Combo("Kind", &kind, kinds, 2)) {
        isGroup = kind == 1;
        changed = true;
    }

    if (isGroup) {
        for (size_t i = 0; i < library.groupCount(); ++i) {
            const bool selected = group == i;
            if (ImGui::Selectable((std::to_string(i) + ": " + library.group(i).name).c_str(), selected)) {
                group = static_cast<uint32_t>(i);
                const MaterialGroup& g = library.group(static_cast<uint32_t>(i));
                if (!g.variations.empty()) material = g.variations.front().materialIndex;
                changed = true;
            }
        }
    } else {
        const int columns = std::max(1, static_cast<int>(
            ImGui::GetContentRegionAvail().x / (thumb + 6.0f)));
        for (uint32_t i = 0; i < textures.layerAmount; ++i) {
            if (i % static_cast<uint32_t>(columns) != 0) ImGui::SameLine();
            const ImTextureID tex = textures.getImTexture(i, 0);
            ImGui::PushID(static_cast<int>(i));
            bool clicked = false;
            if (tex) clicked = ImGui::ImageButton("material", tex, ImVec2(thumb, thumb));
            else clicked = ImGui::Button("empty", ImVec2(thumb, thumb));
            if (clicked) {
                material = i;
                changed = true;
            }
            if (material == i) {
                ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(),
                    ImGui::GetItemRectMax(), IM_COL32(0, 255, 200, 255));
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip("material %u", i);
            ImGui::PopID();
        }
    }
    ImGui::TextDisabled("Selected: %s %u", isGroup ? "group" : "material",
                        isGroup ? group : material);
    ImGui::PopID();
    return changed;
}

} // namespace MaterialPicker
