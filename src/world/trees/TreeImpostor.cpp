#include "src/world/trees/TreeImpostor.hpp"

#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/vegetation/MaterialVegetationContext.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>
#include <limits>
#include <sstream>
#include <thread>
#include <mutex>

#include <stb/stb_image.h>

#include "src/geometry/octree/terrain/LandBrush.hpp"
#include "src/core/math/Perlin2D.hpp"
#include "src/geometry/geodata/ForestMask.hpp"
#include "src/world/trees/TreeBiomeCatalog.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeBiomePlacementProfile.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/core/math/HeightMap.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeParameters.hpp"

namespace treeimpostor {
namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

// Rasterized at the output resolution; the runtime dithers the cutout and the
// premultiplied mip chain softens it at distance. Deterministic: only
// hash-based placement is used.
constexpr int kSupersample = 1;

constexpr const char* kLeafColorPath =
    "assets/textures/foliage/atlas/leaf_atlas_color.png";
constexpr const char* kLeafNormalPath =
    "assets/textures/foliage/atlas/leaf_atlas_normal.png";
constexpr const char* kLeafParamsPath =
    "assets/textures/foliage/atlas/leaf_atlas_params.png";

uint32_t hashU32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float hash01(uint32_t x) {
    return static_cast<float>(hashU32(x) & 0x00ffffffu) / 16777216.0f;
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    return len2 > 1e-12f ? v * glm::inversesqrt(len2) : fallback;
}

// The source leaf atlas and the bark averages are authored in sRGB. Convert
// them to linear once so the atlas stores linear albedo like the runtime leaf
// cards sample from their sRGB array layers.
float srgbToLinear(float c) {
    return c <= 0.04045f ? c / 12.92f
                         : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

glm::vec3 srgbToLinear(const glm::vec3& c) {
    return glm::vec3(srgbToLinear(c.r), srgbToLinear(c.g), srgbToLinear(c.b));
}

// 8-bit sRGB -> linear lookup. The bake samples millions of leaf texels; the
// LUT keeps the per-texel conversion to three indexed loads instead of pow().
const std::array<float, 256>& srgbToLinearLut() {
    static const std::array<float, 256> lut = [] {
        std::array<float, 256> values{};
        for (int i = 0; i < 256; ++i) {
            values[static_cast<size_t>(i)] =
                srgbToLinear(static_cast<float>(i) / 255.0f);
        }
        return values;
    }();
    return lut;
}

struct ViewBasis {
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 dir{0.0f, 0.0f, 1.0f}; // tree -> camera
};

ViewBasis viewBasis(uint32_t column, uint32_t row) {
    ViewBasis b{};
    const float theta = static_cast<float>(column) *
                        (kTwoPi / static_cast<float>(LayerImpostor::kAtlasColumns));
    const float pitch = LayerImpostor::kRowPitchRadians[
        std::min<uint32_t>(row, LayerImpostor::kAtlasRows - 1u)];
    const float cp = std::cos(pitch);
    b.dir = glm::vec3(std::cos(theta) * cp, std::sin(pitch), std::sin(theta) * cp);
    b.dir = safeNormalize(b.dir, glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 forward = -b.dir;
    b.right = safeNormalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)),
                            glm::vec3(1.0f, 0.0f, 0.0f));
    b.up = glm::cross(b.right, forward);
    return b;
}

// Orthographic projection of one atlas cell. `center` is the tree bounds
// midpoint in canonical space, so every cell shares the same framing.
struct Projector {
    glm::vec3 center;
    ViewBasis basis;
    float pxPerUnit = 1.0f;
    float halfTile = 0.0f;

    void operator()(const glm::vec3& p, float& px, float& py, float& pz) const {
        const glm::vec3 d = p - center;
        px = halfTile + glm::dot(d, basis.right) * pxPerUnit;
        py = halfTile - glm::dot(d, basis.up) * pxPerUnit;
        pz = glm::dot(d, basis.dir);
    }
};

// ── Leaf atlas ──────────────────────────────────────────────────────────────
// The colour atlas is 2048x1024 with 4x2 cells of 512 px; cells 0-5 are
// populated. The bake consumes the colour, tangent-space normal and params
// maps: the cluster canopy supplies the macro normal, the leaf normal map adds
// the leaf-scale orientation, and params supplies alpha/opacity and leaf AO.
struct LeafAtlas {
    struct Cell {
        int x = 0;
        int y = 0;
        int w = 0;
        int h = 0;
        float u0 = 0.0f;
        float v0 = 0.0f;
        float u1 = 1.0f;
        float v1 = 1.0f;
        bool populated = false;
    };

    int width = 0;
    int height = 0;
    std::vector<uint8_t> color;
    std::vector<uint8_t> normal;
    std::vector<uint8_t> params;
    std::array<Cell, 8> cells{};
    bool ready = false;
};

void computeLeafCellBounds(LeafAtlas& atlas) {
    const int cw = atlas.width / 4;
    const int ch = atlas.height / 2;
    if (cw <= 0 || ch <= 0) return;
    for (size_t cellIndex = 0; cellIndex < atlas.cells.size(); ++cellIndex) {
        LeafAtlas::Cell& cell = atlas.cells[cellIndex];
        cell.x = static_cast<int>(cellIndex % 4u) * cw;
        cell.y = static_cast<int>(cellIndex / 4u) * ch;
        cell.w = cw;
        cell.h = ch;
        int minX = cw, minY = ch, maxX = -1, maxY = -1;
        for (int y = 0; y < ch; ++y) {
            for (int x = 0; x < cw; ++x) {
                const size_t i = (static_cast<size_t>(cell.y + y) * atlas.width +
                                  static_cast<size_t>(cell.x + x)) * 4u;
                if (atlas.color[i + 3u] < 16u) continue;
                minX = std::min(minX, x);
                minY = std::min(minY, y);
                maxX = std::max(maxX, x);
                maxY = std::max(maxY, y);
            }
        }
        if (maxX < minX || maxY < minY) continue;
        // Keep a one-texel margin so bilinear taps never read empty padding.
        minX = std::max(0, minX - 1);
        minY = std::max(0, minY - 1);
        maxX = std::min(cw - 1, maxX + 1);
        maxY = std::min(ch - 1, maxY + 1);
        cell.u0 = static_cast<float>(cell.x + minX) / static_cast<float>(atlas.width);
        cell.v0 = static_cast<float>(cell.y + minY) / static_cast<float>(atlas.height);
        cell.u1 = static_cast<float>(cell.x + maxX + 1) /
                  static_cast<float>(atlas.width);
        cell.v1 = static_cast<float>(cell.y + maxY + 1) /
                  static_cast<float>(atlas.height);
        cell.populated = true;
    }
}

bool loadLeafImage(const char* path, int& width, int& height,
                   std::vector<uint8_t>& out) {
    int channels = 0;
    stbi_uc* pixels = stbi_load(path, &width, &height, &channels, STBI_rgb_alpha);
    if (!pixels) return false;
    out.assign(pixels, pixels + static_cast<size_t>(width) * height * 4u);
    stbi_image_free(pixels);
    return true;
}

const LeafAtlas& leafAtlas() {
    static LeafAtlas atlas;
    static std::once_flag once;
    std::call_once(once, [] {
        if (!loadLeafImage(kLeafColorPath, atlas.width, atlas.height, atlas.color)) {
            std::cerr << "[treeimpostor] leaf atlas unavailable (" << kLeafColorPath
                      << "); falling back to plain foliage volumes\n";
            return;
        }
        int normalWidth = 0, normalHeight = 0;
        if (!loadLeafImage(kLeafNormalPath, normalWidth, normalHeight, atlas.normal) ||
            normalWidth != atlas.width || normalHeight != atlas.height) {
            atlas.normal.clear();
        }
        int paramsWidth = 0, paramsHeight = 0;
        if (!loadLeafImage(kLeafParamsPath, paramsWidth, paramsHeight, atlas.params) ||
            paramsWidth != atlas.width || paramsHeight != atlas.height) {
            atlas.params.clear();
        }
        computeLeafCellBounds(atlas);
        atlas.ready = true;
    });
    return atlas;
}

void sampleBilinear(const std::vector<uint8_t>& image, int width, int height,
                    float px, float py, float out[4]) {
    if (image.empty() || width <= 0 || height <= 0) {
        out[0] = out[1] = out[2] = out[3] = 0.0f;
        return;
    }
    px = glm::clamp(px, 0.0f, static_cast<float>(width - 1));
    py = glm::clamp(py, 0.0f, static_cast<float>(height - 1));
    const int x0 = static_cast<int>(px);
    const int y0 = static_cast<int>(py);
    const int x1 = std::min(x0 + 1, width - 1);
    const int y1 = std::min(y0 + 1, height - 1);
    const float fx = px - static_cast<float>(x0);
    const float fy = py - static_cast<float>(y0);
    const size_t i00 = (static_cast<size_t>(y0) * width + x0) * 4u;
    const size_t i10 = (static_cast<size_t>(y0) * width + x1) * 4u;
    const size_t i01 = (static_cast<size_t>(y1) * width + x0) * 4u;
    const size_t i11 = (static_cast<size_t>(y1) * width + x1) * 4u;
    for (int c = 0; c < 4; ++c) {
        const float top = glm::mix(static_cast<float>(image[i00 + c]),
                                   static_cast<float>(image[i10 + c]), fx);
        const float bottom = glm::mix(static_cast<float>(image[i01 + c]),
                                      static_cast<float>(image[i11 + c]), fx);
        out[c] = glm::mix(top, bottom, fy) / 255.0f;
    }
}

struct LeafSample {
    glm::vec3 color{0.0f}; // linear albedo
    glm::vec3 normal{0.0f, 0.0f, 1.0f}; // tangent-space leaf normal
    float alpha = 0.0f;
    float ao = 1.0f;
};

LeafSample sampleLeaf(const LeafAtlas& atlas, int cellIndex, float u, float v) {
    LeafSample s;
    if (!atlas.ready || cellIndex < 0 ||
        cellIndex >= static_cast<int>(atlas.cells.size())) {
        return s;
    }
    const LeafAtlas::Cell& cell = atlas.cells[static_cast<size_t>(cellIndex)];
    if (!cell.populated) return s;

    const float ix = glm::clamp(u, 0.0f, 1.0f);
    const float iy = glm::clamp(v, 0.0f, 1.0f);
    const float px = (cell.u0 + ix * (cell.u1 - cell.u0)) * atlas.width - 0.5f;
    const float py = (cell.v0 + iy * (cell.v1 - cell.v0)) * atlas.height - 0.5f;

    float rgba[4];
    sampleBilinear(atlas.color, atlas.width, atlas.height, px, py, rgba);
    const std::array<float, 256>& linear = srgbToLinearLut();
    auto lutIndex = [](float value) {
        return static_cast<size_t>(glm::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
    };
    s.color = glm::vec3(linear[lutIndex(rgba[0])], linear[lutIndex(rgba[1])],
                        linear[lutIndex(rgba[2])]);
    s.alpha = rgba[3];
    if (!atlas.params.empty()) {
        sampleBilinear(atlas.params, atlas.width, atlas.height, px, py, rgba);
        s.ao = glm::clamp(rgba[0], 0.35f, 1.0f);
        // B = opacity: fold it into the card coverage. Empty atlas texels stay
        // transparent because the colour alpha is already zero there.
        s.alpha *= glm::clamp(rgba[2], 0.0f, 1.0f);
    }
    if (!atlas.normal.empty()) {
        sampleBilinear(atlas.normal, atlas.width, atlas.height, px, py, rgba);
        s.normal = glm::vec3(rgba[0] * 2.0f - 1.0f,
                             rgba[1] * 2.0f - 1.0f,
                             glm::max(rgba[2] * 2.0f - 1.0f, 0.15f));
        s.normal = safeNormalize(s.normal, glm::vec3(0.0f, 0.0f, 1.0f));
    }
    return s;
}

int baseLeafCell(treebiome::Family family) {
    // The near leaf cards pick the atlas pair from the tree family
    // (Cork 0/1, Eucalyptus 2/3, Pine 4/5); the impostor must use the same
    // pair, not the foliage shape, because eucalyptus overrides its shape to
    // Elliptic and would otherwise bake cork leaves.
    return std::clamp(static_cast<int>(family), 0,
                      static_cast<int>(treebiome::Family::Count) - 1) * 2;
}

// ── Cell rasterizers (operate at the configured supersample scale) ──────────
// Per-texel surface data captured by the bake. The raw cell holds linear albedo
// and binary coverage (RGB + A); `downsampleColor` converts it to the
// premultiplied form the atlas stores. The other buffers hold the
// view-independent inputs the runtime needs to re-light the billboard with the
// live sun.
struct RasterCell {
    int tile = 0;
    std::vector<uint8_t> color;
    std::vector<float> depth;
    std::vector<glm::vec3> normal;
    std::vector<float> ao;
    std::vector<uint8_t> leaf;

    void reset(int tileSize) {
        tile = tileSize;
        const size_t count = static_cast<size_t>(tile) * tile;
        color.assign(count * 4u, 0u);
        depth.assign(count, -std::numeric_limits<float>::max());
        normal.assign(count, glm::vec3(0.0f, 1.0f, 0.0f));
        ao.assign(count, 1.0f);
        leaf.assign(count, 0u);
    }
};

uint8_t quantizeByte(float value) {
    return static_cast<uint8_t>(glm::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

// Depth-tested write shared by every primitive so colour, normal, AO and the
// leaf mask always describe the same visible surface.
void writeTexel(RasterCell& cell, size_t index, float z,
                const glm::vec3& albedo, const glm::vec3& normal, float ao,
                bool leaf) {
    if (z <= cell.depth[index]) return;
    cell.depth[index] = z;
    cell.color[index * 4u + 0u] = quantizeByte(albedo.r);
    cell.color[index * 4u + 1u] = quantizeByte(albedo.g);
    cell.color[index * 4u + 2u] = quantizeByte(albedo.b);
    cell.color[index * 4u + 3u] = 255u;
    cell.normal[index] = safeNormalize(normal, glm::vec3(0.0f, 1.0f, 0.0f));
    cell.ao[index] = glm::clamp(ao, 0.0f, 1.0f);
    cell.leaf[index] = leaf ? 255u : 0u;
}

// Front face of an ellipsoid centred on the projection origin. Only used for
// the tiny cap of a degenerate branch segment.
void drawEllipsoidCap(RasterCell& cell, float cx, float cy, float cz,
                      float rx, float ry, float rz, const ViewBasis& basis,
                      const glm::vec3& color) {
    if (rx < 0.4f) rx = 0.4f;
    if (ry < 0.4f) ry = 0.4f;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - rx)));
    const int x1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(cx + rx)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - ry)));
    const int y1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(cy + ry)));
    const float invRx = 1.0f / rx;
    const float invRy = 1.0f / ry;
    for (int y = y0; y <= y1; ++y) {
        const float ny = (static_cast<float>(y) + 0.5f - cy) * invRy;
        for (int x = x0; x <= x1; ++x) {
            const float nx = (static_cast<float>(x) + 0.5f - cx) * invRx;
            const float r2 = nx * nx + ny * ny;
            if (r2 > 1.0f) continue;
            const float nz = std::sqrt(std::max(0.0f, 1.0f - r2));
            const glm::vec3 normal = safeNormalize(
                basis.right * nx + basis.up * ny + basis.dir * nz, basis.dir);
            const size_t index = static_cast<size_t>(y) * cell.tile +
                                 static_cast<size_t>(x);
            writeTexel(cell, index, cz + rz * nz, color, normal, 1.0f, false);
        }
    }
}

// Canopy normal at a screen pixel: the visible front of the projected cluster
// ellipsoid. Unlike the card normal (deliberately turned toward the bake
// camera so the thin cards never vanish), this is view-independent in tree
// space, so the runtime can rotate it by the instance yaw and light it with
// the live sun.
struct CanopyFrame {
    float cx = 0.0f;
    float cy = 0.0f;
    float invRx = 1.0f;
    float invRy = 1.0f;
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 dir{0.0f, 0.0f, 1.0f};

    glm::vec3 normalAt(float x, float y) const {
        const float nx = (x + 0.5f - cx) * invRx;
        const float ny = -(y + 0.5f - cy) * invRy;
        const float r2 = nx * nx + ny * ny;
        const float nz = std::sqrt(std::max(0.0f, 1.0f - r2));
        return safeNormalize(right * nx + up * ny + dir * nz, dir);
    }
};

void drawLeafCard(RasterCell& cell, const Projector& project,
                  const LeafAtlas& atlas, int leafCell, const glm::vec3& center,
                  const glm::vec3& axisU, const glm::vec3& axisV,
                  const glm::vec3& tint, const CanopyFrame& canopy) {
    float p00x, p00y, p00z;
    float p10x, p10y, p10z;
    float p01x, p01y, p01z;
    float p11x, p11y, p11z;
    project(center - axisU - axisV, p00x, p00y, p00z);
    project(center + axisU - axisV, p10x, p10y, p10z);
    project(center - axisU + axisV, p01x, p01y, p01z);
    project(center + axisU + axisV, p11x, p11y, p11z);

    const glm::vec2 du(p10x - p00x, p10y - p00y);
    const glm::vec2 dv(p01x - p00x, p01y - p00y);
    const float det = du.x * dv.y - du.y * dv.x;
    if (std::abs(det) < 1e-4f) return;

    const float minX = std::min({p00x, p10x, p01x, p11x});
    const float maxX = std::max({p00x, p10x, p01x, p11x});
    const float minY = std::min({p00y, p10y, p01y, p11y});
    const float maxY = std::max({p00y, p10y, p01y, p11y});
    const int x0 = std::max(0, static_cast<int>(std::floor(minX)));
    const int x1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(maxX)));
    const int y0 = std::max(0, static_cast<int>(std::floor(minY)));
    const int y1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(maxY)));
    if (x1 < x0 || y1 < y0) return;

    // Leaf-scale tangent frame. The canopy normal supplies the macro
    // orientation; the card's own U/V axes keep the leaf normal map's detail
    // view-independent (never built from the bake camera's basis).
    const glm::vec3 cardU = safeNormalize(axisU, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::vec3 cardV = safeNormalize(axisV, glm::vec3(0.0f, 1.0f, 0.0f));

    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 p(static_cast<float>(x) + 0.5f,
                              static_cast<float>(y) + 0.5f);
            const glm::vec2 d = p - glm::vec2(p00x, p00y);
            const float u = (d.x * dv.y - d.y * dv.x) / det;
            const float v = (du.x * d.y - du.y * d.x) / det;
            if (u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f) continue;

            const LeafSample leaf = sampleLeaf(atlas, leafCell, u, v);
            if (leaf.alpha < 0.28f) continue;

            // Unlit albedo: the card-path tint already carries the family,
            // settings and per-card shade, exactly like the near leaf cards.
            const glm::vec3 albedo = glm::clamp(
                leaf.color * tint, glm::vec3(0.0f), glm::vec3(1.0f));
            const glm::vec3 canopyNormal = canopy.normalAt(
                static_cast<float>(x), static_cast<float>(y));
            glm::vec3 tangent = cardU - canopyNormal *
                                         glm::dot(cardU, canopyNormal);
            if (glm::dot(tangent, tangent) < 1e-5f) {
                tangent = glm::cross(canopyNormal, cardV);
            }
            tangent = safeNormalize(tangent, glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 bitangent = safeNormalize(
                glm::cross(canopyNormal, tangent), cardV);
            const glm::vec3 normal = safeNormalize(
                tangent * leaf.normal.x + bitangent * leaf.normal.y +
                    canopyNormal * leaf.normal.z,
                canopyNormal);
            const size_t index = static_cast<size_t>(y) * cell.tile +
                                 static_cast<size_t>(x);
            const float z = p00z + u * (p10z - p00z) + v * (p01z - p00z);
            writeTexel(cell, index, z, albedo, normal, leaf.ao, true);
        }
    }
}

void drawBranch(RasterCell& cell, const glm::vec2& a, const glm::vec2& b,
                float za, float zb, float ra, float rb,
                const glm::vec3& color, const ViewBasis& basis,
                float pxPerUnit) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    const float maxR = std::max({ra, rb, 0.65f});
    if (len2 < 1e-6f) {
        // A degenerate segment still gets a small cap.
        drawEllipsoidCap(cell, a.x, a.y, 0.5f * (za + zb),
                         maxR, maxR, maxR * 0.3f, basis, color);
        return;
    }
    const int x0 = std::max(0, static_cast<int>(std::floor(std::min(a.x, b.x) - maxR)));
    const int x1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(std::max(a.x, b.x) + maxR)));
    const int y0 = std::max(0, static_cast<int>(std::floor(std::min(a.y, b.y) - maxR)));
    const int y1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(std::max(a.y, b.y) + maxR)));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 p(static_cast<float>(x) + 0.5f,
                              static_cast<float>(y) + 0.5f);
            float t = glm::dot(p - a, ab) / len2;
            t = glm::clamp(t, 0.0f, 1.0f);
            const float r = glm::mix(ra, rb, t);
            if (r < 0.4f) continue;
            const glm::vec2 delta = p - (a + ab * t);
            const float d2 = glm::dot(delta, delta);
            const float r2 = r * r;
            if (d2 > r2) continue;
            const float lateral = std::sqrt(std::max(0.0f, r2 - d2)) / r;
            // Cylinder normal in the (right, up, view) frame. Pixel +Y points
            // down while basis.up points world up, so the vertical component
            // is negated. The view component is the lateral distance from the
            // centerline, which is what made the old screen-space shading dark
            // on the sun-facing side.
            const glm::vec2 normal2 = delta * glm::inversesqrt(std::max(d2, 1e-6f));
            const float nz = std::sqrt(std::max(
                0.0f, 1.0f - glm::dot(normal2, normal2)));
            const glm::vec3 normal = basis.right * normal2.x -
                                     basis.up * normal2.y + basis.dir * nz;
            const float shade = 0.80f + 0.20f * lateral;
            const size_t index = static_cast<size_t>(y) * cell.tile +
                                 static_cast<size_t>(x);
            // Bias the cylinder slightly behind its centerline: leaves own
            // the visible surface, while bare branches outside a foliage
            // cluster still silhouette against the sky.
            const float z = glm::mix(za, zb, t) +
                            (lateral - 0.9f) * (r / std::max(pxPerUnit, 1e-4f));
            writeTexel(cell, index, z, color * shade, normal, 1.0f, false);
        }
    }
}

// Rasterises one triangle of a solid box face. The projection is orthographic,
// so depth is affine in screen space and the barycentric interpolation is exact.
void rasterizeSolidTriangle(RasterCell& cell,
                            const glm::vec2& p0, float z0,
                            const glm::vec2& p1, float z1,
                            const glm::vec2& p2, float z2,
                            const glm::vec3& color, const glm::vec3& normal) {
    const float area = (p1.x - p0.x) * (p2.y - p0.y) -
                       (p1.y - p0.y) * (p2.x - p0.x);
    if (std::abs(area) < 1e-5f) return;
    const float invArea = 1.0f / area;
    const int x0 = std::max(0, static_cast<int>(std::floor(
        std::min({p0.x, p1.x, p2.x}))));
    const int x1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(
        std::max({p0.x, p1.x, p2.x}))));
    const int y0 = std::max(0, static_cast<int>(std::floor(
        std::min({p0.y, p1.y, p2.y}))));
    const int y1 = std::min(cell.tile - 1, static_cast<int>(std::ceil(
        std::max({p0.y, p1.y, p2.y}))));
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 p(static_cast<float>(x) + 0.5f,
                              static_cast<float>(y) + 0.5f);
            const float w0 = ((p1.x - p.x) * (p2.y - p.y) -
                              (p1.y - p.y) * (p2.x - p.x)) * invArea;
            const float w1 = ((p2.x - p.x) * (p0.y - p.y) -
                              (p2.y - p.y) * (p0.x - p.x)) * invArea;
            const float w2 = 1.0f - w0 - w1;
            if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) continue;
            const float z = w0 * z0 + w1 * z1 + w2 * z2;
            const size_t index = static_cast<size_t>(y) * cell.tile +
                                 static_cast<size_t>(x);
            writeTexel(cell, index, z, color, normal, 1.0f, false);
        }
    }
}

// Axis-aligned box in canonical space, rendered as its visible faces with a
// flat face normal. Used by the statue pedestal and the bridge truss/towers.
void drawSolidBox(RasterCell& cell, const Projector& project,
                  const glm::vec3& center, const glm::vec3& half,
                  const glm::vec3& color, const ViewBasis& basis) {
    glm::vec3 corner[8];
    glm::vec2 screen[8];
    float depth[8];
    for (int i = 0; i < 8; ++i) {
        corner[i] = center + glm::vec3((i & 1) ? half.x : -half.x,
                                       (i & 2) ? half.y : -half.y,
                                       (i & 4) ? half.z : -half.z);
        float px, py, pz;
        project(corner[i], px, py, pz);
        screen[i] = glm::vec2(px, py);
        depth[i] = pz;
    }
    static const int kFaces[6][4] = {
        {0, 2, 6, 4}, // -X
        {1, 5, 7, 3}, // +X
        {0, 4, 5, 1}, // -Y
        {2, 3, 7, 6}, // +Y
        {0, 1, 3, 2}, // -Z
        {4, 6, 7, 5}, // +Z
    };
    for (const auto& face : kFaces) {
        const glm::vec3 faceCenter =
            0.25f * (corner[face[0]] + corner[face[1]] +
                     corner[face[2]] + corner[face[3]]);
        const glm::vec3 normal =
            safeNormalize(faceCenter - center, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::dot(normal, basis.dir) <= 0.0f) continue;
        const glm::vec3 shaded = color * (0.86f + 0.14f * std::abs(normal.y));
        rasterizeSolidTriangle(cell, screen[face[0]], depth[face[0]],
                               screen[face[1]], depth[face[1]],
                               screen[face[2]], depth[face[2]],
                               shaded, normal);
        rasterizeSolidTriangle(cell, screen[face[0]], depth[face[0]],
                               screen[face[2]], depth[face[2]],
                               screen[face[3]], depth[face[3]],
                               shaded, normal);
    }
}

// Multiply the baked AO channel by the depth-based self-occlusion of the
// canopy. Separable box average of the covered depth pixels keeps this cheap
// and deterministic.
void applyDepthAmbientOcclusion(RasterCell& cell) {
    constexpr int kRadius = 2;
    const int w = cell.tile;
    const int h = cell.tile;
    std::vector<float> tmp(static_cast<size_t>(w) * h, 0.0f);
    std::vector<uint16_t> count(static_cast<size_t>(w) * h, 0);
    std::vector<uint16_t> countTmp(static_cast<size_t>(w) * h, 0);

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            if (cell.color[i * 4 + 3] == 0) continue;
            float sum = 0.0f;
            int n = 0;
            for (int dx = -kRadius; dx <= kRadius; ++dx) {
                const int sx = x + dx;
                if (sx < 0 || sx >= w) continue;
                const size_t si = static_cast<size_t>(y) * w + sx;
                if (cell.color[si * 4 + 3] == 0) continue;
                sum += cell.depth[si];
                ++n;
            }
            tmp[i] = sum;
            countTmp[i] = static_cast<uint16_t>(n);
        }
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = static_cast<size_t>(y) * w + x;
            if (cell.color[i * 4 + 3] == 0) continue;
            float sum = 0.0f;
            int n = 0;
            for (int dy = -kRadius; dy <= kRadius; ++dy) {
                const int sy = y + dy;
                if (sy < 0 || sy >= h) continue;
                const size_t si = static_cast<size_t>(sy) * w + x;
                if (countTmp[si] == 0) continue;
                sum += tmp[si];
                n += countTmp[si];
            }
            if (n == 0) continue;
            const float average = sum / static_cast<float>(n);
            const float occluded = std::max(0.0f, average - cell.depth[i]);
            const float ao = glm::clamp(1.0f - occluded * 0.9f, 0.52f, 1.0f);
            cell.ao[i] *= ao;
        }
    }
}

// Box-filter the supersampled cell into the colour atlas tile. The output is
// linear albedo premultiplied by coverage so the mip chain and the hardware
// bilinear filter never pull the transparent background into leaf edges.
void downsampleColor(const RasterCell& src, std::vector<uint8_t>& dst,
                     int dstTile) {
    dst.assign(static_cast<size_t>(dstTile) * dstTile * 4u, 0u);
    for (int y = 0; y < dstTile; ++y) {
        // Area-average the exact source footprint so a future supersample
        // factor other than one keeps every source texel.
        const int y0 = y * src.tile / dstTile;
        const int y1 = std::max(y0 + 1, (y + 1) * src.tile / dstTile);
        for (int x = 0; x < dstTile; ++x) {
            const int x0 = x * src.tile / dstTile;
            const int x1 = std::max(x0 + 1, (x + 1) * src.tile / dstTile);
            float sumA = 0.0f, sumR = 0.0f, sumG = 0.0f, sumB = 0.0f;
            int n = 0;
            for (int py = y0; py < y1; ++py) {
                for (int px = x0; px < x1; ++px) {
                    const size_t i = static_cast<size_t>(py) * src.tile + px;
                    const float a = static_cast<float>(src.color[i * 4 + 3]) / 255.0f;
                    sumA += a;
                    sumR += static_cast<float>(src.color[i * 4 + 0]) / 255.0f * a;
                    sumG += static_cast<float>(src.color[i * 4 + 1]) / 255.0f * a;
                    sumB += static_cast<float>(src.color[i * 4 + 2]) / 255.0f * a;
                    ++n;
                }
            }
            const float invN = n > 0 ? 1.0f / static_cast<float>(n) : 0.0f;
            const size_t o = (static_cast<size_t>(y) * dstTile + x) * 4u;
            dst[o + 3u] = quantizeByte(sumA * invN);
            dst[o + 0u] = quantizeByte(sumR * invN);
            dst[o + 1u] = quantizeByte(sumG * invN);
            dst[o + 2u] = quantizeByte(sumB * invN);
        }
    }
}

// Octahedral normal encoding. Two channels hold a unit normal without the
// seam or half-vector ambiguity of a polar map, leaving B for the foliage
// mask and A for AO.
glm::vec2 encodeOctahedral(const glm::vec3& normal) {
    glm::vec3 v = safeNormalize(normal, glm::vec3(0.0f, 1.0f, 0.0f));
    v /= std::abs(v.x) + std::abs(v.y) + std::abs(v.z);
    glm::vec2 p(v.x, v.y);
    if (v.z < 0.0f) {
        const float x = p.x;
        const float y = p.y;
        p.x = (1.0f - std::abs(y)) * (x >= 0.0f ? 1.0f : -1.0f);
        p.y = (1.0f - std::abs(x)) * (y >= 0.0f ? 1.0f : -1.0f);
    }
    return p * 0.5f + 0.5f;
}

// Downsample the view-independent shading inputs. Normals are coverage
// weighted and renormalised before encoding; AO and the leaf mask are
// coverage weighted averages. Empty texels get the view-facing (oct center)
// normal, full leaf coverage and AO 1 so bilinear taps at a silhouette cannot
// darken the neighbouring covered texel.
void downsampleShading(const RasterCell& src, std::vector<uint8_t>& dst,
                       int dstTile) {
    dst.assign(static_cast<size_t>(dstTile) * dstTile * 4u, 0u);
    for (int y = 0; y < dstTile; ++y) {
        const int y0 = y * src.tile / dstTile;
        const int y1 = std::max(y0 + 1, (y + 1) * src.tile / dstTile);
        for (int x = 0; x < dstTile; ++x) {
            const int x0 = x * src.tile / dstTile;
            const int x1 = std::max(x0 + 1, (x + 1) * src.tile / dstTile);
            glm::vec3 normalSum(0.0f);
            float aoSum = 0.0f;
            float maskSum = 0.0f;
            float weight = 0.0f;
            for (int py = y0; py < y1; ++py) {
                for (int px = x0; px < x1; ++px) {
                    const size_t i = static_cast<size_t>(py) * src.tile + px;
                    const float a = static_cast<float>(src.color[i * 4 + 3]) / 255.0f;
                    if (a <= 0.0f) continue;
                    weight += a;
                    normalSum += src.normal[i] * a;
                    aoSum += src.ao[i] * a;
                    maskSum += (src.leaf[i] != 0u ? 1.0f : 0.0f) * a;
                }
            }
            const size_t o = (static_cast<size_t>(y) * dstTile + x) * 4u;
            if (weight <= 0.0f) {
                dst[o + 0u] = 128u;
                dst[o + 1u] = 128u;
                dst[o + 2u] = 255u;
                dst[o + 3u] = 255u;
                continue;
            }
            const float inv = 1.0f / weight;
            const glm::vec2 oct = encodeOctahedral(normalSum);
            dst[o + 0u] = quantizeByte(oct.x);
            dst[o + 1u] = quantizeByte(oct.y);
            dst[o + 2u] = quantizeByte(maskSum * inv);
            dst[o + 3u] = quantizeByte(aoSum * inv);
        }
    }
}

// Box-filter a premultiplied mip level. RGB is already coverage weighted, so
// every channel is averaged with the same weight; copying the old straight
// alpha divisor here would darken every leaf cut-out edge.
std::vector<uint8_t> downsampleMip(const std::vector<uint8_t>& src,
                                   uint32_t srcWidth, uint32_t srcHeight,
                                   uint32_t dstWidth, uint32_t dstHeight) {
    std::vector<uint8_t> dst(static_cast<size_t>(dstWidth) * dstHeight * 4u, 0u);
    for (uint32_t y = 0; y < dstHeight; ++y) {
        // Area-average the exact source footprint. Using ratios instead of a
        // fixed 2x2 tap keeps the odd tail rows/columns (768 -> 384 -> ...
        // -> 3 -> 1) in the result instead of dropping them.
        const uint32_t y0 = y * srcHeight / dstHeight;
        const uint32_t y1 = std::max(y0 + 1u, (y + 1u) * srcHeight / dstHeight);
        for (uint32_t x = 0; x < dstWidth; ++x) {
            const uint32_t x0 = x * srcWidth / dstWidth;
            const uint32_t x1 = std::max(x0 + 1u, (x + 1u) * srcWidth / dstWidth);
            uint32_t sumA = 0, sumR = 0, sumG = 0, sumB = 0, n = 0;
            for (uint32_t py = y0; py < y1 && py < srcHeight; ++py) {
                for (uint32_t px = x0; px < x1 && px < srcWidth; ++px) {
                    const size_t i = (static_cast<size_t>(py) * srcWidth + px) * 4u;
                    sumA += src[i + 3u];
                    sumR += src[i + 0u];
                    sumG += src[i + 1u];
                    sumB += src[i + 2u];
                    ++n;
                }
            }
            if (n == 0u) continue;
            const size_t o = (static_cast<size_t>(y) * dstWidth + x) * 4u;
            dst[o + 3u] = static_cast<uint8_t>((sumA + n / 2u) / n);
            dst[o + 0u] = static_cast<uint8_t>((sumR + n / 2u) / n);
            dst[o + 1u] = static_cast<uint8_t>((sumG + n / 2u) / n);
            dst[o + 2u] = static_cast<uint8_t>((sumB + n / 2u) / n);
        }
    }
    return dst;
}

} // namespace

namespace {

struct ForestCell {
    int ix = 0;
    int iz = 0;
    glm::vec2 xz{0.0f};
    float score = 0.0f;
    // Local OSM woodland coverage in [0,1] (mapped scenes only); the grove
    // weight and the per-tree pick use it to follow the real forest density.
    float density = 0.0f;
    // LandBrush tree-cover potential of this cell's material: 1 on leaf
    // litter, 0.55 on grass/dirt/mud/pebbles, 0.2 on sand, 0 on rock. The
    // grove weight, quota and spacing follow it, so leaf biomes are dense and
    // the other soft biomes sparse.
    float landDensity = 0.0f;
    int material = -1;
};

// Low-frequency forest potential: broad grove regions with smaller clearings
// and a little edge detail. The map is 8 km wide, so the dominant wavelength
// gives patches roughly 200-400 m across instead of one tree per hill. Each
// family passes its own offset so the three grove fields are independent.
float forestNoise(const glm::vec2& xz, const glm::vec2& offset) {
    const glm::vec2 p = xz + offset;
    const float broad = Perlin2D::sample(p * 0.0032f + glm::vec2(3.1f, -8.7f));
    const float mid = Perlin2D::sample(p * 0.0105f + glm::vec2(-11.3f, 5.9f));
    const float fine = Perlin2D::sample(p * 0.0310f + glm::vec2(7.7f, 21.4f));
    return 0.58f * broad + 0.30f * mid + 0.12f * fine;
}

uint32_t nextRandom(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

float random01(uint32_t& state) {
    return static_cast<float>(nextRandom(state) & 0x00ffffffu) / 16777216.0f;
}

} // namespace

FamilyForest findFamilyForest(const HeightMap& heightMap,
                              const BoundingSphere& mapVolume,
                              treebiome::Family family,
                              size_t maxTrees,
                              std::vector<glm::vec2>& occupiedCenters,
                              const ForestMask* forestMask,
                              const MaterialVegetationContext* vegetation,
                              bool fullDensity,
                              const VegetationDensityField* densityField,
                              const LinearFeatureNetwork* linearFeatures,
                              const EcosystemField* ecosystemField,
                              std::vector<glm::vec3>* globalAccepted,
                              const EcologicalRenderSnapshot* ecologicalSnapshot) {
    FamilyForest layout;
    layout.family = family;
    if (maxTrees == 0) return layout;
    if (ecologicalSnapshot != nullptr && ecologicalSnapshot->valid()) {
        // Persistent ecological snapshot placement: consume the stable
        // renderer-facing tree list rather than regenerating from grid noise.
        // The existing nine-layer family/generation assets, heightmap slope/
        // material routing and forest/road gates remain unchanged.
        const auto* snapshot = ecologicalSnapshot;
        const float innerR = std::max(0.0f, mapVolume.radius - 384.0f);
        std::vector<const EcologicalRenderTree*> candidates;
        for (const EcologicalRenderTree& t : snapshot->renderTrees()) {
            if (t.dead || t.treeFamily != static_cast<int>(family)) continue;
            const glm::vec2 offset(t.position.x - mapVolume.center.x,
                                   t.position.y - mapVolume.center.z);
            if (glm::dot(offset, offset) > innerR * innerR) continue;
            if (forestMask != nullptr && !forestMask->empty() &&
                !forestMask->contains(t.position.x, t.position.y))
                continue;
            const HeightFieldColumn column =
                heightMap.sampleColumn(t.position.x, t.position.y);
            if (column.normal.y < 0.72f) continue;
            const glm::vec3 position(t.position.x, column.height,
                                     t.position.y);
            if (!mapVolume.contains(position)) continue;
            const int material =
                landbrush::materialIndex(position, column.normal);
            if (material < 0 || position.y <= 0.5f) continue;
            if (linearFeatures != nullptr && linearFeatures->valid()) {
                const float clearance =
                    linearFeatures->vegetationClearanceAt(position.x,
                                                          position.z);
                if (clearance <= 0.001f) continue;
                const uint32_t h = hashU32(
                    static_cast<uint32_t>(glm::round(t.position.x * 16.0f)) *
                        73856093u ^
                    static_cast<uint32_t>(glm::round(t.position.y * 16.0f)) *
                        19349663u);
                if (static_cast<float>(h & 0x00ffffffu) / 16777216.0f >
                    clearance)
                    continue;
            }
            candidates.push_back(&t);
        }
        if (candidates.size() > maxTrees) {
            std::stable_sort(candidates.begin(), candidates.end(),
                [](const EcologicalRenderTree* a,
                   const EcologicalRenderTree* b) {
                    const uint64_t ha = hashU32(
                        static_cast<uint32_t>(a->organismId) ^
                        static_cast<uint32_t>(a->organismId >> 32u) ^
                        static_cast<uint32_t>(glm::round(a->position.x * 8.0f)) *
                            73856093u ^
                        static_cast<uint32_t>(glm::round(a->position.y * 8.0f)) *
                            19349663u);
                    const uint64_t hb = hashU32(
                        static_cast<uint32_t>(b->organismId) ^
                        static_cast<uint32_t>(b->organismId >> 32u) ^
                        static_cast<uint32_t>(glm::round(b->position.x * 8.0f)) *
                            73856093u ^
                        static_cast<uint32_t>(glm::round(b->position.y * 8.0f)) *
                            19349663u);
                    if (ha != hb) return ha < hb;
                    return a->organismId < b->organismId;
                });
            candidates.resize(maxTrees);
        }
        glm::vec2 centroid(0.0f);
        float centroidHeight = 0.0f;
        float meanScore = 0.0f;
        for (const EcologicalRenderTree* t : candidates) {
            const HeightFieldColumn column =
                heightMap.sampleColumn(t->position.x, t->position.y);
            Spot spot;
            spot.position = glm::vec3(t->position.x, column.height,
                                      t->position.y);
            spot.normal = column.normal;
            spot.material =
                landbrush::materialIndex(spot.position, column.normal);
            const uint64_t h = hashU32(
                static_cast<uint32_t>(t->organismId) ^
                static_cast<uint32_t>(t->organismId >> 32u) ^ 0x9E3779B9u);
            spot.yaw = static_cast<float>(h & 0xffffu) / 65536.0f * kTwoPi;
            spot.scale = std::clamp(t->scale *
                (0.88f + 0.24f * (static_cast<float>((h >> 16u) & 0xffffu) /
                                   65536.0f)), 0.45f, 2.2f);
            spot.generation = std::clamp(t->generation, 0, 2);
            layout.spots.push_back(spot);
            centroid += t->position;
            centroidHeight += column.height;
            meanScore += t->health;
        }
        ForestPatch summary;
        if (!layout.spots.empty()) {
            const float inv = 1.0f / static_cast<float>(layout.spots.size());
            centroid *= inv;
            centroidHeight *= inv;
            meanScore *= inv;
            float radius = 0.0f;
            for (const Spot& spot : layout.spots) {
                const glm::vec2 d(spot.position.x - centroid.x,
                                  spot.position.z - centroid.y);
                radius = std::max(radius, glm::length(d));
            }
            summary.center = centroid;
            summary.centerHeight = centroidHeight;
            summary.radius = radius;
            summary.material = layout.spots.front().material;
            summary.cells = layout.spots.size();
            summary.trees = layout.spots.size();
            summary.meanScore = meanScore;
            layout.patches.push_back(summary);
        }
        return layout;
    }
    const bool environmental =
        densityField != nullptr && densityField->valid();
    const bool ecosystemActive =
        ecosystemField != nullptr && ecosystemField->valid();
    const bool fieldClearance =
        environmental && densityField->hasFeatureClearance();
    const LinearFeatureNetwork* clearanceNetwork =
        (!fieldClearance && linearFeatures != nullptr &&
         linearFeatures->valid())
            ? linearFeatures
            : nullptr;

    constexpr float kMargin = 384.0f;
    // Mapped OSM woodland uses one candidate per 32 m cell; the unmasked
    // procedural grove search keeps the historical 64 m coarse lattice.
    constexpr float kMappedCellSize = 32.0f;
    constexpr float kProceduralCellSize = 64.0f;
    constexpr float kPatchThreshold = 0.10f;
    // Groves may span more of their OSM block and hold more trees: the mapped
    // laurisilva/plantation cover is the placement source, so a solid block
    // should read as a closed stand rather than a few isolated clumps.
    constexpr float kForestCoreRadius = 300.0f;
    constexpr size_t kMaxPatches = 14;
    constexpr size_t kMinPatchCells = 2;
    // Dense mapped groves may grow past the biome default: the OSM cover
    // decides where the forest is thick, so a large laurisilva block gets the
    // 96-tree quota instead of the flat 24 every grove used to share.
    constexpr size_t kMaxTreesPerPatch = 96;
    constexpr float kMinTreeSpacing = 18.0f;
    // Leaf-litter groves use a tighter spacing, so the dense biome reads as a
    // closed stand instead of the same count with wider gaps.
    constexpr float kDenseTreeSpacing = 10.0f;
    constexpr float kFamilySeparation = 460.0f;
    // Woodland-density kernel: coverage is the fraction of mask cells inside a
    // +/- `kDensityRadius` square, so a 600 m window separates a solid forest
    // block from a thin gallery strip. `kDensityBias` scales how strongly the
    // coarse potential follows that density (a cell at 100% cover gains +0.8,
    // one at 0% loses -0.8 around the 0.5 midpoint).
    constexpr float kDensityRadius = 600.0f;
    constexpr float kDensityBias = 1.6f;
    constexpr float kDensityPickRadius = 220.0f;

    // OpenStreetMap woodland is the placement source when a mask is present:
    // the polygon decides where a grove may grow, the slope/land gate only
    // rejects water and cliffs, and the procedural potential is reduced to
    // carving clearings inside it. Without a mask the historical grass-biome
    // gates are used unchanged.
    const treebiome::PlacementProfile profile =
        treebiome::placementProfile(family);
    const bool mappedForest = forestMask != nullptr && !forestMask->empty();
    const bool latticeForest = mappedForest || fullDensity;
    const float cellSize = latticeForest ? kMappedCellSize : kProceduralCellSize;
    // Environmental profiles own the slope suitability (including steep pine/
    // scrub belts); the legacy hard gate is relaxed only when the field is
    // enabled, while the original behavior stays bit-identical when null.
    const float minNormalY = (environmental || ecosystemActive)
        ? 0.72f
        : (mappedForest ? 0.90f : 0.985f);
    const auto profileMinSpacing = [&](int treeFamily,
                                       float fallback) -> float {
        if (!environmental) return fallback;
        const auto& profiles = densityField->profiles();
        const std::size_t count =
            std::min<std::size_t>(profiles.size(), 32u);
        float spacing = fallback;
        for (std::size_t i = 0; i < count; ++i) {
            if (!densityField->profileEnabled(i)) continue;
            const VegetationProfile& vegProfile = profiles[i];
            if (vegProfile.layer != VegetationLayer::Tree &&
                vegProfile.layer != VegetationLayer::SmallTree) {
                continue;
            }
            if (vegProfile.treeFamily != treeFamily) continue;
            spacing = std::min(spacing, vegProfile.minSpacing);
        }
        return std::max(spacing, densityField->config().minimumSpacingMeters);
    };
    const auto ecosystemProfileSpacing = [&](int treeFamily,
                                             float fallback) -> float {
        if (!ecosystemActive) return fallback;
        float spacing = fallback;
        const auto& profiles = ecosystemField->profiles();
        for (std::size_t i = 0;
             i < profiles.size() && i < 32u; ++i) {
            if (!ecosystemField->profileEnabled(i)) continue;
            const EcosystemSpeciesProfile& speciesProfile = profiles[i];
            if (speciesProfile.vegetationLayer != VegetationLayer::Tree &&
                speciesProfile.vegetationLayer != VegetationLayer::SmallTree) {
                continue;
            }
            if (speciesProfile.treeFamily != treeFamily) continue;
            spacing = std::min(spacing, speciesProfile.typicalSpacingMeters);
        }
        return std::max(spacing, 1.0f);
    };
    const float patchThreshold = mappedForest ? -0.25f : kPatchThreshold;
    const auto rejected = [&](float x, float z, float y,
                              const glm::vec3& normal, int material) {
        if (mappedForest && !forestMask->contains(x, z)) return true;
        // Sea and seabed classify as soft sand, which is a valid material
        // index; a coastal forest polygon must not plant trees in water. The
        // unmasked path keeps the slope gate and lets landbrush::treeDensity
        // decide which biomes grow trees (rocks 0, leaves 1).
        return normal.y < minNormalY || material < 0 || y <= 0.5f;
    };
    // Potential bonus of the land biome: leaf litter pulls groves together,
    // rock/volcanic ground stays empty. The masked scenes already follow the
    // OSM cover, so the land bias is gentler there.
    const float landDensityBias = mappedForest ? 0.6f : 1.1f;
    const auto potential = [&](float x, float z, int material) {
        const float noise = forestNoise(glm::vec2(x, z), profile.noiseOffset);
        return mappedForest ? noise
                            : noise + treebiome::materialBias(profile, material);
    };

    const float innerRadius = std::max(0.0f, mapVolume.radius - kMargin);
    const glm::vec2 mapCenterXZ(mapVolume.center.x, mapVolume.center.z);
    const float innerMinX = mapVolume.center.x - innerRadius;
    const float innerMinZ = mapVolume.center.z - innerRadius;
    const float innerMaxX = mapVolume.center.x + innerRadius;
    const float innerMaxZ = mapVolume.center.z + innerRadius;
    if (innerMaxX <= innerMinX || innerMaxZ <= innerMinZ) return layout;

    const int nx = std::max(1, static_cast<int>((innerMaxX - innerMinX) / cellSize));
    const int nz = std::max(1, static_cast<int>((innerMaxZ - innerMinZ) / cellSize));
    const size_t gridSize = static_cast<size_t>(nx) * static_cast<size_t>(nz);

    std::vector<ForestCell> cells;
    cells.reserve(gridSize / 4);
    std::vector<int> gridToCell(gridSize, -1);

    // Coarse pass: find the grass-bearing grove cells. The coarse grid keeps
    // patch discovery cheap; the actual tree positions are jittered afterwards.
    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const float x = innerMinX + (static_cast<float>(ix) + 0.5f) * cellSize;
            const float z = innerMinZ + (static_cast<float>(iz) + 0.5f) * cellSize;
            const glm::vec2 offset(x - mapCenterXZ.x, z - mapCenterXZ.y);
            if (glm::dot(offset, offset) > innerRadius * innerRadius) continue;
            // Rust-free early reject: the mapped mask is a constant-time grid
            // lookup, so it runs before the five raster taps of sampleColumn.
            if (mappedForest && !forestMask->contains(x, z)) continue;
            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            // Reject steep slopes and rock faces; materialIndex already resolves
            // the ground palette for us.
            if (column.normal.y < minNormalY) continue;

            const glm::vec3 position(x, column.height, z);
            if (!mapVolume.contains(position)) continue;
            const int material = landbrush::materialIndex(position, column.normal);
            if (rejected(x, z, column.height, column.normal, material)) continue;
            float roadClearance = 1.0f;
            if (clearanceNetwork != nullptr) {
                roadClearance = clearanceNetwork->vegetationClearanceAt(x, z);
                if (roadClearance <= 0.001f) continue;
            }
            float baseLandDensity = landbrush::treeDensity(material);
            if (vegetation != nullptr && material >= 0) {
                const VegetationSample veg =
                    vegetation->sampleAt(static_cast<uint32_t>(material), position,
                                         column.normal);
                baseLandDensity = veg.density.w;
            }
            if (ecosystemActive && !environmental)
                baseLandDensity = std::max(baseLandDensity, 0.35f);
            if (clearanceNetwork != nullptr)
                baseLandDensity *= roadClearance;
            float landDensity = baseLandDensity;
            float environmentalDensity = 1.0f;
            if (environmental) {
                VegetationDensitySample densitySample;
                if (!densityField->sampleTreeFamilyMaximum(
                        x, z, static_cast<int>(family), densitySample) ||
                    !densitySample.valid || !densitySample.enabled ||
                    densitySample.density <= 0.001f) {
                    continue;
                }
                environmentalDensity =
                    std::clamp(densitySample.density, 0.0f, 1.0f);
            }
            if (ecosystemActive) {
                EcosystemSpeciesSample ecoSample;
                if (!ecosystemField->sampleTreeFamily(
                        x, z, static_cast<int>(family), ecoSample) ||
                    !ecoSample.valid) {
                    continue;
                }
                const float ecoDensity = environmental
                    ? std::clamp(ecoSample.placementMultiplier, 0.0f, 1.0f)
                    : std::clamp(ecoSample.density, 0.0f, 1.0f);
                if (ecoDensity <= 0.001f) continue;
                environmentalDensity *= ecoDensity;
            }
            if (environmental || ecosystemActive)
                landDensity = baseLandDensity * environmentalDensity;
            if (!mappedForest && landDensity <= 0.0f) continue;

            float score = potential(x, z, material);
            // The coarse score shapes legacy grove candidates. In
            // environmental/ecosystem mode the density field owns
            // thinning/thresholds, so use the base material density here
            // instead of subtracting a low multiplier and rejecting every cell.
            score += landDensityBias *
                     ((environmental || ecosystemActive ? baseLandDensity
                                                        : landDensity) - 0.45f);
            if (environmental || ecosystemActive) {
                score += 0.35f * (environmentalDensity - 0.5f);
            }
            float density = 0.0f;
            if (mappedForest) {
                density = forestMask->coverage(x, z, kDensityRadius);
                score += kDensityBias * (density - 0.5f);
            }
            if (!((environmental || ecosystemActive) && latticeForest) &&
                score < patchThreshold) {
                continue;
            }

            const int cellIndex = static_cast<int>(cells.size());
            cells.push_back(ForestCell{ix, iz, glm::vec2(x, z), score, density,
                                       landDensity, material});
            gridToCell[static_cast<size_t>(iz) * nx + ix] = cellIndex;
        }
    }

    if (cells.empty()) return layout;

    // ── Full-density scatter (mapped woodland) ──────────────────────────
    // A mask says exactly where the forest is, and the app-global Main map
    // opts into the same lattice through `fullDensity`: place one candidate per
    // 32 m cell instead of running the grove search. The three family passes
    // split the cells with a deterministic hash, so together they cover every
    // eligible cell exactly once and the forest reads as a uniform stand
    // instead of a few clumps. The budget (treesPerFamily) still caps each
    // pass; candidates are visited in hash order so a capped budget spreads
    // over the whole region rather than filling the grid row by row.
    if (latticeForest) {
        std::vector<size_t> order(cells.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        const auto cellKey = [&](size_t index) {
            const ForestCell& cell = cells[index];
            return hashU32(static_cast<uint32_t>(cell.ix) * 73856093u ^
                           static_cast<uint32_t>(cell.iz) * 19349663u);
        };
        std::stable_sort(order.begin(), order.end(),
                         [&](size_t a, size_t b) { return cellKey(a) < cellKey(b); });

        const size_t familyCount = static_cast<size_t>(treebiome::kFamilyCount);
        layout.spots.reserve(maxTrees);
        for (size_t index : order) {
            if (layout.spots.size() >= maxTrees) break;
            const uint32_t key = cellKey(index);
            // Family slot: each cell belongs to exactly one family pass.
            if (familyCount > 1 && (key % familyCount) !=
                    static_cast<uint32_t>(family)) {
                continue;
            }
            const ForestCell& cell = cells[index];
            uint32_t rng = key | 1u;
            // Scatter inside the cell: the jitter keeps the 32 m lattice from
            // reading as a grid while the density stays uniform.
            const float x = cell.xz.x + (random01(rng) - 0.5f) * cellSize;
            const float z = cell.xz.y + (random01(rng) - 0.5f) * cellSize;
            // The unmasked Main/Open World lattice uses only the material and
            // slope gates; mapped scenes still test the OSM mask after jitter.
            if (mappedForest && !forestMask->contains(x, z)) continue;
            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            if (column.normal.y < minNormalY) continue;
            const glm::vec3 position(x, column.height, z);
            if (!mapVolume.contains(position)) continue;
            const int material = landbrush::materialIndex(position, column.normal);
            if (rejected(x, z, column.height, column.normal, material)) continue;

            if (clearanceNetwork != nullptr) {
                const float clearance =
                    clearanceNetwork->vegetationClearanceAt(x, z);
                if (clearance <= 0.001f) continue;
                const uint32_t clearanceHash = hashU32(key ^ 0x5bd1e995u);
                const float gate =
                    static_cast<float>(clearanceHash & 0x00ffffffu) /
                    16777216.0f;
                if (gate > clearance) continue;
            }

            float combinedDensity = 1.0f;
            const VegetationProfile* vegProfile = nullptr;
            if (environmental) {
                VegetationDensitySample densitySample;
                if (!densityField->sampleTreeFamilyMaximum(
                        x, z, static_cast<int>(family), densitySample) ||
                    !densitySample.valid || !densitySample.enabled) {
                    continue;
                }
                combinedDensity *= std::clamp(densitySample.density, 0.0f, 1.0f);
                vegProfile = densityField->profileAt(
                    static_cast<std::size_t>(densitySample.profileIndex));
            }
            EcosystemSpeciesSample ecoSample;
            const EcosystemSpeciesProfile* ecoProfile = nullptr;
            if (ecosystemActive) {
                if (!ecosystemField->sampleTreeFamily(
                        x, z, static_cast<int>(family), ecoSample) ||
                    !ecoSample.valid) {
                    continue;
                }
                const float ecoDensity = environmental
                    ? std::clamp(ecoSample.placementMultiplier, 0.0f, 1.0f)
                    : std::clamp(ecoSample.density, 0.0f, 1.0f);
                if (ecoDensity <= 0.001f) continue;
                combinedDensity *= ecoDensity;
                ecoProfile = ecosystemField->profileAt(ecoSample.speciesIndex);
            }
            int ecoGeneration = -1;
            float ecoScale = 1.0f;
            if (environmental || ecosystemActive) {
                if (combinedDensity <= 0.001f) continue;
                // Deterministic world-cell occupancy: the same candidate is
                // accepted or rejected independently of iteration order.
                const uint32_t gateHash = hashU32(key ^ 0x27d4eb2fu);
                const float gate =
                    static_cast<float>(gateHash & 0x00ffffffu) / 16777216.0f;
                if (gate > combinedDensity) continue;
                float spacing = 0.0f;
                if (environmental) {
                    spacing = std::max(
                        densityField->config().minimumSpacingMeters,
                        vegProfile != nullptr
                            ? vegProfile->minSpacing
                            : profileMinSpacing(static_cast<int>(family),
                                                kMinTreeSpacing));
                } else {
                    spacing = ecosystemProfileSpacing(static_cast<int>(family),
                                                      kMinTreeSpacing);
                }
                if (ecosystemActive) {
                    spacing = std::max(
                        spacing,
                        ecosystemProfileSpacing(static_cast<int>(family),
                                                spacing));
                }
                if (spacing > 0.0f && globalAccepted != nullptr) {
                    bool tooClose = false;
                    for (const glm::vec3& other : *globalAccepted) {
                        const glm::vec2 delta(other.x - x, other.z - z);
                        if (glm::dot(delta, delta) < spacing * spacing) {
                            tooClose = true;
                            break;
                        }
                    }
                    if (tooClose) continue;
                }
                // Also respect the deterministic material/forest gate when
                // a material context is supplied.
                if (vegetation != nullptr && material >= 0) {
                    const VegetationSample veg = vegetation->sampleAt(
                        static_cast<uint32_t>(material), position,
                        column.normal);
                    if (veg.forest != nullptr) {
                        if (!vegetation->treeCandidateAccepted(position,
                                                               *veg.forest))
                            continue;
                        if (column.normal.y < veg.forest->minNormalY ||
                            position.y > veg.forest->maxHeight)
                            continue;
                    }
                }
                if (ecosystemActive) {
                    ecoGeneration = ecoSample.recommendedGeneration;
                    ecoScale = ecoSample.scaleMultiplier;
                    if (ecoProfile != nullptr && ecoProfile->ageVariation > 0.01f) {
                        const uint32_t ageHash = hashU32(key ^ 0x9E3779B9u);
                        if ((ageHash & 3u) == 0u && ecoGeneration > 0)
                            --ecoGeneration;
                        else if ((ageHash & 3u) == 3u &&
                                 ecoGeneration < 2 &&
                                 ecoProfile->ageVariation > 0.35f)
                            ++ecoGeneration;
                    }
                }
                if (globalAccepted != nullptr)
                    globalAccepted->push_back(position);
            }

            Spot spot;
            spot.position = position;
            spot.normal = column.normal;
            spot.material = material;
            spot.yaw = random01(rng) * kTwoPi;
            spot.scale = 0.8f + 0.4f * random01(rng);
            spot.generation = static_cast<int>(
                (layout.spots.size() + key) % treebiome::kGenerations);
            if (ecosystemActive) {
                if (ecoGeneration >= 0)
                    spot.generation = std::clamp(ecoGeneration, 0, 2);
                spot.scale = std::clamp(spot.scale * ecoScale, 0.45f, 2.2f);
            }
            layout.spots.push_back(spot);
        }

        ForestPatch summary;
        summary.cells = cells.size();
        summary.trees = layout.spots.size();
        std::cout << "\t" << treebiome::familyName(family)
                  << " 32 m lattice: eligible cells=" << cells.size()
                  << ", trees=" << layout.spots.size() << std::endl;
        if (!layout.spots.empty()) {
            glm::vec2 centroid(0.0f);
            for (const Spot& spot : layout.spots) centroid += glm::vec2(spot.position.x, spot.position.z);
            centroid /= static_cast<float>(layout.spots.size());
            summary.center = centroid;
            summary.centerHeight = heightMap.sampleColumn(centroid.x, centroid.y).height;
            float radius = 0.0f;
            for (const Spot& spot : layout.spots) {
                radius = std::max(radius, glm::distance(glm::vec2(spot.position.x, spot.position.z), centroid));
            }
            summary.radius = radius;
        }
        layout.patches.push_back(summary);
        return layout;
    }

    // Flood-fill the accepted cells into cohesive patches. Eight-neighbour
    // connectivity keeps diagonal grove rims attached instead of splitting a
    // single forest into chessboard fragments.
    struct PatchCandidate {
        std::vector<size_t> cellIndices;
        std::vector<size_t> coreCellIndices;
        glm::vec2 center{0.0f};
        float radius = 0.0f;
        float coreRadius = 0.0f;
        int material = -1;
        float meanScore = 0.0f;
        float meanDensity = 0.0f;
        float meanLandDensity = 0.0f;
        float weight = 0.0f;
    };

    std::vector<uint8_t> visited(gridSize, 0);
    std::vector<PatchCandidate> candidates;
    std::vector<glm::ivec2> queue;
    queue.reserve(gridSize / 4);

    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const size_t start = static_cast<size_t>(iz) * nx + ix;
            if (visited[start] || gridToCell[start] < 0) continue;

            PatchCandidate patch;
            visited[start] = 1;
            queue.clear();
            queue.push_back(glm::ivec2(ix, iz));
            size_t cursor = 0;
            while (cursor < queue.size()) {
                const glm::ivec2 q = queue[cursor++];
                patch.cellIndices.push_back(
                    static_cast<size_t>(gridToCell[static_cast<size_t>(q.y) * nx + q.x]));
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (dx == 0 && dz == 0) continue;
                        const int nix = q.x + dx;
                        const int niz = q.y + dz;
                        if (nix < 0 || niz < 0 || nix >= nx || niz >= nz) continue;
                        const size_t nid = static_cast<size_t>(niz) * nx + nix;
                        if (visited[nid] || gridToCell[nid] < 0) continue;
                        visited[nid] = 1;
                        queue.push_back(glm::ivec2(nix, niz));
                    }
                }
            }
            if (patch.cellIndices.size() < kMinPatchCells) continue;

            // Centroid, radius, dominant material and mean potential.
            glm::vec2 centroid(0.0f);
            float scoreSum = 0.0f;
            float densitySum = 0.0f;
            float landDensitySum = 0.0f;
            int materialCounts[256] = {};
            for (size_t idx : patch.cellIndices) {
                const ForestCell& cell = cells[idx];
                centroid += cell.xz;
                scoreSum += cell.score;
                densitySum += cell.density;
                landDensitySum += cell.landDensity;
                if (cell.material >= 0 && cell.material < 256)
                    ++materialCounts[cell.material];
            }
            const float inv = 1.0f / static_cast<float>(patch.cellIndices.size());
            patch.center = centroid * inv;
            patch.meanScore = scoreSum * inv;
            patch.meanDensity = densitySum * inv;
            patch.meanLandDensity = landDensitySum * inv;
            patch.material =
                static_cast<int>(std::max_element(std::begin(materialCounts),
                                                  std::end(materialCounts)) -
                                 std::begin(materialCounts));
            {
                // Anchor every grove on its densest cell instead of the
                // component centroid: a forest component can span kilometres,
                // so a centroid core either has no cells inside 220 m (and
                // used to fall back to the whole block, smearing the quota) or
                // picks a clearing. Mapped scenes use the OSM cover, unmasked
                // scenes the leaf-litter preference of the land brush.
                size_t seed = patch.cellIndices.front();
                const auto seedValue = [&](size_t idx) {
                    return mappedForest ? cells[idx].density
                                        : cells[idx].landDensity;
                };
                for (size_t idx : patch.cellIndices) {
                    if (seedValue(idx) > seedValue(seed)) seed = idx;
                }
                patch.center = cells[seed].xz;
                patch.radius = 0.0f;
                for (size_t idx : patch.cellIndices) {
                    patch.radius = std::max(
                        patch.radius, glm::distance(patch.center, cells[idx].xz));
                }
                patch.radius += cellSize * 0.75f;
                patch.coreRadius = std::min(patch.radius, kForestCoreRadius);
                patch.coreCellIndices.reserve(patch.cellIndices.size());
                for (size_t idx : patch.cellIndices) {
                    if (glm::distance(patch.center, cells[idx].xz) <=
                        patch.coreRadius) {
                        patch.coreCellIndices.push_back(idx);
                    }
                }
                if (patch.coreCellIndices.size() < kMinPatchCells) {
                    std::vector<size_t> nearest = patch.cellIndices;
                    std::partial_sort(
                        nearest.begin(),
                        nearest.begin() + static_cast<std::ptrdiff_t>(kMinPatchCells),
                        nearest.end(), [&](size_t a, size_t b) {
                            return glm::distance(patch.center, cells[a].xz) <
                                   glm::distance(patch.center, cells[b].xz);
                        });
                    patch.coreCellIndices.assign(
                        nearest.begin(),
                        nearest.begin() + static_cast<std::ptrdiff_t>(kMinPatchCells));
                }
            }

            // Bigger, denser, stronger-potential groves are selected first.
            // The land biome multiplies the weight too: a leaf-litter grove
            // outranks a pebble one of the same size.
            patch.weight = static_cast<float>(patch.cellIndices.size()) *
                           (0.5f + std::max(0.0f, patch.meanScore)) *
                           (0.4f + patch.meanLandDensity);
            if (mappedForest)
                patch.weight *= 0.25f + patch.meanDensity;
            candidates.push_back(std::move(patch));
        }
    }

    if (candidates.empty()) return layout;

    std::sort(candidates.begin(), candidates.end(),
              [](const PatchCandidate& a, const PatchCandidate& b) {
                  return a.weight > b.weight;
              });

    // Concentrate the budget into a few compact groves. A 12-tree stand is
    // dense at the 5-34 m family heights; splitting the same budget over many
    // large patches would make every stand read as isolated trees.
    const size_t maxPatchCount = std::min(
        kMaxPatches, std::max<size_t>(1, maxTrees / 12));

    auto separatedFromOtherFamilies = [&](const glm::vec2& center) {
        for (const glm::vec2& occupied : occupiedCenters) {
            if (glm::distance(center, occupied) < kFamilySeparation)
                return false;
        }
        return true;
    };

    // Pick up to two groves per dominant grass material first so the forests
    // are distributed across the biome bands, then fill the remaining slots by
    // potential. This is what makes the result read as biome forests rather
    // than one noisy cluster in a single corner.
    std::vector<size_t> selected;
    selected.reserve(maxPatchCount);
    int perMaterial[256] = {};
    for (size_t i = 0; i < candidates.size() && selected.size() < maxPatchCount; ++i) {
        const int material = candidates[i].material;
        if (material < 0 || material >= 256 || perMaterial[material] >= 2) continue;
        if (!separatedFromOtherFamilies(candidates[i].center)) continue;
        ++perMaterial[material];
        selected.push_back(i);
    }
    for (size_t i = 0; i < candidates.size() && selected.size() < maxPatchCount; ++i) {
        if (std::find(selected.begin(), selected.end(), i) != selected.end())
            continue;
        if (!separatedFromOtherFamilies(candidates[i].center)) continue;
        selected.push_back(i);
    }

    if (selected.empty()) return layout;
    std::vector<size_t> quotas(selected.size(), 0);
    // The tree budget follows the grove weight in every scene: component size,
    // potential, land-biome density and (for mapped scenes) the OSM cover. Leaf
    // litter therefore receives many more trees than a pebble or grass grove of
    // the same size, and a dense mapped forest keeps its density.
    {
        float totalWeight = 0.0f;
        for (size_t index : selected)
            totalWeight += std::max(candidates[index].weight, 1e-3f);
        size_t assigned = 0;
        for (size_t i = 0; i < selected.size(); ++i) {
            const float share =
                std::max(candidates[selected[i]].weight, 1e-3f) / totalWeight;
            size_t quota = static_cast<size_t>(
                std::lround(static_cast<float>(maxTrees) * share));
            quota = std::clamp<size_t>(quota, 1, kMaxTreesPerPatch);
            quotas[i] = quota;
            assigned += quota;
        }
        const auto densestWithRoom = [&]() -> size_t {
            size_t best = selected.size();
            for (size_t i = 0; i < selected.size(); ++i) {
                if (quotas[i] >= kMaxTreesPerPatch) continue;
                if (best == selected.size() ||
                    candidates[selected[i]].weight > candidates[selected[best]].weight)
                    best = i;
            }
            return best;
        };
        while (assigned < maxTrees) {
            const size_t best = densestWithRoom();
            if (best == selected.size()) break;
            ++quotas[best];
            ++assigned;
        }
        while (assigned > maxTrees && selected.size() <= maxTrees) {
            // Take back from the least dense grove that still has more than one
            // tree, so dense cover keeps its quota.
            size_t worst = selected.size();
            for (size_t i = 0; i < selected.size(); ++i) {
                if (quotas[i] <= 1) continue;
                if (worst == selected.size() ||
                    candidates[selected[i]].weight < candidates[selected[worst]].weight)
                    worst = i;
            }
            if (worst == selected.size()) break;
            --quotas[worst];
            --assigned;
        }
    }

    // Fine pass: scatter the tree instances inside each grove. The same
    // generated tree is stamped at every spot; only the transform changes.
    layout.spots.reserve(maxTrees);
    layout.patches.reserve(selected.size());
    std::vector<glm::vec3> accepted;
    accepted.reserve(maxTrees);

    for (size_t i = 0; i < selected.size(); ++i) {
        const PatchCandidate& candidate = candidates[selected[i]];
        ForestPatch summary;
        summary.center = candidate.center;
        summary.centerHeight =
            heightMap.sampleColumn(candidate.center.x, candidate.center.y).height;
        summary.radius = candidate.coreRadius;
        summary.material = candidate.material;
        summary.cells = candidate.coreCellIndices.size();
        summary.meanScore = candidate.meanScore;

        uint32_t rng = hashU32(static_cast<uint32_t>(
                                   glm::round(candidate.center.x * 16.0f)) *
                                   73856093u ^
                               static_cast<uint32_t>(
                                   glm::round(candidate.center.y * 16.0f)) *
                                   19349663u ^
                               0x9e3779b9u);
        if (rng == 0u) rng = 1u;

        size_t placed = 0;
        const size_t maxAttempts = quotas[i] * 96u + 256u;
        for (size_t attempt = 0;
             attempt < maxAttempts && placed < quotas[i]; ++attempt) {
            size_t pick =
                static_cast<size_t>(nextRandom(rng)) % candidate.coreCellIndices.size();
            if (mappedForest && candidate.coreCellIndices.size() > 1) {
                // Tournament pick: sample two core cells and keep the one in
                // the denser woodland patch, so the trees cluster in the solid
                // cover instead of sprinkling evenly over clearings and rims.
                const size_t other =
                    static_cast<size_t>(nextRandom(rng)) %
                    candidate.coreCellIndices.size();
                if (other != pick) {
                    const ForestCell& first =
                        cells[candidate.coreCellIndices[pick]];
                    const ForestCell& second =
                        cells[candidate.coreCellIndices[other]];
                    const float firstDensity =
                        forestMask->coverage(first.xz, kDensityPickRadius);
                    const float secondDensity =
                        forestMask->coverage(second.xz, kDensityPickRadius);
                    if (secondDensity > firstDensity) pick = other;
                }
            }
            const ForestCell& cell = cells[candidate.coreCellIndices[pick]];
            const float x = cell.xz.x + (random01(rng) - 0.5f) * cellSize;
            const float z = cell.xz.y + (random01(rng) - 0.5f) * cellSize;

            // The jitter can leave the mapped area; the mask is a cheap grid
            // lookup, so it is tested before the raster taps again. The
            // unmasked Main lattice relies on the material/slope gates only.
            if (mappedForest && !forestMask->contains(x, z)) continue;
            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            if (column.normal.y < minNormalY) continue;
            const glm::vec3 position(x, column.height, z);
            if (!mapVolume.contains(position)) continue;
            const int material = landbrush::materialIndex(position, column.normal);
            if (rejected(x, z, column.height, column.normal, material)) continue;
            float roadClearance = 1.0f;
            if (clearanceNetwork != nullptr) {
                roadClearance = clearanceNetwork->vegetationClearanceAt(x, z);
                if (roadClearance <= 0.001f) continue;
                if (random01(rng) > roadClearance) continue;
            }
            float landDensity = landbrush::treeDensity(material) * roadClearance;
            const ForestConfiguration* forestConfig = nullptr;
            if (vegetation != nullptr && material >= 0) {
                const VegetationSample veg =
                    vegetation->sampleAt(static_cast<uint32_t>(material), position,
                                         column.normal);
                landDensity = veg.density.w * roadClearance;
                forestConfig = veg.forest;
                if (forestConfig != nullptr) {
                    if (!vegetation->treeCandidateAccepted(position, *forestConfig))
                        continue;
                    if (column.normal.y < forestConfig->minNormalY) continue;
                    if (position.y > forestConfig->maxHeight) continue;
                }
            }
            VegetationDensitySample envDensity;
            if (environmental) {
                if (!densityField->sampleTreeFamilyMaximum(
                        x, z, static_cast<int>(family), envDensity) ||
                    !envDensity.valid || !envDensity.enabled ||
                    envDensity.density <= 0.001f) {
                    continue;
                }
                landDensity *= std::clamp(envDensity.density, 0.0f, 1.0f);
            }
            EcosystemSpeciesSample ecoSample;
            const EcosystemSpeciesProfile* ecoProfile = nullptr;
            if (ecosystemActive) {
                if (!ecosystemField->sampleTreeFamily(
                        x, z, static_cast<int>(family), ecoSample) ||
                    !ecoSample.valid) {
                    continue;
                }
                const float ecoDensity = environmental
                    ? std::clamp(ecoSample.placementMultiplier, 0.0f, 1.0f)
                    : std::clamp(ecoSample.density, 0.0f, 1.0f);
                if (ecoDensity <= 0.001f) continue;
                landDensity *= ecoDensity;
                ecoProfile = ecosystemField->profileAt(ecoSample.speciesIndex);
            }
            if (!mappedForest && landDensity <= 0.0f) continue;
            // Stay inside the grove envelope; the softened threshold keeps a
            // natural ragged edge instead of a hard noise contour.
            if (potential(x, z, material) < patchThreshold * 0.65f) continue;

            // The forest configuration owns the spacing; the legacy density
            // heuristic remains the fallback when no distribution is supplied.
            float minSpacing = landDensity >= 0.75f ? kDenseTreeSpacing : kMinTreeSpacing;
            const ForestSpecies* species = nullptr;
            if (forestConfig != nullptr) {
                minSpacing = glm::clamp(forestConfig->minSpacing, 2.0f, 60.0f);
                // Species selection follows the authored proportions; each
                // family's pass keeps only its own share of the candidates, so
                // the forest mixes species without a separate spawner.
                const int speciesIndex =
                    forestConfig->speciesFor(random01(rng));
                if (speciesIndex < 0) continue;
                species = &forestConfig->species[static_cast<size_t>(speciesIndex)];
                if (species->family != static_cast<int>(family)) continue;
                minSpacing *= glm::clamp(species->spacingMultiplier, 0.1f, 4.0f);
            }
            if (environmental) {
                const VegetationProfile* vegProfile = densityField->profileAt(
                    static_cast<std::size_t>(envDensity.profileIndex));
                const float profileSpacing =
                    vegProfile != nullptr ? vegProfile->minSpacing
                                          : profileMinSpacing(
                                                static_cast<int>(family),
                                                kMinTreeSpacing);
                minSpacing = std::max(
                    {profileSpacing, densityField->config().minimumSpacingMeters,
                     forestConfig != nullptr ? forestConfig->minSpacing : 0.0f});
                // Environmental mode uses profile spacing as the primary
                // control; keep an explicit species multiplier if authored.
                if (species != nullptr) {
                    minSpacing *= glm::clamp(species->spacingMultiplier, 0.1f,
                                             4.0f);
                }
            }
            if (ecosystemActive) {
                minSpacing = std::max(
                    minSpacing,
                    ecosystemProfileSpacing(static_cast<int>(family),
                                            kMinTreeSpacing));
            }
            auto spacingBlocked = [&](float px, float pz) {
                const auto conflicts = [&](const std::vector<glm::vec3>& list) {
                    for (const glm::vec3& other : list) {
                        const glm::vec2 delta(other.x - px, other.z - pz);
                        if (glm::dot(delta, delta) < minSpacing * minSpacing)
                            return true;
                    }
                    return false;
                };
                if (conflicts(accepted)) return true;
                if ((environmental || ecosystemActive) &&
                    globalAccepted != nullptr && conflicts(*globalAccepted)) {
                    return true;
                }
                return false;
            };
            if (spacingBlocked(x, z)) continue;

            Spot spot;
            spot.position = position;
            spot.normal = column.normal;
            spot.material = material;
            const float rotationRange =
                forestConfig != nullptr
                    ? glm::clamp(forestConfig->rotationVariation, 0.0f, 1.0f)
                    : 1.0f;
            spot.yaw = random01(rng) * kTwoPi * rotationRange;
            float scaleMin = 0.80f;
            float scaleMax = 1.20f;
            if (forestConfig != nullptr) {
                scaleMin = forestConfig->scaleMin;
                scaleMax = forestConfig->scaleMax;
            }
            if (species != nullptr) {
                const float multiplier = glm::clamp(species->scaleMultiplier, 0.1f, 4.0f);
                scaleMin *= multiplier;
                scaleMax *= multiplier;
            }
            spot.scale = scaleMin + (scaleMax - scaleMin) * random01(rng);
            // Mix the three generations inside every grove. The patch-index
            // phase keeps the first tree from always being generation 0.
            spot.generation = static_cast<int>(
                (placed + layout.patches.size() * 2u) % treebiome::kGenerations);
            if (ecosystemActive) {
                spot.generation = std::clamp(ecoSample.recommendedGeneration, 0, 2);
                if (ecoProfile != nullptr && ecoProfile->ageVariation > 0.01f) {
                    const uint32_t ageHash = hashU32(
                        static_cast<uint32_t>(glm::round(spot.position.x * 16.0f)) *
                            73856093u ^
                        static_cast<uint32_t>(glm::round(spot.position.z * 16.0f)) *
                            19349663u ^ 0x85ebca6bu);
                    if ((ageHash & 3u) == 0u && spot.generation > 0)
                        --spot.generation;
                    else if ((ageHash & 3u) == 3u &&
                             spot.generation < 2 &&
                             ecoProfile->ageVariation > 0.35f)
                        ++spot.generation;
                }
                spot.scale = std::clamp(spot.scale * ecoSample.scaleMultiplier,
                                        0.45f, 2.2f);
            }
            layout.spots.push_back(spot);
            accepted.push_back(spot.position);
            if ((environmental || ecosystemActive) && globalAccepted != nullptr)
                globalAccepted->push_back(spot.position);
            ++placed;
        }

        summary.trees = placed;
        layout.patches.push_back(summary);
        occupiedCenters.push_back(candidate.center);
        std::cout << "\t\t" << treebiome::familyName(family) << " patch "
                  << layout.patches.size() - 1
                  << ": center=(" << summary.center.x << ", " << summary.center.y
                  << ") height=" << summary.centerHeight
                  << " radius=" << summary.radius << " cells=" << summary.cells
                  << " material=" << summary.material
                  << " trees=" << summary.trees << std::endl;
    }

    return layout;
}

ForestLayout findBiomeForests(const HeightMap& heightMap,
                              const BoundingSphere& mapVolume,
                              size_t treesPerFamily,
                              const ForestMask* forestMask,
                              const MaterialVegetationContext* vegetation,
                              bool fullDensity,
                              const VegetationDensityField* densityField,
                              const LinearFeatureNetwork* linearFeatures,
                              const EcosystemField* ecosystemField,
                              const EcologicalRenderSnapshot* ecologicalSnapshot) {
    ForestLayout layout{};
    std::vector<glm::vec2> occupiedCenters;
    occupiedCenters.reserve(treebiome::kFamilyCount * 4);
    // Optional cross-family spacing list for environmental/ecosystem
    // placement so the three family passes cannot overlap at boundaries.
    std::vector<glm::vec3> environmentalAccepted;
    const bool environmental = densityField != nullptr && densityField->valid();
    const bool ecosystemActive =
        ecosystemField != nullptr && ecosystemField->valid();
    if (environmental || ecosystemActive || ecologicalSnapshot != nullptr)
        environmentalAccepted.reserve(treebiome::kFamilyCount * treesPerFamily);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        layout[family] = findFamilyForest(
            heightMap, mapVolume, static_cast<treebiome::Family>(family),
            treesPerFamily, occupiedCenters, forestMask, vegetation,
            fullDensity, densityField, linearFeatures, ecosystemField,
            (environmental || ecosystemActive) ? &environmentalAccepted
                                               : nullptr,
            ecologicalSnapshot);
    }
    return layout;
}

namespace {

std::shared_ptr<const LayerImpostorAtlas> bakeAtlasWithLeafBase(
    const tree::TreeHandler& handler, uint32_t seed,
    const glm::vec3& barkColor, const glm::vec3& foliageTint,
    int leafBase, const std::vector<Solid>& solids) {
    const auto segments = handler.segments();
    const auto& foliage = handler.generator.foliage;
    if (segments.empty() && foliage.empty() && solids.empty()) return nullptr;

    glm::vec3 boundsMin(std::numeric_limits<float>::max());
    glm::vec3 boundsMax(std::numeric_limits<float>::lowest());
    auto expand = [&](const glm::vec3& p) {
        boundsMin = glm::min(boundsMin, p);
        boundsMax = glm::max(boundsMax, p);
    };
    for (const auto& s : segments) {
        expand(s.start);
        expand(s.end);
    }
    for (const auto& c : foliage) {
        const float r = std::max({c.halfX, c.halfY, c.halfZ});
        expand(c.center - glm::vec3(r));
        expand(c.center + glm::vec3(r));
    }
    for (const Solid& solid : solids) {
        switch (solid.shape) {
        case Solid::Shape::Box:
            expand(solid.center - solid.halfExtents);
            expand(solid.center + solid.halfExtents);
            break;
        case Solid::Shape::Ellipsoid:
            expand(solid.center - solid.halfExtents);
            expand(solid.center + solid.halfExtents);
            break;
        case Solid::Shape::Capsule: {
            const float r = std::max(solid.r1, solid.r2);
            expand(glm::min(solid.a, solid.b) - glm::vec3(r));
            expand(glm::max(solid.a, solid.b) + glm::vec3(r));
            break;
        }
        }
    }

    const float canonicalHeight = std::max(0.01f, boundsMax.y - boundsMin.y);
    const float canonicalWidth = std::max(
        boundsMax.x - boundsMin.x, boundsMax.z - boundsMin.z);
    const glm::vec3 center(0.5f * (boundsMin.x + boundsMax.x),
                           0.5f * (boundsMin.y + boundsMax.y),
                           0.5f * (boundsMin.z + boundsMax.z));

    auto atlas = std::make_shared<LayerImpostorAtlas>();
    atlas->canonicalHeight = canonicalHeight;
    atlas->canonicalWidth = std::max(0.01f, canonicalWidth);
    atlas->revision = static_cast<uint64_t>(seed) << 32 |
                      (handler.stats.nodes + static_cast<uint32_t>(solids.size()));
    atlas->atlas.assign(static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                            LayerImpostor::kAtlasHeight * 4u, 0u);
    atlas->normalAtlas.assign(
        static_cast<size_t>(LayerImpostor::kNormalAtlasBytes), 0u);

    // The caller passes the sRGB bark average (the same value the widget and
    // material table document); the atlas stores linear albedo.
    const glm::vec3 barkLinear = srgbToLinear(barkColor);

    const int tile = static_cast<int>(LayerImpostor::kTileSize);
    const int shadeTile = static_cast<int>(LayerImpostor::kNormalTileSize);
    const int ssTile = tile * kSupersample;
    // Reserve room for the diagonal width of a crown: a 45-degree view can
    // project sqrt(2) times the canonical X/Z extent. Keeping the whole tree
    // inside the cell avoids clipped canopies at intermediate yaw angles.
    // The larger dimension fills 78% of the square so filtering never touches
    // the cell border; the runtime quad uses the same square extent.
    const float fitExtent = std::max(
        canonicalHeight, canonicalWidth * LayerImpostor::kWidthMargin);
    const float pxPerUnit =
        static_cast<float>(ssTile) * LayerImpostor::kCellFill /
        std::max(0.01f, fitExtent);
    const LeafAtlas& leaves = leafAtlas();
    leafBase = std::clamp(leafBase, 0, 4);

    // The 48 views are independent: render them in a few workers so a single
    // layer bake does not serialise 48 full rasterisations. The three pine
    // layers are the heaviest and benefit most, while the total thread count
    // stays bounded (workers per layer, nine layers). VULKAN_BAKE_VIEW_WORKERS
    // is a diagnostic override used by the performance audit: nine layers x
    // four workers is 36 runnable threads on a 16-thread host, and the sweep
    // shows more workers still help, so four is a default, not an optimum.
    static const uint32_t kViewWorkers = [] {
        uint32_t workers = 4;
        if (const char* env = std::getenv("VULKAN_BAKE_VIEW_WORKERS")) {
            const long value = std::atol(env);
            if (value >= 1 && value <= 8) workers = static_cast<uint32_t>(value);
        }
        return workers;
    }();

    // Quality tier. Row 1 (22 degrees) is the common horizontal view and row 3
    // (90 degrees) is the top-down canopy, so both keep the full 256 px colour
    // / 128 px shading capture. Rows 0 and 2 are only seen at the hand-off
    // distance and at a steep pitch, so they rasterise at half resolution; the
    // existing area downsamplers replicate the 128 px cell into the fixed
    // 256 px atlas tile. The atlas dimensions, mip chain and renderer ABI are
    // unchanged. VULKAN_BAKE_FULL_QUALITY=1 forces every row to full
    // resolution for an A/B diagnostic.
    static const bool kFullQuality = [] {
        const char* env = std::getenv("VULKAN_BAKE_FULL_QUALITY");
        return env != nullptr && std::atol(env) != 0;
    }();
    {
        std::ostringstream qualityLog;
        qualityLog << "[TreeImpostor] bake quality: "
                   << (kFullQuality
                           ? "all rows full (VULKAN_BAKE_FULL_QUALITY)"
                           : "row1/3 full, row0/2 half")
                   << ", view workers=" << kViewWorkers << "\n";
        std::cout << qualityLog.str() << std::flush;
    }

    auto renderView = [&](uint32_t view, RasterCell& cell,
                          std::vector<uint8_t>& reducedColor,
                          std::vector<uint8_t>& reducedShading) {
        const uint32_t column = view % LayerImpostor::kAtlasColumns;
        const uint32_t row = view / LayerImpostor::kAtlasColumns;
        const ViewBasis basis = viewBasis(column, row);

        // Half-resolution cells for the two off-axis pitch rows (0 and 2);
        // the horizontal (1) and top-down (3) rows stay full. Scaling
        // pxPerUnit by the same ratio keeps the projected framing identical;
        // only the sampling density changes. The depth values stay in world
        // units, so the AO radius and the branch depth bias are unaffected.
        const bool fullResolution = kFullQuality || row == 1u || row == 3u;
        const int viewTile = fullResolution ? ssTile : std::max(2, ssTile / 2);
        const float viewPxPerUnit =
            pxPerUnit * static_cast<float>(viewTile) / static_cast<float>(ssTile);
        const Projector project{center, basis, viewPxPerUnit,
                                static_cast<float>(viewTile) * 0.5f};

        cell.reset(viewTile);

        // Foliage first: leaf cards sampled from the shared leaf atlas supply
        // the same art as the near pass. The depth buffer keeps the order
        // independent of the branch skeleton drawn below.
        uint32_t clusterIndex = 0;
        for (const auto& cluster : foliage) {
            float cx, cy, cz;
            project(cluster.center, cx, cy, cz);
            const glm::vec3 axisX = safeNormalize(cluster.axisX,
                                                  glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 axisY = safeNormalize(cluster.axisY,
                                                  glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 axisZ = safeNormalize(cluster.axisZ,
                                                  glm::vec3(0.0f, 0.0f, 1.0f));
            const float rz = (std::abs(glm::dot(axisX, basis.dir)) * cluster.halfX +
                              std::abs(glm::dot(axisY, basis.dir)) * cluster.halfY +
                              std::abs(glm::dot(axisZ, basis.dir)) * cluster.halfZ);

            if (leaves.ready) {
                // Projected canopy ellipse: its front-facing normal supplies
                // the view-independent shading normal for every captured leaf
                // texel (the cards themselves are turned toward the bake
                // camera so they never vanish edge-on).
                CanopyFrame canopy;
                canopy.cx = cx;
                canopy.cy = cy;
                canopy.right = basis.right;
                canopy.up = basis.up;
                canopy.dir = basis.dir;
                const float rx = std::abs(glm::dot(axisX, basis.right)) * cluster.halfX +
                                 std::abs(glm::dot(axisY, basis.right)) * cluster.halfY +
                                 std::abs(glm::dot(axisZ, basis.right)) * cluster.halfZ;
                const float ry = std::abs(glm::dot(axisX, basis.up)) * cluster.halfX +
                                 std::abs(glm::dot(axisY, basis.up)) * cluster.halfY +
                                 std::abs(glm::dot(axisZ, basis.up)) * cluster.halfZ;
                canopy.invRx = 1.0f / std::max(1.0f, rx * viewPxPerUnit);
                canopy.invRy = 1.0f / std::max(1.0f, ry * viewPxPerUnit);

                // Twelve tilted cards per cluster, deterministically oriented.
                // The cards sit on the camera-facing side of the cluster (the
                // orthographic bake knows this view's direction) and in front
                // of the branch skeleton. No SDF leaf volume is baked: the
                // billboard is branches plus the same leaf-card art as the
                // near pass.
                const uint32_t clusterSeed = hashU32(
                    seed ^ (clusterIndex * 0x9e3779b9u) ^ 0x51ed270bu);
                const float clusterRadius = std::max({cluster.halfX, cluster.halfY,
                                                      cluster.halfZ});
                for (int card = 0; card < 12; ++card) {
                    const uint32_t h = hashU32(clusterSeed + 0x85ebca6bu *
                                                   static_cast<uint32_t>(card + 1));
                    const float nx = (hash01(h + 1u) - 0.5f) * 1.35f;
                    const float ny = (hash01(h + 2u) - 0.5f) * 1.35f;
                    const float nz = 0.75f + 0.5f * hash01(h + 3u);
                    glm::vec3 cardNormal = safeNormalize(
                        axisZ * nz + axisX * nx + axisY * ny, axisZ);
                    if (glm::dot(cardNormal, basis.dir) < 0.0f) cardNormal = -cardNormal;
                    glm::vec3 cardU = axisX - cardNormal *
                                                  glm::dot(axisX, cardNormal);
                    if (glm::dot(cardU, cardU) < 1e-5f) {
                        cardU = glm::cross(cardNormal, axisY);
                    }
                    cardU = safeNormalize(cardU, glm::vec3(1.0f, 0.0f, 0.0f));
                    const glm::vec3 cardV = safeNormalize(
                        glm::cross(cardNormal, cardU), axisY);
                    const float size = 0.55f + 0.32f * hash01(h + 4u);
                    const glm::vec3 cardCenter =
                        cluster.center +
                        basis.dir * (rz + clusterRadius * 0.16f + 0.01f) +
                        cardU * ((hash01(h + 5u) - 0.5f) * cluster.halfX * 1.4f) +
                        cardV * ((hash01(h + 6u) - 0.5f) * cluster.halfY * 1.4f);
                    const int leafCell = leafBase +
                        static_cast<int>(hashU32(h + 7u) & 1u);
                    // Same per-card brightness term as FoliageSystem: the
                    // family/settings tint times a cluster-tint and hash shade.
                    // The palette-driven leaf colour is gone; the atlas is the
                    // source for the near cards, so it is the source here too.
                    const float shade =
                        (0.82f + 0.36f * glm::clamp(cluster.tint, 0.0f, 1.0f)) *
                        (0.90f + 0.20f * hash01(h + 8u));
                    const glm::vec3 cardTint = foliageTint * shade;
                    drawLeafCard(cell, project, leaves, leafCell, cardCenter,
                                 cardU * (cluster.halfX * size),
                                 cardV * (cluster.halfY * size), cardTint, canopy);
                }
            }
            ++clusterIndex;
        }

        uint32_t segmentIndex = 0;
        for (const auto& seg : segments) {
            float ax, ay, az, bx, by, bz;
            project(seg.start, ax, ay, az);
            project(seg.end, bx, by, bz);
            const float ra = std::max(seg.r1, 0.002f) * viewPxPerUnit;
            const float rb = std::max(seg.r2, 0.002f) * viewPxPerUnit;
            const float shade = 0.88f + 0.22f * hash01(seed + segmentIndex * 977u);
            drawBranch(cell, glm::vec2(ax, ay), glm::vec2(bx, by),
                       az, bz, ra, rb, barkLinear * shade, basis,
                       viewPxPerUnit);
            ++segmentIndex;
        }

        // Non-tree solids (pedestal, truss, towers, cables). They share the
        // same depth/colour/normal buffers as the tree branch path, so the
        // runtime lighting and AO are identical.
        for (const Solid& solid : solids) {
            const glm::vec3 color = srgbToLinear(solid.color);
            switch (solid.shape) {
            case Solid::Shape::Box:
                drawSolidBox(cell, project, solid.center, solid.halfExtents,
                             color, basis);
                break;
            case Solid::Shape::Ellipsoid: {
                float cx, cy, cz;
                project(solid.center, cx, cy, cz);
                const glm::vec3 ex(1.0f, 0.0f, 0.0f);
                const glm::vec3 ey(0.0f, 1.0f, 0.0f);
                const glm::vec3 ez(0.0f, 0.0f, 1.0f);
                const float rx =
                    (std::abs(glm::dot(ex, basis.right)) * solid.halfExtents.x +
                     std::abs(glm::dot(ey, basis.right)) * solid.halfExtents.y +
                     std::abs(glm::dot(ez, basis.right)) * solid.halfExtents.z) *
                    viewPxPerUnit;
                const float ry =
                    (std::abs(glm::dot(ex, basis.up)) * solid.halfExtents.x +
                     std::abs(glm::dot(ey, basis.up)) * solid.halfExtents.y +
                     std::abs(glm::dot(ez, basis.up)) * solid.halfExtents.z) *
                    viewPxPerUnit;
                const float rz =
                    (std::abs(glm::dot(ex, basis.dir)) * solid.halfExtents.x +
                     std::abs(glm::dot(ey, basis.dir)) * solid.halfExtents.y +
                     std::abs(glm::dot(ez, basis.dir)) * solid.halfExtents.z) *
                    viewPxPerUnit;
                drawEllipsoidCap(cell, cx, cy, cz, rx, ry, rz, basis, color);
                break;
            }
            case Solid::Shape::Capsule: {
                float ax, ay, az, bx, by, bz;
                project(solid.a, ax, ay, az);
                project(solid.b, bx, by, bz);
                drawBranch(cell, glm::vec2(ax, ay), glm::vec2(bx, by),
                           az, bz, solid.r1 * viewPxPerUnit,
                           solid.r2 * viewPxPerUnit, color, basis,
                           viewPxPerUnit);
                break;
            }
            }
        }

        applyDepthAmbientOcclusion(cell);
        downsampleColor(cell, reducedColor, tile);
        downsampleShading(cell, reducedShading, shadeTile);
        if (foliage.empty() && !solids.empty()) {
            // Static objects have no foliage mask; clear the full-coverage
            // fallback the tree baker writes into empty shading texels so the
            // fragment shader never applies leaf tint/back-light to them.
            for (size_t i = 2; i < reducedShading.size(); i += 4u)
                reducedShading[i] = 0u;
        }

        const size_t dstX = static_cast<size_t>(column) * tile;
        const size_t dstY = static_cast<size_t>(row) * tile;
        for (int y = 0; y < tile; ++y) {
            const size_t srcRow = static_cast<size_t>(y) * tile * 4u;
            const size_t dstRow = ((dstY + static_cast<size_t>(y)) *
                                   LayerImpostor::kAtlasWidth + dstX) * 4u;
            std::memcpy(atlas->atlas.data() + dstRow,
                        reducedColor.data() + srcRow, static_cast<size_t>(tile) * 4u);
        }

        const size_t shadeDstX = static_cast<size_t>(column) * shadeTile;
        const size_t shadeDstY = static_cast<size_t>(row) * shadeTile;
        for (int y = 0; y < shadeTile; ++y) {
            const size_t srcRow = static_cast<size_t>(y) * shadeTile * 4u;
            const size_t dstRow = ((shadeDstY + static_cast<size_t>(y)) *
                                   LayerImpostor::kNormalAtlasWidth + shadeDstX) * 4u;
            std::memcpy(atlas->normalAtlas.data() + dstRow,
                        reducedShading.data() + srcRow,
                        static_cast<size_t>(shadeTile) * 4u);
        }
    };

    std::vector<std::thread> viewWorkers;
    viewWorkers.reserve(kViewWorkers);
    for (uint32_t worker = 0; worker < kViewWorkers; ++worker) {
        viewWorkers.emplace_back([&, worker]() {
            RasterCell cell;
            std::vector<uint8_t> reducedColor(
                static_cast<size_t>(tile) * tile * 4u);
            std::vector<uint8_t> reducedShading(
                static_cast<size_t>(shadeTile) * shadeTile * 4u);
            for (uint32_t view = worker;
                 view < LayerImpostor::kViewCount;
                 view += kViewWorkers) {
                renderView(view, cell, reducedColor, reducedShading);
            }
        });
    }
    for (std::thread& worker : viewWorkers) worker.join();

    // Premultiplied full mip chain. The runtime sampler uses linear
    // minification between levels, so distant billboards stop shimmering on
    // the high-frequency leaf cut-outs without producing dark fringes.
    atlas->mips.clear();
    atlas->mips.reserve(LayerImpostor::kMipLevels - 1u);
    for (uint32_t level = 1; level < LayerImpostor::kMipLevels; ++level) {
        const uint32_t srcWidth = LayerImpostor::mipWidth(level - 1u);
        const uint32_t srcHeight = LayerImpostor::mipHeight(level - 1u);
        const std::vector<uint8_t>& src =
            level == 1u ? atlas->atlas : atlas->mips[level - 2u];
        atlas->mips.push_back(downsampleMip(
            src, srcWidth, srcHeight,
            LayerImpostor::mipWidth(level), LayerImpostor::mipHeight(level)));
    }

    return atlas;
}

} // namespace

std::shared_ptr<const LayerImpostorAtlas> bakeAtlas(
    const tree::TreeHandler& handler, uint32_t seed,
    const glm::vec3& barkColor, const glm::vec3& foliageTint,
    treebiome::Family family, const std::vector<Solid>& solids) {
    return bakeAtlasWithLeafBase(handler, seed, barkColor, foliageTint,
                                 baseLeafCell(family), solids);
}

std::shared_ptr<const LayerImpostorAtlas> bakeAtlas(
    const tree::TreeHandler& handler, uint32_t seed,
    const glm::vec3& barkColor, const glm::vec3& foliageTint,
    int leafCellBase, const std::vector<Solid>& solids) {
    return bakeAtlasWithLeafBase(handler, seed, barkColor, foliageTint,
                                 leafCellBase, solids);
}

std::vector<LayerImpostorInstance> makeInstances(
    const LayerImpostorAtlas& atlas, const std::vector<Spot>& spots,
    float worldHeight) {
    std::vector<LayerImpostorInstance> instances;
    instances.reserve(spots.size());
    const float safeWorldHeight = std::max(1.0f, worldHeight);
    const float canonicalHeight = std::max(0.01f, atlas.canonicalHeight);
    for (const Spot& spot : spots) {
        LayerImpostorInstance instance;
        instance.position = spot.position;
        instance.normal = spot.normal;
        instance.yaw = spot.yaw;
        instance.scale = safeWorldHeight * spot.scale / canonicalHeight;
        instance.tint = glm::vec3(1.0f);
        instances.push_back(instance);
    }
    return instances;
}

std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed,
                                    const glm::vec3& barkColor,
                                    const glm::vec3& foliageTint,
                                    treebiome::Family family,
                                    const std::vector<Solid>& solids) {
    std::shared_ptr<const LayerImpostorAtlas> atlas =
        bakeAtlas(handler, seed, barkColor, foliageTint, family, solids);
    if (!atlas) return nullptr;
    auto asset = std::make_shared<LayerImpostor>();
    asset->atlasData = std::move(atlas);
    asset->revision = asset->atlasData->revision;
    asset->instances = makeInstances(*asset->atlasData, spots, worldHeight);
    return asset;
}

} // namespace treeimpostor
