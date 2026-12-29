#include "src/world/botanical/BotanicalReproductiveSystem.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/TreeSeason.hpp"

namespace {

std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hash01(std::uint64_t seed) {
    return static_cast<float>((splitMix(seed) >> 40) & 0xffffffu) / 16777216.0f;
}

float signed01(std::uint64_t seed) { return hash01(seed) * 2.0f - 1.0f; }

float stageAgeFactor(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return 0.0f;
        case tree::TreeAgeStage::Young:   return 0.35f;
        case tree::TreeAgeStage::Mature:  return 1.0f;
        case tree::TreeAgeStage::Old:     return 1.15f;
        case tree::TreeAgeStage::Ancient: return 1.10f;
        default:                          return 1.0f;
    }
}

glm::vec3 safeNorm(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    if (!(l2 > 1e-12f)) return fallback;
    return v / std::sqrt(l2);
}

glm::mat3 basisAround(const glm::vec3& normal) {
    const glm::vec3 n = safeNorm(normal, {0.0f, 1.0f, 0.0f});
    const glm::vec3 ref = std::abs(n.y) > 0.94f ? glm::vec3(1.0f, 0.0f, 0.0f)
                                                : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = safeNorm(glm::cross(ref, n), {1.0f, 0.0f, 0.0f});
    const glm::vec3 y = safeNorm(glm::cross(n, x), {0.0f, 0.0f, 1.0f});
    return glm::mat3(x, y, n);
}

tree::BotanicalFeatureType flowerFeatureType(
    const BotanicalReproductiveProfile& profile) {
    switch (profile.flowerModel) {
        case BotanicalFlowerModel::Catkin:
            return tree::BotanicalFeatureType::Catkin;
        case BotanicalFlowerModel::SpinyCluster:
            return tree::BotanicalFeatureType::Catkin;
        case BotanicalFlowerModel::BellHanging:
        case BotanicalFlowerModel::FivePetal:
        case BotanicalFlowerModel::SmallCluster:
        case BotanicalFlowerModel::Syconium:
        case BotanicalFlowerModel::TinyGreenish:
        default:
            return tree::BotanicalFeatureType::Blossom;
    }
}

tree::BotanicalFeatureType fruitFeatureType(
    const BotanicalReproductiveProfile& profile) {
    switch (profile.fruitModel) {
        case BotanicalFruitModel::Acorn:    return tree::BotanicalFeatureType::Acorn;
        case BotanicalFruitModel::SpinyBur: return tree::BotanicalFeatureType::ChestnutHusk;
        case BotanicalFruitModel::Nut:      return tree::BotanicalFeatureType::Almond;
        case BotanicalFruitModel::Syconium: return tree::BotanicalFeatureType::Fig;
        case BotanicalFruitModel::Berry:
            return profile.speciesId == "arbutus-unedo"
                       ? tree::BotanicalFeatureType::StrawberryFruit
                       : tree::BotanicalFeatureType::Berry;
        case BotanicalFruitModel::Drupe:
            if (profile.speciesId == "olea-europaea")
                return tree::BotanicalFeatureType::OliveFruit;
            if (profile.speciesId == "prunus-dulcis")
                return tree::BotanicalFeatureType::Almond;
            return tree::BotanicalFeatureType::Berry;
        case BotanicalFruitModel::Pome:
            return tree::BotanicalFeatureType::Berry;
        case BotanicalFruitModel::Capsule:
            return tree::BotanicalFeatureType::EucalyptusCapsule;
        default:
            return tree::BotanicalFeatureType::Berry;
    }
}

tree::TreeSeason seasonForWindow(float start) {
    if (start < 0.24f) return tree::TreeSeason::Spring;
    if (start < 0.50f) return tree::TreeSeason::Summer;
    if (start < 0.75f) return tree::TreeSeason::Autumn;
    return tree::TreeSeason::Winter;
}

} // namespace

BotanicalReproductiveSystem BotanicalReproductiveSystem::generate(
    const BotanicalReproductiveProfile& profile, std::uint64_t seed,
    tree::TreeAgeStage ageStage, const BotanicalBranchHierarchy* branches,
    float densityScale) {
    BotanicalReproductiveSystem out;
    const float ageFactor = stageAgeFactor(ageStage);
    if (ageFactor <= 0.0f || profile.density <= 0.0f || densityScale <= 0.0f ||
        (profile.flowerModel == BotanicalFlowerModel::None &&
         profile.fruitModel == BotanicalFruitModel::None))
        return out;
    const int target = std::clamp(
        static_cast<int>(std::lround(
            profile.density * densityScale * ageFactor * 18.0f *
            static_cast<float>(std::max(1, profile.flowerClusterCount)) /
            4.0f)),
        0, std::min(profile.maxStructures, 200));
    const std::uint64_t rootSeed = seed != 0u ? seed : 1u;

    std::vector<std::uint32_t> attachmentNodes;
    if (branches) {
        for (const BotanicalBranchNode& n : branches->nodes) {
            if (n.level != BotanicalBranchLevel::Trunk && !n.dead &&
                !n.broken)
                attachmentNodes.push_back(n.id);
        }
        if (attachmentNodes.empty()) {
            for (const BotanicalBranchNode& n : branches->nodes)
                attachmentNodes.push_back(n.id);
        }
    }

    std::unordered_set<std::uint32_t> used;
    for (int i = 0; i < target; ++i) {
        const std::uint64_t h = BotanicalSeed::mix(
            rootSeed, static_cast<std::uint64_t>(i) * 1451ull + 31ull);
        BotanicalReproductiveStructure s;
        std::uint32_t id = static_cast<std::uint32_t>(h ^ (h >> 32));
        if (id == 0u) id = 1u;
        while (!used.insert(id).second) id = id * 1664525u + 1013904223u;
        s.id = id;

        glm::vec3 normal(0.0f, 1.0f, 0.0f);
        if (branches && !attachmentNodes.empty()) {
            const std::uint32_t nodeId =
                attachmentNodes[static_cast<std::size_t>(i) %
                                attachmentNodes.size()];
            const auto it = std::find_if(
                branches->nodes.begin(), branches->nodes.end(),
                [&](const BotanicalBranchNode& n) { return n.id == nodeId; });
            if (it != branches->nodes.end()) {
                s.attachmentNodeId = nodeId;
                const glm::vec3 dir = safeNorm(it->end - it->start,
                                               {0.0f, 1.0f, 0.0f});
                normal = dir;
                const glm::vec3 tangent = safeNorm(
                    glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)),
                    {1.0f, 0.0f, 0.0f});
                const glm::vec3 bitangent = safeNorm(glm::cross(tangent, dir),
                                                     {0.0f, 0.0f, 1.0f});
                const float az = static_cast<float>(i) * 2.39996323f +
                                 signed01(h + 3u) * 0.5f;
                const float radius = profile.clusterRadius *
                                     (0.35f + 0.65f * hash01(h + 5u));
                s.position = it->end + tangent * (std::cos(az) * radius) +
                             bitangent * (std::sin(az) * radius);
                if (profile.flowerHanging || profile.fruitHanging)
                    s.position.y -= radius * 0.45f;
                s.axis = profile.flowerHanging || profile.fruitHanging
                             ? glm::vec3(0.0f, -1.0f, 0.0f)
                             : normal;
                s.baseScale = 0.78f + 0.44f * hash01(h + 7u);
                s.maturity = 0.0f;
                s.stage = BotanicalReproductiveStage::BudFormation;
                out.structures.push_back(s);
                continue;
            }
        }
        // Crown fallback deterministic attachment.
        s.attachmentNodeId = 0u;
        const float az = static_cast<float>(i) * 2.39996323f +
                         signed01(h + 3u) * 0.6f;
        const float r = std::sqrt(hash01(h + 5u)) *
                        (0.35f + 0.35f * profile.heightFraction);
        const float y = profile.heightFraction + signed01(h + 7u) * 0.18f;
        s.position = glm::vec3(std::cos(az) * r, y, std::sin(az) * r);
        normal = safeNorm(glm::vec3(std::cos(az), 0.35f, std::sin(az)),
                          {0.0f, 1.0f, 0.0f});
        s.axis = profile.flowerHanging || profile.fruitHanging
                     ? glm::vec3(0.0f, -1.0f, 0.0f)
                     : normal;
        s.baseScale = 0.78f + 0.44f * hash01(h + 7u);
        out.structures.push_back(s);
    }
    return out;
}

void BotanicalReproductiveSystem::updateSeason(
    const BotanicalReproductiveProfile& profile, std::uint64_t seed,
    float yearProgress, float plantMaturity01) {
    const std::uint64_t rootSeed = seed != 0u ? seed : 1u;
    for (std::size_t i = 0; i < structures.size(); ++i) {
        BotanicalReproductiveStructure& s = structures[i];
        // Small per-structure phenological offset keeps flowering/fruiting
        // staggered while identity and positions stay unchanged.
        const float offset =
            signed01(BotanicalSeed::mix(rootSeed, static_cast<std::uint64_t>(i) *
                                                      977ull + s.id)) * 0.012f;
        float year = yearProgress + offset;
        year -= std::floor(year);
        s.stage = profile.stageAt(year, plantMaturity01);
        s.development = std::clamp(year, 0.0f, 1.0f);
        s.flowerScale = profile.flowerScaleAt(year);
        s.fruitScale = profile.fruitScaleAt(year);
        s.seedScale = profile.seedScaleAt(year);
        s.flowerVisible = s.flowerScale > 0.01f &&
                          profile.flowerModel != BotanicalFlowerModel::None;
        s.fruitVisible = s.fruitScale > 0.01f &&
                         profile.fruitModel != BotanicalFruitModel::None;
        s.seedVisible = s.seedScale > 0.01f &&
                        profile.seedModel != BotanicalSeedModel::None;
        const float globalStage =
            static_cast<float>(static_cast<int>(s.stage)) /
            static_cast<float>(kBotanicalReproductiveStageCount - 1);
        s.maturity = std::clamp(globalStage, 0.0f, 1.0f);
    }
}

std::vector<tree::BotanicalFeature> BotanicalReproductiveSystem::toBotanicalFeatures(
    const BotanicalReproductiveProfile& profile, std::uint64_t seed) const {
    std::vector<tree::BotanicalFeature> out;
    const std::uint64_t rootSeed = seed != 0u ? seed : 1u;
    const glm::mat3 flowerBasis = basisAround({0.0f, 1.0f, 0.0f});
    (void)flowerBasis;
    for (std::size_t i = 0; i < structures.size(); ++i) {
        const BotanicalReproductiveStructure& s = structures[i];
        const glm::mat3 basis = basisAround(s.axis);
        const auto addFeature = [&](bool flower, float scale,
                                    const glm::vec3& color) {
            tree::BotanicalFeature f;
            f.type = flower ? flowerFeatureType(profile)
                            : fruitFeatureType(profile);
            f.center = s.position;
            f.axisX = basis[0];
            f.axisY = basis[1];
            f.axisZ = basis[2];
            const float diameter = (flower ? profile.flowerDiameter
                                           : profile.fruitDiameter) *
                                   s.baseScale * std::max(scale, 0.05f);
            if (flower) {
                const float size = diameter * 0.5f;
                f.halfX = size * (1.0f + 0.25f * profile.clusterRadius * 6.0f);
                f.halfY = size * 0.65f;
                f.halfZ = size *
                          (profile.flowerModel == BotanicalFlowerModel::Catkin
                               ? 2.4f
                               : 1.0f);
            } else {
                const float size = diameter * 0.5f;
                f.halfX = size;
                f.halfY = size * profile.fruitAspect;
                f.halfZ = size;
            }
            f.color = color;
            f.season = seasonForWindow(flower ? profile.flowerStart
                                              : profile.matureStart);
            f.mature = flower ? false
                              : (s.stage == BotanicalReproductiveStage::Maturation ||
                                 s.stage == BotanicalReproductiveStage::SeedMaturity ||
                                 s.stage == BotanicalReproductiveStage::DropOrPersistence);
            f.isFlower = flower;
            out.push_back(f);
        };
        if (s.flowerVisible) addFeature(true, s.flowerScale, profile.flowerColor);
        if (s.fruitVisible) {
            const float offset = signed01(BotanicalSeed::mix(
                rootSeed, static_cast<std::uint64_t>(i) * 73ull + s.id)) *
                                 0.015f;
            addFeature(false, s.fruitScale,
                       profile.fruitColorAt(s.development + offset,
                                            1.0f - s.maturity));
        }
    }
    return out;
}

bool BotanicalReproductiveSystem::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    std::unordered_set<std::uint32_t> ids;
    for (const BotanicalReproductiveStructure& s : structures) {
        if (s.id == 0u || !ids.insert(s.id).second)
            return fail("reproductive structure id zero or duplicated");
        if (!std::isfinite(s.position.x) || !std::isfinite(s.position.y) ||
            !std::isfinite(s.position.z) || !std::isfinite(s.axis.x) ||
            !std::isfinite(s.axis.y) || !std::isfinite(s.axis.z) ||
            !std::isfinite(s.baseScale) || !std::isfinite(s.development) ||
            !std::isfinite(s.flowerScale) || !std::isfinite(s.fruitScale) ||
            !std::isfinite(s.seedScale) || !std::isfinite(s.maturity))
            return fail("reproductive structure has non-finite values");
        if (s.baseScale <= 0.0f || s.flowerScale < 0.0f ||
            s.fruitScale < 0.0f || s.seedScale < 0.0f ||
            s.maturity < 0.0f || s.maturity > 1.0f)
            return fail("reproductive structure scale/maturity out of range");
        if (glm::length(s.axis) < 1e-4f)
            return fail("reproductive structure axis is degenerate");
        const int stage = static_cast<int>(s.stage);
        if (stage < 0 ||
            stage >= static_cast<int>(kBotanicalReproductiveStageCount))
            return fail("reproductive structure stage out of range");
    }
    return true;
}
