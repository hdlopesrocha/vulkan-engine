#pragma once

#include "src/ui/widgets/Widget.hpp"

class SdfRenderer;

// Font-to-SDF editor: text, font file, em height, width, extrusion depth,
// spacing, world transform and material. Edits call SdfRenderer::applyText(),
// which rebuilds the logical text object and re-merges it into the SDF march.
class TextWidget : public Widget {
public:
    explicit TextWidget(SdfRenderer* sdf);

    void render() override;

private:
    SdfRenderer* sdfRenderer_ = nullptr;
    char textBuffer_[8192] = {};
    char fontBuffer_[512] = {};
    // Defer rebuilds until the edited control is released: dragging the
    // height/depth sliders must not regenerate the SDF cache every frame.
    bool rebuildPending_ = false;
};
