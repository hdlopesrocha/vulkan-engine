#include "src/app/controllers/VegetationSampler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <set>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/world/scenes/Scene.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/world/vegetation/GrassPlacement.hpp"
#include "src/geometry/octree/terrain/LandBrush.hpp"
#include "src/world/vegetation/VegetationClump.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/linear/LinearFeatureNetwork.hpp"
#include "src/world/ecosystem/EcosystemField.hpp"
#include "src/world/ecology/EcologicalRenderSnapshot.hpp"

namespace app {

bool buildVegetationSamples(
        const OctreeRaymarchTable& table,
        const std::shared_ptr<const std::vector<VegetationBucket>>& previous,
        const RaymarchDirtyRegion& dirty, bool scoped,
        std::shared_ptr<const std::vector<VegetationBucket>>& bucketsOut,
        size_t& totalSamples, size_t& grassPatches, size_t& sampledPatches,
        size_t& dirtyBuckets, size_t& replacedBuckets, bool& reusedPrevious,
        const MaterialVegetationContext* vegetation,
        const VegetationDensityField* densityField,
        const LinearFeatureNetwork* linearFeatures,
        const EcosystemField* ecosystemField,
        const EcologicalRenderSnapshot* ecologicalSnapshot,
        const std::array<uint64_t, 2>* grassMaskOverride,
        std::span<const uint32_t> extraGrassMaterials) {
    (void)dirty;
    totalSamples = 0;
    grassPatches = 0;
    sampledPatches = 0;
    dirtyBuckets = 0;
    replacedBuckets = 0;
    reusedPrevious = false;

    constexpr float kBucketSize = 512.0f;
    constexpr size_t kMaxSamples = 4'000'000;
    // Same placement rule as grass::kDensity (area-weighted slots), scaled up
    // for a denser field: the original 1-per-100-area-unit rate.
    constexpr float kDensity = 0.04f;
    constexpr uint32_t kMaxPerPatch = 2048;
    const auto grassMask =
        grassMaskOverride ? *grassMaskOverride : sceneGrassBrushMask();
    const auto isGrassMaterialForScene = [&](int material) {
        if (grass::isGrassMaterial(grassMask, material)) return true;
        // Procedural brushes carry the MSB flag; compare the base material so
        // dedicated stadium grass bases (229/230) match regardless of MSB.
        const int base = brushBaseIndex(material);
        for (uint32_t extra : extraGrassMaterials)
            if (base == static_cast<int>(extra)) return true;
        return false;
    };

    using ChunkCoord = std::array<int32_t, 3>;
    struct ChunkCoordHash {
        size_t operator()(const ChunkCoord& c) const noexcept {
            // FNV-1a over the three coordinates; the bucket map itself stays
            // an unordered map, the published vector is sorted by nid.
            uint64_t h = 1469598103934665603ull;
            for (int32_t v : c) {
                h ^= static_cast<uint32_t>(v);
                h *= 1099511628211ull;
            }
            return static_cast<size_t>(h);
        }
    };
    struct ScratchBucket {
        std::vector<glm::vec3> positions;
        std::vector<glm::vec3> normals;
        std::vector<int> brushes;
        std::vector<float> densities;
    };
    using ScratchMap = std::unordered_map<ChunkCoord, ScratchBucket, ChunkCoordHash>;

    auto chunkOf = [](const glm::vec3& p) -> ChunkCoord {
        return ChunkCoord{
            static_cast<int32_t>(std::floor(p.x / kBucketSize)),
            static_cast<int32_t>(std::floor(p.y / kBucketSize)),
            static_cast<int32_t>(std::floor(p.z / kBucketSize))};
    };
    auto nidOf = [](const ChunkCoord& c) -> uint64_t {
        // Preserved from the original spatial hash so existing renderer chunk
        // ids (and their per-chunk seeds) do not change.
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(c[0])) * 73856093ull) ^
            (static_cast<uint64_t>(static_cast<uint32_t>(c[1])) * 19349663ull) ^
            (static_cast<uint64_t>(static_cast<uint32_t>(c[2])) * 83492791ull);
        return key != 0 ? key : 1ull;
    };
    auto cubeOfBucket = [](const ChunkCoord& c, glm::vec3& mn, glm::vec3& mx) {
        mn = glm::vec3(c[0], c[1], c[2]) * kBucketSize;
        mx = mn + glm::vec3(kBucketSize);
    };

    auto makePublished = [&](ScratchMap& buckets) {
        auto out = std::make_shared<std::vector<VegetationBucket>>();
        out->reserve(buckets.size());
        for (auto& kv : buckets) {
            if (kv.second.positions.empty()) continue;
            VegetationBucket bucket;
            bucket.chunk = kv.first;
            bucket.nid = nidOf(kv.first);
            auto payload = std::make_shared<VegetationBucketData>();
            payload->positions = std::move(kv.second.positions);
            payload->normals = std::move(kv.second.normals);
            payload->brushes = std::move(kv.second.brushes);
            payload->densities = std::move(kv.second.densities);
            bucket.data = std::move(payload);
            out->push_back(std::move(bucket));
        }
        std::sort(out->begin(), out->end(),
                  [](const VegetationBucket& a, const VegetationBucket& b) {
                      return a.nid < b.nid;
                  });
        return out;
    };

    if (table.nodes.empty() || table.layerRoots.empty()) {
        bucketsOut = std::make_shared<const std::vector<VegetationBucket>>();
        return true;
    }

    // Emits every grass sample of one stored node. The callback receives the
    // sample's 512 m bucket coordinate and returns whether it was stored; the
    // global cap only advances for accepted samples, mirroring the original
    // per-layer/per-node walk order for a full rebuild.
    auto emitNode = [&](const OctreeRaymarchNode& rec, uint32_t nodeIndex,
                        size_t& total, size_t limit, size_t& patches,
                        size_t& sampled, bool& hitLimit, auto&& accept) {
        const uint32_t childMask = static_cast<uint32_t>(rec.hsv1.w + 0.5f);
        const bool leaf = (rec.meta.w & OctreeRaymarchTable::FLAG_LEAF) != 0;
        // Interior nodes are covered by their stored surface children.
        if (!leaf && childMask != 0) return;

        const float size = rec.cubeMinSize.w;
        if (!(size > 0.0f)) return;
        const BoundingCube cube(glm::vec3(rec.cubeMinSize), size);

        float sdf[8];
        for (int c = 0; c < 4; ++c) { sdf[c] = rec.sdf0[c]; sdf[c + 4] = rec.sdf1[c]; }
        if (SDF::eval(sdf) != SpaceType::Surface) return;

        const glm::vec3 p = SDF::getPosition(sdf, cube);
        glm::vec3 n = SDF::getNormalFromPosition(sdf, cube, p);
        const float n2 = glm::dot(n, n);
        if (!(n2 > 1e-8f)) return;
        n *= 1.0f / std::sqrt(n2);

        const int material = landbrush::resolveVertexMaterial(rec.meta.z, p, n);
        // Original creation rule: only blade-bearing grass-biome materials
        // seed tufts (sceneGrassBrushMask). Rock/snow/painted surfaces stay
        // bare instead of being covered uniformly.
        if (!isGrassMaterialForScene(material)) return;
        if (n.y < 0.35f) return; // cliffs stay bare

        // Material-driven density: the same two-level blend the terrain
        // shader renders decides how much grass this patch can carry. A
        // grass->rock transition therefore thins out instead of ending at a
        // hard material boundary. Evaluated once per node, not per blade.
        float vegetationFactor = 1.0f;
        if (vegetation != nullptr && material >= 0) {
            vegetationFactor = vegetation->sampleAt(
                static_cast<uint32_t>(material), p, n).density.x;
        }
        const bool environmental = densityField != nullptr &&
                                   densityField->valid();
        const bool ecologicalActive = ecologicalSnapshot != nullptr &&
                                      ecologicalSnapshot->valid();
        const bool ecosystemActive = ecosystemField != nullptr &&
                                     ecosystemField->valid() &&
                                     !ecologicalActive;
        const bool fieldPlacement = environmental || ecosystemActive ||
                                    ecologicalActive;
        const bool fieldClearance =
            environmental && densityField->hasFeatureClearance();
        const bool directClearance =
            !fieldClearance && linearFeatures != nullptr &&
            linearFeatures->valid();
        VegetationDensitySample environmentSample;
        if (environmental) {
            if (!densityField->sampleLayerMaximum(
                    p.x, p.z, VegetationLayer::Grass, environmentSample) ||
                !environmentSample.valid || !environmentSample.enabled ||
                environmentSample.intrinsicDensity <= 0.001f) {
                return;
            }
            vegetationFactor *= std::clamp(
                environmentSample.intrinsicDensity, 0.0f, 1.0f);
        }
        EcosystemSpeciesSample ecosystemSample;
        if (ecosystemActive || ecologicalActive) {
            const bool ok = ecologicalActive
                ? ecologicalSnapshot->sampleGroundCover(p.x, p.z,
                                                         ecosystemSample)
                : ecosystemField->sampleGroundCover(p.x, p.z, ecosystemSample);
            if (!ok || !ecosystemSample.valid || ecosystemSample.density <= 0.001f)
                return;
            const float ecoDensity = environmental
                ? std::clamp(ecosystemSample.placementMultiplier, 0.0f, 1.0f)
                : std::clamp(ecosystemSample.density, 0.0f, 1.0f);
            if (ecoDensity <= 0.001f) return;
            vegetationFactor *= ecoDensity;
        }
        float nodeClearance = 1.0f;
        if (directClearance) {
            nodeClearance = linearFeatures->vegetationClearanceAt(p.x, p.z);
            if (nodeClearance <= 0.001f) return;
            vegetationFactor *= nodeClearance;
        }
        if (vegetationFactor <= 0.001f) return;

        // World-space seed for environmental sampling so node/table order and
        // chunk rebuild history cannot change emitted tuft positions.
        const glm::vec3 cubeMin(cube.getMin());
        const uint32_t placementSeed = environmental
            ? densityField->config().seed
            : (ecologicalActive ? ecologicalSnapshot->seed()
               : ecosystemActive ? ecosystemField->config().seed : 0u);
        uint32_t rng = fieldPlacement
            ? (placementSeed ^
               grass::posHash(cubeMin + glm::vec3(0.5f * size)) ^
               static_cast<uint32_t>(std::lround(size * 8.0f)) * 2654435761u)
            : (static_cast<uint32_t>(nodeIndex * 2654435761u) ^ 0x9e3779b9u);

        // One sample per ~kDensity of the patch footprint, capped so a
        // coarse flat leaf cannot monopolise the instance budget.
        const float area = size * size * glm::clamp(n.y, 0.0f, 1.0f);
        const double expected =
            static_cast<double>(area) * kDensity * vegetationFactor;
        uint32_t count = 0;
        if (fieldPlacement) {
            // Allow zero samples / stochastic rounding so low suitability
            // actually thins patches instead of forcing one tuft per node.
            count = static_cast<uint32_t>(std::floor(expected));
            const float fractional =
                static_cast<float>(expected - static_cast<double>(count));
            if (grass::randFloat(rng) < fractional) ++count;
            if (count > kMaxPerPatch) count = kMaxPerPatch;
            if (count == 0u) return;
        } else {
            count = static_cast<uint32_t>(std::lround(expected));
            count = std::clamp(count, 1u, kMaxPerPatch);
        }
        ++patches;
        ++sampled;

        const glm::vec3 cellMin(cube.getMin());
        const float cellMaxY = cube.getMax().y;
        const auto sdfAt = [&](float x, float y, float z) {
            return SDF::interpolate(sdf, glm::vec3(x, y, z), cube);
        };
        for (uint32_t k = 0; k < count; ++k) {
            if (total >= limit) { hitLimit = true; return; }
            const float fx = grass::randFloat(rng);
            const float fz = grass::randFloat(rng);
            const float x = cellMin.x + fx * size;
            const float z = cellMin.z + fz * size;

            // Vertical crossing inside this surface cell: bisect the
            // trilinear field so blades sit on the real SDF surface
            // instead of the patch-centre plane.
            float lo = cellMin.y, hi = cellMaxY;
            float flo = sdfAt(x, lo, z);
            float fhi = sdfAt(x, hi, z);

            if (flo * fhi > 0.0f) continue; // no surface in this column

            for (int it = 0; it < 12; ++it) {
                const float mid = 0.5f * (lo + hi);
                const float fm = sdfAt(x, mid, z);
                if (flo * fm <= 0.0f) { hi = mid; fhi = fm; }
                else { lo = mid; flo = fm; }
            }
            const float y = 0.5f * (lo + hi);

            // World-space clumping: reject candidates in natural clearings
            // using the same deterministic field exposed by the
            // VegetationClump debug view. Depends only on world position so
            // scoped and full rebuilds stay identical at bucket boundaries.
            float densityWeight = 1.0f;
            if (fieldPlacement) {
                float spatial = 1.0f;
                float intrinsic = 1.0f;
                if (environmental) {
                    spatial = densityField->spatialVariationAt(
                        x, z, static_cast<std::size_t>(
                                    environmentSample.profileIndex));
                    intrinsic = environmentSample.intrinsicDensity;
                }
                if (ecosystemActive || ecologicalActive) {
                    const float ecoGate = std::clamp(
                        0.35f + 0.65f * ecosystemSample.placementMultiplier,
                        0.0f, 1.0f);
                    spatial *= ecoGate;
                    if (!environmental)
                        intrinsic = ecosystemSample.density;
                }
                const float gate = vegetation::clumpAt(x, y, z) * spatial;
                if (grass::randFloat(rng) > gate) continue;
                densityWeight = std::clamp(intrinsic * spatial, 0.0f, 1.0f);
            } else {
                if (grass::randFloat(rng) > vegetation::clumpAt(x, y, z))
                    continue;
            }
            if (directClearance) {
                const float localClearance =
                    linearFeatures->vegetationClearanceAt(x, z);
                if (localClearance <= 0.001f) continue;
                const float relative = std::clamp(
                    localClearance / std::max(nodeClearance, 0.05f),
                    0.0f, 1.0f);
                if (grass::randFloat(rng) > relative) continue;
                densityWeight *= localClearance;
            }

            if (accept(chunkOf(glm::vec3(x, y, z)), glm::vec3(x, y, z), n,
                       material, densityWeight)) {
                ++total;
            }
        }
    };

    // ── Scope ───────────────────────────────────────────────────────────
    // Dirty buckets = buckets intersecting the recorded brush region plus the
    // cubes of every sample-seeding node in the edited layer that the brush
    // touched. Interior nodes are skipped by the placement walk, so their
    // (possibly coarse) cubes must not widen the scope; the brush AABB covers
    // nodes that were removed and therefore no longer appear in the table.
    std::unordered_set<ChunkCoord, ChunkCoordHash> dirtyCoords;
    bool reusePrevious = false;
    if (scoped && previous) {
        // A tree or water layer never seeds blades (both root slices are
        // skipped by the placement walk), so an edit confined to it cannot
        // change the published sample set.
        bool dirtyLayerFeedsGrass = false;
        for (const OctreeRaymarchRoot& root : table.layerRoots) {
            if (root.layerId == dirty.layer && root.kind == 0 &&
                !isTreeLayer(root.layerId) && !isPlantLayer(root.layerId)) {
                dirtyLayerFeedsGrass = true;
                break;
            }
        }
        if (!dirtyLayerFeedsGrass) {
            reusePrevious = true;
        } else {
            glm::vec3 scopeMin(0.0f);
            glm::vec3 scopeMax(0.0f);
            bool haveScope = false;
            auto addScopeCube = [&](const glm::vec3& mn, const glm::vec3& mx) {
                if (!haveScope) {
                    scopeMin = mn;
                    scopeMax = mx;
                    haveScope = true;
                } else {
                    scopeMin = glm::min(scopeMin, mn);
                    scopeMax = glm::max(scopeMax, mx);
                }
            };
            if (!dirty.wholeLayer) {
                addScopeCube(dirty.min, dirty.max);
            }
            const OctreeRaymarchRoot* dirtyRoot = nullptr;
            size_t dirtyRootIndex = 0;
            for (size_t r = 0; r < table.layerRoots.size(); ++r) {
                if (table.layerRoots[r].layerId == dirty.layer) {
                    dirtyRoot = &table.layerRoots[r];
                    dirtyRootIndex = r;
                    break;
                }
            }
            if (dirtyRoot != nullptr) {
                if (dirty.wholeLayer) {
                    addScopeCube(glm::vec3(dirtyRoot->surfaceMin),
                                 glm::vec3(dirtyRoot->surfaceMax));
                } else {
                    const uint32_t begin = dirtyRoot->nodeIndex;
                    const uint32_t end = (dirtyRootIndex + 1 < table.layerRoots.size())
                        ? table.layerRoots[dirtyRootIndex + 1].nodeIndex
                        : static_cast<uint32_t>(table.nodes.size());
                    for (uint32_t i = begin + 1; i < end; ++i) {
                        const OctreeRaymarchNode& rec = table.nodes[i];
                        const uint32_t childMask =
                            static_cast<uint32_t>(rec.hsv1.w + 0.5f);
                        const bool leaf =
                            (rec.meta.w & OctreeRaymarchTable::FLAG_LEAF) != 0;
                        if (!leaf && childMask != 0) continue;
                        const float size = rec.cubeMinSize.w;
                        if (!(size > 0.0f)) continue;
                        const glm::vec3 mn(rec.cubeMinSize);
                        const glm::vec3 mx = mn + glm::vec3(size);
                        if (mx.x < dirty.min.x || mn.x > dirty.max.x ||
                            mx.y < dirty.min.y || mn.y > dirty.max.y ||
                            mx.z < dirty.min.z || mn.z > dirty.max.z) {
                            continue;
                        }
                        addScopeCube(mn, mx);
                    }
                }
            }
            if (haveScope) {
                const int32_t cx0 = static_cast<int32_t>(std::floor(scopeMin.x / kBucketSize));
                const int32_t cy0 = static_cast<int32_t>(std::floor(scopeMin.y / kBucketSize));
                const int32_t cz0 = static_cast<int32_t>(std::floor(scopeMin.z / kBucketSize));
                const int32_t cx1 = static_cast<int32_t>(std::floor(scopeMax.x / kBucketSize));
                const int32_t cy1 = static_cast<int32_t>(std::floor(scopeMax.y / kBucketSize));
                const int32_t cz1 = static_cast<int32_t>(std::floor(scopeMax.z / kBucketSize));
                const int64_t nx = static_cast<int64_t>(cx1) - cx0 + 1;
                const int64_t ny = static_cast<int64_t>(cy1) - cy0 + 1;
                const int64_t nz = static_cast<int64_t>(cz1) - cz0 + 1;
                const int64_t volume = nx * ny * nz;
                // A scope covering more buckets than the published set means
                // a full rebuild is cheaper (and avoids a pathological loop).
                if (volume > 0 &&
                    volume <= static_cast<int64_t>(previous->size()) + 64) {
                    for (int32_t z = cz0; z <= cz1; ++z)
                        for (int32_t y = cy0; y <= cy1; ++y)
                            for (int32_t x = cx0; x <= cx1; ++x)
                                dirtyCoords.insert(ChunkCoord{x, y, z});
                }
            }
        }
    }

    if (reusePrevious) {
        // No stored node changed its sampling fields (e.g. a paint stroke that
        // resolved to the same material everywhere): the published set is
        // already exact.
        size_t kept = 0;
        for (const VegetationBucket& bucket : *previous) {
            kept += bucket.data ? bucket.data->positions.size() : 0;
        }
        bucketsOut = previous;
        totalSamples = kept;
        reusedPrevious = true;
        return true;
    }

    const bool canScope = scoped && previous && !dirtyCoords.empty();
    if (!canScope) {
        // ── Full placement ─────────────────────────────────────────────
        ScratchMap buckets;
        buckets.reserve(1024);
        size_t patches = 0;
        size_t sampled = 0;
        size_t total = 0;
        bool hitLimit = false;
        const size_t limit = kMaxSamples;
        for (size_t r = 0; r < table.layerRoots.size(); ++r) {
            const OctreeRaymarchRoot& root = table.layerRoots[r];
            if (root.kind != 0) continue; // 0 = Solid
            if (isTreeLayer(root.layerId) || isPlantLayer(root.layerId)) continue;
            const uint32_t begin = root.nodeIndex;
            const uint32_t end = (r + 1 < table.layerRoots.size())
                ? table.layerRoots[r + 1].nodeIndex
                : static_cast<uint32_t>(table.nodes.size());
            for (uint32_t i = begin; i < end; ++i) {
                if (i == root.nodeIndex) continue; // whole-domain root cube
                emitNode(table.nodes[i], i, total, limit, patches, sampled,
                         hitLimit,
                         [&](const ChunkCoord& c, const glm::vec3& p,
                             const glm::vec3& n, int material,
                             float sampleDensity) {
                             ScratchBucket& bucket = buckets[c];
                             bucket.positions.push_back(p);
                             bucket.normals.push_back(n);
                             bucket.brushes.push_back(material);
                             if ((densityField != nullptr &&
                                  densityField->valid()) ||
                                 (ecologicalSnapshot != nullptr &&
                                  ecologicalSnapshot->valid()))
                                 bucket.densities.push_back(sampleDensity);
                             return true;
                         });
            }
        }
        auto published = makePublished(buckets);
        totalSamples = total;
        grassPatches = patches;
        sampledPatches = sampled;
        bucketsOut = std::move(published);
        return true;
    }

    // ── Scoped merge ──────────────────────────────────────────────────────
    // Re-place every node (from every grass layer) whose cube intersects the
    // dirty bucket union. Samples that land outside the dirty set belong to
    // kept buckets and are dropped here; samples inside replace the old
    // bucket wholesale, so the result is identical to a full rebuild of the
    // same table for every bucket in the scope.
    glm::vec3 resampleMin(0.0f);
    glm::vec3 resampleMax(0.0f);
    bool haveResample = false;
    for (const ChunkCoord& c : dirtyCoords) {
        glm::vec3 mn, mx;
        cubeOfBucket(c, mn, mx);
        if (!haveResample) {
            resampleMin = mn;
            resampleMax = mx;
            haveResample = true;
        } else {
            resampleMin = glm::min(resampleMin, mn);
            resampleMax = glm::max(resampleMax, mx);
        }
    }
    dirtyBuckets = dirtyCoords.size();

    size_t keptSamples = 0;
    for (const VegetationBucket& bucket : *previous) {
        if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
        keptSamples += bucket.data ? bucket.data->positions.size() : 0;
    }
    if (keptSamples >= kMaxSamples) {
        // The global cap was already reached; reproducing the full walk's
        // clipping is not possible from a bucket merge.
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation, densityField, linearFeatures,
                               ecosystemField, ecologicalSnapshot);
        bucketsOut = std::move(full);
        totalSamples = ft;
        grassPatches = fg;
        sampledPatches = fs;
        dirtyBuckets = 0;
        return true;
    }

    ScratchMap newBuckets;
    size_t newPatches = 0;
    size_t newSampled = 0;
    size_t newTotal = 0;
    bool hitLimit = false;
    const size_t limit = kMaxSamples - keptSamples;
    for (size_t r = 0; r < table.layerRoots.size(); ++r) {
        const OctreeRaymarchRoot& root = table.layerRoots[r];
        if (root.kind != 0) continue; // 0 = Solid
        if (isTreeLayer(root.layerId) || isPlantLayer(root.layerId)) continue;
        const uint32_t begin = root.nodeIndex;
        const uint32_t end = (r + 1 < table.layerRoots.size())
            ? table.layerRoots[r + 1].nodeIndex
            : static_cast<uint32_t>(table.nodes.size());
        for (uint32_t i = begin; i < end; ++i) {
            if (i == root.nodeIndex) continue;
            const OctreeRaymarchNode& rec = table.nodes[i];
            const float size = rec.cubeMinSize.w;
            if (!(size > 0.0f)) continue;
            const glm::vec3 mn(rec.cubeMinSize);
            const glm::vec3 mx = mn + glm::vec3(size);
            if (!haveResample ||
                mx.x < resampleMin.x || mn.x > resampleMax.x ||
                mx.y < resampleMin.y || mn.y > resampleMax.y ||
                mx.z < resampleMin.z || mn.z > resampleMax.z) {
                continue;
            }
            emitNode(rec, i, newTotal, limit, newPatches, newSampled, hitLimit,
                     [&](const ChunkCoord& c, const glm::vec3& p,
                         const glm::vec3& n, int material,
                         float sampleDensity) {
                         if (dirtyCoords.find(c) == dirtyCoords.end()) return false;
                         ScratchBucket& bucket = newBuckets[c];
                         bucket.positions.push_back(p);
                         bucket.normals.push_back(n);
                         bucket.brushes.push_back(material);
                         if ((densityField != nullptr &&
                              densityField->valid()) ||
                             (ecologicalSnapshot != nullptr &&
                              ecologicalSnapshot->valid()))
                             bucket.densities.push_back(sampleDensity);
                         return true;
                     });
        }
    }
    if (hitLimit) {
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation, densityField, linearFeatures,
                               ecosystemField, ecologicalSnapshot);
        bucketsOut = std::move(full);
        totalSamples = ft;
        grassPatches = fg;
        sampledPatches = fs;
        dirtyBuckets = 0;
        return true;
    }

    auto merged = std::make_shared<std::vector<VegetationBucket>>();
    merged->reserve(previous->size() + newBuckets.size());
    for (const VegetationBucket& bucket : *previous) {
        if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
        merged->push_back(bucket);
    }
    for (auto& kv : newBuckets) {
        if (kv.second.positions.empty()) continue;
        VegetationBucket bucket;
        bucket.chunk = kv.first;
        bucket.nid = nidOf(kv.first);
        auto payload = std::make_shared<VegetationBucketData>();
        payload->positions = std::move(kv.second.positions);
        payload->normals = std::move(kv.second.normals);
        payload->brushes = std::move(kv.second.brushes);
        payload->densities = std::move(kv.second.densities);
        bucket.data = std::move(payload);
        merged->push_back(std::move(bucket));
        ++replacedBuckets;
    }
    std::sort(merged->begin(), merged->end(),
              [](const VegetationBucket& a, const VegetationBucket& b) {
                  return a.nid < b.nid;
              });
    totalSamples = keptSamples + newTotal;
    // Patch counters are not part of the vertex contract; carry the previous
    // totals so the diagnostic line stays meaningful without a global walk.
    grassPatches = 0;
    sampledPatches = 0;
    bucketsOut = std::move(merged);

    // Correctness harness (off by default; costs one full sampling pass):
    // the scoped replacement must reproduce the full placement for every
    // bucket in the dirty set, and leave every other bucket pointing at the
    // previous immutable payload. A full-vs-scoped comparison over ALL buckets
    // is not meaningful after a structural edit: absolute node indices shift,
    // so the index-seeded RNG intentionally keeps the unchanged buckets
    // instead of reshuffling the whole world.
    if (std::getenv("VULKAN_VEG_SCOPE_VERIFY") != nullptr) {
        std::shared_ptr<const std::vector<VegetationBucket>> full;
        size_t ft = 0, fg = 0, fs = 0, fd = 0, fr = 0;
        bool freused = false;
        buildVegetationSamples(table, nullptr, dirty, false, full, ft, fg, fs, fd, fr,
                               freused, vegetation, densityField, linearFeatures,
                               ecosystemField, ecologicalSnapshot);
        auto indexByChunk = [](const std::shared_ptr<const std::vector<VegetationBucket>>& set) {
            std::unordered_map<ChunkCoord, const VegetationBucket*, ChunkCoordHash> map;
            if (set) {
                map.reserve(set->size() * 2 + 1);
                for (const VegetationBucket& bucket : *set) map.emplace(bucket.chunk, &bucket);
            }
            return map;
        };
        const auto previousMap = indexByChunk(previous);
        const auto scopedMap = indexByChunk(bucketsOut);
        const auto fullMap = indexByChunk(full);
        auto samePayload = [](const VegetationBucket* a, const VegetationBucket* b) {
            if (a == nullptr || b == nullptr) return a == b;
            if (!a->data || !b->data) return a->data == b->data;
            if (a->data->positions.size() != b->data->positions.size()) return false;
            if (a->data->positions.empty()) return true;
            if (a->data->densities.size() != b->data->densities.size())
                return false;
            if (std::memcmp(a->data->positions.data(), b->data->positions.data(),
                            a->data->positions.size() * sizeof(glm::vec3)) != 0 ||
                std::memcmp(a->data->normals.data(), b->data->normals.data(),
                            a->data->normals.size() * sizeof(glm::vec3)) != 0 ||
                std::memcmp(a->data->brushes.data(), b->data->brushes.data(),
                            a->data->brushes.size() * sizeof(int)) != 0) {
                return false;
            }
            return a->data->densities.empty() ||
                   std::memcmp(a->data->densities.data(),
                               b->data->densities.data(),
                               a->data->densities.size() * sizeof(float)) == 0;
        };
        bool same = true;
        size_t comparedBuckets = 0;
        for (const VegetationBucket& bucket : *bucketsOut) {
            if (dirtyCoords.find(bucket.chunk) != dirtyCoords.end()) continue;
            const auto it = previousMap.find(bucket.chunk);
            if (it == previousMap.end() || it->second->data != bucket.data) {
                same = false;
                break;
            }
        }
        for (const ChunkCoord& coord : dirtyCoords) {
            const auto s = scopedMap.find(coord);
            const auto f = fullMap.find(coord);
            const VegetationBucket* sp = s == scopedMap.end() ? nullptr : s->second;
            const VegetationBucket* fp = f == fullMap.end() ? nullptr : f->second;
            ++comparedBuckets;
            if (!samePayload(sp, fp)) {
                same = false;
                break;
            }
        }
        if (same) {
            std::cout << "[veg] scoped placement VERIFY MATCH (" << totalSamples
                      << " samples, " << comparedBuckets << " dirty bucket(s))"
                      << std::endl;
        } else {
            std::cerr << "[veg] scoped placement VERIFY FAILED (scoped "
                      << (bucketsOut ? bucketsOut->size() : 0) << " vs full "
                      << (full ? full->size() : 0)
                      << "); publishing the full placement" << std::endl;
            bucketsOut = std::move(full);
            totalSamples = ft;
            grassPatches = fg;
            sampledPatches = fs;
            dirtyBuckets = 0;
        }
    }
    return true;
}


} // namespace app
