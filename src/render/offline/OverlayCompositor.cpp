#include "src/render/offline/OverlayCompositor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <unordered_map>

#include <stb/stb_image.h>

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

void compositeImage(std::vector<uint8_t>& frame, uint32_t frameWidth,
                    uint32_t frameHeight, const OverlayLayer& layer,
                    const ImageBitmap& image) {
    if (image.width <= 0 || image.height <= 0 || image.rgba.empty()) return;
    const float aspect = static_cast<float>(image.width) / static_cast<float>(image.height);
    float boxW = layer.width;
    float boxH = layer.height;
    if (boxW <= 0.0f && boxH <= 0.0f) {
        boxW = static_cast<float>(image.width);
        boxH = static_cast<float>(image.height);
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
        const double srcY = (1.0 - v) * image.height - 0.5;
        const int sy0 = static_cast<int>(std::floor(srcY));
        const float fy = static_cast<float>(srcY - sy0);
        const int cy0 = std::clamp(sy0, 0, image.height - 1);
        const int cy1 = std::clamp(sy0 + 1, 0, image.height - 1);
        for (int px = x0; px < x1; ++px) {
            const double localX = (static_cast<double>(px) + 0.5) - layer.x;
            if (localX < 0.0 || localX >= boxW) continue;
            const double u = localX / boxW;
            const double srcX = u * image.width - 0.5;
            const int sx0 = static_cast<int>(std::floor(srcX));
            const float fx = static_cast<float>(srcX - sx0);
            const int cx0 = std::clamp(sx0, 0, image.width - 1);
            const int cx1 = std::clamp(sx0 + 1, 0, image.width - 1);
            auto texel = [&](int x, int y) -> const uint8_t* {
                return &image.rgba[(static_cast<size_t>(y) * image.width + x) * 4];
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
            const float alpha = channels[3] * opacity;
            if (alpha <= 1.0e-4f) continue;
            // Source-over in display sRGB space, consistent with the readback
            // bytes and the PNG/MP4 color pipeline.
            const size_t offset = (static_cast<size_t>(py) * frameWidth + px) * 4;
            blendSrcOver(frame, offset, channels[0], channels[1], channels[2], alpha);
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
                blendSrcOver(frame, offset, r, g, b, alpha);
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
        if (layer.type == OverlayLayerType::Image) {
            compositeImage(rgba, width, height, layer, impl_->prepared[i].image);
        } else {
            compositeText(rgba, width, height, layer, impl_->prepared[i].text);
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
