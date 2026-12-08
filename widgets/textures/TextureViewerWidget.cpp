#include "TextureViewerWidget.hpp"

#include <imgui.h>

#include "../components/ColumnLayout.hpp"
#include "../../materials/MaterialMixLibrary.hpp"
#include "Context.hpp"
#include "GroupsTab.hpp"
#include "MaterialsTab.hpp"

void TextureViewerWidget::render() {
    if (!arrayManager || !materials) return;

    auto window = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &isOpen);
    if (!window.visible()) return;

    if (materials->empty()) {
        ImGui::Text("No textures loaded");
        return;
    }

    textures_ui::Context ctx{
        .textures = *arrayManager,
        .materials = *materials,
        .library = materialMixLibrary,
        .video = videoService,
        .materialIndex = currentIndex,
        .imageCount = imageCount,
        .pickerPages = pickerPages_,
        .groupIndex = groupIndex,
        .videoMaterialIndex = videoMaterialIndex,
        .onMaterialChanged = onMaterialChanged,
        .videoSlotNamesProvider = videoSlotNamesProvider,
        .videoPreviewProvider = videoPreviewProvider,
        .onFocusVideoCube = onFocusVideoCube,
    };

    static const char* kTabs[] = {"Textures", "Video", "Water", "Foliage", "Groups"};
    if (!ImGui::BeginTabBar("TextureViewerTabs")) return;
    for (int tab = 0; tab < 5; ++tab) {
        if (!ImGui::BeginTabItem(kTabs[tab])) continue;
        if (tab < 4) {
            // The tab is the material type; the selected material follows it.
            const MaterialKind kind = static_cast<MaterialKind>(tab);
            MaterialProperties& mat = (*materials)[currentIndex];
            if (mat.kind != kind) {
                mat.kind = kind;
                if (onMaterialChanged) onMaterialChanged(currentIndex);
            }
            textures_ui::drawMaterialsTab(ctx);
        } else {
            textures_ui::drawGroupsTab(ctx);
        }
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    currentIndex = ctx.materialIndex;
    groupIndex = ctx.groupIndex;
}

TextureViewerWidget::TextureViewerWidget() : Widget("Textures", u8"\uf03e") {}

void TextureViewerWidget::init(TextureArrayManager* arrayManager_,
                               std::vector<MaterialProperties>* materials_) {
    this->arrayManager = arrayManager_;
    this->materials = materials_;
}
