#pragma once

#include <functional>
#include <utility>

namespace ImGuiComponents {

// Default column width and control width for the multi-column panels.
constexpr float kColumnWidth = 256.0f;

// One section fed to LayoutSections; draw renders the section body.
struct ColumnSection {
    std::function<void()> draw;
    float width = kColumnWidth;
    // Start this section in a fresh column, regardless of remaining height.
    bool forceNewColumn = false;

    ColumnSection() = default;
    ColumnSection(std::function<void()> fn, float w = kColumnWidth,
                  bool newColumn = false)
        : draw(std::move(fn)), width(w), forceNewColumn(newColumn) {}
};

} // namespace ImGuiComponents
