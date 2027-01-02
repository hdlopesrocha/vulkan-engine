#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomyCatalog.hpp"

#include <array>
#include <initializer_list>
#include <string>

namespace {

WildlifeEllipsoidPart ellPart(float x, float y, float z,
                              float rx, float ry, float rz,
                              WildlifePaletteSlot slot,
                              std::uint8_t lod,
                              float pitch = 0.0f, float yaw = 0.0f,
                              float roll = 0.0f) {
    WildlifeEllipsoidPart p;
    p.center = glm::vec3(x, y, z);
    p.radii = glm::vec3(rx, ry, rz);
    p.eulerDeg = glm::vec3(pitch, yaw, roll);
    p.palette = slot;
    p.lodMask = lod;
    return p;
}

WildlifeTaperedChain makeChain(
    std::initializer_list<WildlifeTaperedNode> nodes,
    WildlifePaletteSlot slot, std::uint8_t lod = kWildlifeLodAll,
    bool joints = false) {
    WildlifeTaperedChain c;
    c.nodeCount = 0u;
    for (const WildlifeTaperedNode& n : nodes) {
        if (c.nodeCount >= kWildlifeMaxChainNodes) break;
        c.nodes[c.nodeCount++] = n;
    }
    c.palette = slot;
    c.lodMask = lod;
    c.jointSpheres = joints;
    return c;
}

WildlifeAntlerTine tine(float attach, float x, float y, float z,
                        float baseRadius) {
    WildlifeAntlerTine t;
    t.attachFraction = attach;
    t.tip = glm::vec3(x, y, z);
    t.baseRadius = baseRadius;
    return t;
}

WildlifeFootSpec foot(WildlifeFootKind kind, float length, float width,
                      float height, std::uint8_t toes, float clawLength,
                      float webSpan, float yawDeg,
                      WildlifePaletteSlot slot,
                      WildlifePaletteSlot clawSlot,
                      std::uint8_t lod = kWildlifeLodAll) {
    WildlifeFootSpec f;
    f.kind = kind;
    f.length = length;
    f.width = width;
    f.height = height;
    f.toeCount = toes;
    f.clawLength = clawLength;
    f.webSpan = webSpan;
    f.yawDeg = yawDeg;
    f.palette = slot;
    f.clawPalette = clawSlot;
    f.lodMask = lod;
    return f;
}

WildlifeLimbPairSpec makeLimb(
    WildlifeLimbPairId id,
    std::initializer_list<WildlifeTaperedNode> nodes,
    WildlifePaletteSlot slot, const WildlifeFootSpec& footSpec,
    float gaitPhase, float gaitSwing, std::uint8_t lod = kWildlifeLodAll,
    bool joints = true, bool tuckWhenFlying = false) {
    WildlifeLimbPairSpec limb;
    limb.id = id;
    limb.nodeCount = 0u;
    for (const WildlifeTaperedNode& n : nodes) {
        if (limb.nodeCount >= kWildlifeMaxLimbNodes) break;
        limb.nodes[limb.nodeCount++] = n;
    }
    limb.palette = slot;
    limb.lodMask = lod;
    limb.jointSpheres = joints;
    limb.tuckWhenFlying = tuckWhenFlying;
    limb.gaitPhaseOffsetRad = gaitPhase;
    limb.gaitSwingFactor = gaitSwing;
    limb.foot = footSpec;
    return limb;
}

WildlifeGaitMode gaitMode(WildlifeGaitFamily family, float cycleSeconds,
                          float speedStart, float speedEnd) {
    WildlifeGaitMode m;
    m.family = family;
    m.cycleSeconds = cycleSeconds;
    m.speedStartNorm = speedStart;
    m.speedEndNorm = speedEnd;
    return m;
}

void setLimbGait(WildlifeGaitMode& m,
                 std::initializer_list<float> phases,
                 std::initializer_list<float> stance,
                 std::initializer_list<float> stride,
                 std::initializer_list<float> lift) {
    std::uint8_t i = 0u;
    for (float v : phases) if (i < kWildlifeMaxLimbPairs) m.limbPhaseRad[i++] = v;
    i = 0u;
    for (float v : stance) if (i < kWildlifeMaxLimbPairs) m.stanceFraction[i++] = v;
    i = 0u;
    for (float v : stride) if (i < kWildlifeMaxLimbPairs) m.strideScale[i++] = v;
    i = 0u;
    for (float v : lift) if (i < kWildlifeMaxLimbPairs) m.liftScale[i++] = v;
}

WildlifeGaitMode flightMode(float cycleSeconds, float wingAmpDeg,
                            float frequencyScale, float lagDeg,
                            float baseElevationDeg, float legTuckDeg) {
    WildlifeGaitMode m = gaitMode(WildlifeGaitFamily::Flight, cycleSeconds,
                                  0.0f, 1.0f);
    m.wingFlapAmpDeg = wingAmpDeg;
    m.wingFrequencyScale = frequencyScale;
    m.wingLagDeg = lagDeg;
    m.wingBaseElevationDeg = baseElevationDeg;
    m.legTuckDeg = legTuckDeg;
    m.bodyBobNorm = 0.02f;
    m.bodyBobFrequency = 1.0f;
    m.bodyPitchAmpDeg = 2.0f;
    m.headStabilisation = 0.8f;
    m.tailAmpDeg = 10.0f;
    m.tailLateralFraction = 0.5f;
    m.antennaSecondaryDeg = 2.0f;
    return m;
}

WildlifeGaitProfile defaultGaitProfile() {
    WildlifeGaitProfile g;
    g.modes[0] = gaitMode(WildlifeGaitFamily::QuadrupedWalk, 1.0f, 0.0f, 1.0f);
    g.modes[1] = flightMode(0.34f, 40.0f, 2.0f, 8.0f, 0.0f, 55.0f);
    g.modeCount = 2u;
    g.transitionWidthNorm = 0.12f;
    g.hipSwingLimitDeg = 55.0f;
    g.kneeMinInteriorDeg = 20.0f;
    g.kneeMaxInteriorDeg = 178.0f;
    g.neckLimitDeg = 35.0f;
    g.headPitchLimitDeg = 35.0f;
    g.tailBendLimitDeg = 24.0f;
    g.wingFlapLimitDeg = 70.0f;
    g.sanitize();
    return g;
}

void setEarsGeneric(WildlifeEarSpec& ears) {
    ears = WildlifeEarSpec{};
    ears.enabled = true;
    ears.baseCenter = glm::vec3(0.30f, 0.88f, 0.07f);
    ears.length = 0.10f;
    ears.width = 0.06f;
    ears.thickness = 0.03f;
    ears.outwardDeg = 25.0f;
    ears.pointed = 0.4f;
    ears.palette = WildlifePaletteSlot::Accent;
    ears.lodMask = 7u;
}

void setTailGeneric(WildlifeTailSpec& tail) {
    tail = WildlifeTailSpec{};
    tail.enabled = true;
    tail.chain = makeChain({{-0.28f, 0.58f, 0.0f, 0.035f},
                            {-0.38f, 0.52f, 0.0f, 0.022f}},
                           WildlifePaletteSlot::Secondary, 7u);
    tail.lodMask = 7u;
}

void setAntlersGeneric(WildlifeAntlerSpec& antlers) {
    antlers = WildlifeAntlerSpec{};
    antlers.enabled = true;
    antlers.beam = makeChain({{0.30f, 0.90f, 0.06f, 0.022f},
                              {0.26f, 1.04f, 0.15f, 0.014f},
                              {0.27f, 1.16f, 0.22f, 0.008f}},
                             WildlifePaletteSlot::Accent, 7u);
    antlers.tineCount = 2u;
    antlers.midTines = 2u;
    antlers.farTines = 1u;
    antlers.tines[0] = tine(0.45f, 0.38f, 1.08f, 0.12f, 0.012f);
    antlers.tines[1] = tine(0.75f, 0.22f, 1.22f, 0.28f, 0.009f);
    antlers.palette = WildlifePaletteSlot::Accent;
    antlers.lodMask = 7u;
}

void setHornsGeneric(WildlifeHornSpec& horns) {
    horns = WildlifeHornSpec{};
    horns.enabled = true;
    horns.chain = makeChain({{0.32f, 0.90f, 0.06f, 0.022f},
                             {0.38f, 1.00f, 0.13f, 0.014f},
                             {0.46f, 1.10f, 0.18f, 0.005f}},
                            WildlifePaletteSlot::Accent, 7u);
    horns.lodMask = 7u;
}

WildlifeWingSpec makeGenericWing() {
    WildlifeWingSpec w;
    w.enabled = true;
    w.kind = WildlifeWingKind::BirdFeathered;
    w.root = glm::vec3(0.05f, 0.66f, 0.10f);
    w.foldedMid = glm::vec3(-0.07f, 0.62f, 0.15f);
    w.foldedTip = glm::vec3(-0.30f, 0.50f, 0.13f);
    w.extendedMid = glm::vec3(0.03f, 0.68f, 0.42f);
    w.extendedTip = glm::vec3(-0.06f, 0.72f, 0.88f);
    w.rootRadius = 0.045f;
    w.midRadius = 0.030f;
    w.tipRadius = 0.016f;
    w.foldedFeatherLength = 0.20f;
    w.extendedFeatherLength = 0.32f;
    w.featherWidth = 0.065f;
    w.featherThickness = 0.012f;
    w.featherSpreadDeg = 38.0f;
    w.featherCountNear = 4u;
    w.featherCountMid = 3u;
    w.featherCountFar = 1u;
    w.palette = WildlifePaletteSlot::Secondary;
    w.featherPalette = WildlifePaletteSlot::Secondary;
    w.tipPalette = WildlifePaletteSlot::Accent;
    w.lodMask = 7u;
    return w;
}

WildlifeSpeciesAnatomy makeFallbackAnatomy(const WildlifeSpeciesProfile& p) {
    WildlifeSpeciesAnatomy a;
    a.id = p.id.empty() ? "species" : p.id;
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.56f, 0.0f);
    a.torsoPartCount = 2u;
    a.torsoParts[0] = ellPart(0.0f, 0.56f, 0.0f, 0.30f, 0.20f, 0.16f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(0.10f, 0.58f, 0.0f, 0.18f, 0.19f, 0.15f,
                              WildlifePaletteSlot::Body, 3u);
    a.neck = makeChain({{0.20f, 0.64f, 0.0f, 0.06f},
                        {0.31f, 0.75f, 0.0f, 0.045f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.36f, 0.82f, 0.0f, 0.12f, 0.10f, 0.095f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.40f, 0.79f, 0.0f);
    a.muzzle.baseRadius = 0.045f;
    a.muzzle.tipCenter = glm::vec3(0.51f, 0.75f, 0.0f);
    a.muzzle.tipRadius = 0.020f;
    a.muzzle.tipRadii = glm::vec3(0.028f, 0.020f, 0.022f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.525f, 0.748f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.012f, 0.011f, 0.014f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.385f, 0.84f, 0.07f);
    a.eyes.radii = glm::vec3(0.012f, 0.012f, 0.012f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    setEarsGeneric(a.ears);
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.16f, 0.52f, 0.11f, 0.045f},
         {0.20f, 0.36f, 0.12f, 0.034f},
         {0.19f, 0.18f, 0.11f, 0.024f},
         {0.19f, 0.025f, 0.11f, 0.018f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.06f, 0.05f, 0.025f, 3u, 0.008f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.21f, 0.53f, 0.11f, 0.048f},
         {-0.19f, 0.36f, 0.12f, 0.036f},
         {-0.23f, 0.19f, 0.11f, 0.024f},
         {-0.21f, 0.025f, 0.11f, 0.018f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.06f, 0.05f, 0.025f, 3u, 0.008f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    return a;
}

WildlifeSpeciesAnatomy makeRedDeer() {
    WildlifeSpeciesAnatomy a;
    a.id = "red_deer";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.02f, 0.58f, 0.0f);
    a.torsoPartCount = 3u;
    a.torsoParts[0] = ellPart(0.14f, 0.62f, 0.0f, 0.18f, 0.21f, 0.16f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.04f, 0.58f, 0.0f, 0.25f, 0.18f, 0.15f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(-0.22f, 0.56f, 0.0f, 0.14f, 0.17f, 0.14f,
                              WildlifePaletteSlot::Body, 3u);
    a.neck = makeChain({{0.18f, 0.68f, 0.0f, 0.075f},
                        {0.25f, 0.80f, 0.0f, 0.055f},
                        {0.31f, 0.88f, 0.0f, 0.045f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 2u;
    a.headParts[0] = ellPart(0.36f, 0.88f, 0.0f, 0.12f, 0.095f, 0.095f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.headParts[1] = ellPart(0.32f, 0.86f, 0.0f, 0.10f, 0.09f, 0.10f,
                             WildlifePaletteSlot::Secondary, 3u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.41f, 0.85f, 0.0f);
    a.muzzle.baseRadius = 0.045f;
    a.muzzle.tipCenter = glm::vec3(0.51f, 0.80f, 0.0f);
    a.muzzle.tipRadius = 0.020f;
    a.muzzle.tipRadii = glm::vec3(0.038f, 0.024f, 0.024f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasJaw = true;
    a.muzzle.jawCenter = glm::vec3(0.43f, 0.81f, 0.0f);
    a.muzzle.jawRadii = glm::vec3(0.060f, 0.028f, 0.042f);
    a.muzzle.jawPalette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.532f, 0.792f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.012f, 0.012f, 0.016f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.375f, 0.895f, 0.075f);
    a.eyes.radii = glm::vec3(0.014f, 0.014f, 0.014f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.315f, 0.95f, 0.065f);
    a.ears.length = 0.13f;
    a.ears.width = 0.09f;
    a.ears.thickness = 0.045f;
    a.ears.outwardDeg = 38.0f;
    a.ears.sweepDeg = 0.0f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Accent;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.antlers.enabled = true;
    a.antlers.beam = makeChain({{0.335f, 0.935f, 0.070f, 0.022f},
                                {0.300f, 1.00f, 0.115f, 0.017f},
                                {0.270f, 1.07f, 0.170f, 0.013f},
                                {0.265f, 1.14f, 0.215f, 0.009f},
                                {0.285f, 1.20f, 0.245f, 0.006f}},
                               WildlifePaletteSlot::Accent, 7u);
    a.antlers.tineCount = 4u;
    a.antlers.midTines = 3u;
    a.antlers.farTines = 1u;
    a.antlers.tines[0] = tine(0.28f, 0.36f, 1.02f, 0.085f, 0.012f);
    a.antlers.tines[1] = tine(0.45f, 0.39f, 1.12f, 0.160f, 0.011f);
    a.antlers.tines[2] = tine(0.63f, 0.31f, 1.22f, 0.200f, 0.010f);
    a.antlers.tines[3] = tine(0.82f, 0.26f, 1.27f, 0.290f, 0.009f);
    a.antlers.palette = WildlifePaletteSlot::Accent;
    a.antlers.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.16f, 0.56f, 0.115f, 0.055f},
         {0.20f, 0.40f, 0.130f, 0.040f},
         {0.18f, 0.20f, 0.120f, 0.028f},
         {0.18f, 0.035f, 0.120f, 0.022f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.075f, 0.060f, 0.045f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.21f, 0.57f, 0.115f, 0.060f},
         {-0.20f, 0.40f, 0.130f, 0.044f},
         {-0.24f, 0.21f, 0.115f, 0.028f},
         {-0.22f, 0.035f, 0.120f, 0.022f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.080f, 0.060f, 0.045f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.30f, 0.57f, 0.0f, 0.035f},
                              {-0.38f, 0.52f, 0.0f, 0.026f},
                              {-0.43f, 0.45f, 0.0f, 0.014f}},
                             WildlifePaletteSlot::Secondary, 7u);
    a.tail.hasTip = true;
    a.tail.tipCenter = glm::vec3(-0.44f, 0.42f, 0.0f);
    a.tail.tipRadii = glm::vec3(0.026f, 0.028f, 0.026f);
    a.tail.tipPalette = WildlifePaletteSlot::Accent;
    return a;
}

WildlifeSpeciesAnatomy makeRoeDeer() {
    WildlifeSpeciesAnatomy a;
    a.id = "roe_deer";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.57f, 0.0f);
    a.torsoPartCount = 3u;
    a.torsoParts[0] = ellPart(0.12f, 0.61f, 0.0f, 0.17f, 0.22f, 0.17f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.01f, 0.57f, 0.0f, 0.22f, 0.20f, 0.16f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(-0.19f, 0.55f, 0.0f, 0.12f, 0.18f, 0.14f,
                              WildlifePaletteSlot::Body, 3u);
    a.neck = makeChain({{0.16f, 0.67f, 0.0f, 0.060f},
                        {0.24f, 0.79f, 0.0f, 0.045f},
                        {0.28f, 0.86f, 0.0f, 0.035f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.33f, 0.87f, 0.0f, 0.11f, 0.09f, 0.09f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.38f, 0.85f, 0.0f);
    a.muzzle.baseRadius = 0.038f;
    a.muzzle.tipCenter = glm::vec3(0.46f, 0.82f, 0.0f);
    a.muzzle.tipRadius = 0.016f;
    a.muzzle.tipRadii = glm::vec3(0.030f, 0.020f, 0.020f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.472f, 0.812f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.012f, 0.011f, 0.014f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.345f, 0.885f, 0.068f);
    a.eyes.radii = glm::vec3(0.014f, 0.014f, 0.014f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.285f, 0.935f, 0.060f);
    a.ears.length = 0.15f;
    a.ears.width = 0.085f;
    a.ears.thickness = 0.042f;
    a.ears.outwardDeg = 42.0f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Accent;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.antlers.enabled = true;
    a.antlers.beam = makeChain({{0.300f, 0.945f, 0.060f, 0.016f},
                                {0.285f, 1.02f, 0.105f, 0.011f},
                                {0.290f, 1.09f, 0.140f, 0.007f}},
                               WildlifePaletteSlot::Accent, 7u);
    a.antlers.tineCount = 2u;
    a.antlers.midTines = 2u;
    a.antlers.farTines = 1u;
    a.antlers.tines[0] = tine(0.42f, 0.345f, 1.055f, 0.095f, 0.008f);
    a.antlers.tines[1] = tine(0.72f, 0.255f, 1.145f, 0.180f, 0.006f);
    a.antlers.palette = WildlifePaletteSlot::Accent;
    a.antlers.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.15f, 0.56f, 0.105f, 0.042f},
         {0.19f, 0.40f, 0.120f, 0.031f},
         {0.17f, 0.20f, 0.110f, 0.022f},
         {0.17f, 0.030f, 0.110f, 0.017f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.060f, 0.050f, 0.038f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.19f, 0.56f, 0.105f, 0.046f},
         {-0.18f, 0.40f, 0.120f, 0.034f},
         {-0.22f, 0.21f, 0.110f, 0.022f},
         {-0.20f, 0.030f, 0.110f, 0.017f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.065f, 0.050f, 0.038f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.27f, 0.57f, 0.0f, 0.030f},
                              {-0.32f, 0.54f, 0.0f, 0.020f}},
                             WildlifePaletteSlot::Secondary, 7u);
    a.tail.hasTip = true;
    a.tail.tipCenter = glm::vec3(-0.33f, 0.53f, 0.0f);
    a.tail.tipRadii = glm::vec3(0.025f, 0.024f, 0.024f);
    a.tail.tipPalette = WildlifePaletteSlot::Secondary;
    a.gait = defaultGaitProfile();
    return a;
}

WildlifeSpeciesAnatomy makeWildBoar() {
    WildlifeSpeciesAnatomy a;
    a.id = "wild_boar";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.50f, 0.0f);
    a.torsoPartCount = 4u;
    a.torsoParts[0] = ellPart(-0.02f, 0.50f, 0.0f, 0.30f, 0.28f, 0.22f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(0.16f, 0.56f, 0.0f, 0.18f, 0.27f, 0.20f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(0.10f, 0.42f, 0.0f, 0.19f, 0.18f, 0.18f,
                              WildlifePaletteSlot::Body, 3u);
    a.torsoParts[3] = ellPart(-0.22f, 0.51f, 0.0f, 0.14f, 0.22f, 0.18f,
                              WildlifePaletteSlot::Body, 3u);
    a.neck = makeChain({{0.22f, 0.60f, 0.0f, 0.12f},
                        {0.29f, 0.58f, 0.0f, 0.10f},
                        {0.34f, 0.55f, 0.0f, 0.085f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.37f, 0.54f, 0.0f, 0.11f, 0.11f, 0.10f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.40f, 0.51f, 0.0f);
    a.muzzle.baseRadius = 0.075f;
    a.muzzle.tipCenter = glm::vec3(0.54f, 0.44f, 0.0f);
    a.muzzle.tipRadius = 0.040f;
    a.muzzle.tipRadii = glm::vec3(0.035f, 0.034f, 0.042f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasJaw = true;
    a.muzzle.jawCenter = glm::vec3(0.44f, 0.42f, 0.0f);
    a.muzzle.jawRadii = glm::vec3(0.075f, 0.035f, 0.055f);
    a.muzzle.jawPalette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.565f, 0.435f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.022f, 0.024f, 0.030f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Body;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.405f, 0.585f, 0.075f);
    a.eyes.radii = glm::vec3(0.012f, 0.012f, 0.012f);
    a.eyes.palette = WildlifePaletteSlot::Body;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.33f, 0.63f, 0.075f);
    a.ears.length = 0.10f;
    a.ears.width = 0.075f;
    a.ears.thickness = 0.035f;
    a.ears.outwardDeg = 25.0f;
    a.ears.sweepDeg = 5.0f;
    a.ears.pointed = 0.5f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Body;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.tusks.enabled = true;
    a.tusks.chain = makeChain({{0.455f, 0.455f, 0.058f, 0.020f},
                               {0.490f, 0.500f, 0.085f, 0.015f},
                               {0.525f, 0.555f, 0.105f, 0.008f}},
                              WildlifePaletteSlot::Accent, 7u);
    a.tusks.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.14f, 0.42f, 0.135f, 0.065f},
         {0.15f, 0.25f, 0.145f, 0.050f},
         {0.15f, 0.12f, 0.130f, 0.040f},
         {0.15f, 0.025f, 0.130f, 0.032f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.070f, 0.070f, 0.035f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.21f, 0.44f, 0.135f, 0.060f},
         {-0.22f, 0.26f, 0.140f, 0.048f},
         {-0.23f, 0.12f, 0.130f, 0.038f},
         {-0.22f, 0.025f, 0.130f, 0.030f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Hoof, 0.070f, 0.070f, 0.035f, 0u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.32f, 0.52f, 0.0f, 0.025f},
                              {-0.38f, 0.48f, 0.0f, 0.018f},
                              {-0.40f, 0.42f, 0.0f, 0.010f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.bushyLobes = 1u;
    a.tail.bushyWidthScale = 1.1f;
    return a;
}

WildlifeSpeciesAnatomy makeEuropeanHare() {
    WildlifeSpeciesAnatomy a;
    a.id = "european_hare";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(-0.02f, 0.54f, 0.0f);
    a.torsoPartCount = 2u;
    a.torsoParts[0] = ellPart(-0.10f, 0.54f, 0.0f, 0.20f, 0.25f, 0.17f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(0.10f, 0.52f, 0.0f, 0.14f, 0.22f, 0.14f,
                              WildlifePaletteSlot::Body, 7u);
    a.neck = makeChain({{0.16f, 0.64f, 0.0f, 0.055f},
                        {0.20f, 0.70f, 0.0f, 0.045f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 2u;
    a.headParts[0] = ellPart(0.22f, 0.74f, 0.0f, 0.095f, 0.10f, 0.08f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.headParts[1] = ellPart(0.20f, 0.70f, 0.0f, 0.07f, 0.07f, 0.075f,
                             WildlifePaletteSlot::Secondary, 3u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.28f, 0.72f, 0.0f);
    a.muzzle.baseRadius = 0.035f;
    a.muzzle.tipCenter = glm::vec3(0.38f, 0.68f, 0.0f);
    a.muzzle.tipRadius = 0.018f;
    a.muzzle.tipRadii = glm::vec3(0.024f, 0.018f, 0.020f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.39f, 0.674f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.011f, 0.010f, 0.014f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.27f, 0.77f, 0.065f);
    a.eyes.radii = glm::vec3(0.012f, 0.012f, 0.014f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.21f, 0.81f, 0.050f);
    a.ears.length = 0.22f;
    a.ears.width = 0.065f;
    a.ears.thickness = 0.030f;
    a.ears.outwardDeg = 12.0f;
    a.ears.sweepDeg = 8.0f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Body;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.11f, 0.50f, 0.080f, 0.030f},
         {0.13f, 0.36f, 0.085f, 0.024f},
         {0.12f, 0.20f, 0.080f, 0.018f},
         {0.12f, 0.025f, 0.080f, 0.015f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.055f, 0.045f, 0.022f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 0.9f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.12f, 0.52f, 0.095f, 0.070f},
         {-0.10f, 0.36f, 0.115f, 0.050f},
         {-0.17f, 0.22f, 0.100f, 0.030f},
         {-0.10f, 0.025f, 0.105f, 0.022f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.130f, 0.060f, 0.028f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.1f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.27f, 0.55f, 0.0f, 0.040f},
                              {-0.32f, 0.58f, 0.0f, 0.032f}},
                             WildlifePaletteSlot::Secondary, 7u);
    a.tail.bushyLobes = 1u;
    a.tail.bushyWidthScale = 1.1f;
    return a;
}

WildlifeSpeciesAnatomy makeGrayWolf() {
    WildlifeSpeciesAnatomy a;
    a.id = "gray_wolf";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.01f, 0.58f, 0.0f);
    a.torsoPartCount = 4u;
    a.torsoParts[0] = ellPart(0.13f, 0.60f, 0.0f, 0.17f, 0.22f, 0.16f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.04f, 0.58f, 0.0f, 0.23f, 0.19f, 0.15f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(-0.23f, 0.57f, 0.0f, 0.14f, 0.18f, 0.14f,
                              WildlifePaletteSlot::Body, 3u);
    a.torsoParts[3] = ellPart(0.15f, 0.64f, 0.0f, 0.12f, 0.18f, 0.14f,
                              WildlifePaletteSlot::Body, 3u);
    a.neck = makeChain({{0.18f, 0.66f, 0.0f, 0.085f},
                        {0.27f, 0.77f, 0.0f, 0.065f},
                        {0.34f, 0.82f, 0.0f, 0.055f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 2u;
    a.headParts[0] = ellPart(0.37f, 0.83f, 0.0f, 0.105f, 0.09f, 0.085f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.headParts[1] = ellPart(0.35f, 0.80f, 0.0f, 0.08f, 0.075f, 0.08f,
                             WildlifePaletteSlot::Secondary, 3u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.42f, 0.80f, 0.0f);
    a.muzzle.baseRadius = 0.055f;
    a.muzzle.tipCenter = glm::vec3(0.57f, 0.75f, 0.0f);
    a.muzzle.tipRadius = 0.020f;
    a.muzzle.tipRadii = glm::vec3(0.034f, 0.022f, 0.020f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasJaw = true;
    a.muzzle.jawCenter = glm::vec3(0.46f, 0.765f, 0.0f);
    a.muzzle.jawRadii = glm::vec3(0.060f, 0.024f, 0.038f);
    a.muzzle.jawPalette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.59f, 0.748f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.016f, 0.014f, 0.018f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.40f, 0.855f, 0.072f);
    a.eyes.radii = glm::vec3(0.012f, 0.012f, 0.013f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.34f, 0.90f, 0.060f);
    a.ears.length = 0.11f;
    a.ears.width = 0.075f;
    a.ears.thickness = 0.035f;
    a.ears.outwardDeg = 18.0f;
    a.ears.pointed = 0.9f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Accent;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.14f, 0.55f, 0.110f, 0.050f},
         {0.18f, 0.38f, 0.120f, 0.038f},
         {0.17f, 0.19f, 0.110f, 0.027f},
         {0.17f, 0.030f, 0.110f, 0.020f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.075f, 0.060f, 0.025f, 4u, 0.008f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.22f, 0.56f, 0.110f, 0.057f},
         {-0.19f, 0.38f, 0.130f, 0.043f},
         {-0.24f, 0.21f, 0.115f, 0.028f},
         {-0.21f, 0.030f, 0.120f, 0.020f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.080f, 0.060f, 0.025f, 4u, 0.008f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.30f, 0.60f, 0.0f, 0.038f},
                              {-0.40f, 0.56f, 0.0f, 0.052f},
                              {-0.50f, 0.49f, 0.0f, 0.042f},
                              {-0.58f, 0.40f, 0.0f, 0.024f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.bushyLobes = 2u;
    a.tail.bushyWidthScale = 1.2f;
    a.tail.hasTip = true;
    a.tail.tipCenter = glm::vec3(-0.615f, 0.36f, 0.0f);
    a.tail.tipRadii = glm::vec3(0.025f, 0.032f, 0.025f);
    a.tail.tipPalette = WildlifePaletteSlot::Accent;
    return a;
}

WildlifeSpeciesAnatomy makeRedFox() {
    WildlifeSpeciesAnatomy a;
    a.id = "red_fox";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.57f, 0.0f);
    a.torsoPartCount = 4u;
    a.torsoParts[0] = ellPart(0.12f, 0.59f, 0.0f, 0.14f, 0.19f, 0.13f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.03f, 0.57f, 0.0f, 0.21f, 0.15f, 0.12f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(-0.21f, 0.56f, 0.0f, 0.13f, 0.15f, 0.12f,
                              WildlifePaletteSlot::Body, 3u);
    a.torsoParts[3] = ellPart(0.15f, 0.49f, 0.0f, 0.10f, 0.11f, 0.10f,
                              WildlifePaletteSlot::Secondary, 3u);
    a.neck = makeChain({{0.18f, 0.64f, 0.0f, 0.060f},
                        {0.26f, 0.74f, 0.0f, 0.045f},
                        {0.31f, 0.80f, 0.0f, 0.038f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 2u;
    a.headParts[0] = ellPart(0.34f, 0.81f, 0.0f, 0.09f, 0.08f, 0.075f,
                             WildlifePaletteSlot::Body, 7u);
    a.headParts[1] = ellPart(0.31f, 0.77f, 0.0f, 0.075f, 0.065f, 0.07f,
                             WildlifePaletteSlot::Secondary, 3u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.39f, 0.79f, 0.0f);
    a.muzzle.baseRadius = 0.040f;
    a.muzzle.tipCenter = glm::vec3(0.53f, 0.74f, 0.0f);
    a.muzzle.tipRadius = 0.010f;
    a.muzzle.tipRadii = glm::vec3(0.024f, 0.013f, 0.013f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.545f, 0.740f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.012f, 0.010f, 0.012f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.37f, 0.825f, 0.060f);
    a.eyes.radii = glm::vec3(0.011f, 0.011f, 0.012f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.32f, 0.89f, 0.055f);
    a.ears.length = 0.13f;
    a.ears.width = 0.075f;
    a.ears.thickness = 0.030f;
    a.ears.outwardDeg = 25.0f;
    a.ears.pointed = 1.0f;
    a.ears.hasInner = true;
    a.ears.palette = WildlifePaletteSlot::Body;
    a.ears.innerPalette = WildlifePaletteSlot::Secondary;
    a.ears.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.12f, 0.55f, 0.085f, 0.032f},
         {0.15f, 0.39f, 0.095f, 0.024f},
         {0.14f, 0.20f, 0.085f, 0.016f},
         {0.14f, 0.025f, 0.085f, 0.011f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.048f, 0.038f, 0.018f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.20f, 0.56f, 0.085f, 0.036f},
         {-0.17f, 0.39f, 0.100f, 0.027f},
         {-0.21f, 0.22f, 0.090f, 0.017f},
         {-0.18f, 0.025f, 0.090f, 0.011f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.050f, 0.038f, 0.018f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.29f, 0.59f, 0.0f, 0.040f},
                              {-0.39f, 0.58f, 0.0f, 0.065f},
                              {-0.50f, 0.54f, 0.0f, 0.075f},
                              {-0.60f, 0.48f, 0.0f, 0.060f},
                              {-0.66f, 0.44f, 0.0f, 0.032f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.bushyLobes = 3u;
    a.tail.bushyWidthScale = 1.25f;
    a.tail.hasTip = true;
    a.tail.tipCenter = glm::vec3(-0.705f, 0.405f, 0.0f);
    a.tail.tipRadii = glm::vec3(0.042f, 0.046f, 0.042f);
    a.tail.tipPalette = WildlifePaletteSlot::Secondary;
    return a;
}

WildlifeSpeciesAnatomy makePheasant() {
    WildlifeSpeciesAnatomy a;
    a.id = "pheasant";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.54f, 0.0f);
    a.torsoPartCount = 2u;
    a.torsoParts[0] = ellPart(0.10f, 0.54f, 0.0f, 0.12f, 0.17f, 0.11f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.05f, 0.54f, 0.0f, 0.19f, 0.18f, 0.11f,
                              WildlifePaletteSlot::Body, 7u);
    a.neck = makeChain({{0.14f, 0.66f, 0.0f, 0.045f},
                        {0.20f, 0.78f, 0.0f, 0.035f},
                        {0.24f, 0.84f, 0.0f, 0.030f}},
                       WildlifePaletteSlot::Secondary, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.27f, 0.85f, 0.0f, 0.075f, 0.075f, 0.060f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.beak.enabled = true;
    a.beak.kind = WildlifeBeakKind::Tapered;
    a.beak.baseCenter = glm::vec3(0.315f, 0.84f, 0.0f);
    a.beak.direction = glm::vec3(1.0f, -0.08f, 0.0f);
    a.beak.length = 0.075f;
    a.beak.width = 0.030f;
    a.beak.height = 0.028f;
    a.beak.lowerLengthScale = 0.80f;
    a.beak.upperPalette = WildlifePaletteSlot::Accent;
    a.beak.lowerPalette = WildlifePaletteSlot::Accent;
    a.beak.tipPalette = WildlifePaletteSlot::Accent;
    a.beak.lodMask = 7u;
    a.jaw.enabled = true;
    a.jaw.center = glm::vec3(0.295f, 0.805f, 0.0f);
    a.jaw.radii = glm::vec3(0.025f, 0.025f, 0.035f);
    a.jaw.palette = WildlifePaletteSlot::Accent;
    a.jaw.lodMask = 3u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.295f, 0.875f, 0.045f);
    a.eyes.radii = glm::vec3(0.010f, 0.010f, 0.010f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.limbPairCount = 1u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.07f, 0.42f, 0.060f, 0.022f},
         {0.08f, 0.26f, 0.065f, 0.017f},
         {0.075f, 0.10f, 0.065f, 0.012f},
         {0.08f, 0.018f, 0.065f, 0.010f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Clawed, 0.065f, 0.055f, 0.022f, 3u, 0.018f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Body),
        0.0f, 1.0f, 7u, true, true);
    a.wingPairCount = 1u;
    a.wings[0] = makeGenericWing();
    a.wings[0].root = glm::vec3(0.06f, 0.66f, 0.095f);
    a.wings[0].foldedMid = glm::vec3(-0.06f, 0.62f, 0.135f);
    a.wings[0].foldedTip = glm::vec3(-0.30f, 0.50f, 0.115f);
    a.wings[0].extendedMid = glm::vec3(0.05f, 0.68f, 0.38f);
    a.wings[0].extendedTip = glm::vec3(-0.06f, 0.72f, 0.78f);
    a.wings[0].foldedFeatherLength = 0.22f;
    a.wings[0].extendedFeatherLength = 0.34f;
    a.wings[0].featherWidth = 0.065f;
    a.wings[0].featherCountNear = 4u;
    a.wings[0].featherCountMid = 3u;
    a.wings[0].featherCountFar = 1u;
    a.wings[0].palette = WildlifePaletteSlot::Body;
    a.wings[0].featherPalette = WildlifePaletteSlot::Body;
    a.wings[0].tipPalette = WildlifePaletteSlot::Secondary;
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.22f, 0.52f, 0.0f, 0.035f},
                              {-0.28f, 0.48f, 0.0f, 0.025f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.featherCountNear = 6u;
    a.tail.featherCountMid = 4u;
    a.tail.featherCountFar = 2u;
    a.tail.featherLength = 0.42f;
    a.tail.featherWidth = 0.065f;
    a.tail.featherThickness = 0.012f;
    a.tail.featherSpreadDeg = 32.0f;
    a.tail.featherLiftDeg = 6.0f;
    a.tail.featherPalette = WildlifePaletteSlot::Body;
    a.tail.featherTipPalette = WildlifePaletteSlot::Accent;
    return a;
}

WildlifeSpeciesAnatomy makeMallardDuck() {
    WildlifeSpeciesAnatomy a;
    a.id = "mallard_duck";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(-0.02f, 0.52f, 0.0f);
    a.torsoPartCount = 2u;
    a.torsoParts[0] = ellPart(-0.02f, 0.52f, 0.0f, 0.24f, 0.19f, 0.15f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(0.13f, 0.53f, 0.0f, 0.13f, 0.17f, 0.13f,
                              WildlifePaletteSlot::Body, 7u);
    a.neck = makeChain({{0.12f, 0.62f, 0.0f, 0.055f},
                        {0.16f, 0.74f, 0.0f, 0.042f},
                        {0.18f, 0.80f, 0.0f, 0.036f}},
                       WildlifePaletteSlot::Secondary, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.21f, 0.82f, 0.0f, 0.075f, 0.070f, 0.060f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.beak.enabled = true;
    a.beak.kind = WildlifeBeakKind::FlatBill;
    a.beak.baseCenter = glm::vec3(0.26f, 0.80f, 0.0f);
    a.beak.direction = glm::vec3(1.0f, -0.05f, 0.0f);
    a.beak.length = 0.16f;
    a.beak.width = 0.075f;
    a.beak.height = 0.045f;
    a.beak.lowerLengthScale = 0.85f;
    a.beak.upperPalette = WildlifePaletteSlot::Accent;
    a.beak.lowerPalette = WildlifePaletteSlot::Accent;
    a.beak.tipPalette = WildlifePaletteSlot::Accent;
    a.beak.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.235f, 0.845f, 0.048f);
    a.eyes.radii = glm::vec3(0.010f, 0.010f, 0.010f);
    a.eyes.palette = WildlifePaletteSlot::Body;
    a.eyes.lodMask = 3u;
    a.limbPairCount = 1u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{-0.06f, 0.42f, 0.075f, 0.022f},
         {-0.04f, 0.26f, 0.080f, 0.017f},
         {-0.07f, 0.10f, 0.080f, 0.012f},
         {-0.05f, 0.018f, 0.080f, 0.010f}},
        WildlifePaletteSlot::Accent,
        foot(WildlifeFootKind::Webbed, 0.085f, 0.090f, 0.020f, 3u, 0.0f,
             0.085f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f, 7u, true, true);
    a.wingPairCount = 1u;
    a.wings[0] = makeGenericWing();
    a.wings[0].root = glm::vec3(0.02f, 0.66f, 0.110f);
    a.wings[0].foldedMid = glm::vec3(-0.08f, 0.62f, 0.150f);
    a.wings[0].foldedTip = glm::vec3(-0.30f, 0.50f, 0.130f);
    a.wings[0].extendedMid = glm::vec3(0.02f, 0.68f, 0.360f);
    a.wings[0].extendedTip = glm::vec3(-0.10f, 0.72f, 0.740f);
    a.wings[0].foldedFeatherLength = 0.22f;
    a.wings[0].extendedFeatherLength = 0.32f;
    a.wings[0].featherWidth = 0.065f;
    a.wings[0].featherCountNear = 4u;
    a.wings[0].featherCountMid = 3u;
    a.wings[0].featherCountFar = 1u;
    a.wings[0].palette = WildlifePaletteSlot::Body;
    a.wings[0].featherPalette = WildlifePaletteSlot::Body;
    a.wings[0].tipPalette = WildlifePaletteSlot::Accent;
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.24f, 0.54f, 0.0f, 0.045f},
                              {-0.31f, 0.57f, 0.0f, 0.032f},
                              {-0.35f, 0.62f, 0.0f, 0.020f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.featherCountNear = 2u;
    a.tail.featherCountMid = 1u;
    a.tail.featherCountFar = 0u;
    a.tail.featherLength = 0.12f;
    a.tail.featherWidth = 0.050f;
    a.tail.featherSpreadDeg = 20.0f;
    a.tail.featherLiftDeg = 14.0f;
    a.tail.featherPalette = WildlifePaletteSlot::Body;
    a.tail.featherTipPalette = WildlifePaletteSlot::Secondary;
    return a;
}

WildlifeSpeciesAnatomy makeCommonHawk() {
    WildlifeSpeciesAnatomy a;
    a.id = "common_hawk";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.54f, 0.0f);
    a.torsoPartCount = 3u;
    a.torsoParts[0] = ellPart(0.09f, 0.55f, 0.0f, 0.13f, 0.19f, 0.12f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.05f, 0.54f, 0.0f, 0.20f, 0.17f, 0.115f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(0.11f, 0.48f, 0.0f, 0.09f, 0.12f, 0.10f,
                              WildlifePaletteSlot::Secondary, 3u);
    a.neck = makeChain({{0.12f, 0.66f, 0.0f, 0.050f},
                        {0.18f, 0.75f, 0.0f, 0.038f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.22f, 0.80f, 0.0f, 0.075f, 0.070f, 0.060f,
                             WildlifePaletteSlot::Body, 7u);
    a.beak.enabled = true;
    a.beak.kind = WildlifeBeakKind::Hooked;
    a.beak.baseCenter = glm::vec3(0.265f, 0.78f, 0.0f);
    a.beak.direction = glm::vec3(1.0f, -0.08f, 0.0f);
    a.beak.length = 0.11f;
    a.beak.width = 0.040f;
    a.beak.height = 0.042f;
    a.beak.hookDrop = 0.045f;
    a.beak.lowerLengthScale = 0.80f;
    a.beak.upperPalette = WildlifePaletteSlot::Body;
    a.beak.lowerPalette = WildlifePaletteSlot::Body;
    a.beak.tipPalette = WildlifePaletteSlot::Body;
    a.beak.lodMask = 7u;
    a.jaw.enabled = true;
    a.jaw.center = glm::vec3(0.265f, 0.795f, 0.0f);
    a.jaw.radii = glm::vec3(0.018f, 0.016f, 0.018f);
    a.jaw.palette = WildlifePaletteSlot::Accent;
    a.jaw.lodMask = 3u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.24f, 0.82f, 0.050f);
    a.eyes.radii = glm::vec3(0.010f, 0.010f, 0.011f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.limbPairCount = 1u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.06f, 0.42f, 0.065f, 0.025f},
         {0.07f, 0.26f, 0.070f, 0.019f},
         {0.065f, 0.10f, 0.070f, 0.013f},
         {0.07f, 0.018f, 0.070f, 0.011f}},
        WildlifePaletteSlot::Accent,
        foot(WildlifeFootKind::Talon, 0.065f, 0.060f, 0.022f, 3u, 0.028f,
             0.0f, 0.0f, WildlifePaletteSlot::Accent,
             WildlifePaletteSlot::Body),
        0.0f, 1.0f, 7u, true, true);
    a.wingPairCount = 1u;
    a.wings[0] = makeGenericWing();
    a.wings[0].root = glm::vec3(0.04f, 0.67f, 0.100f);
    a.wings[0].foldedMid = glm::vec3(-0.08f, 0.63f, 0.140f);
    a.wings[0].foldedTip = glm::vec3(-0.34f, 0.50f, 0.120f);
    a.wings[0].extendedMid = glm::vec3(0.02f, 0.68f, 0.420f);
    a.wings[0].extendedTip = glm::vec3(-0.08f, 0.72f, 0.880f);
    a.wings[0].foldedFeatherLength = 0.24f;
    a.wings[0].extendedFeatherLength = 0.38f;
    a.wings[0].featherWidth = 0.070f;
    a.wings[0].featherCountNear = 5u;
    a.wings[0].featherCountMid = 3u;
    a.wings[0].featherCountFar = 1u;
    a.wings[0].featherSpreadDeg = 42.0f;
    a.wings[0].palette = WildlifePaletteSlot::Body;
    a.wings[0].featherPalette = WildlifePaletteSlot::Body;
    a.wings[0].tipPalette = WildlifePaletteSlot::Secondary;
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.22f, 0.52f, 0.0f, 0.045f},
                              {-0.29f, 0.49f, 0.0f, 0.030f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.featherCountNear = 5u;
    a.tail.featherCountMid = 3u;
    a.tail.featherCountFar = 2u;
    a.tail.featherLength = 0.26f;
    a.tail.featherWidth = 0.065f;
    a.tail.featherThickness = 0.012f;
    a.tail.featherSpreadDeg = 55.0f;
    a.tail.featherLiftDeg = 4.0f;
    a.tail.featherPalette = WildlifePaletteSlot::Body;
    a.tail.featherTipPalette = WildlifePaletteSlot::Secondary;
    return a;
}

WildlifeSpeciesAnatomy makeHedgehog() {
    WildlifeSpeciesAnatomy a;
    a.id = "hedgehog";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(-0.02f, 0.54f, 0.0f);
    a.torsoPartCount = 1u;
    a.torsoParts[0] = ellPart(0.0f, 0.56f, 0.0f, 0.32f, 0.26f, 0.24f,
                              WildlifePaletteSlot::Body, 7u);
    a.neck = makeChain({{0.22f, 0.58f, 0.0f, 0.050f},
                        {0.27f, 0.56f, 0.0f, 0.040f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.30f, 0.55f, 0.0f, 0.10f, 0.095f, 0.085f,
                             WildlifePaletteSlot::Secondary, 7u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.34f, 0.53f, 0.0f);
    a.muzzle.baseRadius = 0.045f;
    a.muzzle.tipCenter = glm::vec3(0.47f, 0.49f, 0.0f);
    a.muzzle.tipRadius = 0.012f;
    a.muzzle.tipRadii = glm::vec3(0.018f, 0.012f, 0.014f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.48f, 0.488f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.010f, 0.010f, 0.012f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.33f, 0.59f, 0.065f);
    a.eyes.radii = glm::vec3(0.010f, 0.010f, 0.010f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.ears.enabled = true;
    a.ears.baseCenter = glm::vec3(0.28f, 0.64f, 0.065f);
    a.ears.length = 0.055f;
    a.ears.width = 0.050f;
    a.ears.thickness = 0.025f;
    a.ears.outwardDeg = 35.0f;
    a.ears.palette = WildlifePaletteSlot::Accent;
    a.ears.lodMask = 3u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.15f, 0.42f, 0.085f, 0.028f},
         {0.16f, 0.26f, 0.095f, 0.024f},
         {0.16f, 0.13f, 0.085f, 0.018f},
         {0.16f, 0.022f, 0.085f, 0.014f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.045f, 0.035f, 0.018f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f, 7u, false);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.15f, 0.42f, 0.090f, 0.030f},
         {-0.13f, 0.26f, 0.100f, 0.025f},
         {-0.16f, 0.13f, 0.090f, 0.018f},
         {-0.14f, 0.022f, 0.090f, 0.014f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.045f, 0.035f, 0.018f, 3u, 0.0f,
             0.0f, 0.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f, 7u, false);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.30f, 0.54f, 0.0f, 0.025f},
                              {-0.35f, 0.52f, 0.0f, 0.018f}},
                             WildlifePaletteSlot::Body, 7u);
    a.spines.enabled = true;
    a.spines.regionCenter = glm::vec3(-0.05f, 0.66f, 0.0f);
    a.spines.regionRadii = glm::vec3(0.27f, 0.21f, 0.21f);
    a.spines.maxForward = 0.13f;
    a.spines.countNear = 52u;
    a.spines.countMid = 20u;
    a.spines.countFar = 6u;
    a.spines.length = 0.14f;
    a.spines.baseRadius = 0.014f;
    a.spines.tipRadius = 0.004f;
    a.spines.sweepBack = 0.35f;
    a.spines.palette = WildlifePaletteSlot::Accent;
    a.spines.lodMask = 7u;
    return a;
}

WildlifeSpeciesAnatomy makeCommonLizard() {
    WildlifeSpeciesAnatomy a;
    a.id = "common_lizard";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(-0.02f, 0.52f, 0.0f);
    a.torsoPartCount = 4u;
    a.torsoParts[0] = ellPart(0.10f, 0.52f, 0.0f, 0.14f, 0.17f, 0.15f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[1] = ellPart(-0.04f, 0.52f, 0.0f, 0.17f, 0.17f, 0.14f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[2] = ellPart(-0.19f, 0.51f, 0.0f, 0.14f, 0.16f, 0.13f,
                              WildlifePaletteSlot::Body, 7u);
    a.torsoParts[3] = ellPart(0.0f, 0.58f, 0.0f, 0.23f, 0.045f, 0.050f,
                              WildlifePaletteSlot::Secondary, 7u);
    a.neck = makeChain({{0.20f, 0.52f, 0.0f, 0.043f},
                        {0.27f, 0.53f, 0.0f, 0.034f}},
                       WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 1u;
    a.headParts[0] = ellPart(0.33f, 0.54f, 0.0f, 0.075f, 0.085f, 0.075f,
                             WildlifePaletteSlot::Body, 7u);
    a.muzzle.enabled = true;
    a.muzzle.baseCenter = glm::vec3(0.37f, 0.53f, 0.0f);
    a.muzzle.baseRadius = 0.038f;
    a.muzzle.tipCenter = glm::vec3(0.46f, 0.52f, 0.0f);
    a.muzzle.tipRadius = 0.012f;
    a.muzzle.tipRadii = glm::vec3(0.020f, 0.014f, 0.016f);
    a.muzzle.hasTipRadii = true;
    a.muzzle.palette = WildlifePaletteSlot::Body;
    a.muzzle.hasJaw = true;
    a.muzzle.jawCenter = glm::vec3(0.39f, 0.50f, 0.0f);
    a.muzzle.jawRadii = glm::vec3(0.045f, 0.018f, 0.035f);
    a.muzzle.jawPalette = WildlifePaletteSlot::Secondary;
    a.muzzle.hasNose = true;
    a.muzzle.noseCenter = glm::vec3(0.47f, 0.52f, 0.0f);
    a.muzzle.noseRadii = glm::vec3(0.006f, 0.006f, 0.008f);
    a.muzzle.nosePalette = WildlifePaletteSlot::Accent;
    a.muzzle.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.35f, 0.585f, 0.055f);
    a.eyes.radii = glm::vec3(0.010f, 0.010f, 0.011f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 3u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.11f, 0.49f, 0.110f, 0.030f},
         {0.15f, 0.34f, 0.200f, 0.023f},
         {0.14f, 0.18f, 0.270f, 0.016f},
         {0.14f, 0.050f, 0.310f, 0.012f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Clawed, 0.050f, 0.045f, 0.018f, 4u, 0.020f,
             0.0f, -30.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        0.0f, 1.0f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.19f, 0.48f, 0.100f, 0.034f},
         {-0.13f, 0.33f, 0.190f, 0.026f},
         {-0.15f, 0.17f, 0.260f, 0.018f},
         {-0.14f, 0.050f, 0.300f, 0.013f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Clawed, 0.060f, 0.050f, 0.018f, 4u, 0.024f,
             0.0f, -30.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Accent),
        3.14159265f, 1.0f);
    setTailGeneric(a.tail);
    a.tail.chain = makeChain({{-0.26f, 0.51f, 0.0f, 0.055f},
                              {-0.36f, 0.50f, 0.0f, 0.044f},
                              {-0.47f, 0.49f, 0.020f, 0.034f},
                              {-0.58f, 0.48f, 0.035f, 0.024f},
                              {-0.68f, 0.47f, 0.030f, 0.015f},
                              {-0.77f, 0.46f, 0.015f, 0.008f}},
                             WildlifePaletteSlot::Body, 7u);
    a.tail.lodMask = 7u;
    return a;
}

WildlifeSpeciesAnatomy makeCommonFrog() {
    WildlifeSpeciesAnatomy a;
    a.id = "common_frog";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(-0.02f, 0.52f, 0.0f);
    a.torsoPartCount = 1u;
    a.torsoParts[0] = ellPart(-0.02f, 0.52f, 0.0f, 0.24f, 0.28f, 0.25f,
                              WildlifePaletteSlot::Body, 7u);
    a.headPartCount = 2u;
    a.headParts[0] = ellPart(0.19f, 0.54f, 0.0f, 0.16f, 0.14f, 0.20f,
                             WildlifePaletteSlot::Body, 7u);
    a.headParts[1] = ellPart(0.27f, 0.51f, 0.0f, 0.09f, 0.10f, 0.15f,
                             WildlifePaletteSlot::Body, 3u);
    a.jaw.enabled = true;
    a.jaw.center = glm::vec3(0.22f, 0.485f, 0.0f);
    a.jaw.radii = glm::vec3(0.15f, 0.060f, 0.17f);
    a.jaw.palette = WildlifePaletteSlot::Secondary;
    a.jaw.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.20f, 0.66f, 0.12f);
    a.eyes.radii = glm::vec3(0.038f, 0.050f, 0.038f);
    a.eyes.palette = WildlifePaletteSlot::Accent;
    a.eyes.lodMask = 7u;
    a.limbPairCount = 2u;
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.13f, 0.47f, 0.14f, 0.045f},
         {0.18f, 0.33f, 0.17f, 0.035f},
         {0.17f, 0.14f, 0.17f, 0.028f},
         {0.18f, 0.028f, 0.17f, 0.022f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Paw, 0.075f, 0.075f, 0.028f, 3u, 0.0f,
             0.0f, -10.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Secondary),
        0.0f, 0.8f);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{-0.10f, 0.48f, 0.13f, 0.065f},
         {-0.02f, 0.34f, 0.22f, 0.055f},
         {-0.16f, 0.19f, 0.20f, 0.035f},
         {-0.05f, 0.025f, 0.19f, 0.026f}},
        WildlifePaletteSlot::Body,
        foot(WildlifeFootKind::Webbed, 0.16f, 0.13f, 0.028f, 3u, 0.0f,
             0.16f, -15.0f, WildlifePaletteSlot::Body,
             WildlifePaletteSlot::Secondary),
        3.14159265f, 1.1f);
    a.tail.enabled = false;
    return a;
}

WildlifeSpeciesAnatomy makeBumblebee() {
    WildlifeSpeciesAnatomy a;
    a.id = "bumblebee";
    a.revision = 1u;
    a.centerOfMass = glm::vec3(0.0f, 0.55f, 0.0f);
    a.insect.enabled = true;
    a.insect.headCenter = glm::vec3(0.23f, 0.58f, 0.0f);
    a.insect.headRadii = glm::vec3(0.075f, 0.075f, 0.085f);
    a.insect.headPalette = WildlifePaletteSlot::Secondary;
    a.insect.thoraxCenter = glm::vec3(0.06f, 0.56f, 0.0f);
    a.insect.thoraxRadii = glm::vec3(0.115f, 0.115f, 0.120f);
    a.insect.thoraxPalette = WildlifePaletteSlot::Body;
    a.insect.abdomenCenter = glm::vec3(-0.14f, 0.53f, 0.0f);
    a.insect.abdomenRadii = glm::vec3(0.19f, 0.135f, 0.130f);
    a.insect.abdomenPalette = WildlifePaletteSlot::Body;
    a.insect.stripeCountNear = 3u;
    a.insect.stripeCountMid = 2u;
    a.insect.stripeCountFar = 1u;
    a.insect.stripeWidthScale = 0.16f;
    a.insect.stripeRadiusScale = 1.04f;
    a.insect.stripePalette = WildlifePaletteSlot::Secondary;
    a.insect.lodMask = 7u;
    a.eyes.enabled = true;
    a.eyes.center = glm::vec3(0.23f, 0.58f, 0.055f);
    a.eyes.radii = glm::vec3(0.045f, 0.055f, 0.045f);
    a.eyes.palette = WildlifePaletteSlot::Secondary;
    a.eyes.compound = true;
    a.eyes.lodMask = 7u;
    a.antennae.enabled = true;
    a.antennae.baseCenter = glm::vec3(0.245f, 0.66f, 0.035f);
    a.antennae.segments = 2u;
    a.antennae.length = 0.18f;
    a.antennae.baseRadius = 0.010f;
    a.antennae.tipRadius = 0.004f;
    a.antennae.outwardDeg = 25.0f;
    a.antennae.forwardDeg = 35.0f;
    a.antennae.upwardDeg = 45.0f;
    a.antennae.bendDeg = 40.0f;
    a.antennae.palette = WildlifePaletteSlot::Secondary;
    a.antennae.lodMask = 7u;
    a.limbPairCount = 3u;
    const WildlifeFootSpec noFoot =
        foot(WildlifeFootKind::None, 0.05f, 0.03f, 0.02f, 0u, 0.0f, 0.0f,
             0.0f, WildlifePaletteSlot::Secondary,
             WildlifePaletteSlot::Secondary);
    a.limbs[0] = makeLimb(
        WildlifeLimbPairId::Fore,
        {{0.09f, 0.46f, 0.055f, 0.011f},
         {0.11f, 0.30f, 0.120f, 0.008f},
         {0.14f, 0.14f, 0.130f, 0.006f}},
        WildlifePaletteSlot::Secondary, noFoot, 0.0f, 0.8f, 7u, false);
    a.limbs[1] = makeLimb(
        WildlifeLimbPairId::Mid,
        {{0.05f, 0.45f, 0.060f, 0.012f},
         {0.06f, 0.28f, 0.140f, 0.009f},
         {0.07f, 0.12f, 0.150f, 0.006f}},
        WildlifePaletteSlot::Secondary, noFoot, 2.0f, 0.8f, 7u, false);
    a.limbs[2] = makeLimb(
        WildlifeLimbPairId::Hind,
        {{0.00f, 0.45f, 0.060f, 0.014f},
         {-0.04f, 0.29f, 0.150f, 0.010f},
         {-0.10f, 0.16f, 0.160f, 0.007f}},
        WildlifePaletteSlot::Secondary, noFoot, 4.0f, 0.8f, 7u, false);
    a.wingPairCount = 2u;
    WildlifeWingSpec fore;
    fore.enabled = true;
    fore.kind = WildlifeWingKind::InsectMembrane;
    fore.root = glm::vec3(0.05f, 0.68f, 0.075f);
    fore.foldedMid = glm::vec3(-0.18f, 0.82f, 0.19f);
    fore.foldedTip = glm::vec3(-0.38f, 0.94f, 0.30f);
    fore.extendedMid = glm::vec3(0.04f, 0.70f, 0.45f);
    fore.extendedTip = glm::vec3(-0.10f, 1.15f, 0.90f);
    fore.featherWidth = 0.13f;
    fore.featherThickness = 0.020f;
    fore.featherCountNear = 1u;
    fore.featherCountMid = 1u;
    fore.featherCountFar = 1u;
    fore.palette = WildlifePaletteSlot::Accent;
    fore.featherPalette = WildlifePaletteSlot::Accent;
    fore.tipPalette = WildlifePaletteSlot::Accent;
    fore.lodMask = 7u;
    a.wings[0] = fore;
    WildlifeWingSpec hind = fore;
    hind.root = glm::vec3(0.015f, 0.63f, 0.075f);
    hind.foldedMid = glm::vec3(-0.15f, 0.72f, 0.25f);
    hind.foldedTip = glm::vec3(-0.32f, 0.80f, 0.42f);
    hind.extendedMid = glm::vec3(0.00f, 0.66f, 0.42f);
    hind.extendedTip = glm::vec3(-0.02f, 0.95f, 0.85f);
    hind.featherWidth = 0.11f;
    a.wings[1] = hind;
    a.tail.enabled = false;
    return a;
}

WildlifeGaitProfile makeGaitForSpecies(const std::string& id) {
    constexpr float kPi = 3.14159265358979323846f;
    WildlifeGaitProfile g;
    g.transitionWidthNorm = 0.12f;
    if (id == "red_deer") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         1.05f, 0.0f, 0.42f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.65f, 0.62f, 0.62f, 0.62f},
                    {1.0f, 1.0f, 1.0f, 1.0f},
                    {0.80f, 0.85f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.012f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 1.2f; walk.headStabilisation = 0.75f;
        walk.neckPitchAmpDeg = 1.2f; walk.headPitchAmpDeg = 0.6f;
        walk.tailAmpDeg = 5.0f; walk.tailLateralFraction = 0.3f;
        walk.earSecondaryDeg = 3.0f; walk.shoulderDipDeg = 1.0f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.55f, 0.35f, 0.78f);
        setLimbGait(trot, {0.0f, kPi, 0.0f, 0.0f},
                    {0.45f, 0.45f, 0.45f, 0.45f},
                    {1.1f, 1.1f, 1.0f, 1.0f},
                    {0.9f, 0.9f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.022f; trot.bodyBobFrequency = 2.0f;
        trot.bodyPitchAmpDeg = 2.4f; trot.headStabilisation = 0.8f;
        trot.neckPitchAmpDeg = 2.0f; trot.headPitchAmpDeg = 1.0f;
        trot.tailAmpDeg = 8.0f; trot.tailLateralFraction = 0.25f;
        trot.earSecondaryDeg = 4.0f; trot.shoulderDipDeg = 1.4f;
        trot.footLiftNorm = 0.10f;
        WildlifeGaitMode gallop = gaitMode(WildlifeGaitFamily::QuadrupedGallop,
                                           0.42f, 0.70f, 1.0f);
        setLimbGait(gallop, {0.0f, kPi * 0.75f, 0.0f, 0.0f},
                    {0.35f, 0.38f, 0.45f, 0.45f},
                    {1.25f, 1.3f, 1.0f, 1.0f},
                    {1.1f, 1.15f, 1.0f, 1.0f});
        gallop.sidePhaseRad = kPi * 0.35f;
        gallop.bodyBobNorm = 0.045f; gallop.bodyBobFrequency = 1.0f;
        gallop.bodyPitchAmpDeg = 5.0f; gallop.bodyPitchBaseDeg = 2.0f;
        gallop.headStabilisation = 0.65f; gallop.neckPitchAmpDeg = 3.0f;
        gallop.headPitchAmpDeg = 1.5f; gallop.tailAmpDeg = 15.0f;
        gallop.tailLateralFraction = 0.2f; gallop.earSecondaryDeg = 6.0f;
        gallop.shoulderDipDeg = 2.0f; gallop.footLiftNorm = 0.14f;
        g.modes[0] = walk; g.modes[1] = trot; g.modes[2] = gallop;
        g.modeCount = 3u;
        g.hipSwingLimitDeg = 52.0f; g.neckLimitDeg = 36.0f;
        g.tailBendLimitDeg = 20.0f;
    } else if (id == "roe_deer") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         0.85f, 0.0f, 0.45f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.66f, 0.64f, 0.62f, 0.62f},
                    {0.9f, 0.9f, 1.0f, 1.0f},
                    {0.72f, 0.76f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.009f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 0.8f; walk.headStabilisation = 0.85f;
        walk.neckPitchAmpDeg = 0.8f; walk.headPitchAmpDeg = 0.4f;
        walk.tailAmpDeg = 3.0f; walk.tailLateralFraction = 0.25f;
        walk.earSecondaryDeg = 2.0f; walk.shoulderDipDeg = 0.7f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.45f, 0.38f, 1.0f);
        setLimbGait(trot, {0.0f, kPi, 0.0f, 0.0f},
                    {0.46f, 0.46f, 0.45f, 0.45f},
                    {0.95f, 0.95f, 1.0f, 1.0f},
                    {0.8f, 0.8f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.015f; trot.bodyBobFrequency = 2.0f;
        trot.bodyPitchAmpDeg = 1.5f; trot.headStabilisation = 0.88f;
        trot.neckPitchAmpDeg = 1.2f; trot.headPitchAmpDeg = 0.6f;
        trot.tailAmpDeg = 4.0f; trot.tailLateralFraction = 0.2f;
        trot.earSecondaryDeg = 2.5f; trot.shoulderDipDeg = 0.9f;
        trot.footLiftNorm = 0.09f;
        g.modes[0] = walk; g.modes[1] = trot;
        g.modeCount = 2u;
        g.hipSwingLimitDeg = 50.0f; g.neckLimitDeg = 34.0f;
        g.tailBendLimitDeg = 18.0f;
    } else if (id == "wild_boar") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         1.15f, 0.0f, 0.42f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.68f, 0.66f, 0.62f, 0.62f},
                    {0.85f, 0.85f, 1.0f, 1.0f},
                    {0.45f, 0.5f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.005f; walk.bodyBobFrequency = 2.0f;
        walk.bodyCrouchNorm = 0.015f; walk.bodyPitchAmpDeg = 0.5f;
        walk.headStabilisation = 0.6f; walk.neckPitchAmpDeg = 0.5f;
        walk.headPitchAmpDeg = 0.5f; walk.tailAmpDeg = 4.0f;
        walk.tailLateralFraction = 0.3f; walk.earSecondaryDeg = 2.0f;
        walk.shoulderDipDeg = 1.5f; walk.footLiftNorm = 0.05f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.62f, 0.35f, 1.0f);
        setLimbGait(trot, {0.0f, kPi, 0.0f, 0.0f},
                    {0.52f, 0.52f, 0.45f, 0.45f},
                    {0.95f, 0.95f, 1.0f, 1.0f},
                    {0.55f, 0.6f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.009f; trot.bodyBobFrequency = 2.0f;
        trot.bodyCrouchNorm = 0.015f; trot.bodyPitchAmpDeg = 1.0f;
        trot.headStabilisation = 0.6f; trot.neckPitchAmpDeg = 0.8f;
        trot.headPitchAmpDeg = 0.7f; trot.tailAmpDeg = 6.0f;
        trot.tailLateralFraction = 0.25f; trot.earSecondaryDeg = 3.0f;
        trot.shoulderDipDeg = 2.5f; trot.footLiftNorm = 0.06f;
        g.modes[0] = walk; g.modes[1] = trot;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 12.0f; g.hipSwingLimitDeg = 42.0f;
        g.neckLimitDeg = 30.0f; g.tailBendLimitDeg = 16.0f;
    } else if (id == "european_hare") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         0.75f, 0.0f, 0.34f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.62f, 0.6f, 0.62f, 0.62f},
                    {0.65f, 0.65f, 1.0f, 1.0f},
                    {0.5f, 0.55f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.010f; walk.bodyBobFrequency = 2.0f;
        walk.bodyCrouchNorm = 0.03f; walk.bodyPitchAmpDeg = 1.2f;
        walk.headStabilisation = 0.7f; walk.headPitchAmpDeg = 0.8f;
        walk.tailAmpDeg = 3.0f; walk.earSecondaryDeg = 4.0f;
        walk.footLiftNorm = 0.055f;
        WildlifeGaitMode bound = gaitMode(WildlifeGaitFamily::HareBound,
                                          0.38f, 0.28f, 1.0f);
        bound.limbPhaseRad = {{kPi, 0.0f, 0.0f, 0.0f}};
        bound.sidePhaseRad = 0.18f;
        bound.stanceFraction = {{0.28f, 0.34f, 0.62f, 0.62f}};
        bound.strideScale = {{0.9f, 1.35f, 1.0f, 1.0f}};
        bound.liftScale = {{0.8f, 1.2f, 1.0f, 1.0f}};
        bound.footLiftNorm = 0.12f; bound.footSwingPitchDeg = 20.0f;
        bound.bodyBobNorm = 0.085f; bound.bodyBobFrequency = 1.0f;
        bound.bodyPitchAmpDeg = 8.0f; bound.bodyCrouchPulseNorm = 0.04f;
        bound.headStabilisation = 0.65f; bound.headPitchAmpDeg = 2.0f;
        bound.neckPitchAmpDeg = 2.5f; bound.tailAmpDeg = 5.0f;
        bound.earSecondaryDeg = 5.0f;
        g.modes[0] = walk; g.modes[1] = bound;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 20.0f; g.hipSwingLimitDeg = 68.0f;
        g.kneeMinInteriorDeg = 14.0f; g.neckLimitDeg = 35.0f;
        g.tailBendLimitDeg = 18.0f;
    } else if (id == "gray_wolf") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         0.95f, 0.0f, 0.40f);
        setLimbGait(walk, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.62f, 0.62f, 0.62f, 0.62f},
                    {1.05f, 1.05f, 1.0f, 1.0f},
                    {0.7f, 0.75f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.014f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 0.8f; walk.headStabilisation = 0.85f;
        walk.neckPitchAmpDeg = 0.8f; walk.headPitchAmpDeg = 0.4f;
        walk.tailAmpDeg = 7.0f; walk.tailLateralFraction = 0.5f;
        walk.earSecondaryDeg = 4.0f; walk.shoulderDipDeg = 0.8f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.5f, 0.36f, 0.76f);
        setLimbGait(trot, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.45f, 0.45f, 0.45f, 0.45f},
                    {1.15f, 1.15f, 1.0f, 1.0f},
                    {0.9f, 0.9f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.020f; trot.bodyBobFrequency = 2.0f;
        trot.bodyPitchAmpDeg = 1.8f; trot.headStabilisation = 0.85f;
        trot.neckPitchAmpDeg = 1.6f; trot.headPitchAmpDeg = 0.8f;
        trot.tailAmpDeg = 10.0f; trot.tailLateralFraction = 0.45f;
        trot.earSecondaryDeg = 5.0f; trot.shoulderDipDeg = 1.1f;
        trot.footLiftNorm = 0.10f;
        WildlifeGaitMode gallop = gaitMode(WildlifeGaitFamily::QuadrupedGallop,
                                           0.36f, 0.72f, 1.0f);
        setLimbGait(gallop, {kPi * 0.85f, 0.0f, 0.0f, 0.0f},
                    {0.32f, 0.32f, 0.45f, 0.45f},
                    {1.35f, 1.35f, 1.0f, 1.0f},
                    {1.2f, 1.2f, 1.0f, 1.0f});
        gallop.sidePhaseRad = kPi * 0.25f;
        gallop.bodyBobNorm = 0.055f; gallop.bodyBobFrequency = 1.0f;
        gallop.bodyPitchAmpDeg = 7.0f; gallop.bodyPitchBaseDeg = 1.0f;
        gallop.headStabilisation = 0.7f; gallop.neckPitchAmpDeg = 3.0f;
        gallop.headPitchAmpDeg = 1.5f; gallop.tailAmpDeg = 16.0f;
        gallop.tailLateralFraction = 0.35f; gallop.earSecondaryDeg = 8.0f;
        gallop.footLiftNorm = 0.14f;
        g.modes[0] = walk; g.modes[1] = trot; g.modes[2] = gallop;
        g.modeCount = 3u;
        g.bodyPitchLimitDeg = 20.0f; g.hipSwingLimitDeg = 55.0f;
        g.neckLimitDeg = 36.0f; g.tailBendLimitDeg = 26.0f;
    } else if (id == "red_fox") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         0.70f, 0.0f, 0.36f);
        setLimbGait(walk, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.62f, 0.62f, 0.62f, 0.62f},
                    {0.7f, 0.7f, 1.0f, 1.0f},
                    {0.55f, 0.6f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.009f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 0.7f; walk.headStabilisation = 0.85f;
        walk.tailAmpDeg = 10.0f; walk.tailLateralFraction = 0.6f;
        walk.earSecondaryDeg = 4.5f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.40f, 0.30f, 0.74f);
        setLimbGait(trot, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.46f, 0.46f, 0.45f, 0.45f},
                    {0.8f, 0.8f, 1.0f, 1.0f},
                    {0.7f, 0.7f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.014f; trot.bodyBobFrequency = 2.0f;
        trot.bodyPitchAmpDeg = 1.4f; trot.headStabilisation = 0.85f;
        trot.tailAmpDeg = 15.0f; trot.tailLateralFraction = 0.55f;
        trot.earSecondaryDeg = 5.5f; trot.footLiftNorm = 0.085f;
        WildlifeGaitMode gallop = gaitMode(WildlifeGaitFamily::QuadrupedGallop,
                                           0.30f, 0.68f, 1.0f);
        setLimbGait(gallop, {kPi * 0.8f, 0.0f, 0.0f, 0.0f},
                    {0.34f, 0.34f, 0.45f, 0.45f},
                    {0.95f, 0.95f, 1.0f, 1.0f},
                    {0.9f, 0.9f, 1.0f, 1.0f});
        gallop.sidePhaseRad = kPi * 0.2f;
        gallop.bodyBobNorm = 0.035f; gallop.bodyBobFrequency = 1.0f;
        gallop.bodyPitchAmpDeg = 5.0f; gallop.headStabilisation = 0.75f;
        gallop.tailAmpDeg = 20.0f; gallop.tailLateralFraction = 0.45f;
        gallop.earSecondaryDeg = 6.5f; gallop.footLiftNorm = 0.11f;
        g.modes[0] = walk; g.modes[1] = trot; g.modes[2] = gallop;
        g.modeCount = 3u;
        g.bodyPitchLimitDeg = 18.0f; g.hipSwingLimitDeg = 60.0f;
        g.neckLimitDeg = 36.0f; g.tailBendLimitDeg = 30.0f;
    } else if (id == "pheasant") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::BirdWalk,
                                         0.70f, 0.0f, 1.0f);
        setLimbGait(walk, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.55f, 0.62f, 0.62f, 0.62f},
                    {1.0f, 1.0f, 1.0f, 1.0f},
                    {0.55f, 1.0f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.010f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 0.7f; walk.bodyRollAmpDeg = 0.8f;
        walk.headStabilisation = 0.85f; walk.headPitchAmpDeg = 0.4f;
        walk.tailAmpDeg = 5.0f; walk.tailLateralFraction = 0.4f;
        walk.tailDelayRad = 0.45f; walk.footLiftNorm = 0.06f;
        WildlifeGaitMode flight = flightMode(0.32f, 38.0f, 2.0f, 12.0f,
                                             0.0f, 55.0f);
        flight.bodyPitchBaseDeg = -4.0f; flight.tailAmpDeg = 8.0f;
        flight.tailLateralFraction = 0.5f; flight.headStabilisation = 0.8f;
        g.modes[0] = walk; g.modes[1] = flight;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 16.0f; g.hipSwingLimitDeg = 55.0f;
        g.neckLimitDeg = 35.0f; g.tailBendLimitDeg = 22.0f;
        g.wingFlapLimitDeg = 65.0f;
    } else if (id == "mallard_duck") {
        WildlifeGaitMode waddle = gaitMode(WildlifeGaitFamily::DuckWaddle,
                                           0.80f, 0.0f, 1.0f);
        setLimbGait(waddle, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.62f, 0.62f, 0.62f, 0.62f},
                    {0.55f, 0.55f, 1.0f, 1.0f},
                    {0.35f, 0.35f, 1.0f, 1.0f});
        waddle.bodyRollAmpDeg = 9.0f; waddle.bodySwayLateralNorm = 0.035f;
        waddle.bodyBobNorm = 0.006f; waddle.bodyBobFrequency = 2.0f;
        waddle.bodyPitchAmpDeg = 0.5f; waddle.headStabilisation = 0.9f;
        waddle.neckPitchAmpDeg = 0.8f; waddle.headPitchAmpDeg = 0.3f;
        waddle.tailAmpDeg = 4.0f; waddle.footLiftNorm = 0.045f;
        waddle.footSwingPitchDeg = 8.0f;
        WildlifeGaitMode flight = flightMode(0.30f, 34.0f, 2.0f, 10.0f,
                                             0.0f, 55.0f);
        flight.bodyPitchBaseDeg = -2.0f; flight.tailAmpDeg = 6.0f;
        flight.headStabilisation = 0.88f;
        g.modes[0] = waddle; g.modes[1] = flight;
        g.modeCount = 2u;
        g.bodyRollLimitDeg = 16.0f; g.bodyPitchLimitDeg = 14.0f;
        g.hipSwingLimitDeg = 50.0f; g.neckLimitDeg = 34.0f;
        g.tailBendLimitDeg = 18.0f; g.wingFlapLimitDeg = 62.0f;
    } else if (id == "common_hawk") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::RaptorWalk,
                                         0.95f, 0.0f, 1.0f);
        setLimbGait(walk, {0.0f, 0.0f, 0.0f, 0.0f},
                    {0.55f, 0.62f, 0.62f, 0.62f},
                    {0.5f, 0.5f, 1.0f, 1.0f},
                    {0.45f, 0.45f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.008f; walk.bodyBobFrequency = 2.0f;
        walk.bodyPitchAmpDeg = 0.6f; walk.bodyRollAmpDeg = 0.0f;
        walk.headStabilisation = 0.9f; walk.headPitchAmpDeg = 0.3f;
        walk.tailAmpDeg = 4.0f; walk.tailLateralFraction = 0.3f;
        walk.footLiftNorm = 0.05f; walk.footSwingPitchDeg = 14.0f;
        WildlifeGaitMode flight = flightMode(0.34f, 48.0f, 1.8f, 15.0f,
                                             0.0f, 60.0f);
        flight.bodyPitchBaseDeg = -3.0f; flight.bodyRollAmpDeg = 4.0f;
        flight.tailAmpDeg = 10.0f; flight.tailLateralFraction = 0.8f;
        flight.headStabilisation = 0.85f;
        g.modes[0] = walk; g.modes[1] = flight;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 16.0f; g.hipSwingLimitDeg = 55.0f;
        g.neckLimitDeg = 34.0f; g.tailBendLimitDeg = 24.0f;
        g.wingFlapLimitDeg = 75.0f;
    } else if (id == "hedgehog") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::QuadrupedWalk,
                                         0.65f, 0.0f, 0.60f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.68f, 0.66f, 0.62f, 0.62f},
                    {0.35f, 0.35f, 1.0f, 1.0f},
                    {0.18f, 0.20f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.006f; walk.bodyBobFrequency = 2.0f;
        walk.bodyCrouchNorm = 0.015f; walk.bodyPitchAmpDeg = 0.5f;
        walk.headStabilisation = 0.55f; walk.headPitchAmpDeg = 0.3f;
        walk.tailAmpDeg = 2.0f; walk.earSecondaryDeg = 1.0f;
        walk.footLiftNorm = 0.03f;
        WildlifeGaitMode trot = gaitMode(WildlifeGaitFamily::QuadrupedTrot,
                                         0.38f, 0.50f, 1.0f);
        setLimbGait(trot, {0.0f, kPi, 0.0f, 0.0f},
                    {0.58f, 0.58f, 0.45f, 0.45f},
                    {0.42f, 0.42f, 1.0f, 1.0f},
                    {0.22f, 0.22f, 1.0f, 1.0f});
        trot.bodyBobNorm = 0.009f; trot.bodyBobFrequency = 2.0f;
        trot.bodyCrouchNorm = 0.015f; trot.bodyPitchAmpDeg = 0.8f;
        trot.headStabilisation = 0.55f; trot.tailAmpDeg = 3.0f;
        trot.earSecondaryDeg = 1.5f; trot.footLiftNorm = 0.035f;
        g.modes[0] = walk; g.modes[1] = trot;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 10.0f; g.bodyRollLimitDeg = 10.0f;
        g.hipSwingLimitDeg = 30.0f; g.neckLimitDeg = 22.0f;
        g.tailBendLimitDeg = 12.0f;
    } else if (id == "common_lizard") {
        WildlifeGaitMode walk = gaitMode(WildlifeGaitFamily::ReptileUndulation,
                                         0.65f, 0.0f, 0.55f);
        setLimbGait(walk, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.62f, 0.62f, 0.62f, 0.62f},
                    {0.75f, 0.75f, 1.0f, 1.0f},
                    {0.5f, 0.5f, 1.0f, 1.0f});
        walk.bodyBobNorm = 0.006f; walk.bodyBobFrequency = 2.0f;
        walk.undulationAmpNorm = 0.035f; walk.undulationYawDeg = 7.0f;
        walk.undulationPhaseLagRad = 0.9f;
        walk.headStabilisation = 0.85f; walk.neckPitchAmpDeg = 0.8f;
        walk.headPitchAmpDeg = 0.4f; walk.headYawAmpDeg = 0.5f;
        walk.tailAmpDeg = 22.0f; walk.tailLateralFraction = 1.0f;
        walk.tailDelayRad = 0.7f; walk.tailDamping = 0.15f;
        walk.footLiftNorm = 0.05f;
        WildlifeGaitMode fast = gaitMode(WildlifeGaitFamily::ReptileUndulation,
                                         0.38f, 0.50f, 1.0f);
        setLimbGait(fast, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.5f, 0.5f, 0.62f, 0.62f},
                    {0.95f, 0.95f, 1.0f, 1.0f},
                    {0.65f, 0.65f, 1.0f, 1.0f});
        fast.bodyBobNorm = 0.010f; fast.bodyBobFrequency = 2.0f;
        fast.undulationAmpNorm = 0.05f; fast.undulationYawDeg = 10.0f;
        fast.undulationPhaseLagRad = 0.95f;
        fast.headStabilisation = 0.9f; fast.tailAmpDeg = 28.0f;
        fast.tailLateralFraction = 1.0f; fast.tailDelayRad = 0.8f;
        fast.tailDamping = 0.15f; fast.footLiftNorm = 0.065f;
        g.modes[0] = walk; g.modes[1] = fast;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 12.0f; g.hipSwingLimitDeg = 60.0f;
        g.neckLimitDeg = 30.0f; g.headYawLimitDeg = 28.0f;
        g.tailBendLimitDeg = 34.0f;
    } else if (id == "common_frog") {
        WildlifeGaitMode crouch = gaitMode(WildlifeGaitFamily::FrogHop,
                                           0.90f, 0.0f, 0.34f);
        setLimbGait(crouch, {0.0f, kPi * 0.5f, 0.0f, 0.0f},
                    {0.65f, 0.65f, 0.62f, 0.62f},
                    {0.35f, 0.40f, 1.0f, 1.0f},
                    {0.25f, 0.45f, 1.0f, 1.0f});
        crouch.bodyCrouchNorm = 0.05f; crouch.bodyBobNorm = 0.008f;
        crouch.bodyBobFrequency = 2.0f; crouch.bodyPitchAmpDeg = 0.8f;
        crouch.headStabilisation = 0.4f; crouch.footLiftNorm = 0.04f;
        WildlifeGaitMode hop = gaitMode(WildlifeGaitFamily::FrogHop,
                                        0.48f, 0.28f, 1.0f);
        hop.limbPhaseRad = {{kPi, 0.0f, 0.0f, 0.0f}};
        hop.sidePhaseRad = 0.12f;
        hop.stanceFraction = {{0.25f, 0.32f, 0.62f, 0.62f}};
        hop.strideScale = {{0.75f, 1.2f, 1.0f, 1.0f}};
        hop.liftScale = {{0.7f, 1.3f, 1.0f, 1.0f}};
        hop.footLiftNorm = 0.10f; hop.footSwingPitchDeg = 18.0f;
        hop.bodyBobNorm = 0.07f; hop.bodyBobFrequency = 1.0f;
        hop.bodyPitchAmpDeg = 7.0f; hop.bodyCrouchNorm = 0.02f;
        hop.bodyCrouchPulseNorm = 0.06f;
        hop.headStabilisation = 0.55f; hop.headPitchAmpDeg = 1.5f;
        hop.neckPitchAmpDeg = 1.5f;
        g.modes[0] = crouch; g.modes[1] = hop;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 20.0f; g.hipSwingLimitDeg = 75.0f;
        g.kneeMinInteriorDeg = 10.0f; g.neckLimitDeg = 30.0f;
        g.tailBendLimitDeg = 16.0f;
    } else if (id == "bumblebee") {
        WildlifeGaitMode tripod = gaitMode(WildlifeGaitFamily::InsectTripod,
                                           0.28f, 0.0f, 1.0f);
        setLimbGait(tripod, {0.0f, kPi, 0.0f, 0.0f},
                    {0.50f, 0.50f, 0.50f, 0.50f},
                    {1.0f, 0.9f, 0.85f, 1.0f},
                    {0.5f, 0.5f, 0.5f, 1.0f});
        tripod.bodyBobNorm = 0.004f; tripod.bodyBobFrequency = 2.0f;
        tripod.bodyCrouchNorm = 0.01f; tripod.bodyPitchAmpDeg = 0.5f;
        tripod.headStabilisation = 0.8f; tripod.antennaSecondaryDeg = 4.0f;
        tripod.abdomenSecondaryDeg = 2.0f; tripod.footLiftNorm = 0.05f;
        WildlifeGaitMode flight = flightMode(0.20f, 42.0f, 4.0f, 0.0f,
                                             0.0f, 0.0f);
        flight.wingPairPhaseRad = {{0.0f, kPi * 0.5f}};
        flight.wingPairAmplitudeScale = {{1.0f, 0.85f}};
        flight.bodyPitchAmpDeg = 1.5f; flight.headStabilisation = 0.9f;
        flight.antennaSecondaryDeg = 6.0f; flight.abdomenSecondaryDeg = 3.0f;
        g.modes[0] = tripod; g.modes[1] = flight;
        g.modeCount = 2u;
        g.bodyPitchLimitDeg = 12.0f; g.bodyRollLimitDeg = 12.0f;
        g.hipSwingLimitDeg = 60.0f; g.tailBendLimitDeg = 10.0f;
        g.wingFlapLimitDeg = 70.0f; g.antennaLimitDeg = 20.0f;
    } else {
        g = defaultGaitProfile();
    }
    g.sanitize();
    return g;
}

std::vector<WildlifeSpeciesAnatomy> buildCatalogue() {
    std::vector<WildlifeSpeciesAnatomy> list;
    list.reserve(13);
    list.push_back(makeRedDeer());
    list.push_back(makeRoeDeer());
    list.push_back(makeWildBoar());
    list.push_back(makeEuropeanHare());
    list.push_back(makeGrayWolf());
    list.push_back(makeRedFox());
    list.push_back(makePheasant());
    list.push_back(makeMallardDuck());
    list.push_back(makeCommonHawk());
    list.push_back(makeHedgehog());
    list.push_back(makeCommonLizard());
    list.push_back(makeCommonFrog());
    list.push_back(makeBumblebee());
    for (WildlifeSpeciesAnatomy& a : list) {
        a.gait = makeGaitForSpecies(a.id);
        a.sanitize();
    }
    return list;
}

} // namespace

const std::vector<WildlifeSpeciesAnatomy>& defaultWildlifeSpeciesAnatomies() {
    static const std::vector<WildlifeSpeciesAnatomy> catalogue =
        buildCatalogue();
    return catalogue;
}

const WildlifeSpeciesAnatomy* defaultWildlifeSpeciesAnatomyById(
    const char* id) {
    if (!id || !*id) return nullptr;
    const std::string key(id);
    const auto& catalogue = defaultWildlifeSpeciesAnatomies();
    for (const WildlifeSpeciesAnatomy& a : catalogue)
        if (a.id == key) return &a;
    return nullptr;
}

void applyWildlifeProfileAnatomyFlags(WildlifeSpeciesAnatomy& anatomy,
                                      const WildlifeSpeciesProfile& profile) {
    if (!profile.hasEars) {
        anatomy.ears.enabled = false;
    } else if (!anatomy.ears.enabled) {
        setEarsGeneric(anatomy.ears);
    }
    if (!profile.hasTail) {
        anatomy.tail.enabled = false;
    } else if (!anatomy.tail.enabled) {
        setTailGeneric(anatomy.tail);
    }
    if (!profile.hasAntlers) {
        anatomy.antlers.enabled = false;
    } else if (!anatomy.antlers.enabled) {
        setAntlersGeneric(anatomy.antlers);
    }
    if (!profile.hasHorns) {
        anatomy.horns.enabled = false;
    } else if (!anatomy.horns.enabled) {
        setHornsGeneric(anatomy.horns);
    }
    if (!profile.hasWings) {
        anatomy.wingPairCount = 0u;
    } else if (anatomy.wingPairCount == 0u) {
        anatomy.wings[0] = makeGenericWing();
        anatomy.wingPairCount = 1u;
    }
    anatomy.sanitize();
}

WildlifeSpeciesAnatomy resolveWildlifeSpeciesAnatomy(
    const WildlifeSpeciesProfile& profile,
    const WildlifeSpeciesAnatomy* anatomyOverride) {
    WildlifeSpeciesAnatomy anatomy;
    if (anatomyOverride) {
        anatomy = *anatomyOverride;
        if (anatomy.id.empty()) anatomy.id = profile.id;
    } else if (const WildlifeSpeciesAnatomy* found =
                   defaultWildlifeSpeciesAnatomyById(profile.id.c_str())) {
        anatomy = *found;
    } else {
        anatomy = makeFallbackAnatomy(profile);
    }
    applyWildlifeProfileAnatomyFlags(anatomy, profile);
    if (anatomy.id.empty()) anatomy.id = profile.id;
    anatomy.sanitize();
    return anatomy;
}
