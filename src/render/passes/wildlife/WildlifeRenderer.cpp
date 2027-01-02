#include "src/render/passes/wildlife/WildlifeRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

#include <glm/gtc/quaternion.hpp>

#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"
#include "src/world/wildlife/pose/WildlifeArticulatedPose.hpp"
#include "src/world/wildlife/pose/WildlifeGaitController.hpp"
#include "src/world/wildlife/pose/WildlifePoseInput.hpp"
#include "src/world/wildlife/pose/WildlifePoseSolver.hpp"

namespace {
constexpr float kPi = 3.14159265358979323846f;
// Numerical safety floor only (matches the shader's max(radius, 1e-4) SDF
// guard). It is not an anatomical minimum: normal and small-species features
// are all above it and are derived from species body length/height.
constexpr float kSdfNumericalEpsilon = 1.0e-4f;
constexpr float kBoundsRelativePad = 0.05f;
constexpr float kBoundsNumericalPad = 1.0e-5f;
constexpr float kMinRendererScale = 1.0e-3f;
constexpr std::size_t kInitialCachedBodyCapacity = 96u;

std::uint64_t hashCombine64(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}
std::uint64_t mixBits(float v) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}
float safeDimension(float value) {
    return std::isfinite(value) && value > kSdfNumericalEpsilon
               ? value : kSdfNumericalEpsilon;
}
float safeScale(float scale) {
    if (!std::isfinite(scale)) return 1.0f;
    return std::max(kMinRendererScale, scale);
}
glm::vec3 sanitizePaletteColor(const glm::vec3& color,
                               const glm::vec3& fallback) {
    if (!std::isfinite(color.x) || !std::isfinite(color.y) ||
        !std::isfinite(color.z))
        return fallback;
    return glm::clamp(color, glm::vec3(0.0f), glm::vec3(1.0f));
}

struct PartMaterial {
    glm::vec3 color{0.46f, 0.36f, 0.24f};
    std::uint32_t slot = 0u;
};

PartMaterial resolvePartMaterial(const WildlifeSpeciesProfile& p,
                                 WildlifePaletteSlot slot) {
    PartMaterial material;
    material.slot = static_cast<std::uint32_t>(slot);
    switch (slot) {
        case WildlifePaletteSlot::Secondary:
            material.color = sanitizePaletteColor(
                p.secondaryColor, {0.70f, 0.64f, 0.52f});
            break;
        case WildlifePaletteSlot::Accent:
            material.color = sanitizePaletteColor(
                p.accentColor, {0.18f, 0.15f, 0.12f});
            break;
        case WildlifePaletteSlot::Body:
        default:
            material.color = sanitizePaletteColor(
                p.bodyColor, {0.46f, 0.36f, 0.24f});
            break;
    }
    return material;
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

void applyWildlifePalette(DynamicSdfBodyGpu& body,
                          const PartMaterial& material) {
    body.home = glm::vec4(material.color,
                          DynamicSdfBodyGpu::kWildlifePaletteMarker);
    body.meta.y = material.slot;
    body.meta.z = DynamicSdfBodyGpu::kWildlifePaletteStyle;
}

std::uint64_t hashSharedGeometryInputs(const WildlifeRenderAnimal& a, int lod,
                                       const WildlifeSpeciesProfile& p,
                                       std::uint64_t anatomyHash) {
    std::uint64_t h = hashCombine64(0u, a.id);
    h = hashCombine64(h, mixBits(a.position.x));
    h = hashCombine64(h, mixBits(a.position.y));
    h = hashCombine64(h, mixBits(a.elevationMeters));
    h = hashCombine64(h, mixBits(a.scale));
    h = hashCombine64(h, mixBits(a.altitudeMeters));
    h = hashCombine64(h, mixBits(a.groundNormal.x));
    h = hashCombine64(h, mixBits(a.groundNormal.y));
    h = hashCombine64(h, mixBits(a.groundNormal.z));
    h = hashCombine64(h, mixBits(a.heading.x));
    h = hashCombine64(h, mixBits(a.heading.y));
    h = hashCombine64(h, a.aggregate ? 1u : 0u);
    h = hashCombine64(h, a.aggregateCount);
    h = hashCombine64(h, static_cast<std::uint64_t>(lod));
    h = hashCombine64(h, a.speciesIndex);
    // Effective anatomy definition (schema fields including Task 04 gait
    // profile, indicators, LOD masks and palette slots) is hashed explicitly
    // by contentHash().
    h = hashCombine64(h, anatomyHash);
    // Material and geometry inputs from the profile also affect emitted bodies.
    for (char c : p.id)
        h = hashCombine64(h, static_cast<std::uint64_t>(
            static_cast<unsigned char>(c)));
    h = hashCombine64(h, mixBits(p.bodyLengthMeters));
    h = hashCombine64(h, mixBits(p.bodyHeightMeters));
    h = hashCombine64(h, mixBits(p.bodyMassKg));
    h = hashCombine64(h, static_cast<std::uint64_t>(p.category));
    h = hashCombine64(h, p.canFly ? 1u : 0u);
    h = hashCombine64(h, p.hasWings ? 1u : 0u);
    h = hashCombine64(h, p.hasTail ? 1u : 0u);
    h = hashCombine64(h, p.hasEars ? 1u : 0u);
    h = hashCombine64(h, p.hasAntlers ? 1u : 0u);
    h = hashCombine64(h, p.hasHorns ? 1u : 0u);
    h = hashCombine64(h, p.bodyMaterialStyle);
    h = hashCombine64(h, p.secondaryMaterialStyle);
    h = hashCombine64(h, p.accentMaterialStyle);
    h = hashCombine64(h, mixBits(p.bodyColor.x));
    h = hashCombine64(h, mixBits(p.bodyColor.y));
    h = hashCombine64(h, mixBits(p.bodyColor.z));
    h = hashCombine64(h, mixBits(p.secondaryColor.x));
    h = hashCombine64(h, mixBits(p.secondaryColor.y));
    h = hashCombine64(h, mixBits(p.secondaryColor.z));
    h = hashCombine64(h, mixBits(p.accentColor.x));
    h = hashCombine64(h, mixBits(p.accentColor.y));
    h = hashCombine64(h, mixBits(p.accentColor.z));
    h = hashCombine64(h, mixBits(p.runSpeedMps));
    return h;
}

std::uint64_t poseSignature(const WildlifeRenderAnimal& a, int lod,
                            const WildlifeSpeciesProfile& p,
                            std::uint64_t anatomyHash,
                            const WildlifeArticulatedPose& pose) {
    std::uint64_t h = hashSharedGeometryInputs(a, lod, p, anatomyHash);
    // Effective articulated pose hash covers gait selection/phase/transition
    // weights, all joint local/world transforms, foot stance/swing/support
    // state, body/head/tail/wing/antenna transforms and legacy rest flags.
    h = hashCombine64(h, pose.cacheHash());
    return h;
}

std::uint64_t rawPoseInputSignature(const WildlifeRenderAnimal& a, int lod,
                                    const WildlifeSpeciesProfile& p,
                                    std::uint64_t anatomyHash) {
    std::uint64_t h = hashSharedGeometryInputs(a, lod, p, anatomyHash);
    h = hashCombine64(h, mixBits(a.speedMps));
    h = hashCombine64(h, mixBits(a.locomotionPhase));
    h = hashCombine64(h, a.behavior);
    h = hashCombine64(h, a.activity);
    h = hashCombine64(h, a.developmentalStage);
    return h;
}

std::uint64_t aggregateSignature(const WildlifeRenderAnimal& a, int lod,
                                 const WildlifeSpeciesProfile& p,
                                 std::uint64_t anatomyHash) {
    // Aggregates never evaluate a procedural pose; their geometry is the
    // count-scaled marker only.
    return hashSharedGeometryInputs(a, lod, p, anatomyHash);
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
                       const WildlifeSpeciesAnatomy& anatomy,
                       const WildlifeArticulatedPose& pose,
                       const WildlifePoseInput& poseInput,
                       std::vector<DynamicSdfBodyGpu>& out) {
    out.clear();
    if (out.capacity() < kInitialCachedBodyCapacity)
        out.reserve(kInitialCachedBodyCapacity);
    const float scale = safeScale(a.scale);
    const float L = safeDimension(p.bodyLengthMeters) * scale;
    const float H = safeDimension(p.bodyHeightMeters) * scale;
    const bool resting =
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Resting) ||
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Sleeping);
    const bool grazing =
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Grazing) ||
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Browsing) ||
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Drinking);
    const bool alert =
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Escaping) ||
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Hunting) ||
        a.behavior == static_cast<std::uint8_t>(WildlifeBehavior::Stalking);
    const bool flying = p.canFly && p.hasWings &&
                        (a.altitudeMeters > 0.35f ||
                         a.behavior == static_cast<std::uint8_t>(
                             WildlifeBehavior::Escaping));
    const float stride = glm::clamp(
        a.speedMps / std::max(0.2f, p.runSpeedMps), 0.0f, 1.0f);
    const float gaitAmp =
        (a.speedMps > 0.05f && !flying && !resting)
            ? (0.18f + 0.42f * stride) : 0.0f;

    const glm::vec2 heading = glm::length(a.heading) > 1.0e-5f
        ? glm::normalize(a.heading) : glm::vec2(1.0f, 0.0f);
    glm::vec3 up = a.groundNormal;
    if (glm::length(up) < 1.0e-5f) up = glm::vec3(0, 1, 0);
    up = glm::normalize(flying ? glm::vec3(0, 1, 0) : up);
    const glm::quat worldRot = basisQuat(
        glm::vec3(heading.x, 0.0f, heading.y), up);
    const glm::vec3 base(a.position.x,
                         a.elevationMeters + std::max(0.0f, a.altitudeMeters),
                         a.position.y);
    const std::uint32_t seed = static_cast<std::uint32_t>(
        a.id ^ (a.id >> 32u) ^ (a.speciesIndex * 0x9E3779B9u) ^ 0x57u);

    WildlifeAnatomyBuildContext ctx;
    ctx.bodyLengthMeters = L;
    ctx.bodyHeightMeters = H;
    ctx.worldBase = base;
    ctx.worldRotation = worldRot;
    ctx.seed = seed;
    ctx.palette = {{
        resolvePartMaterial(p, WildlifePaletteSlot::Body).color,
        resolvePartMaterial(p, WildlifePaletteSlot::Secondary).color,
        resolvePartMaterial(p, WildlifePaletteSlot::Accent).color}};
    ctx.lod = lod;
    ctx.resting = resting;
    ctx.grazing = grazing;
    ctx.alert = alert;
    ctx.flying = flying;
    ctx.locomotionPhase = a.locomotionPhase;
    ctx.gaitAmplitude = gaitAmp;
    ctx.articulatedPose = &pose;
    (void)poseInput;
    WildlifeAnatomyBuilder::build(anatomy, ctx, out);
}
} // namespace

glm::vec3 WildlifeRenderer::resolvePaletteColor(
    const WildlifeSpeciesProfile& profile, WildlifePaletteSlot slot) {
    return resolvePartMaterial(profile, slot).color;
}

void WildlifeRenderer::reset() {
    poseCache_.clear();
    stats_ = Stats{};
}

std::size_t WildlifeRenderer::bodyCacheCapacityBytes() const {
    std::size_t bytes = 0u;
    for (const auto& entry : poseCache_)
        bytes += entry.second.bodies.capacity() * sizeof(DynamicSdfBodyGpu);
    return bytes;
}

std::size_t WildlifeRenderer::poseCacheEntryCount() const {
    return poseCache_.size();
}

void WildlifeRenderer::build(const WildlifeRenderSnapshot& snapshot,
                             const std::vector<WildlifeSpeciesProfile>& profiles,
                             const glm::mat4& viewProj,
                             const glm::vec3& cameraPosition,
                             std::vector<DynamicSdfBodyGpu>& outBodies,
                             const std::vector<WildlifeSpeciesAnatomy>*
                                 anatomyOverrides) {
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
    // Resolve effective anatomy (catalogue/override + profile flags) once per
    // species per build; contentHash() feeds the pose cache signature.
    std::vector<WildlifeSpeciesAnatomy> resolvedAnatomies;
    std::vector<std::uint64_t> anatomyHashes;
    resolvedAnatomies.reserve(resolvedProfiles.size());
    anatomyHashes.reserve(resolvedProfiles.size());
    for (std::size_t i = 0; i < resolvedProfiles.size(); ++i) {
        const WildlifeSpeciesAnatomy* overridePtr =
            anatomyOverrides && i < anatomyOverrides->size()
                ? &(*anatomyOverrides)[i] : nullptr;
        WildlifeSpeciesAnatomy anatomy =
            resolveWildlifeSpeciesAnatomy(resolvedProfiles[i], overridePtr);
        anatomyHashes.push_back(anatomy.contentHash());
        resolvedAnatomies.push_back(std::move(anatomy));
    }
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
        const WildlifeSpeciesAnatomy& anatomy = resolvedAnatomies[a.speciesIndex];
        WildlifePoseInput poseInput;
        WildlifeGaitSelection gaitSelection;
        WildlifeArticulatedPose pose;
        std::uint64_t sig = 0u;
        std::uint64_t inputSig = 0u;
        if (a.aggregate) {
            sig = aggregateSignature(a, c.lod, p,
                                     anatomyHashes[a.speciesIndex]);
            inputSig = sig;
        } else {
            inputSig = rawPoseInputSignature(a, c.lod, p,
                                             anatomyHashes[a.speciesIndex]);
        }
        auto& cache = poseCache_[a.id];
        bool reused = false;
        if (a.id != 0u && !cache.bodies.empty()) {
            if (cache.inputSignature == inputSig) {
                reused = true;
            } else if (!a.aggregate) {
                // Raw snapshot pose inputs changed: solve the cheap procedural
                // pose and compare the effective pose hash so irrelevant
                // changes (e.g. phase while stationary rest) still reuse.
                poseInput = WildlifePoseInput::extract(a, p, anatomy, c.lod);
                gaitSelection = WildlifeGaitController::select(poseInput,
                                                               anatomy);
                pose = WildlifePoseSolver::solve(poseInput, gaitSelection,
                                                 anatomy, c.lod);
                ++stats_.poseSolves;
                sig = poseSignature(a, c.lod, p,
                                    anatomyHashes[a.speciesIndex], pose);
                reused = cache.signature == sig;
                if (reused) cache.inputSignature = inputSig;
            }
        }
        if (!reused) {
            if (!a.aggregate && sig == 0u) {
                poseInput = WildlifePoseInput::extract(a, p, anatomy, c.lod);
                gaitSelection = WildlifeGaitController::select(poseInput,
                                                               anatomy);
                pose = WildlifePoseSolver::solve(poseInput, gaitSelection,
                                                 anatomy, c.lod);
                ++stats_.poseSolves;
                sig = poseSignature(a, c.lod, p,
                                    anatomyHashes[a.speciesIndex], pose);
            }
            cache.bodies.clear();
            cache.signature = sig;
            cache.inputSignature = inputSig;
            if (a.aggregate) {
                const float count = std::isfinite(
                    static_cast<float>(a.aggregateCount))
                    ? std::max(1.0f, static_cast<float>(a.aggregateCount))
                    : 1.0f;
                const float countScale = std::sqrt(count);
                // Strictly increasing with population count (0.8 at 1,
                // +0.35 per sqrt(count)-1) so any count change resizes the
                // marker; no absolute-metre floor distorts small species.
                const float sizeFactor =
                    0.8f + 0.35f * (countScale - 1.0f);
                const float scale = safeScale(a.scale);
                const float L = safeDimension(p.bodyLengthMeters) * scale *
                                sizeFactor;
                const float H = safeDimension(p.bodyHeightMeters) * scale *
                                sizeFactor;
                const glm::vec3 halfExtents(
                    std::max(kSdfNumericalEpsilon, L * 0.35f),
                    std::max(kSdfNumericalEpsilon, H * 0.28f),
                    std::max(kSdfNumericalEpsilon, L * 0.25f));
                const PartMaterial bodyMaterial =
                    resolvePartMaterial(p, WildlifePaletteSlot::Body);
                DynamicSdfBodyGpu b;
                const glm::vec3 pos(a.position.x, a.elevationMeters, a.position.y);
                const glm::quat q = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                b.rot = glm::vec4(q.x, q.y, q.z, q.w);
                b.shape = glm::vec4(halfExtents, 0.0f);
                setBounds(b, pos + glm::vec3(0, halfExtents.y, 0),
                          halfExtents * (1.0f + kBoundsRelativePad) +
                              glm::vec3(kBoundsNumericalPad));
                b.meta = glm::uvec4(static_cast<std::uint32_t>(a.id),
                                    bodyMaterial.slot,
                                    DynamicSdfBodyGpu::kWildlifePaletteStyle,
                                    DynamicSdfBodyGpu::kEllipsoid);
                applyWildlifePalette(b, bodyMaterial);
                cache.bodies.push_back(b);
            } else {
                buildAnimalBodies(a, p, c.lod, anatomy, pose, poseInput,
                                  cache.bodies);
            }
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
