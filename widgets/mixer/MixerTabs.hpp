#pragma once

#include "Context.hpp"

namespace mixer_ui {

// Reusable explicit-weight mixer list and the 50/50 Grass/Sand preset.
bool drawMixersTab(Context& context);

// Grid of every shared mixer's weighted albedo result. Read-only.
bool drawPreviewTab(Context& context);

// Noise type/blend mode selection for the chosen group or terrain mixer.
// Returns true when a shared GroupMixerSettings record was edited; the caller
// must call MaterialMixLibrary::touch() so the next frame uploads it.
bool drawNoiseTab(Context& context);

} // namespace mixer_ui
