#pragma once

#include <string>

#include "src/ui/widgets/WidgetCategory.hpp"

// Base class for every editor panel widget. Derived widgets share the same
// metadata (display title, icon, category), visibility contract and rendering
// signature, so WidgetManager can build categorized Panels submenus and render
// every panel uniformly.
class Widget {
public:
    Widget(const std::string& title, WidgetCategory category,
           const std::string& icon = {});
    Widget(const std::string& title, WidgetCategory category,
           const char8_t* icon);
    virtual ~Widget();

    // Render the widget (must be implemented by derived classes).
    virtual void render() = 0;

    // Visibility control.
    bool isVisible() const;
    void show();
    void hide();

    // Scene/type availability. Unavailable widgets are skipped by rendering
    // and by the Panels menu (used by scene-specific panels such as Open World
    // Terrain). Independent of the user's open/close visibility state.
    bool isAvailable() const { return available_; }
    void setAvailable(bool available) { available_ = available; }

    // Stable metadata.
    const std::string& title() const { return title_; }
    WidgetCategory category() const { return category_; }
    static const char* categoryLabel(WidgetCategory category);
    std::string displayTitle() const;

protected:
    // ImGui window open flag (bound to Begin/BeginColumnWindow).
    bool& openFlag() { return open_; }

    std::string title_;
    std::string icon_;
    WidgetCategory category_;
    bool open_ = false;
    bool available_ = true;
};
