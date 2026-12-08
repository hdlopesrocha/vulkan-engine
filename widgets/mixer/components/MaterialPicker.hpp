#pragma once

#include <cstdint>

class MaterialMixLibrary;
class TextureArrayManager;

// Picks a material or a MaterialGroup. `group` is used only when `isGroup`;
// `material` stays the primary material for brush binding.
namespace MaterialPicker {

bool draw(const char* id, TextureArrayManager& textures, MaterialMixLibrary& library,
          uint32_t& material, uint32_t& group, bool& isGroup, float thumb = 40.0f);

} // namespace MaterialPicker
