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
    for (WildlifeSpeciesAnatomy& a : list) a.sanitize();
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
