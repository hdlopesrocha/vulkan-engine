#include "src/ui/widgets/textures/components/MaterialGroupEditor.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

#include "src/geometry/materials/MaterialVariation.hpp"
#include "src/ui/widgets/mixer/components/MixerNoiseControls.hpp"

namespace MaterialGroupEditor {

void draw(const char* id, MaterialGroup& group, uint32_t currentMaterial,
          const MaterialGroupPreview::AlbedoProvider& albedo, bool& changed) {
    ImGui::PushID(id);

    std::array<char, 128> name{};
    std::snprintf(name.data(), name.size(), "%s", group.name.c_str());
    if (ImGui::InputText("Name", name.data(), name.size())) {
        group.name = name.data();
        changed = true;
    }
    ImGui::TextDisabled("Group id %u", group.id);

    ImGui::SeparatorText("Variations");
    for (size_t i = 0; i < group.variations.size(); ++i) {
        MaterialVariation& variation = group.variations[i];
        ImGui::PushID(static_cast<int>(i));
        if (albedo) {
            const ImTextureID tex = albedo(variation.materialIndex);
            if (tex) ImGui::Image(tex, ImVec2(40.0f, 40.0f));
            else ImGui::TextDisabled("no albedo");
            ImGui::SameLine();
        }
        int material = static_cast<int>(variation.materialIndex);
        if (ImGui::DragInt("Material", &material, 1.0f, 0, 65535)) {
            variation.materialIndex = static_cast<uint32_t>(std::max(0, material));
            changed = true;
        }
        changed |= ImGui::SliderFloat("Weight", &variation.weight, 0.0f, 2.0f);
        changed |= ImGui::SliderFloat("Bias", &variation.bias, -1.0f, 1.0f);
        if (group.variations.size() > 1 && ImGui::Button("Remove variation")) {
            group.variations.erase(group.variations.begin() + static_cast<ptrdiff_t>(i));
            changed = true;
            ImGui::PopID();
            break;
        }
        ImGui::PopID();
    }
    if (group.variations.size() < MaterialGroup::kMaxVariations &&
        ImGui::Button("Add variation from current material")) {
        group.variations.push_back({currentMaterial, 1.0f, 0.0f, 0});
        changed = true;
    }

    changed |= ImGui::SliderFloat("Variation Influence", &group.variationInfluence, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Texture Scale", &group.textureScale, 0.01f, 64.0f);

    changed |= MixerNoiseControls::draw("groupMixer", group.mixer);

    ImGui::SeparatorText("Vegetation signals");
    changed |= ImGui::DragFloat4("Density (grass/bush/ground/tree)",
                                 &group.vegetationDensity.x, 0.01f, 0.0f, 1.0f);
    changed |= ImGui::DragFloat4("Tint (rgb/canopy)",
                                 &group.vegetationTint.x, 0.01f, 0.0f, 2.0f);
    ImGui::PopID();
}

} // namespace MaterialGroupEditor
