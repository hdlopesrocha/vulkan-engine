// Task 03 deep cranial anatomical validation contract: region-by-region
// relationships, morphology/profile robustness, CSG capacity boundaries,
// packed GPU metadata, BVH conservativeness and numerical stability.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterCraniofacialGeometry.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;
int gVariantFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << what << "\n";
    }
}

bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

struct VariantResult {
    bool ok = true;
    std::string name;
};

void checkVariant(const std::string& name, CharacterAnatomyProfile p) {
    p.sanitize();
    CharacterSkeleton sk(p.skeletal, p.proportions.height);
    const CharacterSkullFrame f = CharacterSkullFrame::derive(sk, p);
    const auto prims = CharacterCraniofacialGeometry::build(sk, p);
    CharacterSdfModel m;
    m.build(prims, p.morphology.effectiveSurfaceBlendScale());
    const uint64_t mask = anatomicalLayerBit(AnatomicalLayer::Bone);
    const float base = std::clamp(p.proportions.height, 1.35f, 2.15f) / 1.75f;
    const glm::vec3 c = f.center;
    const glm::vec3 nas = f.nasalApertureCenter;
    const float W = f.neurocranium.x, H = f.neurocranium.y, L = f.neurocranium.z;
    const float faceX = std::clamp(0.96f * p.skeletal.cranialWidthScale +
                                       0.04f * p.skeletal.facialWidthScale,
                                   0.80f, 1.20f);
    const float fxb = base * faceX;
    const glm::vec3 vaultC = c + glm::vec3(0.0f, 0.006f * base, -0.008f * base);
    const float robust = std::clamp(p.skeletal.robusticity, 0.8f, 1.2f);
    const float robustScale = 0.96f + 0.04f * robust;
    const glm::vec3 vaultR(0.500f * W * robustScale, 0.455f * H,
                           0.500f * L * robustScale);
    const auto at = [&](const glm::vec3& q) { return m.evaluate(q, mask); };
    auto vcheck = [&](bool cond, const std::string& what) {
        ++gChecks;
        if (!cond) {
            ++gFailures;
            ++gVariantFailures;
            if (gFailures <= 120)
                std::cout << "FAIL[" << name << "]: " << what << "\n";
        }
    };
    vcheck(m.valid() && m.primitiveCount() == prims.size(),
           "SDF model valid and primitives packed");
    vcheck(m.truncatedCsgCutCount() == 0u &&
               m.csgCutCapacityPerDomain() == 32u,
           "CSG cap 32 and zero truncated cuts");
    bool finite = true;
    int subCount = 0;
    for (const auto& pr : prims) {
        if (!finiteVec(pr.center) || !finiteVec(pr.radii) ||
            !std::isfinite(pr.rotation.w) || !std::isfinite(pr.blendRadius))
            finite = false;
        if (pr.subtractive) ++subCount;
    }
    vcheck(finite, "all primitives finite");
    vcheck(subCount == 35, "35 subtractive cuts emitted");
    vcheck(prims.size() == 183, "183 skull primitives");

    // Vault / cranial cavity.
    vcheck(at(vaultC) > 0.002f, "cranial cavity centre open");
    for (const auto& d : {glm::vec3(0.55f, 0.62f, 0.56f),
                          glm::vec3(-0.55f, 0.62f, -0.56f),
                          glm::vec3(0.55f, 0.35f, -0.75f),
                          glm::vec3(-0.55f, 0.35f, 0.75f)}) {
        const glm::vec3 dd = glm::normalize(d);
        bool hasShell = false;
        for (float r = 0.50f; r <= 1.05f; r += 0.02f)
            if (at(vaultC + dd * vaultR * r) < -0.0003f) hasShell = true;
        vcheck(at(vaultC + dd * vaultR * 0.40f) > 0.001f,
               "vault cavity interior air");
        vcheck(hasShell, "vault shell solid along radial span");
        vcheck(at(vaultC + dd * vaultR * 1.40f) > 0.0005f,
               "vault exterior air");
    }
    // Orbits.
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const glm::vec3 oc = s > 0 ? f.orbitCenterLeft : f.orbitCenterRight;
        const glm::vec3 cav = oc + glm::vec3(sx * 0.0020f * base,
                                             -0.0010f * base,
                                             -0.0120f * base);
        const glm::vec3 roof(oc.x, oc.y + 0.018f * base,
                             oc.z - 0.006f * base);
        const glm::vec3 floorP(oc.x, oc.y - 0.028f * base,
                               oc.z - 0.006f * base);
        const glm::vec3 med(oc.x - sx * 0.016f * base, oc.y,
                            oc.z - 0.010f * base);
        const glm::vec3 lat(oc.x + sx * 0.020f * base, oc.y,
                            oc.z - 0.010f * base);
        const glm::vec3 deep = oc + glm::vec3(sx * 0.0020f * base,
                                              -0.0010f * base,
                                              -0.0260f * base);
        vcheck(at(cav) > 0.004f, "orbital cavity open");
        vcheck(at(roof) < -0.0005f, "orbital roof solid");
        vcheck(at(floorP) < -0.0005f, "orbital floor solid");
        vcheck(at(deep) > 0.002f, "orbital posterior depth open");
        (void)med; (void)lat;
        auto wallHit = [&](const glm::vec3& d, float maxD) {
            const glm::vec3 dir = glm::normalize(d);
            for (float t = 0.0005f; t <= maxD; t += 0.0005f)
                if (at(cav + dir * t) < -0.0003f) return true;
            return false;
        };
        vcheck(wallHit(glm::vec3(-sx, 0, 0), 0.045f * base),
               "orbital medial wall hit from cavity");
        vcheck(wallHit(glm::vec3(sx, 0, 0), 0.045f * base),
               "orbital lateral wall hit from cavity");
        vcheck(wallHit(glm::vec3(0, 1, 0), 0.045f * base),
               "orbital roof hit from cavity");
        vcheck(wallHit(glm::vec3(0, -1, 0), 0.045f * base),
               "orbital floor hit from cavity");
    }
    // Nasal cavity/palate.
    vcheck(at(glm::vec3(0.0f, nas.y - 0.0010f * base,
                        nas.z - 0.0060f * base)) > 0.003f,
           "piriform aperture open");
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        vcheck(at(glm::vec3(sx * 0.0066f * fxb, nas.y + 0.0040f * base,
                            nas.z - 0.0340f * base)) > 0.0012f,
               "nasal passage open");
        vcheck(at(glm::vec3(sx * 0.0082f * fxb, nas.y - 0.0050f * base,
                            nas.z - 0.0360f * base)) < -0.0002f,
               "nasal concha present");
        const float asymF = 1.0f + sx * p.skeletal.asymmetry * 0.018f;
        vcheck(at(glm::vec3(sx * 0.0590f * asymF * fxb,
                            f.orbitCenterLeft.y - 0.0125f * base,
                            f.orbitCenterLeft.z - 0.0360f * base)) < -0.00003f,
               "zygomatic arch anterior solid");
        vcheck(at(glm::vec3(sx * 0.0625f * asymF * fxb,
                            f.orbitCenterLeft.y - 0.0120f * base,
                            f.orbitCenterLeft.z - 0.0550f * base)) < -0.00003f,
               "zygomatic arch middle solid");
        vcheck(at(glm::vec3(sx * 0.0600f * asymF * fxb,
                            f.orbitCenterLeft.y - 0.0110f * base,
                            f.orbitCenterLeft.z - 0.0730f * base)) < -0.00003f,
               "zygomatic arch posterior solid");
        vcheck(at(glm::vec3(sx * 0.0650f * asymF * fxb,
                            f.orbitCenterLeft.y + 0.0040f * base,
                            f.orbitCenterLeft.z - 0.0400f * base)) > 0.0015f,
               "temporal fossa open");
        vcheck(at(glm::vec3(sx * 0.0152f * base, c.y - 0.0895f * base,
                            nas.z - 0.0830f * base)) < -0.0005f,
               "occipital condyle solid");
        vcheck(at(glm::vec3(sx * 0.0152f * base, c.y - 0.0995f * base,
                            nas.z - 0.0830f * base)) > 0.0005f,
               "occipital condyle clears C1 region");
    }
    vcheck(at(glm::vec3(0.0f, nas.y + 0.0050f * base,
                        nas.z - 0.0390f * base)) < -0.0002f,
           "nasal septum present");
    vcheck(at(glm::vec3(0.0f, nas.y - 0.0145f * base,
                        nas.z - 0.0520f * base)) < -0.0005f,
           "hard palate solid");
    vcheck(at(glm::vec3(0.0066f * fxb, nas.y - 0.0100f * base,
                        nas.z - 0.0520f * base)) > 0.0005f,
           "nasal floor air");
    vcheck(at(glm::vec3(0.0f, nas.y - 0.0200f * base,
                        nas.z - 0.0520f * base)) > 0.0005f,
           "oral clearance below palate");
    const glm::vec3 fm(0.0f, c.y - 0.0690f * base, nas.z - 0.0890f * base);
    vcheck(at(fm) > 0.003f, "foramen magnum open");
    vcheck(at(fm + glm::vec3(0.0f, -0.012f * base, 0.0f)) > 0.002f &&
               at(fm + glm::vec3(0.0f, 0.012f * base, 0.0f)) > 0.002f,
           "foramen magnum open through base thickness");
    // Mandible/TMJ.
    const glm::vec3 chin(f.chin.x, f.chin.y + 0.004f * base,
                         f.chin.z - 0.004f * base);
    vcheck(at(chin) < -0.0005f, "mandibular chin solid");
    vcheck(at(glm::vec3(0.0445f * fxb, f.chin.y + 0.041f * base,
                        f.chin.z - 0.070f * base)) < -0.0005f,
           "mandibular ramus solid");
    vcheck(at(glm::vec3(0.0430f * fxb, f.mandiblePivot.y - 0.004f * base,
                        f.mandiblePivot.z + 0.0005f * base)) < -0.0005f,
           "mandibular condyle solid");
    vcheck(at(glm::vec3(0.0405f * fxb, f.chin.y + 0.077f * base,
                        f.chin.z - 0.030f * base)) < -0.0005f,
           "mandibular coronoid solid");
    vcheck(at(glm::vec3(0.0425f * fxb, f.chin.y + 0.064f * base,
                        f.chin.z - 0.040f * base)) > 0.0003f,
           "mandibular notch open");
    vcheck(at(glm::vec3(0.0240f * fxb, f.chin.y + 0.015f * base,
                        f.chin.z - 0.026f * base)) > 0.0003f,
           "mental foramen open");
    vcheck(at(glm::vec3(0.0405f * fxb, f.chin.y + 0.044f * base,
                        f.chin.z - 0.078f * base)) > 0.0003f,
           "mandibular foramen open");
    vcheck(at(glm::vec3(0.0425f * fxb, f.mandiblePivot.y + 0.0028f * base,
                        f.mandiblePivot.z + 0.0005f * base)) > 0.0001f,
           "TMJ gap open");
    // Hyoid separation.
    const glm::vec3 hy = glm::vec3(sk.restWorld()[
        static_cast<size_t>(CharacterBoneId::Hyoid)][3]);
    vcheck(at(hy) < -0.0002f, "hyoid body solid");
    // Full skeletal model: C1 clearance at craniovertebral junction.
    const auto skel = CharacterSkeletalGeometry::build(sk, p);
    CharacterSdfModel skm;
    skm.build(skel, p.morphology.effectiveSurfaceBlendScale());
    const glm::vec3 gap(0.0130f * base,
                        c.y - 0.09675f * base,
                        nas.z - 0.0830f * base);
    vcheck(at(gap) > 0.00005f,
           "skull-only C1 gap point positive");
    // Scan from occipital condyle centre downward through the craniovertebral
    // joint: require an air band separating skull condyle from C1 in the full
    // skeleton model (not just a single fixed point).
    float maxGapAir = -1.0f;
    for (int i = 0; i <= 160; ++i) {
        const float y = c.y - 0.0850f * base - 0.00025f * float(i);
        const float d = skm.evaluate(
            {0.0130f * base, y, nas.z - 0.0830f * base}, mask);
        if (std::isfinite(d)) maxGapAir = std::max(maxGapAir, d);
    }
    vcheck(maxGapAir > 0.00005f,
           "skull/C1 air gap positive in full skeleton");
}

}  // namespace

int main() {
    // ── Neutral region/relationship probes ──────────────────────────────
    checkVariant("neutral", CharacterAnatomyProfile::defaultHuman());

    // ── Morphology/profile matrix ────────────────────────────────────────
    struct Spec { const char* name; void (*mutate)(CharacterAnatomyProfile&); };
    const Spec specs[] = {
        {"male", [](CharacterAnatomyProfile& p) {
             p.applySkeletalPreset(SkeletalProfilePreset::Male); }},
        {"female", [](CharacterAnatomyProfile& p) {
             p.applySkeletalPreset(SkeletalProfilePreset::Female); }},
        {"narrowCranial", [](CharacterAnatomyProfile& p) {
             p.skeletal.cranialWidthScale = 0.88f;
             p.skeletal.facialWidthScale = 0.88f; }},
        {"broadCranial", [](CharacterAnatomyProfile& p) {
             p.skeletal.cranialWidthScale = 1.12f;
             p.skeletal.facialWidthScale = 1.12f; }},
        {"highVault", [](CharacterAnatomyProfile& p) {
             p.skeletal.cranialHeightScale = 1.12f;
             p.skeletal.cranialLengthScale = 1.12f; }},
        {"lowVault", [](CharacterAnatomyProfile& p) {
             p.skeletal.cranialHeightScale = 0.88f;
             p.skeletal.cranialLengthScale = 0.88f; }},
        {"prominentBrow", [](CharacterAnatomyProfile& p) {
             p.skeletal.browRidgeScale = 1.35f;
             p.skeletal.foreheadSlopeDeg = 26.0f; }},
        {"reducedBrow", [](CharacterAnatomyProfile& p) {
             p.skeletal.browRidgeScale = 0.65f;
             p.skeletal.foreheadSlopeDeg = 4.0f; }},
        {"prominentChin", [](CharacterAnatomyProfile& p) {
             p.skeletal.chinProjectionScale = 1.25f; }},
        {"reducedChin", [](CharacterAnatomyProfile& p) {
             p.skeletal.chinProjectionScale = 0.75f; }},
        {"asymmetryPos", [](CharacterAnatomyProfile& p) {
             p.skeletal.asymmetry = 1.0f; }},
        {"asymmetryNeg", [](CharacterAnatomyProfile& p) {
             p.skeletal.asymmetry = -1.0f; }},
        {"shortStature", [](CharacterAnatomyProfile& p) {
             p.proportions.height = 1.50f; }},
        {"tallStature", [](CharacterAnatomyProfile& p) {
             p.proportions.height = 2.00f; }},
    };
    for (const auto& spec : specs) {
        CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        spec.mutate(p);
        checkVariant(spec.name, p);
    }

    // ── CSG 32/33-cut boundary and packed metadata ──────────────────────
    {
        const CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        CharacterSkeleton sk(p.skeletal, p.proportions.height);
        const auto prims = CharacterCraniofacialGeometry::build(sk, p);
        std::map<std::tuple<uint32_t, uint32_t, uint32_t>, int> cuts;
        for (const auto& pr : prims)
            if (pr.subtractive)
                ++cuts[{uint32_t(pr.layer), uint32_t(pr.style),
                        pr.surfaceGroup}];
        check(cuts.size() == 2u, "subtractive cuts span two domains");
        check(cuts.size() == 2u &&
                  cuts[{uint32_t(AnatomicalLayer::Bone),
                        uint32_t(CharacterMaterialStyle::Bone),
                        CharacterSurfaceGroupId::kSkullBone}] == 31,
              "kSkullBone carries 31 cuts");
        check(cuts.size() == 2u &&
                  cuts[{uint32_t(AnatomicalLayer::Bone),
                        uint32_t(CharacterMaterialStyle::Bone),
                        CharacterSurfaceGroupId::bone(
                            static_cast<uint32_t>(
                                CharacterBoneId::Mandible))}] == 4,
              "mandible carries 4 cuts");

        auto makeSphere = [](const glm::vec3& c, float r) {
            CharacterPrimitive pr;
            pr.kind = CharacterPrimitiveKind::Ellipsoid;
            pr.center = c;
            pr.radii = glm::vec3(r);
            pr.rotation = glm::quat(1, 0, 0, 0);
            pr.bone = CharacterBoneId::Skull;
            pr.style = CharacterMaterialStyle::Bone;
            pr.layer = AnatomicalLayer::Bone;
            pr.region = CharacterRegion::Head;
            pr.surfaceGroup = CharacterSurfaceGroupId::kSkullBone;
            pr.blendRadius = 0.0015f;
            return pr;
        };
        std::vector<CharacterPrimitive> addCuts;
        for (int i = 0; i < 33; ++i) {
            auto cut = makeSphere({0.0f, 1.56f + 0.001f * i, 0.0f}, 0.0005f);
            cut.subtractive = true;
            cut.surfaceGroup = CharacterSurfaceGroupId::kSkullBone;
            addCuts.push_back(cut);
        }
        for (int total : {32, 33}) {
            std::vector<CharacterPrimitive> pieces;
            auto baseP = makeSphere({0.0f, 1.60f, 0.0f}, 0.02f);
            pieces.push_back(baseP);
            for (int i = 0; i < total; ++i) pieces.push_back(addCuts[i]);
            CharacterSdfModel cm;
            cm.build(pieces);
            check(cm.csgCutCapacityPerDomain() == 32u,
                  "domain cap remains 32");
            check(cm.truncatedCsgCutCount() ==
                      static_cast<uint32_t>(total > 32 ? total - 32 : 0),
                  total == 32 ? "32-cut domain reports zero truncation"
                              : "33-cut domain reports one truncated cut");
            std::vector<glm::vec4> words;
            CharacterSdfPackedField field;
            cm.packGpuWords(words, field);
            check(field.valid && field.groupCount == 1u,
                  "packed field valid for cut-boundary domain");
            if (field.groupCount == 1u) {
                const uint32_t packed = static_cast<uint32_t>(
                    words[field.groupOffset + 3u].w + 0.5f);
                const uint32_t cutStart = packed >> 8u;
                const uint32_t cutCount = packed & 0xffu;
                check(cutCount == static_cast<uint32_t>(std::min(total, 32)),
                      "packed cutCount matches capacity");
                check(cutStart + cutCount <= field.primitiveCount,
                      "packed cut range in range");
            }
        }
    }

    // ── Packed CPU/GPU metadata and bound checks for neutral skull ──────
    {
        const CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        CharacterSkeleton sk(p.skeletal, p.proportions.height);
        const auto prims = CharacterCraniofacialGeometry::build(sk, p);
        CharacterSdfModel m;
        m.build(prims, p.morphology.effectiveSurfaceBlendScale());
        std::vector<glm::vec4> words;
        CharacterSdfPackedField field;
        m.packGpuWords(words, field);
        check(field.valid && field.primitiveCount == prims.size(),
              "neutral packed field valid");
        bool cutMetaOk = true;
        int cutDomains = 0;
        int totalPackedCuts = 0;
        for (uint32_t g = 0; g < field.groupCount; ++g) {
            const glm::vec4 meta = words[field.groupOffset + g * 4u + 3u];
            const uint32_t style = static_cast<uint32_t>(
                words[field.groupOffset + g * 4u].x + 0.5f);
            const uint32_t surfaceGroup = static_cast<uint32_t>(meta.z + 0.5f);
            (void)style;
            const uint32_t packed = static_cast<uint32_t>(meta.w + 0.5f);
            const uint32_t cutStart = packed >> 8u;
            const uint32_t cutCount = packed & 0xffu;
            if (cutCount > 0u) {
                ++cutDomains;
                totalPackedCuts += static_cast<int>(cutCount);
                if (cutCount > 32u ||
                    cutStart + cutCount > field.primitiveCount ||
                    cutStart < field.primitiveOffset)
                    cutMetaOk = false;
            }
            if (surfaceGroup == CharacterSurfaceGroupId::kSkullBone &&
                cutCount != 31u)
                cutMetaOk = false;
        }
        check(cutMetaOk, "packed cut metadata valid for every domain");
        check(cutDomains == 2 && totalPackedCuts == 35,
              "packed cuts cover main 31 + mandible 4");
        const uint64_t mask = anatomicalLayerBit(AnatomicalLayer::Bone);
        // BVH conservative bounds: every primitive bounds inside model bounds.
        bool bvhContains = true;
        for (const auto& pr : prims) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(pr, a, b);
            if (glm::any(glm::lessThan(a, m.boundsMin())) ||
                glm::any(glm::greaterThan(b, m.boundsMax())))
                bvhContains = false;
        }
        check(bvhContains, "model bounds contain all skull primitive bounds");
        // Parity around thin walls/cavities/sutures.
        const auto f = CharacterSkullFrame::derive(sk, p);
        std::vector<glm::vec3> probes;
        for (int s = -1; s <= 1; s += 2)
            for (int i = 0; i < 12; ++i) {
                const float u = float(i) / 11.0f;
                const glm::vec3 oc = s > 0 ? f.orbitCenterLeft
                                           : f.orbitCenterRight;
                probes.push_back(oc + glm::vec3(
                    float(s) * (0.004f + 0.012f * u),
                    -0.012f + 0.024f * u, 0.012f - 0.036f * u));
            }
        for (int i = 0; i < 32; ++i) {
            const float u = float(i) / 31.0f;
            probes.push_back(glm::vec3(-0.07f + 0.14f * u,
                                       f.center.y - 0.12f + 0.18f * u,
                                       f.center.z - 0.12f + 0.204f * u));
        }
        float maxParity = 0.0f;
        for (const auto& q : probes) {
            const float direct = m.evaluate(q, mask);
            const float packed =
                CharacterSdfModel::evaluatePackedWords(words, field, q, mask);
            if (!std::isfinite(direct) || !std::isfinite(packed))
                maxParity = 1.0e9f;
            else
                maxParity = std::max(maxParity, std::abs(direct - packed));
        }
        check(maxParity <= 1.0e-4f,
              "packed CPU/GPU representation parity <= 1e-4");
        // Normal stability and finiteness near walls/sutures.
        bool normalsOk = true;
        for (int i = 0; i < 64; ++i) {
            const float u = float(i) / 63.0f;
            const glm::vec3 q(-0.07f + 0.14f * u,
                              f.center.y - 0.08f + 0.12f * u,
                              f.center.z - 0.08f + 0.16f * u);
            glm::vec3 n(0.0f);
            if (!m.evaluateNormal(q, n, mask, 0.0005f) || !finiteVec(n) ||
                std::abs(glm::length(n) - 1.0f) > 1.0e-2f)
                normalsOk = false;
        }
        check(normalsOk, "normals finite/unit over cranial volume");
        // Sampled Lipschitz over cranial grid.
        float maxSlope = 0.0f;
        const float step = 0.006f;
        for (int ix = 0; ix <= 12; ++ix)
            for (int iy = 0; iy <= 18; ++iy)
                for (int iz = 0; iz <= 16; ++iz) {
                    const glm::vec3 q(-0.084f + 0.014f * ix,
                                      f.center.y - 0.14f + 0.014f * iy,
                                      f.center.z - 0.11f + 0.014f * iz);
                    const float d0 = m.evaluate(q, mask);
                    if (!std::isfinite(d0)) { maxSlope = 1e9f; continue; }
                    for (const auto& dq :
                         {glm::vec3(step, 0, 0), glm::vec3(0, step, 0),
                          glm::vec3(0, 0, step)}) {
                        const float d1 = m.evaluate(q + dq, mask);
                        if (!std::isfinite(d1)) maxSlope = 1e9f;
                        else maxSlope = std::max(maxSlope,
                            std::abs(d1 - d0) / step);
                    }
                }
        check(maxSlope <= 1.25f, "sampled Lipschitz slope <= 1.25");
    }

    std::cout << "human_skull_deep_validation_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
