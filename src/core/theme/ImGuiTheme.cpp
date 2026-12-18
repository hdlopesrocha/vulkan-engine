#include "src/core/theme/ImGuiTheme.hpp"

#include <cstdio>

ImGuiStyle ImGuiTheme::classicStyle_{};
bool ImGuiTheme::classicCaptured_ = false;
Settings::UiTheme ImGuiTheme::current_ = Settings::UiTheme::Futuristic;

// Font families. The classic family is the stock ImGui bitmap/vector font.
// The futuristic family is Rajdhani Medium (body) with SemiBold headings.
// Font Awesome is merged into each family so ICON_* glyphs survive the switch.
ImFont* ImGuiTheme::classicFont_ = nullptr;
ImFont* ImGuiTheme::bodyFont_ = nullptr;
ImFont* ImGuiTheme::headingFont_ = nullptr;

ImVec4 ImGuiTheme::rgba(float r, float g, float b, float a) {
    return ImVec4(r, g, b, a);
}

bool ImGuiTheme::fileExists(const char* path) {
    if (path == nullptr) return false;
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return false;
    std::fclose(f);
    return true;
}

void ImGuiTheme::mergeIconFont() {
    static const char* kIconFontPath = "assets/fonts/fa-solid-900.ttf";
    if (!fileExists(kIconFontPath)) {
        std::printf("[ImGuiTheme] Icon font not found at %s; using placeholder glyphs\n",
                    kIconFontPath);
        return;
    }
    ImFontConfig cfg;
    cfg.MergeMode = true;
    cfg.PixelSnapH = true;
    static const ImWchar iconsRanges[] = {0xF000, 0xF8FF, 0};
    ImGui::GetIO().Fonts->AddFontFromFileTTF(kIconFontPath, 16.0f, &cfg,
                                             iconsRanges);
}

ImFont* ImGuiTheme::addRajdhani(const char* path, float size) {
    if (!fileExists(path)) {
        std::printf("[ImGuiTheme] Font not found: %s\n", path);
        return nullptr;
    }
    ImFontConfig cfg;
    cfg.OversampleH = 2;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = true;
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(path, size, &cfg);
}

void ImGuiTheme::ensureClassicCaptured() {
    if (classicCaptured_) return;
    // VulkanApp::initImGui() applies StyleColorsDark() before the app setup;
    // snapshot that style once so switching back is lossless.
    classicStyle_ = ImGui::GetStyle();
    classicCaptured_ = true;
}

void ImGuiTheme::applyFuturistic() {
    ensureClassicCaptured();
    ImGuiStyle& style = ImGui::GetStyle();
    style = classicStyle_;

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

void ImGuiTheme::loadFonts() {
    if (!ImGui::GetCurrentContext()) return;
    ImGuiIO& io = ImGui::GetIO();

    // Stock ImGui font first: it is the classic family and the fallback for
    // every missing Rajdhani asset.
    ImFontConfig classicCfg;
    classicCfg.SizePixels = 13.0f;
    classicFont_ = io.Fonts->AddFontDefault(&classicCfg);
    mergeIconFont();

    // Rajdhani is a narrow technical sans; 16 px matches the stock font's
    // visual height while staying compact enough for the src/world/weather/settings
    // columns. SemiBold is reserved for boot/section headings.
    bodyFont_ = addRajdhani("assets/fonts/Rajdhani-Medium.ttf", 16.0f);
    if (bodyFont_ != nullptr) {
        mergeIconFont();
    } else {
        bodyFont_ = classicFont_;
    }

    headingFont_ = addRajdhani("assets/fonts/Rajdhani-SemiBold.ttf", 19.0f);
    if (headingFont_ == nullptr) {
        headingFont_ = bodyFont_;
    } else {
        mergeIconFont();
    }

    io.FontDefault = (current_ == Settings::UiTheme::Futuristic)
                         ? bodyFont_
                         : classicFont_;
}

void ImGuiTheme::apply(Settings::UiTheme theme) {
    if (!ImGui::GetCurrentContext()) return;
    ensureClassicCaptured();
    ImGuiIO& io = ImGui::GetIO();
    if (theme == Settings::UiTheme::Classic) {
        ImGui::GetStyle() = classicStyle_;
        if (classicFont_ != nullptr) io.FontDefault = classicFont_;
        current_ = theme;
        return;
    }
    applyFuturistic();
    if (bodyFont_ != nullptr) io.FontDefault = bodyFont_;
    current_ = Settings::UiTheme::Futuristic;
}

ImFont* ImGuiTheme::headingFont() {
    if (current_ == Settings::UiTheme::Classic) {
        if (classicFont_ != nullptr) return classicFont_;
    } else if (headingFont_ != nullptr) {
        return headingFont_;
    } else if (bodyFont_ != nullptr) {
        return bodyFont_;
    }
    ImGuiContext* ctx = ImGui::GetCurrentContext();
    if (ctx == nullptr) return nullptr;
    ImFontAtlas* atlas = ImGui::GetIO().Fonts;
    return (atlas != nullptr && atlas->Fonts.Size > 0) ? atlas->Fonts[0] : nullptr;
}

