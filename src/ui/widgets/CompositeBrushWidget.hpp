#pragma once

#include "src/ui/widgets/Widget.hpp"

#include "src/ui/input/Brush3dManager.hpp"

// Editor for the recursive composite SDF brush tree. Material mixers are edited
// in the dedicated src/ui/widgets/mixer/ window.
class CompositeBrushWidget : public Widget {
public:
    explicit CompositeBrushWidget(Brush3dManager& manager);

    void render() override;

private:
    void renderComposite(BrushEntry& entry);

    Brush3dManager& manager_;
};
