#include "TreeImpostor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include "LandBrush.hpp"
#include "GrassPlacement.hpp"
#include "SceneMaterialTable.hpp"
#include "../math/HeightMap.hpp"
#include "../math/geometry/BoundingBox.hpp"
#include "../tree/TreeHandler.hpp"

namespace treeimpostor {
namespace {

constexpr float kTwoPi = 6.28318530717958647692f;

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

struct ViewBasis {
    glm::vec3 right{1.0f, 0.0f, 0.0f};
    glm::vec3 up{0.0f, 1.0f, 0.0f};
    glm::vec3 dir{0.0f, 0.0f, 1.0f}; // tree -> camera
};

ViewBasis viewBasis(uint32_t column, uint32_t row) {
    ViewBasis b{};
    const float theta = static_cast<float>(column) * (kTwoPi / 8.0f);
    const float pitch = row == 0 ? glm::radians(8.0f) : glm::radians(35.0f);
    const float cp = std::cos(pitch);
    b.dir = glm::vec3(std::cos(theta) * cp, std::sin(pitch), std::sin(theta) * cp);
    b.dir = safeNormalize(b.dir, glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::vec3 forward = -b.dir;
    b.right = safeNormalize(glm::cross(forward, glm::vec3(0.0f, 1.0f, 0.0f)),
                            glm::vec3(1.0f, 0.0f, 0.0f));
    b.up = glm::cross(b.right, forward);
    return b;
}

void drawDisk(std::vector<uint8_t>& cell, std::vector<float>& depth, int tile,
              float cx, float cy, float rx, float ry, float z,
              const glm::vec3& color, float alpha) {
    if (rx < 0.5f) rx = 0.5f;
    if (ry < 0.5f) ry = 0.5f;
    const int x0 = std::max(0, static_cast<int>(std::floor(cx - rx)));
    const int x1 = std::min(tile - 1, static_cast<int>(std::ceil(cx + rx)));
    const int y0 = std::max(0, static_cast<int>(std::floor(cy - ry)));
    const int y1 = std::min(tile - 1, static_cast<int>(std::ceil(cy + ry)));
    const float invRx2 = 1.0f / (rx * rx);
    const float invRy2 = 1.0f / (ry * ry);
    const uint8_t r = static_cast<uint8_t>(glm::clamp(color.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint8_t g = static_cast<uint8_t>(glm::clamp(color.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint8_t b = static_cast<uint8_t>(glm::clamp(color.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint8_t a = static_cast<uint8_t>(glm::clamp(alpha, 0.0f, 1.0f) * 255.0f + 0.5f);
    for (int y = y0; y <= y1; ++y) {
        const float dy = (static_cast<float>(y) + 0.5f - cy);
        for (int x = x0; x <= x1; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f - cx);
            if (dx * dx * invRx2 + dy * dy * invRy2 > 1.0f) continue;
            const size_t i = static_cast<size_t>(y) * tile + static_cast<size_t>(x);
            if (z <= depth[i]) continue;
            depth[i] = z;
            cell[i * 4 + 0] = r;
            cell[i * 4 + 1] = g;
            cell[i * 4 + 2] = b;
            cell[i * 4 + 3] = a;
        }
    }
}

void drawBranch(std::vector<uint8_t>& cell, std::vector<float>& depth, int tile,
                const glm::vec2& a, const glm::vec2& b, float za, float zb,
                float radius, const glm::vec3& color) {
    const glm::vec2 ab = b - a;
    const float len2 = glm::dot(ab, ab);
    if (len2 < 1e-6f) {
        drawDisk(cell, depth, tile, a.x, a.y, radius, radius, 0.5f * (za + zb), color, 1.0f);
        return;
    }
    const float r = std::max(0.65f, radius);
    const int x0 = std::max(0, static_cast<int>(std::floor(std::min(a.x, b.x) - r)));
    const int x1 = std::min(tile - 1, static_cast<int>(std::ceil(std::max(a.x, b.x) + r)));
    const int y0 = std::max(0, static_cast<int>(std::floor(std::min(a.y, b.y) - r)));
    const int y1 = std::min(tile - 1, static_cast<int>(std::ceil(std::max(a.y, b.y) + r)));
    const uint8_t cr = static_cast<uint8_t>(glm::clamp(color.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint8_t cg = static_cast<uint8_t>(glm::clamp(color.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint8_t cb = static_cast<uint8_t>(glm::clamp(color.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    const float r2 = r * r;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const glm::vec2 p(static_cast<float>(x) + 0.5f,
                              static_cast<float>(y) + 0.5f);
            float t = glm::dot(p - a, ab) / len2;
            t = glm::clamp(t, 0.0f, 1.0f);
            const glm::vec2 closest = a + ab * t;
            const glm::vec2 d = p - closest;
            if (glm::dot(d, d) > r2) continue;
            const size_t i = static_cast<size_t>(y) * tile + static_cast<size_t>(x);
            const float z = glm::mix(za, zb, t);
            if (z <= depth[i]) continue;
            depth[i] = z;
            cell[i * 4 + 0] = cr;
            cell[i * 4 + 1] = cg;
            cell[i * 4 + 2] = cb;
            cell[i * 4 + 3] = 255;
        }
    }
}

glm::vec3 foliageColor(const tree::FoliageParameters& f, float tint, uint32_t seed) {
    const glm::vec3 rgb = glm::mix(f.primaryColor, f.secondaryColor,
                                   glm::clamp(tint, 0.0f, 1.0f));
    // The generated tree stores normalized colors; keep them readable against
    // the terrain by lifting the very dark primary with a little ambient.
    const float shade = 0.82f + 0.22f * hash01(seed);
    return glm::clamp(rgb * shade + glm::vec3(0.02f), glm::vec3(0.0f),
                      glm::vec3(1.0f));
}

} // namespace

std::vector<Spot> findBiomeSpots(const HeightMap& heightMap,
                                 const BoundingBox& mapBox,
                                 size_t maxSpots) {
    std::vector<Spot> out;
    if (maxSpots == 0) return out;

    constexpr float kMinSpacing = 320.0f;
    const uint64_t grassMask = sceneGrassBrushMask();

    const glm::vec3 mapMin = mapBox.getMin();
    const glm::vec3 mapMax = mapBox.getMax();
    const float margin = 384.0f;
    const float step = 192.0f;

    std::vector<Spot> all;
    all.reserve(512);

    const int nx = std::max(1, static_cast<int>((mapMax.x - mapMin.x - 2.0f * margin) / step));
    const int nz = std::max(1, static_cast<int>((mapMax.z - mapMin.z - 2.0f * margin) / step));

    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const uint32_t h = hashU32(static_cast<uint32_t>(ix) * 73856093u ^
                                       static_cast<uint32_t>(iz) * 19349663u);
            const float jx = hash01(h ^ 0x68bc21ebu);
            const float jz = hash01(h ^ 0x02e5be93u);
            const float x = mapMin.x + margin + (static_cast<float>(ix) + jx) * step;
            const float z = mapMin.z + margin + (static_cast<float>(iz) + jz) * step;
            if (x > mapMax.x - margin || z > mapMax.z - margin) continue;

            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            if (column.normal.y < 0.985f) continue;
            const glm::vec3 position(x, column.height, z);
            const int material = landbrush::materialIndex(position, column.normal);
            if (!grass::isGrassMaterial(grassMask, material)) continue;

            Spot spot;
            spot.position = position;
            spot.normal = column.normal;
            spot.material = material;
            spot.yaw = hash01(h ^ 0x5bd1e995u) * kTwoPi;
            spot.scale = 0.80f + 0.40f * hash01(h ^ 0x1b873593u);

            all.push_back(spot);
        }
    }

    if (all.empty()) return out;

    // Farthest-point sampling: start near the map centre and repeatedly add
    // the grass-bearing candidate whose nearest selected tree is farthest
    // away. This spreads the instances across the map and across biome bands
    // instead of taking the first scan-row candidates (which all sit in one
    // corner of the height field).
    const glm::vec3 mapCenter = mapBox.getCenter();
    size_t first = 0;
    float bestCenterDist = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < all.size(); ++i) {
        const float d = glm::distance(all[i].position, mapCenter);
        if (d < bestCenterDist) {
            bestCenterDist = d;
            first = i;
        }
    }
    std::vector<bool> selected(all.size(), false);
    selected[first] = true;
    out.push_back(all[first]);

    while (out.size() < maxSpots) {
        size_t bestIndex = all.size();
        float bestScore = -1.0f;
        for (size_t i = 0; i < all.size(); ++i) {
            if (selected[i]) continue;
            float nearest = std::numeric_limits<float>::infinity();
            for (const Spot& chosen : out) {
                nearest = std::min(nearest,
                                   glm::distance(chosen.position, all[i].position));
            }
            // Tie-break deterministically by candidate order.
            if (nearest > bestScore) {
                bestScore = nearest;
                bestIndex = i;
            }
        }
        if (bestIndex >= all.size() || bestScore < kMinSpacing) break;
        selected[bestIndex] = true;
        out.push_back(all[bestIndex]);
    }

    return out;
}

std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed) {
    const auto segments = handler.segments();
    const auto& foliage = handler.generator.foliage;
    if (segments.empty() && foliage.empty()) return nullptr;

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

    const float canonicalHeight = std::max(0.01f, boundsMax.y - boundsMin.y);
    const float canonicalWidth = std::max(
        boundsMax.x - boundsMin.x, boundsMax.z - boundsMin.z);
    const glm::vec3 center(0.5f * (boundsMin.x + boundsMax.x),
                           0.5f * (boundsMin.y + boundsMax.y),
                           0.5f * (boundsMin.z + boundsMax.z));

    auto asset = std::make_shared<LayerImpostor>();
    asset->canonicalHeight = canonicalHeight;
    asset->canonicalWidth = std::max(0.01f, canonicalWidth);
    asset->revision = static_cast<uint64_t>(seed) << 32 | handler.stats.nodes;
    asset->atlas.assign(static_cast<size_t>(LayerImpostor::kAtlasWidth) *
                            LayerImpostor::kAtlasHeight * 4u, 0u);

    const int tile = static_cast<int>(LayerImpostor::kTileSize);
    const float fitExtent = std::max(canonicalHeight, canonicalWidth);
    const float pxPerUnit = static_cast<float>(tile) * 0.78f / std::max(0.01f, fitExtent);

    const glm::vec3 barkColor(0.30f, 0.21f, 0.13f);

    std::vector<uint8_t> cell(static_cast<size_t>(tile) * tile * 4u);
    std::vector<float> depth(static_cast<size_t>(tile) * tile);

    for (uint32_t view = 0; view < LayerImpostor::kViewCount; ++view) {
        const uint32_t column = view % LayerImpostor::kAtlasColumns;
        const uint32_t row = view / LayerImpostor::kAtlasColumns;
        const ViewBasis basis = viewBasis(column, row);

        std::fill(cell.begin(), cell.end(), 0u);
        std::fill(depth.begin(), depth.end(), -std::numeric_limits<float>::max());

        auto project = [&](const glm::vec3& p, float& px, float& py, float& pz) {
            const glm::vec3 d = p - center;
            px = static_cast<float>(tile) * 0.5f + glm::dot(d, basis.right) * pxPerUnit;
            py = static_cast<float>(tile) * 0.5f - glm::dot(d, basis.up) * pxPerUnit;
            pz = glm::dot(d, basis.dir);
        };

        // Foliage first: it is the bulk silhouette, branches fill the visible
        // gaps near the trunk. The depth buffer keeps the order independent.
        uint32_t clusterIndex = 0;
        for (const auto& cluster : foliage) {
            float cx, cy, cz;
            project(cluster.center, cx, cy, cz);
            const float r = std::max({cluster.halfX, cluster.halfY, cluster.halfZ});
            const float sx = r * pxPerUnit;
            drawDisk(cell, depth, tile, cx, cy, sx, sx * 0.92f, cz,
                     foliageColor(handler.params.foliage, cluster.tint,
                                  seed + clusterIndex * 131u),
                     1.0f);
            ++clusterIndex;
        }

        uint32_t segmentIndex = 0;
        for (const auto& seg : segments) {
            float ax, ay, az, bx, by, bz;
            project(seg.start, ax, ay, az);
            project(seg.end, bx, by, bz);
            const float radius = std::max(seg.r1, seg.r2) * pxPerUnit;
            const float shade = 0.78f + 0.22f * hash01(seed + segmentIndex * 977u);
            drawBranch(cell, depth, tile, glm::vec2(ax, ay), glm::vec2(bx, by),
                       az, bz, radius, barkColor * shade);
            ++segmentIndex;
        }

        const size_t dstX = static_cast<size_t>(column) * tile;
        const size_t dstY = static_cast<size_t>(row) * tile;
        for (int y = 0; y < tile; ++y) {
            const size_t srcRow = static_cast<size_t>(y) * tile * 4u;
            const size_t dstRow = ((dstY + static_cast<size_t>(y)) *
                                   LayerImpostor::kAtlasWidth + dstX) * 4u;
            std::memcpy(asset->atlas.data() + dstRow,
                        cell.data() + srcRow, static_cast<size_t>(tile) * 4u);
        }
    }

    asset->instances.reserve(spots.size());
    const float safeWorldHeight = std::max(1.0f, worldHeight);
    for (const Spot& spot : spots) {
        LayerImpostorInstance instance;
        instance.position = spot.position;
        instance.normal = spot.normal;
        instance.yaw = spot.yaw;
        instance.scale = safeWorldHeight * spot.scale / canonicalHeight;
        instance.tint = glm::vec3(1.0f);
        asset->instances.push_back(instance);
    }
    return asset;
}

} // namespace treeimpostor
