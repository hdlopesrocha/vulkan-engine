#include "src/world/plants/PlantGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeNode.hpp"
#include "src/world/plants/Fibonacci.hpp"
#include "src/world/plants/PlantFamily.hpp"
#include "src/world/plants/PlantInfo.hpp"

namespace plantbiome {
namespace {

// Add a standalone tapered capsule. TreeHandler::segments() emits one segment
// for every node with parent >= 0, so each capsule is a root node at `a`
// (parent -1) plus a child node at `b`. Disconnected roots are fine: the
// complete plant is one union of all capsules.
void addCapsule(tree::TreeHandler& handler, const glm::vec3& a,
                const glm::vec3& b, float ra, float rb, int order) {
    std::vector<tree::TreeNode>& nodes = handler.generator.nodes;
    const int parent = static_cast<int>(nodes.size());
    nodes.emplace_back(a, std::max(ra, 1.0e-4f), -1, 0, order);
    nodes.emplace_back(b, std::max(rb, 1.0e-4f), parent, 1, order);
}

void addCluster(tree::TreeHandler& handler, const glm::vec3& center,
                const glm::vec3& axisX, const glm::vec3& axisY,
                const glm::vec3& axisZ, float halfX, float halfY, float halfZ,
                float tint) {
    tree::FoliageCluster c;
    c.center = center;
    c.axisX = axisX;
    c.axisY = axisY;
    c.axisZ = axisZ;
    c.halfX = halfX;
    c.halfY = halfY;
    c.halfZ = halfZ;
    c.tint = std::clamp(tint, 0.0f, 1.0f);
    handler.generator.foliage.push_back(c);
}

float hash01(uint32_t value) {
    value ^= value >> 16u;
    value *= 0x7feb352du;
    value ^= value >> 15u;
    value *= 0x846ca68bu;
    value ^= value >> 16u;
    return static_cast<float>(value & 0xffffffu) / 16777215.0f;
}

glm::vec3 tangentBasisX(const glm::vec3& normal) {
    const glm::vec3 up = std::abs(normal.y) > 0.9f
        ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 x = glm::cross(up, normal);
    const float length = glm::length(x);
    if (!(length > 1.0e-5f)) return glm::vec3(1.0f, 0.0f, 0.0f);
    return x / length;
}

void buildCactus(tree::TreeHandler& handler, const PlantInfo& info,
                 uint32_t seed) {
    const bool mature = info.generation > 0;
    const float height = 0.94f;
    // Trunk: 6 stacked capsules, slight taper, subtle lean.
    constexpr int kTrunkSegments = 6;
    const float baseRadius = 0.105f;
    const float topRadius = 0.078f;
    for (int i = 0; i < kTrunkSegments; ++i) {
        const float t0 = static_cast<float>(i) / kTrunkSegments;
        const float t1 = static_cast<float>(i + 1) / kTrunkSegments;
        const float y0 = t0 * height * 0.90f;
        const float y1 = t1 * height * 0.90f;
        const float lean0 = 0.025f * std::sin(t0 * 3.14159f + 0.4f);
        const float lean1 = 0.025f * std::sin(t1 * 3.14159f + 0.4f);
        addCapsule(handler, glm::vec3(lean0, y0, 0.0f),
                   glm::vec3(lean1, y1, 0.0f),
                   glm::mix(baseRadius, topRadius, t0),
                   glm::mix(baseRadius, topRadius, t1), 0);
    }

    // Fibonacci spiral ribs: each rib is a polyline winding around the trunk
    // at a golden-angle offset, twisting along its height so the ridges form a
    // clear phyllotaxis spiral.
    const int ribs = std::max(1, info.patternCount);
    constexpr int kRibSegments = 4;
    const float twist = 1.15f;
    for (int r = 0; r < ribs; ++r) {
        const float angle0 = phyllotaxisAngle(static_cast<size_t>(r));
        glm::vec3 prev(0.0f);
        for (int s = 0; s < kRibSegments; ++s) {
            const float t = static_cast<float>(s) / kRibSegments;
            const float y = 0.04f + t * height * 0.84f;
            const float angle = angle0 + t * twist;
            const float trunkRadius =
                glm::mix(baseRadius, topRadius, y / (height * 0.90f));
            const glm::vec3 p(std::cos(angle) * trunkRadius * 0.98f, y,
                              std::sin(angle) * trunkRadius * 0.98f);
            if (s > 0) {
                addCapsule(handler, prev, p, 0.026f, 0.024f, 1);
            }
            prev = p;
        }
    }

    // Spines: every spine sits at its own golden-angle phyllotaxis slot up the
    // trunk, radiating outward from the surface.
    const int spines = mature ? 34 : 21;
    for (int i = 0; i < spines; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) / spines;
        const float angle = phyllotaxisAngle(static_cast<size_t>(i));
        const float y = 0.06f + t * height * 0.80f;
        const float trunkRadius =
            glm::mix(baseRadius, topRadius, y / (height * 0.90f));
        const glm::vec3 radial(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 start = radial * (trunkRadius * 0.96f) +
                                glm::vec3(0.0f, y, 0.0f);
        const float jitter = hash01(seed + static_cast<uint32_t>(i) * 733u);
        const float length = (mature ? 0.048f : 0.036f) * (0.75f + 0.5f * jitter);
        const glm::vec3 direction =
            glm::normalize(radial + glm::vec3(0.0f, 0.25f + 0.25f * jitter, 0.0f));
        addCapsule(handler, start, start + direction * length,
                   0.008f, 0.003f, 2);
    }

    // Mature saguaro: two curved arms at golden-angle azimuths.
    if (mature) {
        for (int arm = 0; arm < 2; ++arm) {
            const float az = phyllotaxisAngle(static_cast<size_t>(arm * 2 + 1));
            const glm::vec3 outward(std::cos(az), 0.0f, std::sin(az));
            const float baseY = arm == 0 ? 0.36f : 0.50f;
            const float baseX = 0.025f * std::sin(baseY * 4.0f);
            glm::vec3 p = glm::vec3(baseX, baseY, 0.0f);
            const float armRadius = 0.060f;
            const glm::vec3 path[] = {
                p,
                p + outward * 0.14f + glm::vec3(0.0f, 0.02f, 0.0f),
                p + outward * 0.22f + glm::vec3(0.0f, 0.16f, 0.0f),
                p + outward * 0.23f + glm::vec3(0.0f, 0.32f, 0.0f),
            };
            for (int s = 0; s < 3; ++s) {
                addCapsule(handler, path[s], path[s + 1],
                           glm::mix(armRadius, armRadius * 0.72f,
                                    static_cast<float>(s) / 3.0f),
                           glm::mix(armRadius, armRadius * 0.72f,
                                    static_cast<float>(s + 1) / 3.0f), 1);
            }
            // Spiral spines on the arm tip.
            for (int i = 0; i < 7; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / 7.0f;
                const float a = phyllotaxisAngle(static_cast<size_t>(i + arm * 7));
                const glm::vec3 center = path[3] +
                    glm::vec3(0.0f, -t * 0.30f, 0.0f);
                const glm::vec3 dir =
                    glm::vec3(std::cos(a), 0.25f, std::sin(a));
                addCapsule(handler, center, center + dir * 0.032f, 0.007f,
                           0.003f, 2);
            }
        }
    }
}

void buildAgave(tree::TreeHandler& handler, const PlantInfo& info,
                uint32_t seed) {
    const int leaves = std::max(1, info.patternCount);
    const float baseRadius = 0.042f;
    for (int i = 0; i < leaves; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) /
                        static_cast<float>(leaves);
        const float angle = phyllotaxisAngle(static_cast<size_t>(i));
        const float jitter = hash01(seed + static_cast<uint32_t>(i) * 977u);
        // Inner young leaves stand upright; outer older leaves splay out.
        const float elevationDeg = glm::mix(74.0f, 18.0f, t) +
                                   6.0f * (jitter - 0.5f);
        const float elevation = glm::radians(elevationDeg);
        const float length = glm::mix(0.30f, 0.72f, t) *
                             (0.92f + 0.16f * jitter);
        const glm::vec3 radial(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 start = radial * (0.035f + 0.045f * t) +
                                glm::vec3(0.0f, 0.045f + 0.03f * t, 0.0f);
        const glm::vec3 dir =
            radial * std::cos(elevation) +
            glm::vec3(0.0f, std::sin(elevation), 0.0f);
        const glm::vec3 mid = start + dir * (length * 0.55f) +
                              glm::vec3(0.0f, 0.06f * length, 0.0f);
        const glm::vec3 tip = start + dir * length +
                              glm::vec3(0.0f, 0.03f * length, 0.0f);
        addCapsule(handler, start, mid, baseRadius, baseRadius * 0.58f, 1);
        addCapsule(handler, mid, tip, baseRadius * 0.58f, 0.004f, 1);
    }
}

void buildYucca(tree::TreeHandler& handler, const PlantInfo& info,
                uint32_t seed) {
    // Short woody stem.
    constexpr float kStemTop = 0.20f;
    addCapsule(handler, glm::vec3(0.0f, 0.0f, 0.0f),
               glm::vec3(0.0f, kStemTop * 0.55f, 0.0f), 0.075f, 0.065f, 0);
    addCapsule(handler, glm::vec3(0.0f, kStemTop * 0.55f, 0.0f),
               glm::vec3(0.0f, kStemTop, 0.0f), 0.065f, 0.058f, 0);

    // Golden-angle sword-leaf rosette around the stem top.
    const int leaves = std::max(1, info.patternCount);
    for (int i = 0; i < leaves; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) /
                        static_cast<float>(leaves);
        const float angle = phyllotaxisAngle(static_cast<size_t>(i));
        const float jitter = hash01(seed + static_cast<uint32_t>(i) * 389u);
        const float elevationDeg = glm::mix(68.0f, 15.0f, t) +
                                   5.0f * (jitter - 0.5f);
        const float elevation = glm::radians(elevationDeg);
        const float length = glm::mix(0.24f, 0.52f, t) *
                             (0.92f + 0.16f * jitter);
        const glm::vec3 radial(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 start = radial * (0.045f + 0.025f * t) +
                                glm::vec3(0.0f, kStemTop - 0.02f, 0.0f);
        const glm::vec3 dir =
            radial * std::cos(elevation) +
            glm::vec3(0.0f, std::sin(elevation), 0.0f);
        const glm::vec3 mid = start + dir * (length * 0.55f) +
                              glm::vec3(0.0f, 0.03f * length, 0.0f);
        const glm::vec3 tip = start + dir * length;
        addCapsule(handler, start, mid, 0.030f, 0.018f, 1);
        addCapsule(handler, mid, tip, 0.018f, 0.004f, 1);
    }

    // Flowering stalk with 13/21 phyllotaxis flower clusters.
    const float stalkTop = 0.96f;
    for (int s = 0; s < 3; ++s) {
        const float t0 = static_cast<float>(s) / 3.0f;
        const float t1 = static_cast<float>(s + 1) / 3.0f;
        addCapsule(handler,
                   glm::vec3(0.0f, glm::mix(kStemTop, stalkTop, t0), 0.0f),
                   glm::vec3(0.0f, glm::mix(kStemTop, stalkTop, t1), 0.0f),
                   glm::mix(0.030f, 0.012f, t0),
                   glm::mix(0.030f, 0.012f, t1), 1);
    }
    const int clusters = info.generation == 0 ? 13 : 21;
    for (int i = 0; i < clusters; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) /
                        static_cast<float>(clusters);
        const float angle = phyllotaxisAngle(static_cast<size_t>(i));
        const float y = glm::mix(0.56f, 0.94f, t);
        const float radialDistance = 0.035f +
            0.085f * std::sin(3.14159f * t);
        const glm::vec3 outward(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 center = outward * radialDistance +
                                 glm::vec3(0.0f, y, 0.0f);
        const glm::vec3 axisX = glm::normalize(
            outward * 0.7f + glm::vec3(0.0f, 0.7f, 0.0f));
        glm::vec3 axisY = glm::cross(glm::vec3(0.0f, 0.0f, 1.0f), axisX);
        if (glm::length(axisY) < 1.0e-4f)
            axisY = glm::vec3(1.0f, 0.0f, 0.0f);
        axisY = glm::normalize(axisY);
        const glm::vec3 axisZ = glm::normalize(glm::cross(axisX, axisY));
        addCluster(handler, center, axisX, axisY, axisZ, 0.060f, 0.038f,
                   0.032f, 0.55f + 0.45f * t);
    }
}

void buildSunflower(tree::TreeHandler& handler, const PlantInfo& info,
                    uint32_t seed) {
    // Gently curved stem in 4 capsules.
    const float stemTop = 0.82f;
    glm::vec3 prev(0.0f, 0.0f, 0.0f);
    for (int s = 1; s <= 4; ++s) {
        const float t = static_cast<float>(s) / 4.0f;
        const glm::vec3 p(0.03f * std::sin(t * 2.2f), t * stemTop,
                          0.025f * std::sin(t * 1.7f));
        addCapsule(handler, prev, p,
                   glm::mix(0.045f, 0.026f, (t - 0.25f) / 0.75f),
                   glm::mix(0.045f, 0.026f, t), 0);
        prev = p;
    }

    // Fibonacci spiral leaves along the stem (8/13).
    const int leaves = info.generation == 0 ? 8 : 13;
    for (int i = 0; i < leaves; ++i) {
        const float t = (static_cast<float>(i) + 0.5f) /
                        static_cast<float>(leaves);
        const float angle = phyllotaxisAngle(static_cast<size_t>(i));
        const float jitter = hash01(seed + static_cast<uint32_t>(i) * 613u);
        const float y = glm::mix(0.16f, 0.62f, t);
        const float length = (0.16f + 0.10f * t) * (0.9f + 0.2f * jitter);
        const glm::vec3 radial(std::cos(angle), 0.0f, std::sin(angle));
        const glm::vec3 start(0.02f, y, 0.0f);
        const glm::vec3 mid = start + radial * (length * 0.55f) +
                              glm::vec3(0.0f, 0.035f, 0.0f);
        const glm::vec3 tip = start + radial * length +
                              glm::vec3(0.0f, 0.01f, 0.0f);
        addCapsule(handler, start, mid, 0.030f, 0.018f, 1);
        addCapsule(handler, mid, tip, 0.018f, 0.004f, 1);
    }

    // Fibonacci disc flower head: normal tilted up toward the light.
    const glm::vec3 headCenter(0.02f, 0.86f, 0.01f);
    const glm::vec3 normal = glm::normalize(glm::vec3(0.22f, 0.86f, 0.46f));
    const glm::vec3 axisX = tangentBasisX(normal);
    const glm::vec3 axisY = glm::normalize(glm::cross(normal, axisX));
    const int clusters = std::max(1, info.patternCount);
    const float discRadius = 0.23f;
    for (int i = 0; i < clusters; ++i) {
        const glm::vec2 p = fibonacciDisc(static_cast<size_t>(i),
                                          static_cast<size_t>(clusters));
        const float r = glm::length(p);
        const glm::vec3 center = headCenter +
            axisX * (p.x * discRadius) + axisY * (p.y * discRadius) +
            normal * (0.012f * (1.0f - r));
        addCluster(handler, center, axisX, axisY, normal, 0.048f, 0.048f,
                   0.030f, 0.45f + 0.55f * (1.0f - r));
    }
}

} // namespace

void generatePlant(PlantFamily family, size_t generation, uint32_t seed,
                   tree::TreeHandler& handler) {
    handler.generator.nodes.clear();
    handler.generator.foliage.clear();
    handler.generator.field.clear();
    handler.params = tree::TreeParameters{};
    handler.params.seed = static_cast<int>(seed & 0x7fffffffu);
    // Thin desert leaves/spines need a finer octree frontier than the 2 m
    // forest trees; the plant footprint stays tiny so the apply cost is local.
    handler.params.meshMinSize = 0.35f;
    handler.params.foliage.enabled = false;
    handler.params.foliage.materialIndex = 82;
    handler.params.foliage.seed = static_cast<int>((seed >> 8u) & 0xffffu);
    handler.params.crownRadiusY = 0.5f;

    const PlantInfo info = plantInfo(family, generation);
    switch (family) {
        case PlantFamily::Cactus:
            buildCactus(handler, info, seed);
            handler.params.crownCenterY = 0.52f;
            handler.params.crownRadiusY = 0.48f;
            break;
        case PlantFamily::Agave:
            buildAgave(handler, info, seed);
            handler.params.crownCenterY = 0.25f;
            handler.params.crownRadiusY = 0.30f;
            break;
        case PlantFamily::Yucca:
            buildYucca(handler, info, seed);
            handler.params.foliage.enabled = true;
            handler.params.crownCenterY = 0.65f;
            handler.params.crownRadiusY = 0.36f;
            break;
        case PlantFamily::Sunflower:
            buildSunflower(handler, info, seed);
            handler.params.foliage.enabled = true;
            handler.params.crownCenterY = 0.80f;
            handler.params.crownRadiusY = 0.20f;
            break;
        default:
            break;
    }

    tree::TreeGenerator::Stats stats;
    stats.nodes = static_cast<int>(handler.generator.nodes.size());
    int segmentCount = 0;
    for (const tree::TreeNode& node : handler.generator.nodes) {
        if (node.parent >= 0) ++segmentCount;
    }
    stats.segments = segmentCount;
    stats.foliageClusters =
        static_cast<int>(handler.generator.foliage.size());
    stats.maxDepth = 1;
    handler.stats = stats;
    handler.generator.params = handler.params;
}

} // namespace plantbiome
