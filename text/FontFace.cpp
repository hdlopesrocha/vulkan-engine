#include "FontFace.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <vector>

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H
#include <hb-ot.h>
#include <hb.h>

#include <glm/glm.hpp>

namespace text {
namespace {

std::string resolveFontPath(const std::string& path) {
    static const char* kPrefixes[] = {"", "bin/", "../"};
    for (const char* prefix : kPrefixes) {
        const std::string candidate = std::string(prefix) + path;
        if (FILE* f = std::fopen(candidate.c_str(), "rb")) {
            std::fclose(f);
            return candidate;
        }
    }
    return {};
}

uint32_t decodeUtf8(std::string_view text, size_t pos) {
    if (pos >= text.size()) return 0xFFFFFFFFu;
    const unsigned char c0 = static_cast<unsigned char>(text[pos]);
    if (c0 < 0x80u) return c0;
    int extra = 0;
    uint32_t cp = 0;
    if ((c0 & 0xE0u) == 0xC0u) { extra = 1; cp = c0 & 0x1Fu; }
    else if ((c0 & 0xF0u) == 0xE0u) { extra = 2; cp = c0 & 0x0Fu; }
    else if ((c0 & 0xF8u) == 0xF0u) { extra = 3; cp = c0 & 0x07u; }
    else return 0xFFFFFFFFu;
    if (pos + static_cast<size_t>(extra) >= text.size()) return 0xFFFFFFFFu;
    for (int i = 1; i <= extra; ++i) {
        const unsigned char ci = static_cast<unsigned char>(text[pos + static_cast<size_t>(i)]);
        if ((ci & 0xC0u) != 0x80u) return 0xFFFFFFFFu;
        cp = (cp << 6u) | (ci & 0x3Fu);
    }
    return cp;
}

bool isUnicodeSpace(uint32_t cp) {
    return cp == 0x09u || cp == 0x20u || cp == 0xA0u ||
           (cp >= 0x2000u && cp <= 0x200Au) ||
           cp == 0x202Fu || cp == 0x205Fu || cp == 0x3000u;
}

uint64_t fnv1a(const std::vector<uint8_t>& bytes) {
    uint64_t h = 1469598103934665603ull;
    for (uint8_t b : bytes) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

struct DecomposeState {
    GlyphOutline* outline = nullptr;
    float unitsPerEm = 1000.0f;
    glm::vec2 start{0.0f};
    glm::vec2 current{0.0f};
    bool open = false;
};

glm::vec2 toEm(const FT_Vector* v, float upem) {
    return glm::vec2(static_cast<float>(v->x), static_cast<float>(v->y)) / upem;
}

void finishContour(DecomposeState& s) {
    if (!s.open || !s.outline || s.outline->contours.empty()) {
        s.open = false;
        return;
    }
    GlyphContour& contour = s.outline->contours.back();
    if (glm::distance(s.current, s.start) > 1.0e-7f) {
        GlyphCurve close;
        close.type = GlyphCurveType::Line;
        close.p0 = s.current;
        close.p1 = s.start;
        contour.curves.push_back(close);
    }
    contour.closed = true;
    s.open = false;
}

int moveTo(const FT_Vector* to, void* user) {
    auto* s = static_cast<DecomposeState*>(user);
    finishContour(*s);
    s->outline->contours.push_back(GlyphContour{});
    s->start = s->current = toEm(to, s->unitsPerEm);
    s->open = true;
    return 0;
}

int lineTo(const FT_Vector* to, void* user) {
    auto* s = static_cast<DecomposeState*>(user);
    if (!s->open) return 0;
    const glm::vec2 p = toEm(to, s->unitsPerEm);
    GlyphCurve c;
    c.type = GlyphCurveType::Line;
    c.p0 = s->current;
    c.p1 = p;
    s->outline->contours.back().curves.push_back(c);
    s->current = p;
    return 0;
}

int conicTo(const FT_Vector* control, const FT_Vector* to, void* user) {
    auto* s = static_cast<DecomposeState*>(user);
    if (!s->open) return 0;
    const glm::vec2 ctrl = toEm(control, s->unitsPerEm);
    const glm::vec2 p = toEm(to, s->unitsPerEm);
    GlyphCurve c;
    c.type = GlyphCurveType::Quadratic;
    c.p0 = s->current;
    c.p1 = ctrl;
    c.p2 = p;
    s->outline->contours.back().curves.push_back(c);
    s->current = p;
    return 0;
}

int cubicTo(const FT_Vector* c1, const FT_Vector* c2, const FT_Vector* to, void* user) {
    auto* s = static_cast<DecomposeState*>(user);
    if (!s->open) return 0;
    const glm::vec2 p1 = toEm(c1, s->unitsPerEm);
    const glm::vec2 p2 = toEm(c2, s->unitsPerEm);
    const glm::vec2 p = toEm(to, s->unitsPerEm);
    GlyphCurve c;
    c.type = GlyphCurveType::Cubic;
    c.p0 = s->current;
    c.p1 = p1;
    c.p2 = p2;
    c.p3 = p;
    s->outline->contours.back().curves.push_back(c);
    s->current = p;
    return 0;
}

} // namespace

struct FontFace::Impl {
    FT_Library library = nullptr;
    FT_Face face = nullptr;
    hb_blob_t* blob = nullptr;
    hb_face_t* hbFace = nullptr;
    hb_font_t* hbFont = nullptr;
    std::vector<uint8_t> bytes;
    std::string path;
    uint64_t hash = 0u;
    FontMetrics metrics;

    void destroy() {
        if (hbFont) { hb_font_destroy(hbFont); hbFont = nullptr; }
        if (hbFace) { hb_face_destroy(hbFace); hbFace = nullptr; }
        if (blob) { hb_blob_destroy(blob); blob = nullptr; }
        if (face) { FT_Done_Face(face); face = nullptr; }
        if (library) { FT_Done_FreeType(library); library = nullptr; }
        bytes.clear();
        path.clear();
        hash = 0u;
        metrics = FontMetrics{};
    }
};

FontFace::FontFace() : impl_(std::make_unique<Impl>()) {}

FontFace::~FontFace() { impl_->destroy(); }

bool FontFace::load(const std::string& path, std::string& error) {
    error.clear();
    impl_->destroy();
    const std::string resolved = resolveFontPath(path);
    if (resolved.empty()) {
        error = "cannot open font '" + path + "'";
        return false;
    }
    {
        std::ifstream in(resolved, std::ios::binary);
        if (!in) {
            error = "cannot read font '" + resolved + "'";
            return false;
        }
        impl_->bytes.assign(std::istreambuf_iterator<char>(in),
                            std::istreambuf_iterator<char>());
    }
    if (impl_->bytes.empty()) {
        error = "font file '" + resolved + "' is empty";
        return false;
    }

    if (FT_Init_FreeType(&impl_->library) != 0) {
        error = "FreeType initialization failed";
        impl_->destroy();
        return false;
    }
    if (FT_New_Face(impl_->library, resolved.c_str(), 0, &impl_->face) != 0 || !impl_->face) {
        error = "FreeType cannot load '" + resolved + "'";
        impl_->destroy();
        return false;
    }
    FT_Select_Charmap(impl_->face, FT_ENCODING_UNICODE);

    const uint32_t upem = (impl_->face->units_per_EM > 0)
        ? impl_->face->units_per_EM : 1000u;
    impl_->metrics.unitsPerEm = static_cast<float>(upem);
    impl_->metrics.ascender = static_cast<float>(impl_->face->ascender) /
        static_cast<float>(upem);
    impl_->metrics.descender = static_cast<float>(impl_->face->descender) /
        static_cast<float>(upem);
    impl_->metrics.lineGap = static_cast<float>(impl_->face->height -
        (impl_->face->ascender - impl_->face->descender)) / static_cast<float>(upem);

    // Cap height / x-height are useful authoring metrics; both come from the
    // unscaled outlines so they share the em normalization.
    const auto glyphHeightEm = [&](uint32_t ch) -> float {
        if (FT_Load_Char(impl_->face, ch, FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING) != 0)
            return 0.0f;
        return static_cast<float>(impl_->face->glyph->metrics.height) /
            static_cast<float>(upem);
    };
    impl_->metrics.capHeight = glyphHeightEm('H');
    impl_->metrics.xHeight = glyphHeightEm('x');

    impl_->blob = hb_blob_create(reinterpret_cast<const char*>(impl_->bytes.data()),
                                 static_cast<unsigned int>(impl_->bytes.size()),
                                 HB_MEMORY_MODE_DUPLICATE, nullptr, nullptr);
    impl_->hbFace = hb_face_create(impl_->blob, 0);
    impl_->hbFont = hb_font_create(impl_->hbFace);
    if (!impl_->blob || !impl_->hbFace || !impl_->hbFont) {
        error = "HarfBuzz cannot initialize '" + resolved + "'";
        impl_->destroy();
        return false;
    }
    hb_ot_font_set_funcs(impl_->hbFont);
    hb_font_set_scale(impl_->hbFont, static_cast<int>(upem), static_cast<int>(upem));

    impl_->path = resolved;
    impl_->hash = fnv1a(impl_->bytes);
    return true;
}

void FontFace::unload() { impl_->destroy(); }

bool FontFace::loaded() const { return impl_->face != nullptr; }

const std::string& FontFace::resolvedPath() const { return impl_->path; }

uint64_t FontFace::fontHash() const { return impl_->hash; }

const FontMetrics& FontFace::metrics() const { return impl_->metrics; }

bool FontFace::shapeLine(std::string_view utf8, std::vector<ShapedGlyph>& out,
                         std::string& error) const {
    out.clear();
    error.clear();
    if (!impl_->hbFont) {
        error = "font is not loaded";
        return false;
    }
    if (utf8.empty()) return true;

    hb_buffer_t* buffer = hb_buffer_create();
    if (!buffer) {
        error = "HarfBuzz buffer allocation failed";
        return false;
    }
    hb_buffer_add_utf8(buffer, utf8.data(), static_cast<int>(utf8.size()), 0, -1);
    hb_buffer_guess_segment_properties(buffer);
    hb_shape(impl_->hbFont, buffer, nullptr, 0);

    unsigned int count = 0;
    const hb_glyph_info_t* infos = hb_buffer_get_glyph_infos(buffer, &count);
    const hb_glyph_position_t* positions = hb_buffer_get_glyph_positions(buffer, &count);
    if (!infos || !positions) {
        hb_buffer_destroy(buffer);
        error = "HarfBuzz returned no shaping result";
        return false;
    }
    out.reserve(count);
    for (unsigned int i = 0; i < count; ++i) {
        ShapedGlyph g;
        g.glyphId = infos[i].codepoint;
        g.cluster = infos[i].cluster;
        g.xAdvance = static_cast<float>(positions[i].x_advance);
        g.yAdvance = static_cast<float>(positions[i].y_advance);
        g.xOffset = static_cast<float>(positions[i].x_offset);
        g.yOffset = static_cast<float>(positions[i].y_offset);
        g.isSpace = isUnicodeSpace(decodeUtf8(utf8, g.cluster));
        out.push_back(g);
    }
    hb_buffer_destroy(buffer);
    return true;
}

bool FontFace::glyphOutline(uint32_t glyphId, GlyphOutline& out,
                            std::string& error) const {
    out = GlyphOutline{};
    error.clear();
    if (!impl_->face) {
        error = "font is not loaded";
        return false;
    }
    const FT_Int32 flags = FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                           FT_LOAD_NO_BITMAP | FT_LOAD_NO_AUTOHINT;
    if (FT_Load_Glyph(impl_->face, static_cast<FT_UInt>(glyphId), flags) != 0) {
        error = "FreeType cannot load glyph " + std::to_string(glyphId);
        return false;
    }
    FT_GlyphSlot slot = impl_->face->glyph;
    out.advanceEm = static_cast<float>(slot->advance.x) /
        impl_->metrics.unitsPerEm;
    if (slot->format != FT_GLYPH_FORMAT_OUTLINE) {
        // TTF/OTF outlines are supported; bitmap-only faces are not.
        error = "glyph is not a vector outline";
        return false;
    }
    DecomposeState state;
    state.outline = &out;
    state.unitsPerEm = impl_->metrics.unitsPerEm;
    FT_Outline_Funcs funcs{};
    funcs.move_to = &moveTo;
    funcs.line_to = &lineTo;
    funcs.conic_to = &conicTo;
    funcs.cubic_to = &cubicTo;
    funcs.shift = 0;
    funcs.delta = 0;
    if (FT_Outline_Decompose(&slot->outline, &funcs, &state) != 0) {
        error = "FreeType outline decomposition failed";
        return false;
    }
    finishContour(state);
    // Drop degenerate contours (single point or zero-area after closure).
    out.contours.erase(
        std::remove_if(out.contours.begin(), out.contours.end(),
                       [](const GlyphContour& c) { return c.curves.size() < 2; }),
        out.contours.end());
    out.finalize();
    return true;
}

bool FontFace::glyphMetrics(uint32_t glyphId, GlyphMetrics& out,
                            std::string& error) const {
    out = GlyphMetrics{};
    error.clear();
    if (!impl_->face) {
        error = "font is not loaded";
        return false;
    }
    const FT_Int32 flags = FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                           FT_LOAD_NO_BITMAP | FT_LOAD_NO_AUTOHINT;
    if (FT_Load_Glyph(impl_->face, static_cast<FT_UInt>(glyphId), flags) != 0) {
        error = "FreeType cannot load glyph " + std::to_string(glyphId);
        return false;
    }
    const float upem = impl_->metrics.unitsPerEm;
    const FT_GlyphSlot slot = impl_->face->glyph;
    out.advanceEm = static_cast<float>(slot->advance.x) / upem;
    out.bearingEm = glm::vec2(
        static_cast<float>(slot->metrics.horiBearingX) / upem,
        static_cast<float>(slot->metrics.horiBearingY) / upem);
    out.sizeEm = glm::vec2(
        static_cast<float>(slot->metrics.width) / upem,
        static_cast<float>(slot->metrics.height) / upem);
    return true;
}

float FontFace::glyphAdvanceEm(uint32_t glyphId) const {
    if (!impl_->face) return 0.0f;
    const FT_Int32 flags = FT_LOAD_NO_SCALE | FT_LOAD_NO_HINTING |
                           FT_LOAD_NO_BITMAP | FT_LOAD_NO_AUTOHINT;
    if (FT_Load_Glyph(impl_->face, static_cast<FT_UInt>(glyphId), flags) != 0)
        return 0.0f;
    return static_cast<float>(impl_->face->glyph->advance.x) /
        impl_->metrics.unitsPerEm;
}

float FontFace::kerningEm(uint32_t leftGlyph, uint32_t rightGlyph) const {
    if (!impl_->face || !FT_HAS_KERNING(impl_->face)) return 0.0f;
    FT_Vector kerning{};
    if (FT_Get_Kerning(impl_->face, leftGlyph, rightGlyph,
                       FT_KERNING_UNSCALED, &kerning) != 0)
        return 0.0f;
    return static_cast<float>(kerning.x) / impl_->metrics.unitsPerEm;
}

uint32_t FontFace::glyphIndex(uint32_t codepoint) const {
    if (!impl_->face) return 0u;
    return static_cast<uint32_t>(FT_Get_Char_Index(impl_->face, codepoint));
}

} // namespace text
