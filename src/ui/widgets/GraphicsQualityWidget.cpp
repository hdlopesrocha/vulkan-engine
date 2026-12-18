#include "src/ui/widgets/GraphicsQualityWidget.hpp"

#include "src/core/commands/CommandManager.hpp"
#include "src/commands/render/ApplyGraphicsQualityCommand.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

#include <imgui.h>
#include <memory>

GraphicsQualityWidget::GraphicsQualityWidget(CommandManager* commandManager_)
    : Widget("Graphics Quality Presets", WidgetCategory::Rendering), commandManager(commandManager_) {
    // Part of the main UI: visible on startup, still togglable from the
    // Windows menu like every other widget.
    open_ = true;
}

void GraphicsQualityWidget::render() {
    if (!commandManager) return;

    // Decoration-free overlay anchored to the extreme right edge (bottom-right
    // with pivot (1,1)), matching the Stats/Gamepad overlay style. Pivot +
    // ImGuiCond_Always keeps it pinned there even if the ini file moves it.
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
                                   ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoFocusOnAppearing |
                                   ImGuiWindowFlags_NoNav;
    const float padding = 10.0f;
    const ImVec2 display = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(display.x - padding, display.y - padding),
                            ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowBgAlpha(0.35f);

    ImGui::Begin(displayTitle().c_str(), nullptr, flags);

    ImGui::TextUnformatted("Graphics");

    if (ImGui::Button("Maximum", ImVec2(120.0f, 0.0f))) {
        commandManager->queue(std::make_shared<ApplyGraphicsQualityCommand>(GraphicsQuality::Maximum));
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "All ray-march techniques on: SDF sun shadows, water reflections and "
        "refractions, diffuse GI, volumetric clouds, atmospheric rays, wind "
        "(vegetation, clouds, water, fire), generic SDF marching, wind "
        "isosurface and ray-marched droplets. Tessellation, true raymarched "
        "displacement / 3D procedural SDF CSG, reference march tiers and "
        "bladed grass restored.");

    if (ImGui::Button("Minimal", ImVec2(120.0f, 0.0f))) {
        commandManager->queue(std::make_shared<ApplyGraphicsQualityCommand>(GraphicsQuality::Minimal));
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Default one-march preset: only the primary octree Solid/Water march "
        "runs, on the flat base SDF (tessellation and true displacement / 3D "
        "procedural SDF CSG off). Shadows, reflections, refractions, diffuse "
        "GI, clouds, atmospheric rays, wind, generic SDF marching, wind "
        "isosurface, trails and droplets off. Analytic fog stays; grass off, "
        "trees stay on.");

    ImGui::End();
}
