#include "src/ui/widgets/textures/TextureViewerWidget.hpp"

#include <imgui.h>

#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/ui/widgets/textures/Context.hpp"
#include "src/ui/widgets/textures/GroupsTab.hpp"
#include "src/ui/widgets/textures/MaterialsTab.hpp"

void TextureViewerWidget::render() {
    if (!arrayManager || !materials) return;

    auto window = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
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
        .surfaceEffects = surfaceEffectStore,
        .materialIndex = currentIndex,
        .imageCount = imageCount,
        .pickerPages = pickerPages_,
        .groupIndex = groupIndex,
        .previewMap = previewMap_,
        .videoMaterialIndex = videoMaterialIndex,
        .onMaterialChanged = onMaterialChanged,
        .onSurfaceEffectsChanged = onSurfaceEffectsChanged,
        .videoSlotNamesProvider = videoSlotNamesProvider,
        .videoPreviewProvider = videoPreviewProvider,
        .onFocusVideoCube = onFocusVideoCube,
    };

    static const char* kSections[] = {
        "Standard Materials", "Video Materials", "Water Materials",
        "Foliage Materials", "Material Groups"
    };
    ImGuiComponents::SelectionMenuField("Editor Section", &section_, kSections, 5,
        "Choose the material family or material-group editor section.",
        320.0f);
    ImGuiComponents::ColSeparator(360.0f);
    if (section_ < 4) {
        const MaterialKind kind = static_cast<MaterialKind>(section_);
        MaterialProperties& mat = (*materials)[currentIndex];
        if (mat.kind != kind) {
            mat.kind = kind;
            if (onMaterialChanged) onMaterialChanged(currentIndex);
        }
        textures_ui::drawMaterialsTab(ctx);
    } else {
        textures_ui::drawGroupsTab(ctx);
    }
    currentIndex = ctx.materialIndex;
    groupIndex = ctx.groupIndex;
    previewMap_ = ctx.previewMap;
}

TextureViewerWidget::TextureViewerWidget() : Widget("Texture & Material Editor", WidgetCategory::Materials, u8"\uf03e") {}

void TextureViewerWidget::init(TextureArrayManager* arrayManager_,
                               std::vector<MaterialProperties>* materials_) {
    this->arrayManager = arrayManager_;
    this->materials = materials_;
}
