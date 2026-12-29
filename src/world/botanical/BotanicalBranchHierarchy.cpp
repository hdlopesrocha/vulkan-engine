#include "src/world/botanical/BotanicalBranchHierarchy.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_set>

#include "src/world/botanical/BotanicalSeed.hpp"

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

glm::vec3 safeNorm(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    if (!(l2 > 1e-12f)) return fallback;
    return v / std::sqrt(l2);
}

float stageDevelopment(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return 0.18f;
        case tree::TreeAgeStage::Young:   return 0.48f;
        case tree::TreeAgeStage::Mature:  return 1.0f;
        case tree::TreeAgeStage::Old:     return 1.15f;
        case tree::TreeAgeStage::Ancient: return 1.25f;
        default:                          return 1.0f;
    }
}

float stageScale(const BotanicalBranchProfile& profile,
                 tree::TreeAgeStage stage) {
    const int index = std::clamp(static_cast<int>(stage), 0,
                                 static_cast<int>(tree::kTreeAgeStageCount) - 1);
    return profile.stageOverallScale[static_cast<std::size_t>(index)];
}

float envLengthFactor(const BotanicalBranchEnvironment& env) {
    const float space = std::clamp(env.availableSpace, 0.0f, 1.0f);
    const float water = std::clamp(env.waterAvailability, 0.0f, 1.0f);
    const float comp = std::clamp(env.competition, 0.0f, 1.0f);
    const float wind = std::clamp(env.windExposure, 0.0f, 1.0f);
    return std::clamp(0.72f + 0.24f * space + 0.12f * water -
                          0.16f * comp - 0.13f * wind,
                      0.55f, 1.20f);
}

float envLightBranchFactor(const BotanicalBranchEnvironment& env) {
    return std::clamp(0.80f + 0.35f * env.lightExposure -
                          0.12f * env.competition,
                      0.55f, 1.20f);
}

struct BuildContext {
    const BotanicalBranchProfile* profile = nullptr;
    std::uint64_t seed = 0u;
    float development = 1.0f;
    float overallScale = 1.0f;
    float lengthFactor = 1.0f;
    float branchFactor = 1.0f;
    BotanicalBranchEnvironment env;
    BotanicalBranchHierarchy out;
    std::unordered_set<std::uint32_t> usedIds;
    std::uint32_t nextSyntheticId = 1u;
};

std::uint32_t uniqueId(BuildContext& ctx, std::uint32_t parentId,
                       std::uint32_t childOrdinal,
                       BotanicalBranchLevel level) {
    std::uint64_t h = BotanicalSeed::mix(
        ctx.seed, static_cast<std::uint64_t>(parentId) * 1315423911ull ^
                      static_cast<std::uint64_t>(childOrdinal) * 2654435761ull ^
                      static_cast<std::uint64_t>(level) * 0x9e3779b97f4a7c15ull);
    std::uint32_t id = static_cast<std::uint32_t>(h ^ (h >> 32));
    if (id == 0u) id = 1u;
    while (!ctx.usedIds.insert(id).second) {
        id = id * 1664525u + 1013904223u;
        if (id == 0u) id = ++ctx.nextSyntheticId;
    }
    return id;
}

glm::vec3 branchDirection(const glm::vec3& parentDir, float angleRad,
                          float azimuthRad, float upwardBias,
                          float droop, bool plagiotropic,
                          float slopeBias) {
    const glm::vec3 ref = std::abs(parentDir.y) > 0.94f
                              ? glm::vec3(1.0f, 0.0f, 0.0f)
                              : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 side = safeNorm(glm::cross(ref, parentDir), {1.0f, 0.0f, 0.0f});
    const glm::vec3 binormal = safeNorm(glm::cross(parentDir, side), {0.0f, 0.0f, 1.0f});
    const glm::vec3 radial =
        side * std::cos(azimuthRad) + binormal * std::sin(azimuthRad);
    glm::vec3 dir = parentDir * std::cos(angleRad) + radial * std::sin(angleRad);
    if (plagiotropic) dir.y *= 0.30f;
    dir.y += upwardBias * 0.55f - droop * 0.75f;
    dir.x += slopeBias * 0.18f;
    return safeNorm(dir, parentDir);
}

void generateChildren(BuildContext& ctx, BotanicalBranchNode parent,
                      int parentDepth) {
    if (parentDepth + 1 >= static_cast<int>(kBotanicalBranchLevelCount))
        return;
    const auto level = static_cast<BotanicalBranchLevel>(parentDepth + 1);
    if (level == BotanicalBranchLevel::Trunk) return;
    const BotanicalBranchLevelParameters& lp =
        ctx.profile->levels[static_cast<std::size_t>(level)];
    const BotanicalBranchProfile& profile = *ctx.profile;

    // Number of potential children increases smoothly with development; child
    // ordinals are stable so surviving ids persist across life stages.
    const float emergence = std::clamp(
        (ctx.development - lp.emergenceAge * 0.55f) /
            std::max(0.15f, 1.0f - lp.emergenceAge * 0.35f),
        0.0f, 1.0f);
    int maxChildren = lp.children;
    if (level == BotanicalBranchLevel::Primary && profile.whorled) {
        maxChildren = std::max(profile.whorlSize, lp.children);
    }
    if (level == BotanicalBranchLevel::Primary)
        maxChildren = std::max(1, static_cast<int>(
            std::lround(static_cast<float>(maxChildren) *
                        (0.45f + 0.55f * emergence) * ctx.branchFactor)));
    else
        maxChildren = std::max(0, static_cast<int>(
            std::lround(static_cast<float>(maxChildren) * emergence *
                        (0.75f + 0.25f * ctx.branchFactor))));
    if (profile.apicalDominance > 0.65f && level == BotanicalBranchLevel::Primary)
        maxChildren = std::max(1, maxChildren - 1);
    if (!profile.axillaryBranching && level != BotanicalBranchLevel::Primary)
        maxChildren = std::min(maxChildren, 1);
    if (maxChildren <= 0) return;

    const glm::vec3 parentDir = safeNorm(parent.end - parent.start,
                                         {0.0f, 1.0f, 0.0f});
    const float parentLength = std::max(parent.length, 0.001f);
    const float baseAngle = glm::radians(lp.angleDeg);
    const bool removeByPruning = [&]() {
        return ctx.env.pruning > 0.0f &&
               level != BotanicalBranchLevel::Primary &&
               level != BotanicalBranchLevel::Trunk;
    }();

    for (int i = 0; i < maxChildren; ++i) {
        if (static_cast<int>(ctx.out.nodes.size()) >= profile.maxTotalNodes)
            return;
        const std::uint64_t h = BotanicalSeed::mix(
            ctx.seed, static_cast<std::uint64_t>(parent.id) * 17ull +
                          static_cast<std::uint64_t>(i) * 131ull +
                          static_cast<std::uint64_t>(level));
        if (removeByPruning && hash01(h + 23u) < ctx.env.pruning * 0.55f)
            continue;

        float attachmentMin = lp.attachmentMin;
        float attachmentMax = lp.attachmentMax;
        if (level == BotanicalBranchLevel::Primary) {
            if (profile.acrotony) {
                attachmentMin = std::max(attachmentMin, 0.55f);
            }
            if (profile.basitony) {
                attachmentMax = std::min(attachmentMax, 0.55f);
            }
        }
        float attachment = 0.0f;
        if (level == BotanicalBranchLevel::Primary && profile.whorled) {
            const int groups = std::max(1, maxChildren / std::max(1, profile.whorlSize));
            const int group = i / std::max(1, profile.whorlSize);
            const float span = attachmentMax - attachmentMin;
            const float spacing = profile.whorlSpacing / parentLength;
            attachment = attachmentMin + std::min(span,
                static_cast<float>(group) * std::max(spacing, span /
                    static_cast<float>(std::max(groups, 1)))) +
                signed01(h + 3u) * 0.015f;
        } else {
            const float t = (static_cast<float>(i) + 0.5f) /
                            static_cast<float>(maxChildren);
            attachment = attachmentMin + (attachmentMax - attachmentMin) * t +
                         signed01(h + 3u) * 0.04f;
        }
        attachment = std::clamp(attachment, 0.0f, 1.0f);
        const glm::vec3 start = parent.start + (parent.end - parent.start) * attachment;

        float azimuth = 0.0f;
        if (level == BotanicalBranchLevel::Primary && profile.whorled) {
            const int bundle = std::max(1, profile.whorlSize);
            const int inWhorl = i % bundle;
            azimuth = static_cast<float>(inWhorl) * 6.2831853f /
                          static_cast<float>(bundle) +
                      static_cast<float>(i / bundle) * 2.39996323f;
        } else {
            azimuth = static_cast<float>(i) * 2.39996323f + parent.id * 0.71f;
        }
        azimuth += glm::radians(signed01(h + 5u) * lp.azimuthJitterDeg);
        const float angle = std::max(
            0.05f, baseAngle + glm::radians(signed01(h + 7u) *
                                            lp.angleVariationDeg));
        const float ongoingDroop =
            std::clamp(lp.droop + profile.droopResponse *
                                      (level >= BotanicalBranchLevel::Secondary ? 0.35f : 0.12f),
                       0.0f, 1.2f);
        const float slopeBias = std::clamp(ctx.env.slope, 0.0f, 1.0f) *
                                (level == BotanicalBranchLevel::Primary ? 1.0f : 0.3f);
        const glm::vec3 dir = branchDirection(parentDir, angle, azimuth,
                                              lp.upwardBias, ongoingDroop,
                                              profile.plagiotropic, slopeBias);

        const float levelScale = level == BotanicalBranchLevel::Primary
                                     ? std::max(ctx.overallScale, 0.30f)
                                     : ctx.overallScale;
        const float length = std::max(
            0.02f, lp.length * levelScale * ctx.lengthFactor *
                       (0.82f + 0.36f * hash01(h + 11u)));
        const float radiusRatio = lp.radiusRatio *
                                  (0.85f + 0.30f * hash01(h + 13u));
        float baseRadius = std::max(
            0.0015f, parent.baseRadius * radiusRatio *
                         (1.0f + 0.16f * ctx.env.windExposure));
        const float tipRadius = std::max(0.0008f, baseRadius * lp.taper);
        const glm::vec3 end = start + dir * length;
        const glm::vec3 perp = safeNorm(
            glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f)), {1.0f, 0.0f, 0.0f});
        glm::vec3 bend = perp * (signed01(h + 17u) * lp.curvature * length);
        bend.y -= ongoingDroop * lp.curvature * length * 0.25f;
        if (profile.twist > 0.0f) {
            bend += safeNorm(glm::cross(perp, dir), perp) *
                    (signed01(h + 19u) * profile.twist * length * 0.12f);
        }

        float health = 1.0f;
        bool dead = false;
        bool broken = false;
        const float damage = std::clamp(ctx.env.damage, 0.0f, 1.0f);
        if (level >= BotanicalBranchLevel::Tertiary &&
            hash01(h + 29u) < damage * 0.35f) {
            if (hash01(h + 31u) < 0.45f) {
                dead = true;
                health = 0.12f;
            } else {
                broken = true;
                health = 0.30f;
            }
        }
        if (level == BotanicalBranchLevel::Primary &&
            hash01(h + 37u) < damage * 0.10f) {
            broken = true;
            health = 0.45f;
        }
        if (damage > 0.0f)
            health = std::clamp(health - damage * 0.08f *
                                             hash01(h + 41u),
                                0.05f, 1.0f);

        BotanicalBranchNode child;
        child.id = uniqueId(ctx, parent.id, static_cast<std::uint32_t>(i),
                            level);
        child.parentId = parent.id;
        child.level = level;
        child.start = start;
        child.end = dead ? start + dir * (length * 0.55f) : end;
        child.bend = bend;
        child.baseRadius = baseRadius;
        child.tipRadius = tipRadius;
        child.length = glm::length(child.end - start);
        child.attachment = attachment;
        child.health = health;
        child.dead = dead;
        child.broken = broken;
        child.foliageAttachment =
            !dead && !broken && health > 0.35f &&
            (level == BotanicalBranchLevel::Tertiary ||
             level == BotanicalBranchLevel::Fine ||
             (level == BotanicalBranchLevel::Secondary &&
              (profile.model == BotanicalBranchModel::HolmOakDenseCompact ||
               profile.model == BotanicalBranchModel::WhiteWillowWeeping)));
        child.foliageCapacity = child.foliageAttachment
                                    ? child.length * health *
                                          (level == BotanicalBranchLevel::Fine ? 1.25f : 0.85f)
                                    : 0.0f;
        ctx.out.nodes.push_back(child);
        if (!dead)
            generateChildren(ctx, ctx.out.nodes.back(), parentDepth + 1);
    }
}

} // namespace

BotanicalBranchHierarchy BotanicalBranchHierarchy::generate(
    const BotanicalBranchProfile& profile, std::uint64_t seed,
    tree::TreeAgeStage ageStage,
    const BotanicalBranchEnvironment& environment) {
    BotanicalBranchHierarchy out;
    BuildContext ctx;
    ctx.profile = &profile;
    ctx.seed = seed != 0u ? seed : 1u;
    ctx.development = stageDevelopment(ageStage);
    ctx.overallScale = stageScale(profile, ageStage);
    ctx.lengthFactor = envLengthFactor(environment);
    ctx.branchFactor = envLightBranchFactor(environment);
    ctx.env = environment;

    BotanicalBranchNode trunk;
    trunk.id = uniqueId(ctx, 0u, 0u, BotanicalBranchLevel::Trunk);
    trunk.parentId = 0u;
    trunk.level = BotanicalBranchLevel::Trunk;
    trunk.start = glm::vec3(0.0f);
    const float lean = profile.trunkLean * ctx.overallScale *
                       (1.0f + 0.35f * signed01(BotanicalSeed::mix(ctx.seed, 1u)));
    const float height = profile.trunkHeight * ctx.overallScale;
    const float slopeShift = std::clamp(environment.slope, 0.0f, 1.0f) *
                             profile.crownAsymmetry * 0.25f;
    trunk.end = glm::vec3(lean * height + slopeShift, height,
                          lean * height * 0.4f);
    trunk.bend = glm::vec3(-lean * height * 0.35f,
                           height * 0.06f *
                               signed01(BotanicalSeed::mix(ctx.seed, 2u)),
                           0.0f);
    trunk.baseRadius = profile.trunkRadius *
                       (0.68f + 0.32f * std::max(ctx.overallScale, 0.25f));
    trunk.tipRadius = trunk.baseRadius * 0.62f;
    trunk.length = glm::length(trunk.end - trunk.start);
    trunk.attachment = 0.0f;
    trunk.health = std::clamp(1.0f - environment.damage * 0.15f, 0.1f, 1.0f);
    trunk.dead = false;
    trunk.broken = false;
    trunk.foliageAttachment = false;
    trunk.foliageCapacity = 0.0f;
    ctx.out.nodes.push_back(trunk);
    generateChildren(ctx, ctx.out.nodes.front(), 0);
    return ctx.out;
}

std::vector<tree::TreeSegment> BotanicalBranchHierarchy::toSegments() const {
    std::vector<tree::TreeSegment> out;
    out.reserve(nodes.size());
    for (const BotanicalBranchNode& n : nodes) {
        tree::TreeSegment s;
        s.start = n.start;
        s.end = n.end;
        s.r1 = n.baseRadius;
        s.r2 = n.tipRadius;
        s.depth = static_cast<int>(n.level);
        s.branchOrder = static_cast<int>(n.level);
        if (n.level == BotanicalBranchLevel::Trunk)
            s.kind = tree::TreeSegmentKind::Trunk;
        else if (n.dead)
            s.kind = tree::TreeSegmentKind::DeadBranch;
        else if (n.broken)
            s.kind = tree::TreeSegmentKind::BrokenStub;
        else
            s.kind = tree::TreeSegmentKind::Branch;
        s.dead = n.dead;
        s.exposed = false;
        out.push_back(s);
    }
    return out;
}

std::vector<std::uint32_t> BotanicalBranchHierarchy::foliageAttachmentNodeIds()
    const {
    std::vector<std::uint32_t> ids;
    for (const BotanicalBranchNode& n : nodes)
        if (n.foliageAttachment) ids.push_back(n.id);
    return ids;
}

BotanicalBranchHierarchy BotanicalBranchHierarchy::prunedForLod(
    BotanicalBranchLod lod) const {
    BotanicalBranchHierarchy out;
    if (lod == BotanicalBranchLod::Close) {
        out.nodes = nodes;
        return out;
    }
    if (lod == BotanicalBranchLod::Medium) {
        for (const BotanicalBranchNode& n : nodes) {
            if (n.level <= BotanicalBranchLevel::Secondary ||
                n.level == BotanicalBranchLevel::Tertiary ||
                (n.id & 1u) == 0u) {
                out.nodes.push_back(n);
            }
        }
        return out;
    }
    // Far: preserve trunk, primary and a deterministic half of secondary
    // branches (recognisable crown silhouette); drop fine detail.
    for (const BotanicalBranchNode& n : nodes) {
        if (n.level == BotanicalBranchLevel::Trunk ||
            n.level == BotanicalBranchLevel::Primary) {
            out.nodes.push_back(n);
        } else if (n.level == BotanicalBranchLevel::Secondary &&
                   (n.id & 1u) == 0u) {
            // Keep parent chain connectivity: parents are trunk/primary and
            // already present.
            out.nodes.push_back(n);
        }
    }
    return out;
}

bool BotanicalBranchHierarchy::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (nodes.empty()) return fail("branch hierarchy is empty");
    std::unordered_set<std::uint32_t> ids;
    std::unordered_set<std::uint32_t> seen;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const BotanicalBranchNode& n = nodes[i];
        if (n.id == 0u || !ids.insert(n.id).second)
            return fail("branch node id is zero or duplicated");
        if (i == 0) {
            if (n.level != BotanicalBranchLevel::Trunk || n.parentId != 0u)
                return fail("first branch node must be the trunk root");
        } else {
            if (seen.count(n.parentId) == 0u)
                return fail("branch node parent must precede child");
            if (n.level == BotanicalBranchLevel::Trunk)
                return fail("only the first node may be a trunk node");
        }
        seen.insert(n.id);
        if (!std::isfinite(n.start.x) || !std::isfinite(n.start.y) ||
            !std::isfinite(n.start.z) || !std::isfinite(n.end.x) ||
            !std::isfinite(n.end.y) || !std::isfinite(n.end.z) ||
            !std::isfinite(n.baseRadius) || !std::isfinite(n.tipRadius) ||
            !std::isfinite(n.length) || !std::isfinite(n.health))
            return fail("branch node contains non-finite values");
        if (n.baseRadius <= 0.0f || n.tipRadius <= 0.0f ||
            n.tipRadius > n.baseRadius * 1.05f || n.length < 0.0f)
            return fail("branch node radius/length invalid");
        if (n.health < 0.0f || n.health > 1.0f)
            return fail("branch node health out of [0,1]");
    }
    return true;
}
