#include "MixerWidget.hpp"

#include <imgui.h>

#include "MixerTabs.hpp"
#include "../components/WindowGuard.hpp"
#include "../../materials/MaterialMixLibrary.hpp"
#include "../../vulkan/resources/TextureArrayManager.hpp"

MixerWidget::MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library,
                         TextureArrayManager& textures)
    : Widget("Texture Mixer", u8"\uf0c3"), context_{manager, library, &textures} {
    isOpen = false;
}

void MixerWidget::render() {
    if (!isOpen) return;
    ImGui::SetNextWindowSize(ImVec2(720, 640), ImGuiCond_FirstUseEver);
    ImGuiHelpers::WindowGuard window(displayTitle().c_str(), &isOpen);
    if (!window.visible()) return;
    context_.entry = context_.manager.getSelectedEntry();

    if (!ImGui::BeginTabBar("MixerTabs")) return;
    if (ImGui::BeginTabItem("Mixers")) {
        mixer_ui::drawMixersTab(context_);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Preview")) {
        mixer_ui::drawPreviewTab(context_);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Noise / Bump")) {
        if (mixer_ui::drawNoiseTab(context_)) context_.library.touch();
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
}
