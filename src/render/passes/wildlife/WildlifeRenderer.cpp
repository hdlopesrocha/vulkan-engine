#include "src/render/passes/wildlife/WildlifeRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include <glm/gtc/quaternion.hpp>

#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"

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
    const float angle = std::acos(dot);
    return glm::angleAxis(angle, axis);
}

glm::quat basisQuat(const glm::vec3& forward, const glm::vec3& up) {
    glm::vec3 f = forward - up * glm::dot(forward, up);
    if (glm::length(f) < 1.0e-5f) f = glm::vec3(1, 0, 0) -
        up * up.x;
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
                  std::uint8_t style, std::uint32_t seed, std::uint32_t region) {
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

std::uint64_t poseSignature(const WildlifeRenderAnimal& a, int lod) {
    std::uint64_t h = mixBits(a.position.x);
    h = hashCombine64(h, mixBits(a.position.y));
    h = hashCombine64(h, mixBits(a.elevationMeters));
    h = hashCombine64(h, mixBits(a.speedMps));
    h = hashCombine64(h, mixBits(a.locomotionPhase));
    h = hashCombine64(h, mixBits(a.scale));
    h = hashCombine64(h, mixBits(a.altitudeMeters));
    h = hashCombine64(h, mixBits(a.groundNormal.x));
    h = hashCombine64(h, mixBits(a.groundNormal.y));
    h = hashCombine64(h, mixBits(a.groundNormal.z));
    h = hashCombine64(h, mixBits(a.heading.x));
    h = hashCombine64(h, mixBits(a.heading.y));
    h = hashCombine64(h, a.behavior);
    h = hashCombine64(h, a.activity);
    h = hashCombine64(h, a.developmentalStage);
    h = hashCombine64(h, static_cast<std::uint64_t>(lod));
    h = hashCombine64(h, a.speciesIndex);
    return h;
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

void buildAnimalBodies(const WildlifeRenderAnimal& a,
                       const WildlifeSpeciesProfile& p, int lod,
                       std::vector<DynamicSdfBodyGpu>& out) {
    out.clear();
    const float scale = std::max(0.05f, a.scale);
    const float L = p.bodyLengthMeters * scale;
    const float H = p.bodyHeightMeters * scale;
    const float massScale = std::cbrt(std::max(0.02f, p.bodyMassKg));
    const float bodyRadiusY = std::max(0.025f, H * 0.19f);
    const float legLength = std::max(0.03f, H * 0.42f);
    const bool resting = a.behavior ==
                             static_cast<std::uint8_t>(WildlifeBehavior::Resting) ||
                         a.behavior ==
                             static_cast<std::uint8_t>(WildlifeBehavior::Sleeping);
    const bool grazing = a.behavior ==
                             static_cast<std::uint8_t>(WildlifeBehavior::Grazing) ||
                         a.behavior ==
                             static_cast<std::uint8_t>(WildlifeBehavior::Browsing) ||
                         a.behavior ==
                             static_cast<std::uint8_t>(WildlifeBehavior::Drinking);
    const bool alert = a.behavior ==
                           static_cast<std::uint8_t>(WildlifeBehavior::Escaping) ||
                       a.behavior ==
                           static_cast<std::uint8_t>(WildlifeBehavior::Hunting) ||
                       a.behavior ==
                           static_cast<std::uint8_t>(WildlifeBehavior::Stalking);
    const bool flying = p.canFly && (a.altitudeMeters > 0.35f ||
                                     a.behavior == static_cast<std::uint8_t>(
                                         WildlifeBehavior::Escaping));
    const float stride = glm::clamp(a.speedMps / std::max(0.2f, p.runSpeedMps),
                                    0.0f, 1.0f);
    const float gaitAmp = (a.speedMps > 0.05f && !flying && !resting)
                              ? (0.18f + 0.42f * stride) : 0.0f;
    const float phase = a.locomotionPhase;
    const float bodyY = resting ? legLength * 0.25f + bodyRadiusY
                                : legLength + bodyRadiusY;

    const glm::vec2 heading = glm::length(a.heading) > 1.0e-5f
        ? glm::normalize(a.heading) : glm::vec2(1.0f, 0.0f);
    glm::vec3 up = a.groundNormal;
    if (glm::length(up) < 1.0e-5f) up = glm::vec3(0, 1, 0);
    up = glm::normalize(flying ? glm::vec3(0, 1, 0) : up);
    const glm::quat worldRot = basisQuat(glm::vec3(heading.x, 0.0f, heading.y),
                                         up);
    const glm::vec3 base(a.position.x,
                         a.elevationMeters + std::max(0.0f, a.altitudeMeters),
                         a.position.y);
    const std::uint32_t seed = static_cast<std::uint32_t>(
        a.id ^ (a.id >> 32u) ^ (a.speciesIndex * 0x9E3779B9u) ^ 0x57u);
    const std::uint32_t region = 0u;
    const auto bodyStyle = p.bodyMaterialStyle;
    const auto secondaryStyle = p.secondaryMaterialStyle;
    const auto accentStyle = p.accentMaterialStyle;

    // Torso / body.
    const glm::vec3 torsoCenter(0.0f, bodyY, 0.0f);
    const glm::vec3 torsoRadii(L * 0.34f, bodyRadiusY, L * 0.16f);
    if (lod == 2 && p.canFly) {
        // Flying far LOD: simple body ellipsoid.
        addEllipsoid(out, base, worldRot, torsoCenter, torsoRadii, bodyStyle,
                     seed, region);
        return;
    }
    if (lod == 2) {
        addEllipsoid(out, base, worldRot, torsoCenter, torsoRadii, bodyStyle,
                     seed, region);
        addEllipsoid(out, base, worldRot,
                     glm::vec3(L * 0.40f,
                               bodyY + (grazing ? -H * 0.25f : H * 0.18f),
                               0.0f),
                     glm::vec3(L * 0.12f, H * 0.10f, L * 0.10f), secondaryStyle,
                     seed + 1u, region);
        return;
    }
    addEllipsoid(out, base, worldRot, torsoCenter, torsoRadii, bodyStyle,
                 seed, region);
    // Neck and head.
    const float headY = bodyY + (grazing ? -H * 0.22f
                               : alert ? H * 0.22f : H * 0.16f);
    const glm::vec3 headCenter(L * 0.40f, headY, 0.0f);
    const glm::vec3 headRadii(L * 0.12f, H * 0.10f, L * 0.095f);
    addEllipsoid(out, base, worldRot, headCenter, headRadii, secondaryStyle,
                 seed + 1u, region);
    addLimb(out, base + worldRot * glm::vec3(L * 0.27f, bodyY + H * 0.08f, 0),
            base + worldRot * headCenter,
            std::max(0.02f, bodyRadiusY * 0.45f),
            std::max(0.018f, H * 0.055f), bodyStyle, seed + 2u, region);

    // Ears / antlers / horns.
    if (lod == 0 && p.hasEars) {
        for (int side = -1; side <= 1; side += 2) {
            addEllipsoid(out, base, worldRot,
                         headCenter + glm::vec3(-L * 0.03f, H * 0.11f,
                                                side * L * 0.065f),
                         glm::vec3(L * 0.025f, H * 0.075f, L * 0.022f),
                         accentStyle, seed + 3u + static_cast<std::uint32_t>(side + 1),
                         region);
        }
    }
    if (lod == 0 && p.hasAntlers) {
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 antlerBase = base + worldRot *
                (headCenter + glm::vec3(-L * 0.02f, H * 0.10f,
                                        side * L * 0.055f));
            const glm::vec3 antlerTip = base + worldRot *
                (headCenter + glm::vec3(-L * 0.05f, H * 0.34f,
                                        side * L * 0.18f));
            addLimb(out, antlerBase, antlerTip, std::max(0.012f, L * 0.015f),
                    std::max(0.006f, L * 0.006f), accentStyle, seed + 5u,
                    region);
        }
    }
    if (lod == 0 && p.hasHorns) {
        for (int side = -1; side <= 1; side += 2) {
            addLimb(out, base + worldRot *
                         (headCenter + glm::vec3(L * 0.02f, H * 0.08f,
                                                 side * L * 0.05f)),
                    base + worldRot *
                         (headCenter + glm::vec3(L * 0.08f, H * 0.22f,
                                                 side * L * 0.12f)),
                    std::max(0.01f, L * 0.014f), std::max(0.005f, L * 0.005f),
                    accentStyle, seed + 6u, region);
        }
    }

    // Tail.
    if (lod == 0 && p.hasTail) {
        addLimb(out, base + worldRot * glm::vec3(-L * 0.30f, bodyY + H * 0.05f, 0),
                base + worldRot * glm::vec3(-L * 0.52f, bodyY - H * 0.05f, 0),
                std::max(0.012f, L * 0.025f), std::max(0.008f, L * 0.012f),
                secondaryStyle, seed + 7u, region);
    }

    // Legs: four limbs for quadrupeds, two for birds/small bipeds.
    const bool biped = p.category == WildlifeSpeciesCategory::Bird ||
                       p.category == WildlifeSpeciesCategory::Insectivore;
    const int legPairs = biped ? 1 : 2;
    const float legRadius = std::max(0.012f,
        std::min(0.08f, H * (biped ? 0.025f : 0.035f) *
                        std::clamp(massScale * 0.25f, 0.45f, 1.3f)));
    for (int pair = 0; pair < legPairs; ++pair) {
        for (int side = -1; side <= 1; side += 2) {
            const float xBase = pair == 0 ? L * 0.22f : -L * 0.24f;
            const float zBase = side * L * 0.10f;
            const float phaseOffset = (pair == 0 ? 0.0f : kPi) +
                                      (side > 0 ? 0.0f : kPi);
            const float swing = std::sin(phase + phaseOffset) * gaitAmp;
            const glm::vec3 hip(xBase, bodyY - bodyRadiusY * 0.65f, zBase);
            glm::vec3 foot(xBase + swing * L * 0.45f,
                           resting ? bodyY - bodyRadiusY * 0.5f : 0.03f,
                           zBase);
            if (flying && lod == 0) {
                foot = glm::vec3(xBase - L * 0.18f,
                                 bodyY - bodyRadiusY * 0.35f, zBase * 0.7f);
            }
            addLimb(out, base + worldRot * hip, base + worldRot * foot,
                    legRadius, legRadius * 0.72f, bodyStyle,
                    seed + 10u + static_cast<std::uint32_t>(pair * 2 + side + 1),
                    region);
        }
    }

    // Wings for flying species.
    if (p.canFly) {
        const float flap = flying
            ? std::sin(phase * 2.0f) * 0.55f
            : 0.15f;
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 root = torsoCenter +
                glm::vec3(0.0f, bodyRadiusY * 0.55f, side * L * 0.09f);
            const float span = L * (flying ? 1.35f : 0.75f);
            const glm::vec3 tip = root + glm::vec3(
                -L * 0.12f, flap * span * 0.45f,
                side * span);
            addLimb(out, base + worldRot * root, base + worldRot * tip,
                    std::max(0.015f, L * 0.055f),
                    std::max(0.006f, L * 0.018f), secondaryStyle,
                    seed + 20u + static_cast<std::uint32_t>(side + 1), region);
        }
    }
}
} // namespace

void WildlifeRenderer::reset() {
    poseCache_.clear();
    stats_ = Stats{};
}

void WildlifeRenderer::build(const WildlifeRenderSnapshot& snapshot,
                             const std::vector<WildlifeSpeciesProfile>& profiles,
                             const glm::mat4& viewProj,
                             const glm::vec3& cameraPosition,
                             std::vector<DynamicSdfBodyGpu>& outBodies) {
    outBodies.clear();
    stats_ = Stats{};
    if (!snapshot.valid()) {
        poseCache_.clear();
        return;
    }
    const auto& animals = snapshot.animals();
    stats_.totalSnapshotAnimals = static_cast<std::uint32_t>(animals.size());
    const auto& resolvedProfiles = profiles.empty()
        ? defaultWildlifeSpeciesProfiles() : profiles;
    const float nearDist = snapshot.nearLodDistanceMeters();
    const float farDist = snapshot.farLodDistanceMeters();
    const int maxBodies = std::max(1, snapshot.maxRenderBodies());
    const int renderQuality = std::clamp(snapshot.renderQuality(), 0, 2);

    struct Candidate {
        const WildlifeRenderAnimal* animal = nullptr;
        float distance = 0.0f;
        int lod = 2;
        bool visible = false;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(animals.size());
    std::vector<std::uint32_t> seen;
    seen.reserve(poseCache_.size());
    for (const WildlifeRenderAnimal& a : animals) {
        if (a.speciesIndex >= resolvedProfiles.size()) {
            ++stats_.culledAnimals;
            continue;
        }
        const glm::vec3 p(a.position.x,
                          a.elevationMeters + std::max(0.0f, a.altitudeMeters),
                          a.position.y);
        const float dx = p.x - cameraPosition.x;
        const float dz = p.z - cameraPosition.z;
        const float dist = std::sqrt(dx * dx + dz * dz);
        int lod = renderQuality == 0 ? 2 : (dist <= nearDist ? 0
                                         : dist <= farDist ? 1 : 2);
        if (renderQuality == 0) lod = 2;
        if (renderQuality == 1 && lod == 0) lod = 1;
        const float radius = std::max(0.5f,
            resolvedProfiles[a.speciesIndex].bodyLengthMeters * a.scale);
        const bool inView = a.aggregate || sphereInFrustum(viewProj, p, radius);
        if (!inView) {
            ++stats_.culledAnimals;
            continue;
        }
        Candidate c;
        c.animal = &a;
        c.distance = dist;
        c.lod = a.aggregate ? 2 : lod;
        c.visible = true;
        candidates.push_back(c);
    }
    std::stable_sort(candidates.begin(), candidates.end(),
        [](const Candidate& a, const Candidate& b) {
            if (a.animal->aggregate != b.animal->aggregate)
                return !a.animal->aggregate;
            if (a.distance != b.distance) return a.distance < b.distance;
            return a.animal->id < b.animal->id;
        });
    for (const Candidate& c : candidates) {
        const WildlifeRenderAnimal& a = *c.animal;
        const WildlifeSpeciesProfile& p = resolvedProfiles[a.speciesIndex];
        const std::uint64_t sig = poseSignature(a, c.lod);
        auto& cache = poseCache_[a.id];
        bool reused = cache.signature == sig && !cache.bodies.empty() &&
                      a.id != 0u;
        if (!reused) {
            cache.bodies.clear();
            if (a.aggregate) {
                const float countScale = std::sqrt(
                    std::max(1.0f, static_cast<float>(a.aggregateCount)));
                const float L = p.bodyLengthMeters * a.scale *
                                std::max(0.8f, countScale * 0.35f);
                const float H = p.bodyHeightMeters * a.scale *
                                std::max(0.8f, countScale * 0.30f);
                DynamicSdfBodyGpu b;
                const glm::vec3 pos(a.position.x, a.elevationMeters, a.position.y);
                const glm::quat q = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                b.rot = glm::vec4(q.x, q.y, q.z, q.w);
                b.shape = glm::vec4(std::max(0.2f, L * 0.35f),
                                    std::max(0.15f, H * 0.28f),
                                    std::max(0.2f, L * 0.25f), 0.0f);
                setBounds(b, pos + glm::vec3(0, b.shape.y, 0),
                          glm::vec3(b.shape.x, b.shape.y, b.shape.z) * 1.05f);
                b.meta = glm::uvec4(static_cast<std::uint32_t>(a.id),
                                    0u, p.bodyMaterialStyle,
                                    DynamicSdfBodyGpu::kEllipsoid);
                cache.bodies.push_back(b);
            } else {
                buildAnimalBodies(a, p, c.lod, cache.bodies);
            }
            cache.signature = sig;
        }
        if (outBodies.size() + cache.bodies.size() >
            static_cast<std::size_t>(maxBodies)) {
            ++stats_.capSkippedAnimals;
            continue;
        }
        outBodies.insert(outBodies.end(), cache.bodies.begin(),
                         cache.bodies.end());
        seen.push_back(static_cast<std::uint32_t>(a.id & 0xFFFFFFFFu));
        ++stats_.visibleAnimals;
        if (reused) ++stats_.reusedAnimals; else ++stats_.updatedAnimals;
        if (a.aggregate) ++stats_.aggregateMarkers;
        else if (c.lod == 0) ++stats_.nearLodAnimals;
        else if (c.lod == 1) ++stats_.midLodAnimals;
        else ++stats_.farLodAnimals;
    }
    stats_.bodyCount = static_cast<std::uint32_t>(outBodies.size());
    // Bound cache to currently visible animals so memory stays bounded.
    if (poseCache_.size() > animals.size() + 256u) {
        std::unordered_map<std::uint64_t, CachedPose> kept;
        for (const Candidate& c : candidates)
            if (poseCache_.find(c.animal->id) != poseCache_.end())
                kept.emplace(c.animal->id, std::move(poseCache_[c.animal->id]));
        poseCache_ = std::move(kept);
    }
    (void)seen;
}
