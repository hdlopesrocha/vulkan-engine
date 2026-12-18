#pragma once

#include "src/core/events/Event.hpp"
#include "src/core/settings/Settings.hpp"

class UiThemeChangedEvent : public Event {
public:
    UiThemeChangedEvent(Settings::UiTheme theme_) : theme(theme_) {}

    Settings::UiTheme theme;
};
