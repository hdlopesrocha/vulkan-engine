#include "src/render/passes/insects/InsectRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include <glm/gtc/quaternion.hpp>

#include "src/world/insects/InvertebrateBehavior.hpp"
#include "src/world/insects/InvertebrateSpeciesCatalog.hpp"

namespace {
constexpr float kPi = 3.14159265358979323846f;

std::uint64_t hashCombine64(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}
std::uint64_t mixBits(float v) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}
glm::quat quatFromYTo(const glm::vec3& dir) {
    const glm::vec3 d = glm::length(dir) > 1.0e-6f ? glm::normalize(dir)
                                                    : glm::vec3(0, 1, 0);
    const glm::vec3 y(0.0f, 1.0f, 0.0f);
    const float dot = glm::clamp(glm::dot(y, d), -1.0f, 1.0f);
    if (dot > 0.9999f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (dot < -0.9999f) return glm::quat(0.0f, 1.0f, 0.0f, 0.0f);
    const glm::vec3 axis = glm::normalize(glm::cross(y, d));
    return glm::angleAxis(std::acos(dot), axis);
}
glm::quat basisQuat(const glm::vec3& forward, const glm::vec3& up) {
    glm::vec3 f = forward - up * glm::dot(forward, up);
    if (glm::length(f) < 1.0e-5f) f = glm::vec3(1, 0, 0) - up * up.x;
    if (glm::length(f) < 1.0e-5f) f = glm::vec3(0, 0, 1);
    f = glm::normalize(f);
    const glm::vec3 u = glm::normalize(up);
    const glm::vec3 r = glm::cross(f, u);
    const glm::mat3 m(f, u, r);
    return glm::normalize(glm::quat_cast(m));
}
void setBounds(DynamicSdfBodyGpu& body, const glm::vec3& center,
               const glm::vec3& halfExtents) {
    body.posType = glm::vec4(center, 0.0f);
    body.boundsMin = glm::vec4(center - halfExtents, 0.0f);
    body.boundsMax = glm::vec4(center + halfExtents, 0.0f);
}
void addEllipsoid(std::vector<DynamicSdfBodyGpu>& out,
                  const glm::vec3& worldPos, const glm::quat& worldRot,
                  const glm::vec3& localCenter, const glm::vec3& radii,
                  std::uint8_t style, std::uint32_t seed,
                  std::uint32_t region) {
    DynamicSdfBodyGpu b;
    const glm::vec3 p = worldPos + worldRot * localCenter;
    const float maxR = std::max(radii.x, std::max(radii.y, radii.z));
    b.rot = glm::vec4(worldRot.x, worldRot.y, worldRot.z, worldRot.w);
    b.shape = glm::vec4(radii, 0.0f);
    setBounds(b, p, glm::vec3(maxR * 1.05f + 0.02f));
    b.meta = glm::uvec4(seed, region, style, DynamicSdfBodyGpu::kEllipsoid);
    out.push_back(b);
}
void addLimb(std::vector<DynamicSdfBodyGpu>& out, const glm::vec3& a,
             const glm::vec3& b, float radiusA, float radiusB,
             std::uint8_t style, std::uint32_t seed, std::uint32_t region) {
    const glm::vec3 delta = b - a;
    const float length = glm::length(delta);
    if (length < 1.0e-4f) return;
    DynamicSdfBodyGpu body;
    const glm::vec3 mid = 0.5f * (a + b);
    const glm::quat q = quatFromYTo(delta);
    body.rot = glm::vec4(q.x, q.y, q.z, q.w);
    body.shape = glm::vec4(std::max(radiusA, 1.0e-4f),
                           std::max(radiusB, 1.0e-4f), 0.5f * length, 0.0f);
    const float maxR = std::max(radiusA, radiusB);
    setBounds(body, mid, glm::vec3(0.5f * length + maxR + 0.02f));
    body.meta = glm::uvec4(seed, region, style, DynamicSdfBodyGpu::kCapsule);
    out.push_back(body);
}
bool sphereInFrustum(const glm::mat4& viewProj, const glm::vec3& p,
                     float radius) {
    const glm::vec4 clip = viewProj * glm::vec4(p, 1.0f);
    if (clip.w <= 0.0001f) return false;
    const float margin = radius * 1.5f;
    return clip.x >= -(clip.w + margin) && clip.x <= (clip.w + margin) &&
           clip.y >= -(clip.w + margin) && clip.y <= (clip.w + margin) &&
           clip.z >= -clip.w - margin;
}
std::uint64_t poseSignature(const InsectRenderItem& i, int lod) {
    std::uint64_t h = mixBits(i.position.x);
    h = hashCombine64(h, mixBits(i.position.y));
    h = hashCombine64(h, mixBits(i.previousPosition.x));
    h = hashCombine64(h, mixBits(i.previousPosition.y));
    h = hashCombine64(h, mixBits(i.elevationMeters));
    h = hashCombine64(h, mixBits(i.altitudeMeters));
    h = hashCombine64(h, mixBits(i.speedMps));
    h = hashCombine64(h, mixBits(i.wingPhase));
    h = hashCombine64(h, mixBits(i.scale));
    h = hashCombine64(h, mixBits(i.groundNormal.x));
    h = hashCombine64(h, mixBits(i.groundNormal.y));
    h = hashCombine64(h, mixBits(i.groundNormal.z));
    h = hashCombine64(h, mixBits(i.heading.x));
    h = hashCombine64(h, mixBits(i.heading.y));
    h = hashCombine64(h, i.behavior);
    h = hashCombine64(h, i.kind);
    h = hashCombine64(h, i.speciesIndex);
    h = hashCombine64(h, i.aggregateCount);
    h = hashCombine64(h, static_cast<std::uint64_t>(lod));
    h = hashCombine64(h, i.hasWings ? 1u : 0u);
    h = hashCombine64(h, i.hasTrail ? 1u : 0u);
    h = hashCombine64(h, i.swarming ? 1u : 0u);
    return h;
}

void buildInsectBodies(const InsectRenderItem& item,
                       const InvertebrateSpeciesProfile& p, int lod,
                       std::vector<DynamicSdfBodyGpu>& out) {
    out.clear();
    const float visualScale = std::clamp(p.visualScale, 0.25f, 8.0f);
    const float scale = std::max(0.1f, item.scale) * visualScale;
    // Visualization exaggeration: small insects are enlarged to a minimum
    // procedural body length so they remain visible in the world renderer.
    const float L = std::max(0.10f, p.bodyLengthMeters * scale);
    const float H = std::max(0.04f, p.bodyHeightMeters * scale);
    const float span = p.wingSpanMeters > 0.0f
        ? std::max(0.10f, p.wingSpanMeters * scale) : 0.0f;
    const std::uint32_t seed = static_cast<std::uint32_t>(
        item.id ^ (item.id >> 32u) ^ (item.speciesIndex * 0x9E3779B9u) ^
        0x16u);
    const std::uint32_t region = 0u;
    const std::uint8_t bodyStyle = p.bodyMaterialStyle;
    const std::uint8_t secondaryStyle = p.secondaryMaterialStyle;
    const std::uint8_t accentStyle = p.accentMaterialStyle;

    const glm::vec2 heading = glm::length(item.heading) > 1.0e-5f
        ? glm::normalize(item.heading) : glm::vec2(1.0f, 0.0f);
    glm::vec3 up = item.groundNormal;
    if (glm::length(up) < 1.0e-5f) up = glm::vec3(0, 1, 0);
    const bool flying = item.hasWings && item.altitudeMeters > 0.12f;
    up = glm::normalize(flying ? glm::vec3(0, 1, 0) : up);
    const glm::quat worldRot = basisQuat(
        glm::vec3(heading.x, 0.0f, heading.y), up);
    const glm::vec3 base(item.position.x,
                         item.elevationMeters +
                             std::max(0.0f, item.altitudeMeters),
                         item.position.y);

    if (item.kind == 1u) {
        // Colony entrance / nest mound marker.
        const float mound = std::max(0.22f, L * 3.0f);
        const float countBoost = std::min(1.8f,
            1.0f + 0.10f * std::log2(std::max(1.0f,
                static_cast<float>(item.aggregateCount))));
        addEllipsoid(out, base, glm::quat(1, 0, 0, 0),
                     glm::vec3(0.0f, 0.06f * countBoost, 0.0f),
                     glm::vec3(mound * 0.65f * countBoost,
                               0.09f * countBoost,
                               mound * 0.65f * countBoost),
                     secondaryStyle, seed, region);
        addEllipsoid(out, base, glm::quat(1, 0, 0, 0),
                     glm::vec3(0.0f, 0.15f * countBoost, 0.0f),
                     glm::vec3(mound * 0.22f, 0.045f, mound * 0.22f),
                     accentStyle, seed + 1u, region);
        return;
    }
    if (item.kind == 2u) {
        // Aggregated population / colony swarm marker: one scaled ellipsoid
        // whose size grows sublinearly with aggregate count (bounded).
        const float count = std::max(1.0f,
            static_cast<float>(item.aggregateCount));
        const float boost = std::min(2.4f,
            0.75f + 0.20f * std::log2(1.0f + count));
        const float mL = L * boost;
        const float mH = H * boost;
        addEllipsoid(out, base, worldRot,
                     glm::vec3(0.0f, mH * 0.55f, 0.0f),
                     glm::vec3(mL * 0.42f, mH * 0.42f, mL * 0.28f),
                     bodyStyle, seed, region);
        if (item.swarming && item.aggregateCount > 4u) {
            const float phase = item.wingPhase;
            for (int k = 0; k < 2; ++k) {
                const float a = phase + static_cast<float>(k) * kPi;
                addEllipsoid(out, base, worldRot,
                             glm::vec3(std::cos(a) * mL * 0.55f,
                                       mH * (0.65f + 0.25f * std::sin(a)),
                                       std::sin(a) * mL * 0.55f),
                             glm::vec3(mL * 0.16f, mH * 0.16f,
                                       mL * 0.12f),
                             k == 0 ? secondaryStyle : accentStyle,
                             seed + 2u + static_cast<std::uint32_t>(k),
                             region);
            }
        }
        return;
    }

    // Individual insect body: abdomen, thorax, head, legs, wings, antennae.
    const float bodyY = H * 0.55f;
    const glm::vec3 abdomenCenter(-L * 0.18f, bodyY, 0.0f);
    const glm::vec3 thoraxCenter(L * 0.05f, bodyY, 0.0f);
    const glm::vec3 headCenter(L * 0.34f, bodyY + H * 0.03f, 0.0f);
    if (lod == 2) {
        addEllipsoid(out, base, worldRot, thoraxCenter,
                     glm::vec3(L * 0.42f, H * 0.42f, L * 0.24f),
                     bodyStyle, seed, region);
        return;
    }
    addEllipsoid(out, base, worldRot, abdomenCenter,
                 glm::vec3(L * 0.26f, H * 0.40f, L * 0.20f),
                 bodyStyle, seed, region);
    addEllipsoid(out, base, worldRot, thoraxCenter,
                 glm::vec3(L * 0.20f, H * 0.44f, L * 0.21f),
                 secondaryStyle, seed + 1u, region);
    addEllipsoid(out, base, worldRot, headCenter,
                 glm::vec3(L * 0.12f, H * 0.32f, L * 0.15f),
                 accentStyle, seed + 2u, region);
    if (lod == 0) {
        const bool resting = item.behavior == static_cast<std::uint8_t>(
            InvertebrateBehavior::Resting) ||
            item.behavior == static_cast<std::uint8_t>(
                InvertebrateBehavior::SeekingShelter);
        const float stride = glm::clamp(item.speedMps / 0.8f, 0.0f, 1.0f);
        const float gait = (item.speedMps > 0.03f && !flying && !resting)
            ? (0.16f + 0.35f * stride) : 0.0f;
        const float phase = item.wingPhase;
        const float legRadius = std::max(0.008f, H * 0.07f);
        for (int side = -1; side <= 1; side += 2) {
            for (int k = 0; k < 3; ++k) {
                const float x = -L * 0.18f + static_cast<float>(k) * L * 0.18f;
                const float swing = std::sin(phase + static_cast<float>(k) *
                    2.1f + (side > 0 ? 0.0f : kPi)) * gait * L * 0.35f;
                const glm::vec3 hip(x, bodyY - H * 0.20f,
                                    side * L * 0.16f);
                const glm::vec3 foot(x + swing, 0.015f,
                                     side * L * (0.36f + 0.05f * k));
                addLimb(out, base + worldRot * hip, base + worldRot * foot,
                        legRadius, legRadius * 0.65f, accentStyle,
                        seed + 10u + static_cast<std::uint32_t>(k * 2 + side + 1),
                        region);
            }
        }
        if (p.hasWings && span > 0.0f) {
            const float flap = flying
                ? std::sin(phase) * 0.55f : 0.08f;
            for (int side = -1; side <= 1; side += 2) {
                const glm::vec3 root = thoraxCenter +
                    glm::vec3(0.0f, H * 0.35f, side * L * 0.10f);
                const glm::vec3 tip = root + glm::vec3(
                    -L * 0.16f, flap * span * 0.40f, side * span * 0.55f);
                addLimb(out, base + worldRot * root, base + worldRot * tip,
                        std::max(0.02f, span * 0.045f),
                        std::max(0.008f, span * 0.016f), secondaryStyle,
                        seed + 20u + static_cast<std::uint32_t>(side + 1),
                        region);
            }
        }
        if (p.category == InvertebrateCategory::Bee ||
            p.category == InvertebrateCategory::ButterflyMoth ||
            p.category == InvertebrateCategory::Ant ||
            p.category == InvertebrateCategory::Fly ||
            p.category == InvertebrateCategory::PollinatingInsect) {
            for (int side = -1; side <= 1; side += 2) {
                const glm::vec3 a0 = headCenter +
                    glm::vec3(L * 0.08f, H * 0.18f, side * L * 0.05f);
                const glm::vec3 a1 = a0 +
                    glm::vec3(L * 0.20f, H * 0.18f, side * L * 0.12f);
                addLimb(out, base + worldRot * a0, base + worldRot * a1,
                        legRadius * 0.75f, legRadius * 0.40f, accentStyle,
                        seed + 30u + static_cast<std::uint32_t>(side + 1),
                        region);
            }
        }
    }
    if (item.hasTrail && item.speedMps > 0.2f && lod <= 1) {
        const glm::vec3 prev(item.previousPosition.x,
                             item.elevationMeters +
                                 std::max(0.0f, item.altitudeMeters),
                             item.previousPosition.y);
        if (glm::length(prev - base) > 0.05f)
            addLimb(out, prev, base, std::max(0.006f, H * 0.045f),
                    std::max(0.004f, H * 0.03f), accentStyle, seed + 40u,
                    region);
    }
}
} // namespace

void InsectRenderer::reset() {
    poseCache_.clear();
    stats_ = Stats{};
}

void InsectRenderer::build(const InsectRenderSnapshot& snapshot,
                           const std::vector<InvertebrateSpeciesProfile>& profiles,
                           const glm::mat4& viewProj,
                           const glm::vec3& cameraPosition,
                           std::vector<DynamicSdfBodyGpu>& outBodies) {
    outBodies.clear();
    stats_ = Stats{};
    if (!snapshot.valid()) {
        poseCache_.clear();
        return;
    }
    const auto& items = snapshot.items();
    stats_.totalSnapshotItems = static_cast<std::uint32_t>(items.size());
    const auto& resolvedProfiles = profiles.empty()
        ? defaultInvertebrateSpeciesProfiles() : profiles;
    const float nearDist = snapshot.nearLodDistanceMeters();
    const float farDist = snapshot.farLodDistanceMeters();
    const int maxBodies = std::max(1, snapshot.maxRenderBodies());
    const int renderQuality = std::clamp(snapshot.renderQuality(), 0, 2);

    struct Candidate {
        const InsectRenderItem* item = nullptr;
        float distance = 0.0f;
        int lod = 2;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(items.size());
    for (const InsectRenderItem& item : items) {
        if (item.speciesIndex >= resolvedProfiles.size()) {
            ++stats_.culledItems;
            continue;
        }
        const InvertebrateSpeciesProfile& p =
            resolvedProfiles[item.speciesIndex];
        const glm::vec3 p3(item.position.x,
                           item.elevationMeters +
                               std::max(0.0f, item.altitudeMeters),
                           item.position.y);
        const float dx = p3.x - cameraPosition.x;
        const float dz = p3.z - cameraPosition.z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        int lod = 2;
        if (item.kind == 0u) {
            if (renderQuality == 0) lod = 2;
            else if (renderQuality == 1) lod = dist <= farDist ? 1 : 2;
            else lod = dist <= nearDist ? 0 : (dist <= farDist ? 1 : 2);
        } else if (item.kind == 1u) {
            lod = dist <= farDist ? 0 : 2;
        } else {
            lod = 2;
        }
        const float visualL = std::max(0.10f,
            p.bodyLengthMeters * std::max(0.1f, item.scale) *
                std::clamp(p.visualScale, 0.25f, 8.0f));
        const float radius = std::max(0.35f,
            visualL * (item.kind == 0u ? 1.5f : 3.0f) *
                (item.kind == 2u
                     ? std::min(2.4f, 0.75f + 0.20f *
                         std::log2(1.0f + std::max(1.0f,
                             static_cast<float>(item.aggregateCount))))
                     : 1.0f));
        if (!sphereInFrustum(viewProj, p3, radius)) {
            ++stats_.culledItems;
            continue;
        }
        Candidate c;
        c.item = &item;
        c.distance = dist;
        c.lod = lod;
        candidates.push_back(c);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) {
            const bool aAgg = a.item->kind != 0u;
            const bool bAgg = b.item->kind != 0u;
            if (aAgg != bAgg) return !aAgg;
            if (a.item->kind != b.item->kind)
                return a.item->kind < b.item->kind;
            if (a.distance != b.distance) return a.distance < b.distance;
            return a.item->id < b.item->id;
        });
    for (const Candidate& c : candidates) {
        const InsectRenderItem& item = *c.item;
        const InvertebrateSpeciesProfile& p =
            resolvedProfiles[item.speciesIndex];
        const std::uint64_t sig = poseSignature(item, c.lod);
        auto& cache = poseCache_[item.id];
        bool reused = cache.signature == sig && !cache.bodies.empty() &&
                      item.id != 0u;
        if (!reused) {
            cache.bodies.clear();
            buildInsectBodies(item, p, c.lod, cache.bodies);
            cache.signature = sig;
        }
        if (outBodies.size() + cache.bodies.size() >
            static_cast<std::size_t>(maxBodies)) {
            ++stats_.capSkippedItems;
            continue;
        }
        outBodies.insert(outBodies.end(), cache.bodies.begin(),
                         cache.bodies.end());
        ++stats_.visibleItems;
        if (reused) ++stats_.reusedItems; else ++stats_.updatedItems;
        if (item.kind == 1u) ++stats_.colonyMarkers;
        else if (item.kind == 2u) ++stats_.swarmMarkers;
        else if (c.lod == 0) ++stats_.nearLodItems;
        else if (c.lod == 1) ++stats_.midLodItems;
        else ++stats_.farLodItems;
    }
    stats_.bodyCount = static_cast<std::uint32_t>(outBodies.size());
    if (poseCache_.size() > items.size() + 256u) {
        std::unordered_map<std::uint64_t, CachedPose> kept;
        for (const Candidate& c : candidates) {
            auto it = poseCache_.find(c.item->id);
            if (it != poseCache_.end())
                kept.emplace(c.item->id, std::move(it->second));
        }
        poseCache_ = std::move(kept);
    }
}
