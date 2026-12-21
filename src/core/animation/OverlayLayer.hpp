#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/OverlayLayerType.hpp"

// One editable 2D overlay layer composited on top of exported animation
// frames. Coordinates use a bottom-left pixel origin: x grows right from the
// left frame edge and y is the bottom edge's distance above the bottom frame
// edge (pixels). Image layers sample their PNG/RGBA asset into the x/y/width/
// height box (width/height <= 0 keeps the intrinsic image aspect). Text layers
// rasterize `text` with stb_truetype using `fontPath`, `fontSize` and
// `lineHeight` in output pixels; their box is the rasterized text bounds.
struct OverlayLayer {
    std::string id;
    std::string name;
    OverlayLayerType type = OverlayLayerType::Image;
    bool enabled = true;
    float opacity = 1.0f; // [0..1]

    // Bottom-left anchored pixel rectangle.
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    // Image layer.
    std::string imagePath;

    // Text layer.
    std::string text;
    std::string fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    float fontSize = 32.0f;  // pixel height of one line
    float lineHeight = 32.0f; // vertical advance / line box height in pixels
    glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    bool shadow = true;

    bool validate(std::string* error = nullptr) const;

    // Default branding overlay added to every new/legacy animation sequence:
    // 128x128 logo in the bottom-left corner followed by the two-line credit
    // "developed by:\nhdlopesrocha" (two 32 px lines = 64 px block height).
    static std::vector<OverlayLayer> brandingDefaults();
};
