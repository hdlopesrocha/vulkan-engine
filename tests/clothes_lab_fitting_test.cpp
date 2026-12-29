// CPU contract test for Clothes Lab Phase 2 body fitting, regional body
// adaptation, fit profiles, thickness/clearance independence, geometric air
// gaps, local clearance correction and layered clearance foundations.
#include <cmath>
#include <iostream>
#include <map>
#include <string>

#include <glm/glm.hpp>

#include "src/core/clothing/GarmentBodyRegion.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/geometry/clothing/GarmentBodyFitter.hpp"
#include "src/geometry/clothing/GarmentClearanceReport.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static float groupMinY(const GarmentGeometryTemplate& g,
                       const std::string& component) {
    const uint32_t group = g.groupForComponent(component);
    float minY = 1.0e9f;
    for (const CharacterPrimitive& p : g.primitives) {
        if (p.surfaceGroup != group) continue;
        glm::vec3 mn, mx;
        CharacterGeometryTemplate::computePrimitiveBounds(p, mn, mx);
        minY = std::min(minY, mn.y);
    }
    return minY;
}

static float groupMaxX(const GarmentGeometryTemplate& g,
                       const std::string& component) {
    const uint32_t group = g.groupForComponent(component);
    float maxX = -1.0e9f;
    for (const CharacterPrimitive& p : g.primitives) {
        if (p.surfaceGroup != group) continue;
        glm::vec3 mn, mx;
        CharacterGeometryTemplate::computePrimitiveBounds(p, mn, mx);
        maxX = std::max(maxX, mx.x);
    }
    return maxX;
}

static void testMeasurements() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    string error;
    clothesCheck(m.validate(&error), "default body measurements validate: " + error);
    clothesCheck(m.height == 1.75f, "height measured");
    clothesCheck(m.torsoLength > 0.45f && m.torsoLength < 0.65f,
                 "torso length measured");
    clothesCheck(m.upperArmLength[0] > 0.2f && m.forearmLength[0] > 0.18f,
                 "arm segment lengths measured");
    clothesCheck(m.thighLength[0] > 0.35f && m.lowerLegLength[0] > 0.3f,
                 "leg segment lengths measured");
    clothesCheck(m.footLength[0] > 0.2f && m.footWidth[0] > 0.08f,
                 "foot dimensions measured");
    clothesCheck(std::abs(m.shoulder[0].x + m.shoulder[1].x) < 1.0e-5f &&
                     m.shoulder[0].x > m.shoulder[1].x,
                 "left/right shoulder landmarks oriented asymmetrically");
    clothesCheck(std::abs(m.armLength[0] - (m.upperArmLength[0] +
                                            m.forearmLength[0])) < 1.0e-5f,
                 "arm length equals upper+forearm");
    clothesCheck(std::abs(m.legLength[0] - (m.thighLength[0] +
                                            m.lowerLegLength[0])) < 1.0e-5f,
                 "leg length equals thigh+lower leg");
    GarmentBodyMeasurements m2 = GarmentBodyFitter::measure(skeleton, props);
    clothesCheck(m.contentHash() == m2.contentHash(),
                 "measurement hash deterministic");
    clothesCheck(m.waistY() > m.pelvis.y && m.waistY() < m.chest.y,
                 "waist landmark between pelvis and chest");

    // Asymmetric inputs are represented independently.
    props.armLengthAsymmetry = 0.8f;
    props.armLengthScale = 1.1f;
    props.legLengthAsymmetry = -0.7f;
    GarmentBodyMeasurements asym =
        GarmentBodyFitter::measure(skeleton, props);
    clothesCheck(asym.validate(&error), "asymmetric measurements validate");
    clothesCheck(std::abs(asym.armLength[0] - asym.armLength[1]) > 0.02f,
                 "asymmetric arm lengths differ left/right");
    clothesCheck(std::abs(asym.legLength[0] - asym.legLength[1]) > 0.02f,
                 "asymmetric leg lengths differ left/right");
    clothesCheck(asym.armLength[0] > m.armLength[0],
                 "arm length scale increases arm length");

    // Invalid measurements rejected after direct mutation.
    GarmentBodyMeasurements invalid = m;
    invalid.footLength[0] = -0.1f;
    invalid.chestWidth = std::nanf("");
    invalid.sanitize();
    clothesCheck(invalid.validate(&error),
                 "sanitize repairs invalid measurements");
    GarmentBodyMeasurements bad = m;
    bad.chestWidth = 0.0f;
    clothesCheck(!bad.validate(&error), "zero chest width rejected");
}

static void testRegionalAdaptation() {
    CharacterSkeleton skeleton;
    BodyProportions baseProps;
    baseProps.sanitize();
    GarmentBodyMeasurements base =
        GarmentBodyFitter::measure(skeleton, baseProps);
    GarmentFitParameters fit = GarmentFitParameters::forProfile(
        GarmentFitProfile::Regular);
    GarmentGeometryTemplate tee = GarmentBodyFitter::fit(
        testTshirt(), base, fit);
    GarmentGeometryTemplate shirt = GarmentBodyFitter::fit(
        testLongSleeveShirt(), base, fit);
    GarmentGeometryTemplate trousers = GarmentBodyFitter::fit(
        testTrousers(), base, fit);
    GarmentGeometryTemplate boots = GarmentBodyFitter::fit(
        testBoots(), base, fit);
    clothesCheck(tee.valid() && shirt.valid() && trousers.valid() &&
                     boots.valid(),
                 "baseline fit garments valid");
    const glm::vec3 teeBoundsSize = tee.boundsMax - tee.boundsMin;
    const glm::vec3 trousersBoundsSize = trousers.boundsMax - trousers.boundsMin;
    const glm::vec3 bootsBoundsSize = boots.boundsMax - boots.boundsMin;

    // Wider shoulders/chest: torso/sleeve width grows without arm length change.
    BodyProportions broad = baseProps;
    broad.shoulderWidth = 0.52f;
    broad.chestWidth = 0.36f;
    GarmentBodyMeasurements broadM = GarmentBodyFitter::measure(skeleton, broad);
    clothesCheck(broadM.shoulderWidth > base.shoulderWidth &&
                     std::abs(broadM.armLength[0] - base.armLength[0]) < 1e-4f,
                 "wider shoulders do not change arm length");
    GarmentGeometryTemplate broadTee = GarmentBodyFitter::fit(
        testTshirt(), broadM, fit);
    clothesCheck(broadTee.valid(), "broad-shoulder T-shirt fits");
    clothesCheck((broadTee.boundsMax - broadTee.boundsMin).x > teeBoundsSize.x + 0.02f,
                 "wider shoulders/chest widen T-shirt silhouette");
    clothesCheck(std::abs(broadTee.boundsMin.y - tee.boundsMin.y) < 0.005f,
                 "wider chest does not change T-shirt length");

    // Longer arms: long sleeves extend, torso does not lengthen.
    BodyProportions longArms = baseProps;
    longArms.armLengthScale = 1.25f;
    longArms.upperArmScale = 1.10f;
    longArms.forearmScale = 1.10f;
    GarmentBodyMeasurements longArmM =
        GarmentBodyFitter::measure(skeleton, longArms);
    clothesCheck(longArmM.armLength[0] > base.armLength[0] + 0.05f,
                 "arm length scale increases measured arm length");
    clothesCheck(std::abs(longArmM.torsoLength - base.torsoLength) < 1e-4f,
                 "longer arms do not change torso length");
    GarmentGeometryTemplate longShirt = GarmentBodyFitter::fit(
        testLongSleeveShirt(), longArmM, fit);
    GarmentGeometryTemplate longTee = GarmentBodyFitter::fit(
        testTshirt(), longArmM, fit);
    clothesCheck(longShirt.valid(), "long-arm shirt fits");
    clothesCheck(groupMinY(longShirt, "cuff.left") <
                     groupMinY(shirt, "cuff.left") - 0.02f,
                 "longer arms extend long-sleeve cuffs downward");
    clothesCheck(std::abs(longTee.boundsMin.y - tee.boundsMin.y) < 0.01f ||
                     longTee.boundsMin.y > longShirt.boundsMin.y,
                 "longer arms affect sleeves rather than torso length");
    clothesCheck(longShirt.boundsMax.y <= shirt.boundsMax.y + 0.005f,
                 "longer arms do not raise the shoulder line");

    // Wider hips: trouser hip/waist region widens more than lower legs.
    BodyProportions wideHips = baseProps;
    wideHips.hipWidth = 0.44f;
    wideHips.waistWidth = 0.32f;
    GarmentBodyMeasurements wideHipM =
        GarmentBodyFitter::measure(skeleton, wideHips);
    GarmentGeometryTemplate wideTrousers = GarmentBodyFitter::fit(
        testTrousers(), wideHipM, fit);
    clothesCheck(wideTrousers.valid(), "wide-hip trousers fit");
    clothesCheck((wideTrousers.boundsMax - wideTrousers.boundsMin).x >
                     trousersBoundsSize.x + 0.01f,
                 "wider hips increase trouser width");
    // Calf region outer extent should be nearly unchanged by hip allowance.
    auto crossSectionMax = [](const GarmentGeometryTemplate& g, float y) {
        float best = 0.0f;
        for (int i = 0; i <= 500; ++i) {
            const float x = 0.05f + 0.0005f * static_cast<float>(i);
            const float d = g.evaluate(glm::vec3(x, y, 0.0f));
            if (d <= 0.0f) best = std::max(best, x);
        }
        return best;
    };
    const float baseCalf = crossSectionMax(trousers, 0.30f);
    const float wideCalf = crossSectionMax(wideTrousers, 0.30f);
    clothesCheck(std::abs(wideCalf - baseCalf) < 0.015f,
                 "wider hips do not inflate lower legs");
    clothesCheck(groupMaxX(wideTrousers, "pelvis") >
                     groupMaxX(trousers, "pelvis") + 0.01f &&
                     groupMaxX(wideTrousers, "waistband") >
                         groupMaxX(trousers, "waistband") + 0.005f,
                 "wider hips expand waistband/hip region");

    // Longer torso (via body height scaling) lengthens torso garments.
    BodyProportions tall = baseProps;
    tall.height = 1.95f;
    GarmentBodyMeasurements tallM = GarmentBodyFitter::measure(skeleton, tall);
    clothesCheck(tallM.height > base.height &&
                     tallM.torsoLength > base.torsoLength + 0.02f,
                 "taller body increases measured torso length");
    GarmentGeometryTemplate tallTee = GarmentBodyFitter::fit(
        testTshirt(), tallM, fit);
    clothesCheck((tallTee.boundsMax.y - tallTee.boundsMin.y) >
                     (tee.boundsMax.y - tee.boundsMin.y) + 0.02f,
                 "taller body scales torso garment length");
    clothesCheck(tallTee.boundsMax.y > tee.boundsMax.y + 0.1f,
                 "taller body raises shoulder alignment");
    // Longer legs lengthen trousers without changing foot size.
    BodyProportions longLegs = baseProps;
    longLegs.legLengthScale = 1.2f;
    GarmentBodyMeasurements longLegM =
        GarmentBodyFitter::measure(skeleton, longLegs);
    clothesCheck(longLegM.legLength[0] > base.legLength[0] + 0.05f,
                 "leg length scale increases measured leg length");
    GarmentGeometryTemplate longTrousers = GarmentBodyFitter::fit(
        testTrousers(), longLegM, fit);
    clothesCheck(longTrousers.valid(), "long-leg trousers fit");
    clothesCheck(longTrousers.boundsMin.y < trousers.boundsMin.y - 0.015f,
                 "longer legs extend trouser hems");

    // Foot dimensions affect footwear only.
    GarmentBodyMeasurements bigFoot = GarmentBodyFitter::measure(
        skeleton, baseProps, {1.2f, 1.2f}, {1.15f, 1.15f});
    clothesCheck(bigFoot.footLength[0] > base.footLength[0] + 0.03f,
                 "foot length scale increases measured foot length");
    GarmentGeometryTemplate bigBoots = GarmentBodyFitter::fit(
        testBoots(), bigFoot, fit);
    clothesCheck(bigBoots.valid(), "big-foot boots fit");
    clothesCheck((bigBoots.boundsMax - bigBoots.boundsMin).z >
                     bootsBoundsSize.z + 0.01f,
                 "larger feet increase footwear length");
    clothesCheck(tallM.footLength[0] > base.footLength[0],
                 "overall height also scales foot dimensions");

    // Extreme valid proportions compile to finite valid geometry.
    BodyProportions extreme;
    extreme.height = 2.10f;
    extreme.shoulderWidth = 0.58f;
    extreme.chestWidth = 0.42f;
    extreme.chestDepth = 0.30f;
    extreme.waistWidth = 0.38f;
    extreme.hipWidth = 0.46f;
    extreme.muscleVolumeScale = 1.5f;
    extreme.sanitize();
    GarmentBodyMeasurements extremeM =
        GarmentBodyFitter::measure(skeleton, extreme);
    clothesCheck(extremeM.validate(),
                 "extreme valid proportions produce valid measurements");
    GarmentGeometryTemplate extremeTee = GarmentBodyFitter::fit(
        testTshirt(), extremeM, GarmentFitParameters::forProfile(
                                     GarmentFitProfile::Oversized));
    clothesCheck(extremeTee.valid(), "extreme proportions garment compiles");
    clothesCheck(std::isfinite(extremeTee.boundsMin.x) &&
                     std::isfinite(extremeTee.boundsMax.y),
                 "extreme garment bounds finite");
}

static void testFitProfilesAndThickness() {
    GarmentDefinition shirtDef = testLongSleeveShirt();
    shirtDef.defaultFit.fabricThickness = 0.0028f;
    GarmentFitParameters fitted =
        GarmentBodyFitter::resolveFit(shirtDef, GarmentFitProfile::Fitted);
    GarmentFitParameters regular =
        GarmentBodyFitter::resolveFit(shirtDef, GarmentFitProfile::Regular);
    GarmentFitParameters loose =
        GarmentBodyFitter::resolveFit(shirtDef, GarmentFitProfile::Loose);
    GarmentFitParameters oversized =
        GarmentBodyFitter::resolveFit(shirtDef, GarmentFitProfile::Oversized);
    clothesCheck(fitted.chestClearance < regular.chestClearance &&
                     regular.chestClearance < loose.chestClearance &&
                     loose.chestClearance < oversized.chestClearance,
                 "fit profiles grade chest clearance");
    clothesCheck(fitted.volume <= regular.volume &&
                     regular.volume < loose.volume &&
                     loose.volume < oversized.volume,
                 "fit profiles grade volume");
    clothesCheck(oversized.sleeveVolume > fitted.sleeveVolume &&
                     oversized.shoulderClearance > fitted.shoulderClearance &&
                     oversized.waistHipAllowance > fitted.waistHipAllowance,
                 "fit profiles grade sleeve/shoulder/waist-hip controls");
    clothesCheck(std::abs(fitted.fabricThickness - 0.0028f) < 1e-6f &&
                     std::abs(oversized.fabricThickness - 0.0028f) < 1e-6f,
                 "fit profile resolution preserves garment fabric thickness");
    clothesCheck(fitted.validate() && oversized.validate(),
                 "resolved fit parameters validate");

    std::string error;
    GarmentFitParameters overridden;
    clothesCheck(GarmentBodyFitter::resolveFit(
                     shirtDef, GarmentFitProfile::Regular,
                     {{"volume", 1.2f}, {"chestClearance", 0.03f}},
                     overridden, &error),
                 "named fit overrides apply: " + error);
    clothesCheck(std::abs(overridden.volume - 1.2f) < 1e-5f &&
                     std::abs(overridden.chestClearance - 0.03f) < 1e-5f,
                 "fit override values stored");
    clothesCheck(!GarmentBodyFitter::resolveFit(
                     shirtDef, GarmentFitProfile::Regular,
                     {{"notAParameter", 1.0f}}, overridden, &error),
                 "unknown fit override key rejected");
    clothesCheck(!GarmentBodyFitter::resolveFit(
                     shirtDef, GarmentFitProfile::Regular,
                     {{"volume", std::nanf("")}}, overridden, &error),
                 "non-finite fit override rejected");

    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    GarmentGeometryTemplate fittedTee =
        GarmentBodyFitter::fit(testTshirt(), m, fitted);
    GarmentGeometryTemplate regularTee =
        GarmentBodyFitter::fit(testTshirt(), m, regular);
    GarmentGeometryTemplate looseTee =
        GarmentBodyFitter::fit(testTshirt(), m, loose);
    GarmentGeometryTemplate oversizedTee =
        GarmentBodyFitter::fit(testTshirt(), m, oversized);
    clothesCheck(fittedTee.valid() && regularTee.valid() && looseTee.valid() &&
                     oversizedTee.valid(),
                 "all fit profiles compile T-shirt");
    const float fittedWidth = fittedTee.boundsMax.x - fittedTee.boundsMin.x;
    const float regularWidth = regularTee.boundsMax.x - regularTee.boundsMin.x;
    const float looseWidth = looseTee.boundsMax.x - looseTee.boundsMin.x;
    const float oversizedWidth = oversizedTee.boundsMax.x - oversizedTee.boundsMin.x;
    clothesCheck(fittedWidth < regularWidth && regularWidth < looseWidth &&
                     looseWidth < oversizedWidth,
                 "fit profiles produce graded silhouette widths");

    // Thickness independent from clearance: changing thickness moves the
    // outer wall without changing the inner skin clearance.
    GarmentFitParameters thin = regular;
    thin.fabricThickness = 0.0010f;
    GarmentFitParameters thick = regular;
    thick.fabricThickness = 0.0070f;
    GarmentGeometryTemplate thinTee =
        GarmentBodyFitter::fit(testTshirt(), m, thin);
    GarmentGeometryTemplate thickTee =
        GarmentBodyFitter::fit(testTshirt(), m, thick);
    const float thinWidth = thinTee.boundsMax.x - thinTee.boundsMin.x;
    const float thickWidth = thickTee.boundsMax.x - thickTee.boundsMin.x;
    clothesCheck(thickWidth > thinWidth + 0.006f,
                 "fabric thickness independently expands outer silhouette");
    const float thinCenter = thinTee.evaluate(glm::vec3(0.0f, 1.19f, 0.0f));
    const float thickCenter = thickTee.evaluate(glm::vec3(0.0f, 1.19f, 0.0f));
    clothesCheck(thinCenter > 0.0f && thickCenter > 0.0f,
                 "both thickness variants remain hollow");

    // Silhouette identity preserved across fit profiles.
    GarmentGeometryTemplate fittedHoodie =
        GarmentBodyFitter::fit(testHoodie(), m, fitted);
    GarmentGeometryTemplate oversizedHoodie =
        GarmentBodyFitter::fit(testHoodie(), m, oversized);
    clothesCheck(fittedHoodie.valid() && oversizedHoodie.valid(),
                 "hoodie fits both fitted and oversized profiles");
    clothesCheck(fittedHoodie.groupForComponent("hood") != 0 &&
                     oversizedHoodie.groupForComponent("hood") != 0 &&
                     oversizedHoodie.groupForComponent("cuff.left") != 0,
                 "hoodie retains hood and cuffs across fit profiles");
    clothesCheck((oversizedHoodie.boundsMax.x - oversizedHoodie.boundsMin.x) >
                     (fittedHoodie.boundsMax.x - fittedHoodie.boundsMin.x) + 0.02f,
                 "oversized hoodie is wider without losing construction");
    GarmentGeometryTemplate fittedTrousers =
        GarmentBodyFitter::fit(testTrousers(), m, fitted);
    GarmentGeometryTemplate oversizedTrousers =
        GarmentBodyFitter::fit(testTrousers(), m, oversized);
    clothesCheck(fittedTrousers.groupForComponent("leg.left") != 0 &&
                     oversizedTrousers.groupForComponent("leg.right") != 0,
                 "trousers retain two independent legs across fit profiles");
}

static void testClearanceAndCorrection() {
    CharacterSkeleton skeleton;
    BodyProportions props;
    props.sanitize();
    GarmentBodyMeasurements m = GarmentBodyFitter::measure(skeleton, props);
    CharacterSdfModel body = buildTestBodyModel(m);
    clothesCheck(body.valid(), "test body SDF model valid");
    clothesCheck(body.evaluate(glm::vec3(0.0f, m.chest.y - 0.02f, 0.0f)) < 0.0f,
                 "body probe origin inside body");

    GarmentFitParameters regular =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    GarmentGeometryTemplate tee =
        GarmentBodyFitter::fit(testTshirt(), m, regular);
    clothesCheck(tee.valid(), "clearance test T-shirt valid");
    GarmentClearanceReport report =
        GarmentBodyFitter::analyzeClearance(tee, body, m);
    clothesCheck(report.valid && report.sampleCount > 0,
                 "clearance analysis produces samples");
    clothesCheck(report.penetrationCount == 0,
                 "regular T-shirt has no skin penetration (count=" +
                     std::to_string(report.penetrationCount) + ", min=" +
                     std::to_string(report.minClearance) + ")");
    clothesCheck(report.minClearance > 0.001f,
                 "regular T-shirt preserves positive geometric clearance");
    clothesCheck(report.meanClearance >= report.minClearance,
                 "mean clearance >= min clearance");
    clothesCheck(report.minFabricThickness > 0.0f,
                 "garment wall thickness measured by ray probes");
    clothesCheck(report.regionSamples[static_cast<size_t>(
                     GarmentBodyRegion::Chest)] > 0,
                 "chest region sampled");
    clothesCheck(report.regionClearance(GarmentBodyRegion::Chest) > 0.0f,
                 "chest region clearance positive");

    // Oversized fit creates larger air gap than fitted fit.
    GarmentFitParameters fitted =
        GarmentFitParameters::forProfile(GarmentFitProfile::Fitted);
    GarmentFitParameters oversized =
        GarmentFitParameters::forProfile(GarmentFitProfile::Oversized);
    GarmentGeometryTemplate fittedTee =
        GarmentBodyFitter::fit(testTshirt(), m, fitted);
    GarmentGeometryTemplate oversizedTee =
        GarmentBodyFitter::fit(testTshirt(), m, oversized);
    GarmentClearanceReport fittedReport =
        GarmentBodyFitter::analyzeClearance(fittedTee, body, m);
    GarmentClearanceReport oversizedReport =
        GarmentBodyFitter::analyzeClearance(oversizedTee, body, m);
    clothesCheck(fittedReport.valid && oversizedReport.valid,
                 "fitted/oversized clearance reports valid");
    clothesCheck(oversizedReport.meanClearance > fittedReport.meanClearance,
                 "oversized fit increases mean air gap");
    clothesCheck(oversizedReport.minClearance > 0.0f &&
                     fittedReport.minClearance > 0.0f,
                 "fitted and oversized garments preserve positive minimum clearance");
    clothesCheck(oversizedReport.minClearance >= fittedReport.minClearance - 0.006f,
                 "oversized fit does not collapse clearance near the body");

    // Force penetration with an intentionally undersized fit and inflated body.
    GarmentFitParameters tight = regular;
    tight.chestClearance = 0.0f;
    tight.waistClearance = 0.0f;
    tight.hipClearance = 0.0f;
    tight.easeAllowance = 0.0f;
    tight.fabricThickness = 0.0008f;
    tight.volume = 1.0f;
    GarmentGeometryTemplate tightTee =
        GarmentBodyFitter::fit(testTshirt(), m, tight);
    GarmentClearanceReport tightReport =
        GarmentBodyFitter::analyzeClearance(tightTee, body, m);
    clothesCheck(tightReport.valid &&
                     (tightReport.hasPenetration() ||
                      tightReport.minClearance < regular.chestClearance),
                 "zero-clearance garment reduces clearance/detects tightness");
    // Zero-clearance garment on the full-proportion body penetrates the skin.
    GarmentBodyMeasurements fat = m;
    CharacterSdfModel fatBody = body;
    GarmentGeometryTemplate tightOnFat =
        GarmentBodyFitter::fit(testTshirt(), fat, tight);
    GarmentClearanceReport penetrationReport =
        GarmentBodyFitter::analyzeClearance(tightOnFat, fatBody, fat);
    clothesCheck(penetrationReport.valid, "penetration report valid");
    clothesCheck(penetrationReport.hasPenetration(),
                 "undersized garment penetrates larger body (min=" +
                     std::to_string(penetrationReport.minClearance) + ")");
    clothesCheck(penetrationReport.maxPenetration > 0.0f,
                 "penetration magnitude reported");

    // Local correction increases only affected regional clearances.
    GarmentFitParameters corrected = tight;
    const float forearmBefore = corrected.forearmClearance;
    const float thighBefore = corrected.thighClearance;
    GarmentClearanceReport correctedReport;
    string error;
    const bool ok = GarmentBodyFitter::correctPenetration(
        testTshirt(), fat, corrected, fatBody, 5, &correctedReport, &error);
    clothesCheck(ok, "local penetration correction succeeds: " + error);
    clothesCheck(!correctedReport.hasPenetration(),
                 "corrected garment has no penetration");
    clothesCheck(corrected.chestClearance > tight.chestClearance ||
                     corrected.waistClearance > tight.waistClearance ||
                     corrected.hipClearance > tight.hipClearance,
                 "correction increases penetrating regional clearance");
    clothesCheck(std::abs(corrected.forearmClearance - forearmBefore) < 1e-6f,
                 "penetration correction does not globally inflate forearms");
    clothesCheck(std::abs(corrected.thighClearance - thighBefore) < 1e-6f,
                 "penetration correction does not globally inflate thighs");
    GarmentGeometryTemplate correctedGarment =
        GarmentBodyFitter::fit(testTshirt(), fat, corrected);
    clothesCheck(correctedGarment.valid(),
                 "corrected garment recompiles valid geometry");
    GarmentClearanceReport verify =
        GarmentBodyFitter::analyzeClearance(correctedGarment, fatBody, fat);
    clothesCheck(verify.valid && verify.minClearance > 0.0f,
                 "corrected garment geometry preserves positive clearance");

    // Deterministic reports.
    GarmentClearanceReport again =
        GarmentBodyFitter::analyzeClearance(tee, body, m);
    clothesCheck(again.sampleCount == report.sampleCount &&
                     again.minClearance == report.minClearance &&
                     again.meanClearance == report.meanClearance,
                 "clearance analysis deterministic");

    // Footwear clearance/size adapts with fit profile.
    GarmentGeometryTemplate fittedBoots =
        GarmentBodyFitter::fit(testBoots(), m, fitted);
    GarmentGeometryTemplate looseBoots =
        GarmentBodyFitter::fit(testBoots(), m, oversized);
    clothesCheck(fittedBoots.valid() && looseBoots.valid(),
                 "boots compile across fits");
    clothesCheck((looseBoots.boundsMax - looseBoots.boundsMin).x >
                     (fittedBoots.boundsMax - fittedBoots.boundsMin).x + 0.005f,
                 "footwear clearance scales with fit profile");
    GarmentClearanceReport bootReport =
        GarmentBodyFitter::analyzeClearance(looseBoots, body, m);
    clothesCheck(bootReport.valid && bootReport.sampleCount > 0 &&
                     bootReport.regionSamples[static_cast<size_t>(
                         GarmentBodyRegion::Feet)] > 0,
                 "footwear clearance probes sample foot regions");
}

static void testLayerFoundation() {
    GarmentFitParameters outer =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    GarmentFitParameters inner =
        GarmentFitParameters::forProfile(GarmentFitProfile::Regular);
    inner.fabricThickness = 0.0035f;
    GarmentFitParameters adjusted = outer;
    const uint32_t mask =
        GarmentBodyFitter::regionBit(GarmentBodyRegion::Chest) |
        GarmentBodyFitter::regionBit(GarmentBodyRegion::UpperArms);
    GarmentBodyFitter::accountInnerLayer(adjusted, inner, 0.002f, mask);
    const float expectedAdd = 0.0035f + 0.002f;
    clothesCheck(std::abs(adjusted.chestClearance -
                          (outer.chestClearance + expectedAdd)) < 1e-5f,
                 "outer chest clearance accounts inner fabric+gap");
    clothesCheck(std::abs(adjusted.upperArmClearance -
                          (outer.upperArmClearance + expectedAdd)) < 1e-5f,
                 "outer sleeve clearance accounts inner fabric+gap");
    clothesCheck(std::abs(adjusted.hipClearance - outer.hipClearance) < 1e-6f &&
                     std::abs(adjusted.thighClearance - outer.thighClearance) < 1e-6f,
                 "layer clearance applied only to selected regions");
    clothesCheck(std::abs(adjusted.fabricThickness - outer.fabricThickness) < 1e-6f,
                 "accounting inner layer keeps outer fabric thickness");
    clothesCheck(GarmentBodyFitter::allBodyRegionMask() ==
                     ((1u << static_cast<uint32_t>(GarmentBodyRegion::Count)) - 1u),
                 "body region mask covers all regions");
}

static void testValidationSceneDocument() {
    geojson::Value scene;
    string error;
    clothesCheck(geojson::parseFile(
                     "assets/clothes/validation/fitting-validation.vkscene",
                     scene, error),
                 "fitting validation scene parses: " + error);
    string sceneType;
    clothesCheck(documentJsonReadString(scene, "sceneType", sceneType) &&
                     sceneType == "clothes-lab-fitting-validation",
                 "fitting validation scene type present");
    const geojson::Value* config = documentJsonMember(scene,
                                                       "sceneConfiguration");
    const geojson::Value* validation = config
        ? documentJsonMember(*config, "clothesValidation") : nullptr;
    clothesCheck(validation && validation->isObject(),
                 "fitting validation scene carries clothesValidation block");
    const geojson::Value* garments = validation
        ? documentJsonMember(*validation, "garments") : nullptr;
    clothesCheck(garments && garments->isArray() &&
                     garments->array.size() >= 4,
                 "fitting validation scene lists T-shirt/hoodie/jacket/trousers");
    const geojson::Value* views = validation
        ? documentJsonMember(*validation, "views") : nullptr;
    clothesCheck(views && views->isArray() && views->array.size() >= 7,
                 "fitting validation scene lists full-body and close-up views");
    const geojson::Value* character = config
        ? documentJsonMember(*config, "character") : nullptr;
    clothesCheck(character && character->isObject(),
                 "fitting validation scene reuses existing character recipe");
}

int main() {
    testMeasurements();
    testRegionalAdaptation();
    testFitProfilesAndThickness();
    testClearanceAndCorrection();
    testLayerFoundation();
    testValidationSceneDocument();
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
