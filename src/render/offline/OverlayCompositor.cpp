#include "src/render/offline/OverlayCompositor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <unordered_map>

#include <stb/stb_image.h>

#include "src/render/offline/OverlayVideoDecoder.hpp"

#define STB_TRUETYPE_IMPLEMENTATION
#include <stb/stb_truetype.h>

namespace {

std::string resolveAssetPath(const std::string& path) {
    if (path.empty()) return {};
    std::error_code ec;
    if (std::filesystem::exists(path, ec)) return path;
    const std::filesystem::path p(path);
    if (!p.is_absolute()) {
        for (const char* prefix : {"../", "../../"}) {
            const std::string candidate = std::string(prefix) + path;
            if (std::filesystem::exists(candidate, ec)) return candidate;
        }
    }
    return {};
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out,
                   std::string* error) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        if (error) *error = "cannot open '" + path + "'";
        return false;
    }
    const std::streamoff size = file.tellg();
    if (size <= 0) {
        if (error) *error = "empty file '" + path + "'";
        return false;
    }
    out.resize(static_cast<size_t>(size));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(out.data()), size);
    if (!file) {
        if (error) *error = "failed to read '" + path + "'";
        return false;
    }
    return true;
}

struct ImageBitmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;
};

struct FontData {
    std::vector<uint8_t> bytes;
    stbtt_fontinfo info{};
    bool valid = false;
};

struct TextBitmap {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> alpha; // single-channel coverage, top-down rows
};

std::vector<std::string> splitTextLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (char c : text) {
        if (c == '\r') continue;
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
        } else {
            current.push_back(c);
        }
    }
    lines.push_back(current);
    return lines;
}

// Decodes one UTF-8 codepoint from `text` starting at `index` and advances it.
// Invalid bytes fall back to '?'.
int nextCodepoint(const std::string& text, size_t& index) {
    const unsigned char c = static_cast<unsigned char>(text[index]);
    if (c < 0x80u) {
        ++index;
        return static_cast<int>(c);
    }
    auto continuation = [&](size_t offset) -> bool {
        return offset < text.size() &&
               (static_cast<unsigned char>(text[offset]) & 0xC0u) == 0x80u;
    };
    if ((c & 0xE0u) == 0xC0u && continuation(index + 1)) {
        const int cp = ((c & 0x1Fu) << 6) |
                       (static_cast<unsigned char>(text[index + 1]) & 0x3Fu);
        index += 2;
        return cp;
    }
    if ((c & 0xF0u) == 0xE0u && continuation(index + 1) &&
        continuation(index + 2)) {
        const int cp = ((c & 0x0Fu) << 12) |
                       ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 6) |
                       (static_cast<unsigned char>(text[index + 2]) & 0x3Fu);
        index += 3;
        return cp;
    }
    if ((c & 0xF8u) == 0xF0u && continuation(index + 1) &&
        continuation(index + 2) && continuation(index + 3)) {
        const int cp = ((c & 0x07u) << 18) |
                       ((static_cast<unsigned char>(text[index + 1]) & 0x3Fu) << 12) |
                       ((static_cast<unsigned char>(text[index + 2]) & 0x3Fu) << 6) |
                       (static_cast<unsigned char>(text[index + 3]) & 0x3Fu);
        index += 4;
        return cp;
    }
    ++index;
    return '?';
}

bool rasterizeText(const OverlayLayer& layer, FontData& font, TextBitmap& out,
                   std::string* error) {
    if (!font.valid) {
        if (error) *error = "font not initialized";
        return false;
    }
    const std::vector<std::string> lines = splitTextLines(layer.text);
    const float scale = stbtt_ScaleForPixelHeight(&font.info, layer.fontSize);
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&font.info, &ascent, &descent, &lineGap);
    (void)lineGap;
    const int lineBox = std::max(1, static_cast<int>(std::lround(layer.lineHeight)));
    const int height = std::max(lineBox,
                                static_cast<int>(lines.size()) * lineBox);

    // First pass: measure line widths.
    int maxWidth = 1;
    for (const std::string& line : lines) {
        float width = 0.0f;
        int prevCp = 0;
        size_t i = 0;
        while (i < line.size()) {
            const int cp = nextCodepoint(line, i);
            const int glyph = stbtt_FindGlyphIndex(&font.info, cp);
            if (glyph == 0 && cp != ' ') {
                // Missing glyph: measure '?' instead.
                const int alt = stbtt_FindGlyphIndex(&font.info, '?');
                int adv = 0, lsb = 0;
                stbtt_GetGlyphHMetrics(&font.info, alt, &adv, &lsb);
                if (prevCp != 0)
                    width += scale * stbtt_GetGlyphKernAdvance(&font.info, prevCp, alt);
                width += adv * scale;
                prevCp = alt;
                continue;
            }
            int adv = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(&font.info, glyph, &adv, &lsb);
            if (prevCp != 0)
                width += scale * stbtt_GetGlyphKernAdvance(&font.info, prevCp, glyph);
            int x0, y0, x1, y1;
            stbtt_GetGlyphBitmapBox(&font.info, glyph, scale, scale,
                                    &x0, &y0, &x1, &y1);
            const int right = static_cast<int>(std::lround(width)) + x1;
            maxWidth = std::max(maxWidth, right);
            width += adv * scale;
            prevCp = glyph;
        }
    }

    out.width = std::max(1, maxWidth);
    out.height = height;
    out.alpha.assign(static_cast<size_t>(out.width) * out.height, 0);

    const int baselineOffset =
        static_cast<int>(std::lround(ascent * scale));
    std::vector<unsigned char> glyphBuffer;
    for (size_t li = 0; li < lines.size(); ++li) {
        const int lineTop = static_cast<int>(li) * lineBox;
        const int baselineY = lineTop + baselineOffset;
        const std::string& line = lines[li];
        float penX = 0.0f;
        int prevCp = 0;
        size_t i = 0;
        while (i < line.size()) {
            const int cp = nextCodepoint(line, i);
            int glyph = stbtt_FindGlyphIndex(&font.info, cp);
            if (glyph == 0 && cp != ' ')
                glyph = stbtt_FindGlyphIndex(&font.info, '?');
            if (prevCp != 0)
                penX += scale * stbtt_GetGlyphKernAdvance(&font.info, prevCp, glyph);
            int advance = 0, lsb = 0;
            stbtt_GetGlyphHMetrics(&font.info, glyph, &advance, &lsb);
            if (glyph == 0) {
                // Whitespace or unmapped space: just advance.
                penX += advance * scale;
                prevCp = glyph;
                continue;
            }
            int x0, y0, x1, y1;
            stbtt_GetGlyphBitmapBox(&font.info, glyph, scale, scale,
                                    &x0, &y0, &x1, &y1);
            const int gw = x1 - x0;
            const int gh = y1 - y0;
            if (gw > 0 && gh > 0) {
                glyphBuffer.assign(static_cast<size_t>(gw) * gh, 0);
                stbtt_MakeGlyphBitmap(&font.info, glyphBuffer.data(), gw, gh, gw,
                                      scale, scale, glyph);
                const int dstX = static_cast<int>(std::lround(penX)) + x0;
                const int dstY = baselineY + y0;
                for (int gy = 0; gy < gh; ++gy) {
                    const int py = dstY + gy;
                    if (py < 0 || py >= out.height) continue;
                    for (int gx = 0; gx < gw; ++gx) {
                        const int px = dstX + gx;
                        if (px < 0 || px >= out.width) continue;
                        const uint8_t value = glyphBuffer[static_cast<size_t>(gy) * gw + gx];
                        uint8_t& dst = out.alpha[static_cast<size_t>(py) * out.width + px];
                        dst = static_cast<uint8_t>(std::max<int>(dst, value));
                    }
                }
            }
            penX += advance * scale;
            prevCp = glyph;
        }
    }
    return true;
}

void blendSrcOver(std::vector<uint8_t>& dst, size_t offset, float r, float g, float b,
                  float alpha) {
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    if (a <= 0.0f) return;
    const float inv = 1.0f - a;
    dst[offset + 0] = static_cast<uint8_t>(std::clamp(
        std::lround(r * 255.0f * a + dst[offset + 0] * inv), 0l, 255l));
    dst[offset + 1] = static_cast<uint8_t>(std::clamp(
        std::lround(g * 255.0f * a + dst[offset + 1] * inv), 0l, 255l));
    dst[offset + 2] = static_cast<uint8_t>(std::clamp(
        std::lround(b * 255.0f * a + dst[offset + 2] * inv), 0l, 255l));
    dst[offset + 3] = 255u;
}

// CPU mirror of shaders/includes/BlendModes.glsl: all colors are
// non-premultiplied sRGB in [0,1] and every helper returns [0,1]. Per-pixel
// alpha/source-over compositing is applied by blendLayerPixel().
constexpr float kBlendEpsilon = 1.0e-5f;

float blendLum(const glm::vec3& c) {
    return c.x * 0.3f + c.y * 0.59f + c.z * 0.11f;
}

glm::vec3 clipBlendColor(glm::vec3 c) {
    const float l = blendLum(c);
    const float n = std::min(std::min(c.x, c.y), c.z);
    const float x = std::max(std::max(c.x, c.y), c.z);
    if (n < 0.0f)
        c = l + (c - l) * (l / std::max(l - n, kBlendEpsilon));
    if (x > 1.0f)
        c = l + (c - l) * ((1.0f - l) / std::max(x - l, kBlendEpsilon));
    return glm::clamp(c, glm::vec3(0.0f), glm::vec3(1.0f));
}

glm::vec3 setBlendLum(const glm::vec3& c, float l) {
    const float d = l - blendLum(c);
    return clipBlendColor(c + glm::vec3(d));
}

float blendSat(const glm::vec3& c) {
    return std::max(std::max(c.x, c.y), c.z) -
           std::min(std::min(c.x, c.y), c.z);
}

glm::vec3 setBlendSat(const glm::vec3& c, float s) {
    const float cMin = std::min(std::min(c.x, c.y), c.z);
    float cMid = c.x + c.y + c.z - cMin -
                 std::max(std::max(c.x, c.y), c.z);
    float cMax = std::max(std::max(c.x, c.y), c.z);
    const float range = cMax - cMin;
    if (range > kBlendEpsilon) {
        cMid = (cMid - cMin) * s / range;
        cMax = s;
    } else {
        cMid = 0.0f;
        cMax = 0.0f;
    }
    glm::vec3 result(0.0f);
    if (c.x >= c.y && c.x >= c.z) {
        result.x = cMax;
        if (c.y >= c.z) {
            result.y = cMid;
            result.z = 0.0f;
        } else {
            result.y = 0.0f;
            result.z = cMid;
        }
    } else if (c.y >= c.x && c.y >= c.z) {
        result.y = cMax;
        if (c.x >= c.z) {
            result.x = cMid;
            result.z = 0.0f;
        } else {
            result.x = 0.0f;
            result.z = cMid;
        }
    } else {
        result.z = cMax;
        if (c.x >= c.y) {
            result.x = cMid;
            result.y = 0.0f;
        } else {
            result.x = 0.0f;
            result.y = cMid;
        }
    }
    return glm::clamp(result, glm::vec3(0.0f), glm::vec3(1.0f));
}

glm::vec3 blendModeColor(MaterialBlendMode mode, const glm::vec3& base,
                         const glm::vec3& blend) {
    const auto perChannel = [&](auto&& fn) {
        return glm::vec3(fn(base.x, blend.x), fn(base.y, blend.y),
                         fn(base.z, blend.z));
    };
    switch (mode) {
        case MaterialBlendMode::Normal:
            return glm::clamp(blend, glm::vec3(0.0f), glm::vec3(1.0f));
        case MaterialBlendMode::Darken:
            return glm::min(base, blend);
        case MaterialBlendMode::Multiply:
            return base * blend;
        case MaterialBlendMode::ColorBurn:
            return perChannel([](float b, float s) {
                const float result =
                    1.0f - std::min(1.0f, (1.0f - b) /
                                             std::max(s, kBlendEpsilon));
                return std::clamp(s <= 0.0f ? 0.0f : result, 0.0f, 1.0f);
            });
        case MaterialBlendMode::LinearBurn:
            return glm::clamp(base + blend - glm::vec3(1.0f),
                              glm::vec3(0.0f), glm::vec3(1.0f));
        case MaterialBlendMode::DarkerColor:
            return blendLum(blend) >= blendLum(base) ? base : blend;
        case MaterialBlendMode::Lighten:
            return glm::max(base, blend);
        case MaterialBlendMode::Screen:
            return glm::vec3(1.0f) - (glm::vec3(1.0f) - base) *
                                         (glm::vec3(1.0f) - blend);
        case MaterialBlendMode::ColorDodge:
            return perChannel([](float b, float s) {
                const float result =
                    std::min(1.0f, b / std::max(1.0f - s, kBlendEpsilon));
                return std::clamp(s >= 1.0f ? 1.0f : result, 0.0f, 1.0f);
            });
        case MaterialBlendMode::LighterColor:
            return blendLum(blend) >= blendLum(base) ? blend : base;
        case MaterialBlendMode::Overlay:
            return perChannel([](float b, float s) {
                return b <= 0.5f ? 2.0f * b * s
                                 : 1.0f - 2.0f * (1.0f - b) * (1.0f - s);
            });
        case MaterialBlendMode::Difference:
            return glm::abs(base - blend);
        case MaterialBlendMode::Exclusion:
            return base + blend - glm::vec3(2.0f) * base * blend;
        case MaterialBlendMode::Subtract:
            return glm::max(base - blend, glm::vec3(0.0f));
        case MaterialBlendMode::Divide:
            return perChannel([](float b, float s) {
                return std::clamp(b / std::max(s, kBlendEpsilon), 0.0f, 1.0f);
            });
        case MaterialBlendMode::Hue:
            return setBlendLum(setBlendSat(blend, blendSat(base)),
                               blendLum(base));
        case MaterialBlendMode::Saturation:
            return setBlendLum(setBlendSat(base, blendSat(blend)),
                               blendLum(base));
        case MaterialBlendMode::Color:
            return setBlendLum(blend, blendLum(base));
        case MaterialBlendMode::Luminosity:
            return setBlendLum(base, blendLum(blend));
        default:
            return glm::clamp(blend, glm::vec3(0.0f), glm::vec3(1.0f));
    }
}

void blendLayerPixel(std::vector<uint8_t>& dst, size_t offset, float r, float g,
                     float b, float alpha, MaterialBlendMode mode) {
    // Keep Normal bit-for-bit identical to the historical source-over path.
    if (mode == MaterialBlendMode::Normal) {
        blendSrcOver(dst, offset, r, g, b, alpha);
        return;
    }
    const float a = std::clamp(alpha, 0.0f, 1.0f);
    if (a <= 0.0f) return;
    const float inv = 1.0f - a;
    const glm::vec3 src =
        glm::clamp(glm::vec3(r, g, b), glm::vec3(0.0f), glm::vec3(1.0f));
    const glm::vec3 base(dst[offset + 0] / 255.0f, dst[offset + 1] / 255.0f,
                         dst[offset + 2] / 255.0f);
    const glm::vec3 out = base * inv + blendModeColor(mode, base, src) * a;
    dst[offset + 0] = static_cast<uint8_t>(std::clamp(
        std::lround(out.x * 255.0f), 0l, 255l));
    dst[offset + 1] = static_cast<uint8_t>(std::clamp(
        std::lround(out.y * 255.0f), 0l, 255l));
    dst[offset + 2] = static_cast<uint8_t>(std::clamp(
        std::lround(out.z * 255.0f), 0l, 255l));
    dst[offset + 3] = 255u;
}

float smoothstep(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / std::max(edge1 - edge0, 1.0e-5f),
                               0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// Dominant-channel chroma key (green screen by default): pixels dominated by
// the key channel become transparent with a smooth matte; partially keyed edge
// pixels are un-premultiplied against the key colour and spill-suppressed.
// Returns the surviving matte in [0,1] and updates rgb in place.
float applyChromaKey(const OverlayLayer& layer, float rgb[3]) {
    const float key[3] = {
        std::clamp(layer.chromaKeyColor.x, 0.0f, 1.0f),
        std::clamp(layer.chromaKeyColor.y, 0.0f, 1.0f),
        std::clamp(layer.chromaKeyColor.z, 0.0f, 1.0f)};
    int dominant = 0;
    if (key[1] > key[dominant]) dominant = 1;
    if (key[2] > key[dominant]) dominant = 2;
    const int otherA = (dominant + 1) % 3;
    const int otherB = (dominant + 2) % 3;
    const float d = rgb[dominant];
    const float other = std::max(rgb[otherA], rgb[otherB]);
    const float dominance = d > other ? (d - other) / std::max(d, 1.0e-4f) : 0.0f;
    const float similarity = std::clamp(layer.chromaKeySimilarity, 0.0f, 1.0f);
    const float smoothness = std::clamp(layer.chromaKeySmoothness, 0.0f, 1.0f);
    const float threshold = 1.0f - similarity;
    const float halfWidth = std::max(smoothness * 0.5f, 1.0e-4f);
    const float keyAmount = smoothstep(threshold - halfWidth, threshold + halfWidth, dominance);
    const float matte = 1.0f - keyAmount;
    if (matte <= 1.0e-4f) {
        rgb[0] = rgb[1] = rgb[2] = 0.0f;
        return 0.0f;
    }
    if (matte < 0.999f) {
        for (int c = 0; c < 3; ++c) {
            rgb[c] = std::clamp((rgb[c] - (1.0f - matte) * key[c]) / matte, 0.0f, 1.0f);
        }
    }
    // Suppress key-colour spill on the surviving edge.
    const float spill = std::max(rgb[otherA], rgb[otherB]);
    if (rgb[dominant] > spill) rgb[dominant] = spill;
    return matte;
}

void compositeBitmap(std::vector<uint8_t>& frame, uint32_t frameWidth,
                     uint32_t frameHeight, const OverlayLayer& layer,
                     const uint8_t* rgba, int imageWidth, int imageHeight) {
    if (!rgba || imageWidth <= 0 || imageHeight <= 0) return;
    const float aspect = static_cast<float>(imageWidth) / static_cast<float>(imageHeight);
    float boxW = layer.width;
    float boxH = layer.height;
    if (boxW <= 0.0f && boxH <= 0.0f) {
        boxW = static_cast<float>(imageWidth);
        boxH = static_cast<float>(imageHeight);
    } else if (boxW <= 0.0f) {
        boxW = boxH * aspect;
    } else if (boxH <= 0.0f) {
        boxH = boxW / aspect;
    }
    if (boxW <= 0.0f || boxH <= 0.0f) return;

    // Bottom-origin box -> top-down destination scan bounds.
    const double topDownBottom = static_cast<double>(frameHeight) -
                                 (static_cast<double>(layer.y) + boxH);
    const int y0 = std::max(0, static_cast<int>(std::floor(topDownBottom)));
    const int y1 = std::min(static_cast<int>(frameHeight),
                            static_cast<int>(std::ceil(topDownBottom + boxH)));
    const int x0 = std::max(0, static_cast<int>(std::floor(layer.x)));
    const int x1 = std::min(static_cast<int>(frameWidth),
                            static_cast<int>(std::ceil(layer.x + boxW)));
    if (x1 <= x0 || y1 <= y0) return;

    const float opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    for (int py = y0; py < y1; ++py) {
        const double localBottom = (topDownBottom + boxH) -
                                   (static_cast<double>(py) + 0.5);
        if (localBottom < 0.0 || localBottom >= boxH) continue;
        const double v = localBottom / boxH;
        const double srcY = (1.0 - v) * imageHeight - 0.5;
        const int sy0 = static_cast<int>(std::floor(srcY));
        const float fy = static_cast<float>(srcY - sy0);
        const int cy0 = std::clamp(sy0, 0, imageHeight - 1);
        const int cy1 = std::clamp(sy0 + 1, 0, imageHeight - 1);
        for (int px = x0; px < x1; ++px) {
            const double localX = (static_cast<double>(px) + 0.5) - layer.x;
            if (localX < 0.0 || localX >= boxW) continue;
            const double u = localX / boxW;
            const double srcX = u * imageWidth - 0.5;
            const int sx0 = static_cast<int>(std::floor(srcX));
            const float fx = static_cast<float>(srcX - sx0);
            const int cx0 = std::clamp(sx0, 0, imageWidth - 1);
            const int cx1 = std::clamp(sx0 + 1, 0, imageWidth - 1);
            auto texel = [&](int x, int y) -> const uint8_t* {
                return &rgba[(static_cast<size_t>(y) * imageWidth + x) * 4];
            };
            const uint8_t* p00 = texel(cx0, cy0);
            const uint8_t* p10 = texel(cx1, cy0);
            const uint8_t* p01 = texel(cx0, cy1);
            const uint8_t* p11 = texel(cx1, cy1);
            float channels[4];
            for (int c = 0; c < 4; ++c) {
                const float top = p00[c] * (1.0f - fx) + p10[c] * fx;
                const float bottom = p01[c] * (1.0f - fx) + p11[c] * fx;
                channels[c] = (top * (1.0f - fy) + bottom * fy) / 255.0f;
            }
            float rgb[3] = {channels[0], channels[1], channels[2]};
            float matte = 1.0f;
            if (layer.chromaKey) matte = applyChromaKey(layer, rgb);
            const float alpha = channels[3] * matte * opacity;
            if (alpha <= 1.0e-4f) continue;
            // Blend in display sRGB space, consistent with the readback bytes
            // and the PNG/MP4 color pipeline; Normal stays source-over.
            const size_t offset = (static_cast<size_t>(py) * frameWidth + px) * 4;
            blendLayerPixel(frame, offset, rgb[0], rgb[1], rgb[2], alpha,
                            layer.blendMode);
        }
    }
}

void compositeText(std::vector<uint8_t>& frame, uint32_t frameWidth,
                   uint32_t frameHeight, const OverlayLayer& layer,
                   const TextBitmap& text) {
    if (text.width <= 0 || text.height <= 0 || text.alpha.empty()) return;
    const float boxH = static_cast<float>(text.height);
    const double topDownBottom = static_cast<double>(frameHeight) -
                                 (static_cast<double>(layer.y) + boxH);
    const float opacity = std::clamp(layer.opacity, 0.0f, 1.0f);
    const float colorAlpha = opacity * std::clamp(layer.color.w, 0.0f, 1.0f);
    const int xoff = static_cast<int>(std::lround(layer.x));
    const int yoff = static_cast<int>(std::lround(topDownBottom));

    auto draw = [&](int dx, int dy, float r, float g, float b, float alphaScale) {
        for (int ty = 0; ty < text.height; ++ty) {
            const int py = yoff + ty + dy;
            if (py < 0 || py >= static_cast<int>(frameHeight)) continue;
            for (int tx = 0; tx < text.width; ++tx) {
                const int px = xoff + tx + dx;
                if (px < 0 || px >= static_cast<int>(frameWidth)) continue;
                const uint8_t coverage = text.alpha[static_cast<size_t>(ty) * text.width + tx];
                if (coverage == 0) continue;
                const float alpha = (coverage / 255.0f) * alphaScale;
                if (alpha <= 1.0e-4f) continue;
                const size_t offset = (static_cast<size_t>(py) * frameWidth + px) * 4;
                blendLayerPixel(frame, offset, r, g, b, alpha, layer.blendMode);
            }
        }
    };

    if (layer.shadow) {
        // Soft dark drop shadow two pixels down/right for legibility over
        // bright lakes/snow/sky.
        draw(2, 2, 0.0f, 0.0f, 0.0f, colorAlpha * 0.68f);
    }
    draw(0, 0, layer.color.x, layer.color.y, layer.color.z, colorAlpha);
}

}  // namespace

struct OverlayCompositor::Impl {
    struct Prepared {
        ImageBitmap image;
        TextBitmap text;
        std::unique_ptr<OverlayVideoDecoder> video;
        int videoWidth = 0;
        int videoHeight = 0;
    };

    std::vector<OverlayLayer> layers;
    std::vector<Prepared> prepared;
    bool isPrepared = false;

    explicit Impl(std::vector<OverlayLayer> input)
        : layers(std::move(input)) {}

    bool prepare(std::string* error) {
        if (isPrepared) return true;
        prepared.clear();
        prepared.resize(layers.size());
        std::unordered_map<std::string, ImageBitmap> images;
        std::unordered_map<std::string, FontData> fonts;

        for (size_t i = 0; i < layers.size(); ++i) {
            const OverlayLayer& layer = layers[i];
            if (!layer.validate(error)) return false;
            if (!layer.enabled || layer.opacity <= 0.0f) continue;
            if (layer.type == OverlayLayerType::Image) {
                const std::string resolved = resolveAssetPath(layer.imagePath);
                if (resolved.empty()) {
                    if (error) *error = "overlay image not found: '" + layer.imagePath + "'";
                    return false;
                }
                auto it = images.find(resolved);
                if (it == images.end()) {
                    ImageBitmap bitmap;
                    int comp = 0;
                    unsigned char* pixels = stbi_load(
                        resolved.c_str(), &bitmap.width, &bitmap.height, &comp, 4);
                    if (!pixels) {
                        if (error) *error = "failed to decode overlay image '" +
                            layer.imagePath + "': " +
                            (stbi_failure_reason() ? stbi_failure_reason() : "unknown error");
                        return false;
                    }
                    bitmap.rgba.assign(pixels, pixels +
                        static_cast<size_t>(bitmap.width) * bitmap.height * 4);
                    stbi_image_free(pixels);
                    it = images.emplace(resolved, std::move(bitmap)).first;
                }
                prepared[i].image = it->second;
            } else if (layer.type == OverlayLayerType::Video) {
                const std::string resolved = resolveAssetPath(layer.videoPath);
                if (resolved.empty()) {
                    if (error) *error = "overlay video not found: '" + layer.videoPath + "'";
                    return false;
                }
                auto decoder = std::make_unique<OverlayVideoDecoder>();
                std::string videoError;
                if (!decoder->open(resolved, &videoError)) {
                    if (error) *error = videoError.empty()
                        ? "failed to open overlay video '" + layer.videoPath + "'"
                        : videoError;
                    return false;
                }
                prepared[i].videoWidth = decoder->width();
                prepared[i].videoHeight = decoder->height();
                prepared[i].video = std::move(decoder);
            } else {
                const std::string resolved = resolveAssetPath(layer.fontPath);
                if (resolved.empty()) {
                    if (error) *error = "overlay font not found: '" + layer.fontPath + "'";
                    return false;
                }
                auto it = fonts.find(resolved);
                if (it == fonts.end()) {
                    FontData font;
                    if (!readFileBytes(resolved, font.bytes, error)) return false;
                    const int offset = stbtt_GetFontOffsetForIndex(font.bytes.data(), 0);
                    font.valid = offset >= 0 &&
                        stbtt_InitFont(&font.info, font.bytes.data(), offset) != 0;
                    if (!font.valid) {
                        if (error) *error = "invalid overlay font '" + layer.fontPath + "'";
                        return false;
                    }
                    it = fonts.emplace(resolved, std::move(font)).first;
                }
                if (!rasterizeText(layer, it->second, prepared[i].text, error))
                    return false;
            }
        }
        isPrepared = true;
        return true;
    }
};

OverlayCompositor::OverlayCompositor(std::vector<OverlayLayer> layers)
    : impl_(std::make_unique<Impl>(std::move(layers))) {}

OverlayCompositor::~OverlayCompositor() = default;

bool OverlayCompositor::prepare(std::string* error) {
    return impl_ && impl_->prepare(error);
}

bool OverlayCompositor::composite(std::vector<uint8_t>& rgba, uint32_t width,
                                  uint32_t height, std::string* error) {
    return composite(rgba, width, height, 0.0, error);
}

bool OverlayCompositor::composite(std::vector<uint8_t>& rgba, uint32_t width,
                                  uint32_t height, double timeSeconds,
                                  std::string* error) {
    if (!impl_) return true;
    if (width == 0 || height == 0) return true;
    if (rgba.size() < static_cast<size_t>(width) * height * 4) {
        if (error) *error = "overlay composite buffer too small";
        return false;
    }
    if (!impl_->prepare(error)) return false;
    for (size_t i = 0; i < impl_->layers.size(); ++i) {
        const OverlayLayer& layer = impl_->layers[i];
        if (!layer.enabled || layer.opacity <= 0.0f) continue;
        if (timeSeconds < layer.startTimeSeconds) continue;
        if (layer.endTimeSeconds >= 0.0 && timeSeconds >= layer.endTimeSeconds)
            continue;
        float envelope = 1.0f;
        if (layer.fadeInSeconds > 1.0e-6f) {
            envelope *= static_cast<float>(std::clamp(
                (timeSeconds - layer.startTimeSeconds) /
                    static_cast<double>(layer.fadeInSeconds), 0.0, 1.0));
        }
        if (layer.fadeOutSeconds > 1.0e-6f && layer.endTimeSeconds >= 0.0) {
            envelope *= static_cast<float>(std::clamp(
                (layer.endTimeSeconds - timeSeconds) /
                    static_cast<double>(layer.fadeOutSeconds), 0.0, 1.0));
        }
        if (envelope <= 1.0e-4f) continue;
        OverlayLayer visible = layer;
        visible.opacity = std::clamp(layer.opacity * envelope, 0.0f, 1.0f);
        if (visible.opacity <= 1.0e-4f) continue;
        if (visible.type == OverlayLayerType::Image) {
            const ImageBitmap& image = impl_->prepared[i].image;
            compositeBitmap(rgba, width, height, visible, image.rgba.data(),
                            image.width, image.height);
        } else if (visible.type == OverlayLayerType::Video) {
            OverlayVideoDecoder* decoder = impl_->prepared[i].video.get();
            if (!decoder) continue;
            const uint8_t* pixels = nullptr;
            int videoWidth = 0, videoHeight = 0;
            const double localTime = timeSeconds - static_cast<double>(visible.videoStartSeconds);
            if (!decoder->frameAt(localTime, visible.videoLoop, pixels, videoWidth,
                                  videoHeight, error)) {
                return false;
            }
            compositeBitmap(rgba, width, height, visible, pixels, videoWidth, videoHeight);
        } else {
            compositeText(rgba, width, height, visible, impl_->prepared[i].text);
        }
    }
    return true;
}

bool OverlayCompositor::empty() const {
    if (!impl_) return true;
    for (const OverlayLayer& layer : impl_->layers)
        if (layer.enabled && layer.opacity > 0.0f) return false;
    return true;
}
