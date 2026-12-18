#pragma once

#include <imgui.h>

#include "src/core/settings/Settings.hpp"

// Editor theme facade: font loading, style application and heading font
// lookup. All state is owned by this class and mutated only through its
// static methods.
class ImGuiTheme {
public:
    // Loads the theme font atlases into the current ImGui context. Must be
    // called once while the font atlas is still editable (VulkanApp::initImGui,
    // before the first NewFrame).
    static void loadFonts();

    // Applies the project's editor visual style. Futuristic is the default;
    // Classic restores the stock ImGui dark style captured at first use.
    static void apply(Settings::UiTheme theme);

    // Font used for emphasised text (boot title, section headings). Returns
    // the classic body font under Classic, null before loadFonts().
    static ImFont* headingFont();

private:
    static ImVec4 rgba(float r, float g, float b, float a = 1.0f);
    static bool fileExists(const char* path);
    static void mergeIconFont();
    static ImFont* addRajdhani(const char* path, float size);
    static void ensureClassicCaptured();
    static void applyFuturistic();

    static ImGuiStyle classicStyle_;
    static bool classicCaptured_;
    static Settings::UiTheme current_;
    static ImFont* classicFont_;
    static ImFont* bodyFont_;
    static ImFont* headingFont_;
};
