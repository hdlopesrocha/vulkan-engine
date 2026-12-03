#pragma once

#include <imgui.h>

#include "../types/Settings.hpp"

namespace app {

// Loads the theme font atlases into the current ImGui context. Must be called
// once while the font atlas is still editable (VulkanApp::initImGui, before
// the first NewFrame). The classic theme keeps the stock ImGui font; the
// futuristic theme uses Rajdhani Medium for body text and SemiBold for
// headings. Font Awesome is merged into every family so icons keep working.
void loadImGuiThemeFonts();

// Applies the project's editor visual style. `Futuristic` is the default:
// a minimal dark navy/cyan interface with sharp corners and thin accents,
// set in Rajdhani. `Classic` restores the stock ImGui dark style captured at
// first use.
void applyImGuiTheme(Settings::UiTheme theme);
Settings::UiTheme currentImGuiTheme();

// Font used for emphasised text (boot title, section headings). Returns the
// classic body font under the classic theme, so callers can push it
// unconditionally. Null before loadImGuiThemeFonts().
ImFont* headingFont();

} // namespace app
