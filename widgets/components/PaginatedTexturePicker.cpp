#include "PaginatedTexturePicker.hpp"

#include <algorithm>
#include <string>

namespace ImGuiComponents {

bool PaginatedTexturePicker(const char* id, size_t count, size_t& selected, int& page,
                            const std::function<ImTextureID(size_t)>& texture,
                            const std::function<const char*(size_t)>& label,
                            const std::function<void(size_t, const ImVec2&, const ImVec2&)>& itemDraw,
                            float thumb, int rows, float width) {
    if (count == 0) return false;
    bool changed = false;
    rows = std::max(1, rows);

    const float w = width > 0.0f ? width : ImGui::GetContentRegionAvail().x;
    const float navHeight = 26.0f;
    ImGui::BeginChild(id, ImVec2(w, thumb * rows + navHeight), false,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const int columns = std::max(1, static_cast<int>(
        ImGui::GetContentRegionAvail().x / (thumb + spacing)));
    const size_t perPage = static_cast<size_t>(columns) * static_cast<size_t>(rows);
    const int pageCount = std::max(1, static_cast<int>((count + perPage - 1) / perPage));
    page = std::clamp(page, 0, pageCount - 1);

    if (ImGui::SmallButton("<")) --page;
    ImGui::SameLine();
    ImGui::Text("Page %d / %d", page + 1, pageCount);
    ImGui::SameLine();
    if (ImGui::SmallButton(">")) ++page;
    page = std::clamp(page, 0, pageCount - 1);

    const size_t first = static_cast<size_t>(page) * perPage;
    const size_t last = std::min(count, first + perPage);
    for (size_t i = first; i < last; ++i) {
        const size_t column = (i - first) % static_cast<size_t>(columns);
        if (column != 0) ImGui::SameLine();
        ImGui::PushID(static_cast<int>(i));
        if (itemDraw) {
            if (ImGui::InvisibleButton("##item", ImVec2(thumb, thumb))) {
                selected = i;
                changed = true;
            }
            const ImVec2 mn = ImGui::GetItemRectMin();
            const ImVec2 mx = ImGui::GetItemRectMax();
            itemDraw(i, mn, mx);
            if (i == selected) {
                ImGui::GetWindowDrawList()->AddRect(mn, mx,
                    IM_COL32(0, 255, 200, 255), 3.0f, 0, 2.0f);
            }
        } else if (texture && texture(i)) {
            const ImTextureID tex = texture(i);
            if (ImGui::ImageButton("##thumb", tex, ImVec2(thumb, thumb))) {
                selected = i;
                changed = true;
            }
            if (i == selected) {
                const ImVec2 mn = ImGui::GetItemRectMin();
                const ImVec2 mx = ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddRect(mn, mx,
                    IM_COL32(0, 255, 200, 255), 3.0f, 0, 2.0f);
            }
        } else {
            const char* itemLabel = label ? label(i) : nullptr;
            if (itemLabel) {
                if (ImGui::Button("##item", ImVec2(thumb, thumb))) {
                    selected = i;
                    changed = true;
                }
                ImGui::TextUnformatted(itemLabel);
            } else if (ImGui::Button("empty", ImVec2(thumb, thumb))) {
                selected = i;
                changed = true;
            }
        }
        if (label && itemDraw) ImGui::TextUnformatted(label(i));
        ImGui::PopID();
    }
    ImGui::EndChild();
    return changed;
}

} // namespace ImGuiComponents
