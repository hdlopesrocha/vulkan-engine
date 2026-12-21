#include "src/world/layers/SdfModelImpostor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <thread>
#include <vector>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/layers/LayerImpostor.hpp"

namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len2 = glm::dot(v, v);
    return len2 > 1.0e-12f ? v * glm::inversesqrt(len2) : fallback;
}

uint8_t quantizeByte(float value) {
    return static_cast<uint8_t>(glm::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
}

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

struct ViewBasis {
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 dir{0.0f, 0.0f, 1.0f}; // model -> camera
};

ViewBasis viewBasis(uint32_t column, uint32_t row) {
    ViewBasis b{};
    const float theta = static_cast<float>(column) *
                        (kTwoPi / static_cast<float>(LayerImpostor::kAtlasColumns));
    const float pitch = LayerImpostor::kRowPitchRadians[
        std::min<uint32_t>(row, LayerImpostor::kAtlasRows - 1u)];
    const float cp = std::cos(pitch);
    b.dir = safeNormalize(glm::vec3(std::cos(theta) * cp, std::sin(pitch),
                                    std::sin(theta) * cp),
                          glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 forward = -b.dir;
    b.right = safeNormalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)),
                            glm::vec3(1.0f, 0.0f, 0.0f));
    b.up = glm::cross(b.right, forward);
    return b;
}

std::vector<uint8_t> downsampleMip(const std::vector<uint8_t>& src,
                                   uint32_t srcWidth, uint32_t srcHeight,
                                   uint32_t dstWidth, uint32_t dstHeight) {
    std::vector<uint8_t> dst(static_cast<size_t>(dstWidth) * dstHeight * 4u, 0u);
    for (uint32_t y = 0; y < dstHeight; ++y) {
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

glm::vec3 sdfNormal(const SignedDistanceFunction& function, const glm::vec3& p,
                    float eps, const glm::vec3& fallback) {
    const glm::vec3 dx(eps, 0.0f, 0.0f);
    const glm::vec3 dy(0.0f, eps, 0.0f);
    const glm::vec3 dz(0.0f, 0.0f, eps);
    const float gx = function.distance(p + dx) - function.distance(p - dx);
    const float gy = function.distance(p + dy) - function.distance(p - dy);
    const float gz = function.distance(p + dz) - function.distance(p - dz);
    return safeNormalize(glm::vec3(gx, gy, gz), fallback);
}

// Small SDF ambient-occlusion estimate along the visible normal.
float sampleAo(const SignedDistanceFunction& function, const glm::vec3& p,
               const glm::vec3& normal) {
    const float h[3] = {0.04f, 0.10f, 0.22f};
    float occlusion = 0.0f;
    float weight = 1.0f;
    for (int i = 0; i < 3; ++i) {
        const glm::vec3 q = p + normal * h[i];
        const float d = function.distance(q);
        occlusion += std::max(0.0f, h[i] - d) * weight;
        weight *= 0.55f;
    }
    return glm::clamp(1.0f - occlusion * 2.2f, 0.45f, 1.0f);
}

} // namespace

std::shared_ptr<const LayerImpostorAtlas> bakeSdfModelImpostorAtlas(
    const SignedDistanceFunction& function, const glm::vec3& boundsMin,
    const glm::vec3& boundsMax, const glm::vec3& linearAlbedo, uint32_t seed,
    uint32_t maxSteps, float surfaceEpsilon, uint32_t tileResolution) {
    const uint32_t res = std::clamp(tileResolution, 16u,
                                    LayerImpostor::kTileSize);
    const glm::vec3 safeMin = glm::min(boundsMin, boundsMax);
    const glm::vec3 safeMax = glm::max(boundsMin, boundsMax);
    const glm::vec3 extent = glm::max(safeMax - safeMin, glm::vec3(0.01f));
    const glm::vec3 center = 0.5f * (safeMin + safeMax);

    auto atlas = std::make_shared<LayerImpostorAtlas>();
    atlas->canonicalHeight = std::max(0.01f, extent.y);
    atlas->canonicalWidth = std::max(0.01f, std::max(extent.x, extent.z));
    atlas->revision = (static_cast<uint64_t>(seed) << 32u) |
                      (static_cast<uint64_t>(res) << 16u) |
                      static_cast<uint64_t>(maxSteps & 0xffffu);
    atlas->atlas.assign(static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                            LayerImpostor::kAtlasHeight * 4u, 0u);
    atlas->normalAtlas.assign(
        static_cast<size_t>(LayerImpostor::kNormalAtlasBytes), 0u);
    // Fill the shading atlas with the neutral empty texel (oct center, no
    // foliage mask for solids, full AO).
    for (size_t i = 0; i < atlas->normalAtlas.size(); i += 4u) {
        atlas->normalAtlas[i + 0u] = 128u;
        atlas->normalAtlas[i + 1u] = 128u;
        atlas->normalAtlas[i + 2u] = 0u;
        atlas->normalAtlas[i + 3u] = 255u;
    }

    const float fitExtent = std::max(
        atlas->canonicalHeight,
        atlas->canonicalWidth * LayerImpostor::kWidthMargin);
    const float pxPerUnit =
        static_cast<float>(res) * LayerImpostor::kCellFill /
        std::max(0.01f, fitExtent);
    const float halfRes = 0.5f * static_cast<float>(res);
    const float boundRadius = 0.5f * glm::length(safeMax - safeMin) + 0.02f;
    const float rayDistance = boundRadius + 0.65f;
    const float albedoR = glm::clamp(linearAlbedo.r, 0.0f, 1.0f);
    const float albedoG = glm::clamp(linearAlbedo.g, 0.0f, 1.0f);
    const float albedoB = glm::clamp(linearAlbedo.b, 0.0f, 1.0f);
    const uint32_t steps = std::clamp(maxSteps, 8u, 256u);
    const float eps = std::max(surfaceEpsilon, 1.0e-4f);

    const uint32_t colorTile = LayerImpostor::kTileSize;
    const uint32_t shadeTile = LayerImpostor::kNormalTileSize;

    auto renderView = [&](uint32_t view) {
        const uint32_t column = view % LayerImpostor::kAtlasColumns;
        const uint32_t row = view / LayerImpostor::kAtlasColumns;
        const ViewBasis basis = viewBasis(column, row);

        // Render at `res` resolution with a tight ray segment through the
        // model bounding sphere so misses cost O(1).
        std::vector<uint8_t> color360(static_cast<size_t>(res) * res * 4u, 0u);
        std::vector<float> ao360(static_cast<size_t>(res) * res, 1.0f);
        std::vector<glm::vec3> normal360(static_cast<size_t>(res) * res,
                                         glm::vec3(0.0f, 1.0f, 0.0f));
        for (uint32_t y = 0; y < res; ++y) {
            const float v = (static_cast<float>(y) + 0.5f - halfRes) / pxPerUnit;
            for (uint32_t x = 0; x < res; ++x) {
                const float u = (static_cast<float>(x) + 0.5f - halfRes) / pxPerUnit;
                const float r2 = u * u + v * v;
                if (r2 >= boundRadius * boundRadius) continue;
                const float halfChord = std::sqrt(boundRadius * boundRadius - r2);
                const glm::vec3 lateral = basis.right * u + basis.up * v;
                const glm::vec3 origin = center + lateral + basis.dir * rayDistance;
                const glm::vec3 direction = -basis.dir;
                float t = rayDistance - halfChord;
                const float tEnd = rayDistance + halfChord;
                bool hit = false;
                glm::vec3 hitPoint(0.0f);
                for (uint32_t step = 0; step < steps && t <= tEnd; ++step) {
                    const glm::vec3 p = origin + direction * t;
                    const float d = function.distance(p);
                    if (d <= eps) {
                        hit = true;
                        hitPoint = p;
                        break;
                    }
                    t += std::max(d * 0.9f, eps * 0.5f);
                }
                if (!hit) continue;
                const size_t index = static_cast<size_t>(y) * res + x;
                const glm::vec3 normal = sdfNormal(function, hitPoint,
                                                   std::max(eps * 0.5f, 0.002f),
                                                   basis.dir);
                const float ao = sampleAo(function, hitPoint, normal);
                normal360[index] = normal;
                ao360[index] = ao;
                // Slight canonical height-value breakup keeps the solid
                // billboard from reading as a flat silhouette; the live
                // lighting still comes from the gradient normal.
                const float shade = 0.88f + 0.12f * glm::clamp(normal.y * 0.5f + 0.5f, 0.0f, 1.0f);
                color360[index * 4u + 0u] = quantizeByte(albedoR * shade);
                color360[index * 4u + 1u] = quantizeByte(albedoG * shade);
                color360[index * 4u + 2u] = quantizeByte(albedoB * shade);
                color360[index * 4u + 3u] = 255u;
            }
        }

        // Resample the linear render into the fixed 256 px color tile
        // (coverage-premultiplied) and the 128 px normal/AO tile.
        std::vector<uint8_t> colorTileData(
            static_cast<size_t>(colorTile) * colorTile * 4u, 0u);
        for (uint32_t y = 0; y < colorTile; ++y) {
            for (uint32_t x = 0; x < colorTile; ++x) {
                const float sx = (static_cast<float>(x) + 0.5f) *
                                 static_cast<float>(res) /
                                 static_cast<float>(colorTile) - 0.5f;
                const float sy = (static_cast<float>(y) + 0.5f) *
                                 static_cast<float>(res) /
                                 static_cast<float>(colorTile) - 0.5f;
                const int x0 = std::clamp(static_cast<int>(std::floor(sx)),
                                          0, static_cast<int>(res) - 1);
                const int y0 = std::clamp(static_cast<int>(std::floor(sy)),
                                          0, static_cast<int>(res) - 1);
                const int x1 = std::min(x0 + 1, static_cast<int>(res) - 1);
                const int y1 = std::min(y0 + 1, static_cast<int>(res) - 1);
                const float fx = sx - std::floor(sx);
                const float fy = sy - std::floor(sy);
                float accum[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                for (int j = 0; j < 2; ++j) {
                    for (int i = 0; i < 2; ++i) {
                        const int px = i == 0 ? x0 : x1;
                        const int py = j == 0 ? y0 : y1;
                        const float w = (i == 0 ? 1.0f - fx : fx) *
                                        (j == 0 ? 1.0f - fy : fy);
                        const size_t si = (static_cast<size_t>(py) * res + px) * 4u;
                        const float alpha =
                            static_cast<float>(color360[si + 3u]) / 255.0f;
                        accum[0] += static_cast<float>(color360[si + 0u]) / 255.0f * alpha * w;
                        accum[1] += static_cast<float>(color360[si + 1u]) / 255.0f * alpha * w;
                        accum[2] += static_cast<float>(color360[si + 2u]) / 255.0f * alpha * w;
                        accum[3] += alpha * w;
                    }
                }
                const size_t di = (static_cast<size_t>(y) * colorTile + x) * 4u;
                colorTileData[di + 0u] = quantizeByte(accum[0]);
                colorTileData[di + 1u] = quantizeByte(accum[1]);
                colorTileData[di + 2u] = quantizeByte(accum[2]);
                colorTileData[di + 3u] = quantizeByte(accum[3]);
            }
        }

        std::vector<uint8_t> shadeTileData(
            static_cast<size_t>(shadeTile) * shadeTile * 4u, 0u);
        for (uint32_t y = 0; y < shadeTile; ++y) {
            const uint32_t sy = std::min(
                res - 1u, static_cast<uint32_t>(
                              (static_cast<uint64_t>(y) * res) / shadeTile));
            for (uint32_t x = 0; x < shadeTile; ++x) {
                const uint32_t sx = std::min(
                    res - 1u, static_cast<uint32_t>(
                                  (static_cast<uint64_t>(x) * res) / shadeTile));
                const size_t si = static_cast<size_t>(sy) * res + sx;
                const size_t di = (static_cast<size_t>(y) * shadeTile + x) * 4u;
                if (color360[si * 4u + 3u] == 0u) {
                    shadeTileData[di + 0u] = 128u;
                    shadeTileData[di + 1u] = 128u;
                    shadeTileData[di + 2u] = 0u;
                    shadeTileData[di + 3u] = 255u;
                    continue;
                }
                const glm::vec2 oct = encodeOctahedral(normal360[si]);
                shadeTileData[di + 0u] = quantizeByte(oct.x);
                shadeTileData[di + 1u] = quantizeByte(oct.y);
                shadeTileData[di + 2u] = 0u;
                shadeTileData[di + 3u] = quantizeByte(ao360[si]);
            }
        }

        const size_t dstX = static_cast<size_t>(column) * colorTile;
        const size_t dstY = static_cast<size_t>(row) * colorTile;
        for (uint32_t y = 0; y < colorTile; ++y) {
            const size_t dstRow = ((dstY + y) * LayerImpostor::kAtlasWidth +
                                   dstX) * 4u;
            std::memcpy(atlas->atlas.data() + dstRow,
                        colorTileData.data() + static_cast<size_t>(y) * colorTile * 4u,
                        static_cast<size_t>(colorTile) * 4u);
        }
        const size_t shadeDstX = static_cast<size_t>(column) * shadeTile;
        const size_t shadeDstY = static_cast<size_t>(row) * shadeTile;
        for (uint32_t y = 0; y < shadeTile; ++y) {
            const size_t dstRow = ((shadeDstY + y) *
                                   LayerImpostor::kNormalAtlasWidth +
                                   shadeDstX) * 4u;
            std::memcpy(atlas->normalAtlas.data() + dstRow,
                        shadeTileData.data() + static_cast<size_t>(y) * shadeTile * 4u,
                        static_cast<size_t>(shadeTile) * 4u);
        }
    };

    uint32_t workers = std::thread::hardware_concurrency();
    workers = std::clamp(workers == 0u ? 1u : workers, 1u, 4u);
    workers = std::min(workers, LayerImpostor::kViewCount);
    std::vector<std::thread> threads;
    threads.reserve(workers);
    for (uint32_t w = 0; w < workers; ++w) {
        threads.emplace_back([&, w]() {
            for (uint32_t view = w; view < LayerImpostor::kViewCount;
                 view += workers) {
                renderView(view);
            }
        });
    }
    for (std::thread& t : threads) t.join();

    atlas->mips.clear();
    atlas->mips.reserve(LayerImpostor::kMipLevels - 1u);
    for (uint32_t level = 1; level < LayerImpostor::kMipLevels; ++level) {
        const uint32_t srcWidth = LayerImpostor::mipWidth(level - 1u);
        const uint32_t srcHeight = LayerImpostor::mipHeight(level - 1u);
        const std::vector<uint8_t>& src =
            level == 1u ? atlas->atlas : atlas->mips[level - 2u];
        atlas->mips.push_back(downsampleMip(
            src, srcWidth, srcHeight, LayerImpostor::mipWidth(level),
            LayerImpostor::mipHeight(level)));
    }
    return atlas;
}
