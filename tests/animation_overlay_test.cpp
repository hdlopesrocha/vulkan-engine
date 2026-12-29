// Automated CPU test for Animation Studio 2D overlay layers: default
// transparent VP9-alpha video banner branding with Screen blending, optional
// chroma-key green removal validation, PNG logo compositing, blend-mode math
// (Screen/Multiply/Normal, transparent pixels, opacity), two-line 32 px text
// rasterization and layer ordering. Build/run via scripts/test_animation_studio.sh.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#define STB_IMAGE_IMPLEMENTATION
#include <stb/stb_image.h>

#include "src/core/animation/OverlayLayer.hpp"
#include "src/render/offline/OverlayCompositor.hpp"
#include "src/render/offline/OverlayVideoDecoder.hpp"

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

int boxDifferenceCount(const std::vector<uint8_t>& a,
                       const std::vector<uint8_t>& b,
                       int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = std::max(0, y0); y < std::min<int>(static_cast<int>(kHeight), y1); ++y) {
        for (int x = std::max(0, x0); x < std::min<int>(static_cast<int>(kWidth), x1); ++x) {
            const uint8_t* pa = pixelAt(a, x, y);
            const uint8_t* pb = pixelAt(b, x, y);
            if (std::memcmp(pa, pb, 4) != 0) ++count;
        }
    }
    return count;
}

void testBrandingDefaults() {
    const auto layers = OverlayLayer::brandingDefaults();
    check(layers.size() == 1, "branding defaults has one video banner layer");
    if (!layers.empty()) {
        const OverlayLayer& banner = layers[0];
        check(banner.type == OverlayLayerType::Video && banner.enabled,
              "branding default is an enabled video layer");
        check(banner.videoPath == "assets/branding/developed-by-banner.webm",
              "branding default points at the transparent VP9-alpha banner clip");
        check(banner.videoLoop && banner.videoStartSeconds == 0.0f,
              "branding video loops from timeline time zero");
        check(banner.x == 0.0f && banner.y == 0.0f && banner.width == 0.0f &&
                  banner.height == 480.0f,
              "branding video is bottom-left anchored at 480 px height with proportional width");
        check(!banner.chromaKey,
              "branding video does not enable chroma key by default");
        check(banner.blendMode == MaterialBlendMode::Screen,
              "branding video defaults to Screen blend mode");
        check(banner.chromaKeyColor == glm::vec3(0.0f, 1.0f, 0.0f),
              "branding video retains default green key colour for optional use");
        check(std::abs(banner.chromaKeySimilarity - 0.60f) < 1.0e-5f &&
                  std::abs(banner.chromaKeySmoothness - 0.20f) < 1.0e-5f,
              "branding video retains default key matte ramps for optional use");
        check(banner.validate(nullptr), "branding banner layer validates");
    }

    OverlayLayer missingVideo;
    missingVideo.type = OverlayLayerType::Video;
    std::string err;
    check(!missingVideo.validate(&err), "video overlay without path rejected");
    // Validation checks the chroma fields even when chroma key is disabled.
    OverlayLayer badKey = layers.empty() ? OverlayLayer{} : layers[0];
    badKey.chromaKeySmoothness = 2.0f;
    check(!badKey.validate(&err), "chroma key smoothness > 1 rejected");
    badKey = layers.empty() ? OverlayLayer{} : layers[0];
    badKey.videoStartSeconds = -1.0f;
    check(!badKey.validate(&err), "negative video start offset rejected");
    OverlayLayer badBlend = layers.empty() ? OverlayLayer{} : layers[0];
    badBlend.blendMode = static_cast<MaterialBlendMode>(99);
    check(!badBlend.validate(&err) && err.find("blendMode") != std::string::npos,
          "invalid overlay blend mode rejected");
    check(std::string(overlayBlendModeName(MaterialBlendMode::ColorBurn)) ==
              "color-burn" &&
              std::string(overlayBlendModeName(MaterialBlendMode::Screen)) ==
                  "screen",
          "overlay blend mode JSON keys are stable lowercase names");
    check(overlayBlendModeFromName("Color Burn") ==
              MaterialBlendMode::ColorBurn &&
              overlayBlendModeFromName("SCREEN") ==
                  MaterialBlendMode::Screen &&
              overlayBlendModeFromName("color-dodge") ==
                  MaterialBlendMode::ColorDodge &&
              overlayBlendModeFromName("not-a-mode") ==
                  MaterialBlendMode::Normal,
          "overlay blend mode names parse case/space/hyphen tolerantly");
}

void testBrandingVideoComposite() {
#ifdef HAVE_FFMPEG
    const auto layers = OverlayLayer::brandingDefaults();
    OverlayCompositor compositor(layers);
    std::string err;
    check(compositor.prepare(&err), "branding video overlay prepares");
    if (!err.empty()) std::fprintf(stderr, "prepare error: %s\n", err.c_str());
    check(!compositor.empty(), "branding compositor is active");

    auto frame = makeBaseFrame();
    const auto base = frame;
    check(compositor.composite(frame, kWidth, kHeight, 0.0, &err),
          "branding video composite succeeds at t=0");

    // The default banner is 480 px tall with proportional width (853.333 px
    // for the 1280x720 clip), anchored bottom-left. In this 640x360 frame the
    // visible banner box maps source x = 1.5*frameX, source y = 180 +
    // 1.5*frameYFromTop (1.5x uniform scale). The VP9-alpha backdrop is
    // transparent, so it leaves base pixels untouched without chroma keying.
    check(equalsBase(pixelAt(frame, 600, 10)),
          "transparent banner backdrop in upper area leaves base pixels");
    check(equalsBase(pixelAt(frame, 600, 350)),
          "transparent banner backdrop in lower-right leaves base pixels");

    // Logo blob region (frame box 126..346 x 220..286) and the visible
    // "hdlopesrocha" wordmark region (frame box 480..640 x 236..310, clipped
    // by the 640 px frame) contain composited foreground pixels.
    const int logoDiff = boxDifferenceCount(frame, base, 126, 220, 346, 286);
    const int textDiff = boxDifferenceCount(frame, base, 480, 236, 640, 310);
    check(logoDiff > 800, "animated 3D logo octree composites over the frame");
    check(textDiff > 600, "3D developed-by/hdlopesrocha text composites over the frame");

    // No surviving pixel in the content boxes may be strongly green-dominant:
    // transparent alpha compositing must leave clean foreground.
    int greenDominant = 0;
    for (int y = 40; y < 350; ++y) {
        for (int x = 0; x < static_cast<int>(kWidth); ++x) {
            const uint8_t* p = pixelAt(frame, x, y);
            const int other = std::max<int>(p[0], p[2]);
            if (p[1] > other * 5 / 4 + 20) ++greenDominant;
        }
    }
    check(greenDominant == 0,
          "transparent banner leaves no green-dominant foreground spill");

    // Video animation advances with timeline time and wraps on loop.
    auto frameT1 = makeBaseFrame();
    check(compositor.composite(frameT1, kWidth, kHeight, 1.0, &err),
          "branding video composite succeeds at t=1");
    check(boxDifferenceCount(frame, frameT1, 360, 175, 630, 285) > 100,
          "animated banner text/ray differs between t=0 and t=1");
    auto frameT4 = makeBaseFrame();
    check(compositor.composite(frameT4, kWidth, kHeight, 4.0, &err),
          "branding video composite succeeds at t=4");
    check(frameT4 == frame, "banner loops seamlessly after 4 seconds");

    // Opacity and disable controls.
    auto dimLayers = layers;
    dimLayers[0].opacity = 0.5f;
    OverlayCompositor dimCompositor(dimLayers);
    auto dimFrame = makeBaseFrame();
    check(dimCompositor.composite(dimFrame, kWidth, kHeight, 0.0, &err),
          "half-opacity banner composite succeeds");
    check(boxDifferenceCount(dimFrame, frame, 126, 220, 346, 286) > 400,
          "half-opacity banner blends differently from opaque banner");

    auto hiddenLayers = layers;
    hiddenLayers[0].enabled = false;
    OverlayCompositor hidden(hiddenLayers);
    auto hiddenFrame = makeBaseFrame();
    check(hidden.composite(hiddenFrame, kWidth, kHeight, 0.0, &err) &&
              hiddenFrame == base,
          "disabled banner layer leaves the frame unchanged");

    // Missing video files fail clearly during prepare.
    OverlayLayer missing = layers.empty() ? OverlayLayer{} : layers[0];
    missing.videoPath = "assets/branding/__missing_banner__.webm";
    OverlayCompositor bad({missing});
    err.clear();
    check(!bad.prepare(&err) && !err.empty(),
          "missing overlay video fails prepare with an error");
#endif
}

void testBlendModeMath() {
    int width = 0, height = 0, channels = 0;
    unsigned char* pixels = stbi_load("assets/branding/logo.png", &width,
                                      &height, &channels, 4);
    if (!pixels) {
        pixels = stbi_load("../assets/branding/logo.png", &width, &height,
                           &channels, 4);
    }
    check(pixels != nullptr, "logo PNG decodes for blend mode math");
    if (!pixels) return;
    check(width == 512 && height == 512, "logo PNG is 512x512");
    if (width != 512 || height != 512) {
        stbi_image_free(pixels);
        return;
    }
    int opaqueX = -1, opaqueY = -1;
    int clearX = -1, clearY = -1;
    for (int y = 0; y < height && (opaqueX < 0 || clearX < 0); ++y) {
        for (int x = 0; x < width; ++x) {
            const uint8_t alpha =
                pixels[(static_cast<size_t>(y) * width + x) * 4 + 3];
            if (alpha == 255 && opaqueX < 0) {
                opaqueX = x;
                opaqueY = y;
            }
            if (alpha == 0 && clearX < 0) {
                clearX = x;
                clearY = y;
            }
            if (opaqueX >= 0 && clearX >= 0) break;
        }
    }
    check(opaqueX >= 0 && clearX >= 0,
          "logo provides opaque and transparent test pixels");

    const uint32_t blendW = 512, blendH = 512;
    auto solidFrame = [&]() {
        std::vector<uint8_t> frame(static_cast<size_t>(blendW) * blendH * 4);
        for (size_t i = 0; i < frame.size(); i += 4) {
            frame[i + 0] = 30u;
            frame[i + 1] = 60u;
            frame[i + 2] = 90u;
            frame[i + 3] = 255u;
        }
        return frame;
    };
    auto imageLayer = [&](MaterialBlendMode mode, float opacity = 1.0f) {
        OverlayLayer layer;
        layer.id = "logo-blend";
        layer.name = "Logo Blend";
        layer.type = OverlayLayerType::Image;
        layer.imagePath = "assets/branding/logo.png";
        layer.x = 0.0f;
        layer.y = 0.0f;
        layer.width = static_cast<float>(blendW);
        layer.height = static_cast<float>(blendH);
        layer.opacity = opacity;
        layer.blendMode = mode;
        return layer;
    };
    auto framePixel = [&](const std::vector<uint8_t>& frame, int x, int y) {
        const size_t offset =
            (static_cast<size_t>(y) * blendW + static_cast<size_t>(x)) * 4;
        return &frame[offset];
    };

    std::string err;
    OverlayCompositor normalComp({imageLayer(MaterialBlendMode::Normal)});
    OverlayCompositor screenComp({imageLayer(MaterialBlendMode::Screen)});
    OverlayCompositor multiplyComp({imageLayer(MaterialBlendMode::Multiply)});
    OverlayCompositor screenHalfComp(
        {imageLayer(MaterialBlendMode::Screen, 0.5f)});
    check(normalComp.prepare(&err) && screenComp.prepare(&err) &&
              multiplyComp.prepare(&err) && screenHalfComp.prepare(&err),
          "blend-mode overlay compositors prepare");

    auto normalFrame = solidFrame();
    auto screenFrame = solidFrame();
    auto multiplyFrame = solidFrame();
    auto screenHalfFrame = solidFrame();
    check(normalComp.composite(normalFrame, blendW, blendH, &err) &&
              screenComp.composite(screenFrame, blendW, blendH, &err) &&
              multiplyComp.composite(multiplyFrame, blendW, blendH, &err) &&
              screenHalfComp.composite(screenHalfFrame, blendW, blendH, &err),
          "blend-mode overlays composite");

    if (opaqueX >= 0 && opaqueY >= 0) {
        const size_t srcOffset =
            (static_cast<size_t>(opaqueY) * width + opaqueX) * 4;
        const uint8_t* normalPixel =
            framePixel(normalFrame, opaqueX, opaqueY);
        const uint8_t* screenPixel =
            framePixel(screenFrame, opaqueX, opaqueY);
        const uint8_t* multiplyPixel =
            framePixel(multiplyFrame, opaqueX, opaqueY);
        const uint8_t* screenHalfPixel =
            framePixel(screenHalfFrame, opaqueX, opaqueY);
        bool normalExact = true;
        bool screenExact = true;
        bool multiplyExact = true;
        bool screenHalfExact = true;
        for (int c = 0; c < 3; ++c) {
            const float src = pixels[srcOffset + c] / 255.0f;
            const float dst = static_cast<float>(30 + 30 * c) / 255.0f;
            const float screenBlend =
                1.0f - (1.0f - dst) * (1.0f - src);
            const float multiplyBlend = dst * src;
            const int expectedScreen = static_cast<int>(
                std::clamp(std::lround(screenBlend * 255.0f), 0l, 255l));
            const int expectedMultiply = static_cast<int>(
                std::clamp(std::lround(multiplyBlend * 255.0f), 0l, 255l));
            const float halfBlend = dst * 0.5f + screenBlend * 0.5f;
            const int expectedHalf = static_cast<int>(
                std::clamp(std::lround(halfBlend * 255.0f), 0l, 255l));
            if (normalPixel[c] != pixels[srcOffset + c]) normalExact = false;
            if (screenPixel[c] != expectedScreen) screenExact = false;
            if (multiplyPixel[c] != expectedMultiply) multiplyExact = false;
            if (screenHalfPixel[c] != expectedHalf) screenHalfExact = false;
        }
        check(normalExact, "Normal blend preserves exact source-over result");
        check(screenExact,
              "Screen blend equals round((1-(1-dst)*(1-src))*255)");
        check(multiplyExact, "Multiply blend equals round(dst*src*255)");
        check(screenHalfExact,
              "Screen blend honors layer opacity over the base frame");
        check(normalPixel[3] == 255u && screenPixel[3] == 255u &&
                  multiplyPixel[3] == 255u && screenHalfPixel[3] == 255u,
              "blended destination alpha remains 255");
    }
    if (clearX >= 0 && clearY >= 0) {
        const uint8_t* p = framePixel(screenFrame, clearX, clearY);
        check(p[0] == 30u && p[1] == 60u && p[2] == 90u && p[3] == 255u,
              "transparent Screen pixels leave the base frame unchanged");
    }
    stbi_image_free(pixels);
}

void testImagesTextAndOrdering() {
    // Direct image decoding/compositing still works alongside the video path.
    OverlayLayer background;
    background.id = "bg";
    background.type = OverlayLayerType::Image;
    background.imagePath = "assets/branding/logo.png";
    background.x = 16.0f;
    background.y = 16.0f;
    background.width = 128.0f;
    background.height = 128.0f;
    background.opacity = 1.0f;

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
    check(compositor.prepare(&err), "image + text layers prepare");
    auto frame = makeBaseFrame();
    const auto base = makeBaseFrame();
    check(compositor.composite(frame, kWidth, kHeight, &err),
          "image + text layers composite");

    // Logo box: x [16,144), bottom-origin y [16,144), centre pixel drawn.
    const uint8_t* logoCenter = pixelAt(frame, 80, static_cast<int>(kHeight) - 80 - 1);
    check(!equalsBase(logoCenter), "logo pixels composite over the frame");
    check(equalsBase(pixelAt(frame, 4, static_cast<int>(kHeight) - 5)),
          "pixels outside overlay boxes stay unchanged");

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
    int outsideText = 0;
    for (int y = 200; y < 240; ++y)
        for (int x = 150; x < static_cast<int>(kWidth); ++x)
            if (!equalsBase(pixelAt(frame, x, y))) ++outsideText;
    check(outsideText == 0, "no text pixels rendered outside the text box");

    // Layer ordering: top-most layer wins.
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


void testTimedTextWindow() {
    OverlayLayer caption;
    caption.id = "timed-caption";
    caption.type = OverlayLayerType::Text;
    caption.text = "TIMED";
    caption.fontPath = "assets/fonts/Rajdhani-SemiBold.ttf";
    caption.fontSize = 32.0f;
    caption.lineHeight = 32.0f;
    caption.x = 200.0f;
    caption.y = 40.0f;
    caption.opacity = 1.0f;
    caption.color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
    caption.shadow = false;
    caption.startTimeSeconds = 1.0;
    caption.endTimeSeconds = 3.0;
    caption.fadeInSeconds = 0.5f;
    caption.fadeOutSeconds = 0.5f;
    check(caption.validate(nullptr), "timed text overlay validates");

    OverlayCompositor compositor({caption});
    std::string err;
    check(compositor.prepare(&err), "timed text overlay prepares");
    auto frameBefore = makeBaseFrame();
    const auto base = makeBaseFrame();
    check(compositor.composite(frameBefore, kWidth, kHeight, 0.99, &err) &&
              frameBefore == base,
          "timed text is absent before its start time");
    auto framePeak = makeBaseFrame();
    check(compositor.composite(framePeak, kWidth, kHeight, 2.0, &err),
          "timed text composites inside its window");
    check(boxDifferenceCount(framePeak, base, 190, 250, 420, 330) > 20,
          "timed text is visible at full opacity inside the window");
    auto frameFade = makeBaseFrame();
    check(compositor.composite(frameFade, kWidth, kHeight, 1.15, &err),
          "timed text composites during fade-in");
    const int midDiff = boxDifferenceCount(framePeak, base, 190, 250, 420, 330);
    const int fadeDiff = boxDifferenceCount(frameFade, base, 190, 250, 420, 330);
    check(fadeDiff > 0 && fadeDiff < midDiff,
          "fade-in produces partial opacity below the full-window layer");
    auto frameDuringFadeOut = makeBaseFrame();
    check(compositor.composite(frameDuringFadeOut, kWidth, kHeight, 2.85, &err),
          "timed text composites during fade-out");
    const int fadeOutDiff = boxDifferenceCount(frameDuringFadeOut, base, 190, 250, 420, 330);
    check(fadeOutDiff > 0 && fadeOutDiff < midDiff,
          "fade-out produces partial opacity below the full-window layer");
    auto frameAfter = makeBaseFrame();
    check(compositor.composite(frameAfter, kWidth, kHeight, 3.0, &err) &&
              frameAfter == base,
          "timed text is absent at and after its end time");
}

void testTimedOverlayValidation() {
    OverlayLayer layer;
    layer.type = OverlayLayerType::Text;
    layer.text = "x";
    layer.startTimeSeconds = -1.0;
    std::string err;
    check(!layer.validate(&err), "negative overlay start time rejected");
    layer.startTimeSeconds = 2.0;
    layer.endTimeSeconds = 2.0;
    check(!layer.validate(&err), "overlay end time <= start time rejected");
    layer.endTimeSeconds = 1.0;
    check(!layer.validate(&err), "overlay end before start rejected");
    layer.endTimeSeconds = 4.0;
    layer.fadeInSeconds = -0.1f;
    check(!layer.validate(&err), "negative overlay fade-in rejected");
    layer.fadeInSeconds = 0.2f;
    layer.fadeOutSeconds = -0.1f;
    check(!layer.validate(&err), "negative overlay fade-out rejected");
    layer.fadeOutSeconds = 0.2f;
    check(layer.validate(&err), "valid timed overlay window validates");
}

}  // namespace

int main() {
    testBrandingDefaults();
    testBrandingVideoComposite();
    testBlendModeMath();
    testImagesTextAndOrdering();
    testTimedTextWindow();
    testTimedOverlayValidation();
    std::printf("animation overlay test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
