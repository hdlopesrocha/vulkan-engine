// Task 03 wildlife species-specific anatomy schema, reusable analytic SDF
// builder, palette/LOD/bounds/cache acceptance suite. CPU-only; exercises the
// exact production WildlifeRenderer / WildlifeAnatomyBuilder / schema
// catalogue used by the Maximum Vulkan capture path.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuilder.hpp"
#include "src/world/wildlife/WildlifeBehavior.hpp"
#include "src/world/wildlife/WildlifeDevelopmentalStage.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesCatalog.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

bool finite(float v) { return std::isfinite(v); }

bool closeVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-5f) {
    return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps &&
           std::fabs(a.z - b.z) <= eps;
}

bool validSlot(WildlifePaletteSlot slot) {
    return static_cast<std::uint32_t>(slot) < kWildlifePaletteSlotCount;
}

bool validLodMask(std::uint8_t mask) {
    return mask != 0u && (mask & ~kWildlifeLodAll) == 0u;
}

WildlifeAnatomyBuildContext contextFor(const WildlifeSpeciesProfile& p,
                                       int lod, bool rotated = false) {
    WildlifeAnatomyBuildContext ctx;
    ctx.bodyLengthMeters = p.bodyLengthMeters;
    ctx.bodyHeightMeters = p.bodyHeightMeters;
    ctx.worldBase = rotated ? glm::vec3(1.5f, -0.4f, 2.25f) : glm::vec3(0.0f);
    ctx.worldRotation = rotated
        ? glm::normalize(glm::angleAxis(0.73f,
            glm::normalize(glm::vec3(0.3f, 1.0f, -0.55f))))
        : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    ctx.seed = 0x33445566u;
    ctx.palette = {{p.bodyColor, p.secondaryColor, p.accentColor}};
    ctx.lod = lod;
    return ctx;
}

void buildAnatomy(const WildlifeSpeciesProfile& p, int lod,
                  std::vector<DynamicSdfBodyGpu>& out,
                  WildlifeAnatomyBuildStats* stats = nullptr,
                  bool rotated = false) {
    const WildlifeSpeciesAnatomy anatomy =
        resolveWildlifeSpeciesAnatomy(p);
    const WildlifeAnatomyBuildContext ctx = contextFor(p, lod, rotated);
    WildlifeAnatomyBuilder::build(anatomy, ctx, out, stats);
}

bool boundsContainPoint(const DynamicSdfBodyGpu& b, const glm::vec3& p,
                        float eps = 3.0e-5f) {
    for (int k = 0; k < 3; ++k)
        if (p[k] < b.boundsMin[k] - eps || p[k] > b.boundsMax[k] + eps)
            return false;
    return true;
}

bool boundsContainSurface(const DynamicSdfBodyGpu& b) {
    const glm::quat q(b.rot.w, b.rot.x, b.rot.y, b.rot.z);
    const glm::vec3 c(b.posType.x, b.posType.y, b.posType.z);
    const glm::vec3 axisX = q * glm::vec3(1, 0, 0);
    const glm::vec3 axisY = q * glm::vec3(0, 1, 0);
    const glm::vec3 axisZ = q * glm::vec3(0, 0, 1);
    auto sampleEllipsoid = [&](const glm::vec3& center, const glm::vec3& radii) {
        constexpr int kSteps = 7;
        for (int i = 0; i < kSteps; ++i) {
            const float u = 2.0f * 3.14159265358979f *
                            static_cast<float>(i) / static_cast<float>(kSteps);
            for (int j = 0; j <= kSteps; ++j) {
                const float v = 3.14159265358979f *
                                static_cast<float>(j) /
                                static_cast<float>(kSteps);
                const glm::vec3 d(std::sin(v) * std::cos(u), std::cos(v),
                                  std::sin(v) * std::sin(u));
                const glm::vec3 local(radii.x * d.x, radii.y * d.y,
                                      radii.z * d.z);
                if (!boundsContainPoint(b, center + axisX * local.x +
                                            axisY * local.y +
                                            axisZ * local.z))
                    return false;
            }
        }
        return true;
    };
    if (b.meta.w == DynamicSdfBodyGpu::kEllipsoid) {
        return sampleEllipsoid(c, glm::vec3(b.shape.x, b.shape.y, b.shape.z));
    }
    if (b.meta.w == DynamicSdfBodyGpu::kCapsule) {
        const float rA = b.shape.x;
        const float rB = b.shape.y;
        const float h = b.shape.z;
        if (!sampleEllipsoid(c + axisY * (-h), glm::vec3(rA))) return false;
        if (!sampleEllipsoid(c + axisY * h, glm::vec3(rB))) return false;
        for (int ti = 0; ti <= 3; ++ti) {
            const float t = static_cast<float>(ti) / 3.0f;
            const float y = -h + 2.0f * h * t;
            const float r = rA + (rB - rA) * t;
            for (int i = 0; i < 10; ++i) {
                const float u = 2.0f * 3.14159265358979f *
                                static_cast<float>(i) / 10.0f;
                if (!boundsContainPoint(b, c + axisY * y +
                                            axisX * (r * std::cos(u)) +
                                            axisZ * (r * std::sin(u))))
                    return false;
            }
        }
        return true;
    }
    return false;
}

bool recordValid(const DynamicSdfBodyGpu& b,
                 const WildlifeSpeciesProfile& p) {
    if (b.meta.w != DynamicSdfBodyGpu::kEllipsoid &&
        b.meta.w != DynamicSdfBodyGpu::kCapsule)
        return false;
    if (!b.hasWildlifePalette() || b.meta.y >= kWildlifePaletteSlotCount ||
        b.meta.z != DynamicSdfBodyGpu::kWildlifePaletteStyle)
        return false;
    const auto slot = static_cast<WildlifePaletteSlot>(b.meta.y);
    const glm::vec3 expected = WildlifeRenderer::resolvePaletteColor(p, slot);
    if (!closeVec3(glm::vec3(b.home), expected)) return false;
    const float qlen = std::sqrt(b.rot.x * b.rot.x + b.rot.y * b.rot.y +
                                 b.rot.z * b.rot.z + b.rot.w * b.rot.w);
    if (!finite(qlen) || std::fabs(qlen - 1.0f) > 1.0e-3f) return false;
    for (int k = 0; k < 3; ++k) {
        if (!finite(b.posType[k]) || !finite(b.rot[k]) ||
            !finite(b.boundsMin[k]) || !finite(b.boundsMax[k]) ||
            !finite(b.shape[k]) || !(b.shape[k] > 0.0f) ||
            b.boundsMin[k] > b.boundsMax[k])
            return false;
    }
    if (b.meta.w == DynamicSdfBodyGpu::kCapsule && !(b.shape.z > 0.0f))
        return false;
    // Tight conservative bounds: never a giant generic sphere far beyond the
    // primitive extent.
    const glm::vec3 extent = glm::vec3(b.boundsMax) - glm::vec3(b.boundsMin);
    if (b.meta.w == DynamicSdfBodyGpu::kEllipsoid) {
        const float maxR = std::max({b.shape.x, b.shape.y, b.shape.z});
        if (extent.x > 2.06f * maxR + 1.0e-3f ||
            extent.y > 2.06f * maxR + 1.0e-3f ||
            extent.z > 2.06f * maxR + 1.0e-3f)
            return false;
    } else {
        const float capLen = 2.0f * b.shape.z + b.shape.x + b.shape.y;
        if (extent.x > capLen * 1.06f + 1.0e-3f ||
            extent.y > capLen * 1.06f + 1.0e-3f ||
            extent.z > capLen * 1.06f + 1.0e-3f)
            return false;
    }
    if (!boundsContainPoint(b, glm::vec3(b.posType))) return false;
    return boundsContainSurface(b);
}

float chainLength(const WildlifeTaperedChain& chain) {
    float total = 0.0f;
    for (std::uint8_t i = 0; i + 1u < chain.nodeCount; ++i)
        total += glm::length(chain.nodes[i + 1u].position -
                             chain.nodes[i].position);
    return total;
}

float chainLength(const WildlifeLimbPairSpec& limb) {
    float total = 0.0f;
    for (std::uint8_t i = 0; i + 1u < limb.nodeCount; ++i)
        total += glm::length(limb.nodes[i + 1u].position -
                             limb.nodes[i].position);
    return total;
}

WildlifeRenderAnimal diagnosticAnimal(std::uint64_t id,
                                      std::uint32_t speciesIndex) {
    WildlifeRenderAnimal a;
    a.id = id;
    a.speciesIndex = speciesIndex;
    a.position = glm::vec2(0.0f);
    a.elevationMeters = 0.0f;
    a.groundNormal = glm::vec3(0.0f, 1.0f, 0.0f);
    a.heading = glm::vec2(1.0f, 0.0f);
    a.speedMps = 0.0f;
    a.altitudeMeters = 0.0f;
    a.locomotionPhase = 0.0f;
    a.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Idle);
    a.activity = 0u;
    a.developmentalStage =
        static_cast<std::uint8_t>(WildlifeDevelopmentalStage::Adult);
    a.scale = 1.0f;
    a.aggregateCount = 1u;
    a.aggregate = false;
    return a;
}

std::pair<glm::mat4, glm::vec3> nearView() {
    const glm::vec3 cam(0.0f, 0.5f, 5.0f);
    const glm::vec3 target(0.0f, 0.1f, 0.0f);
    const glm::mat4 view = glm::lookAt(cam, target, glm::vec3(0, 1, 0));
    const glm::mat4 proj = glm::perspective(
        glm::radians(35.0f), 16.0f / 9.0f, 0.01f, 200.0f);
    return {proj * view, cam};
}

void testSchemaAndSemanticParts() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const auto& catalogue = defaultWildlifeSpeciesAnatomies();
    check(profiles.size() == 13u && catalogue.size() == 13u,
          "schema: 13 profiles and 13 explicit anatomies");
    check(defaultWildlifeSpeciesAnatomies().size() == 13u &&
              defaultWildlifeSpeciesAnatomies()[0].id == "red_deer",
          "schema: default anatomy catalogue is deterministic/static");
    std::array<bool, 13> seen{};
    bool definitionsValid = true;
    bool definitionsDeterministic = true;
    bool paletteSlotsValid = true;
    bool lodMasksValid = true;
    for (const WildlifeSpeciesProfile& p : profiles) {
        const WildlifeSpeciesAnatomy* a =
            defaultWildlifeSpeciesAnatomyById(p.id.c_str());
        if (!a || a->id != p.id || a->revision == 0u) {
            definitionsValid = false;
            continue;
        }
        bool matched = false;
        for (std::size_t i = 0; i < 13; ++i) {
            if (catalogue[i].id == p.id) {
                seen[i] = true;
                matched = true;
            }
        }
        if (!matched) definitionsValid = false;
        WildlifeSpeciesAnatomy copy = *a;
        const std::uint64_t h0 = a->contentHash();
        const std::uint64_t h1 = copy.contentHash();
        copy.sanitize();
        const std::uint64_t h2 = copy.contentHash();
        if (h0 != h1 || h0 != h2) definitionsDeterministic = false;
        if ((a->torsoPartCount == 0u && !a->insect.enabled) ||
            a->limbPairCount == 0u || a->torsoPartCount > kWildlifeMaxTorsoParts ||
            a->headPartCount > kWildlifeMaxHeadParts ||
            a->limbPairCount > kWildlifeMaxLimbPairs ||
            a->wingPairCount > kWildlifeMaxWingPairs ||
            a->limbs[0].nodeCount < 2u)
            definitionsValid = false;
        for (std::uint8_t i = 0; i < a->torsoPartCount; ++i) {
            if (!validSlot(a->torsoParts[i].palette) ||
                !validLodMask(a->torsoParts[i].lodMask))
                paletteSlotsValid = false;
        }
        for (std::uint8_t i = 0; i < a->headPartCount; ++i) {
            if (!validSlot(a->headParts[i].palette) ||
                !validLodMask(a->headParts[i].lodMask))
                paletteSlotsValid = false;
        }
        for (std::uint8_t i = 0; i < a->limbPairCount; ++i) {
            if (!validSlot(a->limbs[i].palette) ||
                !validSlot(a->limbs[i].foot.palette) ||
                !validLodMask(a->limbs[i].lodMask))
                paletteSlotsValid = false;
        }
        for (std::uint8_t i = 0; i < a->wingPairCount; ++i) {
            if (!validSlot(a->wings[i].palette) ||
                !validSlot(a->wings[i].featherPalette) ||
                !validSlot(a->wings[i].tipPalette) ||
                !validLodMask(a->wings[i].lodMask))
                paletteSlotsValid = false;
        }
        if (!validSlot(a->muzzle.palette) || !validSlot(a->beak.upperPalette) ||
            !validSlot(a->jaw.palette) || !validSlot(a->eyes.palette) ||
            !validSlot(a->ears.palette) || !validSlot(a->tail.chain.palette) ||
            !validSlot(a->spines.palette) || !validSlot(a->insect.stripePalette))
            paletteSlotsValid = false;
        if (a->antlers.tineCount > kWildlifeMaxAntlerTines ||
            a->antlers.beam.nodeCount > kWildlifeMaxChainNodes ||
            !validLodMask(a->antlers.lodMask) ||
            !validLodMask(a->tail.lodMask) ||
            !validLodMask(a->spines.lodMask) ||
            !validLodMask(a->insect.lodMask)) {
            lodMasksValid = false;
        }
    }
    for (bool s : seen) if (!s) definitionsValid = false;
    check(definitionsValid,
          "schema: all 13 valid explicit species anatomies with semantic parts");
    check(definitionsDeterministic,
          "schema: sanitize idempotent and content hashes deterministic");
    check(paletteSlotsValid,
          "schema: all descriptors use valid intentional palette slots");
    check(lodMasksValid, "schema: bounded counts and LOD masks");

    // Required topology / semantic presence per species.
    const WildlifeSpeciesAnatomy* deer =
        defaultWildlifeSpeciesAnatomyById("red_deer");
    const WildlifeSpeciesAnatomy* roe =
        defaultWildlifeSpeciesAnatomyById("roe_deer");
    const WildlifeSpeciesAnatomy* boar =
        defaultWildlifeSpeciesAnatomyById("wild_boar");
    const WildlifeSpeciesAnatomy* hare =
        defaultWildlifeSpeciesAnatomyById("european_hare");
    const WildlifeSpeciesAnatomy* wolf =
        defaultWildlifeSpeciesAnatomyById("gray_wolf");
    const WildlifeSpeciesAnatomy* fox =
        defaultWildlifeSpeciesAnatomyById("red_fox");
    const WildlifeSpeciesAnatomy* pheasant =
        defaultWildlifeSpeciesAnatomyById("pheasant");
    const WildlifeSpeciesAnatomy* duck =
        defaultWildlifeSpeciesAnatomyById("mallard_duck");
    const WildlifeSpeciesAnatomy* hawk =
        defaultWildlifeSpeciesAnatomyById("common_hawk");
    const WildlifeSpeciesAnatomy* hedgehog =
        defaultWildlifeSpeciesAnatomyById("hedgehog");
    const WildlifeSpeciesAnatomy* lizard =
        defaultWildlifeSpeciesAnatomyById("common_lizard");
    const WildlifeSpeciesAnatomy* frog =
        defaultWildlifeSpeciesAnatomyById("common_frog");
    const WildlifeSpeciesAnatomy* bee =
        defaultWildlifeSpeciesAnatomyById("bumblebee");
    check(deer && roe && boar && hare && wolf && fox && pheasant && duck &&
              hawk && hedgehog && lizard && frog && bee,
          "schema: all 13 named species anatomies resolvable");
    if (!(deer && roe && boar && hare && wolf && fox && pheasant && duck &&
          hawk && hedgehog && lizard && frog && bee))
        return;

    // Deer: branching antlers, deer head/muzzle/ears/hooves/tail.
    check(deer->limbPairCount == 2u && deer->antlers.enabled &&
              deer->antlers.tineCount >= 4u &&
              deer->antlers.beam.nodeCount >= 4u &&
              deer->antlers.midTines < deer->antlers.tineCount &&
              deer->antlers.farTines < deer->antlers.midTines &&
              deer->ears.enabled && deer->tail.enabled &&
              deer->limbs[0].foot.kind == WildlifeFootKind::Hoof &&
              deer->limbs[1].foot.kind == WildlifeFootKind::Hoof,
          "schema: red deer has branching antlers, deer head/ears/hooves/tail");
    check(roe->limbPairCount == 2u && roe->antlers.enabled &&
              roe->antlers.tineCount < deer->antlers.tineCount &&
              chainLength(roe->antlers.beam) < chainLength(deer->antlers.beam) &&
              std::fabs(roe->ears.length / roe->torsoParts[0].radii.y -
                        deer->ears.length / deer->torsoParts[0].radii.y) >
                  0.04f,
          "schema: roe deer compact proportions/fewer shorter antlers are not red deer scale");
    // Boar: barrel body, wedge snout, jaw tusks (not horns/antlers).
    const float boarMuzzleBaseX = boar->muzzle.baseCenter.x;
    const float boarMuzzleTipX = boar->muzzle.tipCenter.x;
    const float boarHeadY = boar->headParts[0].center.y;
    check(boar->limbPairCount == 2u && boar->muzzle.enabled &&
              boarMuzzleTipX > boarMuzzleBaseX + 0.10f &&
              boar->muzzle.baseRadius > boar->muzzle.tipRadius * 1.4f &&
              boar->tusks.enabled && boar->tusks.chain.nodeCount >= 3u &&
              boar->tusks.chain.nodes[0].position.y < boarHeadY &&
              boar->tusks.chain.nodes[0].position.x > boarMuzzleBaseX &&
              boar->tusks.chain.nodes[0].position.x < boarMuzzleTipX &&
              !boar->antlers.enabled && !boar->horns.enabled &&
              boar->tusks.chain.palette == WildlifePaletteSlot::Accent,
          "schema: wild boar barrel body, wedge snout and jaw tusks distinct from horns");
    // Hare: long ears, powerful hind limbs and enlarged hind feet.
    check(hare->ears.enabled &&
              hare->ears.length > hare->headParts[0].radii.x * 1.8f &&
              hare->limbPairCount == 2u &&
              hare->limbs[1].foot.kind == WildlifeFootKind::Paw &&
              hare->limbs[1].foot.length >
                  hare->limbs[0].foot.length * 2.0f &&
              hare->limbs[1].nodes[0].radius >
                  hare->limbs[0].nodes[0].radius * 1.4f &&
              hare->limbs[1].nodes[0].radius >
                  hare->limbs[1].nodes[3].radius * 2.5f &&
              hare->tail.enabled,
          "schema: European hare long ears, powerful hindquarters and enlarged hind feet");
    // Wolf vs fox distinct canids.
    check(wolf->muzzle.enabled && fox->muzzle.enabled &&
              wolf->ears.pointed > 0.0f && fox->ears.pointed > 0.0f &&
              wolf->tail.bushyLobes > 0u && fox->tail.bushyLobes > wolf->tail.bushyLobes &&
              fox->tail.hasTip &&
              fox->tail.tipPalette == WildlifePaletteSlot::Secondary &&
              fox->muzzle.tipRadius < wolf->muzzle.tipRadius * 0.75f &&
              fox->tail.chain.nodeCount > wolf->tail.chain.nodeCount &&
              fox->torsoParts[1].radii.z < wolf->torsoParts[1].radii.z &&
              fox->limbs[0].foot.width < wolf->limbs[0].foot.width,
          "schema: wolf vs fox have distinct slender/pointed/bushy-tail anatomy");
    // Birds: three distinct beaks, wings/feathers, feet, tails.
    check(pheasant->beak.enabled && pheasant->beak.kind == WildlifeBeakKind::Tapered &&
              duck->beak.enabled && duck->beak.kind == WildlifeBeakKind::FlatBill &&
              hawk->beak.enabled && hawk->beak.kind == WildlifeBeakKind::Hooked &&
              pheasant->beak.kind != duck->beak.kind &&
              duck->beak.kind != hawk->beak.kind &&
              duck->beak.width > pheasant->beak.width * 1.5f &&
              hawk->beak.hookDrop > 0.0f &&
              pheasant->limbPairCount == 1u && duck->limbPairCount == 1u &&
              hawk->limbPairCount == 1u &&
              pheasant->limbs[0].foot.kind == WildlifeFootKind::Clawed &&
              duck->limbs[0].foot.kind == WildlifeFootKind::Webbed &&
              hawk->limbs[0].foot.kind == WildlifeFootKind::Talon &&
              hawk->limbs[0].foot.clawLength > 0.0f &&
              pheasant->wingPairCount == 1u && duck->wingPairCount == 1u &&
              hawk->wingPairCount == 1u &&
              pheasant->wings[0].kind == WildlifeWingKind::BirdFeathered &&
              pheasant->wings[0].featherCountNear >= 4u &&
              hawk->wings[0].featherCountNear >= 5u &&
              pheasant->tail.featherCountNear >= 5u &&
              hawk->tail.featherCountNear >= 4u &&
              !pheasant->ears.enabled && !duck->ears.enabled &&
              !hawk->ears.enabled,
          "schema: pheasant/mallard/hawk beaks, feathered wings, feet and tails distinct");
    // Hedgehog: bounded dorsal spines clear of eyes/snout/feet.
    check(hedgehog->spines.enabled &&
              hedgehog->spines.countNear <= kWildlifeMaxSpinesNear &&
              hedgehog->spines.countNear > hedgehog->spines.countMid &&
              hedgehog->spines.countMid > hedgehog->spines.countFar &&
              hedgehog->spines.countFar > 0u &&
              hedgehog->spines.maxForward < hedgehog->eyes.center.x &&
              hedgehog->spines.regionCenter.x + hedgehog->spines.regionRadii.x <
                  hedgehog->eyes.center.x &&
              hedgehog->spines.regionCenter.x + hedgehog->spines.regionRadii.x <
                  hedgehog->muzzle.tipCenter.x &&
              hedgehog->spines.regionCenter.y - hedgehog->spines.regionRadii.y >
                  hedgehog->limbs[0].nodes[0].position.y &&
              hedgehog->limbPairCount == 2u,
          "schema: hedgehog dorsal spine region bounded clear of eyes/snout/feet");
    // Lizard: elongated trunk, four splayed limbs, long continuous tail.
    bool lizardSplayed = lizard->limbPairCount == 2u;
    for (std::uint8_t i = 0; i < lizard->limbPairCount; ++i) {
        const auto& limb = lizard->limbs[i];
        if (!(limb.nodeCount >= 4u &&
              limb.nodes[limb.nodeCount - 1u].position.z >
                  limb.nodes[0].position.z * 1.5f &&
              limb.foot.kind == WildlifeFootKind::Clawed &&
              limb.foot.toeCount >= 4u && limb.foot.clawLength > 0.0f))
            lizardSplayed = false;
    }
    check(lizard->torsoPartCount >= 3u && lizardSplayed &&
              lizard->tail.enabled && lizard->tail.chain.nodeCount >= 5u &&
              chainLength(lizard->tail.chain) >
                  lizard->torsoParts[1].radii.x * 2.5f,
          "schema: lizard elongated trunk, splayed clawed limbs and long tapering tail");
    // Frog: compact broad tailless body, powerful webbed hind limbs.
    const auto& frogHind = frog->limbs[1];
    const auto& frogFore = frog->limbs[0];
    check(!frog->tail.enabled && !frog->ears.enabled &&
              frog->limbPairCount == 2u &&
              frogHind.foot.kind == WildlifeFootKind::Webbed &&
              frogFore.foot.kind != WildlifeFootKind::Webbed &&
              frogHind.foot.length > frogFore.foot.length * 1.5f &&
              frogHind.foot.webSpan > frogFore.foot.width * 1.5f &&
              chainLength(frogHind) > chainLength(frogFore) * 1.25f &&
              frogHind.nodes[0].radius > frogFore.nodes[0].radius * 1.3f &&
              frog->eyes.enabled && frog->eyes.center.y > frog->headParts[0].center.y &&
              frog->torsoParts[0].radii.z >= frog->torsoParts[0].radii.x,
          "schema: frog compact broad tailless body with powerful webbed hind limbs");
    // Bumblebee: 3 tagmata + stripes, 2 antennae, 3 leg pairs, 2 wing pairs.
    check(bee->insect.enabled && bee->limbPairCount == 3u &&
              bee->limbs[0].id == WildlifeLimbPairId::Fore &&
              bee->limbs[1].id == WildlifeLimbPairId::Mid &&
              bee->limbs[2].id == WildlifeLimbPairId::Hind &&
              bee->limbs[0].nodeCount >= 3u && bee->limbs[1].nodeCount >= 3u &&
              bee->limbs[2].nodeCount >= 3u &&
              bee->wingPairCount == 2u &&
              bee->wings[0].kind == WildlifeWingKind::InsectMembrane &&
              bee->wings[1].kind == WildlifeWingKind::InsectMembrane &&
              bee->wings[0].foldedTip != bee->wings[1].foldedTip &&
              bee->wings[0].extendedTip != bee->wings[1].extendedTip &&
              bee->antennae.enabled && bee->antennae.segments >= 2u &&
              bee->eyes.enabled && bee->eyes.compound &&
              !bee->tail.enabled && !bee->ears.enabled &&
              bee->insect.stripeCountNear >= 2u &&
              bee->insect.stripePalette != bee->insect.abdomenPalette &&
              bee->insect.headRadii.x > 0.0f &&
              bee->insect.thoraxRadii.x > 0.0f &&
              bee->insect.abdomenRadii.x > 0.0f,
          "schema: bumblebee three body regions/stripes, 2 antennae, 6 legs, 4 wings");
}

void testSanitizeAndBuilderDefensive() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    if (deerIndex >= profiles.size()) {
        check(false, "sanitize: red deer present");
        return;
    }
    WildlifeSpeciesAnatomy bad = *defaultWildlifeSpeciesAnatomyById("red_deer");
    bad.torsoParts[0].center.x = std::numeric_limits<float>::quiet_NaN();
    bad.torsoParts[0].radii = glm::vec3(-1.0f, 0.0f,
                                        std::numeric_limits<float>::infinity());
    bad.torsoParts[0].palette = static_cast<WildlifePaletteSlot>(99u);
    bad.torsoParts[0].lodMask = 0u;
    bad.torsoPartCount = 200u;
    bad.headPartCount = 200u;
    bad.ears.length = std::numeric_limits<float>::quiet_NaN();
    bad.ears.width = -2.0f;
    bad.ears.lodMask = 0u;
    bad.antlers.tineCount = 250u;
    bad.antlers.beam.nodeCount = 200u;
    bad.antlers.farTines = 250u;
    bad.limbPairCount = 200u;
    bad.limbs[0].nodeCount = 200u;
    bad.limbs[0].nodes[0].radius = -1.0f;
    bad.limbs[0].foot.kind = static_cast<WildlifeFootKind>(200u);
    bad.wingPairCount = 200u;
    bad.spines.enabled = true;
    bad.spines.countNear = 250u;
    bad.spines.countMid = 250u;
    bad.spines.countFar = 250u;
    bad.spines.length = -1.0f;
    bad.insect.enabled = true;
    bad.insect.stripeCountNear = 250u;
    bad.insect.stripeCountMid = 250u;
    bad.insect.stripeCountFar = 250u;
    bad.insect.stripePalette = static_cast<WildlifePaletteSlot>(42u);
    bad.tusks.enabled = true;
    bad.tusks.chain.nodeCount = 1u;
    bad.horns.enabled = true;
    bad.horns.chain.nodeCount = 1u;
    bad.sanitize();
    bool sanitizedOk =
        bad.torsoPartCount <= kWildlifeMaxTorsoParts &&
        bad.headPartCount <= kWildlifeMaxHeadParts &&
        bad.limbPairCount <= kWildlifeMaxLimbPairs &&
        bad.wingPairCount <= kWildlifeMaxWingPairs &&
        bad.antlers.tineCount <= kWildlifeMaxAntlerTines &&
        bad.antlers.beam.nodeCount <= kWildlifeMaxChainNodes &&
        bad.antlers.farTines <= bad.antlers.midTines &&
        bad.spines.countNear <= kWildlifeMaxSpinesNear &&
        bad.spines.countMid <= kWildlifeMaxSpinesMid &&
        bad.insect.stripeCountNear <= kWildlifeMaxInsectStripes &&
        !bad.tusks.enabled && !bad.horns.enabled &&
        validSlot(bad.torsoParts[0].palette) &&
        validLodMask(bad.torsoParts[0].lodMask) &&
        validSlot(bad.insect.stripePalette) &&
        bad.torsoParts[0].radii.x > 0.0f &&
        bad.torsoParts[0].radii.y > 0.0f &&
        std::isfinite(bad.torsoParts[0].radii.z) &&
        std::isfinite(bad.torsoParts[0].center.x) &&
        std::isfinite(bad.ears.length) && bad.ears.length > 0.0f &&
        bad.limbs[0].nodes[0].radius > 0.0f;
    check(sanitizedOk,
          "sanitize: repairs dimensions/counts/palette/LOD and disables invalid chains");
    const std::uint64_t hBefore = bad.contentHash();
    bad.sanitize();
    check(bad.contentHash() == hBefore,
          "sanitize: repaired schema is idempotent");

    // Invalid limb only input is dropped rather than emitting malformed data.
    WildlifeSpeciesAnatomy missingLimbs = *defaultWildlifeSpeciesAnatomyById("red_deer");
    missingLimbs.limbPairCount = 1u;
    missingLimbs.limbs[0].nodeCount = 1u;
    missingLimbs.sanitize();
    check(missingLimbs.limbPairCount == 0u,
          "sanitize: invalid limb topology with missing segments rejected");

    // Builder is defensive even if given an unsanitized invalid descriptor.
    WildlifeSpeciesAnatomy raw = *defaultWildlifeSpeciesAnatomyById("red_deer");
    raw.torsoParts[0].center.x = std::numeric_limits<float>::quiet_NaN();
    raw.ears.length = -5.0f; // builder clamps radii/dimensions safely
    std::vector<DynamicSdfBodyGpu> bodies;
    WildlifeAnatomyBuildStats stats;
    const auto& profile = profiles[deerIndex];
    WildlifeAnatomyBuilder::build(raw, contextFor(profile, 0), bodies, &stats);
    bool rawRecordsValid = true;
    for (const auto& b : bodies)
        if (!recordValid(b, profile)) rawRecordsValid = false;
    check(rawRecordsValid && stats.skippedInvalid >= 1u,
          "builder: rejects malformed primitive definitions without emitting malformed GPU records");

    // Watertight palette sanitization for invalid slots across descriptors.
    WildlifeSpeciesAnatomy slots = *defaultWildlifeSpeciesAnatomyById("red_deer");
    slots.eyes.palette = static_cast<WildlifePaletteSlot>(77u);
    slots.tail.chain.palette = static_cast<WildlifePaletteSlot>(77u);
    slots.sanitize();
    check(validSlot(slots.eyes.palette) &&
              validSlot(slots.tail.chain.palette),
          "sanitize: invalid palette slots fall back to Body");
}

void testGeometryPaletteAndLod() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    bool allGeometryValid = true;
    bool allRotatedValid = true;
    bool allBoundsContain = true;
    bool allPaletteCorrect = true;
    bool allUseTwoSlots = true;
    bool allNearUsesTwoSlots = true;
    bool allNoSkipped = true;
    std::array<int, 13> nearCounts{{0}};
    std::array<int, 13> midCounts{{0}};
    std::array<int, 13> farCounts{{0}};
    std::uint32_t totalNear = 0u;
    std::uint32_t totalMid = 0u;
    std::uint32_t totalFar = 0u;
    for (std::size_t si = 0; si < profiles.size(); ++si) {
        const WildlifeSpeciesProfile& p = profiles[si];
        std::array<WildlifeAnatomyBuildStats, 3> stats{};
        std::array<std::vector<DynamicSdfBodyGpu>, 3> armor;
        for (int lod = 0; lod < 3; ++lod) {
            buildAnatomy(p, lod, armor[lod], &stats[lod]);
            if (stats[lod].skippedInvalid != 0u) allNoSkipped = false;
            std::array<bool, 3> slotUsed{{false, false, false}};
            for (const auto& b : armor[lod]) {
                if (!recordValid(b, p)) allGeometryValid = false;
                if (!boundsContainSurface(b)) allBoundsContain = false;
                if (b.meta.y < 3u)
                    slotUsed[b.meta.y] = true;
                if (!b.hasWildlifePalette() ||
                    b.meta.z != DynamicSdfBodyGpu::kWildlifePaletteStyle)
                    allPaletteCorrect = false;
            }
            int used = 0;
            for (bool usedSlot : slotUsed) if (usedSlot) ++used;
            if (used < 2) allUseTwoSlots = false;
            if (lod <= 1 && used < 2) allNearUsesTwoSlots = false;
            if (lod == 0) nearCounts[si] = static_cast<int>(armor[lod].size());
            if (lod == 1) midCounts[si] = static_cast<int>(armor[lod].size());
            if (lod == 2) farCounts[si] = static_cast<int>(armor[lod].size());
            if (lod == 0) totalNear += static_cast<std::uint32_t>(armor[lod].size());
            if (lod == 1) totalMid += static_cast<std::uint32_t>(armor[lod].size());
            if (lod == 2) totalFar += static_cast<std::uint32_t>(armor[lod].size());
            if (!(stats[lod].totalPrimitives == armor[lod].size() &&
                  stats[lod].ellipsoids + stats[lod].capsules ==
                      stats[lod].totalPrimitives &&
                  stats[lod].paletteSlots[0] + stats[lod].paletteSlots[1] +
                          stats[lod].paletteSlots[2] ==
                      stats[lod].totalPrimitives))
                allPaletteCorrect = false;
            if (lod > 0) {
                if (armor[lod].size() > armor[lod - 1].size())
                    allNoSkipped = false;
            }
            // Deterministic repeat build with a different world transform.
            std::vector<DynamicSdfBodyGpu> rotated;
            buildAnatomy(p, lod, rotated, nullptr, true);
            bool rotatedOk = rotated.size() == armor[lod].size();
            for (const auto& b : rotated)
                if (!recordValid(b, p) || !boundsContainSurface(b))
                    rotatedOk = false;
            if (!rotatedOk) allRotatedValid = false;
            std::vector<DynamicSdfBodyGpu> repeat;
            buildAnatomy(p, lod, repeat, nullptr, false);
            if (repeat.size() != armor[lod].size() ||
                (!repeat.empty() &&
                 std::memcmp(repeat.data(), armor[lod].data(),
                             repeat.size() * sizeof(DynamicSdfBodyGpu)) != 0))
                allRotatedValid = false;
        }
    }
    check(allGeometryValid && allBoundsContain,
          "geometry: all species/LOD records finite valid bounded and conservative AABBs");
    check(allNoSkipped && allRotatedValid,
          "geometry: no malformed/zero-length primitives; rotated/repeated builds deterministic");
    check(allPaletteCorrect && allUseTwoSlots && allNearUsesTwoSlots,
          "palette: every wildlife record carries profile RGB/marker/slot and neutral style; near/mid use >=2 slots");
    check(totalNear > 0u && totalMid < totalNear && totalFar < totalMid &&
              totalNear < kDynamicSdfMaxBodies &&
              sizeof(DynamicSdfBodyGpu) == 192u &&
              kDynamicSdfMaxBodies == 2048u,
          "budgets: LOD counts decrease; 13-species overview near records fit shared capacity");

    for (std::size_t si = 0; si < profiles.size(); ++si) {
        check(nearCounts[si] >= 9 && nearCounts[si] <= 96 &&
                  midCounts[si] >= 9 && farCounts[si] >= 9 &&
                  farCounts[si] <= 24 &&
                  nearCounts[si] >= midCounts[si] &&
                  midCounts[si] >= farCounts[si],
              "LOD: per-species near/mid/far counts bounded for " +
                  profiles[si].id);
    }

    auto statsFor = [&](const char* id, int lod) {
        WildlifeAnatomyBuildStats st;
        std::vector<DynamicSdfBodyGpu> tmp;
        const std::size_t idx = wildlifeSpeciesIndexById(id);
        const WildlifeSpeciesProfile& p = profiles[idx];
        buildAnatomy(p, lod, tmp, &st);
        return st;
    };
    {
        const auto near = statsFor("red_deer", 0);
        const auto mid = statsFor("red_deer", 1);
        const auto far = statsFor("red_deer", 2);
        check(near.antlers > mid.antlers && mid.antlers > far.antlers &&
                  far.antlers >= 4u,
              "LOD: red deer reduces antler tines while preserving branching silhouette");
        const auto roeNear = statsFor("roe_deer", 0);
        check(roeNear.antlers < near.antlers,
              "LOD/schema: roe deer has fewer antler primitives than red deer");
    }
    {
        const auto near = statsFor("pheasant", 0);
        const auto mid = statsFor("pheasant", 1);
        const auto far = statsFor("pheasant", 2);
        check(near.wingFeathers > mid.wingFeathers &&
                  mid.wingFeathers > far.wingFeathers &&
                  near.tailFeathers > mid.tailFeathers &&
                  mid.tailFeathers > far.tailFeathers &&
                  near.beak >= 2u && far.beak >= 1u &&
                  far.tailFeathers >= 2u,
              "LOD: pheasant reduces wing/tail feathers but keeps beak/tail silhouette");
        const auto hawkFar = statsFor("common_hawk", 2);
        const auto duckFar = statsFor("mallard_duck", 2);
        check(hawkFar.beak >= 2u && duckFar.beak >= 2u &&
                  hawkFar.tailFeathers >= 2u,
              "LOD: hawk/mallard far silhouettes retain distinct beaks/tails");
    }
    {
        const auto near = statsFor("hedgehog", 0);
        const auto mid = statsFor("hedgehog", 1);
        const auto far = statsFor("hedgehog", 2);
        check(near.spines == 52u && mid.spines == 20u && far.spines == 6u &&
                  far.spines > 0u,
              "LOD: hedgehog bounded dorsal spines reduce 52/20/6 across LODs");
    }
    {
        const auto near = statsFor("bumblebee", 0);
        const auto mid = statsFor("bumblebee", 1);
        const auto far = statsFor("bumblebee", 2);
        check(near.limbSegments == 12u && near.wings == 4u &&
                  near.antennae == 4u && near.eyes == 2u &&
                  near.insect == 6u &&
                  far.limbSegments == 6u && far.wings == 4u &&
                  far.antennae == 2u && far.eyes == 2u &&
                  far.insect == 4u &&
                  mid.limbSegments == 12u && mid.wings == 4u &&
                  mid.insect == 5u &&
                  near.limbSegments > far.limbSegments,
              "topology: bumblebee emits 6 legs and 4 wings near/mid/far and 3 tagmata+stripes");
    }
    {
        const auto boar = statsFor("wild_boar", 0);
        const auto far = statsFor("wild_boar", 2);
        check(boar.tusks == 4u && far.tusks == 2u &&
                  far.muzzle >= 2u && far.limbSegments == 4u,
              "topology: wild boar emits jaw tusks and wedge snout at near/far LOD");
        const auto deer = statsFor("red_deer", 0);
        const auto deerFar = statsFor("red_deer", 2);
        check(deer.antlers == 24u && deerFar.antlers == 4u &&
                  deer.limbSegments == 20u && deer.feet == 8u &&
                  deerFar.limbSegments == 4u,
              "topology: red deer emits branched antlers/hooves/4 legs");
        const auto frog = statsFor("common_frog", 0);
        const auto frogFar = statsFor("common_frog", 2);
        check(frog.jaw == 1u && frog.eyes == 2u && frog.tail == 0u &&
                  frogFar.tail == 0u && frogFar.limbSegments == 4u &&
                  frog.limbSegments > frogFar.limbSegments,
              "topology: frog is tailless with broad jaw/eyes and 4 differentiated limbs");
        const auto lizard = statsFor("common_lizard", 0);
        const auto lizardFar = statsFor("common_lizard", 2);
        check(lizard.tail >= 5u && lizard.feet >= 24u &&
                  lizardFar.limbSegments == 4u,
              "topology: lizard has multi-segment tail and clawed splayed feet");
    }

    // Palette / Task02 RGB regression and per-category slot checks.
    std::size_t beeIndex = wildlifeSpeciesIndexById("bumblebee");
    std::size_t boarIndex = wildlifeSpeciesIndexById("wild_boar");
    std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    std::size_t frogIndex = wildlifeSpeciesIndexById("common_frog");
    std::size_t lizardIndex = wildlifeSpeciesIndexById("common_lizard");
    std::size_t pheasantIndex = wildlifeSpeciesIndexById("pheasant");
    if (beeIndex < profiles.size() && boarIndex < profiles.size() &&
        deerIndex < profiles.size() && frogIndex < profiles.size() &&
        lizardIndex < profiles.size() && pheasantIndex < profiles.size()) {
        const auto& beeP = profiles[beeIndex];
        check(closeVec3(WildlifeRenderer::resolvePaletteColor(
                            beeP, WildlifePaletteSlot::Body),
                        glm::vec3(0.78f, 0.58f, 0.12f), 1.0e-4f) &&
                  closeVec3(WildlifeRenderer::resolvePaletteColor(
                                beeP, WildlifePaletteSlot::Secondary),
                            glm::vec3(0.16f, 0.14f, 0.12f), 1.0e-4f) &&
                  closeVec3(WildlifeRenderer::resolvePaletteColor(
                                beeP, WildlifePaletteSlot::Accent),
                            glm::vec3(0.82f, 0.74f, 0.40f), 1.0e-4f) &&
                  closeVec3(WildlifeRenderer::resolvePaletteColor(
                                profiles[pheasantIndex],
                                WildlifePaletteSlot::Secondary),
                            profiles[pheasantIndex].secondaryColor) &&
                  closeVec3(WildlifeRenderer::resolvePaletteColor(
                                profiles[lizardIndex],
                                WildlifePaletteSlot::Body),
                            profiles[lizardIndex].bodyColor) &&
                  closeVec3(WildlifeRenderer::resolvePaletteColor(
                                profiles[frogIndex],
                                WildlifePaletteSlot::Body),
                            profiles[frogIndex].bodyColor),
              "palette: Task02 catalogue RGB palettes preserved (bee yellow/black/cream, pheasant green, frog/lizard green)");

        // Appearance checks on actual emitted records.
        bool beeYellowAndBlack = false;
        bool beeCreamWings = false;
        std::vector<DynamicSdfBodyGpu> beeBodies;
        buildAnatomy(beeP, 0, beeBodies);
        const glm::vec3 beeBody = beeP.bodyColor;
        const glm::vec3 beeSecondary = beeP.secondaryColor;
        const glm::vec3 beeAccent = beeP.accentColor;
        int bodyCount = 0, secondaryCount = 0, accentCount = 0;
        for (const auto& b : beeBodies) {
            const glm::vec3 c(b.home.x, b.home.y, b.home.z);
            if (closeVec3(c, beeBody)) ++bodyCount;
            if (closeVec3(c, beeSecondary)) ++secondaryCount;
            if (closeVec3(c, beeAccent)) ++accentCount;
            if (b.meta.w == DynamicSdfBodyGpu::kEllipsoid &&
                closeVec3(c, beeAccent) && b.shape.x > b.shape.y * 1.5f)
                beeCreamWings = true;
        }
        beeYellowAndBlack = bodyCount >= 2 && secondaryCount >= 3;
        check(beeYellowAndBlack && beeCreamWings &&
                  accentCount == 4,
              "palette: bumblebee yellow thorax/abdomen + black stripes/head/legs + 4 cream wings");

        // Boar tusks use the ivory accent slot; deer antlers/hooves accent.
        std::vector<DynamicSdfBodyGpu> boarBodies;
        buildAnatomy(profiles[boarIndex], 0, boarBodies);
        int ivoryCapsules = 0;
        for (const auto& b : boarBodies)
            if (b.meta.w == DynamicSdfBodyGpu::kCapsule &&
                static_cast<WildlifePaletteSlot>(b.meta.y) ==
                    WildlifePaletteSlot::Accent)
                ++ivoryCapsules;
        check(ivoryCapsules >= 2,
              "palette: wild boar tusks carry accent ivory palette slot");
        std::vector<DynamicSdfBodyGpu> deerBodies;
        buildAnatomy(profiles[deerIndex], 0, deerBodies);
        int deerAccentCapsules = 0;
        for (const auto& b : deerBodies)
            if (b.meta.w == DynamicSdfBodyGpu::kCapsule &&
                static_cast<WildlifePaletteSlot>(b.meta.y) ==
                    WildlifePaletteSlot::Accent)
                ++deerAccentCapsules;
        check(deerAccentCapsules >= 20,
              "palette: red deer branching antlers use accent slot");
    }
}

void testCacheAndDeterminism() {
    const auto& profiles = defaultWildlifeSpeciesProfiles();
    const std::size_t deerIndex = wildlifeSpeciesIndexById("red_deer");
    const std::size_t hawkIndex = wildlifeSpeciesIndexById("common_hawk");
    if (deerIndex >= profiles.size() || hawkIndex >= profiles.size()) {
        check(false, "cache: required species profiles present");
        return;
    }
    const auto view = nearView();
    WildlifeRenderer renderer;
    std::vector<DynamicSdfBodyGpu> bodies;
    std::vector<DynamicSdfBodyGpu> firstBodies;
    const auto nearSnap = WildlifeRenderSnapshot::createDiagnostic(
        {diagnosticAnimal(0xC0FFEE01ull, static_cast<std::uint32_t>(deerIndex))},
        2, 1000.0f, 4000.0f, 2048);
    renderer.build(nearSnap, profiles, view.first, view.second, bodies);
    firstBodies = bodies;
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              bodies.size() == 72u,
          "cache: first build constructs and caches red deer anatomy");
    renderer.build(nearSnap, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 0u &&
              renderer.stats().reusedAnimals == 1u &&
              bodies.size() == firstBodies.size() &&
              !bodies.empty() &&
              std::memcmp(bodies.data(), firstBodies.data(),
                          bodies.size() * sizeof(DynamicSdfBodyGpu)) == 0,
          "cache: unchanged animal/profile/LOD reuses byte-identical records");

    // Anatomy override edit without changing animal identity or profile.
    std::vector<WildlifeSpeciesAnatomy> overrides = defaultWildlifeSpeciesAnatomies();
    overrides[deerIndex] = *defaultWildlifeSpeciesAnatomyById("red_deer");
    const std::uint64_t baseHash = overrides[deerIndex].contentHash();
    overrides[deerIndex].ears.length *= 1.35f;
    renderer.build(nearSnap, profiles, view.first, view.second, bodies,
                   &overrides);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              overrides[deerIndex].contentHash() != baseHash &&
              bodies.size() == firstBodies.size(),
          "cache: anatomy parameter change invalidates cached animal");
    std::vector<DynamicSdfBodyGpu> editedBodies = bodies;
    renderer.build(nearSnap, profiles, view.first, view.second, bodies,
                   &overrides);
    check(renderer.stats().updatedAnimals == 0u &&
              renderer.stats().reusedAnimals == 1u &&
              !bodies.empty() &&
              std::memcmp(bodies.data(), editedBodies.data(),
                          bodies.size() * sizeof(DynamicSdfBodyGpu)) == 0,
          "cache: unchanged edited anatomy reuses cache byte-identically");
    // Antler tine geometry edit and LOD mask edit both invalidate.
    overrides[deerIndex] = *defaultWildlifeSpeciesAnatomyById("red_deer");
    overrides[deerIndex].antlers.tines[0].tip.y += 0.05f;
    renderer.build(nearSnap, profiles, view.first, view.second, bodies,
                   &overrides);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u,
          "cache: antler tip geometry edit invalidates cache");
    overrides[deerIndex] = *defaultWildlifeSpeciesAnatomyById("red_deer");
    overrides[deerIndex].tail.lodMask = kWildlifeLodNearBit;
    renderer.build(nearSnap, profiles, view.first, view.second, bodies,
                   &overrides);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u,
          "cache: anatomy LOD visibility edit invalidates cache");

    // LOD bucket change invalidates (same id, same anatomy, same profile).
    renderer.build(nearSnap, profiles, view.first, view.second, bodies);
    const auto midSnap = WildlifeRenderSnapshot::createDiagnostic(
        {diagnosticAnimal(0xC0FFEE01ull, static_cast<std::uint32_t>(deerIndex))},
        2, 0.0f, 100.0f, 2048);
    renderer.build(midSnap, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              renderer.stats().midLodAnimals == 1u &&
              bodies.size() == 48u,
          "cache: LOD change invalidates cache and rebuilds mid LOD");
    const auto farSnap = WildlifeRenderSnapshot::createDiagnostic(
        {diagnosticAnimal(0xC0FFEE01ull, static_cast<std::uint32_t>(deerIndex))},
        2, 0.0f, 1.0f, 2048);
    renderer.build(farSnap, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              renderer.stats().farLodAnimals == 1u &&
              bodies.size() == 18u,
          "cache: far LOD change invalidates cache and rebuilds far silhouette");

    // Profile geometry/material edit invalidates affected cache.
    std::vector<WildlifeSpeciesProfile> editedProfiles = profiles;
    editedProfiles[deerIndex].bodyLengthMeters *= 1.15f;
    renderer.build(farSnap, profiles, view.first, view.second, bodies);
    const std::vector<DynamicSdfBodyGpu> profileBefore = bodies;
    renderer.build(farSnap, editedProfiles, view.first, view.second, bodies);
    bool profileBodiesChanged =
        bodies.size() != profileBefore.size() ||
        (!bodies.empty() &&
         std::memcmp(bodies.data(), profileBefore.data(),
                     bodies.size() * sizeof(DynamicSdfBodyGpu)) != 0);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u &&
              profileBodiesChanged,
          "cache: profile dimension change invalidates affected animal");
    // Pose-driving input change invalidates (heading/behavior/altitude).
    WildlifeRenderAnimal changed =
        diagnosticAnimal(0xC0FFEE01ull, static_cast<std::uint32_t>(deerIndex));
    changed.behavior = static_cast<std::uint8_t>(WildlifeBehavior::Resting);
    const auto restSnap = WildlifeRenderSnapshot::createDiagnostic(
        {changed}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(restSnap, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u,
          "cache: pose-driving behaviour change invalidates cache");
    changed.heading = glm::vec2(0.0f, 1.0f);
    const auto headingSnap = WildlifeRenderSnapshot::createDiagnostic(
        {changed}, 2, 1000.0f, 4000.0f, 2048);
    renderer.build(headingSnap, profiles, view.first, view.second, bodies);
    check(renderer.stats().updatedAnimals == 1u &&
              renderer.stats().reusedAnimals == 0u,
          "cache: heading change invalidates cache");

    // Flyer wing pose and canFly vs hasWings semantics preserved.
    WildlifeRenderAnimal hawk =
        diagnosticAnimal(0xC0FFEE02ull, static_cast<std::uint32_t>(hawkIndex));
    hawk.altitudeMeters = 0.5f;
    const auto hawkGroundSnap = WildlifeRenderSnapshot::createDiagnostic(
        {diagnosticAnimal(0xC0FFEE02ull,
                          static_cast<std::uint32_t>(hawkIndex))},
        2, 1000.0f, 4000.0f, 2048);
    const auto hawkFlySnap = WildlifeRenderSnapshot::createDiagnostic(
        {hawk}, 2, 1000.0f, 4000.0f, 2048);
    WildlifeRenderer hawkRenderer;
    std::vector<DynamicSdfBodyGpu> groundBodies;
    std::vector<DynamicSdfBodyGpu> flyBodies;
    hawkRenderer.build(hawkGroundSnap, profiles, view.first, view.second,
                       groundBodies);
    hawkRenderer.build(hawkFlySnap, profiles, view.first, view.second,
                       flyBodies);
    float groundSpan = 0.0f, flySpan = 0.0f;
    for (const auto& b : groundBodies)
        groundSpan = std::max(groundSpan,
            std::max(std::fabs(b.boundsMax.z), std::fabs(b.boundsMin.z)));
    for (const auto& b : flyBodies)
        flySpan = std::max(flySpan,
            std::max(std::fabs(b.boundsMax.z), std::fabs(b.boundsMin.z)));
    check(flySpan > groundSpan * 1.25f &&
              groundBodies.size() == flyBodies.size(),
          "pose: canFly+altitude extends folded wings and flaps without changing anatomy count");

    // Deterministic fresh builds.
    WildlifeRenderer freshA;
    WildlifeRenderer freshB;
    std::vector<DynamicSdfBodyGpu> aBodies, bBodies;
    freshA.build(nearSnap, profiles, view.first, view.second, aBodies);
    freshB.build(nearSnap, profiles, view.first, view.second, bBodies);
    check(aBodies.size() == bBodies.size() && !aBodies.empty() &&
              std::memcmp(aBodies.data(), bBodies.data(),
                          aBodies.size() * sizeof(DynamicSdfBodyGpu)) == 0,
          "determinism: independent renderers produce byte-identical records");

    // contentHash covers material/anatomy/LOD inputs for multiple species.
    bool hashesDiffer = true;
    {
        WildlifeSpeciesAnatomy test = *defaultWildlifeSpeciesAnatomyById("common_hawk");
        const std::uint64_t h = test.contentHash();
        test.wings[0].featherCountNear--;
        if (test.contentHash() == h) hashesDiffer = false;
        test.wings[0].featherCountNear++;
        test.beak.hookDrop += 0.02f;
        if (test.contentHash() == h) hashesDiffer = false;
        test = *defaultWildlifeSpeciesAnatomyById("common_hawk");
        test.eyes.palette = WildlifePaletteSlot::Body;
        if (test.contentHash() == h) hashesDiffer = false;
        test = *defaultWildlifeSpeciesAnatomyById("hedgehog");
        const std::uint64_t hSpine = test.contentHash();
        test.spines.countNear--;
        if (test.contentHash() == hSpine) hashesDiffer = false;
        test = *defaultWildlifeSpeciesAnatomyById("red_deer");
        const std::uint64_t hDeer = test.contentHash();
        test.torsoParts[0].radii.y += 0.01f;
        if (test.contentHash() == hDeer) hashesDiffer = false;
        test = *defaultWildlifeSpeciesAnatomyById("red_deer");
        test.wings[0].lodMask = 2u;
        test.wingPairCount = 1u;
        if (test.contentHash() == hDeer) hashesDiffer = false;
    }
    check(hashesDiffer,
          "cache: contentHash covers geometry/palette/LOD changes across species");
}

} // namespace

int main() {
    testSchemaAndSemanticParts();
    testSanitizeAndBuilderDefensive();
    testGeometryPaletteAndLod();
    testCacheAndDeterminism();
    std::cout << "wildlife_anatomy_test: " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
