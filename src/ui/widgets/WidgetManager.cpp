#include "src/ui/widgets/WidgetManager.hpp"
#include <imgui.h>

#include <algorithm>

void WidgetManager::addWidget(std::shared_ptr<Widget> widget) {
    if (!widget) return;
    widgets.push_back(std::move(widget));
    std::sort(widgets.begin(), widgets.end(),
              [](const std::shared_ptr<Widget>& a, const std::shared_ptr<Widget>& b) {
                  if (a->category() != b->category())
                      return static_cast<int>(a->category()) <
                             static_cast<int>(b->category());
                  return a->title() < b->title();
              });
}

void WidgetManager::renderAll() {
    for (auto& widget : widgets) {
        if (widget && widget->isAvailable() && widget->isVisible())
            widget->render();
    }
}

void WidgetManager::renderAllExcept(const std::vector<Widget*>& skip) {
    for (auto& widget : widgets) {
        if (!widget || !widget->isAvailable() || !widget->isVisible()) continue;
        const bool skipped = std::find(skip.begin(), skip.end(), widget.get()) != skip.end();
        if (!skipped) widget->render();
    }
}

void WidgetManager::renderMenuItems() {
    for (int c = 0; c < static_cast<int>(WidgetCategory::Count); ++c) {
        const WidgetCategory category = static_cast<WidgetCategory>(c);
        bool any = false;
        for (const auto& widget : widgets)
            if (widget && widget->isAvailable() && widget->category() == category) {
                any = true;
                break;
            }
        if (!any) continue;
        if (ImGui::BeginMenu(Widget::categoryLabel(category))) {
            for (auto& widget : widgets) {
                if (!widget || !widget->isAvailable() ||
                    widget->category() != category)
                    continue;
                const std::string label = widget->displayTitle();
                bool visible = widget->isVisible();
                if (ImGui::MenuItem(label.c_str(), nullptr, &visible)) {
                    if (visible) widget->show();
                    else widget->hide();
                }
            }
            ImGui::EndMenu();
        }
    }
}

void WidgetManager::renderMenu() {
    if (ImGui::BeginMenu("Panels")) {
        renderMenuItems();
        ImGui::EndMenu();
    }
}
