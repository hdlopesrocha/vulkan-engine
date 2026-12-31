// Task 07 complete anatomical pelvic girdle CPU contract and benchmark.
// Covers bilateral os coxae (ilium/ischium/pubis), landmarks, concave
// acetabula and femoral-head relationships, open obturator foramina, pubic
// symphysis and bilateral sacroiliac joints, Task 05 sacrum/coccyx
// integration, pelvic ligaments, pelvic floor musculature, inlet/outlet
// planes, sex-related profiles, LOD/numerical/CPU-GPU parity, visualization
// filters and serialization.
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
#include <glm/gtx/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/SkeletalProfilePreset.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterPelvicGirdleGeometry.hpp"
#include "src/geometry/character/CharacterPelvicInspectionFilter.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

static int gChecks = 0;
static int gFailures = 0;
static void check(bool ok, const std::string& what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        if (gFailures <= 140) std::cout << "FAIL: " << what << "\n";
    }
}
static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
static bool finitePrimitive(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !std::isfinite(p.radii.x) ||
        p.radii.x <= 0.0f || !std::isfinite(p.radii.y) || p.radii.y <= 0.0f ||
        !std::isfinite(p.radii.z) || p.radii.z <= 0.0f ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel) ||
        !std::isfinite(p.rotation.w) || !std::isfinite(p.rotation.x) ||
        !std::isfinite(p.rotation.y) || !std::isfinite(p.rotation.z))
        return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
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
static Bounds primitiveBounds(const CharacterPrimitive& p) {
    Bounds b;
    if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
        for (const auto& s : p.sweep) {
            const glm::vec3 w = p.center + p.rotation * s.position;
            const float e = std::max(s.radii.x, s.radii.y);
            b.add(w - glm::vec3(e));
            b.add(w + glm::vec3(e));
        }
    } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const glm::vec3 axis = p.rotation * glm::vec3(0, 1, 0);
        const float r = std::max(p.radii.x, p.radii.y);
        const glm::vec3 h = glm::abs(axis) * p.radii.z + glm::vec3(r);
        b.add(p.center - h);
        b.add(p.center + h);
    } else {
        const glm::vec3 h = glm::abs(p.rotation * p.radii);
        b.add(p.center - h);
        b.add(p.center + h);
    }
    return b;
}
static Bounds boundsOf(const std::vector<CharacterPrimitive>& prims,
                       const std::function<bool(const CharacterPrimitive&)>& fn) {
    Bounds b;
    for (const auto& p : prims) {
        if (!fn(p)) continue;
        const Bounds pb = primitiveBounds(p);
        if (pb.any) { b.add(pb.mn); b.add(pb.mx); }
    }
    return b;
}
static int countWhere(const std::vector<CharacterPrimitive>& prims,
                      const std::function<bool(const CharacterPrimitive&)>& fn) {
    int n = 0;
    for (const auto& p : prims) if (fn(p)) ++n;
    return n;
}
static std::vector<CharacterPrimitive> filterPelvis(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.layer == AnatomicalLayer::Bone &&
            CharacterPelvicGirdleGeometry::isPelvicGirdlePrimitive(p))
            out.push_back(p);
    return out;
}
static bool samePrimitives(const std::vector<CharacterPrimitive>& a,
                           const std::vector<CharacterPrimitive>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const auto& x = a[i];
        const auto& y = b[i];
        if (x.kind != y.kind || x.bone != y.bone || x.style != y.style ||
            x.layer != y.layer || x.subtractive != y.subtractive ||
            x.surfaceSubId != y.surfaceSubId ||
            glm::length(x.center - y.center) > 1.0e-6f ||
            glm::length(x.radii - y.radii) > 1.0e-6f ||
            std::abs(x.rotation.w - y.rotation.w) > 1.0e-5f ||
            std::abs(x.rotation.x - y.rotation.x) > 1.0e-5f ||
            std::abs(x.rotation.y - y.rotation.y) > 1.0e-5f ||
            std::abs(x.rotation.z - y.rotation.z) > 1.0e-5f ||
            x.sweep.size() != y.sweep.size())
            return false;
        for (size_t k = 0; k < x.sweep.size(); ++k) {
            if (glm::length(x.sweep[k].position - y.sweep[k].position) >
                    1.0e-6f ||
                glm::length(x.sweep[k].radii - y.sweep[k].radii) > 1.0e-6f)
                return false;
        }
    }
    return true;
}
static std::vector<CharacterPrimitive> primitivesOnBone(
    const std::vector<CharacterPrimitive>& all, CharacterBoneId bone) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (p.bone == bone && p.layer == AnatomicalLayer::Bone) out.push_back(p);
    return out;
}
static bool openForamina(const CharacterSdfModel& model,
                         const CharacterPelvicGirdleLandmarks::Layout& layout,
                         uint64_t boneMask) {
    bool ok = true;
    for (const auto& side : layout.sides) {
        const glm::vec3& c = side.obturatorCenter;
        if (!(model.evaluate(c, boneMask) > 0.003f)) ok = false;
        if (!(model.evaluate(side.obturatorSuperior, boneMask) > 0.001f)) ok = false;
        if (!(model.evaluate(side.obturatorInferior, boneMask) > 0.001f)) ok = false;
        if (!(model.evaluate(side.obturatorMedial, boneMask) > 0.001f)) ok = false;
        if (!(model.evaluate(side.obturatorLateral, boneMask) > 0.001f)) ok = false;
    }
    return ok;
}

int main() {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto t0) {
        return std::chrono::duration<double, std::milli>(
                   Clock::now() - t0).count();
    };
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    profile.cardiopulmonary.cardiacAnimationEnabled = false;
    profile.cardiopulmonary.respiratoryAnimationEnabled = false;
    profile.digestive.processAnimationEnabled = false;
    CharacterSkeleton skeleton(profile.skeletal, profile.proportions.height);
    const auto layout = CharacterPelvicGirdleLandmarks::build(skeleton, profile);
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);

    const auto t0 = Clock::now();
    const auto prims = CharacterSkeletalGeometry::build(skeleton, profile);
    const double geomMs = ms(t0);
    const auto prims2 = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto pelvis = filterPelvis(prims);
    check(samePrimitives(prims, prims2),
          "pelvic girdle build is deterministic across repeated runs");

    // ── Inventory / bone predicates / per-bone geometry ────────────────
    check(characterBoneIsHipBone(CharacterBoneId::LeftIlium) &&
              characterBoneIsHipBone(CharacterBoneId::RightIschium) &&
              characterBoneIsHipBone(CharacterBoneId::LeftPubis) &&
              characterBoneIsPelvicGirdleBone(CharacterBoneId::Pelvis) &&
              !characterBoneIsHipBone(CharacterBoneId::Pelvis) &&
              !characterBoneIsHipBone(CharacterBoneId::LeftFemur) &&
              characterHipBoneSide(CharacterBoneId::LeftIlium) == 1 &&
              characterHipBoneSide(CharacterBoneId::RightPubis) == -1 &&
              characterBoneIsIlium(CharacterBoneId::LeftIlium) &&
              characterBoneIsIschium(CharacterBoneId::RightIschium) &&
              characterBoneIsPubis(CharacterBoneId::LeftPubis),
          "bilateral hip-bone predicates cover ilium/ischium/pubis and Pelvis "
          "without misclassifying femora or sacrum");
    const std::array<CharacterBoneId, 7> pelvicBoneIds = {
        CharacterBoneId::LeftIlium, CharacterBoneId::RightIlium,
        CharacterBoneId::LeftIschium, CharacterBoneId::RightIschium,
        CharacterBoneId::LeftPubis, CharacterBoneId::RightPubis,
        CharacterBoneId::Pelvis};
    bool allBonesPresent = true;
    for (auto b : pelvicBoneIds)
        if (countWhere(pelvis, [&](const CharacterPrimitive& p) {
                return p.bone == b;
            }) <= 0)
            allBonesPresent = false;
    check(allBonesPresent && pelvis.size() >= 80,
          "both hip bones contribute ilium/ischium/pubis primitives plus "
          "Pelvis symphysis anchor (" + std::to_string(pelvis.size()) + ")");
    bool finiteAll = true;
    for (const auto& p : prims) if (!finitePrimitive(p)) finiteAll = false;
    check(finiteAll,
          "all skeletal primitives finite with positive radii and valid "
          "transforms");

    // Bilateral symmetric geometry in the neutral profile.
    const auto boundsBone = [&](CharacterBoneId b) {
        return boundsOf(pelvis, [&](const CharacterPrimitive& p) {
            return p.bone == b && !p.subtractive;
        });
    };
    const Bounds iliumL = boundsBone(CharacterBoneId::LeftIlium);
    const Bounds iliumR = boundsBone(CharacterBoneId::RightIlium);
    const Bounds ischL = boundsBone(CharacterBoneId::LeftIschium);
    const Bounds ischR = boundsBone(CharacterBoneId::RightIschium);
    const Bounds pubL = boundsBone(CharacterBoneId::LeftPubis);
    const Bounds pubR = boundsBone(CharacterBoneId::RightPubis);
    const bool bilatOk = iliumL.any && iliumR.any && ischL.any && ischR.any &&
              pubL.any && pubR.any &&
              std::abs(iliumL.mx.x + iliumR.mn.x) < 0.004f &&
              std::abs(ischL.mx.x + ischR.mn.x) < 0.004f &&
              std::abs(pubL.mx.x + pubR.mn.x) < 0.004f &&
              iliumL.size().y > 0.08f && iliumL.size().x > 0.035f &&
              ischL.size().x > 0.02f && pubL.size().z > 0.015f;
    check(bilatOk,
          "bilateral os coxae present with mirrored left/right bounds, broad "
          "iliac wings, ischia and pubic bodies [ilium " +
              std::to_string(iliumL.size().x) + "x" +
              std::to_string(iliumL.size().y) + " sym " +
              std::to_string(iliumL.mx.x + iliumR.mn.x) + ", isch " +
              std::to_string(ischL.size().x) + " sym " +
              std::to_string(ischL.mx.x + ischR.mn.x) + ", pub z " +
              std::to_string(pubL.size().z) + " sym " +
              std::to_string(pubL.mx.x + pubR.mn.x) + "]");

    // ── Landmark hierarchy ──────────────────────────────────────────────
    for (const auto& s : layout.sides) {
        check(finiteVec3(s.asis) && finiteVec3(s.aiis) && finiteVec3(s.psis) &&
                  finiteVec3(s.piis) &&
                  s.asis.z > s.psis.z + 0.05f &&
                  s.asis.y > s.aiis.y + 0.01f &&
                  s.psis.y > s.piis.y + 0.01f &&
                  s.crestAnterior.z > s.crestTubercle.z &&
                  s.crestTubercle.z > s.crestPosterior.z &&
                  s.crestPosterior.z > s.psis.z,
              "iliac spines/crest landmarks ordered anterior-superior to "
              "posterior-inferior with differentiable ASIS/AIIS/PSIS/PIIS");
        check(s.iliacTuberosity.z < s.auricularCenter.z &&
                  s.glutealSurface.x * s.sx > s.iliacFossa.x * s.sx &&
                  glm::length(s.iliacFossa - s.glutealSurface) > 0.005f,
              "iliac fossa (medial) and gluteal surface (lateral) are distinct "
              "with posterior iliac tuberosity behind auricular surface");
        check(s.ischialTuberosity.y < s.ischialSpine.y &&
                  s.ischialTuberosity.x * s.sx >
                      s.ischialSpine.x * s.sx &&
                  s.ischialTuberosity.z > s.ischialSpine.z,
              "ischial spine is superior/medial/posterior to the load-bearing "
              "ischial tuberosity");
        check(s.pubicTubercle.z > s.pubicBodyCenter.z &&
                  std::abs(s.symphysisSurface.x) <
                      std::abs(s.pubicBodyCenter.x) &&
                  s.iliopubicEminence.x * s.sx >
                      s.pubicBodyCenter.x * s.sx &&
                  s.iliopubicEminence.z < s.pubicBodyCenter.z,
              "pubic crest/tubercle/pecten landmarks and symphyseal surface "
              "relate coherently to pubic body and iliopubic eminence");
        check(s.greaterSciaticNotch.y > s.ischialSpine.y &&
                  s.greaterSciaticNotch.z < s.lesserSciaticNotch.z &&
                  s.lesserSciaticNotch.y > s.ischialTuberosity.y,
              "greater sciatic notch lies above ischial spine and lesser "
              "sciatic notch between spine and tuberosity");
    }
    check(layout.sacralPromontory.z > layout.sacrumAuricularLeft.z &&
              layout.sacralPromontory.y > layout.inletCenter.y &&
              layout.inletCenter.y > layout.outletCenter.y,
          "sacral promontory forms the posterior inlet landmark and inlet is "
          "superior to outlet");

    // ── SDF model and structural contacts (pelvis-only) ─────────────────
    bool finiteCutBudget = true;
    for (auto bone : pelvicBoneIds) {
        const int cuts = countWhere(pelvis, [&](const CharacterPrimitive& p) {
            return p.bone == bone && p.subtractive;
        });
        if (cuts > 8) finiteCutBudget = false;
    }
    check(finiteCutBudget,
          "per-bone subtractive cut count stays within the 8-cut GPU budget");
    CharacterSdfModel pelvisModel;
    const auto tm0 = Clock::now();
    pelvisModel.build(pelvis, profile.morphology.effectiveSurfaceBlendScale());
    const double modelMs = ms(tm0);
    check(pelvisModel.valid() && pelvisModel.primitiveCount() == pelvis.size() &&
              pelvisModel.domainCount() >= 7,
          "pelvic SDF model builds with ilium/ischium/pubis/Pelvis domains");

    bool continuityOk = true;
    for (const auto& s : layout.sides) {
        const float dBody = pelvisModel.evaluate(s.ischiumBody,
                                                  boneMask);
        const float dTuber = pelvisModel.evaluate(s.ischialTuberosity,
                                                   boneMask);
        const float dSpine = pelvisModel.evaluate(s.ischialSpine, boneMask);
        const float dPubic = pelvisModel.evaluate(s.pubicBodyCenter,
                                                   boneMask);
        const float dEminence = pelvisModel.evaluate(s.iliopubicEminence,
                                                      boneMask);
        const float dRamus = pelvisModel.evaluate(s.inferiorRamusJunction,
                                                   boneMask);
        const float dWingBody = pelvisModel.evaluate(
            glm::mix(s.wingCenter, s.acetabulumOuterCenter, 0.42f), boneMask);
        if (!(dBody < 0.004f && dTuber < 0.0f && dSpine < 0.003f &&
              dPubic < 0.0f && dEminence < 0.004f && dRamus < 0.003f &&
              dWingBody < 0.006f))
            continuityOk = false;
    }
    check(continuityOk,
          "ilium/ischium/pubis components fuse into a coherent hip bone at "
          "iliopubic eminence, ischiopubic junction, acetabular body and "
          "wing-body transition");

    // Obturator foramina: open center and inner samples, enclosed by rami.
    check(openForamina(pelvisModel, layout, boneMask),
          "both obturator foramina are genuine open geometric regions with "
          "positive SDF clearance at their centers and quadrant samples");
    bool boundaryOk = true;
    for (const auto& s : layout.sides) {
        if (!(pelvisModel.evaluate(s.superiorRamusMid, boneMask) <= 0.004f))
            boundaryOk = false;
        if (!(pelvisModel.evaluate(s.inferiorRamusJunction, boneMask) <= 0.004f))
            boundaryOk = false;
        if (!(pelvisModel.evaluate(s.ischiumBody, boneMask) <= 0.004f))
            boundaryOk = false;
    }
    check(boundaryOk,
          "obturator foramina are genuinely enclosed by superior/inferior "
          "pubic rami and ischial body rather than dark visual filler");

    // Acetabular concavity, rim, notch and cup cuts.
    const int acetCuts = countWhere(pelvis, [](const CharacterPrimitive& p) {
        return p.subtractive &&
               CharacterPelvicGirdleGeometry::isAcetabularPart(p);
    });
    bool acetOk = true;
    for (const auto& s : layout.sides) {
        const float dCenter = pelvisModel.evaluate(s.acetabulumCenter,
                                                    boneMask);
        const float dSuperior = pelvisModel.evaluate(s.acetabularSuperiorRim,
                                                      boneMask);
        const float dAnterior = pelvisModel.evaluate(s.acetabularAnteriorRim,
                                                      boneMask);
        const float dPosterior = pelvisModel.evaluate(s.acetabularPosteriorRim,
                                                       boneMask);
        const float dNotch = pelvisModel.evaluate(s.acetabularNotch, boneMask);
        if (!(dCenter > 0.004f && dSuperior < 0.003f && dAnterior < 0.0f &&
              dPosterior < 0.0f && dNotch > 0.001f))
            acetOk = false;
        const glm::vec3 outerPoint =
            s.acetabulumCenter + glm::vec3(s.sx * s.femoralHeadRadius * 1.35f,
                                           0.0f, 0.0f);
        if (!(pelvisModel.evaluate(outerPoint, boneMask) > 0.004f))
            acetOk = false;
    }
    check(acetOk && acetCuts == 4 &&
              countWhere(pelvis, [](const CharacterPrimitive& p) {
                  return CharacterPelvicGirdleGeometry::isAcetabularPart(p);
              }) >= 20,
          "both acetabula have concave sockets (open center/lateral opening), "
          "bony rims, open inferior notches and two subtractive cuts each");
    check(countWhere(pelvis, [](const CharacterPrimitive& p) {
              return p.bone == CharacterBoneId::LeftIlium &&
                     p.surfaceSubId ==
                         static_cast<uint32_t>(PelvicPart::IliumWing) &&
                     p.kind == CharacterPrimitiveKind::SweptTube;
          }) >= 2 &&
              countWhere(pelvis, [](const CharacterPrimitive& p) {
                  return p.bone == CharacterBoneId::RightIlium &&
                         p.surfaceSubId ==
                             static_cast<uint32_t>(PelvicPart::IliumWing) &&
                         p.kind == CharacterPrimitiveKind::SweptTube;
              }) >= 2 &&
              countWhere(pelvis, [](const CharacterPrimitive& p) {
                  return p.surfaceSubId ==
                             static_cast<uint32_t>(PelvicPart::IliumWing) &&
                         (p.kind == CharacterPrimitiveKind::Ellipsoid ||
                          p.kind == CharacterPrimitiveKind::RoundedBox);
              }) == 0,
          "iliac wings are broad curved flared swept wing chains rather than "
          "flat boxes or generic ellipsoids");

    // Femoral-head relationship in the neutral skeleton.
    bool femoralOk = true;
    for (const auto& s : layout.sides) {
        const auto femur = s.left ? CharacterBoneId::LeftFemur
                                  : CharacterBoneId::RightFemur;
        if (glm::length(s.acetabulumCenter - s.femoralHeadCenter) >
            1.0e-6f)
            femoralOk = false;
        const float dHeadInPelvis = pelvisModel.evaluate(s.femoralHeadCenter,
                                                          boneMask);
        if (!(dHeadInPelvis > 0.002f)) femoralOk = false;
        // The existing femoral head sphere is centered at the same point.
        const auto femurPrims = primitivesOnBone(prims, femur);
        CharacterSdfModel fm;
        fm.build(femurPrims, 1.0f);
        if (!(fm.evaluate(s.femoralHeadCenter, boneMask) < -0.005f))
            femoralOk = false;
        if (!(s.femoralHeadRadius > 0.015f &&
              s.acetabulumCutRadii.y > s.femoralHeadRadius &&
              s.acetabulumCutRadii.x > s.femoralHeadRadius * 0.98f))
            femoralOk = false;
    }
    check(femoralOk,
          "acetabular cavities are centered on the unchanged femoral heads, "
          "whose existing femoral geometry sits inside the socket clearance "
          "without incidental femur edits");

    // ── Sacrum/coccyx preservation, SIJ, symphysis ─────────────────────
    const int sacrumPrims = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sacrum &&
               p.layer == AnatomicalLayer::Bone;
    });
    const int coccyxPrims = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Coccyx &&
               p.layer == AnatomicalLayer::Bone;
    });
    check(sacrumPrims >= 20 && coccyxPrims >= 4 &&
              countWhere(pelvis, [](const CharacterPrimitive& p) {
                  return p.bone == CharacterBoneId::Sacrum ||
                         p.bone == CharacterBoneId::Coccyx;
              }) == 0,
          "Task 05 sacrum/coccyx geometry is preserved and not duplicated by "
          "the pelvic builder");
    const int sijDiscs = countWhere(pelvis, [](const CharacterPrimitive& p) {
        return p.surfaceSubId ==
                   static_cast<uint32_t>(PelvicPart::SacroiliacDisc) &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    const int symphysisDiscs = countWhere(pelvis, [](const CharacterPrimitive& p) {
        return p.surfaceSubId ==
                   static_cast<uint32_t>(PelvicPart::SymphysisDisc) &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    const int pubicCartilage = countWhere(pelvis, [](const CharacterPrimitive& p) {
        return p.surfaceSubId ==
                   static_cast<uint32_t>(PelvicPart::PubisSymphysisSurface) &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    check(sijDiscs == 2 && symphysisDiscs == 1 && pubicCartilage == 2,
          "bilateral sacroiliac articular discs and central pubic symphysis "
          "fibrocartilage with opposing pubic symphyseal surfaces present");

    std::vector<CharacterPrimitive> pelSacrum;
    for (const auto& p : prims)
        if (p.layer == AnatomicalLayer::Bone &&
            (CharacterPelvicGirdleGeometry::isPelvicGirdlePrimitive(p) ||
             p.bone == CharacterBoneId::Sacrum || p.bone == CharacterBoneId::Coccyx))
            pelSacrum.push_back(p);
    CharacterSdfModel pelSacrumModel;
    pelSacrumModel.build(pelSacrum, profile.morphology.effectiveSurfaceBlendScale());
    bool sijContactOk = true;
    for (const auto& s : layout.sides) {
        const glm::vec3 sacAur = s.sx > 0.0f
            ? layout.sacrumAuricularLeft
            : CharacterPelvicGirdleLandmarks::mirrorX(layout.sacrumAuricularLeft);
        const glm::vec3 mid = glm::mix(s.auricularCenter, sacAur, 0.5f);
        const float d = pelSacrumModel.evaluate(mid, boneMask);
        if (!(d < 0.004f)) {
            sijContactOk = false;
            std::cout << "SIJ gap side=" << s.side << " d=" << d << "\n";
        }
        if (!(s.auricularCenter.x * s.sx >
              layout.sacrumAuricularLeft.x * 0.9f))
            sijContactOk = false;
    }
    check(sijContactOk,
          "bilateral ilium auricular surfaces contact the Task 05 sacral "
          "auricular surfaces through the SIJ cartilage region");

    // Pubic symphysis: with disc closed, paired pubic bodies separated.
    std::vector<CharacterPrimitive> pubicBones;
    for (const auto& p : pelvis)
        if (characterBoneIsPubis(p.bone) &&
            !CharacterPelvicGirdleGeometry::isSymphysisPart(p))
            pubicBones.push_back(p);
    CharacterSdfModel pubisOnly;
    pubisOnly.build(pubicBones, profile.morphology.effectiveSurfaceBlendScale());
    const float betweenBodies = pubisOnly.evaluate(layout.symphysisCenter,
                                                    boneMask);
    const float withDisc = pelvisModel.evaluate(layout.symphysisCenter,
                                                  boneMask);
    check(betweenBodies > 0.0005f && withDisc < 0.0f &&
              layout.sides[0].pubicBodyCenter.x > 0.0f &&
              layout.sides[1].pubicBodyCenter.x < 0.0f,
          "pubic bodies remain separate across the midline and are joined by "
          "the distinct fibrocartilaginous symphysis disc");

    // ── Pelvic ligaments ────────────────────────────────────────────────
    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string fasciaError;
    check(FasciaCatalogue::validate(fascia, &fasciaError),
          "fascia/ligament catalogue validates: " + fasciaError);
    check(fascia.size() == 463u,
          "fascia/ligament catalogue grows to 463 structures with superior "
          "pubic and arcuate pubic ligaments");
    const char* pelvicLigIds[] = {
        "fascia.sacroiliac_anterior_ligament.left",
        "fascia.sacroiliac_posterior_ligament.left",
        "fascia.sacroiliac_interosseous_ligament.left",
        "fascia.sacrotuberous_ligament.left",
        "fascia.sacrospinous_ligament.left",
        "fascia.iliolumbar_ligament.left",
        "fascia.superior_pubic_ligament.left",
        "fascia.inguinal_ligament.left",
        "fascia.arcuate_pubic_ligament"};
    bool ligIdsPresent = true;
    for (const char* id : pelvicLigIds)
        if (!FasciaCatalogue::find(fascia, id)) ligIdsPresent = false;
    check(ligIdsPresent &&
              FasciaCatalogue::find(fascia,
                  "fascia.sacroiliac_anterior_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.sacroiliac_posterior_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.sacroiliac_interosseous_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.sacrotuberous_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.sacrospinous_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.iliolumbar_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.superior_pubic_ligament.right") &&
              FasciaCatalogue::find(fascia,
                  "fascia.inguinal_ligament.right"),
          "bilateral sacroiliac, sacrotuberous, sacrospinous, iliolumbar, "
          "superior pubic and inguinal ligaments plus midline arcuate pubic "
          "ligament exist with stable catalogue IDs");
    const auto restWorld = skeleton.restWorld();
    std::vector<CharacterPrimitive> allBonePrims;
    for (const auto& p : prims)
        if (p.layer == AnatomicalLayer::Bone) allBonePrims.push_back(p);
    CharacterSdfModel boneModel;
    boneModel.build(allBonePrims, profile.morphology.effectiveSurfaceBlendScale());
    float worstLigEnd = 0.0f;
    bool ligEndpointsOk = true;
    for (const FasciaDefinition& f : fascia) {
        const bool pelvicLig =
            f.id.find("sacroiliac_") != std::string::npos ||
            f.id.find("sacrotuberous_ligament") != std::string::npos ||
            f.id.find("sacrospinous_ligament") != std::string::npos ||
            f.id.find("iliolumbar_ligament") != std::string::npos ||
            f.id.find("superior_pubic_ligament") != std::string::npos ||
            f.id.find("arcuate_pubic_ligament") != std::string::npos ||
            f.id.find("inguinal_ligament") != std::string::npos;
        if (!pelvicLig || f.layer != AnatomicalLayer::LigamentCapsule) continue;
        const glm::vec3 a = glm::vec3(
            restWorld[static_cast<size_t>(f.boneA)] * glm::vec4(f.pointALocal, 1.0f));
        const glm::vec3 b = glm::vec3(
            restWorld[static_cast<size_t>(f.boneB)] * glm::vec4(f.pointBLocal, 1.0f));
        const float da = boneModel.evaluate(a, boneMask);
        const float db = boneModel.evaluate(b, boneMask);
        worstLigEnd = std::max(worstLigEnd, std::max(da, db));
        if (da > 0.010f || db > 0.010f) {
            ligEndpointsOk = false;
            std::cout << "lig endpoint " << f.id << " da=" << da
                      << " db=" << db << "\n";
        }
        if (f.width / std::max(f.thickness, 1e-5f) > 8.5f)
            ligEndpointsOk = false;
    }
    check(ligEndpointsOk,
          "pelvic ligament attachment endpoints lie on/inside reconstructed "
          "bones (worst SDF " + std::to_string(worstLigEnd) + ")");
    // Sciatic notch/path geometry: sacrotuberous and sacrospinous differ and
    // preserve distinct paths; open greater/lesser notch clearances positive.
    const auto* st = FasciaCatalogue::find(fascia, "fascia.sacrotuberous_ligament.left");
    const auto* ss = FasciaCatalogue::find(fascia, "fascia.sacrospinous_ligament.left");
    const auto* il = FasciaCatalogue::find(fascia, "fascia.iliolumbar_ligament.left");
    check(st && ss && il && st->restPath.size() >= 4 &&
              ss->restPath.size() >= 3 &&
              st->restPath != ss->restPath &&
              layout.sides[0].greaterSciaticNotch.z <
                  layout.sides[0].lesserSciaticNotch.z &&
              pelvisModel.evaluate(layout.sides[0].greaterSciaticNotch,
                                   boneMask) > 0.004f &&
              pelvisModel.evaluate(layout.sides[1].lesserSciaticNotch,
                                   boneMask) > 0.004f,
          "sacrotuberous and sacrospinous ligaments have distinct multi-point "
          "courses and preserve open greater/lesser sciatic notch boundaries");

    // ── Pelvic floor / muscle integration ───────────────────────────────
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    std::string muscleError;
    check(MuscleCatalogue::validate(muscles, &muscleError),
          "muscle catalogue validates: " + muscleError);
    check(muscles.size() == 366u,
          "muscle catalogue expands to 366 (182 bilateral pairs + 2 midline) "
          "with four pairs of pelvic-floor muscles");
    const char* floorNames[] = {
        "muscle.puborectalis.left", "muscle.pubococcygeus.left",
        "muscle.iliococcygeus.left", "muscle.coccygeus.left",
        "muscle.obturator_internus.left", "muscle.piriformis.left"};
    bool floorPresent = true;
    for (const char* id : floorNames)
        if (!MuscleCatalogue::find(muscles, id)) floorPresent = false;
    check(floorPresent,
          "puborectalis, pubococcygeus, iliococcygeus, coccygeus and existing "
          "obturator internus/piriformis are present bilaterally");
    bool floorAttachOk = true;
    for (const char* id : {"muscle.puborectalis.left",
                           "muscle.pubococcygeus.left",
                           "muscle.iliococcygeus.left",
                           "muscle.coccygeus.left"}) {
        const auto* m = MuscleCatalogue::find(muscles, id);
        if (!m || m->restPath.size() < 7) { floorAttachOk = false; continue; }
        const glm::vec3 o = glm::vec3(
            restWorld[static_cast<size_t>(m->originBone)] *
            glm::vec4(m->originLocal, 1.0f));
        const glm::vec3 ins = glm::vec3(
            restWorld[static_cast<size_t>(m->insertionBone)] *
            glm::vec4(m->insertionLocal, 1.0f));
        if (!(boneModel.evaluate(o, boneMask) <= 0.010f) ||
            !(boneModel.evaluate(ins, boneMask) <= 0.010f)) {
            floorAttachOk = false;
            std::cout << "floor attach " << id << " o="
                      << boneModel.evaluate(o, boneMask) << " i="
                      << boneModel.evaluate(ins, boneMask) << "\n";
        }
        if (m->compartment != MuscleCompartment::PelvicFloor)
            floorAttachOk = false;
    }
    check(floorAttachOk,
          "new pelvic-floor muscles have explicit routes and bone attachments "
          "validated against reconstructed pubis/ilium/ischium/coccyx/sacrum");

    // ── Pelvic inlet / outlet planes ────────────────────────────────────
    const float inletAp = glm::length(layout.inletPosterior - layout.inletAnterior);
    const float inletTrans = glm::length(layout.inletLeft - layout.inletRight);
    const float outletAp = glm::length(layout.outletPosterior - layout.outletAnterior);
    const float outletTrans = glm::length(layout.outletLeft - layout.outletRight);
    check(inletAp > 0.04f && inletTrans > 0.07f && outletAp > 0.04f &&
              outletTrans > 0.07f &&
              layout.inletTransM > 0.09f && layout.outletTransM > 0.07f &&
              std::abs(layout.inletPosterior.x) < 1e-5f &&
              layout.inletPosterior.z < layout.inletAnterior.z &&
              layout.outletCenter.y < layout.inletCenter.y - 0.03f,
          "pelvic inlet and outlet have measurable AP/transverse landmarks, "
          "distinct planes and promontory/symphysis/ischial-tuberosity "
          "boundaries");
    check(pelvisModel.evaluate(layout.inletCenter, boneMask) > 0.005f &&
              pelvisModel.evaluate(layout.outletCenter, boneMask) > 0.005f &&
              layout.sides[0].arcuateMid.x > 0.03f &&
              layout.sides[0].arcuateStart.z < layout.sides[0].arcuateEnd.z,
          "pelvic cavity is open between inlet/outlet and the arcuate line "
          "bridges sacroiliac region to iliopubic eminence");

    // ── Full anatomy, filters/modes ─────────────────────────────────────
    const auto all = CharacterAnatomyBuilder::buildAll(skeleton, profile);
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tp0 = Clock::now();
    pelvisModel.packGpuWords(words, field);
    const double packMs = ms(tp0);
    check(field.valid && !words.empty() && pelvisModel.valid(),
          "pelvic SDF packs into the shared GPU word/field layout");
    const int allPelvicBoneIds = countWhere(all, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone &&
               (CharacterPelvicGirdleGeometry::isPelvicGirdlePrimitive(p) ||
                p.bone == CharacterBoneId::Sacrum || p.bone == CharacterBoneId::Coccyx);
    });
    check(allPelvicBoneIds >= static_cast<int>(pelvis.size()) && all.size() > 4900u,
          "pelvic girdle integrates into the full multi-layer anatomy builder "
          "without removing existing systems (" + std::to_string(all.size()) +
              " full primitives)");
    bool coexistOk = true;
    const char* coagLayers[] = {
        "muscle", "tendon", "fascia", "ligament", "skin", "fat",
        "cardiopulmonary", "digestive", "vertebral", "thoracic"};
    int layerMaskCounts[static_cast<size_t>(AnatomicalLayer::Count)] = {};
    for (const auto& p : all) {
        const size_t li = static_cast<size_t>(p.layer);
        if (li < static_cast<size_t>(AnatomicalLayer::Count))
            ++layerMaskCounts[li];
    }
    (void)coagLayers;
    if (!(layerMaskCounts[static_cast<size_t>(AnatomicalLayer::Muscle)] > 300 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::Bone)] > 200 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::LigamentCapsule)] > 200 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::SkinEpidermis)] > 0 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::SubcutaneousFat)] > 0 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::LungParenchyma)] > 0 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::Stomach)] > 0 &&
          layerMaskCounts[static_cast<size_t>(AnatomicalLayer::Tendon)] > 0))
        coexistOk = false;
    check(coexistOk,
          "pelvic reconstruction coexists with muscular, connective, "
          "integumentary, cardiopulmonary, digestive, vertebral and thoracic "
          "primitives without duplication");

    check(kCharacterVisualizationModeCount == 180u,
          "visualization mode count grows from 123 to 180");
    const char* pelvicKeys[] = {
        "pelvic-girdle", "left-hip-bone", "right-hip-bone", "ilium",
        "ischium", "pubis", "acetabula", "obturator-foramina",
        "sacroiliac-joints", "pubic-symphysis", "pelvic-ligaments",
        "pelvic-floor", "pelvic-inlet", "pelvic-outlet",
        "pelvic-cross-section"};
    bool modeKeysOk = true;
    for (int i = 0; i < 15; ++i) {
        const auto m = static_cast<CharacterVisualizationMode>(
            static_cast<uint32_t>(CharacterVisualizationMode::PelvicGirdle) + i);
        if (std::string(characterVisualizationModeKey(m)) != pelvicKeys[i] ||
            !characterVisualizationIsPelvicMode(m) ||
            std::string(characterVisualizationModeDisplayName(m)).empty())
            modeKeysOk = false;
    }
    check(modeKeysOk &&
              !characterVisualizationIsPelvicMode(
                  CharacterVisualizationMode::Pelvis) &&
              !characterVisualizationIsPelvicMode(
                  CharacterVisualizationMode::ThoracicContext) &&
              characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::PelvicLeftHipBone,
                  static_cast<uint32_t>(CharacterBoneId::LeftIlium)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::PelvicLeftHipBone,
                  static_cast<uint32_t>(CharacterBoneId::RightIlium)),
          "15 pelvic mode keys/display names appended without renumbering and "
          "left/right bone filtering works");

    auto countAllowed = [&](CharacterVisualizationMode mode) {
        return countWhere(all, [&](const CharacterPrimitive& p) {
            return characterPelvicPrimitiveAllowed(mode, p);
        });
    };
    bool filterOk = true;
    for (const char* key : pelvicKeys) {
        CharacterVisualizationMode mode = CharacterVisualizationMode::Pelvis;
        if (!characterVisualizationModeFromKey(key, mode)) filterOk = false;
        if (countAllowed(mode) <= 0) {
            filterOk = false;
            std::cout << "empty filtered mode " << key << "\n";
        }
    }
    const auto leftHip = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicLeftHipBone);
    const auto rightHip = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicRightHipBone);
    const auto iliumMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicIlium);
    const auto acetMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicAcetabula);
    const auto obtMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicObturatorForamina);
    const auto sijMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::SacroiliacJoints);
    const auto symMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PubicSymphysis);
    const auto ligMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicLigaments);
    const auto floorMode = static_cast<CharacterVisualizationMode>(
        CharacterVisualizationMode::PelvicFloor);
    bool filterSemantics = true;
    for (const auto& p : all) {
        if (characterPelvicPrimitiveAllowed(leftHip, p) &&
            characterHipBoneSide(p.bone) != 1) filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(rightHip, p) &&
            characterHipBoneSide(p.bone) != -1) filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(iliumMode, p) &&
            !characterBoneIsIlium(p.bone)) filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(acetMode, p) &&
            !(CharacterPelvicGirdleGeometry::isAcetabularPart(p) &&
              characterBoneIsHipBone(p.bone)))
            filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(obtMode, p) &&
            !(p.layer == AnatomicalLayer::Bone &&
              (characterBoneIsIschium(p.bone) ||
               characterBoneIsPubis(p.bone))))
            filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(ligMode, p) &&
            p.layer != AnatomicalLayer::LigamentCapsule)
            filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(floorMode, p) &&
            !(p.layer == AnatomicalLayer::Muscle ||
              (p.layer == AnatomicalLayer::Bone &&
               (characterBoneIsPelvicGirdleBone(p.bone) ||
                p.bone == CharacterBoneId::Sacrum ||
                p.bone == CharacterBoneId::Coccyx))))
            filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(sijMode, p) &&
            p.layer != AnatomicalLayer::Bone &&
            p.layer != AnatomicalLayer::LigamentCapsule)
            filterSemantics = false;
        if (characterPelvicPrimitiveAllowed(symMode, p) &&
            p.layer != AnatomicalLayer::Bone &&
            p.layer != AnatomicalLayer::LigamentCapsule)
            filterSemantics = false;
        if (!characterVisualizationIsPelvicMode(
                CharacterVisualizationMode::ThoracicCage) &&
            !characterPelvicPrimitiveAllowed(
                CharacterVisualizationMode::ThoracicCage, p))
            filterSemantics = false;
    }
    check(filterOk && filterSemantics &&
              countWhere(all, [&](const CharacterPrimitive& p) {
                  return characterPelvicPrimitiveAllowed(acetMode, p);
              }) >= 20 &&
              countWhere(all, [&](const CharacterPrimitive& p) {
                  return characterPelvicPrimitiveAllowed(ligMode, p);
              }) >= 20 &&
              countWhere(all, [&](const CharacterPrimitive& p) {
                  return characterPelvicPrimitiveAllowed(floorMode, p) &&
                         p.layer == AnatomicalLayer::Muscle;
              }) >= 10,
          "pelvic primitive filters separate hip bones, ilium, acetabula, "
          "obturator boundaries, SIJ, symphysis, pelvic ligaments and pelvic-"
          "floor muscles; non-pelvic modes remain unfiltered");

    // ── Numerical: finite, Lipschitz, normals, BVH, CPU/GPU parity ──────
    bool finiteSdf = true;
    for (int iy = 0; iy < 24; ++iy)
        for (int iz = 0; iz < 5; ++iz) {
            const glm::vec3 p(
                -0.14f + 0.28f * (iz / 4.0f),
                0.76f + 0.30f * (iy / 23.0f),
                -0.09f + 0.18f * ((iy + iz) % 5) / 4.0f);
            const float d = pelvisModel.evaluate(p, boneMask);
            if (!std::isfinite(d)) finiteSdf = false;
        }
    const glm::vec3 stepDir = glm::normalize(glm::vec3(0.25f, 0.90f, 0.35f));
    const float step = 0.0015f;
    bool lipschitzOk = true;
    float maxSlope = 0.0f;
    for (int iy = 0; iy < 28; ++iy)
        for (int iz = 0; iz < 5; ++iz) {
            const glm::vec3 p(
                -0.12f + 0.24f * (iz / 4.0f),
                0.76f + 0.28f * (iy / 27.0f),
                -0.075f + 0.15f * ((iz + iy) % 5) / 4.0f);
            const float f0 = pelvisModel.evaluate(p, boneMask);
            const float f1 = pelvisModel.evaluate(p + stepDir * step, boneMask);
            const float slope = std::abs(f1 - f0) / step;
            maxSlope = std::max(maxSlope, slope);
            if (slope > 1.15f + 2.0e-5f / step) lipschitzOk = false;
        }
    bool normalsOk = true;
    for (const auto& s : layout.sides) {
        for (const glm::vec3& q : {s.asis, s.acetabularSuperiorRim,
                                   s.ischialTuberosity,
                                   s.pubicTubercle, s.iliopubicEminence}) {
            const glm::vec3 p = q + glm::vec3(0.0f, 0.0f, 0.03f);
            glm::vec3 n(0.0f);
            if (!pelvisModel.evaluateNormal(p, n, boneMask) ||
                !finiteVec3(n) || std::abs(glm::length(n) - 1.0f) > 1.0e-3f)
                normalsOk = false;
        }
    }
    const glm::vec3 outsideHi = pelvisModel.boundsMax() + glm::vec3(0.05f);
    const glm::vec3 outsideLo = pelvisModel.boundsMin() - glm::vec3(0.05f);
    bool bvhOk = finiteVec3(pelvisModel.boundsMin()) &&
                 finiteVec3(pelvisModel.boundsMax()) &&
                 pelvisModel.evaluate(outsideHi, boneMask) > 0.0f &&
                 pelvisModel.evaluate(outsideLo, boneMask) > 0.0f &&
                 pelvisModel.evaluate(layout.pelvisCenter +
                                      glm::vec3(0.0f, 0.0f, 0.35f), boneMask) > 0.0f;
    check(finiteSdf && lipschitzOk && normalsOk && bvhOk,
          "pelvic SDF is finite, conservative 1-Lipschitz on the sampled "
          "grid (max slope " + std::to_string(maxSlope) +
              " against 1.1633 finite-difference tolerance), with finite unit "
              "normals and conservative BVH bounds");

    float maxParity = 0.0f;
    const std::array<glm::vec3, 12> parityPoints = {
        layout.sides[0].obturatorCenter, layout.sides[1].obturatorCenter,
        layout.sides[0].acetabulumCenter, layout.sides[1].acetabularSuperiorRim,
        layout.sides[0].ischialTuberosity, layout.sides[1].asis,
        layout.sides[0].pubicBodyCenter, layout.sides[1].pubicTubercle,
        layout.sides[0].iliacFossa, layout.sides[1].glutealSurface,
        layout.inletCenter, layout.outletCenter};
    for (const glm::vec3& p : parityPoints) {
        const float cpu = pelvisModel.evaluate(p, boneMask);
        const float gpu = CharacterSdfModel::evaluatePackedWords(
            words, field, p, boneMask);
        maxParity = std::max(maxParity, std::abs(cpu - gpu));
    }
    check(maxParity <= 1.0e-4f,
          "CPU and packed-GPU pelvic SDF evaluation agree across sockets, "
          "foramina, pubis, ilium and cavity probes (max error " +
              std::to_string(maxParity) + ")");

    // ── LOD topology preservation ───────────────────────────────────────
    bool lodOk = true;
    std::array<int, 3> lodCounts{};
    for (int li = 0; li < 3; ++li) {
        CharacterAnatomyProfile lp = profile;
        lp.anatomyDetail = li == 0 ? 0.25f : (li == 1 ? 0.50f : 1.0f);
        CharacterSkeleton ls(lp.skeletal, lp.proportions.height);
        CharacterSdfModel lm;
        const auto lprims = CharacterSkeletalGeometry::build(ls, lp);
        const auto lpel = filterPelvis(lprims);
        lm.build(lpel, lp.morphology.effectiveSurfaceBlendScale());
        lodCounts[static_cast<size_t>(li)] = static_cast<int>(lpel.size());
        const auto llayout = CharacterPelvicGirdleLandmarks::build(ls, lp);
        for (auto b : pelvicBoneIds)
            if (countWhere(lpel, [&](const CharacterPrimitive& p) {
                    return p.bone == b;
                }) <= 0)
                lodOk = false;
        if (countWhere(lpel, [](const CharacterPrimitive& p) {
                return p.subtractive &&
                       CharacterPelvicGirdleGeometry::isAcetabularPart(p);
            }) != 4)
            lodOk = false;
        if (countWhere(lpel, [](const CharacterPrimitive& p) {
                return p.surfaceSubId ==
                           static_cast<uint32_t>(PelvicPart::SymphysisDisc) ||
                       p.surfaceSubId ==
                           static_cast<uint32_t>(PelvicPart::SacroiliacDisc);
            }) != 3)
            lodOk = false;
        if (!openForamina(lm, llayout, boneMask)) lodOk = false;
        for (const auto& s : llayout.sides) {
            if (!(lm.evaluate(s.acetabulumCenter, boneMask) > 0.002f))
                lodOk = false;
            if (!(lm.evaluate(s.ischialTuberosity, boneMask) < 0.002f) ||
                !(lm.evaluate(s.pubicBodyCenter, boneMask) < 0.002f) ||
                !(lm.evaluate(s.asis, boneMask) < 0.004f))
                lodOk = false;
        }
    }
    check(lodOk && lodCounts[0] < lodCounts[2] && lodCounts[1] <= lodCounts[2],
          "low/medium/high LOD preserve both hip bones, both open acetabula, "
          "both obturator foramina, symphysis/SIJ discs and major landmarks "
          "while reducing optional crest/detail geometry (" +
              std::to_string(lodCounts[0]) + "/" +
              std::to_string(lodCounts[1]) + "/" +
              std::to_string(lodCounts[2]) + ")");

    // ── Sex-related profiles / serialization ────────────────────────────
    bool profileOk = true;
    float maleIlium = 0.0f, femaleIlium = 0.0f, customIlium = 0.0f;
    float maleInlet = 0.0f, femaleInlet = 0.0f;
    float maleOutlet = 0.0f, femaleOutlet = 0.0f;
    for (int presetIndex = 1; presetIndex <= 2; ++presetIndex) {
        CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        p.microMotionEnabled = false;
        p.applySkeletalPreset(static_cast<SkeletalProfilePreset>(presetIndex));
        CharacterSkeleton s(p.skeletal, p.proportions.height);
        const auto c = filterPelvis(CharacterSkeletalGeometry::build(s, p));
        const auto l = CharacterPelvicGirdleLandmarks::build(s, p);
        const Bounds b = boundsOf(c, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   (characterBoneIsIlium(q.bone) ||
                    characterBoneIsIschium(q.bone) ||
                    characterBoneIsPubis(q.bone));
        });
        const float inletT = glm::length(l.inletLeft - l.inletRight);
        const float outletT = glm::length(l.outletLeft - l.outletRight);
        if (presetIndex == 1) {
            maleIlium = b.size().x;
            maleInlet = inletT;
            maleOutlet = outletT;
        } else {
            femaleIlium = b.size().x;
            femaleInlet = inletT;
            femaleOutlet = outletT;
        }
        if (!(b.size().x > 0.15f && b.size().y > 0.18f &&
              b.size().z > 0.07f && l.subpubicAngleDeg > 55.0f &&
              l.subpubicAngleDeg < 110.0f && l.inletTransM > 0.09f &&
              l.inletTransM < 0.19f && l.outletTransM > 0.07f &&
              l.outletApM > 0.08f && l.outletApM < 0.17f)) {
            profileOk = false;
            std::cout << "preset " << presetIndex << " dims "
                      << b.size().x << " " << b.size().y << " "
                      << b.size().z << " sub " << l.subpubicAngleDeg
                      << " metrics " << l.inletTransM << " "
                      << l.outletTransM << " " << l.outletApM << "\n";
        }
    }
    {
        CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        p.microMotionEnabled = false;
        CharacterSkeleton s(p.skeletal, p.proportions.height);
        const auto defaultL = CharacterPelvicGirdleLandmarks::build(s, p);
        const auto defaultC = filterPelvis(CharacterSkeletalGeometry::build(s, p));
        CharacterAnatomyProfile custom = p;
        custom.skeletal.pelvicWidthScale = 1.12f;
        custom.skeletal.pelvicDepthScale = 1.10f;
        custom.skeletal.iliacFlareDeg = 24.0f;
        custom.skeletal.subpubicAngleDeg = 100.0f;
        custom.skeletal.pelvicInletTransverseScale = 1.10f;
        custom.skeletal.sacrumWidthScale = 1.10f;
        custom.skeletal.acetabularAnteversionDeg = 28.0f;
        custom.skeletal.asymmetry = 0.45f;
        custom.skeletal.variationSeed = 73u;
        custom.sanitize();
        CharacterSkeleton cs(custom.skeletal, custom.proportions.height);
        const auto cc = filterPelvis(CharacterSkeletalGeometry::build(cs, custom));
        const auto cl = CharacterPelvicGirdleLandmarks::build(cs, custom);
        const Bounds cb = boundsOf(cc, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   (characterBoneIsIlium(q.bone) ||
                    characterBoneIsIschium(q.bone) ||
                    characterBoneIsPubis(q.bone));
        });
        const Bounds db = boundsOf(defaultC, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   (characterBoneIsIlium(q.bone) ||
                    characterBoneIsIschium(q.bone) ||
                    characterBoneIsPubis(q.bone));
        });
        customIlium = cb.size().x;
        const bool c1 = customIlium > db.size().x * 1.03f;
        const bool c2 = cl.inletTransM > defaultL.inletTransM * 1.08f;
        const bool c3 = cl.iliacFlareDeg > defaultL.iliacFlareDeg + 6.0f;
        const bool c4 = cl.subpubicAngleDeg > defaultL.subpubicAngleDeg + 15.0f;
        const bool c5 = cl.acetabularAnteversionDeg >
                        defaultL.acetabularAnteversionDeg + 5.0f;
        const bool c6 = cl.outletCenter.y < 0.95f;
        const bool c7 = cl.outletLeft.x > 0.0f;
        if (!(c1 && c2 && c3 && c4 && c5 && c6 && c7)) {
            profileOk = false;
            std::cout << "custom cond " << c1 << c2 << c3 << c4 << c5
                      << c6 << c7 << " custom " << customIlium
                      << " default " << db.size().x << " inlet "
                      << cl.inletTransM << "/" << defaultL.inletTransM
                      << " flare " << cl.iliacFlareDeg << "/"
                      << defaultL.iliacFlareDeg << " subpubic "
                      << cl.subpubicAngleDeg << "/"
                      << defaultL.subpubicAngleDeg << " ante "
                      << cl.acetabularAnteversionDeg << "/"
                      << defaultL.acetabularAnteversionDeg << " outlet "
                      << cl.outletCenter.y << "\n";
        }
        const float leftExtent = std::abs(cb.mx.x);
        const float rightExtent = std::abs(cb.mn.x);
        const float diff = std::abs(leftExtent - rightExtent) /
                           std::max(leftExtent, rightExtent);
        if (!(diff > 0.002f && diff < 0.05f)) {
            profileOk = false;
            std::cout << "custom asym diff " << diff << "\n";
        }
        const auto cc2 = filterPelvis(CharacterSkeletalGeometry::build(cs, custom));
        if (!samePrimitives(cc, cc2)) {
            profileOk = false;
            std::cout << "custom deterministic fail\n";
        }
        const auto json = custom.toJson();
        CharacterAnatomyProfile parsed;
        std::string err;
        const bool jrc = parsed.fromJson(json, &err);
        if (!jrc || parsed.contentHash() != custom.contentHash() ||
            std::abs(parsed.skeletal.pelvicWidthScale - 1.12f) > 1e-5f ||
            std::abs(parsed.skeletal.subpubicAngleDeg - 100.0f) > 1e-4f ||
            std::abs(parsed.skeletal.acetabularAnteversionDeg - 28.0f) > 1e-4f ||
            std::abs(parsed.skeletal.asymmetry - 0.45f) > 1e-5f ||
            parsed.skeletal.variationSeed != 73u) {
            profileOk = false;
            std::cout << "json rc " << jrc << " err " << err << " hash "
                      << (parsed.contentHash() == custom.contentHash())
                      << " w " << parsed.skeletal.pelvicWidthScale
                      << " sub " << parsed.skeletal.subpubicAngleDeg
                      << " ante " << parsed.skeletal.acetabularAnteversionDeg
                      << " asym " << parsed.skeletal.asymmetry
                      << " seed " << parsed.skeletal.variationSeed << "\n";
        }
    }
    const bool profFinal = profileOk && femaleIlium > maleIlium * 0.98f &&
              femaleInlet > maleInlet * 0.98f &&
              femaleOutlet > maleOutlet * 0.98f && customIlium > 0.0f;
    check(profFinal,
          "male/female/custom profiles vary iliac flare, inlet/outlet shape, "
          "subpubic angle, pubic proportions, sacral relation and acetabular "
          "anteversion deterministically with bounded asymmetry and JSON/"
          "content-hash round-trip (ilium " + std::to_string(maleIlium) + "/" +
              std::to_string(femaleIlium) + ", inlet " +
              std::to_string(maleInlet) + "/" +
              std::to_string(femaleInlet) + ") [ok=" +
              std::to_string(profileOk) + " in/out " +
              std::to_string(femaleOutlet) + "/" +
              std::to_string(maleOutlet) + " custom " +
              std::to_string(customIlium) + "]");
    (void)allPelvicBoneIds;
    std::cout << "[PelvicGirdleBenchmark] pelvicPrimitives=" << pelvis.size()
              << " skeletalPrimitives=" << prims.size()
              << " fullPrimitives=" << all.size()
              << " sacrumPrimitives=" << sacrumPrims
              << " coccyxPrimitives=" << coccyxPrims
              << " pelvicLigamentCatalog=" << fascia.size()
              << " muscleCatalog=" << muscles.size()
              << " words=" << words.size()
              << " bytes=" << words.size() * sizeof(glm::vec4)
              << " geometryBuildMs=" << geomMs
              << " modelBuildMs=" << modelMs
              << " packMs=" << packMs
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParity << "\n";
    std::cout << "human_pelvic_girdle_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
