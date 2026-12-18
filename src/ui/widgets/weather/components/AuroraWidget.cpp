#include "src/ui/widgets/weather/components/AuroraWidget.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

#include <algorithm>

namespace {

bool sameAuroraSettings(const AuroraSettings& a, const AuroraSettings& b) {
    return a.enabled == b.enabled && a.type == b.type &&
           a.intensity == b.intensity && a.speed == b.speed &&
           a.coverage == b.coverage && a.height == b.height &&
           a.twist == b.twist && a.iterations == b.iterations &&
           a.glow == b.glow &&
           a.colorLow.x == b.colorLow.x && a.colorLow.y == b.colorLow.y &&
           a.colorLow.z == b.colorLow.z &&
           a.colorHigh.x == b.colorHigh.x && a.colorHigh.y == b.colorHigh.y &&
           a.colorHigh.z == b.colorHigh.z;
}

} // namespace

AuroraWidget::AuroraWidget(AuroraSettings& settingsRef)
    : Widget("Aurora Settings", WidgetCategory::World, u8"\uf0eb"), settings(settingsRef) {}

void AuroraWidget::render() {
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    renderContent();
}

bool AuroraWidget::renderContent() {
    const AuroraSettings before = settings;
    ImGui::TextWrapped(
        "Aurora pattern selector and tuning. IFS Fractal accumulates a GPU "
        "chaos-game texture each frame; Ridged Noise, Plasma Curtain, Plasma "
        "Vortex and Vertical Volumetric are evaluated procedurally in the sky "
        "shader. All types share intensity, speed, coverage, height, twist, "
        "glow and the low/high colours. It is gated by night, so it only shows "
        "after sunset.");
    ImGui::Separator();

    ImGui::Checkbox("Aurora Enabled", &settings.enabled);
    ImGuiHelpers::SetTooltipIfHovered(
        "Master toggle for the aurora. Off skips the IFS compute passes and "
        "draws nothing even at night.");

    int typeIndex = std::clamp(static_cast<int>(settings.type), 0,
                               kAuroraTypeCount - 1);
    if (ImGui::Combo("Type", &typeIndex, kAuroraTypeNames, kAuroraTypeCount)) {
        settings.type = static_cast<AuroraType>(typeIndex);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Aurora pattern: IFS Fractal (GPU chaos-game texture), Ridged Noise "
        "(ridged-fBm curtains), Plasma Curtain (flowing bands), Plasma Vortex "
        "(swirling spiral), Vertical Volumetric (ray-marched vertical curtains).");

    ImGui::Separator();
    ImGui::SliderFloat("Intensity", &settings.intensity, 0.0f, 3.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Overall aurora radiance multiplier.");
    ImGui::SliderFloat("Speed", &settings.speed, 0.0f, 5.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Temporal evolution rate of the aurora animation.");
    ImGui::SliderFloat("Coverage", &settings.coverage, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Density threshold: higher shows more of the aurora field.");
    ImGui::SliderFloat("Height", &settings.height, 0.05f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Normalised elevation top fade above the horizon.");
    ImGui::SliderFloat("Twist", &settings.twist, 0.0f, 4.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Strength of the IFS fold or plasma/vortex warp distortion.");

    ImGui::Separator();
    const bool isIfs = settings.type == AuroraType::Ifs;
    ImGui::BeginDisabled(!isIfs);
    ImGui::SliderInt("IFS Iterations", &settings.iterations, 8, 48);
    ImGui::EndDisabled();
    ImGuiHelpers::SetTooltipIfHovered(
        "IFS Fractal only: chaos-game steps per compute sample chain (after "
        "burn-in). Higher = finer, denser attractor detail with more GPU atomics.");
    ImGui::SliderFloat("Glow", &settings.glow, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Soft halo/glow around the aurora ribbons.");

    ImGui::Separator();
    float colorLow[3] = { settings.colorLow.r, settings.colorLow.g, settings.colorLow.b };
    if (ImGui::ColorEdit3("Color Low", colorLow)) {
        settings.colorLow = glm::vec3(colorLow[0], colorLow[1], colorLow[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Curtain colour near the low/horizon end of the aurora.");
    float colorHigh[3] = { settings.colorHigh.r, settings.colorHigh.g, settings.colorHigh.b };
    if (ImGui::ColorEdit3("Color High", colorHigh)) {
        settings.colorHigh = glm::vec3(colorHigh[0], colorHigh[1], colorHigh[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Curtain colour near the high/zenith end of the aurora.");

    // Defensive clamp of values that may arrive from presets or text input.
    if (static_cast<int>(settings.type) < 0 ||
        static_cast<int>(settings.type) >= kAuroraTypeCount) {
        settings.type = AuroraType::Ifs;
    }
    settings.intensity = std::clamp(settings.intensity, 0.0f, 3.0f);
    settings.speed = std::clamp(settings.speed, 0.0f, 5.0f);
    settings.coverage = std::clamp(settings.coverage, 0.0f, 1.0f);
    settings.height = std::clamp(settings.height, 0.05f, 1.0f);
    settings.twist = std::clamp(settings.twist, 0.0f, 4.0f);
    settings.glow = std::clamp(settings.glow, 0.0f, 1.0f);
    settings.iterations = std::clamp(settings.iterations, 8, 48);
    return !sameAuroraSettings(settings, before);
}
