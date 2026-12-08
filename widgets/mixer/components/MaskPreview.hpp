#pragma once

#include <imgui.h>

#include <cstdint>

#include "../../../materials/GroupMixerSettings.hpp"
#include "../../../math/NoiseFieldCpu.hpp"
#include "MaskHeightCache.hpp"

// CPU mask tile: black = source, white = target, grey = blended.
namespace MaskPreview {

void draw(const char* id, const GroupMixerSettings& mask,
          const NoiseFieldCpu& noise, MaskHeightCache& heights,
          uint32_t source, uint32_t target, float size);

} // namespace MaskPreview
