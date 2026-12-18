#pragma once

#include "src/ui/widgets/Widget.hpp"

class CommandManager;

// Right-edge main-UI overlay with one-click graphics-quality presets. The
// widget only queues ApplyGraphicsQualityCommand; MyApp executes the matching
// GraphicsSettingsCommand (global Settings edits only, per-layer water params
// stay authored), so the widget stays free of renderer state.
class GraphicsQualityWidget : public Widget {
public:
    explicit GraphicsQualityWidget(CommandManager* commandManager);

    void render() override;

private:
    CommandManager* commandManager = nullptr;
};
