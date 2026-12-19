#include "src/ui/widgets/Widget.hpp"

const char* Widget::categoryLabel(WidgetCategory category) {
    switch (category) {
        case WidgetCategory::Scene:       return "Scene & Objects";
        case WidgetCategory::World:       return "World & Environment";
        case WidgetCategory::Rendering:   return "Rendering";
        case WidgetCategory::Materials:   return "Materials & Textures";
        case WidgetCategory::Geometry:    return "Geometry & Procedural";
        case WidgetCategory::Input:       return "Input & Controls";
        case WidgetCategory::Media:       return "Media";
        case WidgetCategory::Diagnostics: return "Diagnostics";
        case WidgetCategory::Animation:   return "Animation";
        default:                          return "Other";
    }
}

Widget::Widget(const std::string& title, WidgetCategory category,
               const std::string& icon)
    : title_(title), icon_(icon), category_(category), open_(false) {}

Widget::Widget(const std::string& title, WidgetCategory category,
               const char8_t* icon)
    : title_(title), icon_(reinterpret_cast<const char*>(icon)),
      category_(category), open_(false) {}

Widget::~Widget() = default;

bool Widget::isVisible() const { return open_; }
void Widget::show() { open_ = true; }
void Widget::hide() { open_ = false; }

std::string Widget::displayTitle() const {
    if (!icon_.empty()) return icon_ + std::string(" ") + title_;
    return title_;
}
