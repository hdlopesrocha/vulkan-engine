#pragma once

#include <imgui.h>

#include <cstdint>

#include "src/geometry/materials/GroupMixerSettings.hpp"
#include "src/core/math/NoiseFieldCpu.hpp"
#include "src/ui/widgets/mixer/components/MaskHeightCache.hpp"

// CPU mask tile: black = source, white = target, grey = blended.
namespace MaskPreview {

void draw(const char* id, const GroupMixerSettings& mask,
          const NoiseFieldCpu& noise, MaskHeightCache& heights,
          uint32_t source, uint32_t target, float size);

// Draws only the tile pixels into the current window draw list; the caller
// owns the hit area. Used by the paginated mixer navigator.
void drawTile(ImDrawList* drawList, const ImVec2& pos, const ImVec2& max,
              const GroupMixerSettings& mask, const NoiseFieldCpu& noise,
              MaskHeightCache& heights, uint32_t source, uint32_t target);

} // namespace MaskPreview
