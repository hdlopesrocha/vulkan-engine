#pragma once

#include <functional>

#include <imgui.h>

namespace ImGuiComponents {

// Grid of texture thumbnails limited to `rows` lines, spanning `width` (or the
// full available width when 0). `page` is owned by the caller so each tab/side
// keeps its own position. Returns true when the selection changed.
bool PaginatedTexturePicker(const char* id, size_t count, size_t& selected, int& page,
                            const std::function<ImTextureID(size_t)>& texture,
                            const std::function<const char*(size_t)>& label = {},
                            const std::function<void(size_t, const ImVec2&, const ImVec2&)>& itemDraw = {},
                            float thumb = 56.0f, int rows = 3, float width = 0.0f);

} // namespace ImGuiComponents
