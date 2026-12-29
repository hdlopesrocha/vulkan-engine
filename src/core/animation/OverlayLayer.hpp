#pragma once

#include <string>
#include <string_view>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/animation/OverlayLayerType.hpp"
#include "src/core/types/MaterialBlendMode.hpp"

// One editable 2D overlay layer composited on top of exported animation
// frames. Coordinates use a bottom-left pixel origin: x grows right from the
// left frame edge and y is the bottom edge's distance above the bottom frame
// edge (pixels). Image layers sample their PNG/RGBA asset into the x/y/width/
// height box (width/height <= 0 derives that axis from the intrinsic aspect;
// both 0 keeps the intrinsic image size). Video
// layers decode a transparent VP9-alpha WebM or MP4 clip sequentially at the
// sequence-local timeline time and loop/hold it in the same rectangle. Text
// layers rasterize `text` with stb_truetype using `fontPath`, `fontSize` and
// `lineHeight` in output pixels; their box is the rasterized text bounds.
// Image and video layers can optionally remove a dominant key colour (green
// screen by default) with a smooth matte before alpha blending, so final
// exports ignore the keyed backdrop. Every layer also has a Photoshop/W3C
// blend mode matching shaders/includes/BlendModes.glsl; Normal is source-over
// and Screen (`1 - (1 - dst) * (1 - src)`) brightens without darkening.
struct OverlayLayer {
    std::string id;
    std::string name;
    OverlayLayerType type = OverlayLayerType::Image;
    bool enabled = true;
    float opacity = 1.0f; // [0..1]
    MaterialBlendMode blendMode = MaterialBlendMode::Normal;

    // Bottom-left anchored pixel rectangle.
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    // Optional sequence-local visibility window (seconds). Defaults keep the
    // historical behaviour: visible from time zero for the whole sequence.
    // endTimeSeconds < 0 means "until the end of the sequence". Fade ramps
    // are applied to the layer opacity inside the window.
    double startTimeSeconds = 0.0;
    double endTimeSeconds = -1.0;
    float fadeInSeconds = 0.0f;
    float fadeOutSeconds = 0.0f;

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
    // the animated transparent VP9-alpha WebM banner video (logo +
    // "developed by" / "hdlopesrocha") composited over the frame without
    // chroma keying and with Screen blending so bright glyphs glow over the
    // scene without darkening it. The layer is anchored at the bottom-left
    // origin with height 480 px and width 0, so the compositor derives the
    // proportional width (853.333 px) from the clip's 1280x720 intrinsic aspect
    // ratio.
    static std::vector<OverlayLayer> brandingDefaults();
};

// Stable lowercase JSON key for an overlay blend mode (`normal`, `darken`,
// `multiply`, ..., `luminosity`), matching MaterialBlendMode enum order.
const char* overlayBlendModeName(MaterialBlendMode mode);

// Parses an overlay blend-mode JSON key or the friendly display name from
// materialBlendModeName(), case-insensitively and tolerating spaces/hyphens.
// Invalid inputs return MaterialBlendMode::Normal; use
// tryOverlayBlendModeFromName() when validity must be reported.
MaterialBlendMode overlayBlendModeFromName(std::string_view name);

// Strict variant: parses `name` into `out` and returns true when it matches a
// known overlay blend-mode key or display name; leaves `out` untouched on
// failure.
bool tryOverlayBlendModeFromName(std::string_view name, MaterialBlendMode& out);
