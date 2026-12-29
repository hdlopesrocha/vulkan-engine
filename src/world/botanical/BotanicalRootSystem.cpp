#include "src/world/botanical/BotanicalRootSystem.hpp"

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

float stageScale(const BotanicalRootProfile& profile,
                 tree::TreeAgeStage stage) {
    const int index = std::clamp(static_cast<int>(stage), 0,
                                 static_cast<int>(tree::kTreeAgeStageCount) - 1);
    return profile.stageScale[static_cast<std::size_t>(index)];
}

float stageCountFactor(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return 0.28f;
        case tree::TreeAgeStage::Young:   return 0.58f;
        case tree::TreeAgeStage::Mature:  return 1.0f;
        case tree::TreeAgeStage::Old:     return 1.10f;
        case tree::TreeAgeStage::Ancient: return 1.18f;
        default:                          return 1.0f;
    }
}

glm::vec3 bezierPoint(const glm::vec3& a, const glm::vec3& bend,
                      const glm::vec3& b, float t) {
    const glm::vec3 c = 0.5f * (a + b) + bend;
    const float u = 1.0f - t;
    return u * u * a + 2.0f * u * t * c + t * t * b;
}

struct RootBuildContext {
    const BotanicalRootProfile* profile = nullptr;
    const BotanicalRootTerrain* terrain = nullptr;
    BotanicalRootEnvironment env;
    std::uint64_t seed = 1u;
    float overall = 1.0f;
    float countFactor = 1.0f;
    float soilDepthScale = 1.0f;
    BotanicalRootSystem out;
    std::unordered_set<std::uint32_t> usedIds;
};

std::uint32_t rootId(RootBuildContext& ctx, std::uint32_t parentId,
                     std::uint32_t ordinal, BotanicalRootOrder order,
                     bool surface) {
    const std::uint64_t h = BotanicalSeed::mix(
        ctx.seed, static_cast<std::uint64_t>(parentId) * 1315423911ull ^
                      static_cast<std::uint64_t>(ordinal) * 2654435761ull ^
                      static_cast<std::uint64_t>(order) * 0x9e3779b97f4a7c15ull ^
                      (surface ? 0x51ed270bull : 0x1234567ull));
    std::uint32_t id = static_cast<std::uint32_t>(h ^ (h >> 32));
    if (id == 0u) id = 1u;
    while (!ctx.usedIds.insert(id).second)
        id = id * 1664525u + 1013904223u;
    return id;
}

float effectiveSoilDepth(const RootBuildContext& ctx, float x, float z) {
    float depth = ctx.terrain->soilDepthAt(x, z) * ctx.soilDepthScale;
    // Resistance limits penetration in rocky/compacted soil.
    depth /= 1.0f + 0.35f * std::clamp(
        ctx.terrain->resistanceAt(x, z, depth * 0.5f) *
            ctx.profile->soilResistanceResponse + ctx.env.competition * 0.2f,
        0.0f, 2.0f);
    return std::max(0.06f, depth);
}

bool probeBlocked(const RootBuildContext& ctx, const glm::vec3& p,
                  float x, float z, bool surface) {
    if (ctx.terrain->isInsideObstacle(p)) return true;
    const float ground = ctx.terrain->heightAt(x, z);
    const float depth = ground - p.y;
    if (!surface && depth > effectiveSoilDepth(ctx, x, z)) return true;
    if (surface && depth > 0.18f) return true;
    return false;
}

float terrainMoisture(const RootBuildContext& ctx, float x, float z,
                      float depth, BotanicalRootEnvironment env) {
    const float m = ctx.terrain->moistureAt(x, z, depth) * env.moistureScale;
    return std::clamp(m + env.nutrientAvailability * 0.10f, 0.0f, 1.0f);
}

struct PathResult {
    glm::vec3 end{0.0f};
    glm::vec3 bend{0.0f};
    bool reached = false;
};

PathResult growPath(const RootBuildContext& ctx, const glm::vec3& start,
                    glm::vec3 direction, float totalLength, float depthBias,
                    bool surface) {
    PathResult result;
    const int steps = 5;
    const float stepLength = totalLength / static_cast<float>(steps);
    glm::vec3 pos = start;
    glm::vec3 prev = start;
    glm::vec3 midSample = start;
    direction = safeNorm(direction, {0.0f, -1.0f, 0.0f});
    for (int s = 0; s < steps; ++s) {
        const float depthHere = ctx.terrain->heightAt(pos.x, pos.z) - pos.y;
        const float moisture =
            terrainMoisture(ctx, pos.x, pos.z, depthHere, ctx.env);
        const float moistureX =
            terrainMoisture(ctx, pos.x + 0.12f, pos.z, depthHere, ctx.env) -
            terrainMoisture(ctx, pos.x - 0.12f, pos.z, depthHere, ctx.env);
        const float moistureZ =
            terrainMoisture(ctx, pos.x, pos.z + 0.12f, depthHere, ctx.env) -
            terrainMoisture(ctx, pos.x, pos.z - 0.12f, depthHere, ctx.env);
        const float resistance =
            ctx.terrain->resistanceAt(pos.x, pos.z, std::max(0.0f, depthHere));
        const float hydro = ctx.profile->hydrotropism *
                            (0.55f + 0.45f * ctx.profile->moistureSeek) *
                            (0.75f + 0.25f * moisture) *
                            (1.0f + ctx.env.moistureScale * 0.2f);
        direction += glm::vec3(moistureX, 0.0f, moistureZ) * hydro * 1.6f;
        if (!surface) {
            direction.y -= ctx.profile->gravitropism * depthBias * 0.35f;
            direction.y += ctx.profile->soilResistanceResponse * resistance *
                           0.12f;
            direction.x += signed01(BotanicalSeed::mix(
                              ctx.seed, static_cast<std::uint64_t>(s) * 97ull +
                                            static_cast<std::uint64_t>(pos.x * 31.0f))) *
                           ctx.profile->tortuosity * 0.22f;
            direction.z += signed01(BotanicalSeed::mix(
                              ctx.seed, static_cast<std::uint64_t>(s) * 53ull +
                                            static_cast<std::uint64_t>(pos.z * 37.0f))) *
                           ctx.profile->tortuosity * 0.22f;
        } else {
            // Surface roots follow the terrain contour and stay at/near it.
            const glm::vec3 n = ctx.terrain->normalAt(pos.x, pos.z);
            direction.y = direction.y * 0.25f + n.y * 0.15f;
        }
        direction = safeNorm(direction, {0.0f, -1.0f, 0.0f});
        glm::vec3 next = pos + direction * stepLength;
        if (!surface) {
            const float ground = ctx.terrain->heightAt(next.x, next.z);
            const float allowedDepth = effectiveSoilDepth(ctx, next.x, next.z);
            const float minY = ground - allowedDepth + 0.02f;
            if (next.y < minY) {
                next.y = minY;
                direction.y = std::max(direction.y, 0.0f);
            }
        } else {
            next.y = ctx.terrain->heightAt(next.x, next.z) + 0.015f;
        }
        if (probeBlocked(ctx, next, next.x, next.z, surface)) {
            bool deflected = false;
            const float angles[] = {0.75f, -0.75f, 1.45f, -1.45f};
            for (float angle : angles) {
                const float ca = std::cos(angle);
                const float sa = std::sin(angle);
                const glm::vec3 altDir = safeNorm(
                    glm::vec3(direction.x * ca - direction.z * sa,
                              direction.y + 0.15f,
                              direction.x * sa + direction.z * ca),
                    direction);
                glm::vec3 alt = pos + altDir * stepLength;
                if (!surface)
                    alt.y = std::min(alt.y,
                        ctx.terrain->heightAt(alt.x, alt.z) - 0.04f);
                else
                    alt.y = ctx.terrain->heightAt(alt.x, alt.z) + 0.015f;
                if (!probeBlocked(ctx, alt, alt.x, alt.z, surface)) {
                    next = alt;
                    direction = altDir;
                    deflected = true;
                    break;
                }
            }
            if (!deflected) break;
        }
        prev = pos;
        pos = next;
        result.reached = true;
        if (s == steps / 2) midSample = pos;
    }
    result.end = pos;
    // Quadratic bend approximates the sampled curve while keeping the root
    // curve control compact.
    result.bend = (midSample - 0.5f * (start + pos));
    const float maxBend = glm::length(pos - start) * 0.35f;
    const float bendLen = glm::length(result.bend);
    if (bendLen > maxBend && bendLen > 1e-6f)
        result.bend *= maxBend / bendLen;
    (void)prev;
    return result;
}

struct RootNodeInserter {
    RootBuildContext* ctx = nullptr;

    BotanicalRootNode addUnderground(const BotanicalRootNode& parent,
                                     BotanicalRootOrder order,
                                     std::uint32_t ordinal,
                                     const glm::vec3& start,
                                     const PathResult& path, float baseRadius,
                                     bool surface = false) {
        BotanicalRootNode n;
        n.id = rootId(*ctx, parent.id, ordinal, order, surface);
        n.parentId = parent.id;
        n.order = order;
        n.start = start;
        n.end = path.end;
        n.bend = path.bend;
        n.length = glm::length(n.end - n.start);
        n.baseRadius = std::max(0.001f, baseRadius);
        n.tipRadius = std::max(0.0005f, baseRadius * ctx->profile->taper);
        n.depth = std::max(0.0f, ctx->terrain->heightAt((n.start.x + n.end.x) * 0.5f,
                                                       (n.start.z + n.end.z) * 0.5f) -
                                  std::min(n.start.y, n.end.y));
        n.health = std::clamp(1.0f - ctx->env.damage * 0.25f, 0.1f, 1.0f);
        n.surface = surface;
        n.dead = ctx->env.damage > 0.5f && hash01(n.id * 7919u) <
                                       ctx->env.damage * 0.18f;
        n.broken = !n.dead && ctx->env.damage > 0.4f &&
                   hash01(n.id * 3571u) < ctx->env.damage * 0.12f;
        if (n.dead || n.broken) n.health *= 0.4f;
        return n;
    }

    void generateChildren(const BotanicalRootNode& parent, int orderLevel) {
        // Structural SDF hierarchy stops at tertiary roots; finer absorptive
        // roots are aggregated as BotanicalFineRootCluster records.
        if (orderLevel >= static_cast<int>(BotanicalRootOrder::Tertiary)) return;
        const BotanicalRootOrder childOrder =
            static_cast<BotanicalRootOrder>(orderLevel + 1);
        int count = 0;
        if (childOrder == BotanicalRootOrder::Secondary)
            count = ctx->profile->secondaryCount;
        else if (childOrder == BotanicalRootOrder::Tertiary)
            count = ctx->profile->tertiaryCount;
        else
            count = 1;
        const float cntF = ctx->countFactor;
        const float scaled = std::max(
            0.0f, static_cast<float>(count) * cntF *
                      (0.60f + 0.40f * terrainMoisture(
                          *ctx, parent.end.x, parent.end.z, parent.depth, ctx->env)));
        int actual = static_cast<int>(std::lround(scaled));
        if (childOrder == BotanicalRootOrder::Secondary)
            actual = std::max(1, actual);
        if (static_cast<int>(ctx->out.underground.size()) +
                static_cast<int>(ctx->out.surface.size()) >
            2600)
            return;
        if (parent.dead) return;

        for (int i = 0; i < actual; ++i) {
            const std::uint64_t h = BotanicalSeed::mix(
                ctx->seed, static_cast<std::uint64_t>(parent.id) * 37ull +
                               static_cast<std::uint64_t>(i) * 131ull +
                               static_cast<std::uint64_t>(childOrder));
            const float t = 0.25f + 0.65f * ((static_cast<float>(i) + 0.5f) /
                                             static_cast<float>(std::max(actual, 1)));
            const glm::vec3 attach = bezierPoint(parent.start, parent.bend,
                                                 parent.end, t);
            const glm::vec3 parentDir =
                safeNorm(parent.end - parent.start, {1.0f, 0.0f, 0.0f});
            const float az = static_cast<float>(i) * 2.39996323f +
                             signed01(h + 5u) * 0.4f;
            const float angle =
                glm::radians(ctx->profile->branchingAngleDeg +
                             signed01(h + 7u) * 18.0f);
            const glm::vec3 ref = std::abs(parentDir.y) > 0.93f
                                      ? glm::vec3(1.0f, 0.0f, 0.0f)
                                      : glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 side = safeNorm(glm::cross(ref, parentDir),
                                            {1.0f, 0.0f, 0.0f});
            const glm::vec3 binormal = safeNorm(glm::cross(parentDir, side),
                                                {0.0f, 0.0f, 1.0f});
            const glm::vec3 radial = side * std::cos(az) +
                                     binormal * std::sin(az);
            glm::vec3 dir = parentDir * std::cos(angle) +
                            radial * std::sin(angle);
            dir.y -= 0.10f;
            dir = safeNorm(dir, parentDir);
            const float childLen = std::max(
                0.05f, parent.length * (0.42f + 0.18f * hash01(h + 11u)) *
                           (childOrder == BotanicalRootOrder::Fine ? 0.55f : 0.75f));
            const float baseRadius = std::max(
                0.0015f, parent.tipRadius * (0.55f + 0.20f * hash01(h + 13u)));
            const PathResult path = growPath(*ctx, attach, dir, childLen,
                                             0.85f, false);
            if (!path.reached) continue;
            BotanicalRootNode child = addUnderground(
                parent, childOrder, static_cast<std::uint32_t>(i), attach,
                path, baseRadius, false);
            if (child.length < 0.02f) continue;
            ctx->out.underground.push_back(child);
            generateChildren(child, orderLevel + 1);

            // Fine absorptive root clusters attached along secondary and
            // tertiary roots (aggregate representation, no SDF primitives).
            if (childOrder == BotanicalRootOrder::Secondary ||
                childOrder == BotanicalRootOrder::Tertiary) {
                const float moisture =
                    terrainMoisture(*ctx, child.end.x, child.end.z,
                                    child.depth, ctx->env);
                const float fineCount =
                    ctx->profile->fineRootDensity * ctx->countFactor *
                    (0.5f + moisture) * (childOrder == BotanicalRootOrder::Tertiary ? 2.0f : 1.0f);
                const int clusters = static_cast<int>(std::floor(fineCount + 0.5f));
                for (int c = 0; c < std::min(clusters, 3); ++c) {
                    const float tt = 0.35f + 0.22f * static_cast<float>(c);
                    glm::vec3 cp = bezierPoint(child.start, child.bend,
                                               child.end, std::min(tt, 1.0f));
                    const float ground =
                        ctx->terrain->heightAt(cp.x, cp.z);
                    cp.y = std::clamp(cp.y, ground - effectiveSoilDepth(*ctx, cp.x, cp.z),
                                      ground - 0.02f);
                    if (probeBlocked(*ctx, cp, cp.x, cp.z, false)) {
                        // Try shifting slightly upward/lateral.
                        cp.y += 0.06f;
                        if (probeBlocked(*ctx, cp, cp.x, cp.z, false)) continue;
                    }
                    BotanicalFineRootCluster cluster;
                    cluster.center = cp;
                    cluster.radius = ctx->profile->fineClusterRadius *
                                     (0.7f + 0.6f * hash01(h + 31u + c));
                    cluster.density = std::clamp(
                        ctx->profile->fineRootDensity * moisture, 0.0f, 1.0f);
                    cluster.moisture = moisture;
                    cluster.depth = std::max(0.0f, ground - cp.y);
                    cluster.health = child.health;
                    ctx->out.fineRoots.push_back(cluster);
                }
            }
        }
    }
};

} // namespace

BotanicalRootSystem BotanicalRootSystem::generate(
    const BotanicalRootProfile& profile, std::uint64_t seed, float trunkRadius,
    tree::TreeAgeStage ageStage, const BotanicalRootTerrain& terrain,
    const BotanicalRootEnvironment& environment) {
    RootBuildContext ctx;
    ctx.profile = &profile;
    ctx.terrain = &terrain;
    ctx.env = environment;
    ctx.seed = seed != 0u ? seed : 1u;
    ctx.overall = stageScale(profile, ageStage);
    ctx.countFactor = stageCountFactor(ageStage);
    ctx.soilDepthScale = std::max(0.2f, environment.soilDepthScale);
    RootNodeInserter inserter;
    inserter.ctx = &ctx;

    // Root collar connects trunk base to the root crown below ground.
    BotanicalRootNode collar;
    collar.id = rootId(ctx, 0u, 0u, BotanicalRootOrder::Collar, false);
    collar.parentId = 0u;
    collar.order = BotanicalRootOrder::Collar;
    collar.start = glm::vec3(0.0f);
    const float collarDepth = std::min(0.22f, profile.maxDepth * ctx.overall * 0.22f);
    const float ground0 = terrain.heightAt(0.0f, 0.0f);
    collar.end = glm::vec3(0.0f, ground0 - std::max(0.05f, collarDepth), 0.0f);
    collar.bend = glm::vec3(0.0f);
    collar.length = glm::length(collar.end - collar.start);
    collar.baseRadius = std::max(0.002f, trunkRadius *
                                             profile.structuralRadiusRatio);
    collar.tipRadius = collar.baseRadius * 0.82f;
    collar.depth = collar.length;
    collar.health = std::clamp(1.0f - environment.damage * 0.15f, 0.1f, 1.0f);
    ctx.out.underground.push_back(collar);

    const int primaryCount = std::max(
        1, static_cast<int>(std::lround(
               static_cast<float>(profile.primaryCount) * ctx.countFactor)));
    for (int i = 0; i < primaryCount; ++i) {
        const std::uint64_t h = BotanicalSeed::mix(
            ctx.seed, static_cast<std::uint64_t>(i) * 1451ull + 17ull);
        const bool shallow =
            hash01(h + 3u) < profile.shallowFraction;
        const float attachment = 0.55f + 0.45f *
                                 (static_cast<float>(i % 3) / 2.0f);
        const glm::vec3 start = collar.start +
                                (collar.end - collar.start) * attachment;
        const float az = static_cast<float>(i) * 2.39996323f +
                         signed01(h + 5u) * 0.22f;
        const float angle = glm::radians(
            profile.lateralAngleDeg + signed01(h + 7u) * 14.0f);
        const float lateral = std::sin(angle);
        const float down = shallow ? std::cos(angle) * 0.45f
                                   : std::cos(angle) * 0.95f;
        glm::vec3 dir(std::cos(az) * lateral, -std::max(0.18f, down),
                      std::sin(az) * lateral);
        // Steep terrain naturally exposes/protrudes shallow roots on the
        // uphill side; moisture gradients bend roots toward water.
        const glm::vec3 n = terrain.normalAt(start.x, start.z);
        dir += glm::vec3(n.x, 0.0f, n.z) * profile.surfaceExposure * 0.25f;
        const float length = profile.lateralSpread * ctx.overall *
                             (shallow ? 0.72f : 0.95f) *
                             (0.78f + 0.44f * hash01(h + 11u)) *
                             (1.0f - 0.15f * std::clamp(environment.competition, 0.0f, 1.0f));
        const float depthScale = shallow ? 0.48f : 1.0f;
        const PathResult path = growPath(ctx, start, dir, length, depthScale,
                                         false);
        if (!path.reached) continue;
        const float baseRadius = collar.tipRadius *
                                 (0.58f + 0.36f * hash01(h + 13u)) *
                                 (shallow ? 0.85f : 1.15f);
        BotanicalRootNode primary = inserter.addUnderground(
            collar, BotanicalRootOrder::Primary, static_cast<std::uint32_t>(i),
            start, path, baseRadius, false);
        if (primary.length < 0.03f) continue;
        ctx.out.underground.push_back(primary);
        inserter.generateChildren(primary, static_cast<int>(BotanicalRootOrder::Primary));
    }

    // Surface root flare/exposed roots — separate vector, deterministic subset
    // based on profile exposure, age, slope and soil depth.
    const int surfaceCandidates = std::max(
        1, static_cast<int>(std::lround(
               static_cast<float>(profile.primaryCount) *
               profile.surfaceExposure * ctx.countFactor * 1.5f)));
    for (int i = 0; i < surfaceCandidates; ++i) {
        const std::uint64_t h = BotanicalSeed::mix(
            ctx.seed, static_cast<std::uint64_t>(i) * 2903ull + 59ull);
        const float slope = 1.0f - terrain.normalAt(0.0f, 0.0f).y;
        const float localDepth = terrain.soilDepthAt(0.0f, 0.0f);
        const float exposure = profile.surfaceExposure +
                               std::max(0.0f, slope - profile.surfaceExposureSlopeThreshold) * 0.9f +
                               std::max(0.0f, 0.35f - localDepth) * 0.8f;
        // Always keep at least one exposed root flare/root at the collar so
        // every species has an inspectable surface-root layer; additional
        // roots depend on exposure, slope and shallow soil.
        if (i > 0 && hash01(h + 3u) >
                         std::clamp(exposure + 0.12f, 0.0f, 1.0f))
            continue;
        const float az = static_cast<float>(i) * 2.39996323f +
                         signed01(h + 5u) * 0.35f;
        const glm::vec3 start = collar.start +
                                (collar.end - collar.start) * 0.18f;
        // Outward, slightly upward to follow surface, then along contour.
        glm::vec3 dir(std::cos(az), 0.65f, std::sin(az));
        const float length = profile.lateralSpread * ctx.overall *
                             (0.28f + 0.35f * hash01(h + 11u)) *
                             (0.55f + 0.45f * profile.surfaceExposure);
        const PathResult path = growPath(ctx, start, dir, length, 0.0f, true);
        if (!path.reached) continue;
        const float baseRadius = collar.baseRadius *
                                 (0.32f + 0.22f * hash01(h + 13u)) *
                                 (0.65f + 0.45f * profile.surfaceExposure);
        BotanicalRootNode surf = inserter.addUnderground(
            collar, BotanicalRootOrder::Primary, static_cast<std::uint32_t>(i),
            start, path, baseRadius, true);
        surf.order = BotanicalRootOrder::Secondary;
        surf.surface = true;
        surf.depth = 0.0f;
        if (surf.length < 0.03f) continue;
        ctx.out.surface.push_back(surf);
    }
    return ctx.out;
}

std::vector<tree::TreeSegment> BotanicalRootSystem::toSegments(
    bool includeUnderground, bool includeSurface) const {
    std::vector<tree::TreeSegment> out;
    auto addNode = [&](const BotanicalRootNode& n, bool isSurface) {
        tree::TreeSegment s;
        s.start = n.start;
        s.end = n.end;
        s.r1 = n.baseRadius;
        s.r2 = n.tipRadius;
        s.depth = static_cast<int>(n.order);
        s.branchOrder = static_cast<int>(n.order);
        s.kind = isSurface ? tree::TreeSegmentKind::ExposedRoot
                           : tree::TreeSegmentKind::Root;
        s.dead = n.dead;
        s.exposed = isSurface;
        out.push_back(s);
    };
    if (includeUnderground)
        for (const BotanicalRootNode& n : underground) addNode(n, false);
    if (includeSurface && surfaceVisible)
        for (const BotanicalRootNode& n : surface) addNode(n, true);
    return out;
}

std::vector<BotanicalRootNode> BotanicalRootSystem::structuralForLod(
    BotanicalRootLod lod) const {
    std::vector<BotanicalRootNode> out;
    for (const BotanicalRootNode& n : underground) {
        if (n.dead && n.order > BotanicalRootOrder::Primary) continue;
        if (lod == BotanicalRootLod::Close) {
            out.push_back(n);
        } else if (lod == BotanicalRootLod::Medium) {
            if (n.order <= BotanicalRootOrder::Tertiary) out.push_back(n);
        } else {
            if (n.order <= BotanicalRootOrder::Primary) out.push_back(n);
            else if (n.order == BotanicalRootOrder::Secondary &&
                     (n.id & 1u) == 0u)
                out.push_back(n);
        }
    }
    return out;
}

std::vector<BotanicalRootNode> BotanicalRootSystem::visibleSurface() const {
    if (!surfaceVisible) return {};
    return surface;
}

std::vector<tree::TreeSegment> BotanicalRootSystem::exposedSurfaceSegments()
    const {
    std::vector<tree::TreeSegment> out;
    if (!surfaceVisible) return out;
    for (const BotanicalRootNode& n : surface) {
        tree::TreeSegment s;
        s.start = n.start;
        s.end = n.end;
        s.r1 = n.baseRadius;
        s.r2 = n.tipRadius;
        s.depth = static_cast<int>(n.order);
        s.branchOrder = static_cast<int>(n.order);
        s.kind = tree::TreeSegmentKind::ExposedRoot;
        s.dead = n.dead;
        s.exposed = true;
        out.push_back(s);
    }
    return out;
}

std::vector<tree::TreeSegment> BotanicalRootSystem::segmentsForLod(
    BotanicalRootLod lod) const {
    if (lod == BotanicalRootLod::Far) {
        // Far LOD renders only relevant exposed surface roots (if visible);
        // underground detail is not submitted.
        return exposedSurfaceSegments();
    }
    std::vector<tree::TreeSegment> out;
    for (const BotanicalRootNode& n : structuralForLod(lod)) {
        if (n.dead && n.order > BotanicalRootOrder::Primary) continue;
        tree::TreeSegment s;
        s.start = n.start;
        s.end = n.end;
        s.r1 = n.baseRadius;
        s.r2 = n.tipRadius;
        s.depth = static_cast<int>(n.order);
        s.branchOrder = static_cast<int>(n.order);
        s.kind = tree::TreeSegmentKind::Root;
        s.dead = n.dead;
        out.push_back(s);
    }
    if (lod == BotanicalRootLod::Close) {
        const auto surfaceSegments = exposedSurfaceSegments();
        out.insert(out.end(), surfaceSegments.begin(), surfaceSegments.end());
    }
    return out;
}

bool BotanicalRootSystem::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (underground.empty()) return fail("root system has no underground roots");
    std::unordered_set<std::uint32_t> ids;
    std::unordered_set<std::uint32_t> seen;
    auto checkVector = [&](const std::vector<BotanicalRootNode>& vec,
                           bool surfaceLayer) -> bool {
        for (const BotanicalRootNode& n : vec) {
            if (n.id == 0u || !ids.insert(n.id).second)
                return fail("root node id zero or duplicated");
            if (n.parentId != 0u && seen.count(n.parentId) == 0u)
                return fail("root parent must precede child");
            seen.insert(n.id);
            if (!std::isfinite(n.start.x) || !std::isfinite(n.start.y) ||
                !std::isfinite(n.start.z) || !std::isfinite(n.end.x) ||
                !std::isfinite(n.end.y) || !std::isfinite(n.end.z) ||
                !std::isfinite(n.baseRadius) || !std::isfinite(n.tipRadius) ||
                !std::isfinite(n.length) || !std::isfinite(n.health))
                return fail("root node has non-finite values");
            if (n.baseRadius <= 0.0f || n.tipRadius <= 0.0f ||
                n.tipRadius > n.baseRadius * 1.05f || n.length < 0.0f)
                return fail("root node radius/length invalid");
            if (n.health < 0.0f || n.health > 1.0f)
                return fail("root node health out of [0,1]");
            if (surfaceLayer != n.surface && surfaceLayer)
                return fail("surface root not flagged surface");
            if (n.order == BotanicalRootOrder::Fine)
                return fail("fine roots must use aggregate clusters");
        }
        return true;
    };
    if (!checkVector(underground, false)) return false;
    if (!checkVector(surface, true)) return false;
    // Collar root must start at the trunk base.
    const BotanicalRootNode& collar = underground.front();
    if (collar.order != BotanicalRootOrder::Collar ||
        collar.parentId != 0u || glm::length(collar.start) > 1e-5f)
        return fail("root system must begin with a trunk-base collar");
    // Every primary must attach on the collar/parent line.
    for (const BotanicalRootNode& n : underground) {
        if (n.parentId == 0u) continue;
        const auto it = std::find_if(underground.begin(), underground.end(),
            [&](const BotanicalRootNode& p) { return p.id == n.parentId; });
        if (it == underground.end()) continue;
        bool onLine = false;
        for (int k = 0; k <= 8; ++k) {
            const float t = static_cast<float>(k) / 8.0f;
            const glm::vec3 p = it->start + (it->end - it->start) * t;
            if (glm::length(n.start - p) < 0.12f) { onLine = true; break; }
            const glm::vec3 qb = bezierPoint(it->start, it->bend, it->end, t);
            if (glm::length(n.start - qb) < 0.12f) { onLine = true; break; }
        }
        if (!onLine) return fail("root child does not attach to parent root");
    }
    return true;
}
