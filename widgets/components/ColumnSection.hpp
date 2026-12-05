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

    ColumnSection() = default;
    ColumnSection(std::function<void()> fn, float w = kColumnWidth)
        : draw(std::move(fn)), width(w) {}
};

} // namespace ImGuiComponents
