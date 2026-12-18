#include "src/ui/widgets/mixer/components/MaterialPicker.hpp"

#include <imgui.h>

#include <algorithm>
#include <string>

#include "src/geometry/materials/MaterialGroup.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/ui/widgets/components/PaginatedTexturePicker.hpp"

namespace MaterialPicker {

bool draw(const char* id, TextureArrayManager& textures, MaterialMixLibrary& library,
          uint32_t& material, uint32_t& group, bool& isGroup, int& page) {
    ImGui::PushID(id);
    bool changed = false;

    const char* kinds[] = {"Single texture", "Material group"};
    int kind = isGroup ? 1 : 0;
    if (ImGui::Combo("Kind", &kind, kinds, 2)) {
        isGroup = kind == 1;
        changed = true;
    }

    if (isGroup) {
        const size_t count = library.groupCount();
        const auto label = [&library](size_t i) -> const char* {
            return library.group(static_cast<uint32_t>(i)).name.c_str();
        };
        size_t selected = group;
        if (PaginatedTexturePicker::render(id, count, selected, page,
                                                    {}, label)) {
            group = static_cast<uint32_t>(selected);
            const MaterialGroup& g = library.group(group);
            if (!g.variations.empty()) material = g.variations.front().materialIndex;
            changed = true;
        }
    } else {
        size_t selected = material;
        if (PaginatedTexturePicker::render(id, textures.layerAmount, selected, page,
                [&textures](size_t i) { return textures.getImTexture(i, 0); })) {
            material = static_cast<uint32_t>(selected);
            changed = true;
        }
    }
    ImGui::TextDisabled("Selected: %s %u", isGroup ? "group" : "material",
                        isGroup ? group : material);
    ImGui::PopID();
    return changed;
}

} // namespace MaterialPicker
