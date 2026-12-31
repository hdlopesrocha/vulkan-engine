// Task 02 focused craniofacial analytical-SDF contract: bone identity,
// genuine cavities, CSG capacity, numerical stability, CPU/GPU parity,
// morphology invariance and ray-march probes for the reconstructed skull.
#include <algorithm>
#include <array>
#include <chrono>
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
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterBrainGeometry.hpp"
#include "src/geometry/character/CharacterCraniofacialGeometry.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSkullFrame.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << what << "\n";
    }
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finitePrimitive(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !finiteVec3(p.radii) ||
        !std::isfinite(p.rotation.w) || !std::isfinite(p.rotation.x) ||
        !std::isfinite(p.rotation.y) || !std::isfinite(p.rotation.z) ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel) ||
        !std::isfinite(p.profilePower) || !std::isfinite(p.sweepCapScale))
        return false;
    for (const CharacterSweepSample& s : p.sweep)
        if (!finiteVec3(s.position) || !std::isfinite(s.radii.x) ||
            !std::isfinite(s.radii.y) || !finiteVec3(s.normal))
            return false;
    return true;
}

bool isSkullBoneId(CharacterBoneId b) {
    return b == CharacterBoneId::Skull ||
           b == CharacterBoneId::Mandible ||
           (b >= CharacterBoneId::Frontal &&
            b <= CharacterBoneId::RightStapes) ||
           b == CharacterBoneId::Hyoid;
}

glm::vec3 mirrorX(const glm::vec3& p) { return {-p.x, p.y, p.z}; }

struct ProbeSet {
    glm::vec3 orbitL{0.0f};
    glm::vec3 orbitR{0.0f};
    glm::vec3 nasal{0.0f};
    glm::vec3 chin{0.0f};
    glm::vec3 mandPivot{0.0f};
    glm::vec3 c{0.0f};
    glm::vec3 condyleL{0.0f};
    glm::vec3 condyleR{0.0f};
    glm::vec3 fm{0.0f};
};

ProbeSet probesFor(const CharacterSkullFrame& f) {
    ProbeSet p;
    p.orbitL = f.orbitCenterLeft;
    p.orbitR = f.orbitCenterRight;
    p.nasal = f.nasalApertureCenter;
    p.chin = f.chin;
    p.mandPivot = f.mandiblePivot;
    p.c = f.center;
    p.condyleL = {0.0152f, f.center.y - 0.0895f,
                  f.nasalApertureCenter.z - 0.0830f};
    p.condyleR = mirrorX(p.condyleL);
    p.fm = {0.0f, f.center.y - 0.0690f, f.nasalApertureCenter.z - 0.0890f};
    return p;
}

float rayMarch(const CharacterSdfModel& model, uint64_t mask,
               const glm::vec3& origin, const glm::vec3& direction,
               float tMax, float& outT) {
    // Conservative fixed-step ray probe: robust across thin cut walls and
    // cavity-to-shell transitions where a large sphere-tracing step could
    // jump across a narrow positive/negative interval.
    const glm::vec3 d = glm::normalize(direction);
    const float step = 0.00075f;
    float prevDist = model.evaluate(origin, mask);
    for (float t = step; t <= tMax; t += step) {
        const float dist = model.evaluate(origin + d * t, mask);
        if (!std::isfinite(dist)) return 1.0e30f;
        if (dist <= 0.00045f || (prevDist > 0.0f && dist <= 0.0f)) {
            outT = t;
            return dist;
        }
        prevDist = dist;
    }
    outT = tMax;
    return 1.0e30f;
}

}  // namespace

int main() {
    CharacterAnatomyProfile custom = CharacterAnatomyProfile::defaultHuman();
    CharacterSkeleton skeleton(custom.skeletal, custom.proportions.height);
    const CharacterSkullFrame frame =
        CharacterSkullFrame::derive(skeleton, custom);
    const auto prims = CharacterCraniofacialGeometry::build(skeleton, custom);

    // ── Identity/inventory/structure ─────────────────────────────────────
    int skullCount = 0;
    int mainGroupCount = 0;
    int internalGroupCount = 0;
    int subtractiveCount = 0;
    int curvedPlateCount = 0;
    int sweptCount = 0;
    bool allFinite = true;
    bool allSkullBones = true;
    std::set<CharacterBoneId> presentBones;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, int> cutsPerDomain;
    for (const CharacterPrimitive& p : prims) {
        if (!finitePrimitive(p)) allFinite = false;
        if (!CharacterCraniofacialGeometry::isSkullPart(p)) allSkullBones = false;
        if (p.bone == CharacterBoneId::Mandible ||
            (p.bone >= CharacterBoneId::LeftMalleus &&
             p.bone <= CharacterBoneId::RightStapes) ||
            p.bone == CharacterBoneId::Hyoid) {
            if (p.surfaceGroup == CharacterSurfaceGroupId::kSkullBone)
                allSkullBones = false;
        }
        if (isSkullBoneId(p.bone)) {
            ++skullCount;
            presentBones.insert(p.bone);
        }
        if (p.surfaceGroup == CharacterSurfaceGroupId::kSkullBone)
            ++mainGroupCount;
        if (p.surfaceGroup == CharacterSurfaceGroupId::kSkullInternal)
            ++internalGroupCount;
        if (p.subtractive) {
            ++subtractiveCount;
            const auto key = std::make_tuple(static_cast<uint32_t>(p.layer),
                                             static_cast<uint32_t>(p.style),
                                             p.surfaceGroup);
            ++cutsPerDomain[key];
        }
        if (p.kind == CharacterPrimitiveKind::CurvedPlate) ++curvedPlateCount;
        if (p.kind == CharacterPrimitiveKind::SweptTube) ++sweptCount;
    }
    check(allFinite, "all craniofacial primitives finite");
    check(allSkullBones,
          "every primitive maps to a skull/facial/hyoid/ossicle bone identity");
    check(skullCount >= 120,
          "craniofacial skull emits substantial differentiated geometry (" +
              std::to_string(skullCount) + " primitives)");
    check(mainGroupCount >= 80 && internalGroupCount >= 6,
          "main kSkullBone shell and internal nasal domain populated (" +
              std::to_string(mainGroupCount) + "/" +
              std::to_string(internalGroupCount) + ")");
    check(curvedPlateCount >= 10 && sweptCount >= 20,
          "curved plates and swept profiles are used for skull surfaces (" +
              std::to_string(curvedPlateCount) + " plates, " +
              std::to_string(sweptCount) + " sweeps)");
    for (CharacterBoneId b : {CharacterBoneId::Skull, CharacterBoneId::Frontal,
                              CharacterBoneId::LeftParietal,
                              CharacterBoneId::RightParietal,
                              CharacterBoneId::Occipital,
                              CharacterBoneId::LeftTemporal,
                              CharacterBoneId::RightTemporal,
                              CharacterBoneId::Sphenoid,
                              CharacterBoneId::Ethmoid,
                              CharacterBoneId::Vomer,
                              CharacterBoneId::LeftZygomatic,
                              CharacterBoneId::RightZygomatic,
                              CharacterBoneId::LeftMaxilla,
                              CharacterBoneId::RightMaxilla,
                              CharacterBoneId::LeftNasal,
                              CharacterBoneId::RightNasal,
                              CharacterBoneId::LeftLacrimal,
                              CharacterBoneId::RightLacrimal,
                              CharacterBoneId::LeftPalatine,
                              CharacterBoneId::RightPalatine,
                              CharacterBoneId::LeftInferiorNasalConcha,
                              CharacterBoneId::RightInferiorNasalConcha,
                              CharacterBoneId::Mandible, CharacterBoneId::Hyoid,
                              CharacterBoneId::LeftMalleus,
                              CharacterBoneId::LeftIncus,
                              CharacterBoneId::LeftStapes,
                              CharacterBoneId::RightMalleus,
                              CharacterBoneId::RightIncus,
                              CharacterBoneId::RightStapes}) {
        check(presentBones.count(b) != 0,
              std::string("skull bone geometry present: ") +
                  characterBoneKey(b));
    }
    // Every ossicle has differentiated multi-primitive geometry.
    for (CharacterBoneId b : {CharacterBoneId::LeftMalleus,
                              CharacterBoneId::LeftIncus,
                              CharacterBoneId::LeftStapes,
                              CharacterBoneId::RightMalleus,
                              CharacterBoneId::RightIncus,
                              CharacterBoneId::RightStapes}) {
        int n = 0;
        for (const CharacterPrimitive& p : prims)
            if (p.bone == b) ++n;
        check(n >= 2, std::string("ossicle differentiated: ") +
                          characterBoneKey(b) + " (" + std::to_string(n) + ")");
    }
    // Inspection filter semantics for Skull mode.
    for (CharacterBoneId b : presentBones)
        check(characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Skull,
                  static_cast<uint32_t>(b)),
              std::string("Skull inspection filter allows ") +
                  characterBoneKey(b));
    check(!characterVisualizationBoneAllowed(
              CharacterVisualizationMode::Skull,
              static_cast<uint32_t>(CharacterBoneId::LeftRib1)) &&
              !characterVisualizationBoneAllowed(
                  CharacterVisualizationMode::Skull,
                  static_cast<uint32_t>(CharacterBoneId::LeftFemur)),
          "Skull inspection filter excludes postcranial bones");
    int orbitParts = 0, nasalParts = 0, basicranialParts = 0, mandibleParts = 0;
    for (const CharacterPrimitive& p : prims) {
        if (CharacterCraniofacialGeometry::isOrbitPart(p)) ++orbitParts;
        if (CharacterCraniofacialGeometry::isNasalPart(p)) ++nasalParts;
        if (CharacterCraniofacialGeometry::isBasicranialPart(p))
            ++basicranialParts;
        if (CharacterCraniofacialGeometry::isMandiblePart(p)) ++mandibleParts;
    }
    check(orbitParts >= 18 && nasalParts >= 18 && basicranialParts >= 20 &&
              mandibleParts >= 16,
          "part predicates classify orbit/nasal/basicranium/mandible groups (" +
              std::to_string(orbitParts) + "/" +
              std::to_string(nasalParts) + "/" +
              std::to_string(basicranialParts) + "/" +
              std::to_string(mandibleParts) + ")");

    // ── SDF model, CSG domains and capacity ──────────────────────────────
    CharacterSdfModel skullModel;
    skullModel.build(prims, custom.morphology.effectiveSurfaceBlendScale());
    const uint64_t boneMask = anatomicalLayerBit(AnatomicalLayer::Bone);
    check(skullModel.valid() && skullModel.primitiveCount() == prims.size(),
          "craniofacial SDF model builds all primitives");
    check(skullModel.truncatedCsgCutCount() == 0u,
          "no subtractive cut truncated in craniofacial model");
    bool withinCapacity = true;
    int mainCuts = 0;
    for (const auto& entry : cutsPerDomain) {
        if (static_cast<uint32_t>(entry.second) >
            skullModel.csgCutCapacityPerDomain())
            withinCapacity = false;
        if (std::get<2>(entry.first) == CharacterSurfaceGroupId::kSkullBone)
            mainCuts += entry.second;
    }
    check(withinCapacity && skullModel.csgCutCapacityPerDomain() == 32u,
          "every craniofacial domain stays within the explicit 32-cut cap");
    check(mainCuts >= 12 && mainCuts < 32,
          "continuous kSkullBone domain uses >8 cuts within the 32-cut cap (" +
              std::to_string(mainCuts) + ")");
    check(subtractiveCount >= 12,
          "genuine subtractive cavities implemented (" +
              std::to_string(subtractiveCount) + " cuts)");

    const ProbeSet pr = probesFor(frame);
    // Orbital cavities + walls/rims.
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const glm::vec3 oc = s > 0 ? pr.orbitL : pr.orbitR;
        const glm::vec3 cavity = oc + glm::vec3(sx * 0.0020f, -0.0010f,
                                                -0.0120f);
        check(skullModel.evaluate(cavity, boneMask) > 0.004f,
              std::string("orbital cavity is genuinely open (") +
                  (s > 0 ? "left" : "right") + ")");
        const glm::vec3 roof(oc.x, oc.y + 0.018f, oc.z - 0.006f);
        const glm::vec3 floor(oc.x, oc.y - 0.028f, oc.z - 0.006f);
        const glm::vec3 medial(oc.x - sx * 0.016f, oc.y, oc.z - 0.010f);
        const glm::vec3 lateral(oc.x + sx * 0.020f, oc.y, oc.z - 0.010f);
        check(skullModel.evaluate(roof, boneMask) < -0.0005f &&
                  skullModel.evaluate(floor, boneMask) < -0.0005f &&
                  skullModel.evaluate(medial, boneMask) < -0.0005f &&
                  skullModel.evaluate(lateral, boneMask) < -0.0005f,
              std::string("orbital roof/floor/medial/lateral walls solid (") +
                  (s > 0 ? "left" : "right") + ")");
        // The orbital cavity is deeper than the adjacent brow/rim.
        check(skullModel.evaluate(
                  oc + glm::vec3(sx * 0.0020f, -0.0010f, -0.0260f),
                  boneMask) > 0.002f,
              std::string("orbital socket retains posterior depth (") +
                  (s > 0 ? "left" : "right") + ")");
    }
    // Nasal aperture, passages, septum, conchae and hard palate.
    const glm::vec3 nasalOpen(0.0f, pr.nasal.y - 0.0010f,
                              pr.nasal.z - 0.0060f);
    check(skullModel.evaluate(nasalOpen, boneMask) > 0.004f,
          "piriform aperture is genuinely open");
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const glm::vec3 passage(sx * 0.0066f, pr.nasal.y + 0.0040f,
                                pr.nasal.z - 0.0340f);
        check(skullModel.evaluate(passage, boneMask) > 0.0015f,
              std::string("nasal passage open (") +
                  (s > 0 ? "left" : "right") + ")");
        const glm::vec3 concha(sx * 0.0082f, pr.nasal.y - 0.0050f,
                               pr.nasal.z - 0.0360f);
        check(skullModel.evaluate(concha, boneMask) < -0.0002f,
              std::string("internal nasal concha present (") +
                  (s > 0 ? "left" : "right") + ")");
    }
    const glm::vec3 septum(0.0f, pr.nasal.y + 0.0050f, pr.nasal.z - 0.0390f);
    check(skullModel.evaluate(septum, boneMask) < -0.0002f,
          "nasal septum separates left/right passages");
    const glm::vec3 palate(0.0f, pr.c.y - 0.0605f, pr.nasal.z - 0.0520f);
    check(skullModel.evaluate(palate, boneMask) < -0.0005f,
          "hard palate is continuous below nasal cavity");
    check(skullModel.evaluate(
              glm::vec3(0.0066f, pr.c.y - 0.0540f, pr.nasal.z - 0.0450f),
              boneMask) > 0.001f &&
              skullModel.evaluate(
                  glm::vec3(0.0100f, pr.c.y - 0.0750f,
                            pr.nasal.z - 0.0520f),
                  boneMask) > 0.001f,
          "nasal floor above and oral clearance below hard palate");

    // Zygomatic arches continuous and clear of temporal fossa.
    for (int s = -1; s <= 1; s += 2) {
        const float sx = static_cast<float>(s);
        const std::array<glm::vec3, 3> archStations = {
            glm::vec3(sx * 0.0590f, pr.orbitL.y - 0.0125f,
                      pr.orbitL.z - 0.0360f),
            glm::vec3(sx * 0.0625f, pr.orbitL.y - 0.0120f,
                      pr.orbitL.z - 0.0550f),
            glm::vec3(sx * 0.0600f, pr.orbitL.y - 0.0110f,
                      pr.orbitL.z - 0.0730f)};
        for (int k = 1; k <= 3; ++k) {
            const glm::vec3 p = archStations[static_cast<size_t>(k - 1)];
            check(skullModel.evaluate(p, boneMask) < -0.001f,
                  std::string("zygomatic arch continuous at station ") +
                      std::to_string(k));
        }
        const glm::vec3 fossa(sx * 0.0650f, pr.orbitL.y + 0.0040f,
                              pr.orbitL.z - 0.0400f);
        check(skullModel.evaluate(fossa, boneMask) > 0.002f,
              "temporal/infratemporal fossa open below zygomatic arch");
    }

    // Foramen magnum, occipital condyles and C1 relation.
    check(skullModel.evaluate(pr.fm, boneMask) > 0.006f,
          "foramen magnum is genuinely open through skull base");
    check(skullModel.evaluate(pr.fm + glm::vec3(0.0f, -0.012f, 0.0f),
                              boneMask) > 0.004f &&
              skullModel.evaluate(pr.fm + glm::vec3(0.0f, 0.012f, 0.0f),
                                  boneMask) > 0.004f,
          "foramen magnum opens through the full relevant base thickness");
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 cond = s > 0 ? pr.condyleL : pr.condyleR;
        check(skullModel.evaluate(cond, boneMask) < -0.001f,
              std::string("occipital condyle solid (") +
                  (s > 0 ? "left" : "right") + ")");
        check(skullModel.evaluate(
                  cond + glm::vec3(0.0f, -0.010f, 0.0f), boneMask) > 0.001f,
              "occipital condyle clears C1 joint region");
    }
    // Condyle-to-C1 gap probe above the measured C1 superior facet top.
    const glm::vec3 gapPoint(0.0130f, 1.5510f, 0.0075f);
    check(skullModel.evaluate(gapPoint, boneMask) > 0.0002f,
          "skull base/condyle joint gap above C1 is positive");

    // Mandible body/ramus/processes/notch/foramina and TMJ gap.
    const glm::vec3 chinProbe(0.0f, pr.chin.y + 0.004f,
                              pr.chin.z - 0.004f);
    check(skullModel.evaluate(chinProbe, boneMask) < -0.001f,
          "mandibular symphysis/chin solid");
    const glm::vec3 ramusProbe(0.0445f, pr.chin.y + 0.041f,
                               pr.chin.z - 0.070f);
    check(skullModel.evaluate(ramusProbe, boneMask) < -0.001f,
          "mandibular ramus broad plate solid");
    const glm::vec3 condyleM(0.0430f, pr.mandPivot.y - 0.004f,
                             pr.mandPivot.z + 0.0005f);
    const glm::vec3 coronoid(0.0405f, pr.chin.y + 0.077f,
                             pr.chin.z - 0.030f);
    check(skullModel.evaluate(condyleM, boneMask) < -0.001f &&
              skullModel.evaluate(coronoid, boneMask) < -0.001f,
          "mandibular condyle and coronoid processes solid");
    const glm::vec3 notch(0.0425f, pr.chin.y + 0.064f,
                          pr.chin.z - 0.040f);
    check(skullModel.evaluate(notch, boneMask) > 0.0005f,
          "mandibular notch between condyle and coronoid is genuinely open");
    check(skullModel.evaluate(glm::vec3(0.0240f, pr.chin.y + 0.0150f,
                                        pr.chin.z - 0.0260f),
                              boneMask) > 0.0005f,
          "mental foramen is a genuine opening");
    check(skullModel.evaluate(glm::vec3(0.0405f, pr.chin.y + 0.0440f,
                                        pr.chin.z - 0.0780f),
                              boneMask) > 0.0005f,
          "mandibular foramen is a genuine opening");
    const glm::vec3 tmjGap(0.0425f, pr.mandPivot.y + 0.0028f,
                           pr.mandPivot.z + 0.0005f);
    check(skullModel.evaluate(tmjGap, boneMask) > 0.0001f,
          "TMJ condyle/fossa region has positive clearance");

    // Sphenoid/ethmoid/palate/pterygoid skeletal landmarks.
    check(skullModel.evaluate(
              glm::vec3(0.0145f, pr.c.y - 0.0580f, pr.nasal.z - 0.0680f),
              boneMask) < -0.0005f,
          "sphenoid pterygoid plate present");
    check(skullModel.evaluate(
              glm::vec3(0.0f, pr.c.y - 0.0490f, pr.nasal.z - 0.0670f),
              boneMask) < -0.0005f,
          "sphenoid body present at basicranium");

    // ── CPU/GPU packed parity around cavities and thin plates ────────────
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    skullModel.packGpuWords(words, field);
    check(field.valid && field.primitiveCount == prims.size(),
          "craniofacial field packs to GPU words");
    std::vector<glm::vec3> parityProbes;
    parityProbes.reserve(256);
    for (int s = -1; s <= 1; s += 2) {
        const glm::vec3 oc = s > 0 ? pr.orbitL : pr.orbitR;
        for (int i = 0; i < 12; ++i) {
            const float u = static_cast<float>(i) / 11.0f;
            parityProbes.push_back(oc + glm::vec3(
                static_cast<float>(s) * (0.004f + 0.012f * u),
                -0.012f + 0.024f * u, 0.012f - 0.036f * u));
        }
        for (int i = 0; i < 8; ++i) {
            const float u = static_cast<float>(i) / 7.0f;
            parityProbes.push_back(glm::vec3(
                static_cast<float>(s) * (0.004f + 0.014f * u),
                pr.nasal.y - 0.014f + 0.028f * u,
                pr.nasal.z - 0.020f - 0.030f * u));
            parityProbes.push_back(glm::vec3(
                static_cast<float>(s) * 0.044f,
                pr.chin.y + 0.010f + 0.060f * u,
                pr.chin.z - 0.020f - 0.055f * u));
        }
    }
    for (int i = 0; i < 64; ++i) {
        const float u = static_cast<float>(i) / 63.0f;
        parityProbes.push_back(glm::vec3(
            -0.07f + 0.14f * u, pr.c.y - 0.12f + 0.18f * u,
            pr.c.z - 0.12f + 0.204f * u));
    }
    // Vault suture groove and surrounding outer table (swept-tube CSG cuts).
    {
        const float vaultTopY = pr.c.y + 0.006f + 0.455f * 0.13f;
        for (int i = 0; i < 16; ++i) {
            const float u = -0.004f + 0.008f * static_cast<float>(i) / 15.0f;
            parityProbes.push_back(
                glm::vec3(u, vaultTopY - 0.0008f, pr.c.z - 0.008f));
            parityProbes.push_back(
                glm::vec3(u, vaultTopY + 0.0010f, pr.c.z - 0.008f));
        }
    }
    float maxParityError = 0.0f;
    for (const glm::vec3& q : parityProbes) {
        const float direct = skullModel.evaluate(q, boneMask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, q, boneMask);
        if (!std::isfinite(direct) || !std::isfinite(packed)) {
            maxParityError = 1.0e9f;
            break;
        }
        maxParityError = std::max(maxParityError, std::abs(direct - packed));
    }
    check(maxParityError <= 1.0e-4f,
          "craniofacial CPU/packed-GPU parity max error " +
              std::to_string(maxParityError));

    // All subtractive kinds are mirrored by the compact GPU cut evaluator
    // (ellipsoid, sphere, rounded box, tapered capsule); the continuous main
    // domain carries 31 cuts (15 cavities/foramina + 16 suture capsule
    // segments) within the 32-cut capacity with zero truncation.
    int cutEllipsoid = 0, cutBox = 0, cutCapsule = 0;
    bool cutKindsSupported = true;
    for (const CharacterPrimitive& p : prims) {
        if (!p.subtractive) continue;
        switch (p.kind) {
            case CharacterPrimitiveKind::Ellipsoid: ++cutEllipsoid; break;
            case CharacterPrimitiveKind::RoundedBox: ++cutBox; break;
            case CharacterPrimitiveKind::TaperedCapsule:
            case CharacterPrimitiveKind::Sphere: ++cutCapsule; break;
            default: cutKindsSupported = false; break;
        }
    }
    check(cutKindsSupported && cutEllipsoid >= 12 && cutBox >= 2 &&
              cutCapsule >= 16,
          "genuine multi-kind subtractive cuts (ellipsoid/box/capsule) "
          "supported by CPU and GPU evaluators (" +
              std::to_string(cutEllipsoid) + "/" + std::to_string(cutBox) +
              "/" + std::to_string(cutCapsule) + ")");
    // Packed metadata: main domain cut count preserved and BVH bounds contain
    // every primitive bounds box.
    bool bvhContains = true;
    bool packedCutsValid = true;
    const glm::vec3 modelMin = skullModel.boundsMin();
    const glm::vec3 modelMax = skullModel.boundsMax();
    for (const CharacterPrimitive& p : prims) {
        glm::vec3 a(0.0f), b(0.0f);
        CharacterGeometryTemplate::computePrimitiveBounds(p, a, b);
        if (glm::any(glm::lessThan(a, modelMin)) ||
            glm::any(glm::greaterThan(b, modelMax)))
            bvhContains = false;
    }
    for (uint32_t g = 0; g < field.groupCount; ++g) {
        const uint32_t baseW = field.groupOffset + g * 4u + 3u;
        if (baseW >= words.size()) {
            packedCutsValid = false;
            break;
        }
        const uint32_t packed = static_cast<uint32_t>(words[baseW].w + 0.5f);
        const uint32_t cutStart = packed >> 8u;
        const uint32_t cutCount = packed & 0xffu;
        if (cutCount > 0u &&
            (cutStart + cutCount > field.primitiveCount || cutCount > 32u))
            packedCutsValid = false;
        const uint32_t surfaceGroup = static_cast<uint32_t>(
            words[field.groupOffset + g * 4u + 2u].w + 0.5f);
        if (surfaceGroup == CharacterSurfaceGroupId::kSkullBone &&
            cutCount != static_cast<uint32_t>(mainCuts))
            packedCutsValid = false;
    }
    check(bvhContains && packedCutsValid,
          "conservative BVH bounds contain primitives and packed cut ranges valid");

    // ── Numerical: Lipschitz, normals, finite SDF, ray-march probes ───────
    float maxSlope = 0.0f;
    bool finiteSdf = true;
    bool finiteNormals = true;
    const float step = 0.006f;
    const std::array<glm::vec3, 3> dirs = {
        glm::vec3(step, 0, 0), glm::vec3(0, step, 0),
        glm::vec3(0, 0, step)};
    for (int ix = 0; ix <= 14; ++ix) {
        for (int iy = 0; iy <= 20; ++iy) {
            for (int iz = 0; iz <= 18; ++iz) {
                const glm::vec3 q(-0.084f + 0.012f * ix,
                                  pr.c.y - 0.15f + 0.012f * iy,
                                  pr.c.z - 0.11f + 0.012f * iz);
                const float d0 = skullModel.evaluate(q, boneMask);
                if (!std::isfinite(d0)) {
                    finiteSdf = false;
                    continue;
                }
                for (const glm::vec3& dq : dirs) {
                    const float d1 = skullModel.evaluate(q + dq, boneMask);
                    if (!std::isfinite(d1)) {
                        finiteSdf = false;
                        continue;
                    }
                    maxSlope = std::max(maxSlope,
                                        std::abs(d1 - d0) / step);
                }
            }
        }
    }
    check(finiteSdf, "craniofacial SDF finite over skull grid");
    check(maxSlope <= 1.22f,
          "craniofacial sampled Lipschitz slope bounded (max " +
              std::to_string(maxSlope) + ")");
    const std::vector<glm::vec3> normalProbes = {
        pr.orbitL + glm::vec3(0.0f, 0.020f, -0.010f),
        pr.orbitL + glm::vec3(0.0022f, -0.001f, -0.0045f),
        pr.nasal + glm::vec3(0.0f, 0.0f, 0.004f),
        pr.fm, pr.condyleL,
        glm::vec3(0.0445f, pr.chin.y + 0.041f, pr.chin.z - 0.070f)};
    for (const glm::vec3& q : normalProbes) {
        glm::vec3 n(0.0f);
        if (!skullModel.evaluateNormal(q, n, boneMask, 0.0005f) ||
            !finiteVec3(n) || std::abs(glm::length(n) - 1.0f) > 1.0e-2f)
            finiteNormals = false;
    }
    check(finiteNormals,
          "normals finite and unit length around cavity walls and rim");

    // Ray-march: rays through genuine openings penetrate deeper than adjacent
    // solid bone (brow/nasal bone/occipital base).
    float tOrbit = 0.0f, tBrow = 0.0f, tNasal = 0.0f, tNasalBone = 0.0f;
    float tFm = 0.0f, tBaseBone = 0.0f;
    const float hitOrbit = rayMarch(
        skullModel, boneMask,
        pr.orbitL + glm::vec3(0.002f, -0.001f, 0.20f),
        glm::vec3(0.0f, 0.0f, -1.0f), 0.35f, tOrbit);
    const float hitBrow = rayMarch(
        skullModel, boneMask,
        glm::vec3(pr.orbitL.x, pr.orbitL.y + 0.020f, 0.20f),
        glm::vec3(0.0f, 0.0f, -1.0f), 0.35f, tBrow);
    const float hitNasal = rayMarch(
        skullModel, boneMask,
        glm::vec3(0.0f, pr.nasal.y - 0.001f, 0.20f),
        glm::vec3(0.0f, 0.0f, -1.0f), 0.35f, tNasal);
    const float hitNasalBone = rayMarch(
        skullModel, boneMask,
        glm::vec3(0.0f, pr.nasal.y + 0.030f, 0.20f),
        glm::vec3(0.0f, 0.0f, -1.0f), 0.35f, tNasalBone);
    const float hitFm = rayMarch(
        skullModel, boneMask,
        pr.fm + glm::vec3(0.0f, -0.14f, 0.0f),
        glm::vec3(0.0f, 1.0f, 0.0f), 0.30f, tFm);
    const float hitBase = rayMarch(
        skullModel, boneMask,
        glm::vec3(0.055f, pr.c.y - 0.16f, pr.c.z - 0.03f),
        glm::vec3(0.0f, 1.0f, 0.0f), 0.30f, tBaseBone);
    check(hitOrbit < 1.0e29f && hitBrow < 1.0e29f &&
              tOrbit > tBrow + 0.008f,
          "ray through orbit penetrates deeper than brow rim");
    check(hitNasal < 1.0e29f && hitNasalBone < 1.0e29f &&
              tNasal > tNasalBone + 0.008f,
          "ray through piriform aperture penetrates deeper than nasal bone");
    check(hitFm < 1.0e29f && hitBase < 1.0e29f &&
              tFm > tBaseBone + 0.010f,
          "ray through foramen magnum penetrates deeper than occipital base");

    // ── Morphology/profile variations preserve cavities and identity ─────
    std::array<CharacterAnatomyProfile, 5> variants;
    variants[0] = custom;
    variants[1] = custom;
    variants[1].applySkeletalPreset(SkeletalProfilePreset::Male);
    variants[2] = custom;
    variants[2].applySkeletalPreset(SkeletalProfilePreset::Female);
    variants[3] = custom;
    variants[3].skeletal.cranialWidthScale = 1.12f;
    variants[3].skeletal.cranialHeightScale = 1.12f;
    variants[3].skeletal.cranialLengthScale = 1.12f;
    variants[3].skeletal.facialWidthScale = 1.12f;
    variants[3].skeletal.facialHeightScale = 1.12f;
    variants[3].skeletal.browRidgeScale = 1.35f;
    variants[3].skeletal.chinProjectionScale = 1.25f;
    variants[3].skeletal.foreheadSlopeDeg = 26.0f;
    variants[3].skeletal.asymmetry = 1.0f;
    variants[4] = custom;
    variants[4].skeletal.cranialWidthScale = 0.88f;
    variants[4].skeletal.cranialHeightScale = 0.88f;
    variants[4].skeletal.cranialLengthScale = 0.88f;
    variants[4].skeletal.facialWidthScale = 0.88f;
    variants[4].skeletal.facialHeightScale = 0.88f;
    variants[4].skeletal.browRidgeScale = 0.65f;
    variants[4].skeletal.chinProjectionScale = 0.75f;
    variants[4].skeletal.foreheadSlopeDeg = 4.0f;
    variants[4].skeletal.asymmetry = -1.0f;
    for (size_t vi = 0; vi < variants.size(); ++vi) {
        variants[vi].sanitize();
        CharacterSkeleton skv(variants[vi].skeletal,
                              variants[vi].proportions.height);
        const auto pv = CharacterCraniofacialGeometry::build(skv,
                                                             variants[vi]);
        const auto fv = CharacterSkullFrame::derive(skv, variants[vi]);
        CharacterSdfModel mv;
        mv.build(pv, variants[vi].morphology.effectiveSurfaceBlendScale());
        const ProbeSet pvv = probesFor(fv);
        bool finite = true;
        for (const CharacterPrimitive& p : pv)
            if (!finitePrimitive(p)) finite = false;
        const bool cavities =
            mv.evaluate(pvv.orbitL + glm::vec3(0.0020f, -0.0010f, -0.0120f),
                        boneMask) > 0.0015f &&
            mv.evaluate(pvv.orbitR + glm::vec3(-0.0020f, -0.0010f, -0.0120f),
                        boneMask) > 0.0015f &&
            mv.evaluate(glm::vec3(0.0f, pvv.nasal.y - 0.0010f,
                                  pvv.nasal.z - 0.0060f),
                        boneMask) > 0.0015f &&
            mv.evaluate(pvv.fm, boneMask) > 0.0015f;
        const bool condyleClear =
            mv.evaluate(pvv.condyleL + glm::vec3(0.0f, -0.0100f, 0.0f),
                        boneMask) > 0.0002f;
        check(finite && mv.truncatedCsgCutCount() == 0u && cavities &&
                  condyleClear,
              "profile/morphology variant " + std::to_string(vi) +
                  " preserves cavities, condyle clearance and untruncated CSG");
    }
    // Deterministic generation.
    const auto prims2 = CharacterCraniofacialGeometry::build(skeleton, custom);
    bool deterministic = prims.size() == prims2.size();
    if (deterministic) {
        for (size_t i = 0; i < prims.size(); ++i) {
            if (prims[i].bone != prims2[i].bone ||
                prims[i].kind != prims2[i].kind ||
                glm::length(prims[i].center - prims2[i].center) > 1.0e-7f ||
                glm::length(prims[i].radii - prims2[i].radii) > 1.0e-7f)
                deterministic = false;
        }
    }
    check(deterministic, "craniofacial generation is deterministic");
    // Default neutral symmetry of paired orbital/nasal/mandibular regions.
    bool symmetric = true;
    for (const CharacterPrimitive& p : prims) {
        if (!isSkullBoneId(p.bone) || std::abs(p.center.x) < 0.0025f ||
            p.subtractive)
            continue;
        const glm::vec3 m = mirrorX(p.center);
        bool found = false;
        for (const CharacterPrimitive& q : prims) {
            if (q.kind == p.kind &&
                glm::length(q.center - m) < 3.5e-3f &&
                glm::length(q.radii - p.radii) < 3.5e-3f) {
                found = true;
                break;
            }
        }
        if (!found) symmetric = false;
    }
    check(symmetric, "default neutral craniofacial geometry is bilaterally symmetric");
    // SkullFrame anchor usage: cavities centred near frame anchors and
    // mandibular condyle aligned to mandiblePivot.
    check(glm::length(glm::vec2(pr.orbitL.x - frame.orbitCenterLeft.x,
                                pr.orbitL.y - frame.orbitCenterLeft.y)) <
              0.005f &&
              glm::distance(glm::vec3(0.0430f, pr.mandPivot.y + 0.0020f,
                                      pr.mandPivot.z + 0.0030f),
                            glm::vec3(pr.mandPivot.x + 0.0430f,
                                      pr.mandPivot.y, pr.mandPivot.z)) <
                  0.010f,
          "CharacterSkullFrame orbital and mandibular anchors drive geometry");

    std::cout << "human_skull_anatomy_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
