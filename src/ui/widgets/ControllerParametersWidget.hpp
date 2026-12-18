#pragma once

#include "src/ui/widgets/Widget.hpp"
#include "src/ui/input/ControllerManager.hpp"
#include <imgui.h>

class Brush3dManager;

class ControllerParametersWidget : public Widget {
public:
    ControllerParametersWidget(ControllerManager* cm, Brush3dManager* brushManager);
    void render() override;

private:
    ControllerManager* cm;
    Brush3dManager* brushManager;
};
