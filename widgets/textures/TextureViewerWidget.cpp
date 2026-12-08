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
        .groupIndex = groupIndex,
        .videoMaterialIndex = videoMaterialIndex,
        .onMaterialChanged = onMaterialChanged,
        .videoSlotNamesProvider = videoSlotNamesProvider,
        .videoPreviewProvider = videoPreviewProvider,
        .onFocusVideoCube = onFocusVideoCube,
    };

    if (!ImGui::BeginTabBar("TextureViewerTabs")) return;
    if (ImGui::BeginTabItem("Materials")) {
        textures_ui::drawMaterialsTab(ctx);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Groups")) {
        textures_ui::drawGroupsTab(ctx);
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
