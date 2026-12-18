#pragma once

#include "src/core/commands/Command.hpp"
#include "src/core/settings/Settings.hpp"

class SetUiThemeCommand : public Command {
public:
    SetUiThemeCommand(Settings::UiTheme theme_) : theme(theme_) {}
    const char* name() const override { return "SetUiThemeCommand"; }

    Settings::UiTheme theme;
};
