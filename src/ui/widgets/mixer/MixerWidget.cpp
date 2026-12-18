#include "src/ui/widgets/mixer/MixerWidget.hpp"

#include <imgui.h>

#include "src/ui/widgets/mixer/MixerPanel.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"

MixerWidget::MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library,
                         TextureArrayManager& textures)
    : Widget("Texture Mixer Editor", WidgetCategory::Materials, u8"\uf0c3"),
      context_{manager, library, &textures, nullptr, maskSettings_, noise_, heights_, pickerPages_, navigatorPage_, 0, 0, -1} {
    open_ = false;
}

void MixerWidget::render() {
    if (!open_) return;
    ImGui::SetNextWindowSize(ImVec2(820, 760), ImGuiCond_FirstUseEver);
    WindowGuard window(displayTitle().c_str(), &open_);
    if (!window.visible()) return;
    context_.entry = context_.manager.getSelectedEntry();
    if (mixer_ui::drawMixerPanel(context_)) context_.library.touch();
}
