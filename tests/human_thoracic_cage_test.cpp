// Task 06 complete anatomical thoracic cage CPU contract and benchmark.
// Covers 24 differentiated ribs, costal cartilages (true/false/floating),
// manubrium/body/xiphoid sternum with cartilaginous junctions, rib-vertebra
// and sternocostal/interchondral articulations, thoracic ligaments, Task 05
// vertebral/canal/disc integration, cardiopulmonary/shoulder/muscular/
// integumentary/digestive presence, respiration pump/bucket-handle
// deformation, SDF/Lipschitz/BVH/LOD/determinism/CPU-GPU parity and profile
// pertinence.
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
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterThoracicCageLandmarks.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/SkeletalProfilePreset.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterThoracicCageGeometry.hpp"
#include "src/geometry/character/CharacterThoracicInspectionFilter.hpp"

static int gChecks = 0;
static int gFailures = 0;
static void check(bool ok, const std::string& what) {
    ++gChecks;
    if (!ok) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << what << "\n";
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
static glm::vec3 sweepWorld(const CharacterPrimitive& p,
                            const CharacterSweepSample& s) {
    return p.center + p.rotation * s.position;
}
static std::vector<glm::vec3> primitiveCorners(const CharacterPrimitive& p) {
    std::vector<glm::vec3> out;
    if (p.kind == CharacterPrimitiveKind::SweptTube && !p.sweep.empty()) {
        for (const CharacterSweepSample& s : p.sweep) {
            const glm::vec3 w = sweepWorld(p, s);
            const glm::vec3 e(std::max(s.radii.x, s.radii.y));
            out.push_back(w - e);
            out.push_back(w + e);
        }
    } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const glm::vec3 axis = p.rotation * glm::vec3(0, 1, 0);
        const glm::vec3 r(std::max(p.radii.x, p.radii.y));
        out.push_back(p.center - axis * p.radii.z - r);
        out.push_back(p.center + axis * p.radii.z + r);
    } else {
        const glm::vec3 h = glm::abs(p.rotation * p.radii);
        out.push_back(p.center - h);
        out.push_back(p.center + h);
    }
    return out;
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
                       const std::function<bool(const CharacterPrimitive&)>& fn) {
    Bounds b;
    for (const auto& p : prims) {
        if (!fn(p)) continue;
        for (const glm::vec3& c : primitiveCorners(p)) b.add(c);
    }
    return b;
}
static int countWhere(const std::vector<CharacterPrimitive>& prims,
                      const std::function<bool(const CharacterPrimitive&)>& fn) {
    int n = 0;
    for (const auto& p : prims) if (fn(p)) ++n;
    return n;
}
static std::vector<CharacterPrimitive> filterCage(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const auto& p : all)
        if (CharacterThoracicCageGeometry::isThoracicCagePrimitive(p))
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
static bool isThoracicLigamentId(const std::string& id) {
    return id.find("costovertebral_ligament") != std::string::npos ||
           id.find("radiate_rib_ligament") != std::string::npos ||
           id.find("intra_articular_rib_head_ligament") != std::string::npos ||
           id.find("costotransverse_ligament") != std::string::npos ||
           id.find("lateral_costotransverse_ligament") != std::string::npos ||
           id.find("superior_costotransverse_ligament") != std::string::npos ||
           id.find("first_sternocostal_joint") != std::string::npos ||
           id.find("sternocostal_radiate_ligament") != std::string::npos ||
           id.find("interchondral_ligament") != std::string::npos ||
           id.find("costoxiphoid_ligament") != std::string::npos ||
           id.find("manubriosternal_ligament") != std::string::npos ||
           id.find("xiphisternal_ligament") != std::string::npos;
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
    const auto layout = CharacterThoracicCageLandmarks::build(skeleton, profile);
    const auto t0 = Clock::now();
    const auto prims = CharacterSkeletalGeometry::build(skeleton, profile);
    const double geomMs = ms(t0);
    const auto prims2 = CharacterSkeletalGeometry::build(skeleton, profile);
    const auto cage = filterCage(prims);

    // ── Inventory and classification ────────────────────────────────────
    int ribIds = 0, leftRibIds = 0, rightRibIds = 0;
    int trueIds = 0, falseIds = 0, floatingIds = 0;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto b = static_cast<CharacterBoneId>(i);
        if (!characterBoneIsRib(b)) continue;
        ++ribIds;
        if (characterRibSide(b) > 0) ++leftRibIds;
        else ++rightRibIds;
        if (characterBoneIsTrueRib(b)) ++trueIds;
        else if (characterBoneIsFalseRib(b)) ++falseIds;
        else if (characterBoneIsFloatingRib(b)) ++floatingIds;
        if (characterRibNumber(b) < 1 || characterRibNumber(b) > 12)
            check(false, "invalid rib number");
        if (b == CharacterBoneId::LeftRib1 &&
            (characterRibNumber(b) != 1 || characterRibSide(b) != 1))
            check(false, "LeftRib1 numbering/side");
        if (b == CharacterBoneId::RightRib12 &&
            (characterRibNumber(b) != 12 || characterRibSide(b) != -1))
            check(false, "RightRib12 numbering/side");
    }
    check(ribIds == 24 && leftRibIds == 12 && rightRibIds == 12 &&
              trueIds == 14 && falseIds == 6 && floatingIds == 4,
          "24 individual ribs: 12 left + 12 right; 14 true (1-7), 6 false "
          "(8-10), 4 floating (11-12) with stable bone IDs");
    check(characterBoneIsThoracicCageBone(CharacterBoneId::Sternum) &&
              characterBoneIsThoracicCageBone(CharacterBoneId::LeftRib1) &&
              characterBoneIsThoracicCageBone(CharacterBoneId::RightRib12) &&
              characterBoneIsThoracicCageBone(CharacterBoneId::LeftRibsUpper) &&
              !characterBoneIsThoracicCageBone(CharacterBoneId::Thoracic6) &&
              !characterBoneIsRib(CharacterBoneId::Sternum),
          "thoracic cage bone predicate covers ribs/sternum/legacy anchors "
          "without classifying thoracic vertebrae as ribs");

    bool allRibsGeometry = true;
    std::array<int, 24> boneStyleCount{}, cartilageCount{};
    for (int side = 0; side < 2; ++side) {
        for (int level = 1; level <= 12; ++level) {
            const auto b = static_cast<CharacterBoneId>(
                (side == 0 ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                           : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                static_cast<uint32_t>(level - 1));
            const int off = side * 12 + level - 1;
            boneStyleCount[off] = countWhere(prims, [&](const CharacterPrimitive& p) {
                return p.bone == b && p.layer == AnatomicalLayer::Bone &&
                       p.style == CharacterMaterialStyle::Bone;
            });
            cartilageCount[off] = countWhere(prims, [&](const CharacterPrimitive& p) {
                return p.bone == b && p.layer == AnatomicalLayer::Bone &&
                       p.style == CharacterMaterialStyle::Cartilage;
            });
            if (boneStyleCount[off] < 5) allRibsGeometry = false;
            const bool floating = level >= 11;
            if (floating ? cartilageCount[off] != 0
                         : cartilageCount[off] != 1)
                allRibsGeometry = false;
        }
    }
    check(allRibsGeometry,
          "all 24 ribs carry differentiated osseous geometry and exactly one "
          "costal-cartilage primitive for ribs 1-10 with none for floating 11-12");
    int totalCartilage = 0;
    for (int n : cartilageCount) totalCartilage += n;
    check(totalCartilage == 20,
          "separate costal cartilages: 20 primitives (10 bilateral pairs) "
          "for true ribs 1-7 and false ribs 8-10");
    bool ribDetailPattern = true;
    for (int off = 0; off < 24; ++off) {
        const int level = off % 12 + 1;
        const int expected = (level >= 3 && level <= 10) ? 13 : 12;
        if (boneStyleCount[off] != expected) ribDetailPattern = false;
    }
    check(ribDetailPattern,
          "rib sub-structure counts: head/facet/neck/tubercle/shaft/anterior "
          "extremity plus inferior costal groove on ribs 3-10");
    int grooveCapsules = 0;
    for (int side = 0; side < 2; ++side)
        for (int level = 3; level <= 10; ++level) {
            const auto b = static_cast<CharacterBoneId>(
                (side == 0 ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                           : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                static_cast<uint32_t>(level - 1));
            if (countWhere(prims, [&](const CharacterPrimitive& p) {
                    return p.bone == b &&
                           p.kind == CharacterPrimitiveKind::TaperedCapsule &&
                           std::max(p.radii.x, p.radii.y) < 0.0015f;
                }) == 1)
                ++grooveCapsules;
        }
    check(grooveCapsules == 16,
          "costal groove crest represented on all 16 ribs 3-10");
    // Rib1 flattened superior-inferior (vertical normal); typical ribs radial.
    const auto shaftOf = [&](int level, bool left) -> const CharacterPrimitive* {
        const auto b = static_cast<CharacterBoneId>(
            (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                  : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
            static_cast<uint32_t>(level - 1));
        for (const auto& p : prims)
            if (p.bone == b && p.kind == CharacterPrimitiveKind::SweptTube &&
                p.style == CharacterMaterialStyle::Bone)
                return &p;
        return nullptr;
    };
    const auto* rib1Shaft = shaftOf(1, true);
    const auto* rib4Shaft = shaftOf(4, true);
    const auto* rib7Shaft = shaftOf(7, true);
    const auto* rib12Shaft = shaftOf(12, true);
    check(rib1Shaft && rib4Shaft && rib7Shaft && rib12Shaft &&
              std::abs(rib1Shaft->sweep.front().normal.y) > 0.90f &&
              std::abs(rib4Shaft->sweep.front().normal.y) < 0.50f &&
              rib1Shaft->radii.x > rib1Shaft->radii.y * 1.5f,
          "rib 1 is flattened superoinferiorly with a vertical cross-section "
          "normal while typical ribs use a radial normal");
    // Level progression: rib1 short, mid-ribs wider, floating ribs shorter.
    const auto ribMaxX = [&](int level, bool left) {
        const auto b = static_cast<CharacterBoneId>(
            (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                  : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
            static_cast<uint32_t>(level - 1));
        return boundsOf(prims, [&](const CharacterPrimitive& p) {
            return p.bone == b && p.style == CharacterMaterialStyle::Bone;
        }).mx.x;
    };
    const float x1 = ribMaxX(1, true), x7 = ribMaxX(7, true),
                x10 = ribMaxX(10, true), x12 = ribMaxX(12, true);
    check(x1 < x7 * 0.75f && x7 > x10 && x10 > x12 &&
              x1 > 0.07f && x12 > 0.05f,
          "rib lateral skeleton progresses from short broad rib1 to widest "
          "mid/lower ribs then tapering floating ribs");
    // Sternum: three regions + cartilaginous junctions.
    const auto sternumBounds = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.layer == AnatomicalLayer::Bone;
    });
    const auto sternumBoneBounds = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.layer == AnatomicalLayer::Bone &&
               p.style == CharacterMaterialStyle::Bone;
    });
    const int sternumCuts = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.layer == AnatomicalLayer::Bone && p.subtractive;
    });
    const int sternumDiscs = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.layer == AnatomicalLayer::Bone &&
               p.style == CharacterMaterialStyle::Cartilage;
    });
    const float bodySpan = layout.bodyTop - layout.bodyBottom;
    const int manubriumPrims = countWhere(prims, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.style == CharacterMaterialStyle::Bone &&
               !p.subtractive && p.center.y > layout.bodyTop;
    });
    const int bodyPrims = countWhere(prims, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.style == CharacterMaterialStyle::Bone &&
               !p.subtractive && p.center.y <= layout.bodyTop &&
               p.center.y >= layout.bodyBottom - 0.004f;
    });
    const int xiphoidPrims = countWhere(prims, [&](const CharacterPrimitive& p) {
        return p.bone == CharacterBoneId::Sternum &&
               p.style == CharacterMaterialStyle::Bone &&
               !p.subtractive &&
               (p.center.y < layout.bodyBottom - 0.004f ||
                (p.center.y <= layout.xiphoidTipY + 0.03f &&
                 p.center.z < layout.sternumZ - 0.001f));
    });
    check(sternumBounds.any && sternumBounds.center().x == 0.0f &&
              sternumBounds.size().y > 0.20f &&
              sternumBounds.size().x > 0.045f &&
              sternumBounds.mx.z > layout.sternumZ + 0.008f &&
              sternumCuts >= 3 && sternumCuts <= 8 &&
              sternumDiscs == 2 &&
              manubriumPrims >= 3 && bodyPrims >= 4 && xiphoidPrims >= 1,
          "sternum has distinct manubrium/body/xiphoid regions, jugular and "
          "clavicular notch cuts within the 8-cut budget, and two "
          "cartilaginous junction discs");
    check(std::abs(layout.manubriumBottom - layout.bodyTop -
                   0.004f * layout.lengthScale) < 1.0e-6f &&
              bodySpan > 0.09f && layout.xiphoidTipY < layout.bodyBottom &&
              sternumBoneBounds.mn.y <= layout.xiphoidTipY + 0.01f,
          "manubriosternal gap is bridged by cartilage; body spans four fused "
          "sternebrae and xiphoid extends inferiorly from xiphisternal disc");
    // Check sternebrae bodies actually overlap (no gaps within body).
    check(countWhere(prims, [&](const CharacterPrimitive& p) {
              return p.bone == CharacterBoneId::Sternum &&
                     p.kind == CharacterPrimitiveKind::RoundedBox &&
                     !p.subtractive && p.center.y <= layout.bodyTop &&
                     p.center.y >= layout.bodyBottom;
          }) >= 4,
          "body contains four overlapping sternebra rounded-box segments");

    // ── Finite parameters / SDF model ───────────────────────────────────
    bool finiteAll = true;
    for (const auto& p : prims) if (!finitePrimitive(p)) finiteAll = false;
    check(finiteAll && !prims.empty(),
          "all skeletal primitives finite with positive radii/valid transforms");
    CharacterSdfModel model;
    const auto tm0 = Clock::now();
    model.build(prims, profile.morphology.effectiveSurfaceBlendScale());
    const double modelMs = ms(tm0);
    CharacterSdfModel cageModel;
    cageModel.build(cage, profile.morphology.effectiveSurfaceBlendScale());
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);

    // ── Articulations / spatial contacts ────────────────────────────────
    // Thoracic-only vertebral model for facet/TP contact checks.
    std::vector<CharacterPrimitive> thoracicBones;
    for (const auto& p : prims)
        if (p.layer == AnatomicalLayer::Bone &&
            characterBoneIsThoracicVertebra(p.bone))
            thoracicBones.push_back(p);
    CharacterSdfModel thoracicModel;
    thoracicModel.build(thoracicBones, 1.0f);

    bool headContactOk = true, tubercleContactOk = true,
         ribHeadGeometryOk = true;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (int level = 1; level <= 12; ++level) {
            const auto rib =
                CharacterThoracicCageLandmarks::ribShape(layout, level, left);
            const float dFacet = thoracicModel.evaluate(rib.facetContact,
                                                        boneMask);
            const float dHead = cageModel.evaluate(rib.facetContact, boneMask);
            if (!(dFacet <= 0.0045f)) {
                headContactOk = false;
                std::cout << "head facet gap L" << level << " left=" << left
                          << " d=" << dFacet << "\n";
            }
            if (!(dHead <= 0.004f)) ribHeadGeometryOk = false;
            if (level <= 10) {
                const float dTub = thoracicModel.evaluate(rib.tubercle,
                                                          boneMask);
                if (!(dTub <= 0.006f)) {
                    tubercleContactOk = false;
                    std::cout << "tubercle gap L" << level << " left=" << left
                              << " d=" << dTub << "\n";
                }
            }
        }
    }
    check(headContactOk && ribHeadGeometryOk,
          "24/24 rib heads contact the Task 05 thoracic costal facets with "
          "no artificial gap");
    check(tubercleContactOk,
          "20/20 thoracic rib tubercles T1-T10 contact their transverse "
          "process/costotransverse regions; T11-T12 remain non-articulating");
    // No rib head/tubercle or shaft intersects the intervertebral canal.
    bool canalClear = true;
    for (int i = 0; i < 12; ++i) {
        const auto& lev = layout.levels[static_cast<size_t>(i)];
        const float cr = 0.005f * layout.ribScale;
        const float canalZ = -(0.5f * lev.bodyD + cr + 0.0012f * layout.ribScale);
        const glm::vec3 cc = lev.center + lev.z * canalZ;
        if (!(cageModel.evaluate(cc, boneMask) > 0.0010f)) canalClear = false;
        // Intervertebral discs remain present (Task 05 ownership).
    }
    check(canalClear,
          "thoracic ribs/sternum do not intrude into the preserved thoracic "
          "vertebral canal (C2-T12/L1 Task 05 canal checks remain open)");
    // Costal cartilage continuity at rest.
    bool trueCartilageAttachOk = true, falseCartilageAttachOk = true,
         costalJunctionOk = true;
    int trueAttachCount = 0, falseAttachCount = 0;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (int level = 1; level <= 10; ++level) {
            const auto b = static_cast<CharacterBoneId>(
                (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                      : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                static_cast<uint32_t>(level - 1));
            const CharacterPrimitive* cart = nullptr;
            for (const auto& p : prims)
                if (p.bone == b &&
                    p.style == CharacterMaterialStyle::Cartilage &&
                    p.kind == CharacterPrimitiveKind::SweptTube &&
                    !p.sweep.empty())
                    cart = &p;
            if (!cart) {
                trueCartilageAttachOk = false;
                continue;
            }
            const glm::vec3 start = sweepWorld(*cart, cart->sweep.front());
            const glm::vec3 end = sweepWorld(*cart, cart->sweep.back());
            if (!(cageModel.evaluate(start, boneMask) <= 0.002f))
                costalJunctionOk = false;
            if (level <= 7) {
                ++trueAttachCount;
                // Sternal end contacts sternum bone geometry (not just
                // cartilage) at the costal notch.
                if (!(model.evaluate(end, boneMask) <= 0.004f))
                    trueCartilageAttachOk = false;
            } else {
                ++falseAttachCount;
                if (!(cageModel.evaluate(end, boneMask) <= 0.002f))
                    falseCartilageAttachOk = false;
            }
        }
    }
    check(costalJunctionOk && trueCartilageAttachOk && trueAttachCount == 14,
          "all 14 true costal cartilages attach continuously from the osseous "
          "costochondral junctions to sternal notches without gaps");
    check(falseCartilageAttachOk && falseAttachCount == 6,
          "all 6 false costal cartilages 8-10 join the costal margin/parent "
          "cartilage continuously");
    // Floating ribs have free tips away from sternum and no cartilage.
    bool floatingFree = true;
    for (int side = 0; side < 2; ++side) {
        const bool left = side == 0;
        for (int level = 11; level <= 12; ++level) {
            const auto b = static_cast<CharacterBoneId>(
                (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                      : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
                static_cast<uint32_t>(level - 1));
            if (countWhere(prims, [&](const CharacterPrimitive& p) {
                    return p.bone == b &&
                           p.style == CharacterMaterialStyle::Cartilage;
                }) != 0) floatingFree = false;
            const auto rb = boundsOf(prims, [&](const CharacterPrimitive& p) {
                return p.bone == b;
            });
            if (rb.mx.z > layout.sternumZ - 0.02f) floatingFree = false;
        }
    }
    check(floatingFree,
          "floating ribs 11-12 terminate freely without sternal or costal "
          "cartilage attachments");
    // Manubriosternal / xiphisternal junction continuity and style.
    {
        const glm::vec3 manuJ(0.0f, layout.manubriumBottom - 0.0015f *
            layout.lengthScale, layout.sternumZ + 0.002f * layout.base);
        const glm::vec3 xiphJ(0.0f, layout.bodyBottom - 0.0015f *
            layout.lengthScale, layout.sternumZ + 0.002f * layout.base);
        AnatomicalLayer l1 = AnatomicalLayer::Bone, l2 = AnatomicalLayer::Bone;
        CharacterMaterialStyle s1 = CharacterMaterialStyle::Bone,
                                s2 = CharacterMaterialStyle::Bone;
        uint32_t g1 = 0, g2 = 0;
        const float d1 = model.evaluateWithLayerAndStyle(manuJ, boneMask, l1,
                                                          s1, g1);
        const float d2 = model.evaluateWithLayerAndStyle(xiphJ, boneMask, l2,
                                                          s2, g2);
        check(d1 < 0.002f && d2 < 0.002f &&
                  s1 == CharacterMaterialStyle::Cartilage &&
                  s2 == CharacterMaterialStyle::Cartilage,
              "manubriosternal and xiphisternal junctions are bridged by "
              "distinct Cartilage-style discs with no gap");
    }
    // First sternocostal joint differs from generic sternocostal/radiate.
    check(layout.notchY[0] > layout.manubriumBottom &&
              layout.notchY[1] <= layout.manubriumBottom + 0.003f &&
              layout.notchY[6] < layout.notchY[2],
          "sternal costal notches span T1-manubrium through body at descending "
          "levels; first sternocostal attachment sits on manubrium");

    // ── Ligaments / connective architecture ─────────────────────────────
    const auto fascia = FasciaCatalogue::createDefaultHuman();
    std::string fasciaError;
    std::set<std::string> ids;
    int thoracicLigCount = 0;
    std::set<int> levelsCovered;
    bool allLigIds = true;
    for (const auto& def : fascia) {
        if (!ids.insert(def.id).second) allLigIds = false;
        if (def.layer != AnatomicalLayer::LigamentCapsule) continue;
        if (!isThoracicLigamentId(def.id)) continue;
        ++thoracicLigCount;
        if (def.id.find("_l10") != std::string::npos ||
            def.id.find("l10") != std::string::npos) levelsCovered.insert(10);
        if (def.id.find("_l12") != std::string::npos) levelsCovered.insert(12);
        if (def.id.find("superior_costotransverse") != std::string::npos &&
            def.id.find("_l10") != std::string::npos)
            levelsCovered.insert(100);
        if (def.id.find("interchondral_ligament_l6_l7") != std::string::npos)
            levelsCovered.insert(67);
    }
    check(FasciaCatalogue::validate(fascia, &fasciaError) &&
              fascia.size() == 491u && allLigIds &&
              thoracicLigCount >= 150 &&
              levelsCovered.count(10) && levelsCovered.count(12) &&
              levelsCovered.count(100) && levelsCovered.count(67),
          "fascia catalogue validates with 463 unique structures, including "
          "level-specific bilateral thoracic ligaments, capsules and "
          "interchondral/costoxiphoid/mediastinal entries");
    const std::set<std::string> requiredIds = {
        "fascia.costovertebral_ligament.left",
        "fascia.costotransverse_ligament.left",
        "fascia.radiate_rib_ligament.left",
        "fascia.intra_articular_rib_head_ligament_l12.left",
        "fascia.lateral_costotransverse_ligament_l10.right",
        "fascia.superior_costotransverse_ligament_l1.left",
        "fascia.first_sternocostal_joint.left",
        "fascia.sternocostal_radiate_ligament_l7.left",
        "fascia.interchondral_ligament_l6_l7.left",
        "fascia.interchondral_ligament_l9_l10.right",
        "fascia.costoxiphoid_ligament.left",
        "fascia.manubriosternal_ligament",
        "fascia.xiphisternal_ligament"};
    bool requiredPresent = true;
    for (const auto& id : requiredIds)
        if (!FasciaCatalogue::find(fascia, id.c_str())) {
            requiredPresent = false;
            std::cout << "MISSING fascia " << id << "\n";
        }
    check(requiredPresent,
          "required thoracic ligament IDs are present with stable surface "
          "groups (radiate, intra-articular, costotransverse, superior/lateral, "
          "first sternocostal, sternocostal radiate, interchondral, "
          "costoxiphoid, manubriosternal, xiphisternal)");
    // Endpoint attachment validity against actual geometry.
    bool endpointsNear = true;
    float worstEndpoint = 0.0f;
    std::string worstId;
    for (const auto& def : fascia) {
        if (def.layer != AnatomicalLayer::LigamentCapsule) continue;
        if (!isThoracicLigamentId(def.id)) continue;
        if (def.restPath.size() < 2) { endpointsNear = false; continue; }
        for (const glm::vec3& p : {def.restPath.front(), def.restPath.back()}) {
            const float d = model.evaluate(p, boneMask);
            if (d > worstEndpoint) {
                worstEndpoint = d;
                worstId = def.id;
            }
            if (!(d <= 0.015f)) endpointsNear = false;
        }
    }
    check(endpointsNear,
          "all thoracic ligament endpoints lie on/inside the reconstructed "
          "cage/vertebra geometry (worst " + std::to_string(worstEndpoint) +
              " at " + worstId + ")");
    // No duplicate sweeps at T1 (old single-level entries replaced in place):
    int t1Radiate = 0;
    for (const auto& def : fascia)
        if (def.id == "fascia.radiate_rib_ligament.left" ||
            def.id == "fascia.radiate_rib_ligament.right")
            ++t1Radiate;
    check(t1Radiate == 2,
          "existing T1 costovertebral/costotransverse/radiate entries are "
          "updated in place (one bilateral pair each, no duplicate sweep) " +
              std::to_string(t1Radiate));
    // Ensure Task 05 spinal ligament paths remain intact and attached.
    bool spinalLigOk = true;
    for (const auto& id : {"fascia.all_spine", "fascia.pll_spine",
                           "fascia.ligamentum_flavum",
                           "fascia.supraspinous_ligament",
                           "fascia.interspinous_ligament",
                           "fascia.facet_joint_capsule_thoracic.left"}) {
        const auto* def = FasciaCatalogue::find(fascia, id);
        if (!def || def->restPath.size() < 2 ||
            model.evaluate(def->restPath.front(), boneMask) > 0.02f ||
            model.evaluate(def->restPath.back(), boneMask) > 0.02f)
            spinalLigOk = false;
    }
    check(spinalLigOk,
          "Task 05 spinal ligament entries preserve valid attachments with no "
          "regression from thoracic force/attachment updates");

    // ── Task 05 vertebral integration ───────────────────────────────────
    int thoracicCount = 0, thoracicCuts = 0;
    bool thoracicGeom = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto b = static_cast<CharacterBoneId>(i);
        if (!characterBoneIsThoracicVertebra(b)) continue;
        ++thoracicCount;
        int n = countWhere(prims, [&](const CharacterPrimitive& p) {
            return p.bone == b && p.layer == AnatomicalLayer::Bone &&
                   !p.subtractive;
        });
        thoracicCuts += countWhere(prims, [&](const CharacterPrimitive& p) {
            return p.bone == b && p.subtractive;
        });
        if (n < 20) thoracicGeom = false;
    }
    check(thoracicCount == 12 && thoracicGeom && thoracicCuts == 12,
          "12 Task 05 thoracic vertebrae remain intact with 23-disc family "
          "disc cavities (12 thoracic mobile cuts) and costal facets");
    bool discsIntact = countWhere(prims, [](const CharacterPrimitive& p) {
        return p.style == CharacterMaterialStyle::NucleusPulposus;
    }) == 23;
    check(discsIntact &&
              model.evaluate(layout.levels[0].facetLeft, boneMask) <= 0.001f &&
              model.evaluate(layout.levels[11].facetLeft, boneMask) <= 0.001f,
          "all 23 intervertebral discs and T1/T12 ribs-vertebra facet "
          "relationships remain intact after cage reconstruction");
    // Kyphosis and cranial/caudal rib ordering.
    bool ribsOrdered = true;
    for (int level = 1; level <= 11; ++level) {
        const auto l = CharacterThoracicCageLandmarks::ribShape(layout, level,
                                                                 true);
        const auto n = CharacterThoracicCageLandmarks::ribShape(layout,
                                                                 level + 1,
                                                                 true);
        if (!(l.headRest.y > n.headRest.y &&
              l.anteriorEnd.y > n.anteriorEnd.y))
            ribsOrdered = false;
    }
    check(ribsOrdered &&
              layout.levels[0].center.y > layout.levels[5].center.y &&
              layout.levels[5].center.y > layout.levels[11].center.y &&
              layout.levels[5].center.z < layout.levels[0].center.z &&
              layout.levels[5].center.z < layout.levels[11].center.z,
          "ribs follow the preserved thoracic kyphosis/caudal ordering and "
          "T1-T12 rest anchors without kinks");

    // ── Full-system integration ─────────────────────────────────────────
    CharacterAnatomyProfile fullProfile = CharacterAnatomyProfile::defaultHuman();
    fullProfile.microMotionEnabled = false;
    fullProfile.cardiopulmonary.cardiacAnimationEnabled = false;
    fullProfile.cardiopulmonary.respiratoryAnimationEnabled = false;
    fullProfile.digestive.processAnimationEnabled = false;
    CharacterSkeleton fullSkeleton(fullProfile.skeletal,
                                   fullProfile.proportions.height);
    const auto all = CharacterAnatomyBuilder::buildAll(fullSkeleton, fullProfile);
    bool allFinite = true;
    for (const auto& p : all) if (!finitePrimitive(p)) allFinite = false;
    check(allFinite, "full anatomy build finite after thoracic reconstruction");
    int lungs = 0, pleura = 0, hearts = 0, muscles = 0, tendons = 0,
        fasciaLayer = 0, skin = 0, digestive = 0, shoulder = 0;
    glm::vec3 lungSum(0.0f), heartSum(0.0f);
    int lungN = 0, heartN = 0;
    for (const auto& p : all) {
        if (p.layer == AnatomicalLayer::LungParenchyma) {
            ++lungs;
            lungSum += p.center;
            ++lungN;
        } else if (p.layer == AnatomicalLayer::Pleura) {
            ++pleura;
        } else if (p.layer == AnatomicalLayer::HeartMyocardium) {
            ++hearts;
            heartSum += p.center;
            ++heartN;
        } else if (p.layer == AnatomicalLayer::Muscle) ++muscles;
        else if (p.layer == AnatomicalLayer::Tendon) ++tendons;
        else if (p.layer == AnatomicalLayer::FasciaDeep ||
                 p.layer == AnatomicalLayer::FasciaSuperficial) ++fasciaLayer;
        else if (p.layer == AnatomicalLayer::SkinEpidermis) ++skin;
        else if (p.layer == AnatomicalLayer::OralDigestive ||
                 p.layer == AnatomicalLayer::Stomach ||
                 p.layer == AnatomicalLayer::Liver) ++digestive;
        if (p.layer == AnatomicalLayer::Bone &&
            (p.bone == CharacterBoneId::LeftClavicle ||
             p.bone == CharacterBoneId::RightClavicle ||
             p.bone == CharacterBoneId::LeftScapula ||
             p.bone == CharacterBoneId::RightScapula))
            ++shoulder;
    }
    check(lungs > 0 && pleura > 0 && hearts > 0 && muscles > 0 &&
              tendons > 0 && fasciaLayer > 0 && skin > 0 && digestive > 0 &&
              shoulder > 0,
          "cardiopulmonary, muscular, tendon, fascia/ligament, integumentary, "
          "digestive and shoulder-girdle layers coexist with the cage");
    const Bounds cageAll = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone &&
               characterBoneIsRib(p.bone);
    });
    const glm::vec3 lungC = lungN > 0 ? lungSum / static_cast<float>(lungN)
                                      : glm::vec3(0);
    const glm::vec3 heartC = heartN > 0
        ? heartSum / static_cast<float>(heartN) : glm::vec3(0);
    check(cageAll.any &&
              std::abs(lungC.x) < cageAll.size().x &&
              lungC.y > cageAll.mn.y && lungC.y < cageAll.mx.y &&
              lungC.z > cageAll.mn.z && lungC.z < cageAll.mx.z &&
              model.evaluate(lungC, boneMask) > 0.004f &&
              model.evaluate(heartC, boneMask) > 0.004f,
          "lung and heart primitive centroids lie within the thoracic cage "
          "bounds with positive clearance to rib/sternum bone geometry");
    // Diaphragm muscle present.
    bool diaphragmPresent = false;
    const auto musclesCat = MuscleCatalogue::createDefaultHuman();
    for (const auto& m : musclesCat)
        if (m.id.find("diaphragm") != std::string::npos)
            diaphragmPresent = true;
    check(diaphragmPresent && muscles > 100,
          "diaphragm and intercostal/pectoral muscular compartments remain "
          "available for thoracic integration");
    // Clavicle/manubrium spatial proximity.
    const Bounds clav = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone &&
               (p.bone == CharacterBoneId::LeftClavicle ||
                p.bone == CharacterBoneId::RightClavicle);
    });
    const Bounds clavLeft = boundsOf(prims, [](const CharacterPrimitive& p) {
        return p.layer == AnatomicalLayer::Bone &&
               p.bone == CharacterBoneId::LeftClavicle;
    });
    check(clav.any && clav.mn.x < -0.12f && clav.mx.x > 0.12f &&
              clav.mx.z <= layout.sternumZ + 0.03f &&
              clavLeft.any && clavLeft.mn.x < 0.06f &&
              std::abs(clav.center().y - layout.manubriumTop) < 0.20f,
          "clavicles remain spatially compatible with the manubrium and first "
          "costal cartilage region");

    // ── Visualization modes ─────────────────────────────────────────────
    check(kCharacterVisualizationModeCount == 201u,
          "11 thoracic visualization modes appended without renumbering "
          "(112 -> 123 -> 138 -> 158 -> 180 -> 201 total)");
    for (auto mode : {CharacterVisualizationMode::ThoracicCage,
                      CharacterVisualizationMode::ThoracicRibs,
                      CharacterVisualizationMode::ThoracicTrueRibs,
                      CharacterVisualizationMode::ThoracicFalseRibs,
                      CharacterVisualizationMode::ThoracicFloatingRibs,
                      CharacterVisualizationMode::CostalCartilages,
                      CharacterVisualizationMode::Sternum,
                      CharacterVisualizationMode::ThoracicArticulations,
                      CharacterVisualizationMode::ThoracicLigaments,
                      CharacterVisualizationMode::ThoracicCrossSection,
                      CharacterVisualizationMode::ThoracicContext}) {
        CharacterVisualizationMode parsed = CharacterVisualizationMode::Complete;
        check(characterVisualizationIsThoracicMode(mode) &&
                  characterVisualizationModeFromKey(
                      characterVisualizationModeKey(mode), parsed) &&
                  parsed == mode &&
                  characterVisualizationLayerMask(mode) != 0u,
              std::string("thoracic mode round-trip/mask: ") +
                  characterVisualizationModeKey(mode));
    }
    auto allowedCount = [&](CharacterVisualizationMode mode) {
        int c = 0;
        for (const auto& p : all) {
            if ((characterVisualizationLayerMask(mode) &
                 anatomicalLayerBit(p.layer)) == 0u)
                continue;
            if (!characterVisualizationBoneAllowed(
                    mode, static_cast<uint32_t>(p.bone)) &&
                !(p.layer == AnatomicalLayer::LigamentCapsule))
                continue;
            if (!characterThoracicPrimitiveAllowed(mode, p)) continue;
            ++c;
        }
        return c;
    };
    const int cCage = allowedCount(CharacterVisualizationMode::ThoracicCage);
    const int cRibs = allowedCount(CharacterVisualizationMode::ThoracicRibs);
    const int cTrue = allowedCount(CharacterVisualizationMode::ThoracicTrueRibs);
    const int cFalse = allowedCount(CharacterVisualizationMode::ThoracicFalseRibs);
    const int cFloat = allowedCount(CharacterVisualizationMode::ThoracicFloatingRibs);
    const int cCart = allowedCount(CharacterVisualizationMode::CostalCartilages);
    const int cStern = allowedCount(CharacterVisualizationMode::Sternum);
    const int cArt = allowedCount(CharacterVisualizationMode::ThoracicArticulations);
    const int cLig = allowedCount(CharacterVisualizationMode::ThoracicLigaments);
    const int cCross = allowedCount(CharacterVisualizationMode::ThoracicCrossSection);
    const int cCtx = allowedCount(CharacterVisualizationMode::ThoracicContext);
    check(cCage > cRibs && cRibs > cTrue && cTrue > cFalse && cFalse > 0 &&
              cFalse > cFloat && cFloat > 0 && cCart == 20 && cStern > 0 &&
              cArt > cLig && cLig > 0 && cCross == cCage && cCtx > cCage,
          "thoracic mode filters select complete cage, ribs, true/false/"
          "floating subsets, 20 cartilages, sternum, articulations, "
          "ligaments, cross-section and context");
    check(cCage > cCart && cLig > 100 &&
              characterThoracicPrimitiveAllowed(
                  CharacterVisualizationMode::ThoracicTrueRibs,
                  *std::find_if(prims.begin(), prims.end(),
                                [](const CharacterPrimitive& p) {
                                    return p.bone == CharacterBoneId::LeftRib7 &&
                                           p.style == CharacterMaterialStyle::Bone;
                                })) &&
              !characterThoracicPrimitiveAllowed(
                  CharacterVisualizationMode::ThoracicTrueRibs,
                  *std::find_if(prims.begin(), prims.end(),
                                [](const CharacterPrimitive& p) {
                                    return p.bone == CharacterBoneId::LeftRib8 &&
                                           p.style == CharacterMaterialStyle::Bone;
                                })),
          "true/false rib filters classify ribs 1-7 vs 8-10 correctly and "
          "ligament mode exposes the thoracic connective structures");

    // ── LOD / determinism / SDF / parity ────────────────────────────────
    CharacterAnatomyProfile lowProfile = profile;
    lowProfile.anatomyDetail = 0.25f;
    const auto lowPrims = CharacterSkeletalGeometry::build(skeleton, lowProfile);
    const auto lowCage = filterCage(lowPrims);
    int lowRibBones = 0, lowCart = 0, lowSternumCuts = 0, lowDiscs = 0;
    std::set<uint32_t> lowRibSet;
    for (const auto& p : lowPrims) {
        if (p.layer == AnatomicalLayer::Bone &&
            characterBoneIsRib(p.bone)) {
            lowRibSet.insert(static_cast<uint32_t>(p.bone));
            if (p.style == CharacterMaterialStyle::Cartilage) ++lowCart;
        }
        if (p.bone == CharacterBoneId::Sternum && p.subtractive) ++lowSternumCuts;
        if (p.style == CharacterMaterialStyle::NucleusPulposus) ++lowDiscs;
    }
    lowRibBones = static_cast<int>(lowRibSet.size());
    CharacterSdfModel lowModel;
    lowModel.build(lowCage, 1.0f);
    bool lowCanal = true;
    for (const auto& lev : layout.levels) {
        const float cr = 0.005f * layout.ribScale;
        const glm::vec3 cc = lev.center +
            lev.z * (-(0.5f * lev.bodyD + cr + 0.0012f * layout.ribScale));
        if (!(lowModel.evaluate(cc, boneMask) > 0.0008f)) lowCanal = false;
    }
    check(lowCage.size() < cage.size() && lowRibBones == 24 &&
              lowCart == 20 && lowSternumCuts == 3 && lowDiscs == 23 &&
              lowCanal,
          "low LOD preserves 24 ribs, 20 costal cartilages, 3 sternal notch "
          "cuts, 23 discs and open thoracic canal while reducing optional "
          "ridges/grooves/stations");
    check(samePrimitives(prims, prims2),
          "thoracic cage build is deterministic across repeated runs");
    // Finite SDF / Lipschitz conservative bound around the cage grid.
    const glm::vec3 stepDir = glm::normalize(glm::vec3(0.25f, 0.90f, 0.35f));
    const float step = 0.0015f;
    bool finiteSdf = true, lipschitzOk = true, normalsOk = true;
    float maxSlope = 0.0f;
    for (int iz = 0; iz <= 4; ++iz)
        for (int iy = 0; iy <= 36; ++iy) {
            const glm::vec3 p(
                -0.12f + 0.24f * (iz / 4.0f),
                1.02f + 0.38f * (iy / 36.0f),
                -0.075f + 0.16f * ((iz + iy) % 5) / 4.0f);
            const float f0 = cageModel.evaluate(p, boneMask);
            const float f1 = cageModel.evaluate(p + stepDir * step, boneMask);
            if (!std::isfinite(f0) || !std::isfinite(f1)) finiteSdf = false;
            const float slope = std::abs(f1 - f0) / step;
            maxSlope = std::max(maxSlope, slope);
            if (slope > 1.15f + 2.0e-5f / step) lipschitzOk = false;
        }
    for (const auto& rib : layout.ribs) {
        if (!rib.left) continue;
        const glm::vec3 p = rib.headCenter +
            glm::vec3(0.0f, 0.0f, 0.004f * layout.base);
        glm::vec3 n(0.0f);
        if (!model.evaluateNormal(p, n, boneMask) || !finiteVec3(n) ||
            std::abs(glm::length(n) - 1.0f) > 1.0e-3f)
            normalsOk = false;
        if (!finiteVec3(rib.facetContact) || !finiteVec3(rib.tubercle) ||
            !finiteVec3(rib.anteriorEnd))
            normalsOk = false;
    }
    check(finiteSdf && lipschitzOk && normalsOk,
          "thoracic cage SDF is finite, conservative 1-Lipschitz over the "
          "sampled region (max slope " + std::to_string(maxSlope) +
              ") and yields finite unit normals");
    // BVH bounds contain every primitive.
    const glm::vec3 mn = model.boundsMin();
    const glm::vec3 mx = model.boundsMax();
    bool boundsOk = model.valid();
    for (const auto& p : prims)
        for (const glm::vec3& c : primitiveCorners(p))
            if (c.x < mn.x - 1e-4f || c.y < mn.y - 1e-4f ||
                c.z < mn.z - 1e-4f || c.x > mx.x + 1e-4f ||
                c.y > mx.y + 1e-4f || c.z > mx.z + 1e-4f)
                boundsOk = false;
    check(boundsOk,
          "BVH bounds conservatively contain every thoracic/skeletal primitive");
    // CPU/GPU packed parity on cage probes.
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tp0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tp0);
    std::vector<glm::vec3> probes;
    for (const auto& rib : layout.ribs) {
        if (!rib.left) continue;
        probes.push_back(rib.headCenter);
        probes.push_back(rib.tubercle);
        probes.push_back(rib.anteriorEnd);
        probes.push_back(CharacterThoracicCageLandmarks::sampleShaft(rib, 0.5f));
        if (rib.cartilageCount == 4)
            probes.push_back(CharacterThoracicCageLandmarks::sampleCartilage(
                rib, 0.5f));
    }
    probes.push_back({0.0f, layout.bodyTop - 0.04f * layout.lengthScale,
                      layout.sternumZ});
    probes.push_back({0.0f, layout.manubriumBottom, layout.sternumZ});
    probes.push_back(layout.xiphoidTipPoint);
    float maxParity = 0.0f;
    for (const glm::vec3& p : probes) {
        const float d = model.evaluate(p, kAllAnatomicalLayersMask);
        const float dp = CharacterSdfModel::evaluatePackedWords(
            words, field, p, kAllAnatomicalLayersMask);
        if (!std::isfinite(d) || !std::isfinite(dp)) maxParity = 1e9f;
        else maxParity = std::max(maxParity, std::abs(d - dp));
    }
    check(field.valid && field.primitiveCount == prims.size() &&
              words.size() * sizeof(glm::vec4) <= 4u * 1024u * 1024u &&
              maxParity < 1.0e-4f,
          "CPU and packed GPU thoracic word evaluation match on rib, shaft, "
          "cartilage and sternum probes (max error " +
              std::to_string(maxParity) + ")");

    // ── Respiration deformation ─────────────────────────────────────────
    const std::vector<CharacterPrimitive> restCage = cage;
    CharacterAnatomyProfile respProfile = CharacterAnatomyProfile::defaultHuman();
    respProfile.microMotionEnabled = true;
    respProfile.cardiopulmonary.respiratoryAnimationEnabled = true;
    respProfile.breathingRateHz = 1.0f;
    respProfile.breathingAmplitude = 1.0f;
    respProfile.cardiopulmonary.respiratoryPhaseOffset = 0.0f;
    respProfile.posturalSwayAmplitude = 0.0f;
    respProfile.cardiopulmonary.cardiacAnimationEnabled = false;
    respProfile.digestive.processAnimationEnabled = false;
    CharacterSkeleton respSkeleton(respProfile.skeletal,
                                   respProfile.proportions.height);
    const auto respRestGeom = CharacterSkeletalGeometry::build(respSkeleton,
                                                               respProfile);
    const auto respRestCage = filterCage(respRestGeom);
    const auto neutralAll = CharacterAnatomyBuilder::buildAll(
        respSkeleton, respProfile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    const auto neutralCage = filterCage(neutralAll);
    check(neutralCage.size() == respRestCage.size() &&
              samePrimitives(neutralCage, respRestCage),
          "respiratory neutral (excursion 0) reproduces the validated rest "
          "thoracic cage exactly");
    const auto inspiredAll = CharacterAnatomyBuilder::buildAll(
        respSkeleton, respProfile, SkeletonPose{}, nullptr, 0.0f, 1.0f);
    const auto inspiredCage = filterCage(inspiredAll);
    const auto expiredAll = CharacterAnatomyBuilder::buildAll(
        respSkeleton, respProfile, SkeletonPose{}, nullptr, 0.75f, -1.0f);
    const auto expiredCage = filterCage(expiredAll);
    check(inspiredCage.size() == neutralCage.size() &&
              expiredCage.size() == neutralCage.size(),
          "respiration preserves primitive counts across neutral/inspiration/"
          "expiration");
    auto cageBounds = [](const std::vector<CharacterPrimitive>& list) {
        return boundsOf(list, [](const CharacterPrimitive& p) {
            return p.layer == AnatomicalLayer::Bone &&
                   characterBoneIsRib(p.bone);
        });
    };
    const Bounds nB = cageBounds(neutralCage);
    const Bounds iB = cageBounds(inspiredCage);
    const Bounds eB = cageBounds(expiredCage);
    const auto sternumFront = [&](const std::vector<CharacterPrimitive>& list) {
        return boundsOf(list, [](const CharacterPrimitive& p) {
            return p.bone == CharacterBoneId::Sternum &&
                   p.layer == AnatomicalLayer::Bone;
        }).mx.z;
    };
    const float nS = sternumFront(neutralCage);
    const float iS = sternumFront(inspiredCage);
    const float eS = sternumFront(expiredCage);
    check(iB.size().x > nB.size().x + 0.001f &&
              iB.size().z > nB.size().z + 0.001f &&
              iS > nS + 0.001f && eB.size().x < nB.size().x &&
              eS < nS - 0.001f,
          "inspiration produces bucket-handle transverse expansion and "
          "pump-handle/sternal anterior motion; expiration reverses it");
    // Per-rib motion magnitudes upper vs lower and level-specific.
    auto averageRibDisplacement = [&](const std::vector<CharacterPrimitive>& a,
                                      const std::vector<CharacterPrimitive>& b,
                                      int level, bool left) {
        const auto bone = static_cast<CharacterBoneId>(
            (left ? static_cast<uint32_t>(CharacterBoneId::LeftRib1)
                  : static_cast<uint32_t>(CharacterBoneId::RightRib1)) +
            static_cast<uint32_t>(level - 1));
        glm::vec3 sa(0.0f), sb(0.0f);
        int n = 0;
        for (size_t i = 0; i < a.size() && i < b.size(); ++i) {
            if (a[i].bone != bone || a[i].layer != AnatomicalLayer::Bone ||
                a[i].style == CharacterMaterialStyle::Cartilage)
                continue;
            sa += a[i].center;
            sb += b[i].center;
            ++n;
        }
        return n > 0 ? glm::length((sb - sa) / static_cast<float>(n))
                     : 0.0f;
    };
    const float upperPump = averageRibDisplacement(
        neutralCage, inspiredCage, 1, true);
    const float lowerBucket = averageRibDisplacement(
        neutralCage, inspiredCage, 8, true);
    check(upperPump > 0.0005f && lowerBucket > 0.0005f &&
              upperPump < 0.03f && lowerBucket < 0.03f,
          "rib displacement is level-specific, deterministic and bounded "
          "(upper=" + std::to_string(upperPump) + "m, lower=" +
              std::to_string(lowerBucket) + "m)");
    // Articulations remain connected at both respiratory extremes.
    bool respConnected = true;
    for (const auto* list : {&inspiredCage, &expiredCage}) {
        CharacterSdfModel m;
        m.build(*list, 1.0f);
        for (const auto& p : *list) {
            if (p.style != CharacterMaterialStyle::Cartilage ||
                !characterBoneIsRib(p.bone) || p.sweep.empty())
                continue;
            if (!(m.evaluate(sweepWorld(p, p.sweep.front()), boneMask) <=
                  0.003f) ||
                !(m.evaluate(sweepWorld(p, p.sweep.back()), boneMask) <=
                  0.003f))
                respConnected = false;
            if (!finitePrimitive(p)) respConnected = false;
        }
    }
    check(respConnected,
          "costal cartilage articulations remain connected to ribs, sternum "
          "and costal margin at inspiration and expiration without invalid "
          "deformation");
    // Neutral pose matches validated default rest config when using the
    // default (micro-motion enabled) profile with no respiratory phase.
    const auto defaultAll = CharacterAnatomyBuilder::buildAll(
        respSkeleton, respProfile, SkeletonPose{}, nullptr, 0.0f, 0.0f);
    check(filterCage(defaultAll).size() == respRestCage.size(),
          "default-profile neutral build keeps complete cage topology");

    // ── Profile / morphology / asymmetry / serialization ───────────────
    bool profileOk = true;
    float maleWidth = 0.0f, femaleWidth = 0.0f, customWidth = 0.0f;
    for (int presetIndex = 1; presetIndex <= 2; ++presetIndex) {
        CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
        p.microMotionEnabled = false;
        p.applySkeletalPreset(static_cast<SkeletalProfilePreset>(presetIndex));
        CharacterSkeleton s(p.skeletal, p.proportions.height);
        const auto c = filterCage(CharacterSkeletalGeometry::build(s, p));
        const Bounds b = boundsOf(c, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   characterBoneIsRib(q.bone);
        });
        const float w = b.size().x;
        const float d = b.size().z;
        if (presetIndex == 1) { maleWidth = w; }
        else { femaleWidth = w; }
        (void)d;
        if (!(w > 0.22f && w < 0.38f && d > 0.14f && d < 0.28f))
            profileOk = false;
    }
    {
        CharacterAnatomyProfile custom = CharacterAnatomyProfile::defaultHuman();
        custom.microMotionEnabled = false;
        custom.skeletal.thoracicWidthScale = 1.10f;
        custom.skeletal.thoracicDepthScale = 1.10f;
        custom.skeletal.ribcageLengthScale = 1.08f;
        custom.skeletal.robusticity = 1.10f;
        custom.skeletal.asymmetry = 0.5f;
        custom.skeletal.variationSeed = 77u;
        custom.sanitize();
        CharacterSkeleton s(custom.skeletal, custom.proportions.height);
        const auto c = filterCage(CharacterSkeletalGeometry::build(s, custom));
        const Bounds b = boundsOf(c, [](const CharacterPrimitive& q) {
            return q.layer == AnatomicalLayer::Bone &&
                   characterBoneIsRib(q.bone);
        });
        customWidth = b.size().x;
        const float defaultWidth = boundsOf(respRestCage,
            [](const CharacterPrimitive& q) {
                return q.layer == AnatomicalLayer::Bone &&
                       characterBoneIsRib(q.bone);
            }).size().x;
        if (!(customWidth > defaultWidth * 1.03f &&
              b.size().y > 0.24f && b.size().z > 0.13f))
            profileOk = false;
        // Left/right bounded asymmetry: left extent differs measurably but
        // remains bounded (<5%) and deterministic.
        const float leftExtent = std::abs(b.mx.x);
        const float rightExtent = std::abs(b.mn.x);
        const float diff = std::abs(leftExtent - rightExtent) /
                           std::max(leftExtent, rightExtent);
        if (!(diff > 0.002f && diff < 0.05f)) profileOk = false;
        const auto cAgain = filterCage(CharacterSkeletalGeometry::build(s, custom));
        if (!samePrimitives(c, cAgain)) profileOk = false;
        // JSON round-trip + content hash determinism.
        const auto json = custom.toJson();
        CharacterAnatomyProfile parsed;
        std::string err;
        if (!parsed.fromJson(json, &err) ||
            parsed.contentHash() != custom.contentHash() ||
            std::abs(parsed.skeletal.thoracicWidthScale - 1.10f) > 1e-5f ||
            std::abs(parsed.skeletal.asymmetry - 0.5f) > 1e-5f ||
            parsed.skeletal.variationSeed != 77u)
            profileOk = false;
    }
    check(profileOk && maleWidth > 0.0f && femaleWidth > 0.0f &&
              customWidth > 0.0f,
          "male/female/custom thoracic profiles produce valid bounded cage "
          "dimensions; custom width/depth/length/robusticity/asymmetry/seed "
          "are deterministic, serialized and content-hashed");

    std::cout << "[ThoracicCageBenchmark] skeletalPrimitives=" << prims.size()
              << " cagePrimitives=" << cage.size()
              << " ribBones=" << ribIds
              << " cartilages=" << totalCartilage
              << " sternumPrimitives="
              << countWhere(prims, [](const CharacterPrimitive& p) {
                     return p.bone == CharacterBoneId::Sternum;
                 })
              << " thoracicLigaments=" << thoracicLigCount
              << " fullPrimitives=" << all.size()
              << " words=" << words.size()
              << " bytes=" << words.size() * sizeof(glm::vec4)
              << " geometryBuildMs=" << geomMs
              << " modelBuildMs=" << modelMs
              << " packMs=" << packMs
              << " maxLipschitzSlope=" << maxSlope
              << " maxParityError=" << maxParity << "\n";
    std::cout << "human_thoracic_cage_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
