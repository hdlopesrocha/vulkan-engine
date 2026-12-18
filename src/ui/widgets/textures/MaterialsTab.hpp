#pragma once

#include "src/ui/widgets/textures/Context.hpp"

namespace textures_ui {

// Existing material/browser panel: material editor, texture navigation and
// per-map video previews. Edits dispatch through Context::onMaterialChanged.
bool drawMaterialsTab(Context& ctx);

} // namespace textures_ui
