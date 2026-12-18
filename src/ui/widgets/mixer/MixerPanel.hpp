#pragma once

#include "src/ui/widgets/mixer/Context.hpp"

namespace mixer_ui {

// The whole Mixer editor in one panel: compact navigator table, source/target
// columns, full field editors and the CPU mask preview.
bool drawMixerPanel(Context& ctx);

} // namespace mixer_ui
