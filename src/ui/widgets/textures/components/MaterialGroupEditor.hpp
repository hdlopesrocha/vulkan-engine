#pragma once

#include "src/ui/widgets/textures/components/MaterialGroupPreview.hpp"

// Editor for one MaterialGroup. Stateless: the caller owns the group and the
// dirty flag, and must call MaterialMixLibrary::touch() when it changes.
namespace MaterialGroupEditor {

void draw(const char* id, MaterialGroup& group, uint32_t currentMaterial,
          const MaterialGroupPreview::AlbedoProvider& albedo, bool& changed);

} // namespace MaterialGroupEditor
