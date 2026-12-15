#include "AuroraWidget.hpp"
#include "../../components/ImGuiHelpers.hpp"
#include "../../components/WindowGuard.hpp"

#include <algorithm>

AuroraWidget::AuroraWidget(AuroraSettings& settingsRef)
    : Widget("Aurora", u8"\uf0eb"), settings(settingsRef) {}

void AuroraWidget::render() {
    ImGuiHelpers::WindowGuard wg(displayTitle().c_str(), &isOpen);
    if (!wg.visible()) return;
    renderContent();
}

void AuroraWidget::renderContent() {
    ImGui::TextWrapped(
        "Aurora is an IFS fractal accumulated on the GPU: every frame compute "
        "passes run a chaos game over four determinant-weighted affine maps "
        "plus a twist, building a 256x256 density/address texture. The sky "
        "mixes low/high colours by base-4 address and elevation, applies a "
        "Gaussian glow and fades the horizon and above Height. It is gated "
        "by night, so it only shows after sunset. Season palettes blend their "
        "own aurora block; edit it in the Season tab.");
    ImGui::Separator();

    ImGui::Checkbox("Aurora Enabled", &settings.enabled);
    ImGuiHelpers::SetTooltipIfHovered(
        "Master toggle for the aurora. Off skips the compute passes and draws "
        "nothing even at night.");

    ImGui::Separator();
    ImGui::SliderFloat("Intensity", &settings.intensity, 0.0f, 3.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Overall curtain radiance multiplier.");
    ImGui::SliderFloat("Speed", &settings.speed, 0.0f, 5.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Temporal evolution rate of the chaos-game twist and sky drift.");
    ImGui::SliderFloat("Coverage", &settings.coverage, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Density threshold: higher shows more of the accumulated attractor.");
    ImGui::SliderFloat("Height", &settings.height, 0.05f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Normalised elevation top fade above the horizon.");
    ImGui::SliderFloat("Twist", &settings.twist, 0.0f, 4.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Strength of the nonlinear twist rotation applied during the chaos game.");

    ImGui::Separator();
    ImGui::SliderInt("IFS Iterations", &settings.iterations, 8, 48);
    ImGuiHelpers::SetTooltipIfHovered(
        "Chaos-game steps per compute sample chain (after burn-in). Higher = "
        "finer, denser attractor detail with more GPU atomics.");
    ImGui::SliderFloat("Glow", &settings.glow, 0.0f, 1.0f, "%.2f");
    ImGuiHelpers::SetTooltipIfHovered(
        "Weight of the 5x5 Gaussian halo blended around the accumulated density.");

    ImGui::Separator();
    float colorLow[3] = { settings.colorLow.r, settings.colorLow.g, settings.colorLow.b };
    if (ImGui::ColorEdit3("Color Low", colorLow)) {
        settings.colorLow = glm::vec3(colorLow[0], colorLow[1], colorLow[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Curtain address colour near the low/horizon end of the curtain.");
    float colorHigh[3] = { settings.colorHigh.r, settings.colorHigh.g, settings.colorHigh.b };
    if (ImGui::ColorEdit3("Color High", colorHigh)) {
        settings.colorHigh = glm::vec3(colorHigh[0], colorHigh[1], colorHigh[2]);
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Curtain address colour near the high/zenith end of the curtain.");

    // Defensive clamp of values that may arrive from presets or text input.
    settings.intensity = std::clamp(settings.intensity, 0.0f, 3.0f);
    settings.speed = std::clamp(settings.speed, 0.0f, 5.0f);
    settings.coverage = std::clamp(settings.coverage, 0.0f, 1.0f);
    settings.height = std::clamp(settings.height, 0.05f, 1.0f);
    settings.twist = std::clamp(settings.twist, 0.0f, 4.0f);
    settings.glow = std::clamp(settings.glow, 0.0f, 1.0f);
    settings.iterations = std::clamp(settings.iterations, 8, 48);
}
