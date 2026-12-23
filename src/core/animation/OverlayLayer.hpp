#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/OverlayLayerType.hpp"

// One editable 2D overlay layer composited on top of exported animation
// frames. Coordinates use a bottom-left pixel origin: x grows right from the
// left frame edge and y is the bottom edge's distance above the bottom frame
// edge (pixels). Image layers sample their PNG/RGBA asset into the x/y/width/
// height box (width/height <= 0 derives that axis from the intrinsic aspect;
// both 0 keeps the intrinsic image size). Video
// layers decode an MP4 sequentially at the sequence-local timeline time and
// loop/hold it in the same rectangle. Text layers rasterize `text` with
// stb_truetype using `fontPath`, `fontSize` and `lineHeight` in output pixels;
// their box is the rasterized text bounds. Image and video layers can remove
// a dominant key colour (green screen by default) with a smooth matte before
// alpha blending, so final exports ignore the keyed backdrop.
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

    // Video layer (bottom-left rectangle placement; width/height 0 = intrinsic).
    std::string videoPath;
    bool videoLoop = true;
    float videoStartSeconds = 0.0f; // offset subtracted from timeline time, >= 0

    // Dominant-channel chroma key for Image/Video layers (default green).
    bool chromaKey = false;
    glm::vec3 chromaKeyColor{0.0f, 1.0f, 0.0f};
    float chromaKeySimilarity = 0.60f; // [0..1], higher removes more near-key colour
    float chromaKeySmoothness = 0.20f; // [0..1], soft matte transition width

    // Text layer.
    std::string text;
    std::string fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    float fontSize = 32.0f;  // pixel height of one line
    float lineHeight = 32.0f; // vertical advance / line box height in pixels
    glm::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
    bool shadow = true;

    bool validate(std::string* error = nullptr) const;

    // Default branding overlay added to every new/legacy animation sequence:
    // the animated green-screen banner video (logo + "developed by" /
    // "hdlopesrocha") composited with its green backdrop keyed out. The layer
    // is anchored at the bottom-left origin with height 480 px and width 0, so
    // the compositor derives the proportional width (853.333 px) from the
    // clip's 1280x720 intrinsic aspect ratio.
    static std::vector<OverlayLayer> brandingDefaults();
};
