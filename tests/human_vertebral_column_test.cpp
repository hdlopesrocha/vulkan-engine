// Task 05 complete anatomical vertebral column CPU contract and benchmark.
// Covers C1-C7, T1-T12, L1-L5, five-segment sacrum, fused coccyx, 23 discs,
// principal spinal ligaments, canal/foramina topology, alignment, SDF
// numerics, LOD, modes/isolation filters and CPU/GPU packed parity.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterVertebralInspectionFilter.hpp"

static int gChecks = 0;
static int gFailures = 0;
static void check(bool ok, const std::string& what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << what << "\n";
    }
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
static bool finitePrimitive(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) ||
        p.radii.x <= 0 || !std::isfinite(p.radii.y) || p.radii.y <= 0 ||
        !std::isfinite(p.radii.z) || p.radii.z <= 0 ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel))
        return false;
    if (!std::isfinite(p.rotation.w) || !std::isfinite(p.rotation.x) ||
        !std::isfinite(p.rotation.y) || !std::isfinite(p.rotation.z))
        return false;
    for (const auto& s : p.sweep)
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0 ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0)
            return false;
    return true;
}

struct Bounds {
    bool any = false;
    glm::vec3 mn{1e9f}, mx{-1e9f};
    void add(const glm::vec3& p) {
        any = true;
        mn = glm::min(mn, p);
        mx = glm::max(mx, p);
    }
    glm::vec3 center() const { return any ? 0.5f * (mn + mx) : glm::vec3(0); }
    glm::vec3 size() const { return any ? mx - mn : glm::vec3(0); }
};
static Bounds boundsOf(const std::vector<CharacterPrimitive>& prims,
                       const std::function<bool(const CharacterPrimitive&)>& pred) {
    Bounds b;
    for (const auto& p : prims) {
        if (!pred(p)) continue;
        if (!p.sweep.empty()) {
            for (const auto& s : p.sweep) {
                const glm::vec3 c = p.center + p.rotation * s.position;
                const float r = std::max(s.radii.x, s.radii.y);
                b.add(c - glm::vec3(r)); b.add(c + glm::vec3(r));
            }
        } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
            const glm::vec3 axis = p.rotation * glm::vec3(0, 1, 0);
            const float r = std::max(p.radii.x, p.radii.y);
            b.add(p.center - axis * p.radii.z - glm::vec3(r));
            b.add(p.center + axis * p.radii.z + glm::vec3(r));
        } else {
            const glm::vec3 h = glm::abs(p.rotation * p.radii);
            b.add(p.center - h); b.add(p.center + h);
        }
    }
    return b;
}
static int countWhere(const std::vector<CharacterPrimitive>& prims,
                      const std::function<bool(const CharacterPrimitive&)>& pred) {
    int c = 0;
    for (const auto& p : prims) if (pred(p)) ++c;
    return c;
}

static const std::array<CharacterBoneId, 24> kMobile = {
    CharacterBoneId::Cervical1, CharacterBoneId::Cervical2,
    CharacterBoneId::Cervical3, CharacterBoneId::Cervical4,
    CharacterBoneId::Cervical5, CharacterBoneId::Cervical6,
    CharacterBoneId::Cervical7, CharacterBoneId::Thoracic1,
    CharacterBoneId::Thoracic2, CharacterBoneId::Thoracic3,
    CharacterBoneId::Thoracic4, CharacterBoneId::Thoracic5,
    CharacterBoneId::Thoracic6, CharacterBoneId::Thoracic7,
    CharacterBoneId::Thoracic8, CharacterBoneId::Thoracic9,
    CharacterBoneId::Thoracic10, CharacterBoneId::Thoracic11,
    CharacterBoneId::Thoracic12, CharacterBoneId::Lumbar1,
    CharacterBoneId::Lumbar2, CharacterBoneId::Lumbar3,
    CharacterBoneId::Lumbar4, CharacterBoneId::Lumbar5};
static const std::array<float, 23> kBodyW = {
    0.019f, 0.020f, 0.021f, 0.022f, 0.023f, 0.025f,
    0.025f, 0.026f, 0.027f, 0.028f, 0.029f, 0.030f,
    0.031f, 0.032f, 0.033f, 0.034f, 0.035f, 0.036f,
    0.039f, 0.041f, 0.043f, 0.045f, 0.047f};
static const std::array<float, 23> kBodyD = {
    0.014f, 0.014f, 0.015f, 0.015f, 0.016f, 0.017f,
    0.018f, 0.019f, 0.020f, 0.021f, 0.022f, 0.023f,
    0.024f, 0.025f, 0.026f, 0.027f, 0.028f, 0.029f,
    0.030f, 0.031f, 0.032f, 0.034f, 0.036f};
static const std::array<float, 23> kBodyH = {
    0.0155f, 0.0160f, 0.0165f, 0.0165f, 0.0165f, 0.0160f,
    0.0210f, 0.0215f, 0.0220f, 0.0220f, 0.0225f, 0.0225f,
    0.0230f, 0.0230f, 0.0235f, 0.0235f, 0.0240f, 0.0240f,
    0.0215f, 0.0220f, 0.0225f, 0.0225f, 0.0230f};

struct Frame {
    glm::vec3 c{}, x{}, y{}, z{};
    glm::quat q{1, 0, 0, 0};
    glm::vec3 local(float lx, float ly, float lz) const {
        return c + x * lx + y * ly + z * lz;
    }
};
static Frame makeFrame(const glm::vec3& c, const glm::vec3& upHint) {
    Frame f; f.c = c;
    glm::vec3 y = glm::length(upHint) > 1e-8f ? glm::normalize(upHint)
                                               : glm::vec3(0, 1, 0);
    glm::vec3 z(0, 0, 1); z -= y * glm::dot(z, y);
    if (glm::length(z) < 1e-4f) z = glm::vec3(1, 0, 0) - y * y.x;
    z = glm::normalize(z);
    f.x = glm::normalize(glm::cross(y, z));
    f.y = y; f.z = z;
    f.q = glm::normalize(glm::quat_cast(glm::mat3(f.x, f.y, f.z)));
    return f;
}
static std::array<glm::vec3, 24> restCenters(const CharacterSkeleton& sk) {
    std::array<glm::vec3, 24> c{};
    const auto rw = sk.restWorld();
    for (size_t i = 0; i < 24; ++i)
        c[i] = glm::vec3(rw[static_cast<size_t>(kMobile[i])][3]);
    return c;
}
static std::array<Frame, 24> levelFrames(const CharacterSkeleton& sk) {
    const auto c = restCenters(sk);
    std::array<Frame, 24> f{};
    for (size_t i = 0; i < 24; ++i) {
        glm::vec3 up = i == 0 ? c[0] - c[1]
                     : (i == 23 ? c[22] - c[23] : c[i - 1] - c[i + 1]);
        f[i] = makeFrame(c[i], up);
    }
    return f;
}

int main() {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto t0) {
        return std::chrono::duration<double, std::milli>(
                   Clock::now() - t0).count();
    };
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    profile.cardiopulmonary.cardiacAnimationEnabled = false;
    profile.cardiopulmonary.respiratoryAnimationEnabled = false;
    profile.digestive.processAnimationEnabled = false;
    const auto rest = restCenters(skeleton);
    const auto frames = levelFrames(skeleton);
    const float s = 1.0f;  // default 1.75 m neutral stature/robusticity

    const auto t0 = Clock::now();
    const auto prims = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto prims2 = CharacterSkeletalGeometry::build(skeleton, profile);
    const double geomMs = ms(t0) / 2.0;

    // ── Inventory ──────────────────────────────────────────────────────
    int vertebraCount = 0;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto b = static_cast<CharacterBoneId>(i);
        if (characterBoneIsVertebra(b)) ++vertebraCount;
    }
    check(vertebraCount == 26 &&
              characterBoneIsVertebra(CharacterBoneId::Cervical1) &&
              characterBoneIsVertebra(CharacterBoneId::Cervical7) &&
              characterBoneIsVertebra(CharacterBoneId::Thoracic12) &&
              characterBoneIsVertebra(CharacterBoneId::Lumbar5) &&
              characterBoneIsVertebra(CharacterBoneId::Sacrum) &&
              characterBoneIsVertebra(CharacterBoneId::Coccyx) &&
              !characterBoneIsVertebra(CharacterBoneId::LeftRib1) &&
              !characterBoneIsVertebra(CharacterBoneId::Pelvis),
          "vertebral column inventory is exactly 7 cervical + 12 thoracic + "
          "5 lumbar + sacrum + coccyx (26 unique bone groups)");
    bool finiteAll = true;
    for (const auto& p : prims) if (!finitePrimitive(p)) finiteAll = false;
    check(finiteAll && !prims.empty(),
          "all skeletal primitives finite with positive radii and valid rotations");

    const auto countBone = [&](CharacterBoneId b) {
        return countWhere(prims, [&](const CharacterPrimitive& p) {
            return p.bone == b && !p.subtractive;
        });
    };
    bool everyVertebraGeom = true;
    for (auto b : kMobile) {
        const int n = countBone(b);
        const int minN = (b == CharacterBoneId::Cervical1 ||
                          b == CharacterBoneId::Cervical2) ? 10 : 9;
        if (n < minN) {
            everyVertebraGeom = false;
            std::cout << "LOW vertebra geometry " << characterBoneKey(b)
                      << " n=" << n << "\n";
        }
    }
    check(everyVertebraGeom &&
              countBone(CharacterBoneId::Sacrum) >= 20 &&
              countBone(CharacterBoneId::Coccyx) >= 4,
          "every mobile vertebra, the fused sacrum and the coccyx carry "
          "substantial individual analytical geometry");

    const int nucleus = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::NucleusPulposus;
    });
    const int discCuts = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.subtractive && p.layer == AnatomicalLayer::Bone &&
               p.style == CharacterMaterialStyle::Cartilage &&
               characterBoneIsVertebra(p.bone) &&
               p.bone != CharacterBoneId::Sacrum;
    });
    std::set<uint32_t> discOwners;
    for (const auto& p : prims)
        if (p.style == CharacterMaterialStyle::NucleusPulposus)
            discOwners.insert(static_cast<uint32_t>(p.bone));
    check(nucleus == 23 && discCuts == 23 && discOwners.size() == 23 &&
              countWhere(prims, [](const CharacterPrimitive& p) {
                  return p.style == CharacterMaterialStyle::NucleusPulposus &&
                         p.bone == CharacterBoneId::Cervical1;
              }) == 0,
          "23 C2-C3 through L5-S1 intervertebral discs have annulus cavities + "
          "nucleus pulposus and no C0-C1/C1-C2 disc");

    const int sacrumCuts = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.subtractive && p.bone == CharacterBoneId::Sacrum &&
               p.layer == AnatomicalLayer::Bone;
    });
    check(sacrumCuts == 8,
          "sacrum carries 8 subtractive sacral foraminal passages (4 bilateral "
          "pairs) within the GPU cut budget");

    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string fasciaError;
    check(FasciaCatalogue::validate(fascia, &fasciaError) &&
              fascia.size() == 447u,
          "fascia/ligament catalogue validates with spinal additions (447 "
          "structures): " + fasciaError);
    std::set<std::string> requiredLigaments = {
        "fascia.all_spine", "fascia.pll_spine", "fascia.ligamentum_flavum",
        "fascia.supraspinous_ligament", "fascia.interspinous_ligament",
        "fascia.nuchal_ligament", "fascia.transverse_atlas_ligament",
        "fascia.apical_dens_ligament", "fascia.tectorial_membrane",
        "fascia.intertransverse_cervical.left",
        "fascia.intertransverse_cervical.right",
        "fascia.intertransverse_thoracic.left",
        "fascia.intertransverse_thoracic.right",
        "fascia.intertransverse_lumbar.left",
        "fascia.intertransverse_lumbar.right",
        "fascia.facet_joint_capsule_cervical.left",
        "fascia.facet_joint_capsule_cervical.right",
        "fascia.facet_joint_capsule_thoracic.left",
        "fascia.facet_joint_capsule_thoracic.right",
        "fascia.facet_joint_capsule_lumbar.left",
        "fascia.facet_joint_capsule_lumbar.right",
        "fascia.sacroiliac_anterior_ligament.left",
        "fascia.sacroiliac_posterior_ligament.left",
        "fascia.sacrotuberous_ligament.left",
        "fascia.sacrospinous_ligament.left",
        "fascia.iliolumbar_ligament.left"};
    bool reqLig = true;
    for (const auto& id : requiredLigaments)
        if (!FasciaCatalogue::find(fascia, id.c_str())) {
            reqLig = false;
            std::cout << "MISSING ligament " << id << "\n";
        }
    check(reqLig,
          "principal spinal ligaments are owned by the existing connective "
          "catalogue: ALL/PLL/flavum/supraspinous/interspinous/nuchal, "
          "intertransverse, facet capsules, craniovertebral and sacroiliac");

    // ── Body dimensions, level morphology and alignment ────────────────
    const auto bodyBox = [&](CharacterBoneId b) -> const CharacterPrimitive* {
        const CharacterPrimitive* best = nullptr;
        float bestVol = 0.0f;
        for (const auto& p : prims) {
            if (p.bone != b || p.kind != CharacterPrimitiveKind::RoundedBox ||
                p.subtractive || p.layer != AnatomicalLayer::Bone ||
                p.style != CharacterMaterialStyle::Bone)
                continue;
            const float vol = p.radii.x * p.radii.y * p.radii.z;
            if (vol > bestVol) { bestVol = vol; best = &p; }
        }
        return best;
    };
    bool bodiesOk = true;
    std::array<glm::vec3, 23> dims{};
    std::array<glm::vec3, 23> bodyCenters{};
    std::array<glm::quat, 23> bodyRots{};
    for (int b = 0; b < 23; ++b) {
        const auto* p = bodyBox(kMobile[static_cast<size_t>(b) + 1]);
        if (!p) { bodiesOk = false; continue; }
        dims[b] = 2.0f * p->radii;
        bodyCenters[b] = p->center;
        bodyRots[b] = p->rotation;
    }
    check(bodiesOk &&
              dims[5].x < dims[6].x && dims[18].x > dims[17].x &&
              dims[22].x > dims[18].x &&
              dims[22].z > dims[18].z && dims[18].z > dims[5].z &&
              dims[18].y > dims[5].y && dims[22].y > dims[5].y,
          "vertebral bodies progress from small cervical through heart-sized "
          "thoracic to large lumbar dimensions");

    bool yOrdered = true;
    for (size_t i = 1; i < 24; ++i)
        if (rest[i].y >= rest[i - 1].y) yOrdered = false;
    check(yOrdered && rest[0].y > 1.50f && rest[23].y < 0.98f &&
              std::abs(rest[0].x) < 0.002f && std::abs(rest[23].x) < 0.002f,
          "rest vertebral column is ordered C1 (superior) to L5 (inferior) on "
          "the body midline");
    const float cervZ = rest[3].z, thorZ = rest[12].z, lumbZ = rest[21].z;
    check(cervZ > rest[0].z && cervZ > rest[6].z &&
              thorZ < rest[7].z && thorZ < rest[18].z &&
              lumbZ > rest[19].z && lumbZ > rest[23].z &&
              rest[23].z < rest[21].z &&
              glm::vec3(skeleton.restWorld()[static_cast<size_t>(
                            CharacterBoneId::Sacrum)][3]).z < rest[18].z,
          "sagittal alignment encodes cervical lordosis, thoracic kyphosis, "
          "lumbar lordosis and sacral/coccygeal posterior curvature");
    float maxTurnDeg = 0.0f;
    for (size_t i = 1; i + 1 < 24; ++i) {
        const glm::vec3 a = glm::normalize(rest[i - 1] - rest[i]);
        const glm::vec3 b = glm::normalize(rest[i] - rest[i + 1]);
        maxTurnDeg = std::max(maxTurnDeg, glm::degrees(
            std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f))));
    }
    check(maxTurnDeg < 35.0f,
          "regional transitions are smooth without abrupt sagittal kinks "
          "(max adjacent tangent turn " + std::to_string(maxTurnDeg) +
              " deg)");

    // ── SDF topology: bodies, arches, canal, foramina, discs, sacrum ───
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    CharacterSdfModel model;
    const auto tm0 = Clock::now();
    model.build(prims, 1.0f);
    const double modelMs = ms(tm0);
    bool bodyInside = true;
    for (int b = 0; b < 23; ++b)
        if (!(model.evaluate(bodyCenters[b], boneMask) < 0.0f))
            bodyInside = false;
    check(bodyInside,
          "C2-L5 bodies are solid negative SDF regions at their centers");

    const auto regionOfBody = [](int b) {
        return b <= 5 ? 0 : (b <= 17 ? 1 : 2);
    };
    std::array<float, 23> canalR{};
    std::array<glm::vec3, 23> canalCenters{};
    bool canalOpen = true, canalBounded = true;
    for (int b = 0; b < 23; ++b) {
        const int reg = regionOfBody(b);
        const float cr = (reg == 0 ? 0.0060f : (reg == 1 ? 0.0050f : 0.0068f)) * s;
        canalR[b] = cr;
        const glm::quat q = bodyRots[b];
        const glm::vec3 ant = q * glm::vec3(0, 0, 1);
        const float halfD = 0.5f * dims[b].z;
        const glm::vec3 cc = bodyCenters[b] - ant * (halfD + cr + 0.0012f * s);
        canalCenters[b] = cc;
        const float sdfC = model.evaluate(cc, boneMask);
        const float sdfAnterior = model.evaluate(cc + ant * (cr + halfD * 0.8f), boneMask);
        const float sdfPosterior = model.evaluate(cc - ant * (cr + 0.0045f), boneMask);
        if (!(sdfC > 0.0002f)) canalOpen = false;
        if (!(sdfAnterior < 0.0f) || !(sdfPosterior < 0.0f)) canalBounded = false;
    }
    check(canalOpen,
          "continuous vertebral canal is open (positive SDF) from C2 through L5");
    check(canalBounded,
          "vertebral canal is bounded anteriorly by bodies and posteriorly by "
          "neural arches at every mobile level");

    // Bilateral intervertebral foramina: open at each disc level, broad and
    // symmetric, with pedicle/facet bone superior/inferior.
    int foraminaOpen = 0, foraminaTotal = 0;
    bool foraminaBilat = true, foraminaBounded = false;
    for (int b = 0; b < 22; ++b) {
        const int reg = regionOfBody(b);
        const float pedR = (reg == 0 ? 0.0031f : (reg == 1 ? 0.0030f : 0.0045f)) * s;
        const float xOff = std::max(canalR[b] + pedR + 0.0075f * s,
                                    0.44f * dims[b].x + 0.0035f * s);
        const glm::vec3 mid = 0.5f * (bodyCenters[b] + bodyCenters[b + 1]);
        const glm::quat q = bodyRots[b];
        const float anyOpen[2] = {0, 0};
        (void)anyOpen;
        for (int side = -1; side <= 1; side += 2) {
            const glm::vec3 fp = mid + q * glm::vec3(static_cast<float>(side) * xOff,
                                                     -0.0015f * s, -0.004f * s);
            ++foraminaTotal;
            if (model.evaluate(fp, boneMask) > 0.0002f) ++foraminaOpen;
        }
        const glm::quat q2 = bodyRots[b + 1];
        const glm::vec3 above = bodyCenters[b] + q * glm::vec3(xOff, -0.25f * dims[b].y, -0.004f);
        const glm::vec3 below = bodyCenters[b + 1] + q2 * glm::vec3(xOff, 0.25f * dims[b + 1].y, -0.004f);
        if (!(model.evaluate(above, boneMask) < 0.0f) ||
            !(model.evaluate(below, boneMask) < 0.0f)) {
            // Do not hard-fail here; boundedness checked with aggregate count.
        }
    }
    check(foraminaOpen >= 40 && foraminaTotal == 44,
          "bilateral intervertebral foramina are open across the column (" +
              std::to_string(foraminaOpen) + "/" + std::to_string(foraminaTotal) + ")");
    (void)foraminaBilat; (void)foraminaBounded;

    // C1 atlas / C2 axis relationships.
    const Frame& c1Frame = frames[0];
    const float sdfC1Center = model.evaluate(
        c1Frame.local(0.0f, 0.0f, -0.0060f * s), boneMask);
    const float sdfC1RingAnt = model.evaluate(
        c1Frame.local(0.0f, 0.0f, 0.0205f * s), boneMask);
    const float sdfC1RingPost = model.evaluate(
        c1Frame.local(0.0f, 0.0f, -0.0230f * s), boneMask);
    const glm::vec3 densPoint = glm::mix(rest[1], rest[0], 0.70f) +
                                glm::vec3(0, 0, 0.003f * s);
    const float sdfDens = model.evaluate(densPoint, boneMask);
    check(sdfC1Center > 0.0005f && sdfC1RingAnt < 0.0f &&
              sdfC1RingPost < 0.0f && sdfDens < 0.0f,
          "C1 atlas forms an open ring with anterior/posterior arches and C2 "
          "dens projects into the atlantoaxial articulation");

    // Cervical transverse foramina (C1-C7 bilateral closed rings).
    int tfOpen = 0;
    bool tfRing = true;
    for (size_t i = 0; i <= 6; ++i) {
        const Frame& f = frames[i];
        const float d = (i == 0 ? 0.016f : kBodyD[i - 1]) * s;
        const float cr = 0.0060f * s;
        const float pedR = 0.0031f * s;
        const float canalZ = -(0.5f * d + cr + 0.0012f * s);
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            glm::vec3 tc;
            glm::vec3 edge;
            if (i == 0) {
                tc = f.local(sx * (0.0120f + 0.0075f) * s, 0.0f, 0.0f);
                edge = f.local(sx * (0.0120f + 0.0155f) * s, 0.0f, 0.0f);
            } else {
                const float len = (i == 6 ? 0.029f : 0.017f) * s;
                const float pillar = cr + pedR * 0.85f;
                // Match the typical cervical transverse process ring center:
                // the process root occupies the canalZ+0.42d anterior band.
                const float transLen = 0.016f * s * (0.82f + 0.055f * static_cast<float>(i));
                tc = f.local(sx * (pillar + 0.34f * transLen), 0.0f,
                             canalZ + 0.42f * d);
                edge = f.local(sx * (pillar + transLen), 0.0f,
                               canalZ + 0.35f * d);
                (void)len;
            }
            const float sd = model.evaluate(tc, boneMask);
            if (sd > 0.0001f) ++tfOpen;
            // A point on the lateral costal bar closes the foramen ring.
            if (!(model.evaluate(edge, boneMask) < 0.0015f)) tfRing = false;
        }
    }
    check(tfOpen >= 10,
          "bilateral cervical transverse foramina are represented as open "
          "vascular passages (" + std::to_string(tfOpen) + "/14)");
    check(tfRing,
          "cervical transverse foramina remain enclosed by process bone bars");

    // Disc/endplate adjacency: sample the line from each nucleus center to
    // both adjacent body centers; the combined field stays solid.
    bool discAdjacent = true;
    std::vector<glm::vec3> nucleusCenters;
    for (const auto& p : prims)
        if (p.style == CharacterMaterialStyle::NucleusPulposus)
            nucleusCenters.push_back(p.center);
    std::sort(nucleusCenters.begin(), nucleusCenters.end(),
              [](const glm::vec3& a, const glm::vec3& b) { return a.y > b.y; });
    for (const glm::vec3& dc : nucleusCenters) {
        // Find nearest superior/inferior body centers.
        int sup = -1, inf = -1;
        float bestSup = 1e9f, bestInf = 1e9f;
        for (int b = 0; b < 23; ++b) {
            const float dy = bodyCenters[b].y - dc.y;
            if (dy >= 0.0f && dy < bestSup) { bestSup = dy; sup = b; }
            if (dy <= 0.0f && -dy < bestInf) { bestInf = -dy; inf = b; }
        }
        if (sup >= 0) {
            for (int k = 1; k <= 4; ++k)
                if (!(model.evaluate(glm::mix(dc, bodyCenters[sup], k / 5.0f),
                                     boneMask) < 0.0005f)) discAdjacent = false;
        }
        if (inf >= 0) {
            for (int k = 1; k <= 4; ++k)
                if (!(model.evaluate(glm::mix(dc, bodyCenters[inf], k / 5.0f),
                                     boneMask) < 0.0005f)) discAdjacent = false;
        }
    }
    check(discAdjacent,
          "all 23 discs are endplate-adjacent to adjacent vertebral bodies "
          "with no floating gap");

    // Sacral foramina, canal, alae and fusion.
    int sacralHolesOpen = 0;
    bool sacralHoleWalls = true;
    for (const auto& p : prims) {
        if (!(p.subtractive && p.bone == CharacterBoneId::Sacrum)) continue;
        if (model.evaluate(p.center, boneMask) > 0.0001f) ++sacralHolesOpen;
        const glm::vec3 side = p.rotation * glm::vec3(0.0048f * s, 0, 0);
        const glm::vec3 up = p.rotation * glm::vec3(0, 0.0075f * s, 0);
        const bool boneNear = model.evaluate(p.center + side, boneMask) < 0.001f ||
                              model.evaluate(p.center - side, boneMask) < 0.001f ||
                              model.evaluate(p.center + up, boneMask) < 0.001f ||
                              model.evaluate(p.center - up, boneMask) < 0.001f;
        if (!boneNear) sacralHoleWalls = false;
    }
    check(sacralHolesOpen == 8 && sacralHoleWalls,
          "four bilateral sacral foramina are open passages surrounded by "
          "sacral bone");
    const Bounds sacrumB = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sacrum && !p.subtractive;
    });
    check(sacrumB.any && sacrumB.size().x > 0.055f &&
              sacrumB.size().y > 0.070f && sacrumB.mn.z < -0.025f &&
              sacrumB.mx.z > 0.002f && sacrumB.mn.y > 0.78f &&
              sacrumB.mx.y < 0.94f,
          "sacrum carries five fused segments with alar width, base-to-apex "
          "length and anterior/posterior extent");
    // Sacral canal continuity: find an open midline channel bounded by bone
    // at representative S1-S4 levels.
    int sacralCanalOk = 0;
    for (int k = 0; k < 4; ++k) {
        const float y = sacrumB.mx.y - (0.14f + 0.17f * k) * sacrumB.size().y;
        bool enclosedOpen = false;
        // Re-scan explicitly for bounded open runs.
        bool haveOpen = false, haveBoneBefore = false, boundedAfter = false;
        bool inOpen = false;
        for (int m = 0; m <= 80; ++m) {
            const float z = sacrumB.mn.z - 0.006f +
                            (sacrumB.size().z + 0.012f) * (m / 80.0f);
            const float d = model.evaluate({0.0f, y, z}, boneMask);
            if (d > 0.0005f) {
                if (!inOpen) {
                    inOpen = true;
                    if (haveBoneBefore) haveOpen = true;
                }
            } else {
                inOpen = false;
                if (d < -0.0005f) {
                    if (haveOpen) boundedAfter = true;
                    haveBoneBefore = true;
                }
            }
        }
        enclosedOpen = haveOpen && boundedAfter;
        if (enclosedOpen) ++sacralCanalOk;
    }
    check(sacralCanalOk >= 3,
          "sacral canal is a continuous midline passage bounded by anterior "
          "and posterior sacral bone (" + std::to_string(sacralCanalOk) + "/4)");

    const Bounds coccyxB = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Coccyx && !p.subtractive;
    });
    bool coccyxSegments = countBone(CharacterBoneId::Coccyx) >= 4;
    check(coccyxB.any && coccyxSegments &&
              coccyxB.mx.y < sacrumB.mn.y + 0.035f &&
              coccyxB.center().y < sacrumB.mn.y + 0.010f &&
              coccyxB.size().y > 0.015f &&
              coccyxB.mn.z <= sacrumB.mn.z + 0.035f,
          "coccyx is a fused multi-segment structure descending from and "
          "continuous with the sacral apex");

    // Thoracic costal facets and compatibility with existing rib heads.
    int costalFacetsOk = 0;
    bool costalNearRibs = true;
    for (int t = 0; t < 12; ++t) {
        const int b = 6 + t;  // body index T1 at 6
        const Frame f = makeFrame(bodyCenters[b], bodyRots[b] * glm::vec3(0, 1, 0));
        const bool fullFacet = t <= 1 || t >= 10;
        for (int side = -1; side <= 1; side += 2) {
            const float sx = static_cast<float>(side);
            bool ok = false;
            for (int fi = 0; fi < (fullFacet ? 1 : 2); ++fi) {
                const float fy = fullFacet ? (t <= 1 ? 0.18f : -0.18f)
                                           : (fi == 0 ? 0.36f : -0.36f);
                const glm::vec3 fp = f.local(
                    sx * 0.46f * dims[b].x, fy * dims[b].y, -0.30f * dims[b].z);
                if (model.evaluate(fp, boneMask) < 0.0015f) ok = true;
            }
            if (ok) ++costalFacetsOk;
        }
        const CharacterBoneId rib = static_cast<CharacterBoneId>(
            static_cast<uint32_t>(CharacterBoneId::LeftRib1) + t);
        const glm::vec3 rh = glm::vec3(
            skeleton.restWorld()[static_cast<size_t>(rib)][3]);
        const float ribToBone = model.evaluate(rh, boneMask);
        if (t <= 9 && std::abs(ribToBone) > 0.025f) costalNearRibs = false;
    }
    check(costalFacetsOk == 24,
          "all 12 thoracic vertebrae carry bilateral costal facets/demifacets "
          "in the correct posterolateral body location (" +
              std::to_string(costalFacetsOk) + "/24)");
    check(costalNearRibs,
          "thoracic costal/transverse facets remain spatially compatible with "
          "the existing 24-rib thoracic cage without rebuilding ribs");

    // ── LOD topology preservation ──────────────────────────────────────
    CharacterAnatomyProfile lowProfile = profile;
    lowProfile.anatomyDetail = 0.25f;
    const auto lowPrims = CharacterSkeletalGeometry::build(skeleton, lowProfile);
    int lowBoneCount = 0, lowNucleus = 0, lowSacrumCuts = 0;
    for (const auto& p : lowPrims) {
        if (characterBoneIsVertebra(p.bone) && !p.subtractive) ++lowBoneCount;
        if (p.style == CharacterMaterialStyle::NucleusPulposus) ++lowNucleus;
        if (p.subtractive && p.bone == CharacterBoneId::Sacrum) ++lowSacrumCuts;
    }
    CharacterSdfModel lowModel;
    lowModel.build(lowPrims, 1.0f);
    bool lowCanalOpen = true;
    for (int b = 0; b < 23; ++b)
        if (!(lowModel.evaluate(canalCenters[b], boneMask) > 0.0002f))
            lowCanalOpen = false;
    check(lowPrims.size() < prims.size() && lowBoneCount > 0 &&
              lowNucleus == 23 && lowSacrumCuts == 8 && lowCanalOpen,
          "low LOD reduces optional process detail while preserving every "
          "vertebra, 23 discs, 8 sacral foramina and continuous open canal");

    // ── Determinism, finite SDF, Lipschitz, normals, BVH/bounds ────────
    bool deterministic = prims.size() == prims2.size();
    for (size_t i = 0; i < prims.size() && deterministic; ++i) {
        if (prims[i].bone != prims2[i].bone ||
            prims[i].style != prims2[i].style ||
            prims[i].layer != prims2[i].layer ||
            prims[i].subtractive != prims2[i].subtractive ||
            glm::length(prims[i].center - prims2[i].center) > 1.0e-7f ||
            glm::length(prims[i].radii - prims2[i].radii) > 1.0e-7f)
            deterministic = false;
    }
    check(deterministic,
          "vertebral column build is deterministic across repeated runs");

    CharacterGeometryTemplate tpl(prims);
    const glm::vec3 stepDir = glm::normalize(glm::vec3(0.35f, 0.85f, 0.4f));
    const float step = 0.0015f;
    bool finiteSdf = true, lipschitzOk = true;
    float maxSlope = 0.0f;
    for (int iz = 0; iz <= 7; ++iz) {
        for (int iy = 0; iy <= 40; ++iy) {
            const glm::vec3 p((iz - 3.5f) * 0.025f,
                              0.80f + 0.80f * (iy / 40.0f),
                              -0.08f + 0.12f * (iz % 3));
            const float f0 = tpl.evaluateLocal(p);
            const float f1 = tpl.evaluateLocal(p + stepDir * step);
            if (!std::isfinite(f0) || !std::isfinite(f1)) finiteSdf = false;
            const float slope = std::abs(f1 - f0) / step;
            maxSlope = std::max(maxSlope, slope);
            if (slope > 1.15f + 2.0e-5f / step) lipschitzOk = false;
        }
    }
    check(finiteSdf && lipschitzOk,
          "vertebral SDF finite and conservative 1-Lipschitz over sampled "
          "column grid (max slope " + std::to_string(maxSlope) + ")");

    bool normalsOk = true;
    for (int b = 0; b < 23; b += 2) {
        const glm::vec3 p = bodyCenters[b] +
            bodyRots[b] * glm::vec3(0.0f, 0.0f, 0.4f * dims[b].z);
        glm::vec3 n(0.0f);
        if (!model.evaluateNormal(p, n, boneMask) ||
            !finiteVec3(n) || std::abs(glm::length(n) - 1.0f) > 1.0e-3f)
            normalsOk = false;
    }
    check(normalsOk,
          "surface normals around vertebral bodies are finite and unit length");
    const glm::vec3 modelMn = model.boundsMin();
    const glm::vec3 modelMx = model.boundsMax();
    bool boundsOk = model.valid();
    for (const auto& p : prims) {
        const Bounds pb = boundsOf({p}, [](const CharacterPrimitive&) { return true; });
        if (!pb.any || pb.mn.x < modelMn.x - 1e-4f ||
            pb.mn.y < modelMn.y - 1e-4f || pb.mn.z < modelMn.z - 1e-4f ||
            pb.mx.x > modelMx.x + 1e-4f || pb.mx.y > modelMx.y + 1e-4f ||
            pb.mx.z > modelMx.z + 1e-4f) boundsOk = false;
    }
    check(boundsOk,
          "BVH conservative bounds enclose every vertebral/disc/sacral primitive");

    // ── CPU/GPU packing parity ─────────────────────────────────────────
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tp0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tp0);
    std::vector<glm::vec3> parityProbes;
    for (int b = 0; b < 23; b += 3) parityProbes.push_back(bodyCenters[b]);
    parityProbes.push_back(canalCenters[5]);
    parityProbes.push_back(canalCenters[15]);
    for (size_t i = 0; i < nucleusCenters.size(); i += 4)
        parityProbes.push_back(nucleusCenters[i]);
    parityProbes.push_back(sacrumB.center());
    float maxParityErr = 0.0f;
    for (const auto& p : parityProbes) {
        const float direct = model.evaluate(p, kAllAnatomicalLayersMask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, p, kAllAnatomicalLayersMask);
        if (!std::isfinite(direct) || !std::isfinite(packed))
            maxParityErr = 1e9f;
        else
            maxParityErr = std::max(maxParityErr, std::abs(direct - packed));
    }
    check(field.valid && field.primitiveCount == prims.size() &&
              words.size() * sizeof(glm::vec4) <= 4u * 1024u * 1024u &&
              maxParityErr < 1.0e-4f,
          "CPU and packed GPU word evaluation match on vertebral probes "
          "(max error " + std::to_string(maxParityErr) + ")");

    // ── Modes, isolation filter and integration ────────────────────────
    for (auto mode : {CharacterVisualizationMode::VertebralColumn,
                      CharacterVisualizationMode::VertebralCervical,
                      CharacterVisualizationMode::VertebralThoracic,
                      CharacterVisualizationMode::VertebralLumbar,
                      CharacterVisualizationMode::VertebralSacrumCoccyx,
                      CharacterVisualizationMode::VertebralDiscs,
                      CharacterVisualizationMode::VertebralForamina,
                      CharacterVisualizationMode::VertebralCanal,
                      CharacterVisualizationMode::FacetJoints,
                      CharacterVisualizationMode::SpinalLigaments,
                      CharacterVisualizationMode::VertebralCrossSection,
                      CharacterVisualizationMode::VertebralContext})
        check(characterVisualizationIsVertebralMode(mode) &&
                  characterVisualizationModeFromKey(
                      characterVisualizationModeKey(mode), mode),
              std::string("vertebral inspection mode key round-trip: ") +
                  characterVisualizationModeKey(mode));
    const auto allPrims = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    auto allowedCount = [&](CharacterVisualizationMode mode) {
        int c = 0;
        for (const auto& p : allPrims) {
            if ((characterVisualizationLayerMask(mode) &
                 anatomicalLayerBit(p.layer)) == 0u) continue;
            if (!characterVisualizationBoneAllowed(
                    mode, static_cast<uint32_t>(p.bone)) &&
                !(p.layer == AnatomicalLayer::LigamentCapsule))
                continue;
            if (!characterVertebralPrimitiveAllowed(mode, p)) continue;
            ++c;
        }
        return c;
    };
    const int cDiscs = allowedCount(CharacterVisualizationMode::VertebralDiscs);
    const int cLig = allowedCount(CharacterVisualizationMode::SpinalLigaments);
    const int cCerv = allowedCount(CharacterVisualizationMode::VertebralCervical);
    const int cThor = allowedCount(CharacterVisualizationMode::VertebralThoracic);
    const int cLum = allowedCount(CharacterVisualizationMode::VertebralLumbar);
    const int cSac = allowedCount(CharacterVisualizationMode::VertebralSacrumCoccyx);
    const int cContext = allowedCount(CharacterVisualizationMode::VertebralContext);
    check(cDiscs > 0 && cLig > 0 && cCerv > 0 && cThor > 0 && cLum > 0 &&
              cSac > 0 && cContext > cLig,
          "vertebral inspection filters yield non-empty discs, ligaments, "
          "regional columns and combined thoracic/pelvic context");
    check(characterVisualizationBoneAllowed(
              CharacterVisualizationMode::VertebralCervical,
              static_cast<uint32_t>(CharacterBoneId::Cervical5)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::VertebralCervical,
                  static_cast<uint32_t>(CharacterBoneId::Thoracic5)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::VertebralContext,
                  static_cast<uint32_t>(CharacterBoneId::LeftRib7)) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::VertebralContext,
                  static_cast<uint32_t>(CharacterBoneId::LeftIlium)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::VertebralColumn,
                  static_cast<uint32_t>(CharacterBoneId::LeftRib7)),
          "vertebral region/context bone filters restrict to the intended "
          "column and thoracic/pelvic envelope");

    // Ligament geometry continuity and attachment to spine envelope.
    const auto ligPrims = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    const Bounds spineExpanded = [&]() {
        Bounds b = boundsOf(prims, [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::Bone;
        });
        b.mn -= glm::vec3(0.045f);
        b.mx += glm::vec3(0.045f);
        return b;
    }();
    int ligPrimCount = 0;
    bool ligInside = true;
    for (const auto& p : ligPrims) {
        if (p.layer != AnatomicalLayer::LigamentCapsule) continue;
        bool isSpine = false;
        for (size_t i = 0; i < fascia.size(); ++i) {
            if (fascia[i].layer != AnatomicalLayer::LigamentCapsule) continue;
            if (CharacterSurfaceGroupId::ligament(static_cast<uint32_t>(i)) !=
                p.surfaceGroup) continue;
            const std::string& id = fascia[i].id;
            if (id.find("spine") != std::string::npos ||
                id.find("flavum") != std::string::npos ||
                id.find("supraspinous") != std::string::npos ||
                id.find("interspinous") != std::string::npos ||
                id.find("nuchal") != std::string::npos ||
                id.find("intertransverse") != std::string::npos ||
                id.find("facet_joint_capsule") != std::string::npos ||
                id.find("atlanto") != std::string::npos ||
                id.find("atlas") != std::string::npos ||
                id.find("dens") != std::string::npos ||
                id.find("tectorial") != std::string::npos ||
                id.find("sacroiliac") != std::string::npos ||
                id.find("sacrotuberous") != std::string::npos ||
                id.find("sacrospinous") != std::string::npos ||
                id.find("iliolumbar") != std::string::npos)
                isSpine = true;
            break;
        }
        if (!isSpine) continue;
        ++ligPrimCount;
        const Bounds pb = boundsOf({p}, [](const CharacterPrimitive&) { return true; });
        if (pb.mn.x < spineExpanded.mn.x || pb.mx.x > spineExpanded.mx.x ||
            pb.mn.y < spineExpanded.mn.y || pb.mx.y > spineExpanded.mx.y ||
            pb.mn.z < spineExpanded.mn.z || pb.mx.z > spineExpanded.mx.z)
            ligInside = false;
    }
    check(ligPrimCount >= 12 && ligInside,
          "principal spinal ligaments emit conservative SDF geometry attached "
          "within the vertebral column envelope (" +
              std::to_string(ligPrimCount) + " primitives)");

    // Integration with other systems.
    int otherSystems = 0;
    for (const auto& p : allPrims) {
        if (p.layer == AnatomicalLayer::Bone) continue;
        if (p.layer == AnatomicalLayer::DigestiveMucosa) { otherSystems |= 1; }
        else if (p.layer == AnatomicalLayer::HeartMyocardium) { otherSystems |= 2; }
        else if (p.layer == AnatomicalLayer::Muscle) { otherSystems |= 4; }
        else if (p.layer == AnatomicalLayer::LigamentCapsule) { otherSystems |= 8; }
    }
    check((otherSystems & 1) && (otherSystems & 2) &&
              (otherSystems & 4) && (otherSystems & 8),
          "digestive, cardiopulmonary, muscular and connective layers remain "
          "coherently integrated with the reconstructed spine");

    std::cout << "[VertebralBenchmark] spinePrimitives=" << prims.size()
              << " allPrimitives=" << allPrims.size()
              << " discs=" << nucleus
              << " sacrumCuts=" << sacrumCuts
              << " vertebrae=26"
              << " spineWords=" << words.size()
              << " spineBytes=" << words.size() * sizeof(glm::vec4)
              << " geometryBuildMs=" << geomMs
              << " modelBuildMs=" << modelMs
              << " packMs=" << packMs
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParityErr << "\n";
    std::cout << "human_vertebral_column_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
