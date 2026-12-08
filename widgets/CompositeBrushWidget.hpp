#pragma once

#include "Widget.hpp"

#include "../utils/Brush3dManager.hpp"

// Editor for the recursive composite SDF brush tree. Material mixers are edited
// in the dedicated widgets/mixer/ window.
class CompositeBrushWidget : public Widget {
public:
    explicit CompositeBrushWidget(Brush3dManager& manager);

    void render() override;

private:
    void renderComposite(BrushEntry& entry);

    Brush3dManager& manager_;
};
