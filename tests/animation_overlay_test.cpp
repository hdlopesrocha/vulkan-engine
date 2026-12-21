// Automated CPU test for Animation Studio 2D overlay layers: default branding
// geometry, PNG logo compositing, two-line 32 px text rasterization, opacity
// blending and layer ordering. Build/run via scripts/test_animation_studio.sh.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include "src/core/animation/OverlayLayer.hpp"
#include "src/render/offline/OverlayCompositor.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

constexpr uint32_t kWidth = 640;
constexpr uint32_t kHeight = 360;

std::vector<uint8_t> makeBaseFrame() {
    std::vector<uint8_t> rgba(static_cast<size_t>(kWidth) * kHeight * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i + 0] = 30u;
        rgba[i + 1] = 60u;
        rgba[i + 2] = 90u;
        rgba[i + 3] = 255u;
    }
    return rgba;
}

const uint8_t* pixelAt(const std::vector<uint8_t>& rgba, int x, int yFromTop) {
    return &rgba[(static_cast<size_t>(yFromTop) * kWidth +
                  static_cast<size_t>(x)) * 4];
}

bool equalsBase(const uint8_t* p) {
    return p[0] == 30u && p[1] == 60u && p[2] == 90u && p[3] == 255u;
}

int rowDifferenceCount(const std::vector<uint8_t>& a,
                       const std::vector<uint8_t>& b, int y) {
    int count = 0;
    for (uint32_t x = 0; x < kWidth; ++x) {
        const uint8_t* pa = pixelAt(a, static_cast<int>(x), y);
        const uint8_t* pb = pixelAt(b, static_cast<int>(x), y);
        if (std::memcmp(pa, pb, 4) != 0) ++count;
    }
    return count;
}

void testBrandingComposite() {
    const auto layers = OverlayLayer::brandingDefaults();
    check(layers.size() == 2, "branding defaults has 2 layers");
    OverlayCompositor compositor(layers);
    std::string err;
    check(compositor.prepare(&err), "branding overlay assets prepare");
    if (!err.empty()) std::fprintf(stderr, "prepare error: %s\n", err.c_str());
    check(!compositor.empty(), "branding compositor is active");

    auto frame = makeBaseFrame();
    check(compositor.composite(frame, kWidth, kHeight, &err),
          "branding composite succeeds");
    // Logo box: x [16,144), bottom-origin y [16,144). Centre pixel is drawn.
    const uint8_t* logoCenter = pixelAt(frame, 80, static_cast<int>(kHeight) - 80 - 1);
    check(!equalsBase(logoCenter), "logo pixels composite over the frame");
    // Outside the logo box bottom-left corner stays untouched.
    check(equalsBase(pixelAt(frame, 4, static_cast<int>(kHeight) - 5)),
          "pixels outside overlay boxes stay unchanged");

    // Credit text box: x starts 156, bottom 48, height 64 -> top-down rows
    // [248,312). Both 32 px line bands contain rendered glyph pixels.
    const auto base = makeBaseFrame();
    int topLineDiff = 0;
    int bottomLineDiff = 0;
    for (int y = static_cast<int>(kHeight) - (48 + 64); y < static_cast<int>(kHeight) - 48; ++y) {
        const int n = rowDifferenceCount(frame, base, y);
        if (y < static_cast<int>(kHeight) - (48 + 32)) topLineDiff += n;
        else bottomLineDiff += n;
    }
    check(topLineDiff > 40, "credit first 32 px line renders glyphs");
    check(bottomLineDiff > 40, "credit second 32 px line renders glyphs");
    // Outside the 64 px text block (above it, right of the logo) stays background.
    int outsideText = 0;
    for (int y = 200; y < 240; ++y) {
        for (int x = 150; x < static_cast<int>(kWidth); ++x) {
            if (std::memcmp(pixelAt(frame, x, y), pixelAt(base, x, y), 4) != 0)
                ++outsideText;
        }
    }
    check(outsideText == 0, "no text pixels rendered outside the 64 px text block");

    // Editing opacity changes the blend; opacity 0 disables the layer.
    auto dimLayers = layers;
    dimLayers[0].opacity = 0.5f;
    OverlayCompositor dimCompositor(dimLayers);
    auto dimFrame = makeBaseFrame();
    check(dimCompositor.composite(dimFrame, kWidth, kHeight, &err),
          "half-opacity logo composite succeeds");
    const uint8_t* dimCenter = pixelAt(dimFrame, 80, static_cast<int>(kHeight) - 80 - 1);
    check(!equalsBase(dimCenter), "half-opacity logo still visible");
    check(std::abs(static_cast<int>(dimCenter[0]) - static_cast<int>(logoCenter[0])) +
              std::abs(static_cast<int>(dimCenter[1]) - static_cast<int>(logoCenter[1])) +
              std::abs(static_cast<int>(dimCenter[2]) - static_cast<int>(logoCenter[2])) > 8,
          "half-opacity logo blends differently from opaque logo");

    auto hiddenLayers = layers;
    hiddenLayers[0].enabled = false;
    hiddenLayers[1].enabled = false;
    OverlayCompositor hidden(hiddenLayers);
    auto hiddenFrame = makeBaseFrame();
    check(hidden.composite(hiddenFrame, kWidth, kHeight, &err) &&
              hiddenFrame == base,
          "disabled overlay layers leave the frame unchanged");

    // Missing image files fail clearly during prepare.
    OverlayLayer missing;
    missing.type = OverlayLayerType::Image;
    missing.imagePath = "assets/branding/__missing_overlay__.png";
    OverlayCompositor bad({missing});
    err.clear();
    check(!bad.prepare(&err) && !err.empty(),
          "missing overlay image fails prepare with an error");
}

void testCustomTextAndOrdering() {
    OverlayLayer background;
    background.id = "bg";
    background.type = OverlayLayerType::Image;
    background.imagePath = "assets/branding/logo.png";
    background.x = 16.0f;
    background.y = 16.0f;
    background.width = 64.0f;
    background.height = 64.0f;
    background.opacity = 0.5f;

    OverlayLayer text;
    text.id = "label";
    text.type = OverlayLayerType::Text;
    text.text = "AB\nCD";
    text.fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    text.fontSize = 32.0f;
    text.lineHeight = 32.0f;
    text.x = 200.0f;
    text.y = 40.0f;
    text.opacity = 0.5f;
    text.color = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f);
    text.shadow = false;

    OverlayCompositor compositor({background, text});
    std::string err;
    check(compositor.prepare(&err), "custom image+text layers prepare");
    auto frame = makeBaseFrame();
    check(compositor.composite(frame, kWidth, kHeight, &err),
          "custom layers composite");

    // Text region: bottom-origin y 40..104, x 200.. -> top-down rows 256..320.
    bool hasRedGlyph = false;
    for (int y = static_cast<int>(kHeight) - 104; y < static_cast<int>(kHeight) - 40; ++y) {
        for (int x = 200; x < 360; ++x) {
            const uint8_t* p = pixelAt(frame, x, y);
            if (p[0] > 100u && p[0] > p[1] + 30u && p[1] < 120u) {
                hasRedGlyph = true;
                break;
            }
        }
        if (hasRedGlyph) break;
    }
    check(hasRedGlyph, "editable red text layer renders with opacity blend");
    // Background behind text region untouched outside glyph area? Check far
    // right stays base.
    check(equalsBase(pixelAt(frame, 600, 100)), "empty frame areas stay unchanged");

    // Layer order: a later opaque text layer overwrites an earlier same-color
    // layer; test pure ordering via two solid image layers is covered by logo
    // order; verify reversed text colors changes drawn pixel.
    OverlayLayer blueText = text;
    blueText.color = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
    OverlayCompositor reversed({text, blueText});
    auto frame2 = makeBaseFrame();
    check(reversed.composite(frame2, kWidth, kHeight, &err),
          "reversed layer order composites");
    bool hasBlueGlyph = false;
    for (int y = static_cast<int>(kHeight) - 104; y < static_cast<int>(kHeight) - 40; ++y) {
        for (int x = 200; x < 360; ++x) {
            const uint8_t* p = pixelAt(frame2, x, y);
            if (p[2] > 100u && p[2] > p[0] + 20u) {
                hasBlueGlyph = true;
                break;
            }
        }
        if (hasBlueGlyph) break;
    }
    check(hasBlueGlyph, "top-most layer wins in bottom-to-top compositing order");
}

}  // namespace

int main() {
    testBrandingComposite();
    testCustomTextAndOrdering();
    std::printf("animation overlay test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
