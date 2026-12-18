#pragma once

#include <functional>
#include <utility>

// One section fed to ImGuiComponents::LayoutSections; draw renders the body.
struct ColumnSection {
    static constexpr float kDefaultWidth = 256.0f;

    std::function<void()> draw;
    float width = kDefaultWidth;
    // Start this section in a fresh column, regardless of remaining height.
    bool forceNewColumn = false;

    ColumnSection() = default;
    ColumnSection(std::function<void()> fn, float w = kDefaultWidth,
                  bool newColumn = false)
        : draw(std::move(fn)), width(w), forceNewColumn(newColumn) {}
};
