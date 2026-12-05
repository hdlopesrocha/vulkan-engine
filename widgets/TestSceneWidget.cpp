#include "TestSceneWidget.hpp"

#include <imgui.h>

#include "components/ColumnLayout.hpp"
#include "components/ColumnSection.hpp"
#include "components/WindowGuard.hpp"

TestSceneWidget::TestSceneWidget(ShapeCallback onShapeSelected)
    : Widget("Test Scene", u8"\uf1b2"),
      onShapeSelected_(std::move(onShapeSelected)) {
    isOpen = false;
}

void TestSceneWidget::render() {
    // Exclusive to TestScene tabs: the widget is neither drawn nor accessible
    // while another loader kind is active.
    if (!sceneActive_) return;

    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;

    ImGuiComponents::FieldLabel("Shape", "Single test shape placed at the origin");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    int index = static_cast<int>(selected_);
    if (ImGui::Combo("##TestShape", &index, kTestShapeNames,
                     static_cast<int>(TestShape::Count))) {
        selected_ = static_cast<TestShape>(index);
        if (onShapeSelected_) onShapeSelected_(selected_);
    }
    ImGui::TextDisabled("Rebuilds the active tab with only this shape.");
}
