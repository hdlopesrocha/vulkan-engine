#pragma once

#include "src/ui/widgets/textures/Context.hpp"

namespace textures_ui {

// Group browser: grid of every MaterialGroup's albedo preview plus an editor
// for the selected group. Returns false (all edits are applied through
// MaterialMixLibrary and marked dirty there).
bool drawGroupsTab(Context& ctx);

} // namespace textures_ui
