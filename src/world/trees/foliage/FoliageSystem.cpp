#include "src/world/trees/foliage/FoliageSystem.hpp"

#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/TreeHandler.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <random>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace foliage {
namespace {

constexpr float kTwoPi = 6.28318530717958647692f;
constexpr float kEpsilon = 1e-5f;

std::uint64_t splitmix64(std::uint64_t value) {
    value += 0x9e3779b97f4a7c15ull;
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

std::uint32_t mixSeed(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    std::uint64_t h = splitmix64(static_cast<std::uint64_t>(a) |
                                 (static_cast<std::uint64_t>(b) << 32));
    h = splitmix64(h ^ static_cast<std::uint64_t>(c));
    return static_cast<std::uint32_t>(h ^ (h >> 32));
}

glm::mat4 modelMatrix(const Transformation& model) {
    glm::mat4 matrix = glm::translate(glm::mat4(1.0f), model.translate);
    matrix *= glm::mat4_cast(model.quaternion);
    return glm::scale(matrix, model.scale);
}

glm::vec3 transformPoint(const glm::mat4& matrix, const glm::vec3& point) {
    return glm::vec3(matrix * glm::vec4(point, 1.0f));
}

glm::vec3 transformDirection(const Transformation& model, const glm::vec3& direction) {
    // Must match SignedDistanceFunction::distance(): world = T + Q * (S * local).
    return model.quaternion * (model.scale * direction);
}

glm::vec3 randomUnitVector(std::mt19937& rng,
                           std::uniform_real_distribution<float>& unit) {
    const float z = 2.0f * unit(rng) - 1.0f;
    const float phi = kTwoPi * unit(rng);
    const float radius = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return glm::vec3(radius * std::cos(phi), z, radius * std::sin(phi));
}

glm::vec3 orthonormalFrameX(const Transformation& model,
                            const glm::vec3& localAxis,
                            const glm::vec3& fallback) {
    glm::vec3 axis = transformDirection(model, localAxis);
    const float length = glm::length(axis);
    if (length <= kEpsilon) return fallback;
    return axis / length;
}

float heightStiffness(float worldY, float baseY, float treeHeight, float jitter) {
    const float heightT = glm::clamp((worldY - baseY) / std::max(treeHeight, kEpsilon),
                                     0.0f, 1.0f);
    const float stiff = 1.0f - 0.75f * std::pow(heightT, 1.25f);
    return glm::clamp(stiff * jitter, 0.08f, 1.0f);
}

float resolveWindResponse(const tree::TreeHandler& tree,
                          const std::optional<float>& override) {
    if (override.has_value()) {
        if (!std::isfinite(*override)) return 1.0f;
        return glm::clamp(*override, 0.1f, 4.0f);
    }
    return glm::clamp(tree.params.foliage.windResponse, 0.1f, 4.0f);
}

} // namespace

std::vector<FoliageInstance> FoliageSystem::buildTree(
        const tree::TreeHandler& tree,
        const Transformation& model,
        TreeFamily family,
        const FoliageSettings& settings,
        std::uint32_t seed,
        int leafTypeOverride,
        const glm::vec3& tint,
        float viewDistance,
        std::optional<float> windResponseOverride) {
    std::vector<FoliageInstance> out;
    const std::size_t clusters = tree.generator.foliage.size();
    if (clusters > 0 && settings.cardsPerCluster > 0) {
        const std::size_t perCluster =
            static_cast<std::size_t>(glm::clamp(settings.cardsPerCluster, 1, 32));
        out.reserve(clusters * perCluster);
    }
    appendTree(out, tree, model, family, settings, seed, leafTypeOverride, tint,
               viewDistance, windResponseOverride);
    return out;
}

std::shared_ptr<const std::vector<FoliageInstance>>
FoliageSystem::buildTemplate(const tree::TreeHandler& tree,
                             TreeFamily family,
                             const FoliageSettings& settings,
                             std::uint32_t seed,
                             int leafTypeOverride,
                             const glm::vec3& tint,
                             std::optional<float> windResponseOverride) {
    // Identity model: the card centres, axes, size and stiffness stay in the
    // generator's normalized space. The GPU composes them with each tree
    // instance's Transformation.
    auto cards = std::make_shared<std::vector<FoliageInstance>>();
    *cards = buildTree(tree, Transformation(), family, settings, seed,
                       leafTypeOverride, tint, 0.0f, windResponseOverride);
    return cards;
}

void FoliageSystem::appendTree(std::vector<FoliageInstance>& out,
                               const tree::TreeHandler& tree,
                               const Transformation& model,
                               TreeFamily family,
                               const FoliageSettings& settings,
                               std::uint32_t seed,
                               int leafTypeOverride,
                               const glm::vec3& tint,
                               float viewDistance,
                               std::optional<float> windResponseOverride) {
    const std::vector<tree::FoliageCluster>& clusters = tree.generator.foliage;
    if (clusters.empty() || !tree.params.foliage.enabled ||
        !settings.enabled || settings.cardsPerCluster <= 0) {
        return;
    }

    const float density = glm::clamp(settings.density, 0.0f, 1.0f);
    if (density <= 0.0f) return;

    const int cardsPerCluster = glm::clamp(settings.cardsPerCluster, 1, 32);
    // Cards with rank >= this limit are still scattered (their RNG draws are
    // consumed) but not emitted, so the cards that survive are exactly the
    // cards the uncapped build would have emitted in the same order. The
    // default limit is kCardRankCount and keeps every card.
    const int rankLimit = settings.cardLod.rankLimit(viewDistance);
    const float sizeScale = glm::clamp(settings.size, 0.02f, 8.0f);
    const float sizeJitter = glm::clamp(settings.sizeJitter, 0.0f, 0.95f);

    const int explicitCell =
        isValidLeafType(leafTypeOverride) ? leafTypeOverride
                                          : settings.leafTypeOverride;

    const std::uint32_t treeSeed =
        mixSeed(seed ^ settings.seed,
                static_cast<std::uint32_t>(tree.params.seed),
                static_cast<std::uint32_t>(clusters.size()));
    std::mt19937 rng(treeSeed);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    const glm::mat4 matrix = modelMatrix(model);
    const glm::vec3 base = transformPoint(matrix, glm::vec3(0.0f));
    const glm::vec3 crownTop = transformPoint(
        matrix, glm::vec3(0.0f, tree.params.crownCenterY + tree.params.crownRadiusY,
                          0.0f));
    const float treeHeight = std::max(crownTop.y - base.y, 0.01f);
    const float effectiveWindResponse =
        resolveWindResponse(tree, windResponseOverride);

    const glm::vec3 familyTint = defaultFamilyTint(family);
    const glm::vec3 globalTint = glm::max(settings.tint, glm::vec3(0.0f)) *
                                 glm::max(tint, glm::vec3(0.0f)) *
                                 familyTint;

    for (std::size_t clusterIndex = 0; clusterIndex < clusters.size(); ++clusterIndex) {
        const tree::FoliageCluster& cluster = clusters[clusterIndex];

        // Density thins whole clusters stochastically; the choice consumes one
        // RNG value so the card layout stays deterministic for a given seed.
        if (unit(rng) > density) continue;

        const glm::vec3 axisX =
            orthonormalFrameX(model, cluster.axisX, glm::vec3(1.0f, 0.0f, 0.0f));
        glm::vec3 axisY = transformDirection(model, cluster.axisY);
        axisY -= axisX * glm::dot(axisY, axisX);
        float axisYLen = glm::length(axisY);
        if (axisYLen <= kEpsilon) {
            const glm::vec3 fallback =
                std::abs(axisX.y) > 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f)
                                         : glm::vec3(0.0f, 1.0f, 0.0f);
            axisY = fallback - axisX * glm::dot(fallback, axisX);
            axisYLen = glm::length(axisY);
            if (axisYLen <= kEpsilon) continue;
        }
        axisY /= axisYLen;

        glm::vec3 axisZ = glm::cross(axisX, axisY);
        float axisZLen = glm::length(axisZ);
        if (axisZLen <= kEpsilon) continue;
        axisZ /= axisZLen;
        axisY = glm::normalize(glm::cross(axisZ, axisX));

        const glm::vec3 center = transformPoint(matrix, cluster.center);
        const float extentX =
            glm::length(transformDirection(model, cluster.axisX)) *
            std::max(cluster.halfX, kEpsilon);
        const float extentY =
            glm::length(transformDirection(model, cluster.axisY)) *
            std::max(cluster.halfY, kEpsilon);
        const float extentZ =
            glm::length(transformDirection(model, cluster.axisZ)) *
            std::max(cluster.halfZ, kEpsilon);

        const float clusterSize = 2.0f * std::max(extentX, extentY) * sizeScale;
        if (clusterSize <= kEpsilon) continue;

        const int leafCell =
            isValidLeafType(explicitCell)
                ? explicitCell
                : static_cast<int>(leafTypeForFamily(
                      family, mixSeed(treeSeed, static_cast<std::uint32_t>(clusterIndex),
                                      static_cast<std::uint32_t>(cluster.tint *
                                                                 1000.0f))));

        for (int card = 0; card < cardsPerCluster; ++card) {
            const glm::vec3 dir = randomUnitVector(rng, unit);
            const float radial = 0.55f + 0.45f * std::cbrt(unit(rng));
            glm::vec3 cardCenter = center;
            cardCenter += axisX * (dir.x * extentX * radial);
            cardCenter += axisY * (dir.y * extentY * radial);
            cardCenter += axisZ * (dir.z * extentZ * radial);

            const float spin = kTwoPi * unit(rng);
            glm::vec3 right = axisX * std::cos(spin) + axisY * std::sin(spin);
            glm::vec3 up = -axisX * std::sin(spin) + axisY * std::cos(spin);

            const float tilt = (2.0f * unit(rng) - 1.0f) * 0.55f;
            up = up * std::cos(tilt) + axisZ * std::sin(tilt);
            glm::vec3 normal = glm::cross(right, up);
            const float normalLen = glm::length(normal);
            if (normalLen <= kEpsilon) continue;
            normal /= normalLen;
            if (glm::dot(normal, axisZ) < 0.0f) {
                right = -right;
                normal = -normal;
            }
            up = glm::normalize(glm::cross(normal, right));

            const float jitter =
                1.0f + (2.0f * unit(rng) - 1.0f) * sizeJitter;
            const float cardSize = std::max(clusterSize * jitter, kEpsilon);

            const float heightJitter = 0.9f + 0.2f * unit(rng);
            float stiffness =
                heightStiffness(cardCenter.y, base.y, treeHeight, heightJitter);
            if (effectiveWindResponse != 1.0f) {
                stiffness = glm::clamp(
                    stiffness / std::sqrt(effectiveWindResponse), 0.05f, 1.0f);
            }

            const float phase = std::fmod(
                std::abs(cardCenter.x * 0.73f + cardCenter.y * 1.37f +
                         cardCenter.z * 0.41f) +
                    unit(rng) * kTwoPi,
                kTwoPi);

            const float shade = (0.82f + 0.36f * glm::clamp(cluster.tint, 0.0f, 1.0f)) *
                                (0.90f + 0.20f * unit(rng));

            // Rank the cards 0..15 inside the cluster. The emission order is
            // the deterministic scatter order, so the rank is spread evenly
            // over the ellipsoid and the vertex-shader LOD can drop the upper
            // ranks without hollowing out one side of the cluster. With more
            // than 16 cards the rank repeats; with fewer it still spans 0..15
            // so the same LOD thresholds thin every cluster proportionally.
            const int cardRank = card * kCardRankCount / cardsPerCluster;

            FoliageInstance instance;
            instance.center = cardCenter;
            instance.size = cardSize;
            instance.axisX = right;
            instance.stiffness = stiffness;
            instance.axisY = up;
            instance.windPhase = phase;
            instance.axisZ = normal;
            instance.fade = 1.0f;
            instance.tint = globalTint * shade;
            instance.atlasCell =
                static_cast<float>(packCardCellAndRank(leafCell, cardRank));
            // The cap is applied after every RNG draw for the card, so the
            // retained cards keep the same centres, sizes, tints and ranks as
            // the uncapped build; only whole ranks disappear.
            if (cardRank >= rankLimit) continue;
            out.push_back(instance);
        }
    }
}

void FoliageSystem::buildAll(std::span<const FoliageTreeInstance> trees,
                             const FoliageSettings& settings) {
    clear();

    std::size_t reserve = 0;
    for (const FoliageTreeInstance& treeInstance : trees) {
        if (!treeInstance.tree) continue;
        const std::size_t clusters = treeInstance.tree->generator.foliage.size();
        const std::size_t cards =
            static_cast<std::size_t>(glm::clamp(settings.cardsPerCluster, 0, 32));
        reserve += clusters * cards;
    }
    instances_.reserve(reserve);

    for (std::size_t i = 0; i < trees.size(); ++i) {
        const FoliageTreeInstance& treeInstance = trees[i];
        if (!treeInstance.tree) continue;
        const std::uint32_t spotSeed =
            treeInstance.seed != 0u
                ? treeInstance.seed
                : mixSeed(static_cast<std::uint32_t>(i + 1u),
                          settings.seed, 0x51ed270bu);
        appendTree(instances_, *treeInstance.tree, treeInstance.transform,
                   treeInstance.family, settings, spotSeed,
                   treeInstance.leafTypeOverride, treeInstance.tint);
    }
}

} // namespace foliage
