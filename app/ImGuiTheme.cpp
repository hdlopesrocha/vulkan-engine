#include "ImGuiTheme.hpp"

namespace app {
namespace {

ImGuiStyle g_classicStyle;
bool g_classicCaptured = false;
Settings::UiTheme g_current = Settings::UiTheme::Futuristic;

ImVec4 rgba(float r, float g, float b, float a = 1.0f) {
    return ImVec4(r, g, b, a);
}

void ensureClassicCaptured() {
    if (g_classicCaptured) return;
    // VulkanApp::initImGui() applies StyleColorsDark() before the app setup;
    // snapshot that style once so switching back is lossless.
    g_classicStyle = ImGui::GetStyle();
    g_classicCaptured = true;
}

void applyFuturistic() {
    ensureClassicCaptured();
    ImGuiStyle& style = ImGui::GetStyle();
    style = g_classicStyle;

    // Minimal dark navy shell with a single cyan/teal accent family.
    style.Colors[ImGuiCol_Text]                  = rgba(0.80f, 0.91f, 0.95f);
    style.Colors[ImGuiCol_TextDisabled]          = rgba(0.34f, 0.47f, 0.52f);
    style.Colors[ImGuiCol_WindowBg]              = rgba(0.028f, 0.038f, 0.052f, 0.98f);
    style.Colors[ImGuiCol_ChildBg]               = rgba(0.022f, 0.032f, 0.044f, 0.98f);
    style.Colors[ImGuiCol_PopupBg]               = rgba(0.035f, 0.050f, 0.065f, 0.99f);
    style.Colors[ImGuiCol_Border]                = rgba(0.09f, 0.40f, 0.46f, 0.55f);
    style.Colors[ImGuiCol_BorderShadow]          = rgba(0.0f, 0.0f, 0.0f, 0.0f);
    style.Colors[ImGuiCol_FrameBg]               = rgba(0.045f, 0.075f, 0.095f);
    style.Colors[ImGuiCol_FrameBgHovered]        = rgba(0.075f, 0.16f, 0.19f);
    style.Colors[ImGuiCol_FrameBgActive]         = rgba(0.06f, 0.30f, 0.35f);
    style.Colors[ImGuiCol_TitleBg]               = rgba(0.018f, 0.028f, 0.038f);
    style.Colors[ImGuiCol_TitleBgActive]         = rgba(0.030f, 0.12f, 0.15f);
    style.Colors[ImGuiCol_TitleBgCollapsed]      = rgba(0.018f, 0.028f, 0.038f);
    style.Colors[ImGuiCol_MenuBarBg]             = rgba(0.022f, 0.034f, 0.046f);
    style.Colors[ImGuiCol_ScrollbarBg]           = rgba(0.018f, 0.026f, 0.036f);
    style.Colors[ImGuiCol_ScrollbarGrab]         = rgba(0.08f, 0.32f, 0.37f);
    style.Colors[ImGuiCol_ScrollbarGrabHovered]  = rgba(0.12f, 0.52f, 0.58f);
    style.Colors[ImGuiCol_ScrollbarGrabActive]   = rgba(0.16f, 0.72f, 0.78f);
    style.Colors[ImGuiCol_CheckMark]             = rgba(0.20f, 0.96f, 1.00f);
    style.Colors[ImGuiCol_SliderGrab]            = rgba(0.14f, 0.84f, 0.90f);
    style.Colors[ImGuiCol_SliderGrabActive]      = rgba(0.62f, 1.00f, 1.00f);
    style.Colors[ImGuiCol_Button]                = rgba(0.040f, 0.105f, 0.130f);
    style.Colors[ImGuiCol_ButtonHovered]         = rgba(0.065f, 0.33f, 0.39f);
    style.Colors[ImGuiCol_ButtonActive]          = rgba(0.10f, 0.56f, 0.63f);
    style.Colors[ImGuiCol_Header]                = rgba(0.050f, 0.24f, 0.29f);
    style.Colors[ImGuiCol_HeaderHovered]         = rgba(0.070f, 0.42f, 0.48f);
    style.Colors[ImGuiCol_HeaderActive]          = rgba(0.090f, 0.58f, 0.64f);
    style.Colors[ImGuiCol_Separator]             = rgba(0.08f, 0.35f, 0.40f, 0.60f);
    style.Colors[ImGuiCol_SeparatorHovered]      = rgba(0.15f, 0.68f, 0.74f, 0.80f);
    style.Colors[ImGuiCol_SeparatorActive]       = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_ResizeGrip]            = rgba(0.08f, 0.30f, 0.35f, 0.40f);
    style.Colors[ImGuiCol_ResizeGripHovered]     = rgba(0.15f, 0.62f, 0.68f, 0.70f);
    style.Colors[ImGuiCol_ResizeGripActive]      = rgba(0.28f, 0.92f, 1.00f, 0.90f);
    style.Colors[ImGuiCol_InputTextCursor]       = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_Tab]                   = rgba(0.025f, 0.060f, 0.080f);
    style.Colors[ImGuiCol_TabHovered]            = rgba(0.080f, 0.42f, 0.48f);
    style.Colors[ImGuiCol_TabSelected]           = rgba(0.040f, 0.26f, 0.31f);
    style.Colors[ImGuiCol_TabSelectedOverline]   = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_TabDimmed]             = rgba(0.022f, 0.045f, 0.060f);
    style.Colors[ImGuiCol_TabDimmedSelected]     = rgba(0.030f, 0.16f, 0.20f);
    style.Colors[ImGuiCol_PlotLines]             = rgba(0.15f, 0.68f, 0.76f);
    style.Colors[ImGuiCol_PlotLinesHovered]      = rgba(0.40f, 0.98f, 1.00f);
    style.Colors[ImGuiCol_PlotHistogram]         = rgba(0.10f, 0.58f, 0.66f);
    style.Colors[ImGuiCol_PlotHistogramHovered]  = rgba(0.40f, 0.98f, 1.00f);
    style.Colors[ImGuiCol_TableHeaderBg]         = rgba(0.030f, 0.075f, 0.095f);
    style.Colors[ImGuiCol_TableBorderStrong]     = rgba(0.08f, 0.36f, 0.42f);
    style.Colors[ImGuiCol_TableBorderLight]      = rgba(0.06f, 0.20f, 0.24f);
    style.Colors[ImGuiCol_TableRowBg]            = rgba(0.0f, 0.0f, 0.0f, 0.0f);
    style.Colors[ImGuiCol_TableRowBgAlt]         = rgba(0.06f, 0.10f, 0.12f, 0.35f);
    style.Colors[ImGuiCol_TextLink]              = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_TextSelectedBg]        = rgba(0.10f, 0.52f, 0.60f, 0.65f);
    style.Colors[ImGuiCol_DragDropTarget]        = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_NavCursor]             = rgba(0.30f, 0.95f, 1.00f);
    style.Colors[ImGuiCol_NavWindowingHighlight] = rgba(0.30f, 0.95f, 1.00f, 0.80f);
    style.Colors[ImGuiCol_NavWindowingDimBg]     = rgba(0.01f, 0.015f, 0.02f, 0.70f);
    style.Colors[ImGuiCol_ModalWindowDimBg]      = rgba(0.01f, 0.015f, 0.02f, 0.72f);

    style.WindowPadding = ImVec2(10.0f, 8.0f);
    style.FramePadding = ImVec2(8.0f, 4.0f);
    style.CellPadding = ImVec2(6.0f, 4.0f);
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.IndentSpacing = 18.0f;
    style.ScrollbarSize = 10.0f;
    style.GrabMinSize = 8.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBarBorderSize = 1.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.WindowRounding = 2.0f;
    style.ChildRounding = 2.0f;
    style.FrameRounding = 1.0f;
    style.PopupRounding = 2.0f;
    style.ScrollbarRounding = 0.0f;
    style.GrabRounding = 0.0f;
    style.TabRounding = 1.0f;
    style.WindowTitleAlign = ImVec2(0.0f, 0.5f);
    style.ButtonTextAlign = ImVec2(0.5f, 0.5f);
    style.WindowMenuButtonPosition = ImGuiDir_None;
}

} // namespace

void applyImGuiTheme(Settings::UiTheme theme) {
    if (!ImGui::GetCurrentContext()) return;
    ensureClassicCaptured();
    if (theme == Settings::UiTheme::Classic) {
        ImGui::GetStyle() = g_classicStyle;
        g_current = theme;
        return;
    }
    applyFuturistic();
    g_current = Settings::UiTheme::Futuristic;
}

Settings::UiTheme currentImGuiTheme() { return g_current; }

} // namespace app
