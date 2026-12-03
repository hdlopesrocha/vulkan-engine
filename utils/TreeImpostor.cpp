#include "TreeImpostor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <iterator>
#include <limits>

#include "LandBrush.hpp"
#include "GrassPlacement.hpp"
#include "SceneMaterialTable.hpp"
#include "../math/HeightMap.hpp"
#include "../math/geometry/BoundingSphere.hpp"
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

namespace {

struct ForestCell {
    int ix = 0;
    int iz = 0;
    glm::vec2 xz{0.0f};
    float score = 0.0f;
    int material = -1;
};

// Low-frequency forest potential: broad grove regions with smaller clearings
// and a little edge detail. The map is 8 km wide, so the dominant wavelength
// gives patches roughly 200-400 m across instead of one tree per hill. Each
// family passes its own offset so the three grove fields are independent.
float forestNoise(const glm::vec2& xz, const glm::vec2& offset) {
    const glm::vec2 p = xz + offset;
    const float broad = grass::perlin2(p * 0.0032f + glm::vec2(3.1f, -8.7f));
    const float mid = grass::perlin2(p * 0.0105f + glm::vec2(-11.3f, 5.9f));
    const float fine = grass::perlin2(p * 0.0310f + glm::vec2(7.7f, 21.4f));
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
                              std::vector<glm::vec2>& occupiedCenters) {
    FamilyForest layout;
    layout.family = family;
    if (maxTrees == 0) return layout;

    constexpr float kMargin = 384.0f;
    constexpr float kCellSize = 64.0f;
    constexpr float kPatchThreshold = 0.10f;
    constexpr float kForestCoreRadius = 220.0f;
    constexpr size_t kMaxPatches = 10;
    constexpr size_t kMinPatchCells = 3;
    constexpr size_t kMaxTreesPerPatch = 24;
    constexpr float kMinTreeSpacing = 26.0f;
    constexpr float kFamilySeparation = 460.0f;

    const treebiome::PlacementProfile profile =
        treebiome::placementProfile(family);

    const float innerRadius = std::max(0.0f, mapVolume.radius - kMargin);
    const glm::vec2 mapCenterXZ(mapVolume.center.x, mapVolume.center.z);
    const float innerMinX = mapVolume.center.x - innerRadius;
    const float innerMinZ = mapVolume.center.z - innerRadius;
    const float innerMaxX = mapVolume.center.x + innerRadius;
    const float innerMaxZ = mapVolume.center.z + innerRadius;
    if (innerMaxX <= innerMinX || innerMaxZ <= innerMinZ) return layout;

    const int nx = std::max(1, static_cast<int>((innerMaxX - innerMinX) / kCellSize));
    const int nz = std::max(1, static_cast<int>((innerMaxZ - innerMinZ) / kCellSize));
    const size_t gridSize = static_cast<size_t>(nx) * static_cast<size_t>(nz);
    const uint64_t grassMask = sceneGrassBrushMask();

    std::vector<ForestCell> cells;
    cells.reserve(gridSize / 4);
    std::vector<int> gridToCell(gridSize, -1);

    // Coarse pass: find the grass-bearing grove cells. The coarse grid keeps
    // patch discovery cheap; the actual tree positions are jittered afterwards.
    for (int iz = 0; iz < nz; ++iz) {
        for (int ix = 0; ix < nx; ++ix) {
            const float x = innerMinX + (static_cast<float>(ix) + 0.5f) * kCellSize;
            const float z = innerMinZ + (static_cast<float>(iz) + 0.5f) * kCellSize;
            const glm::vec2 offset(x - mapCenterXZ.x, z - mapCenterXZ.y);
            if (glm::dot(offset, offset) > innerRadius * innerRadius) continue;
            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            // Reject steep slopes and rock/snow bands; materialIndex already
            // resolves the grass-band height range for us.
            if (column.normal.y < 0.985f) continue;

            const glm::vec3 position(x, column.height, z);
            if (!mapVolume.contains(position)) continue;
            const int material = landbrush::materialIndex(position, column.normal);
            if (!grass::isGrassMaterial(grassMask, material)) continue;
            if (!treebiome::allowsMaterial(profile, material)) continue;

            const float score =
                forestNoise(glm::vec2(x, z), profile.noiseOffset) +
                treebiome::materialBias(profile, material);
            if (score < kPatchThreshold) continue;

            const int cellIndex = static_cast<int>(cells.size());
            cells.push_back(ForestCell{ix, iz, glm::vec2(x, z), score, material});
            gridToCell[static_cast<size_t>(iz) * nx + ix] = cellIndex;
        }
    }

    if (cells.empty()) return layout;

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
            int materialCounts[64] = {};
            for (size_t idx : patch.cellIndices) {
                const ForestCell& cell = cells[idx];
                centroid += cell.xz;
                scoreSum += cell.score;
                if (cell.material >= 0 && cell.material < 64)
                    ++materialCounts[cell.material];
            }
            const float inv = 1.0f / static_cast<float>(patch.cellIndices.size());
            patch.center = centroid * inv;
            patch.meanScore = scoreSum * inv;
            patch.material =
                static_cast<int>(std::max_element(std::begin(materialCounts),
                                                  std::end(materialCounts)) -
                                 std::begin(materialCounts));
            patch.radius = 0.0f;
            for (size_t idx : patch.cellIndices) {
                patch.radius = std::max(
                    patch.radius, glm::distance(patch.center, cells[idx].xz));
            }
            patch.radius += kCellSize * 0.75f;

            // Keep the stamped trees in a compact core instead of spreading
            // them over the whole connected component: a large biome blob can
            // be hundreds of metres across, and scattering the quota over all
            // of it produces isolated trees, not a forest.
            patch.coreRadius = std::min(patch.radius, kForestCoreRadius);
            patch.coreCellIndices.reserve(patch.cellIndices.size());
            for (size_t idx : patch.cellIndices) {
                if (glm::distance(patch.center, cells[idx].xz) <=
                    patch.coreRadius) {
                    patch.coreCellIndices.push_back(idx);
                }
            }
            if (patch.coreCellIndices.size() < kMinPatchCells) {
                patch.coreCellIndices = patch.cellIndices;
                patch.coreRadius = patch.radius;
            }

            // Bigger groves with a stronger potential are selected first.
            patch.weight = static_cast<float>(patch.cellIndices.size()) *
                           (0.5f + std::max(0.0f, patch.meanScore));
            candidates.push_back(std::move(patch));
        }
    }

    if (candidates.empty()) return layout;

    std::sort(candidates.begin(), candidates.end(),
              [](const PatchCandidate& a, const PatchCandidate& b) {
                  return a.weight > b.weight;
              });

    // Concentrate the budget into a few compact groves. A 12-tree stand is
    // dense at the 90-155 m family heights; splitting the same budget over many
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
    int perMaterial[64] = {};
    for (size_t i = 0; i < candidates.size() && selected.size() < maxPatchCount; ++i) {
        const int material = candidates[i].material;
        if (material < 0 || material >= 64 || perMaterial[material] >= 2) continue;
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

    // Equal tree budget per selected grove. Selecting patches by potential
    // already spreads them across the map; weighting the quota again would
    // starve the smaller groves and make them read as isolated trees.
    std::vector<size_t> quotas(selected.size(), 0);
    {
        const size_t base = maxTrees / selected.size();
        size_t remainder = maxTrees % selected.size();
        for (size_t i = 0; i < selected.size(); ++i) {
            size_t quota = base + (remainder > 0 ? 1u : 0u);
            if (remainder > 0) --remainder;
            quotas[i] = std::min(quota, kMaxTreesPerPatch);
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
            const size_t pick =
                static_cast<size_t>(nextRandom(rng)) % candidate.coreCellIndices.size();
            const ForestCell& cell = cells[candidate.coreCellIndices[pick]];
            const float x = cell.xz.x + (random01(rng) - 0.5f) * kCellSize;
            const float z = cell.xz.y + (random01(rng) - 0.5f) * kCellSize;

            const HeightFieldColumn column = heightMap.sampleColumn(x, z);
            if (column.normal.y < 0.985f) continue;
            const glm::vec3 position(x, column.height, z);
            if (!mapVolume.contains(position)) continue;
            const int material = landbrush::materialIndex(position, column.normal);
            if (!grass::isGrassMaterial(grassMask, material)) continue;
            if (!treebiome::allowsMaterial(profile, material)) continue;
            // Stay inside the grove envelope; the softened threshold keeps a
            // natural ragged edge instead of a hard noise contour.
            if (forestNoise(glm::vec2(x, z), profile.noiseOffset) +
                    treebiome::materialBias(profile, material) <
                kPatchThreshold * 0.65f) {
                continue;
            }

            bool tooClose = false;
            for (const glm::vec3& other : accepted) {
                const glm::vec2 delta(other.x - x, other.z - z);
                if (glm::dot(delta, delta) < kMinTreeSpacing * kMinTreeSpacing) {
                    tooClose = true;
                    break;
                }
            }
            if (tooClose) continue;

            Spot spot;
            spot.position = position;
            spot.normal = column.normal;
            spot.material = material;
            spot.yaw = random01(rng) * kTwoPi;
            spot.scale = 0.80f + 0.40f * random01(rng);
            // Mix the three generations inside every grove. The patch-index
            // phase keeps the first tree from always being generation 0.
            spot.generation = static_cast<int>(
                (placed + layout.patches.size() * 2u) % treebiome::kGenerations);
            layout.spots.push_back(spot);
            accepted.push_back(spot.position);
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
                              size_t treesPerFamily) {
    ForestLayout layout{};
    std::vector<glm::vec2> occupiedCenters;
    occupiedCenters.reserve(treebiome::kFamilyCount * 4);
    for (size_t family = 0; family < treebiome::kFamilyCount; ++family) {
        layout[family] = findFamilyForest(
            heightMap, mapVolume, static_cast<treebiome::Family>(family),
            treesPerFamily, occupiedCenters);
    }
    return layout;
}

std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed,
                                    const glm::vec3& barkColor) {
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
