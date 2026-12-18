#include "src/ui/widgets/textures/GroupsTab.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "src/geometry/materials/MaterialGroup.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/geometry/materials/MaterialVariation.hpp"
#include "src/ui/widgets/textures/components/MaterialGroupEditor.hpp"
#include "src/ui/widgets/textures/components/MaterialGroupPreview.hpp"

namespace textures_ui {

bool drawGroupsTab(Context& ctx) {
    ImGui::TextDisabled("Material groups: create, edit and preview their albedo variations.");
    if (!ctx.library) {
        ImGui::TextDisabled("No material library is bound to this panel.");
        return false;
    }

    if (ImGui::Button("Create group from current material")) {
        MaterialGroup group;
        group.name = "Group " + std::to_string(ctx.library->groupCount());
        group.variations.push_back({static_cast<uint32_t>(ctx.materialIndex),
                                    1.0f, 0.0f, 0});
        ctx.groupIndex = static_cast<int>(ctx.library->addGroup(std::move(group)));
        ctx.library->touch();
    }

    // Same borrowed-layer descriptor provider the Mixer window uses: material
    // ids within the source-pack range have baked albedo images.
    const MaterialGroupPreview::AlbedoProvider albedo =
        [&ctx](uint32_t material) -> ImTextureID {
        if (material >= ctx.textures.layerAmount) return 0;
        return ctx.textures.getImTexture(static_cast<size_t>(material), 0);
    };

    const uint32_t count = ctx.library->groupCount();
    if (count == 0) {
        ImGui::TextDisabled("No groups yet — create one above.");
        return false;
    }
    if (ctx.groupIndex >= static_cast<int>(count)) ctx.groupIndex = static_cast<int>(count) - 1;

    ImGui::SeparatorText("All material groups");
    // Evenly spaced columns span the full window width instead of leaving a
    // ragged right edge after the last thumbnail.
    const int columns = std::max(1, static_cast<int>(
        ImGui::GetContentRegionAvail().x / 140.0f));
    ImGui::Columns(columns, "groupGrid", false);
    for (uint32_t i = 0; i < count; ++i) {
        MaterialGroupPreview::draw(("groupPreview" + std::to_string(i)).c_str(),
                                   ctx.library->group(i), albedo, 128.0f);
        if (ImGui::Button(("Select##group" + std::to_string(i)).c_str())) {
            ctx.groupIndex = static_cast<int>(i);
        }
        ImGui::NextColumn();
    }
    ImGui::Columns(1);

    if (ctx.groupIndex >= 0) {
        ImGui::SeparatorText("Selected group");
        MaterialGroup& group = ctx.library->group(static_cast<uint32_t>(ctx.groupIndex));
        bool changed = false;
        MaterialGroupEditor::draw("selectedGroup", group,
                                  static_cast<uint32_t>(ctx.materialIndex), albedo, changed);
        if (changed) ctx.library->touch();
    }
    return false;
}

} // namespace textures_ui
