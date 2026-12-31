#include "src/core/character/CharacterLowerLimbLandmarks.hpp"

#include <algorithm>
#include <cmath>

#include <glm/gtc/constants.hpp>

#include "src/core/character/CharacterPelvicGirdleLandmarks.hpp"

namespace {

float clamped(float v, float lo, float hi) {
    if (!std::isfinite(v)) return 0.5f;
    return std::clamp(v, lo, hi);
}

glm::vec3 safeNorm(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    return l > 1.0e-6f ? v / l : fallback;
}

struct PointEntry {
    const char* name;
    glm::vec3 CharacterLowerLimbLandmarks::Side::* ptr;
};

const PointEntry* pointEntries(size_t& count) {
#define LL_P(field) {#field, &CharacterLowerLimbLandmarks::Side::field}
    static const PointEntry entries[] = {
        LL_P(hipJoint), LL_P(femoralHeadCenter), LL_P(femoralHeadFovea),
        LL_P(femoralNeckAxis), LL_P(femoralNeckMid), LL_P(greaterTrochanter),
        LL_P(greaterTrochanterTip), LL_P(lesserTrochanter),
        LL_P(intertrochantericLineStart), LL_P(intertrochantericLineEnd),
        LL_P(intertrochantericCrestStart), LL_P(intertrochantericCrestEnd),
        LL_P(trochantericFossa), LL_P(pectinealLineMid), LL_P(glutealTuberosity),
        LL_P(lineaAsperaTop), LL_P(lineaAsperaMid), LL_P(lineaAsperaBottom),
        LL_P(anteriorShaftMid), LL_P(medialShaftMid), LL_P(lateralShaftMid),
        LL_P(distalMetaphysis), LL_P(medialCondyle), LL_P(lateralCondyle),
        LL_P(medialEpicondyle), LL_P(lateralEpicondyle), LL_P(patellarSurface),
        LL_P(trochlearGroove), LL_P(intercondylarFossa), LL_P(adductorTubercle),
        LL_P(hipCapsuleCenter), LL_P(acetabularLabrumCenter),
        LL_P(patellaCenter), LL_P(patellaBase), LL_P(patellaApex),
        LL_P(patellaAnterior), LL_P(patellaPosterior),
        LL_P(patellaMedialFacet), LL_P(patellaLateralFacet),
        LL_P(patellaCartilage), LL_P(kneeCenter), LL_P(tibiofemoralCenter),
        LL_P(patellofemoralCenter), LL_P(medialCompartmentCenter),
        LL_P(lateralCompartmentCenter), LL_P(medialMeniscusCenter),
        LL_P(lateralMeniscusCenter), LL_P(medialMeniscusAnteriorRoot),
        LL_P(medialMeniscusPosteriorRoot), LL_P(lateralMeniscusAnteriorRoot),
        LL_P(lateralMeniscusPosteriorRoot), LL_P(aclOrigin), LL_P(aclInsertion),
        LL_P(pclOrigin), LL_P(pclInsertion), LL_P(mclOrigin), LL_P(mclInsertion),
        LL_P(lclOrigin), LL_P(lclInsertion), LL_P(patellarLigamentOrigin),
        LL_P(patellarLigamentInsertion), LL_P(quadricepsTendonPoint),
        LL_P(medialRetinaculumStart), LL_P(medialRetinaculumEnd),
        LL_P(lateralRetinaculumStart), LL_P(lateralRetinaculumEnd),
        LL_P(kneeCapsuleCenter), LL_P(tibialPlateauCenter),
        LL_P(medialTibialCondyle), LL_P(lateralTibialCondyle),
        LL_P(intercondylarEminence), LL_P(medialIntercondylarTubercle),
        LL_P(lateralIntercondylarTubercle), LL_P(anteriorIntercondylarRegion),
        LL_P(posteriorIntercondylarRegion), LL_P(tibialTuberosity),
        LL_P(anteriorCrestTop), LL_P(anteriorCrestMid), LL_P(anteriorCrestBottom),
        LL_P(medialTibialSurface), LL_P(posteriorTibialShaft),
        LL_P(solealLineStart), LL_P(solealLineEnd), LL_P(distalTibialMetaphysis),
        LL_P(medialMalleolus), LL_P(medialMalleolusTip), LL_P(tibialPlafond),
        LL_P(tibialDistalArticular), LL_P(proximalTibiofibularJoint),
        LL_P(fibularHead), LL_P(fibularApex), LL_P(fibularNeck),
        LL_P(fibularInterosseousBorder), LL_P(distalFibula),
        LL_P(lateralMalleolus), LL_P(lateralMalleolusTip),
        LL_P(distalTibiofibularSyndesmosis), LL_P(interosseousMembraneMid),
        LL_P(interosseousMembraneDistal), LL_P(ankleCenter),
        LL_P(talocruralCenter), LL_P(subtalarCenter), LL_P(talonavicularCenter),
        LL_P(calcaneocuboidCenter), LL_P(transverseTarsalCenter),
        LL_P(talusBody), LL_P(talusHead), LL_P(talusNeck), LL_P(talusTrochlea),
        LL_P(talusTrochleaMedial), LL_P(talusTrochleaLateral),
        LL_P(talusPosteriorFacet), LL_P(talusAnteriorFacet),
        LL_P(talusCalcanealFacet), LL_P(calcaneusBody),
        LL_P(calcanealTuberosity), LL_P(calcanealTuberosityMedial),
        LL_P(calcanealTuberosityLateral), LL_P(sustentaculumTali),
        LL_P(calcanealPosteriorFacet), LL_P(calcanealMiddleFacet),
        LL_P(calcanealAnteriorFacet), LL_P(calcanealCuboidFacet),
        LL_P(navicularBody), LL_P(navicularTuberosity),
        LL_P(navicularProximalFacet), LL_P(navicularDistalFacet),
        LL_P(cuboidBody), LL_P(cuboidTuberosity), LL_P(cuboidPlantarRidge),
        LL_P(cuboidMetatarsalFacet), LL_P(medialCuneiformBody),
        LL_P(medialCuneiformDistalFacet), LL_P(intermediateCuneiformBody),
        LL_P(intermediateCuneiformDistalFacet), LL_P(lateralCuneiformBody),
        LL_P(lateralCuneiformDistalFacet), LL_P(fifthMetatarsalTuberosity),
        LL_P(halluxSesamoidMedial), LL_P(halluxSesamoidLateral),
        LL_P(lisfrancJointCenter), LL_P(plantarFootCenter), LL_P(dorsalFootCenter),
        LL_P(heelContact), LL_P(footCenter), LL_P(medialArchStart),
        LL_P(medialArchApex), LL_P(medialArchEnd), LL_P(lateralArchStart),
        LL_P(lateralArchApex), LL_P(lateralArchEnd), LL_P(transverseArchApex),
        LL_P(transverseArchMedial), LL_P(transverseArchLateral),
        LL_P(gluteusMaximusOrigin), LL_P(gluteusMaximusInsertion),
        LL_P(gluteusMediusOrigin), LL_P(gluteusMediusInsertion),
        LL_P(gluteusMinimusOrigin), LL_P(gluteusMinimusInsertion),
        LL_P(tensorFasciaeLataeOrigin), LL_P(tensorFasciaeLataeInsertion),
        LL_P(iliopsoasOrigin), LL_P(iliopsoasInsertion),
        LL_P(piriformisOrigin), LL_P(piriformisInsertion),
        LL_P(obturatorInternusOrigin), LL_P(obturatorInternusInsertion),
        LL_P(obturatorExternusOrigin), LL_P(obturatorExternusInsertion),
        LL_P(superiorGemellusOrigin), LL_P(superiorGemellusInsertion),
        LL_P(inferiorGemellusOrigin), LL_P(inferiorGemellusInsertion),
        LL_P(quadratusFemorisOrigin), LL_P(quadratusFemorisInsertion),
        LL_P(rectusFemorisOrigin), LL_P(rectusFemorisInsertion),
        LL_P(vastusLateralisOrigin), LL_P(vastusLateralisInsertion),
        LL_P(vastusMedialisOrigin), LL_P(vastusMedialisInsertion),
        LL_P(vastusIntermediusOrigin), LL_P(vastusIntermediusInsertion),
        LL_P(sartoriusOrigin), LL_P(sartoriusInsertion), LL_P(gracilisOrigin),
        LL_P(gracilisInsertion), LL_P(pectineusOrigin), LL_P(pectineusInsertion),
        LL_P(adductorLongusOrigin), LL_P(adductorLongusInsertion),
        LL_P(adductorBrevisOrigin), LL_P(adductorBrevisInsertion),
        LL_P(adductorMagnusOrigin), LL_P(adductorMagnusInsertion),
        LL_P(bicepsFemorisLongOrigin), LL_P(bicepsFemorisLongInsertion),
        LL_P(bicepsFemorisShortOrigin), LL_P(bicepsFemorisShortInsertion),
        LL_P(semitendinosusOrigin), LL_P(semitendinosusInsertion),
        LL_P(semimembranosusOrigin), LL_P(semimembranosusInsertion),
        LL_P(popliteusOrigin), LL_P(popliteusInsertion),
        LL_P(tibialisAnteriorOrigin), LL_P(tibialisAnteriorInsertion),
        LL_P(extensorHallucisLongusOrigin), LL_P(extensorHallucisLongusInsertion),
        LL_P(extensorDigitorumLongusOrigin), LL_P(extensorDigitorumLongusInsertion),
        LL_P(fibularisLongusOrigin), LL_P(fibularisLongusInsertion),
        LL_P(fibularisBrevisOrigin), LL_P(fibularisBrevisInsertion),
        LL_P(gastrocnemiusMedialisOrigin), LL_P(gastrocnemiusMedialisInsertion),
        LL_P(gastrocnemiusLateralisOrigin), LL_P(gastrocnemiusLateralisInsertion),
        LL_P(soleusOrigin), LL_P(soleusInsertion),
        LL_P(plantarisOrigin), LL_P(plantarisInsertion),
        LL_P(tibialisPosteriorOrigin), LL_P(tibialisPosteriorInsertion),
        LL_P(flexorHallucisLongusOrigin), LL_P(flexorHallucisLongusInsertion),
        LL_P(flexorDigitorumLongusOrigin), LL_P(flexorDigitorumLongusInsertion),
        LL_P(extensorDigitorumBrevisOrigin), LL_P(extensorDigitorumBrevisInsertion),
        LL_P(extensorHallucisBrevisOrigin), LL_P(extensorHallucisBrevisInsertion),
        LL_P(abductorHallucisOrigin), LL_P(abductorHallucisInsertion),
        LL_P(flexorDigitorumBrevisOrigin), LL_P(flexorDigitorumBrevisInsertion),
        LL_P(abductorDigitiMinimiOrigin), LL_P(abductorDigitiMinimiInsertion),
        LL_P(quadratusPlantaeOrigin), LL_P(quadratusPlantaeInsertion),
        LL_P(lumbricalsOrigin), LL_P(lumbricalsInsertion),
        LL_P(plantarInterosseiOrigin), LL_P(plantarInterosseiInsertion),
        LL_P(dorsalInterosseiOrigin), LL_P(dorsalInterosseiInsertion),
        LL_P(flexorHallucisBrevisOrigin), LL_P(flexorHallucisBrevisInsertion),
        LL_P(adductorHallucisOrigin), LL_P(adductorHallucisInsertion),
        LL_P(flexorDigitiMinimiBrevisOrigin), LL_P(flexorDigitiMinimiBrevisInsertion),
        LL_P(iliofemoralOrigin), LL_P(iliofemoralInsertion),
        LL_P(pubofemoralOrigin), LL_P(pubofemoralInsertion),
        LL_P(ischiofemoralOrigin), LL_P(ischiofemoralInsertion),
        LL_P(ligamentumTeresOrigin), LL_P(ligamentumTeresInsertion),
        LL_P(deltoidOrigin), LL_P(deltoidNavicularInsertion),
        LL_P(deltoidCalcanealInsertion), LL_P(atflOrigin), LL_P(atflInsertion),
        LL_P(ptflOrigin), LL_P(ptflInsertion), LL_P(cflOrigin), LL_P(cflInsertion),
        LL_P(syndesmosisAnteriorOrigin), LL_P(syndesmosisAnteriorInsertion),
        LL_P(syndesmosisPosteriorOrigin), LL_P(syndesmosisPosteriorInsertion),
        LL_P(springOrigin), LL_P(springInsertion), LL_P(longPlantarOrigin),
        LL_P(longPlantarInsertion), LL_P(shortPlantarOrigin),
        LL_P(shortPlantarInsertion), LL_P(plantarAponeurosisOrigin),
        LL_P(plantarAponeurosisInsertion), LL_P(intertarsalLigamentPoint),
        LL_P(mtpLigamentPoint), LL_P(ipLigamentPoint)};
#undef LL_P
    count = sizeof(entries) / sizeof(entries[0]);
    return entries;
}

}  // namespace

CharacterLowerLimbLandmarks::Layout CharacterLowerLimbLandmarks::build(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile) {
    Layout out;
    const auto restWorld = skeleton.restWorld();
    const auto pel = CharacterPelvicGirdleLandmarks::build(skeleton, profile);
    const float stature = profile.proportions.height;
    const float base = stature / 1.75f;
    const float robust = clamped(profile.skeletal.robusticity, 0.75f, 1.30f);
    out.stature = stature;
    out.base = base;
    out.robust = robust;
    out.scale = base;
    const auto W = [&](CharacterBoneId b) {
        return glm::vec3(restWorld[static_cast<size_t>(b)][3]);
    };
    const auto off = [&](const glm::vec3& p, float sx, float dx, float dy,
                         float dz) {
        return p + glm::vec3(sx * dx * base, dy * base, dz * base);
    };

    const glm::vec3 symmetricAiisBase = pel.sides[0].aiis;
    const glm::vec3 symmetricAsisBase = pel.sides[0].asis;
    for (int si = 0; si < 2; ++si) {
        const bool left = si == 0;
        Side& s = out.sides[static_cast<size_t>(si)];
        s = Side{};
        s.left = left;
        s.side = left ? 1 : -1;
        const float sx = static_cast<float>(s.side);
        s.sx = sx;
        s.femur = left ? CharacterBoneId::LeftFemur : CharacterBoneId::RightFemur;
        s.patella = left ? CharacterBoneId::LeftPatella : CharacterBoneId::RightPatella;
        s.tibia = left ? CharacterBoneId::LeftTibia : CharacterBoneId::RightTibia;
        s.fibula = left ? CharacterBoneId::LeftFibula : CharacterBoneId::RightFibula;
        s.tarsals = {
            left ? CharacterBoneId::LeftTalus : CharacterBoneId::RightTalus,
            left ? CharacterBoneId::LeftCalcaneus : CharacterBoneId::RightCalcaneus,
            left ? CharacterBoneId::LeftNavicular : CharacterBoneId::RightNavicular,
            left ? CharacterBoneId::LeftCuboid : CharacterBoneId::RightCuboid,
            left ? CharacterBoneId::LeftMedialCuneiform : CharacterBoneId::RightMedialCuneiform,
            left ? CharacterBoneId::LeftIntermediateCuneiform : CharacterBoneId::RightIntermediateCuneiform,
            left ? CharacterBoneId::LeftLateralCuneiform : CharacterBoneId::RightLateralCuneiform};
        s.metatarsals = {
            left ? CharacterBoneId::LeftMetatarsal1 : CharacterBoneId::RightMetatarsal1,
            left ? CharacterBoneId::LeftMetatarsal2 : CharacterBoneId::RightMetatarsal2,
            left ? CharacterBoneId::LeftMetatarsal3 : CharacterBoneId::RightMetatarsal3,
            left ? CharacterBoneId::LeftMetatarsal4 : CharacterBoneId::RightMetatarsal4,
            left ? CharacterBoneId::LeftMetatarsal5 : CharacterBoneId::RightMetatarsal5};
        const CharacterBoneId hP = left ? CharacterBoneId::LeftHalluxProximal : CharacterBoneId::RightHalluxProximal;
        const CharacterBoneId hD = left ? CharacterBoneId::LeftHalluxDistal : CharacterBoneId::RightHalluxDistal;
        const CharacterBoneId t2p = left ? CharacterBoneId::LeftToe2Proximal : CharacterBoneId::RightToe2Proximal;
        const CharacterBoneId t2m = left ? CharacterBoneId::LeftToe2Middle : CharacterBoneId::RightToe2Middle;
        const CharacterBoneId t2d = left ? CharacterBoneId::LeftToe2Distal : CharacterBoneId::RightToe2Distal;
        const CharacterBoneId t3p = left ? CharacterBoneId::LeftToe3Proximal : CharacterBoneId::RightToe3Proximal;
        const CharacterBoneId t3m = left ? CharacterBoneId::LeftToe3Middle : CharacterBoneId::RightToe3Middle;
        const CharacterBoneId t3d = left ? CharacterBoneId::LeftToe3Distal : CharacterBoneId::RightToe3Distal;
        const CharacterBoneId t4p = left ? CharacterBoneId::LeftToe4Proximal : CharacterBoneId::RightToe4Proximal;
        const CharacterBoneId t4m = left ? CharacterBoneId::LeftToe4Middle : CharacterBoneId::RightToe4Middle;
        const CharacterBoneId t4d = left ? CharacterBoneId::LeftToe4Distal : CharacterBoneId::RightToe4Distal;
        const CharacterBoneId t5p = left ? CharacterBoneId::LeftToe5Proximal : CharacterBoneId::RightToe5Proximal;
        const CharacterBoneId t5m = left ? CharacterBoneId::LeftToe5Middle : CharacterBoneId::RightToe5Middle;
        const CharacterBoneId t5d = left ? CharacterBoneId::LeftToe5Distal : CharacterBoneId::RightToe5Distal;
        s.digits[0] = {true, s.metatarsals[0], hP, CharacterBoneId::Root, hD};
        s.digits[1] = {false, s.metatarsals[1], t2p, t2m, t2d};
        s.digits[2] = {false, s.metatarsals[2], t3p, t3m, t3d};
        s.digits[3] = {false, s.metatarsals[3], t4p, t4m, t4d};
        s.digits[4] = {false, s.metatarsals[4], t5p, t5m, t5d};

        const auto& p = pel.sides[static_cast<size_t>(si)];
        const glm::vec3 aiisSym(
            left ? symmetricAiisBase.x : -symmetricAiisBase.x,
            symmetricAiisBase.y, symmetricAiisBase.z);
        const glm::vec3 asisSym(
            left ? symmetricAsisBase.x : -symmetricAsisBase.x,
            symmetricAsisBase.y, symmetricAsisBase.z);
        const auto& foot = left ? profile.leftFoot : profile.rightFoot;
        const float footLen = clamped(foot.lengthScale, 0.70f, 1.35f);
        const float footWid = clamped(foot.widthScale, 0.70f, 1.35f);
        const float arch = clamped(foot.archHeight, 0.0f, 1.0f);
        const float archLift = (arch - 0.50f) * 0.007f * base;
        const glm::vec3 hip = W(left ? CharacterBoneId::LeftHip : CharacterBoneId::RightHip);
        const glm::vec3 knee = W(left ? CharacterBoneId::LeftKnee : CharacterBoneId::RightKnee);
        const glm::vec3 ankle = W(left ? CharacterBoneId::LeftAnkle : CharacterBoneId::RightAnkle);
        const glm::vec3 patRest = W(s.patella);

        // Hip / femur.
        s.hipJoint = p.hipJoint;
        s.femoralHeadCenter = p.femoralHeadCenter;
        s.femoralHeadRadius = p.femoralHeadRadius;
        s.hipCapsuleCenter = p.acetabulumCenter +
            glm::vec3(sx * p.femoralHeadRadius * 0.25f, 0.0f, 0.0f);
        s.acetabularLabrumCenter = p.acetabularSuperiorRim +
            glm::vec3(sx * 0.0015f * base, 0.001f * base, 0.0f);
        const float headR = s.femoralHeadRadius;
        const glm::vec3 neckDir = safeNorm(
            glm::vec3(sx * 0.72f, -0.68f, -0.10f), glm::vec3(sx * 0.7f, -0.7f, 0.0f));
        const float neckLen = 0.056f * base;
        s.femoralNeckAxis = neckDir;
        s.femoralNeckMid = p.femoralHeadCenter + neckDir * (neckLen * 0.55f);
        s.neckInclinationDeg = 180.0f - glm::degrees(
            std::acos(std::clamp(-neckDir.y, -1.0f, 1.0f)));
        s.neckAnteversionDeg = 15.0f + 5.0f * (robust - 1.0f);
        s.femoralHeadFovea = p.femoralHeadCenter +
            glm::vec3(-sx * headR * 0.82f, -headR * 0.10f, 0.0f);
        const glm::vec3 trochBase = p.femoralHeadCenter + neckDir * neckLen;
        s.greaterTrochanter = trochBase +
            glm::vec3(sx * 0.006f * base, 0.014f * base, -0.006f * base);
        s.greaterTrochanterTip = s.greaterTrochanter +
            glm::vec3(sx * 0.004f * base, 0.017f * base, -0.003f * base);
        s.lesserTrochanter = trochBase +
            glm::vec3(-sx * 0.010f * base, -0.024f * base, -0.004f * base);
        s.intertrochantericLineStart = s.greaterTrochanter +
            glm::vec3(-sx * 0.002f * base, -0.006f * base, 0.009f * base);
        s.intertrochantericLineEnd = s.lesserTrochanter +
            glm::vec3(sx * 0.002f * base, 0.004f * base, 0.005f * base);
        s.intertrochantericCrestStart = s.greaterTrochanter +
            glm::vec3(-sx * 0.002f * base, 0.004f * base, -0.010f * base);
        s.intertrochantericCrestEnd = s.lesserTrochanter +
            glm::vec3(sx * 0.001f * base, 0.004f * base, -0.008f * base);
        s.trochantericFossa = trochBase +
            glm::vec3(-sx * 0.002f * base, 0.010f * base, -0.014f * base);
        s.pectinealLineMid = glm::mix(s.intertrochantericLineEnd,
            glm::mix(hip, knee, 0.20f), 0.45f) +
            glm::vec3(-sx * 0.006f * base, 0.0f, -0.017f * base);
        s.glutealTuberosity = glm::mix(s.greaterTrochanterTip,
            glm::mix(hip, knee, 0.24f), 0.55f) +
            glm::vec3(sx * 0.006f * base, 0.0f, -0.014f * base);
        for (int i = 0; i < 5; ++i) {
            const float t = 0.10f + 0.20f * static_cast<float>(i);
            const float bow = std::sin(t * glm::pi<float>()) * 0.008f * base;
            s.femoralShaft[static_cast<size_t>(i)] =
                glm::mix(hip, knee, t) + glm::vec3(0.0f, 0.0f, bow);
        }
        s.lineaAsperaTop = s.femoralShaft[1] + glm::vec3(0.0f, 0.0f, -0.016f * base);
        s.lineaAsperaMid = s.femoralShaft[2] + glm::vec3(0.0f, 0.0f, -0.017f * base);
        s.lineaAsperaBottom = s.femoralShaft[3] + glm::vec3(0.0f, 0.0f, -0.015f * base);
        s.anteriorShaftMid = s.femoralShaft[2] + glm::vec3(0.0f, 0.0f, 0.015f * base);
        s.medialShaftMid = s.femoralShaft[2] + glm::vec3(-sx * 0.015f * base, 0.0f, -0.002f * base);
        s.lateralShaftMid = s.femoralShaft[2] + glm::vec3(sx * 0.015f * base, 0.0f, 0.0f);
        s.distalMetaphysis = off(knee, sx, 0.0f, 0.047f, 0.0f);
        s.medialCondyle = off(knee, sx, -0.019f, 0.018f, 0.0f);
        s.lateralCondyle = off(knee, sx, 0.019f, 0.018f, 0.0f);
        s.medialEpicondyle = off(knee, sx, -0.033f, 0.014f, -0.002f);
        s.lateralEpicondyle = off(knee, sx, 0.033f, 0.015f, -0.004f);
        s.patellarSurface = off(knee, sx, 0.0f, 0.014f, 0.023f);
        s.trochlearGroove = off(knee, sx, 0.0f, 0.016f, 0.028f);
        s.intercondylarFossa = off(knee, sx, 0.0f, 0.010f, -0.018f);
        s.adductorTubercle = off(knee, sx, -0.031f, 0.037f, -0.006f);

        // Patella / knee.
        s.patellaCenter = patRest;
        s.patellaBase = patRest + glm::vec3(0.0f, 0.022f * base, 0.0f);
        s.patellaApex = patRest + glm::vec3(0.0f, -0.024f * base, 0.001f * base);
        s.patellaAnterior = patRest + glm::vec3(0.0f, 0.0f, 0.0075f * base);
        s.patellaPosterior = patRest + glm::vec3(0.0f, 0.0f, -0.0065f * base);
        s.patellaMedialFacet = patRest + glm::vec3(-sx * 0.010f * base, 0.002f * base, -0.004f * base);
        s.patellaLateralFacet = patRest + glm::vec3(sx * 0.011f * base, 0.002f * base, -0.004f * base);
        s.patellaCartilage = patRest + glm::vec3(0.0f, 0.0f, -0.0075f * base);
        s.kneeCenter = knee;
        s.tibiofemoralCenter = off(knee, sx, 0.0f, 0.004f, -0.002f);
        s.patellofemoralCenter = glm::mix(s.patellaCartilage, s.patellarSurface, 0.5f);
        s.medialCompartmentCenter = off(knee, sx, -0.018f, 0.007f, 0.0f);
        s.lateralCompartmentCenter = off(knee, sx, 0.018f, 0.007f, 0.0f);
        s.medialMeniscusCenter = off(knee, sx, -0.019f, -0.001f, 0.0f);
        s.lateralMeniscusCenter = off(knee, sx, 0.019f, -0.001f, 0.0f);
        s.medialMeniscusAnteriorRoot = off(knee, sx, -0.014f, -0.002f, 0.016f);
        s.medialMeniscusPosteriorRoot = off(knee, sx, -0.015f, -0.002f, -0.017f);
        s.lateralMeniscusAnteriorRoot = off(knee, sx, 0.015f, -0.002f, 0.015f);
        s.lateralMeniscusPosteriorRoot = off(knee, sx, 0.015f, -0.002f, -0.015f);
        s.aclOrigin = off(knee, sx, 0.006f, 0.004f, -0.013f);
        s.aclInsertion = off(knee, sx, -0.008f, -0.003f, 0.012f);
        s.pclOrigin = off(knee, sx, -0.007f, 0.004f, 0.012f);
        s.pclInsertion = off(knee, sx, 0.008f, -0.003f, -0.013f);
        s.mclOrigin = off(knee, sx, -0.031f, 0.014f, -0.002f);
        s.mclInsertion = off(knee, sx, -0.026f, -0.128f, -0.001f);
        s.lclOrigin = off(knee, sx, 0.032f, 0.015f, -0.004f);
        s.lclInsertion = off(knee, sx, 0.034f, -0.122f, -0.006f);
        s.patellarLigamentOrigin = s.patellaApex;
        s.patellarLigamentInsertion = off(knee, sx, 0.0f, -0.039f, 0.029f);
        s.quadricepsTendonPoint = s.patellaBase + glm::vec3(0.0f, 0.031f * base, 0.004f * base);
        s.medialRetinaculumStart = off(knee, sx, -0.019f, 0.018f, 0.018f);
        s.medialRetinaculumEnd = off(knee, sx, -0.025f, -0.030f, 0.010f);
        s.lateralRetinaculumStart = off(knee, sx, 0.020f, 0.018f, 0.018f);
        s.lateralRetinaculumEnd = off(knee, sx, 0.026f, -0.030f, 0.008f);
        s.kneeCapsuleCenter = off(knee, sx, 0.0f, 0.0f, 0.005f);

        // Tibia / fibula.
        s.tibialPlateauCenter = off(knee, sx, 0.0f, -0.016f, 0.0f);
        s.medialTibialCondyle = off(knee, sx, -0.019f, -0.016f, 0.0f);
        s.lateralTibialCondyle = off(knee, sx, 0.019f, -0.016f, 0.0f);
        s.intercondylarEminence = off(knee, sx, 0.0f, 0.002f, -0.001f);
        s.medialIntercondylarTubercle = off(knee, sx, -0.006f, 0.004f, -0.002f);
        s.lateralIntercondylarTubercle = off(knee, sx, 0.006f, 0.004f, -0.002f);
        s.anteriorIntercondylarRegion = off(knee, sx, 0.0f, -0.003f, 0.018f);
        s.posteriorIntercondylarRegion = off(knee, sx, 0.0f, -0.004f, -0.020f);
        s.tibialTuberosity = off(knee, sx, 0.0f, -0.036f, 0.027f);
        s.anteriorCrestTop = off(knee, sx, 0.0f, -0.050f, 0.022f);
        s.anteriorCrestMid = off(knee, sx, 0.0f, -0.230f, 0.016f);
        s.anteriorCrestBottom = off(knee, sx, 0.0f, -0.405f, 0.011f);
        s.medialTibialSurface = off(knee, sx, -0.018f, -0.210f, 0.004f);
        s.posteriorTibialShaft = off(knee, sx, 0.0f, -0.200f, -0.016f);
        s.solealLineStart = off(knee, sx, 0.0f, -0.040f, -0.019f);
        s.solealLineEnd = off(knee, sx, 0.0f, -0.165f, -0.015f);
        for (int i = 0; i < 5; ++i) {
            const float t = 0.10f + 0.20f * static_cast<float>(i);
            s.tibialShaft[static_cast<size_t>(i)] =
                glm::mix(knee, ankle, t) +
                glm::vec3(-sx * 0.003f * base * std::sin(t * glm::pi<float>()),
                          0.0f, 0.006f * base * std::sin(t * glm::pi<float>()));
        }
        s.distalTibialMetaphysis = off(ankle, sx, 0.0f, 0.058f, 0.0f);
        s.medialMalleolus = off(ankle, sx, -0.014f, 0.003f, 0.0f);
        s.medialMalleolusTip = off(ankle, sx, -0.016f, -0.018f, 0.001f);
        s.tibialPlafond = off(ankle, sx, 0.0f, 0.007f, 0.0f);
        s.tibialDistalArticular = off(ankle, sx, 0.0f, 0.004f, 0.0f);
        s.proximalTibiofibularJoint = off(knee, sx, 0.028f, -0.010f, -0.010f);
        const glm::vec3 fibHeadRest = W(s.fibula);
        s.fibularHead = fibHeadRest + glm::vec3(sx * 0.008f * base, -0.006f * base, -0.004f * base);
        s.fibularApex = fibHeadRest + glm::vec3(sx * 0.006f * base, 0.012f * base, -0.004f * base);
        s.fibularNeck = fibHeadRest + glm::vec3(sx * 0.002f * base, -0.020f * base, -0.001f * base);
        const glm::vec3 fibAnkle = off(ankle, sx, 0.027f, 0.002f, -0.010f);
        for (int i = 0; i < 5; ++i) {
            const float t = 0.12f + 0.19f * static_cast<float>(i);
            s.fibularShaft[static_cast<size_t>(i)] = glm::mix(fibHeadRest, fibAnkle, t) +
                glm::vec3(sx * 0.002f * base, 0.0f, 0.0f);
        }
        s.fibularInterosseousBorder = glm::mix(s.fibularShaft[1], s.fibularShaft[3], 0.5f) +
            glm::vec3(-sx * 0.006f * base, 0.0f, 0.004f * base);
        s.distalFibula = off(ankle, sx, 0.026f, 0.022f, -0.010f);
        s.lateralMalleolus = fibAnkle;
        s.lateralMalleolusTip = fibAnkle + glm::vec3(sx * 0.001f * base, -0.020f * base, 0.0f);
        s.distalTibiofibularSyndesmosis = off(ankle, sx, 0.020f, 0.012f, -0.006f);
        s.interosseousMembraneMid = glm::mix(s.fibularInterosseousBorder,
            s.anteriorCrestMid, 0.38f) + glm::vec3(-sx * 0.010f * base, 0.0f, -0.006f * base);
        s.interosseousMembraneDistal = glm::mix(s.tibialShaft[4], s.fibularShaft[4], 0.45f) +
            glm::vec3(0.0f, 0.0f, -0.003f * base);

        // Ankle / tarsals.
        s.ankleCenter = ankle;
        s.talocruralCenter = off(ankle, sx, 0.0f, -0.003f, 0.0f);
        s.subtalarCenter = off(ankle, sx, 0.0f, -0.026f, -0.002f);
        for (size_t i = 0; i < 7; ++i) s.tarsalCenters[i] = W(s.tarsals[i]);
        const glm::vec3 talus = W(s.tarsals[0]);
        const glm::vec3 calc = W(s.tarsals[1]);
        const glm::vec3 nav = W(s.tarsals[2]);
        const glm::vec3 cub = W(s.tarsals[3]);
        const glm::vec3 c1 = W(s.tarsals[4]);
        const glm::vec3 c2 = W(s.tarsals[5]);
        const glm::vec3 c3 = W(s.tarsals[6]);
        s.talonavicularCenter = glm::mix(talus, nav, 0.5f);
        s.calcaneocuboidCenter = glm::mix(calc, cub, 0.5f);
        s.transverseTarsalCenter = glm::mix(s.talonavicularCenter, s.calcaneocuboidCenter, 0.5f);
        s.talusBody = talus;
        const glm::vec3 taloNavJoint = glm::mix(talus, nav, 0.5f);
        s.talusHead = taloNavJoint - glm::vec3(0.0f, 0.0f, 0.005f * base);
        s.talusNeck = taloNavJoint - glm::vec3(0.0f, 0.0f, 0.012f * base);
        s.talusTrochlea = off(talus, sx, 0.0f, 0.010f, -0.002f);
        s.talusTrochleaMedial = off(talus, sx, -0.010f, 0.011f, -0.002f);
        s.talusTrochleaLateral = off(talus, sx, 0.010f, 0.011f, -0.002f);
        s.talusPosteriorFacet = off(talus, sx, 0.0f, -0.009f, -0.010f);
        s.talusAnteriorFacet = off(talus, sx, 0.0f, -0.009f, 0.010f);
        s.talusCalcanealFacet = off(talus, sx, 0.0f, -0.017f, -0.003f);
        s.calcaneusBody = calc;
        s.calcanealTuberosity = off(calc, sx, 0.0f, 0.002f, -0.028f);
        s.calcanealTuberosityMedial = off(calc, sx, -0.009f, -0.002f, -0.031f);
        s.calcanealTuberosityLateral = off(calc, sx, 0.010f, 0.001f, -0.031f);
        s.sustentaculumTali = off(calc, sx, -0.011f, 0.009f, -0.004f);
        s.calcanealPosteriorFacet = off(calc, sx, 0.0f, 0.005f, -0.008f);
        s.calcanealMiddleFacet = off(calc, sx, -0.006f, 0.007f, 0.002f);
        s.calcanealAnteriorFacet = off(calc, sx, 0.004f, 0.006f, 0.016f);
        s.calcanealCuboidFacet = off(calc, sx, 0.008f, 0.008f, 0.024f);
        s.navicularBody = nav + glm::vec3(0.0f, archLift * 0.65f, 0.003f * base);
        s.navicularTuberosity = off(nav, sx, -0.009f, -0.006f + archLift / base, 0.003f);
        s.navicularProximalFacet = taloNavJoint + glm::vec3(0.0f, 0.0f, 0.006f * base);
        s.navicularDistalFacet = off(nav, sx, 0.0f, 0.004f + archLift / base, 0.006f);
        s.cuboidBody = cub;
        s.cuboidTuberosity = off(cub, sx, 0.008f, -0.004f, 0.003f);
        s.cuboidPlantarRidge = off(cub, sx, 0.0f, -0.009f, 0.002f);
        s.cuboidMetatarsalFacet = off(cub, sx, 0.008f, -0.001f, 0.004f);
        s.medialCuneiformBody = c1 + glm::vec3(0.0f, archLift * 0.45f, 0.0f);
        s.medialCuneiformDistalFacet = off(c1, sx, -0.004f, 0.002f + archLift / base, 0.004f);
        s.intermediateCuneiformBody = c2 + glm::vec3(0.0f, archLift * 0.30f, 0.0f);
        s.intermediateCuneiformDistalFacet = off(c2, sx, 0.0f, 0.001f + archLift / base, 0.004f);
        s.lateralCuneiformBody = c3 + glm::vec3(0.0f, archLift * 0.15f, 0.0f);
        s.lateralCuneiformDistalFacet = off(c3, sx, 0.004f, 0.001f + archLift / base, 0.004f);

        // Metatarsals and digits.
        for (int d = 0; d < 5; ++d) {
            Digit& dig = s.digits[static_cast<size_t>(d)];
            const float toeScale = clamped(foot.toeLengthScale[static_cast<size_t>(d)], 0.60f, 1.40f);
            const glm::vec3 mBase = W(dig.metatarsal);
            const glm::vec3 pBase = W(dig.proximal);
            const glm::vec3 axis0 = safeNorm(pBase - mBase, glm::vec3(0.0f, 0.0f, 1.0f));
            dig.axis = axis0;
            dig.tmt = mBase;
            dig.mtp = pBase;
            const float rad = (d == 0 ? 0.0065f : 0.0036f) * base;
            dig.metatarsalBaseCenter = mBase + axis0 * (0.011f * base);
            dig.metatarsalHeadCenter = pBase - axis0 * (rad * 1.45f + 0.0020f * base);
            dig.metatarsalShaftCenter = glm::mix(mBase, pBase, 0.52f) +
                glm::vec3(0.0f, 0.004f * base, 0.0f);
            const glm::vec3 headJoint = dig.hallux ? W(dig.distal) : W(dig.middle);
            const float proxLen = glm::max(1.0e-4f, glm::length(headJoint - pBase));
            dig.proximalBaseCenter = pBase + axis0 *
                std::min(0.0048f * base, proxLen * 0.25f);
            dig.proximalHeadCenter = headJoint - axis0 *
                std::min(rad * 1.15f + 0.0020f * base, proxLen * 0.28f);
            if (dig.hallux) {
                const glm::vec3 db = W(dig.distal);
                dig.pip = db;
                const float distalLen = glm::max(1.0e-4f,
                    glm::length(W(dig.distal) - db) + 0.020f * base);
                dig.distalBaseCenter = db + axis0 *
                    std::min(0.0048f * base, distalLen * 0.20f);
                dig.dip = glm::mix(dig.distalBaseCenter,
                    dig.distalBaseCenter + axis0 * 0.014f * base, 0.5f);
                dig.distalHeadCenter = dig.distalBaseCenter + axis0 * 0.010f * base;
                dig.toeTip = dig.distalBaseCenter +
                    axis0 * (0.014f * base * toeScale + 0.002f * base);
                dig.totalLength = glm::length(dig.toeTip - mBase);
                dig.middle = CharacterBoneId::Root;
            } else {
                const glm::vec3 mbJoint = W(dig.middle);
                const glm::vec3 dbJoint = W(dig.distal);
                dig.pip = mbJoint;
                dig.dip = dbJoint;
                const float midLen = glm::max(1.0e-4f,
                    glm::length(dbJoint - mbJoint));
                dig.middleBaseCenter = mbJoint + axis0 *
                    std::min(0.0048f * base, midLen * 0.28f);
                dig.middleHeadCenter = dbJoint - axis0 *
                    std::min(rad * 0.95f + 0.0020f * base, midLen * 0.28f);
                dig.distalBaseCenter = dbJoint + axis0 *
                    std::min(0.0048f * base, midLen * 0.28f);
                dig.distalHeadCenter = dig.distalBaseCenter + axis0 * 0.008f * base;
                dig.toeTip = dig.distalBaseCenter +
                    axis0 * (0.014f * base * toeScale);
                dig.totalLength = glm::length(dig.toeTip - mBase);
            }
            s.tmtCenters[static_cast<size_t>(d)] = dig.tmt;
            s.mtpCenters[static_cast<size_t>(d)] = dig.mtp;
            s.pipCenters[static_cast<size_t>(d)] = dig.pip;
            s.dipCenters[static_cast<size_t>(d)] = dig.dip;
            s.toeTips[static_cast<size_t>(d)] = dig.toeTip;
            s.metatarsalBases[static_cast<size_t>(d)] = dig.metatarsalBaseCenter;
            s.metatarsalShaftCenters[static_cast<size_t>(d)] = dig.metatarsalShaftCenter;
            s.metatarsalHeads[static_cast<size_t>(d)] = dig.metatarsalHeadCenter;
            s.ballContacts[static_cast<size_t>(d)] = dig.metatarsalHeadCenter +
                glm::vec3(0.0f, -0.013f * base, 0.0f);
        }
        s.lisfrancJointCenter = glm::mix(
            glm::mix(s.metatarsalBases[0], s.metatarsalBases[1], 0.5f),
            glm::mix(s.metatarsalBases[2], s.metatarsalBases[3], 0.5f), 0.5f);
        s.fifthMetatarsalTuberosity = s.metatarsalBases[4] +
            glm::vec3(sx * 0.008f * base, -0.003f * base, -0.007f * base);
        s.halluxSesamoidMedial = s.mtpCenters[0] +
            glm::vec3(-sx * 0.007f * base, -0.007f * base, 0.002f * base);
        s.halluxSesamoidLateral = s.mtpCenters[0] +
            glm::vec3(sx * 0.007f * base, -0.007f * base, 0.002f * base);
        s.heelContact = s.calcanealTuberosity +
            glm::vec3(0.0f, -0.012f * base, -0.004f * base);
        s.plantarFootCenter = glm::mix(s.heelContact, s.ballContacts[2], 0.50f) +
            glm::vec3(0.0f, -0.001f * base, 0.0f);
        s.dorsalFootCenter = s.plantarFootCenter + glm::vec3(0.0f, 0.028f * base, 0.0f);
        s.footCenter = glm::mix(s.heelContact, s.toeTips[2], 0.48f) +
            glm::vec3(0.0f, 0.014f * base, 0.0f);
        s.medialArchStart = s.heelContact;
        s.medialArchApex = s.navicularTuberosity + glm::vec3(0.0f, 0.010f * base, 0.0f);
        s.medialArchEnd = s.ballContacts[0];
        s.lateralArchStart = s.calcanealTuberosityLateral;
        s.lateralArchApex = s.cuboidPlantarRidge + glm::vec3(0.0f, 0.005f * base, 0.0f);
        s.lateralArchEnd = s.ballContacts[4];
        s.transverseArchApex = glm::mix(c1, c2, 0.5f) +
            glm::vec3(0.0f, 0.008f * base, 0.012f * base);
        s.transverseArchMedial = s.metatarsalBases[0];
        s.transverseArchLateral = s.metatarsalBases[4];
        s.footLength = std::max(0.12f, std::abs(s.toeTips[0].z - s.heelContact.z) * footLen);
        s.footWidth = std::max(0.06f, (std::abs(s.metatarsalBases[4].x - s.metatarsalBases[0].x) +
            0.022f * base) * footWid);

        // Muscle attachments.
        s.gluteusMaximusOrigin = glm::mix(p.psis, p.greaterSciaticNotch, 0.45f) +
            glm::vec3(0.0f, -0.040f * base, -0.020f * base);
        s.gluteusMaximusInsertion = s.glutealTuberosity +
            glm::vec3(0.0f, -0.015f * base, -0.004f * base);
        s.gluteusMediusOrigin = glm::mix(p.glutealSurface, p.crestPosterior, 0.35f);
        s.gluteusMediusInsertion = s.greaterTrochanterTip +
            glm::vec3(-sx * 0.010f * base, -0.006f * base, -0.004f * base);
        s.gluteusMinimusOrigin = glm::mix(p.glutealSurface, p.iliacFossa, 0.5f);
        s.gluteusMinimusInsertion = s.greaterTrochanter +
            glm::vec3(sx * 0.002f * base, 0.008f * base, 0.0f);
        s.tensorFasciaeLataeOrigin = asisSym;
        s.tensorFasciaeLataeInsertion = off(knee, sx, 0.028f, -0.050f, 0.008f);
        s.iliopsoasOrigin = glm::mix(p.pubicCrest, p.iliacFossa, 0.35f) +
            glm::vec3(0.0f, 0.025f * base, -0.004f * base);
        s.iliopsoasInsertion = s.lesserTrochanter;
        s.piriformisOrigin = p.auricularCenter + glm::vec3(0.0f, 0.015f * base, -0.010f * base);
        s.piriformisInsertion = s.greaterTrochanterTip +
            glm::vec3(0.0f, 0.002f * base, -0.004f * base);
        s.obturatorInternusOrigin = p.obturatorCenter +
            glm::vec3(-sx * 0.008f * base, 0.0f, -0.010f * base);
        s.obturatorInternusInsertion = s.greaterTrochanterTip +
            glm::vec3(-sx * 0.003f * base, 0.001f * base, -0.003f * base);
        s.obturatorExternusOrigin = p.obturatorCenter +
            glm::vec3(sx * 0.004f * base, -0.004f * base, 0.006f * base);
        s.obturatorExternusInsertion = s.trochantericFossa;
        s.superiorGemellusOrigin = p.ischialSpine;
        s.superiorGemellusInsertion = s.obturatorInternusInsertion;
        s.inferiorGemellusOrigin = p.ischialTuberosity + glm::vec3(0.0f, 0.008f * base, 0.0f);
        s.inferiorGemellusInsertion = s.obturatorInternusInsertion;
        s.quadratusFemorisOrigin = p.ischialTuberosity;
        s.quadratusFemorisInsertion = glm::mix(s.glutealTuberosity, s.lineaAsperaTop, 0.55f);
        s.rectusFemorisOrigin = aiisSym;
        s.rectusFemorisInsertion = s.patellaBase + glm::vec3(0.0f, 0.006f * base, 0.002f * base);
        s.vastusLateralisOrigin = s.greaterTrochanterTip;
        s.vastusLateralisInsertion = s.patellaBase +
            glm::vec3(sx * 0.010f * base, -0.004f * base, 0.004f * base);
        s.vastusMedialisOrigin = s.lineaAsperaMid +
            glm::vec3(-sx * 0.008f * base, 0.0f, 0.0f);
        s.vastusMedialisInsertion = s.patellaBase +
            glm::vec3(-sx * 0.010f * base, -0.004f * base, 0.004f * base);
        s.vastusIntermediusOrigin = s.anteriorShaftMid;
        s.vastusIntermediusInsertion = s.patellaBase;
        s.sartoriusOrigin = asisSym;
        s.sartoriusInsertion = off(knee, sx, -0.026f, -0.135f, 0.010f);
        s.gracilisOrigin = p.pubicBodyCenter + glm::vec3(-sx * 0.006f * base, 0.0f, 0.0f);
        s.gracilisInsertion = s.sartoriusInsertion +
            glm::vec3(-sx * 0.006f * base, -0.004f * base, 0.0f);
        s.pectineusOrigin = p.pectenMid;
        s.pectineusInsertion = s.pectinealLineMid;
        s.adductorLongusOrigin = p.pubicTubercle;
        s.adductorLongusInsertion = glm::mix(s.lineaAsperaTop, s.lineaAsperaMid, 0.45f);
        s.adductorBrevisOrigin = p.pubicBodyCenter +
            glm::vec3(0.0f, -0.018f * base, 0.004f * base);
        s.adductorBrevisInsertion = glm::mix(s.lineaAsperaTop, s.lineaAsperaMid, 0.70f);
        s.adductorMagnusOrigin = glm::mix(p.ischialTuberosity, p.inferiorPubis, 0.35f);
        s.adductorMagnusInsertion = glm::mix(s.lineaAsperaMid, s.lineaAsperaBottom, 0.55f);
        s.bicepsFemorisLongOrigin = p.ischialTuberosity;
        s.bicepsFemorisLongInsertion = s.fibularHead +
            glm::vec3(sx * 0.002f * base, 0.002f * base, 0.004f * base);
        s.bicepsFemorisShortOrigin = s.lineaAsperaBottom;
        s.bicepsFemorisShortInsertion = s.fibularHead;
        s.semitendinosusOrigin = p.ischialTuberosity;
        s.semitendinosusInsertion = off(knee, sx, -0.021f, -0.060f, 0.020f);
        s.semimembranosusOrigin = p.ischialTuberosity;
        s.semimembranosusInsertion = off(knee, sx, -0.018f, -0.052f, -0.018f);
        s.popliteusOrigin = s.lateralEpicondyle;
        s.popliteusInsertion = off(knee, sx, -0.004f, -0.045f, -0.022f);
        s.tibialisAnteriorOrigin = s.lateralTibialCondyle +
            glm::vec3(0.0f, -0.020f * base, 0.010f * base);
        s.tibialisAnteriorInsertion = s.metatarsalBases[0] +
            glm::vec3(-sx * 0.002f * base, -0.004f * base, 0.004f * base);
        s.extensorHallucisLongusOrigin = s.fibularNeck +
            glm::vec3(-sx * 0.004f * base, 0.0f, 0.010f * base);
        s.extensorHallucisLongusInsertion = s.digits[0].distalBaseCenter +
            glm::vec3(0.0f, 0.004f * base, 0.002f * base);
        s.extensorDigitorumLongusOrigin = s.lateralTibialCondyle +
            glm::vec3(sx * 0.006f * base, -0.010f * base, 0.006f * base);
        s.extensorDigitorumLongusInsertion = s.digits[2].distalBaseCenter +
            glm::vec3(0.0f, 0.004f * base, 0.002f * base);
        s.fibularisLongusOrigin = s.fibularHead +
            glm::vec3(sx * 0.004f * base, 0.004f * base, 0.002f * base);
        s.fibularisLongusInsertion = s.metatarsalBases[0] +
            glm::vec3(-sx * 0.004f * base, -0.006f * base, 0.004f * base);
        s.fibularisBrevisOrigin = glm::mix(s.fibularHead, s.fibularShaft[2], 0.55f) +
            glm::vec3(sx * 0.004f * base, 0.0f, 0.0f);
        s.fibularisBrevisInsertion = s.fifthMetatarsalTuberosity;
        s.gastrocnemiusMedialisOrigin = s.medialCondyle +
            glm::vec3(-sx * 0.004f * base, -0.010f * base, -0.018f * base);
        s.gastrocnemiusMedialisInsertion = s.calcanealTuberosity +
            glm::vec3(-sx * 0.007f * base, 0.008f * base, 0.0f);
        s.gastrocnemiusLateralisOrigin = s.lateralCondyle +
            glm::vec3(sx * 0.004f * base, -0.010f * base, -0.018f * base);
        s.gastrocnemiusLateralisInsertion = s.calcanealTuberosity +
            glm::vec3(sx * 0.007f * base, 0.008f * base, 0.0f);
        s.soleusOrigin = glm::mix(s.solealLineStart, s.solealLineEnd, 0.55f);
        s.soleusInsertion = s.calcanealTuberosity + glm::vec3(0.0f, 0.012f * base, 0.003f * base);
        s.plantarisOrigin = s.lateralEpicondyle + glm::vec3(0.0f, -0.008f * base, -0.006f * base);
        s.plantarisInsertion = s.calcanealTuberosity + glm::vec3(-sx * 0.005f * base, 0.006f * base, 0.0f);
        s.tibialisPosteriorOrigin = glm::mix(s.tibialShaft[0], s.tibialShaft[1], 0.5f) +
            glm::vec3(-sx * 0.006f * base, 0.0f, -0.008f * base);
        s.tibialisPosteriorInsertion = s.navicularTuberosity;
        s.flexorHallucisLongusOrigin = s.fibularShaft[2] +
            glm::vec3(-sx * 0.004f * base, 0.0f, -0.006f * base);
        s.flexorHallucisLongusInsertion = s.digits[0].distalBaseCenter +
            glm::vec3(0.0f, -0.004f * base, 0.0f);
        s.flexorDigitorumLongusOrigin = s.posteriorTibialShaft;
        s.flexorDigitorumLongusInsertion = s.digits[2].distalBaseCenter +
            glm::vec3(0.0f, -0.004f * base, 0.0f);
        s.extensorDigitorumBrevisOrigin = s.calcanealCuboidFacet +
            glm::vec3(sx * 0.002f * base, 0.006f * base, -0.006f * base);
        s.extensorDigitorumBrevisInsertion = s.digits[2].proximalBaseCenter +
            glm::vec3(0.0f, 0.006f * base, 0.0f);
        s.extensorHallucisBrevisOrigin = s.calcanealCuboidFacet +
            glm::vec3(0.0f, 0.004f * base, -0.004f * base);
        s.extensorHallucisBrevisInsertion = s.digits[0].proximalBaseCenter +
            glm::vec3(0.0f, 0.005f * base, 0.0f);
        s.abductorHallucisOrigin = s.calcanealTuberosityMedial;
        s.abductorHallucisInsertion = s.digits[0].proximalBaseCenter +
            glm::vec3(-sx * 0.004f * base, -0.004f * base, 0.0f);
        s.flexorDigitorumBrevisOrigin = s.calcanealTuberosityMedial;
        s.flexorDigitorumBrevisInsertion = s.digits[2].middleBaseCenter;
        s.abductorDigitiMinimiOrigin = s.calcanealTuberosityLateral;
        s.abductorDigitiMinimiInsertion = s.digits[4].proximalBaseCenter +
            glm::vec3(sx * 0.002f * base, 0.0f, 0.0f);
        s.quadratusPlantaeOrigin = s.calcanealTuberosityLateral;
        s.quadratusPlantaeInsertion = s.flexorDigitorumLongusInsertion;
        s.lumbricalsOrigin = s.digits[2].metatarsalShaftCenter;
        s.lumbricalsInsertion = s.digits[2].proximalHeadCenter;
        s.plantarInterosseiOrigin = s.digits[2].metatarsalShaftCenter;
        s.plantarInterosseiInsertion = s.digits[2].proximalBaseCenter;
        s.dorsalInterosseiOrigin = s.digits[3].metatarsalShaftCenter;
        s.dorsalInterosseiInsertion = s.digits[3].proximalBaseCenter;
        s.flexorHallucisBrevisOrigin = s.cuboidPlantarRidge;
        s.flexorHallucisBrevisInsertion = s.halluxSesamoidMedial;
        s.adductorHallucisOrigin = s.metatarsalShaftCenters[2] +
            glm::vec3(-sx * 0.004f * base, -0.002f * base, 0.0f);
        s.adductorHallucisInsertion = s.halluxSesamoidLateral;
        s.flexorDigitiMinimiBrevisOrigin = s.fifthMetatarsalTuberosity;
        s.flexorDigitiMinimiBrevisInsertion = s.digits[4].proximalBaseCenter;

        // Ligament attachments.
        s.iliofemoralOrigin = aiisSym;
        s.iliofemoralInsertion = s.intertrochantericLineStart;
        s.pubofemoralOrigin = p.pubicBodyCenter + glm::vec3(0.0f, -0.016f * base, 0.010f * base);
        s.pubofemoralInsertion = s.lesserTrochanter + glm::vec3(0.0f, 0.008f * base, 0.004f * base);
        s.ischiofemoralOrigin = p.ischiumBody;
        s.ischiofemoralInsertion = s.greaterTrochanter +
            glm::vec3(-sx * 0.003f * base, 0.006f * base, -0.004f * base);
        s.ligamentumTeresOrigin = s.femoralHeadFovea;
        s.ligamentumTeresInsertion = p.acetabularNotch;
        s.deltoidOrigin = s.medialMalleolus;
        s.deltoidNavicularInsertion = s.navicularTuberosity;
        s.deltoidCalcanealInsertion = s.sustentaculumTali;
        s.atflOrigin = off(ankle, sx, 0.026f, 0.005f, -0.010f);
        s.atflInsertion = s.talusNeck + glm::vec3(sx * 0.007f * base, 0.006f * base, 0.0f);
        s.ptflOrigin = off(ankle, sx, 0.027f, -0.004f, -0.014f);
        s.ptflInsertion = s.talusPosteriorFacet + glm::vec3(sx * 0.004f * base, 0.0f, 0.0f);
        s.cflOrigin = s.lateralMalleolusTip;
        s.cflInsertion = s.calcanealTuberosityLateral +
            glm::vec3(0.0f, 0.005f * base, 0.004f * base);
        s.syndesmosisAnteriorOrigin = off(ankle, sx, 0.010f, 0.010f, 0.009f);
        s.syndesmosisAnteriorInsertion = off(ankle, sx, 0.026f, 0.009f, 0.006f);
        s.syndesmosisPosteriorOrigin = off(ankle, sx, 0.010f, 0.008f, -0.011f);
        s.syndesmosisPosteriorInsertion = off(ankle, sx, 0.026f, 0.006f, -0.012f);
        s.springOrigin = s.sustentaculumTali;
        s.springInsertion = s.navicularTuberosity + glm::vec3(0.0f, 0.002f * base, 0.0f);
        s.longPlantarOrigin = s.calcanealTuberosity + glm::vec3(0.0f, -0.004f * base, 0.0f);
        s.longPlantarInsertion = s.metatarsalBases[4] + glm::vec3(0.0f, -0.004f * base, 0.0f);
        s.shortPlantarOrigin = s.calcanealTuberosityLateral;
        s.shortPlantarInsertion = s.calcanealCuboidFacet;
        s.plantarAponeurosisOrigin = s.calcanealTuberosity +
            glm::vec3(0.0f, -0.007f * base, 0.0f);
        s.plantarAponeurosisInsertion = s.ballContacts[2] +
            glm::vec3(0.0f, 0.004f * base, 0.0f);
        s.intertarsalLigamentPoint = s.transverseTarsalCenter +
            glm::vec3(0.0f, -0.004f * base, 0.0f);
        s.mtpLigamentPoint = s.mtpCenters[2] +
            glm::vec3(sx * 0.006f * base, -0.002f * base, 0.0f);
        s.ipLigamentPoint = s.pipCenters[2] +
            glm::vec3(sx * 0.003f * base, 0.0f, 0.0f);
    }
    return out;
}

bool CharacterLowerLimbLandmarks::landmarkPoint(const Layout& layout,
                                                const char* key,
                                                glm::vec3& out) {
    if (!key || !*key) return false;
    std::string s(key);
    int si = 0;
    if (s.rfind("left.", 0) == 0) { si = 0; s = s.substr(5); }
    else if (s.rfind("right.", 0) == 0) { si = 1; s = s.substr(6); }
    else if (s.rfind("bilateral.", 0) == 0) { si = 0; s = s.substr(10); }
    else return false;
    const Side& side = layout.sides[static_cast<size_t>(si)];
    size_t count = 0;
    const PointEntry* entries = pointEntries(count);
    for (size_t i = 0; i < count; ++i) {
        if (s == entries[i].name) {
            out = side.*(entries[i].ptr);
            return true;
        }
    }
    if (s == "femoralHeadRadius") { out = glm::vec3(side.femoralHeadRadius); return true; }
    if (s == "foot.length") { out = glm::vec3(side.footLength); return true; }
    if (s == "foot.width") { out = glm::vec3(side.footWidth); return true; }
    for (size_t i = 0; i < 5; ++i) {
        const std::string d = std::to_string(i + 1);
        const Digit& dig = side.digits[i];
        if (s == "metatarsal." + d + ".base") { out = dig.metatarsalBaseCenter; return true; }
        if (s == "metatarsal." + d + ".shaft") { out = dig.metatarsalShaftCenter; return true; }
        if (s == "metatarsal." + d + ".head") { out = dig.metatarsalHeadCenter; return true; }
        if (s == "metatarsal." + d + ".tmt") { out = dig.tmt; return true; }
        if (s == "metatarsal." + d + ".mtp") { out = dig.mtp; return true; }
        if (s == "digit." + d + ".tmt") { out = dig.tmt; return true; }
        if (s == "digit." + d + ".mtp") { out = dig.mtp; return true; }
        if (s == "digit." + d + ".pip") { out = dig.pip; return true; }
        if (s == "digit." + d + ".dip") { out = dig.dip; return true; }
        if (s == "digit." + d + ".tip") { out = dig.toeTip; return true; }
        if (s == "digit." + d + ".proximal.base") { out = dig.proximalBaseCenter; return true; }
        if (s == "digit." + d + ".proximal.head") { out = dig.proximalHeadCenter; return true; }
        if (s == "digit." + d + ".middle.base") { out = dig.middleBaseCenter; return true; }
        if (s == "digit." + d + ".distal.base") { out = dig.distalBaseCenter; return true; }
        if (s == "digit." + d + ".distal.head") { out = dig.distalHeadCenter; return true; }
        if (s == "foot.metatarsal." + d + ".base") { out = side.metatarsalBases[i]; return true; }
        if (s == "foot.metatarsal." + d + ".head") { out = side.metatarsalHeads[i]; return true; }
        if (s == "foot.tmt." + d) { out = side.tmtCenters[i]; return true; }
        if (s == "foot.mtp." + d) { out = side.mtpCenters[i]; return true; }
        if (s == "foot.pip." + d) { out = side.pipCenters[i]; return true; }
        if (s == "foot.dip." + d) { out = side.dipCenters[i]; return true; }
        if (s == "foot.tip." + d) { out = side.toeTips[i]; return true; }
        if (s == "foot.ball." + d) { out = side.ballContacts[i]; return true; }
        if (s == "femur.shaft." + d) { out = side.femoralShaft[i]; return true; }
        if (s == "tibia.shaft." + d) { out = side.tibialShaft[i]; return true; }
        if (s == "fibula.shaft." + d) { out = side.fibularShaft[i]; return true; }
    }
    static const char* tarsalNames[7] = {"talus", "calcaneus", "navicular",
        "cuboid", "medial_cuneiform", "intermediate_cuneiform",
        "lateral_cuneiform"};
    for (size_t i = 0; i < 7; ++i) {
        if (s == std::string("tarsal.") + tarsalNames[i] ||
            s == std::string("foot.tarsal.") + tarsalNames[i]) {
            out = side.tarsalCenters[i];
            return true;
        }
    }
    return false;
}

std::vector<std::string> CharacterLowerLimbLandmarks::landmarkKeys() {
    std::vector<std::string> keys;
    auto addBoth = [&](const std::string& k) {
        keys.push_back("left." + k);
        keys.push_back("right." + k);
    };
    size_t count = 0;
    const PointEntry* entries = pointEntries(count);
    for (size_t i = 0; i < count; ++i) addBoth(entries[i].name);
    for (int d = 1; d <= 5; ++d) {
        const std::string ds = std::to_string(d);
        for (const std::string& tail : {
                 "metatarsal." + ds + ".base", "metatarsal." + ds + ".shaft",
                 "metatarsal." + ds + ".head", "metatarsal." + ds + ".tmt",
                 "metatarsal." + ds + ".mtp", "digit." + ds + ".tmt",
                 "digit." + ds + ".mtp", "digit." + ds + ".pip",
                 "digit." + ds + ".dip", "digit." + ds + ".tip",
                 "digit." + ds + ".proximal.base", "digit." + ds + ".proximal.head",
                 "digit." + ds + ".middle.base", "digit." + ds + ".distal.base",
                 "digit." + ds + ".distal.head", "foot.metatarsal." + ds + ".base",
                 "foot.metatarsal." + ds + ".head", "foot.tmt." + ds,
                 "foot.mtp." + ds, "foot.pip." + ds, "foot.dip." + ds,
                 "foot.tip." + ds, "foot.ball." + ds, "femur.shaft." + ds,
                 "tibia.shaft." + ds, "fibula.shaft." + ds})
            addBoth(tail);
    }
    for (const char* t : {"talus", "calcaneus", "navicular", "cuboid",
                          "medial_cuneiform", "intermediate_cuneiform",
                          "lateral_cuneiform"}) {
        addBoth(std::string("tarsal.") + t);
        addBoth(std::string("foot.tarsal.") + t);
    }
    std::sort(keys.begin(), keys.end());
    keys.erase(std::unique(keys.begin(), keys.end()), keys.end());
    return keys;
}
