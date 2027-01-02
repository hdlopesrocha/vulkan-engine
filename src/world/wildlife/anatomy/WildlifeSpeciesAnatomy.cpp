#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

void clampFinite(float& value, float fallback, float lo, float hi) {
    value = std::clamp(finiteOr(value, fallback), lo, hi);
}

void clampPositive(float& value, float fallback, float lo, float hi) {
    value = std::clamp(finiteOr(value, fallback), lo, hi);
}

void sanitizeVec3(glm::vec3& v, const glm::vec3& fallback,
                  float lo, float hi) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(v[i])) v[i] = fallback[i];
        v[i] = std::clamp(v[i], lo, hi);
    }
}

void sanitizeRadii(glm::vec3& v, const glm::vec3& fallback) {
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(v[i])) v[i] = fallback[i];
        v[i] = std::clamp(v[i], 1.0e-4f, 10.0f);
    }
}

void sanitizeSlot(WildlifePaletteSlot& slot) {
    const std::uint32_t value = static_cast<std::uint32_t>(slot);
    if (value >= kWildlifePaletteSlotCount)
        slot = WildlifePaletteSlot::Body;
}

void sanitizeLodMask(std::uint8_t& mask) {
    mask = static_cast<std::uint8_t>(mask & kWildlifeLodAll);
    if (mask == 0u) mask = kWildlifeLodNearBit;
}

void sanitizeEllipsoidPart(WildlifeEllipsoidPart& part) {
    sanitizeVec3(part.center, glm::vec3(0.0f), -100.0f, 100.0f);
    sanitizeRadii(part.radii, glm::vec3(0.05f));
    sanitizeVec3(part.eulerDeg, glm::vec3(0.0f), -3600.0f, 3600.0f);
    sanitizeSlot(part.palette);
    sanitizeLodMask(part.lodMask);
}

void sanitizeNode(WildlifeTaperedNode& node) {
    sanitizeVec3(node.position, glm::vec3(0.0f), -100.0f, 100.0f);
    clampPositive(node.radius, 0.02f, 1.0e-4f, 10.0f);
}

void sanitizeChain(WildlifeTaperedChain& chain,
                   std::uint8_t maxNodes = kWildlifeMaxChainNodes) {
    chain.nodeCount = std::min(chain.nodeCount, maxNodes);
    for (std::uint8_t i = 0; i < chain.nodeCount; ++i)
        sanitizeNode(chain.nodes[i]);
    sanitizeSlot(chain.palette);
    sanitizeLodMask(chain.lodMask);
}

void sanitizeFoot(WildlifeFootSpec& foot) {
    if (static_cast<std::uint32_t>(foot.kind) >
        static_cast<std::uint32_t>(WildlifeFootKind::Talon))
        foot.kind = WildlifeFootKind::Paw;
    clampPositive(foot.length, 0.05f, 1.0e-4f, 10.0f);
    clampPositive(foot.width, 0.04f, 1.0e-4f, 10.0f);
    clampPositive(foot.height, 0.025f, 1.0e-4f, 10.0f);
    foot.toeCount = std::min<std::uint8_t>(
        foot.toeCount, kWildlifeMaxFootToes);
    clampPositive(foot.clawLength, 0.012f, 0.0f, 5.0f);
    clampPositive(foot.webSpan, 0.03f, 0.0f, 5.0f);
    clampFinite(foot.yawDeg, 0.0f, -180.0f, 180.0f);
    sanitizeSlot(foot.palette);
    sanitizeSlot(foot.clawPalette);
    sanitizeLodMask(foot.lodMask);
}

std::uint64_t hashCombine(std::uint64_t h, std::uint64_t v) {
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6u) + (h >> 2u);
    return h;
}

std::uint64_t hashBits(float value) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    return static_cast<std::uint64_t>(bits);
}

std::uint64_t hashFloat(std::uint64_t h, float value) {
    return hashCombine(h, hashBits(std::isfinite(value) ? value : 0.0f));
}

std::uint64_t hashVec3(std::uint64_t h, const glm::vec3& v) {
    h = hashFloat(h, v.x);
    h = hashFloat(h, v.y);
    return hashFloat(h, v.z);
}

std::uint64_t hashEllipsoidPart(std::uint64_t h,
                                const WildlifeEllipsoidPart& part) {
    h = hashVec3(h, part.center);
    h = hashVec3(h, part.radii);
    h = hashVec3(h, part.eulerDeg);
    h = hashCombine(h, static_cast<std::uint64_t>(part.palette));
    return hashCombine(h, part.lodMask);
}

std::uint64_t hashChain(std::uint64_t h,
                        const WildlifeTaperedChain& chain) {
    h = hashCombine(h, chain.nodeCount);
    for (std::uint8_t i = 0; i < chain.nodeCount; ++i) {
        h = hashVec3(h, chain.nodes[i].position);
        h = hashFloat(h, chain.nodes[i].radius);
    }
    h = hashCombine(h, static_cast<std::uint64_t>(chain.palette));
    h = hashCombine(h, chain.lodMask);
    return hashCombine(h, chain.jointSpheres ? 1u : 0u);
}

} // namespace

void WildlifeSpeciesAnatomy::sanitize() {
    if (id.empty()) id = "species";
    if (revision == 0u) revision = 1u;

    torsoPartCount = std::min(torsoPartCount, kWildlifeMaxTorsoParts);
    for (std::uint8_t i = 0; i < torsoPartCount; ++i)
        sanitizeEllipsoidPart(torsoParts[i]);
    sanitizeChain(neck);
    headPartCount = std::min(headPartCount, kWildlifeMaxHeadParts);
    for (std::uint8_t i = 0; i < headPartCount; ++i)
        sanitizeEllipsoidPart(headParts[i]);

    if (muzzle.enabled) {
        sanitizeVec3(muzzle.baseCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        clampPositive(muzzle.baseRadius, 0.05f, 1.0e-4f, 10.0f);
        sanitizeVec3(muzzle.tipCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        clampPositive(muzzle.tipRadius, 0.025f, 1.0e-4f, 10.0f);
        sanitizeRadii(muzzle.tipRadii, glm::vec3(0.03f, 0.02f, 0.025f));
        sanitizeSlot(muzzle.palette);
        sanitizeVec3(muzzle.jawCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(muzzle.jawRadii, glm::vec3(0.03f, 0.02f, 0.025f));
        sanitizeSlot(muzzle.jawPalette);
        sanitizeVec3(muzzle.noseCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(muzzle.noseRadii, glm::vec3(0.012f));
        sanitizeSlot(muzzle.nosePalette);
        sanitizeLodMask(muzzle.lodMask);
    }
    if (beak.enabled) {
        if (static_cast<std::uint32_t>(beak.kind) >
            static_cast<std::uint32_t>(WildlifeBeakKind::Hooked))
            beak.kind = WildlifeBeakKind::Tapered;
        sanitizeVec3(beak.baseCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeVec3(beak.direction, glm::vec3(1.0f, 0.0f, 0.0f),
                     -10.0f, 10.0f);
        if (glm::length(beak.direction) < 1.0e-4f)
            beak.direction = glm::vec3(1.0f, 0.0f, 0.0f);
        clampPositive(beak.length, 0.08f, 1.0e-4f, 5.0f);
        clampPositive(beak.width, 0.035f, 1.0e-4f, 5.0f);
        clampPositive(beak.height, 0.03f, 1.0e-4f, 5.0f);
        clampFinite(beak.hookDrop, 0.025f, -2.0f, 2.0f);
        clampPositive(beak.lowerLengthScale, 0.85f, 0.1f, 2.0f);
        sanitizeSlot(beak.upperPalette);
        sanitizeSlot(beak.lowerPalette);
        sanitizeSlot(beak.tipPalette);
        sanitizeLodMask(beak.lodMask);
    }
    if (jaw.enabled) {
        sanitizeVec3(jaw.center, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(jaw.radii, glm::vec3(0.04f, 0.02f, 0.04f));
        sanitizeVec3(jaw.eulerDeg, glm::vec3(0.0f), -3600.0f, 3600.0f);
        sanitizeSlot(jaw.palette);
        sanitizeLodMask(jaw.lodMask);
    }
    if (eyes.enabled) {
        sanitizeVec3(eyes.center, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(eyes.radii, glm::vec3(0.012f));
        sanitizeSlot(eyes.palette);
        sanitizeLodMask(eyes.lodMask);
    }
    if (ears.enabled) {
        sanitizeVec3(ears.baseCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        clampPositive(ears.length, 0.10f, 1.0e-4f, 5.0f);
        clampPositive(ears.width, 0.05f, 1.0e-4f, 5.0f);
        clampPositive(ears.thickness, 0.025f, 1.0e-4f, 5.0f);
        clampFinite(ears.outwardDeg, 25.0f, -180.0f, 180.0f);
        clampFinite(ears.sweepDeg, 0.0f, -180.0f, 180.0f);
        clampFinite(ears.pointed, 0.0f, 0.0f, 2.0f);
        sanitizeSlot(ears.palette);
        sanitizeSlot(ears.innerPalette);
        sanitizeLodMask(ears.lodMask);
        ears.hasInner = ears.hasInner && (ears.lodMask & kWildlifeLodNearBit) != 0u;
    }
    if (antennae.enabled) {
        antennae.segments = std::clamp<std::uint8_t>(
            antennae.segments, 1u, kWildlifeMaxAntennaSegments);
        sanitizeVec3(antennae.baseCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        clampPositive(antennae.length, 0.16f, 1.0e-4f, 5.0f);
        clampPositive(antennae.baseRadius, 0.012f, 1.0e-4f, 2.0f);
        clampPositive(antennae.tipRadius, 0.005f, 1.0e-4f, 2.0f);
        clampFinite(antennae.outwardDeg, 25.0f, -180.0f, 180.0f);
        clampFinite(antennae.forwardDeg, 35.0f, -180.0f, 180.0f);
        clampFinite(antennae.upwardDeg, 35.0f, -180.0f, 180.0f);
        clampFinite(antennae.bendDeg, 35.0f, -180.0f, 180.0f);
        sanitizeSlot(antennae.palette);
        sanitizeLodMask(antennae.lodMask);
    }
    if (tusks.enabled) {
        sanitizeChain(tusks.chain, kWildlifeMaxTuskNodes);
        sanitizeLodMask(tusks.lodMask);
        if (tusks.chain.nodeCount < 2u) tusks.enabled = false;
    }
    if (antlers.enabled) {
        sanitizeChain(antlers.beam);
        sanitizeSlot(antlers.palette);
        sanitizeLodMask(antlers.lodMask);
        antlers.tineCount = std::min<std::uint8_t>(
            antlers.tineCount, kWildlifeMaxAntlerTines);
        for (std::uint8_t i = 0; i < antlers.tineCount; ++i) {
            clampFinite(antlers.tines[i].attachFraction, 0.5f, 0.0f, 1.0f);
            sanitizeVec3(antlers.tines[i].tip, glm::vec3(0.0f),
                         -100.0f, 100.0f);
            clampPositive(antlers.tines[i].baseRadius, 0.012f,
                          1.0e-4f, 2.0f);
        }
        antlers.midTines = std::min(antlers.midTines, antlers.tineCount);
        antlers.farTines = std::min(antlers.farTines, antlers.midTines);
        if (antlers.beam.nodeCount < 2u) antlers.enabled = false;
    }
    if (horns.enabled) {
        sanitizeChain(horns.chain);
        sanitizeSlot(horns.chain.palette);
        sanitizeLodMask(horns.lodMask);
        if (horns.chain.nodeCount < 2u) horns.enabled = false;
    }

    // Compact and sanitize explicit limb pairs.
    std::uint8_t validLimbs = 0u;
    for (std::uint8_t i = 0; i < limbPairCount &&
                            i < kWildlifeMaxLimbPairs; ++i) {
        WildlifeLimbPairSpec limb = limbs[i];
        if (static_cast<std::uint32_t>(limb.id) >
            static_cast<std::uint32_t>(WildlifeLimbPairId::Fourth))
            limb.id = WildlifeLimbPairId::Fore;
        limb.nodeCount = std::min<std::uint8_t>(
            limb.nodeCount, kWildlifeMaxLimbNodes);
        for (std::uint8_t n = 0; n < limb.nodeCount; ++n)
            sanitizeNode(limb.nodes[n]);
        sanitizeSlot(limb.palette);
        sanitizeLodMask(limb.lodMask);
        clampFinite(limb.gaitPhaseOffsetRad, 0.0f, -6.4f, 6.4f);
        clampFinite(limb.gaitSwingFactor, 1.0f, -4.0f, 4.0f);
        sanitizeFoot(limb.foot);
        if (limb.nodeCount < 2u) continue;
        limbs[validLimbs++] = limb;
    }
    limbPairCount = validLimbs;

    // Sanitize wing pairs.
    std::uint8_t validWings = 0u;
    for (std::uint8_t i = 0; i < wingPairCount &&
                            i < kWildlifeMaxWingPairs; ++i) {
        WildlifeWingSpec wing = wings[i];
        if (!wing.enabled) continue;
        if (static_cast<std::uint32_t>(wing.kind) >
            static_cast<std::uint32_t>(WildlifeWingKind::InsectMembrane))
            wing.kind = WildlifeWingKind::BirdFeathered;
        sanitizeVec3(wing.root, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeVec3(wing.foldedMid, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeVec3(wing.foldedTip, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeVec3(wing.extendedMid, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeVec3(wing.extendedTip, glm::vec3(0.0f), -100.0f, 100.0f);
        clampPositive(wing.rootRadius, 0.045f, 1.0e-4f, 5.0f);
        clampPositive(wing.midRadius, 0.03f, 1.0e-4f, 5.0f);
        clampPositive(wing.tipRadius, 0.015f, 1.0e-4f, 5.0f);
        clampPositive(wing.foldedFeatherLength, 0.20f, 1.0e-4f, 5.0f);
        clampPositive(wing.extendedFeatherLength, 0.34f, 1.0e-4f, 5.0f);
        clampPositive(wing.featherWidth, 0.06f, 1.0e-4f, 5.0f);
        clampPositive(wing.featherThickness, 0.012f, 1.0e-4f, 5.0f);
        clampFinite(wing.featherSpreadDeg, 35.0f, 0.0f, 180.0f);
        wing.featherCountNear = std::min<std::uint8_t>(
            wing.featherCountNear, kWildlifeMaxWingFeathers);
        wing.featherCountMid = std::min<std::uint8_t>(
            wing.featherCountMid, kWildlifeMaxWingFeathers);
        wing.featherCountFar = std::min<std::uint8_t>(
            wing.featherCountFar, kWildlifeMaxWingFeathers);
        wing.featherCountNear = std::max(
            wing.featherCountNear,
            std::max(wing.featherCountMid, wing.featherCountFar));
        wing.featherCountMid = std::max(wing.featherCountMid,
                                        wing.featherCountFar);
        sanitizeSlot(wing.palette);
        sanitizeSlot(wing.featherPalette);
        sanitizeSlot(wing.tipPalette);
        sanitizeLodMask(wing.lodMask);
        wings[validWings++] = wing;
    }
    wingPairCount = validWings;

    if (tail.enabled) {
        sanitizeChain(tail.chain);
        tail.bushyLobes = std::min<std::uint8_t>(
            tail.bushyLobes, kWildlifeMaxTailBushyLobes);
        clampFinite(tail.bushyWidthScale, 1.0f, 0.2f, 3.0f);
        sanitizeVec3(tail.tipCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(tail.tipRadii, glm::vec3(0.02f));
        sanitizeSlot(tail.tipPalette);
        tail.featherCountNear = std::min<std::uint8_t>(
            tail.featherCountNear, kWildlifeMaxTailFeathers);
        tail.featherCountMid = std::min<std::uint8_t>(
            tail.featherCountMid, kWildlifeMaxTailFeathers);
        tail.featherCountFar = std::min<std::uint8_t>(
            tail.featherCountFar, kWildlifeMaxTailFeathers);
        tail.featherCountNear = std::max(
            tail.featherCountNear,
            std::max(tail.featherCountMid, tail.featherCountFar));
        tail.featherCountMid = std::max(tail.featherCountMid,
                                        tail.featherCountFar);
        clampPositive(tail.featherLength, 0.25f, 1.0e-4f, 5.0f);
        clampPositive(tail.featherWidth, 0.06f, 1.0e-4f, 5.0f);
        clampPositive(tail.featherThickness, 0.012f, 1.0e-4f, 5.0f);
        clampFinite(tail.featherSpreadDeg, 40.0f, 0.0f, 180.0f);
        clampFinite(tail.featherLiftDeg, 8.0f, -80.0f, 80.0f);
        sanitizeSlot(tail.featherPalette);
        sanitizeSlot(tail.featherTipPalette);
        sanitizeLodMask(tail.lodMask);
        if (tail.chain.nodeCount < 2u && tail.featherCountNear == 0u &&
            tail.featherCountMid == 0u && tail.featherCountFar == 0u &&
            !tail.hasTip)
            tail.enabled = false;
    }

    if (spines.enabled) {
        sanitizeVec3(spines.regionCenter, glm::vec3(0.0f), -100.0f, 100.0f);
        sanitizeRadii(spines.regionRadii, glm::vec3(0.15f, 0.12f, 0.12f));
        clampFinite(spines.maxForward, 0.12f, -100.0f, 100.0f);
        spines.countNear = std::min<std::uint8_t>(
            spines.countNear, kWildlifeMaxSpinesNear);
        spines.countMid = std::min<std::uint8_t>(
            spines.countMid, kWildlifeMaxSpinesMid);
        spines.countFar = std::min<std::uint8_t>(
            spines.countFar, kWildlifeMaxSpinesFar);
        spines.countNear = std::max(
            spines.countNear, std::max(spines.countMid, spines.countFar));
        spines.countMid = std::max(spines.countMid, spines.countFar);
        clampPositive(spines.length, 0.12f, 1.0e-4f, 5.0f);
        clampPositive(spines.baseRadius, 0.014f, 1.0e-4f, 1.0f);
        clampPositive(spines.tipRadius, 0.004f, 1.0e-4f, 1.0f);
        clampFinite(spines.sweepBack, 0.35f, -2.0f, 2.0f);
        sanitizeSlot(spines.palette);
        sanitizeLodMask(spines.lodMask);
    }

    if (insect.enabled) {
        sanitizeVec3(insect.headCenter, glm::vec3(0.2f, 0.55f, 0.0f),
                     -100.0f, 100.0f);
        sanitizeRadii(insect.headRadii, glm::vec3(0.07f, 0.06f, 0.06f));
        sanitizeVec3(insect.thoraxCenter, glm::vec3(0.06f, 0.55f, 0.0f),
                     -100.0f, 100.0f);
        sanitizeRadii(insect.thoraxRadii, glm::vec3(0.11f, 0.10f, 0.10f));
        sanitizeVec3(insect.abdomenCenter, glm::vec3(-0.12f, 0.52f, 0.0f),
                     -100.0f, 100.0f);
        sanitizeRadii(insect.abdomenRadii, glm::vec3(0.17f, 0.11f, 0.11f));
        sanitizeSlot(insect.headPalette);
        sanitizeSlot(insect.thoraxPalette);
        sanitizeSlot(insect.abdomenPalette);
        insect.stripeCountNear = std::min<std::uint8_t>(
            insect.stripeCountNear, kWildlifeMaxInsectStripes);
        insect.stripeCountMid = std::min<std::uint8_t>(
            insect.stripeCountMid, kWildlifeMaxInsectStripes);
        insect.stripeCountFar = std::min<std::uint8_t>(
            insect.stripeCountFar, kWildlifeMaxInsectStripes);
        insect.stripeCountNear = std::max(
            insect.stripeCountNear,
            std::max(insect.stripeCountMid, insect.stripeCountFar));
        insect.stripeCountMid = std::max(insect.stripeCountMid,
                                         insect.stripeCountFar);
        clampPositive(insect.stripeWidthScale, 0.16f, 0.01f, 1.0f);
        clampFinite(insect.stripeRadiusScale, 1.04f, 0.5f, 2.0f);
        sanitizeSlot(insect.stripePalette);
        sanitizeLodMask(insect.lodMask);
    }

    gait.sanitize();

    sanitizeVec3(centerOfMass, glm::vec3(0.0f, 0.55f, 0.0f),
                 -100.0f, 100.0f);
}

std::uint64_t WildlifeSpeciesAnatomy::contentHash() const {
    std::uint64_t h = 0xCBF29CE484222325ull;
    for (char c : id)
        h = hashCombine(h, static_cast<std::uint64_t>(
            static_cast<unsigned char>(c)));
    h = hashCombine(h, revision);
    h = hashVec3(h, centerOfMass);

    h = hashCombine(h, torsoPartCount);
    for (std::uint8_t i = 0; i < torsoPartCount; ++i)
        h = hashEllipsoidPart(h, torsoParts[i]);
    h = hashChain(h, neck);
    h = hashCombine(h, headPartCount);
    for (std::uint8_t i = 0; i < headPartCount; ++i)
        h = hashEllipsoidPart(h, headParts[i]);

    h = hashCombine(h, muzzle.enabled ? 1u : 0u);
    if (muzzle.enabled) {
        h = hashVec3(h, muzzle.baseCenter);
        h = hashFloat(h, muzzle.baseRadius);
        h = hashVec3(h, muzzle.tipCenter);
        h = hashFloat(h, muzzle.tipRadius);
        h = hashVec3(h, muzzle.tipRadii);
        h = hashCombine(h, muzzle.hasTipRadii ? 1u : 0u);
        h = hashCombine(h, static_cast<std::uint64_t>(muzzle.palette));
        h = hashCombine(h, muzzle.hasJaw ? 1u : 0u);
        h = hashVec3(h, muzzle.jawCenter);
        h = hashVec3(h, muzzle.jawRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(muzzle.jawPalette));
        h = hashCombine(h, muzzle.hasNose ? 1u : 0u);
        h = hashVec3(h, muzzle.noseCenter);
        h = hashVec3(h, muzzle.noseRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(muzzle.nosePalette));
        h = hashCombine(h, muzzle.lodMask);
    }
    h = hashCombine(h, beak.enabled ? 1u : 0u);
    if (beak.enabled) {
        h = hashCombine(h, static_cast<std::uint64_t>(beak.kind));
        h = hashVec3(h, beak.baseCenter);
        h = hashVec3(h, beak.direction);
        h = hashFloat(h, beak.length);
        h = hashFloat(h, beak.width);
        h = hashFloat(h, beak.height);
        h = hashFloat(h, beak.hookDrop);
        h = hashFloat(h, beak.lowerLengthScale);
        h = hashCombine(h, static_cast<std::uint64_t>(beak.upperPalette));
        h = hashCombine(h, static_cast<std::uint64_t>(beak.lowerPalette));
        h = hashCombine(h, static_cast<std::uint64_t>(beak.tipPalette));
        h = hashCombine(h, beak.lodMask);
    }
    h = hashCombine(h, jaw.enabled ? 1u : 0u);
    if (jaw.enabled) {
        h = hashVec3(h, jaw.center);
        h = hashVec3(h, jaw.radii);
        h = hashVec3(h, jaw.eulerDeg);
        h = hashCombine(h, static_cast<std::uint64_t>(jaw.palette));
        h = hashCombine(h, jaw.lodMask);
    }
    h = hashCombine(h, eyes.enabled ? 1u : 0u);
    if (eyes.enabled) {
        h = hashVec3(h, eyes.center);
        h = hashVec3(h, eyes.radii);
        h = hashCombine(h, static_cast<std::uint64_t>(eyes.palette));
        h = hashCombine(h, eyes.compound ? 1u : 0u);
        h = hashCombine(h, eyes.lodMask);
    }
    h = hashCombine(h, ears.enabled ? 1u : 0u);
    if (ears.enabled) {
        h = hashVec3(h, ears.baseCenter);
        h = hashFloat(h, ears.length);
        h = hashFloat(h, ears.width);
        h = hashFloat(h, ears.thickness);
        h = hashFloat(h, ears.outwardDeg);
        h = hashFloat(h, ears.sweepDeg);
        h = hashFloat(h, ears.pointed);
        h = hashCombine(h, ears.hasInner ? 1u : 0u);
        h = hashCombine(h, static_cast<std::uint64_t>(ears.palette));
        h = hashCombine(h, static_cast<std::uint64_t>(ears.innerPalette));
        h = hashCombine(h, ears.lodMask);
    }
    h = hashCombine(h, antennae.enabled ? 1u : 0u);
    if (antennae.enabled) {
        h = hashVec3(h, antennae.baseCenter);
        h = hashCombine(h, antennae.segments);
        h = hashFloat(h, antennae.length);
        h = hashFloat(h, antennae.baseRadius);
        h = hashFloat(h, antennae.tipRadius);
        h = hashFloat(h, antennae.outwardDeg);
        h = hashFloat(h, antennae.forwardDeg);
        h = hashFloat(h, antennae.upwardDeg);
        h = hashFloat(h, antennae.bendDeg);
        h = hashCombine(h, static_cast<std::uint64_t>(antennae.palette));
        h = hashCombine(h, antennae.lodMask);
    }
    h = hashCombine(h, tusks.enabled ? 1u : 0u);
    if (tusks.enabled) {
        h = hashChain(h, tusks.chain);
        h = hashCombine(h, tusks.lodMask);
    }
    h = hashCombine(h, antlers.enabled ? 1u : 0u);
    if (antlers.enabled) {
        h = hashChain(h, antlers.beam);
        h = hashCombine(h, antlers.tineCount);
        for (std::uint8_t i = 0; i < antlers.tineCount; ++i) {
            h = hashFloat(h, antlers.tines[i].attachFraction);
            h = hashVec3(h, antlers.tines[i].tip);
            h = hashFloat(h, antlers.tines[i].baseRadius);
        }
        h = hashCombine(h, antlers.midTines);
        h = hashCombine(h, antlers.farTines);
        h = hashCombine(h, static_cast<std::uint64_t>(antlers.palette));
        h = hashCombine(h, antlers.lodMask);
    }
    h = hashCombine(h, horns.enabled ? 1u : 0u);
    if (horns.enabled) {
        h = hashChain(h, horns.chain);
        h = hashCombine(h, horns.lodMask);
    }

    h = hashCombine(h, limbPairCount);
    for (std::uint8_t i = 0; i < limbPairCount; ++i) {
        const WildlifeLimbPairSpec& limb = limbs[i];
        h = hashCombine(h, static_cast<std::uint64_t>(limb.id));
        h = hashCombine(h, limb.nodeCount);
        for (std::uint8_t n = 0; n < limb.nodeCount; ++n) {
            h = hashVec3(h, limb.nodes[n].position);
            h = hashFloat(h, limb.nodes[n].radius);
        }
        h = hashCombine(h, static_cast<std::uint64_t>(limb.palette));
        h = hashCombine(h, limb.lodMask);
        h = hashCombine(h, limb.jointSpheres ? 1u : 0u);
        h = hashCombine(h, limb.tuckWhenFlying ? 1u : 0u);
        h = hashFloat(h, limb.gaitPhaseOffsetRad);
        h = hashFloat(h, limb.gaitSwingFactor);
        const WildlifeFootSpec& foot = limb.foot;
        h = hashCombine(h, static_cast<std::uint64_t>(foot.kind));
        h = hashFloat(h, foot.length);
        h = hashFloat(h, foot.width);
        h = hashFloat(h, foot.height);
        h = hashCombine(h, foot.toeCount);
        h = hashFloat(h, foot.clawLength);
        h = hashFloat(h, foot.webSpan);
        h = hashFloat(h, foot.yawDeg);
        h = hashCombine(h, static_cast<std::uint64_t>(foot.palette));
        h = hashCombine(h, static_cast<std::uint64_t>(foot.clawPalette));
        h = hashCombine(h, foot.lodMask);
    }

    h = hashCombine(h, wingPairCount);
    for (std::uint8_t i = 0; i < wingPairCount; ++i) {
        const WildlifeWingSpec& w = wings[i];
        h = hashCombine(h, static_cast<std::uint64_t>(w.kind));
        h = hashVec3(h, w.root);
        h = hashVec3(h, w.foldedMid);
        h = hashVec3(h, w.foldedTip);
        h = hashVec3(h, w.extendedMid);
        h = hashVec3(h, w.extendedTip);
        h = hashFloat(h, w.rootRadius);
        h = hashFloat(h, w.midRadius);
        h = hashFloat(h, w.tipRadius);
        h = hashFloat(h, w.foldedFeatherLength);
        h = hashFloat(h, w.extendedFeatherLength);
        h = hashFloat(h, w.featherWidth);
        h = hashFloat(h, w.featherThickness);
        h = hashFloat(h, w.featherSpreadDeg);
        h = hashCombine(h, w.featherCountNear);
        h = hashCombine(h, w.featherCountMid);
        h = hashCombine(h, w.featherCountFar);
        h = hashCombine(h, static_cast<std::uint64_t>(w.palette));
        h = hashCombine(h, static_cast<std::uint64_t>(w.featherPalette));
        h = hashCombine(h, static_cast<std::uint64_t>(w.tipPalette));
        h = hashCombine(h, w.lodMask);
    }

    h = hashCombine(h, tail.enabled ? 1u : 0u);
    if (tail.enabled) {
        h = hashChain(h, tail.chain);
        h = hashCombine(h, tail.bushyLobes);
        h = hashFloat(h, tail.bushyWidthScale);
        h = hashCombine(h, tail.hasTip ? 1u : 0u);
        h = hashVec3(h, tail.tipCenter);
        h = hashVec3(h, tail.tipRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(tail.tipPalette));
        h = hashCombine(h, tail.featherCountNear);
        h = hashCombine(h, tail.featherCountMid);
        h = hashCombine(h, tail.featherCountFar);
        h = hashFloat(h, tail.featherLength);
        h = hashFloat(h, tail.featherWidth);
        h = hashFloat(h, tail.featherThickness);
        h = hashFloat(h, tail.featherSpreadDeg);
        h = hashFloat(h, tail.featherLiftDeg);
        h = hashCombine(h, static_cast<std::uint64_t>(tail.featherPalette));
        h = hashCombine(h,
                        static_cast<std::uint64_t>(tail.featherTipPalette));
        h = hashCombine(h, tail.lodMask);
    }

    h = hashCombine(h, spines.enabled ? 1u : 0u);
    if (spines.enabled) {
        h = hashVec3(h, spines.regionCenter);
        h = hashVec3(h, spines.regionRadii);
        h = hashFloat(h, spines.maxForward);
        h = hashCombine(h, spines.countNear);
        h = hashCombine(h, spines.countMid);
        h = hashCombine(h, spines.countFar);
        h = hashFloat(h, spines.length);
        h = hashFloat(h, spines.baseRadius);
        h = hashFloat(h, spines.tipRadius);
        h = hashFloat(h, spines.sweepBack);
        h = hashCombine(h, static_cast<std::uint64_t>(spines.palette));
        h = hashCombine(h, spines.lodMask);
    }

    h = hashCombine(h, insect.enabled ? 1u : 0u);
    if (insect.enabled) {
        h = hashVec3(h, insect.headCenter);
        h = hashVec3(h, insect.headRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(insect.headPalette));
        h = hashVec3(h, insect.thoraxCenter);
        h = hashVec3(h, insect.thoraxRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(insect.thoraxPalette));
        h = hashVec3(h, insect.abdomenCenter);
        h = hashVec3(h, insect.abdomenRadii);
        h = hashCombine(h, static_cast<std::uint64_t>(insect.abdomenPalette));
        h = hashCombine(h, insect.stripeCountNear);
        h = hashCombine(h, insect.stripeCountMid);
        h = hashCombine(h, insect.stripeCountFar);
        h = hashFloat(h, insect.stripeWidthScale);
        h = hashFloat(h, insect.stripeRadiusScale);
        h = hashCombine(h, static_cast<std::uint64_t>(insect.stripePalette));
        h = hashCombine(h, insect.lodMask);
    }
    h = hashCombine(h, gait.contentHash());
    return h;
}
