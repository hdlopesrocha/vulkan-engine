#pragma once

#include <imgui.h>

#include "../types/Settings.hpp"

namespace app {

// Applies the project's editor visual style. `Futuristic` is the default:
// a minimal dark navy/cyan interface with sharp corners and thin accents.
// `Classic` restores the stock ImGui dark style captured at first use.
void applyImGuiTheme(Settings::UiTheme theme);
Settings::UiTheme currentImGuiTheme();

} // namespace app
