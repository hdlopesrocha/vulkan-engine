#pragma once

#include "src/ui/widgets/Widget.hpp"
#include <memory>
#include <vector>

// Manages every editor panel widget, draws the visible ones and builds the
// categorized Panels menu (one submenu per WidgetCategory).
class WidgetManager {
public:
    WidgetManager() = default;

    void addWidget(std::shared_ptr<Widget> widget);

    void renderAll();
    void renderAllExcept(const std::vector<Widget*>& skip);

    // Categorized menu: Panels > <Category> > <Widget>.
    void renderMenu();
    // Same categorized entries inside an existing menu popup.
    void renderMenuItems();

private:
    std::vector<std::shared_ptr<Widget>> widgets;
};
