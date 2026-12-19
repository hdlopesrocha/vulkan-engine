#pragma once

// Top-level grouping for editor panels. WidgetManager uses it to build
// categorized Panels submenus and keeps the menu bar ordered consistently.
enum class WidgetCategory {
    Scene = 0,
    World,
    Rendering,
    Materials,
    Geometry,
    Input,
    Media,
    Diagnostics,
    Animation,
    Count
};
