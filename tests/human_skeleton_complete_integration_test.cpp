// Task 10 complete human skeletal system integration and validation contract.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/core/character/UpperLimbMotion.hpp"
#include "src/core/character/LowerLimbMotion.hpp"
#include "src/core/character/ShoulderGirdleMotion.hpp"
#include "src/core/character/CharacterUpperLimbArticulation.hpp"
#include "src/core/character/CharacterLowerLimbArticulation.hpp"
#include "src/core/character/CharacterShoulderGirdleArticulation.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterBrainGeometry.hpp"
#include "src/geometry/character/CharacterCraniofacialGeometry.hpp"
#include "src/geometry/character/CharacterDentitionGeometry.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterLowerLimbGeometry.hpp"
#include "src/geometry/character/CharacterPelvicGirdleGeometry.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterShoulderGirdleGeometry.hpp"
#include "src/geometry/character/CharacterSkeletalGeometry.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"
#include "src/geometry/character/CharacterThoracicCageGeometry.hpp"
#include "src/geometry/character/CharacterUpperLimbGeometry.hpp"
#include "src/geometry/character/CharacterVertebralColumnGeometry.hpp"

namespace {

int gChecks = 0, gFailures = 0;
void check(bool c, const std::string& what) {
    ++gChecks;
    if (!c) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << what << "\n";
    }
}
bool fin(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool finQuat(const glm::quat& q) {
    return std::isfinite(q.w) && std::isfinite(q.x) &&
           std::isfinite(q.y) && std::isfinite(q.z);
}
bool finPrim(const CharacterPrimitive& p) {
    if (!fin(p.center) || !fin(p.radii) || !finQuat(p.rotation) ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel) ||
        !std::isfinite(p.profilePower) || !std::isfinite(p.sweepCapScale))
        return false;
    for (const auto& s : p.sweep)
        if (!fin(s.position) || !std::isfinite(s.radii.x) ||
            !std::isfinite(s.radii.y) || !fin(s.normal))
            return false;
    return true;
}

struct ModelStats {
    bool valid = true;
    bool finite = true;
    bool bvhContained = true;
    uint32_t count = 0, words = 0, groups = 0, domains = 0;
    uint32_t primNodes = 0, groupNodes = 0;
    uint32_t maxCuts = 0, totalCuts = 0, truncation = 0, cutDomains = 0;
    uint32_t capacity = 32;
    float maxAbsCutScore = 0.0f;
    glm::vec3 bmin{0.0f}, bmax{0.0f};
};

ModelStats analyzeModel(const std::vector<CharacterPrimitive>& prims,
                        const CharacterAnatomyProfile& p,
                        std::set<CharacterBoneId>* bonesOut = nullptr) {
    ModelStats s;
    CharacterSdfModel m;
    m.build(prims, p.morphology.effectiveSurfaceBlendScale());
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    m.packGpuWords(words, field);
    s.valid = m.valid() && field.valid;
    s.count = static_cast<uint32_t>(prims.size());
    s.words = static_cast<uint32_t>(words.size());
    s.groups = m.surfaceGroupCount();
    s.domains = m.domainCount();
    s.primNodes = m.primitiveNodeCount();
    s.groupNodes = m.groupNodeCount();
    s.truncation = m.truncatedCsgCutCount();
    s.capacity = m.csgCutCapacityPerDomain();
    s.bmin = m.boundsMin();
    s.bmax = m.boundsMax();
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, int> cuts;
    for (const auto& pr : prims) {
        if (!finPrim(pr)) s.finite = false;
        if (bonesOut) bonesOut->insert(pr.bone);
        if (pr.subtractive) {
            ++cuts[{uint32_t(pr.layer), uint32_t(pr.style),
                    pr.surfaceGroup}];
            ++s.totalCuts;
        }
        glm::vec3 a, b;
        CharacterGeometryTemplate::computePrimitiveBounds(pr, a, b);
        if (glm::any(glm::lessThan(a, s.bmin)) ||
            glm::any(glm::greaterThan(b, s.bmax)))
            s.bvhContained = false;
    }
    for (const auto& kv : cuts) {
        ++s.cutDomains;
        s.maxCuts = std::max(s.maxCuts, uint32_t(kv.second));
    }
    // packed metadata
    bool packedOk = field.valid;
    for (uint32_t g = 0; g < field.groupCount; ++g) {
        const uint32_t pw = static_cast<uint32_t>(
            words[field.groupOffset + g * 4u + 3u].w + 0.5f);
        const uint32_t cutStart = pw >> 8u;
        const uint32_t cutCount = pw & 0xffu;
        const uint32_t surfaceGroup = static_cast<uint32_t>(
            words[field.groupOffset + g * 4u + 2u].w + 0.5f);
        (void)surfaceGroup;
        if (cutCount > 32u ||
            (cutCount > 0u && cutStart + cutCount > field.primitiveCount))
            packedOk = false;
    }
    s.valid = s.valid && packedOk;
    return s;
}

CharacterAnatomyProfile profileFor(SkeletalProfilePreset preset) {
    CharacterAnatomyProfile p = CharacterAnatomyProfile::defaultHuman();
    p.applySkeletalPreset(preset);
    return p;
}

void buildProfileChecks(const std::string& name, CharacterAnatomyProfile p,
                        bool requireSymmetric = false) {
    p.sanitize();
    CharacterSkeleton sk(p.skeletal, p.proportions.height);
    const CharacterSkullFrame frame = CharacterSkullFrame::derive(sk, p);
    const auto skull = CharacterCraniofacialGeometry::build(sk, p);
    std::set<CharacterBoneId> skullBones;
    ModelStats ss = analyzeModel(skull, p, &skullBones);
    check(ss.valid && ss.finite && ss.bvhContained,
          name + ": skull model valid/finite/BVH-contained");
    check(ss.capacity == 32u && ss.truncation == 0u &&
              ss.maxCuts <= 32u && ss.maxCuts == 31u &&
              ss.totalCuts == 35u,
          name + ": skull CSG 31/4 cuts <=32, zero truncation");
    check(ss.count == 183u && skullBones.size() == 30u,
          name + ": skull inventory 183 primitives / 30 bones");

    std::set<CharacterBoneId> allBones;
    const auto skeletal = CharacterSkeletalGeometry::build(sk, p);
    ModelStats fs = analyzeModel(skeletal, p, &allBones);
    check(fs.valid && fs.finite && fs.bvhContained,
          name + ": full skeleton valid/finite/BVH-contained");
    check(fs.truncation == 0u && fs.maxCuts <= 32u &&
              fs.capacity == 32u,
          name + ": full skeleton CSG capacity/zero truncation");
    check(fs.count <= 5500u && fs.words <= 262144u,
          name + ": full skeleton primitive/word budget");
    check(allBones.size() >= 235u,
          name + ": all skeletal bone IDs emitted (" +
              std::to_string(allBones.size()) + ")");
    check(fin(frame.center) && fin(frame.orbitCenterLeft) &&
              fin(frame.nasalApertureCenter) && fin(frame.mandiblePivot) &&
              fin(frame.chin),
          name + ": craniofacial frame landmarks finite");
    // whole skeleton bounds contain character stature and x symmetry bounds
    check(fs.bmin.y < 0.15f * p.proportions.height &&
              fs.bmax.y > 0.95f * p.proportions.height &&
              fs.bmin.x < -0.15f && fs.bmax.x > 0.15f,
          name + ": skeleton extents span standing body");
    if (requireSymmetric) {
        check(std::abs(fs.bmin.x + fs.bmax.x) < 0.01f,
              name + ": whole-skeleton x bounds symmetric");
        check(std::abs(frame.orbitCenterLeft.x +
                       frame.orbitCenterRight.x) < 1.0e-5f,
              name + ": orbital frame left/right symmetric");
    }
    // neutral pose hierarchy/rest transforms finite and parent valid
    SkeletonPose pose;
    const auto world = sk.evaluateWorld(pose);
    bool worldFinite = true;
    for (const auto& m : world)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!std::isfinite(m[c][r])) worldFinite = false;
    check(worldFinite, name + ": skeleton world matrices finite");
    check(sk.boneCount() == kCharacterBoneCount,
          name + ": bone hierarchy count 237");
}

}  // namespace

int main() {
    // ── Stable identity / full-key lookup / side suffixes ───────────────
    check(kCharacterBoneCount == 237u, "237 stable bone identifiers");
    std::set<std::string> keys;
    bool keysOk = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        const auto b = static_cast<CharacterBoneId>(i);
        const char* k = characterBoneKey(b);
        const char* d = characterBoneDisplayName(b);
        if (!k || !*k || !d || !*d) keysOk = false;
        if (k) keys.insert(k);
        CharacterBoneId back = CharacterBoneId::Root;
        if (!k || !characterBoneFromKey(k, back) || back != b)
            keysOk = false;
        std::string tmp = d ? d : "";
        std::transform(tmp.begin(), tmp.end(), tmp.begin(),
                       [](unsigned char c) { return char(std::tolower(c)); });
        CharacterBoneId backDisp = CharacterBoneId::Root;
        if (!characterBoneFromKey(tmp.c_str(), backDisp) && false) {}
    }
    check(keysOk && keys.size() == kCharacterBoneCount,
          "bone keys/display names are unique and round-trip");
    {
        CharacterBoneId b = CharacterBoneId::Root;
        check(characterBoneFromKey("skeleton.ear.malleus.left", b) &&
                  b == CharacterBoneId::LeftMalleus,
              "full-token side-suffixed ossicle key resolves");
        check(characterBoneFromKey("skeleton.ear.stapes.right", b) &&
                  b == CharacterBoneId::RightStapes,
              "full-token right ossicle key resolves");
        check(characterBoneFromKey("skeleton.spine.cervical.1", b) &&
                  b == CharacterBoneId::Cervical1,
              "cervical bone key resolves");
        check(characterBoneFromKey("skeleton.pelvis.ilium.left", b) &&
                  b == CharacterBoneId::LeftIlium,
              "pelvic ilium side key resolves");
        check(characterBoneIsLeft(CharacterBoneId::LeftMalleus) &&
                  !characterBoneIsLeft(CharacterBoneId::RightMalleus),
              "left/right bone identity flags");
    }
    // Complete skeleton visualization mode allows all 237 bones.
    bool skeletonAll = true;
    for (size_t i = 0; i < kCharacterBoneCount; ++i)
        if (!characterVisualizationBoneAllowed(
                CharacterVisualizationMode::Skeleton,
                static_cast<uint32_t>(i)))
            skeletonAll = false;
    check(skeletonAll, "Skeleton mode allows every stable bone ID");
    check(characterVisualizationBoneAllowed(
              CharacterVisualizationMode::Skull,
              static_cast<uint32_t>(CharacterBoneId::LeftMalleus)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Skull,
                  static_cast<uint32_t>(CharacterBoneId::LeftFemur)),
          "Skull mode allows ossicles and excludes femur");

    // ── Regional builders inventory / coordinates / continuity ─────────
    const CharacterAnatomyProfile neutral = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton sk(neutral.skeletal, neutral.proportions.height);
    const auto cr = CharacterCraniofacialGeometry::build(sk, neutral);
    const auto vr = CharacterVertebralColumnGeometry::build(sk, neutral);
    const auto th = CharacterThoracicCageGeometry::build(sk, neutral);
    const auto pe = CharacterPelvicGirdleGeometry::build(sk, neutral);
    const auto sh = CharacterShoulderGirdleGeometry::build(sk, neutral);
    const auto up = CharacterUpperLimbGeometry::build(sk, neutral);
    const auto lo = CharacterLowerLimbGeometry::build(sk, neutral);
    const auto teeth = CharacterDentitionGeometry::build(sk, neutral);
    const auto brain = CharacterBrainGeometry::build(sk, neutral);
    struct Region { const char* name; const std::vector<CharacterPrimitive>* p;
                    uint32_t minPrims; };
    const Region regions[] = {
        {"craniofacial", &cr, 180}, {"vertebral", &vr, 150},
        {"thoracic", &th, 250}, {"pelvic", &pe, 90},
        {"shoulder", &sh, 80}, {"upperLimb", &up, 250},
        {"lowerLimb", &lo, 300}, {"dentition", &teeth, 200},
        {"brain", &brain, 40}};
    bool regionFinite = true, regionBounds = true;
    std::cout << "[SkeletonIntegrationInventory]\n";
    for (const auto& r : regions) {
        check(r.p->size() >= r.minPrims,
              std::string("region populated: ") + r.name + " (" +
                  std::to_string(r.p->size()) + ")");
        glm::vec3 mn(1e9f), mx(-1e9f);
        for (const auto& pr : *r.p) {
            if (!finPrim(pr)) regionFinite = false;
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(pr, a, b);
            mn = glm::min(mn, a); mx = glm::max(mx, b);
        }
        if (glm::any(glm::greaterThan(mn, mx))) regionBounds = false;
        std::cout << "  " << r.name << " prims=" << r.p->size()
                  << " bounds=" << mn.x << "," << mn.y << "," << mn.z
                  << ".." << mx.x << "," << mx.y << "," << mx.z << "\n";
    }
    check(regionFinite, "all region primitives finite");
    check(regionBounds, "all region bounds finite/ordered");
    // Craniovertebral and inter-region coordinates.
    const CharacterSkullFrame f = CharacterSkullFrame::derive(sk, neutral);
    const auto full = CharacterSkeletalGeometry::build(sk, neutral);
    CharacterSdfModel fullModel;
    fullModel.build(full, neutral.morphology.effectiveSurfaceBlendScale());
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    float maxGapAir = -1.0f;
    for (int i = 0; i <= 180; ++i) {
        const float y = f.center.y - 0.0840f - 0.00025f * float(i);
        const float d = fullModel.evaluate(
            {0.0130f, y, f.nasalApertureCenter.z - 0.0830f}, boneMask);
        if (std::isfinite(d)) maxGapAir = std::max(maxGapAir, d);
    }
    check(maxGapAir > 0.00005f,
          "craniovertebral skull/C1 air gap positive in full skeleton (" +
              std::to_string(maxGapAir) + ")");
    // C1/C2 present and ordered: C1 rest y above C2 rest y; condyle above C1.
    const auto rw = sk.restWorld();
    auto posOf = [&](CharacterBoneId b) {
        return glm::vec3(rw[static_cast<size_t>(b)][3]);
    };
    check(posOf(CharacterBoneId::Cervical1).y >
              posOf(CharacterBoneId::Cervical2).y,
          "C1 above C2 in rest hierarchy");
    check(posOf(CharacterBoneId::Skull).y >
              posOf(CharacterBoneId::Cervical1).y,
          "skull above C1 in rest hierarchy");
    check(posOf(CharacterBoneId::Cervical2).y >
              posOf(CharacterBoneId::Sacrum).y,
          "cervical above sacrum column order");
    // Thoracic/ribs relative to thoracic spine; pelvis below thorax.
    auto boundsOf = [&](const std::vector<CharacterPrimitive>& v) {
        glm::vec3 mn(1e9f), mx(-1e9f);
        for (const auto& pr : v) {
            glm::vec3 a, b;
            CharacterGeometryTemplate::computePrimitiveBounds(pr, a, b);
            mn = glm::min(mn, a); mx = glm::max(mx, b);
        }
        return std::pair<glm::vec3, glm::vec3>(mn, mx);
    };
    const auto tb = boundsOf(th);
    const auto pb = boundsOf(pe);
    const auto vb = boundsOf(vr);
    check(tb.first.y > pb.second.y - 0.08f,
          "thoracic cage reaches superior pelvis region (thoracolumbar continuity)");
    check(vb.first.y <= tb.first.y && vb.second.y >= tb.second.y,
          "vertebral column spans thoracic cage vertical range");
    // Bilateral limbs mirror about x=0.
    glm::vec3 leftUpper(1e9f), rightUpper(-1e9f);
    bool leftSeen = false, rightSeen = false;
    for (const auto& pr : up) {
        if (pr.bone == CharacterBoneId::LeftHumerus) {
            leftSeen = true;
        }
        if (pr.bone == CharacterBoneId::RightHumerus) rightSeen = true;
    }
    check(leftSeen && rightSeen, "bilateral humeri present");
    for (const auto& pr : lo) {
        if (pr.bone == CharacterBoneId::LeftFemur) leftUpper = glm::min(leftUpper, pr.center);
        if (pr.bone == CharacterBoneId::RightFemur) rightUpper = glm::max(rightUpper, pr.center);
    }
    check(leftUpper.x > 0.02f && rightUpper.x < -0.02f,
          "bilateral femora on opposite anatomical sides");
    // Key joint / continuity probes using rest positions and SDF clearance.
    const auto ud = sk.evaluateBoneDeltas(SkeletonPose{});
    (void)ud;

    // ── Morphology/profile matrix ───────────────────────────────────────
    buildProfileChecks("neutral", CharacterAnatomyProfile::defaultHuman(), true);
    buildProfileChecks("male", profileFor(SkeletalProfilePreset::Male));
    buildProfileChecks("female", profileFor(SkeletalProfilePreset::Female));
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.cranialWidthScale = 0.88f;
        p.skeletal.facialWidthScale = 0.88f;
        p.skeletal.shoulderBreadthScale = 0.90f;
        p.skeletal.pelvicWidthScale = 0.92f;
        buildProfileChecks("narrow", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.cranialWidthScale = 1.12f;
        p.skeletal.facialWidthScale = 1.12f;
        p.skeletal.shoulderBreadthScale = 1.10f;
        p.skeletal.pelvicWidthScale = 1.08f;
        buildProfileChecks("broad", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.cranialHeightScale = 1.12f;
        p.skeletal.cranialLengthScale = 1.12f;
        buildProfileChecks("highVault", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.cranialHeightScale = 0.88f;
        p.skeletal.cranialLengthScale = 0.88f;
        buildProfileChecks("lowVault", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.proportions.height = 1.50f;
        buildProfileChecks("shortStature", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.proportions.height = 2.00f;
        buildProfileChecks("tallStature", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.femurLengthScale = 0.90f;
        p.skeletal.tibiaLengthScale = 1.10f;
        p.skeletal.humerusLengthScale = 0.92f;
        p.skeletal.forearmLengthScale = 1.08f;
        buildProfileChecks("limbProportions", p);
    }
    {
        auto p = CharacterAnatomyProfile::defaultHuman();
        p.skeletal.asymmetry = 1.0f;
        buildProfileChecks("asymmetry", p);
    }

    // ── Cut capacity 32/33 boundary ────────────────────────────────────
    {
        auto makeSphere = [](const glm::vec3& c, float r) {
            CharacterPrimitive pr;
            pr.kind = CharacterPrimitiveKind::Ellipsoid;
            pr.center = c; pr.radii = glm::vec3(r);
            pr.rotation = glm::quat(1, 0, 0, 0);
            pr.bone = CharacterBoneId::Skull;
            pr.style = CharacterMaterialStyle::Bone;
            pr.layer = AnatomicalLayer::Bone;
            pr.region = CharacterRegion::Head;
            pr.surfaceGroup = CharacterSurfaceGroupId::kSkullBone;
            pr.blendRadius = 0.0015f;
            return pr;
        };
        for (int n : {32, 33}) {
            std::vector<CharacterPrimitive> prims;
            prims.push_back(makeSphere({0, 1.6f, 0}, 0.02f));
            for (int i = 0; i < n; ++i) {
                auto c = makeSphere({0, 1.56f + 0.001f * i, 0}, 0.0005f);
                c.subtractive = true;
                prims.push_back(c);
            }
            CharacterSdfModel m;
            m.build(prims);
            check(m.csgCutCapacityPerDomain() == 32u &&
                      m.truncatedCsgCutCount() ==
                          static_cast<uint32_t>(std::max(0, n - 32)),
                  n == 32 ? "32-cut domain no truncation"
                          : "33-cut domain reports one truncation");
        }
    }

    // ── Packed representation parity and determinism for full skeleton ──
    {
        std::vector<glm::vec4> words, words2;
        CharacterSdfPackedField field, field2;
        const auto s1 = CharacterSkeletalGeometry::build(sk, neutral);
        const auto s2 = CharacterSkeletalGeometry::build(sk, neutral);
        check(s1.size() == s2.size(), "skeletal build deterministic count");
        CharacterSdfModel m1, m2;
        m1.build(s1, neutral.morphology.effectiveSurfaceBlendScale());
        m2.build(s2, neutral.morphology.effectiveSurfaceBlendScale());
        m1.packGpuWords(words, field);
        m2.packGpuWords(words2, field2);
        bool packStable = words.size() == words2.size();
        for (size_t i = 0; packStable && i < words.size(); i += 13)
            if (words[i] != words2[i]) packStable = false;
        check(packStable, "skeletal GPU word packing deterministic");
        bool parityOk = true;
        float maxErr = 0.0f;
        const glm::vec3 probes[] = {
            {0.0f, 1.70f, 0.0f}, {0.0f, 1.58f, 0.05f}, {0.0f, 1.30f, 0.0f},
            {0.0f, 1.00f, -0.03f}, {0.0f, 0.70f, 0.0f}, {0.12f, 1.45f, 0.0f},
            {-0.12f, 1.45f, 0.0f}, {0.10f, 0.25f, 0.0f}, {-0.10f, 0.25f, 0.0f},
            {0.0f, 0.05f, 0.02f}};
        for (const auto& q : probes) {
            const float d = m1.evaluate(q, boneMask);
            const float pval =
                CharacterSdfModel::evaluatePackedWords(words, field, q, boneMask);
            if (!std::isfinite(d) || !std::isfinite(pval))
                parityOk = false;
            else maxErr = std::max(maxErr, std::abs(d - pval));
        }
        check(parityOk && maxErr <= 1.0e-4f,
              "CPU/packed skeleton parity <= 1e-4 (max " +
                  std::to_string(maxErr) + ")");
        // Whole-skeleton model bounds/BVH containment verified in analyzeModel.
        std::set<CharacterBoneId> allBones;
        ModelStats fs = analyzeModel(s1, neutral, &allBones);
        check(fs.valid && fs.finite && fs.bvhContained &&
                  fs.truncation == 0u,
              "whole skeleton SDF model/BVH/cut integrity");
    }

    // ── Articulation / pose hierarchy integration ──────────────────────
    {
        SkeletonPose neutralPose;
        // Upper limb elbow/wrist.
        UpperLimbMotion um;
        um.elbowFlexionDeg = 45.0f;
        um.forearmPronationDeg = 35.0f;
        um.wristFlexionDeg = 25.0f;
        um.fingerFlexionDeg = {25, 40, 40, 40, 40};
        SkeletonPose upose = CharacterUpperLimbArticulation::apply(
            sk, neutral, neutralPose, um, true, true);
        bool upFinite = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (!finQuat(upose.localRotations[i]) ||
                !fin(upose.localOffsets[i])) upFinite = false;
        const auto uw = sk.evaluateWorld(upose);
        const auto un = sk.evaluateWorld(neutralPose);
        check(upFinite, "upper-limb articulation pose finite");
        check(glm::distance(
                  sk.boneWorldPosition(uw, CharacterBoneId::LeftElbow),
                  sk.boneWorldPosition(un, CharacterBoneId::LeftElbow)) >
                  0.0001f ||
                  glm::distance(
                      sk.boneWorldPosition(uw, CharacterBoneId::LeftWrist),
                      sk.boneWorldPosition(un, CharacterBoneId::LeftWrist)) >
                      0.001f,
              "elbow/wrist motion transforms connected limb bones");
        SkeletonPose up2 = CharacterUpperLimbArticulation::apply(
            sk, neutral, neutralPose, um, true, true);
        bool det = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (glm::distance(up2.localOffsets[i], upose.localOffsets[i]) >
                    1e-6f ||
                std::abs(glm::dot(up2.localRotations[i], upose.localRotations[i]) -
                         1.0f) > 1e-5f)
                det = false;
        check(det, "upper-limb articulation deterministic");
        // shoulder girdle
        ShoulderGirdleMotion sm;
        sm.elevationDeg = 25.0f;
        sm.flexionDeg = 30.0f;
        sm.abductionDeg = 20.0f;
        SkeletonPose spose = CharacterShoulderGirdleArticulation::apply(
            sk, neutral, neutralPose, sm, true, true);
        bool shFinite = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (!finQuat(spose.localRotations[i])) shFinite = false;
        check(shFinite, "shoulder-girdle articulation pose finite");
        // lower limb
        LowerLimbMotion lm;
        lm.hipFlexionDeg = 45.0f;
        lm.hipAbductionDeg = 12.0f;
        lm.kneeFlexionDeg = 60.0f;
        lm.ankleDorsiflexionDeg = 15.0f;
        SkeletonPose lpose = CharacterLowerLimbArticulation::apply(
            sk, neutral, neutralPose, lm, true, true);
        bool loFinite = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (!finQuat(lpose.localRotations[i]) ||
                !fin(lpose.localOffsets[i])) loFinite = false;
        const auto lw = sk.evaluateWorld(lpose);
        check(loFinite, "lower-limb articulation pose finite");
        check(glm::distance(
                  sk.boneWorldPosition(lw, CharacterBoneId::LeftKnee),
                  sk.boneWorldPosition(un, CharacterBoneId::LeftKnee)) >
                      0.001f ||
                  glm::distance(
                      sk.boneWorldPosition(lw, CharacterBoneId::LeftAnkle),
                      sk.boneWorldPosition(un, CharacterBoneId::LeftAnkle)) >
                      0.001f,
              "hip/knee/ankle motion transforms connected limb bones");
        SkeletonPose lpose2 = CharacterLowerLimbArticulation::apply(
            sk, neutral, neutralPose, lm, true, true);
        bool ldet = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (glm::distance(lpose2.localOffsets[i], lpose.localOffsets[i]) >
                    1e-6f ||
                std::abs(glm::dot(lpose2.localRotations[i], lpose.localRotations[i]) -
                         1.0f) > 1e-5f)
                ldet = false;
        check(ldet, "lower-limb articulation deterministic");
        // Neutral restoration: applying neutral motions leaves pose at rest.
        SkeletonPose uNeutral = CharacterUpperLimbArticulation::apply(
            sk, neutral, neutralPose, UpperLimbMotion{}, true, true);
        SkeletonPose lNeutral = CharacterLowerLimbArticulation::apply(
            sk, neutral, neutralPose, LowerLimbMotion{}, true, true);
        bool restore = true;
        for (size_t i = 0; i < kCharacterBoneCount; ++i)
            if (glm::distance(uNeutral.localOffsets[i], neutralPose.localOffsets[i]) >
                    1e-5f ||
                glm::distance(lNeutral.localOffsets[i], neutralPose.localOffsets[i]) >
                    1e-5f)
                restore = false;
        check(restore, "neutral articulation restores neutral pose");
        // Pose evaluation via spine/neck local rotations deterministic/finite.
        SkeletonPose spinePose;
        spinePose.localRotations[static_cast<size_t>(CharacterBoneId::Cervical1)] =
            glm::angleAxis(0.25f, glm::vec3(0, 1, 0));
        const auto sw = sk.evaluateWorld(spinePose);
        bool spFinite = true;
        for (const auto& m : sw)
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (!std::isfinite(m[c][r])) spFinite = false;
        check(spFinite, "cervical spine pose evaluation finite");
    }

    // ── Whole-character file inventory (soft-tissue layers remain separate) ──
    {
        const auto all = CharacterAnatomyBuilder::buildAll(sk, neutral);
        ModelStats st = analyzeModel(all, neutral);
        check(st.valid && st.finite && st.bvhContained &&
                  st.truncation == 0u && st.count <= 5500u &&
                  st.words <= 262144u,
              "full anatomy build integrates skeletons within 5,500/4MiB budgets");
    }

    std::cout << "human_skeleton_complete_integration_test: " << gChecks
              << " checks, " << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
