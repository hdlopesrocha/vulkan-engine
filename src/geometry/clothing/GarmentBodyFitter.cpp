#include "src/geometry/clothing/GarmentBodyFitter.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "src/core/clothing/GarmentBodyRegion.hpp"
#include "src/geometry/clothing/GarmentGeometryBuilder.hpp"

namespace {

struct ProbeRay {
    GarmentBodyRegion region;
    glm::vec3 origin;
    glm::vec3 direction;
};

bool marchFromInsideToSurface(const CharacterSdfModel& field,
                              const glm::vec3& origin,
                              const glm::vec3& direction, float maxDistance,
                              float& outSurfaceT) {
    float t = 0.0f;
    float previousT = 0.0f;
    float previousValue = field.evaluate(origin);
    if (previousValue >= 0.0f) return false;
    for (int i = 0; i < 512; ++i) {
        const float d = field.evaluate(origin + direction * t);
        if (d >= -1.0e-5f) {
            float lo = previousT;
            float hi = t;
            for (int b = 0; b < 28; ++b) {
                const float mid = 0.5f * (lo + hi);
                const float v = field.evaluate(origin + direction * mid);
                if (v < 0.0f) lo = mid;
                else hi = mid;
            }
            outSurfaceT = 0.5f * (lo + hi);
            return true;
        }
        previousT = t;
        previousValue = d;
        (void)previousValue;
        t += std::max(0.0005f, -d * 0.8f);
        if (t > maxDistance) return false;
    }
    return false;
}

bool findGarmentEntryAndExit(const GarmentGeometryTemplate& garment,
                             const glm::vec3& start,
                             const glm::vec3& direction, float maxDistance,
                             float& outEntryDistance, float& outThickness) {
    // The shell is hollow; the garment field is positive in the air gap and
    // cavity, negative inside the cloth wall, positive outside.
    const float startValue = garment.evaluate(start);
    if (startValue <= 1.0e-5f) return false;
    float step = 0.0005f;
    float prevT = 0.0f;
    float t = 0.0f;
    bool foundEntry = false;
    for (int i = 0; i < 4000 && t <= maxDistance; ++i) {
        const float value = garment.evaluate(start + direction * t);
        if (value <= 0.0f) {
            // Bisect between last positive point and this point.
            float lo = prevT;
            float hi = t;
            for (int b = 0; b < 24; ++b) {
                const float mid = 0.5f * (lo + hi);
                const float v = garment.evaluate(start + direction * mid);
                if (v > 0.0f) lo = mid;
                else hi = mid;
            }
            outEntryDistance = 0.5f * (lo + hi);
            foundEntry = true;
            t = outEntryDistance;
            break;
        }
        prevT = t;
        step = std::clamp(value * 0.7f, 0.0004f, 0.010f);
        t += step;
    }
    if (!foundEntry) return false;
    // Find the outer cloth shell exit.
    float exitT = outEntryDistance;
    const float entryT = outEntryDistance;
    for (int i = 0; i < 200; ++i) {
        exitT = entryT + 0.00035f * static_cast<float>(i + 1);
        if (exitT - entryT > 0.04f) break;
        const float value = garment.evaluate(start + direction * exitT);
        if (value > 0.0f) {
            float lo = exitT - 0.00035f;
            float hi = exitT;
            for (int b = 0; b < 20; ++b) {
                const float mid = 0.5f * (lo + hi);
                const float v = garment.evaluate(start + direction * mid);
                if (v <= 0.0f) lo = mid;
                else hi = mid;
            }
            outThickness = std::max(0.0f, 0.5f * (lo + hi) - entryT);
            return true;
        }
    }
    outThickness = 0.0f;
    return true;
}

void updateRegionMin(GarmentClearanceReport& report, GarmentBodyRegion region,
                     float clearance) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kGarmentBodyRegionCount) return;
    ++report.regionSamples[index];
    if (report.regionSamples[index] == 1u)
        report.regionMinClearance[index] = clearance;
    else
        report.regionMinClearance[index] =
            std::min(report.regionMinClearance[index], clearance);
}


float regionEnvelope(const GarmentFitParameters& fit,
                     GarmentBodyRegion region) {
    switch (region) {
        case GarmentBodyRegion::Chest:
            return fit.chestClearance + fit.easeAllowance +
                   (fit.volume - 1.0f) * 0.14f;
        case GarmentBodyRegion::Abdomen:
            return fit.waistClearance + fit.easeAllowance +
                   (fit.volume - 1.0f) * 0.12f;
        case GarmentBodyRegion::Waist:
            return fit.waistClearance + fit.easeAllowance +
                   (fit.volume - 1.0f) * 0.12f + fit.waistHipAllowance;
        case GarmentBodyRegion::Hips:
            return fit.hipClearance + fit.easeAllowance +
                   (fit.volume - 1.0f) * 0.10f + fit.waistHipAllowance;
        case GarmentBodyRegion::Shoulders:
            return fit.shoulderClearance + fit.easeAllowance +
                   (fit.volume - 1.0f) * 0.10f;
        case GarmentBodyRegion::UpperArms:
            return fit.upperArmClearance + fit.easeAllowance * 0.35f +
                   (fit.sleeveVolume - 1.0f) * 0.055f;
        case GarmentBodyRegion::Forearms:
            return fit.forearmClearance + fit.easeAllowance * 0.35f +
                   (fit.sleeveVolume - 1.0f) * 0.045f;
        case GarmentBodyRegion::Thighs:
            return fit.thighClearance + fit.easeAllowance * 0.45f +
                   (fit.volume - 1.0f) * 0.065f +
                   fit.waistHipAllowance * 0.5f;
        case GarmentBodyRegion::Knees:
            return fit.kneeClearance + fit.easeAllowance * 0.45f +
                   (fit.volume - 1.0f) * 0.055f +
                   fit.waistHipAllowance * 0.2f;
        case GarmentBodyRegion::Calves:
            return fit.calfClearance + fit.easeAllowance * 0.45f +
                   (fit.volume - 1.0f) * 0.05f +
                   fit.waistHipAllowance * 0.05f;
        case GarmentBodyRegion::Feet:
            return fit.hemClearance + fit.fabricThickness * 0.25f;
        case GarmentBodyRegion::Neck:
        case GarmentBodyRegion::Head:
            return fit.shoulderClearance + fit.easeAllowance * 0.30f;
        case GarmentBodyRegion::Count:
            break;
    }
    return fit.chestClearance;
}

void addClearance(GarmentFitParameters& fit, GarmentBodyRegion region,
                  float amount) {
    switch (region) {
        case GarmentBodyRegion::Chest: fit.chestClearance += amount; break;
        case GarmentBodyRegion::Abdomen: fit.waistClearance += amount; break;
        case GarmentBodyRegion::Waist: fit.waistClearance += amount; break;
        case GarmentBodyRegion::Hips: fit.hipClearance += amount; break;
        case GarmentBodyRegion::Shoulders: fit.shoulderClearance += amount; break;
        case GarmentBodyRegion::UpperArms: fit.upperArmClearance += amount; break;
        case GarmentBodyRegion::Forearms: fit.forearmClearance += amount; break;
        case GarmentBodyRegion::Thighs: fit.thighClearance += amount; break;
        case GarmentBodyRegion::Knees: fit.kneeClearance += amount; break;
        case GarmentBodyRegion::Calves: fit.calfClearance += amount; break;
        case GarmentBodyRegion::Feet: fit.hemClearance += amount; break;
        case GarmentBodyRegion::Neck:
        case GarmentBodyRegion::Head:
            fit.shoulderClearance += amount;
            break;
        case GarmentBodyRegion::Count: break;
    }
}

std::vector<ProbeRay> buildProbes(const GarmentBodyMeasurements& m) {
    std::vector<ProbeRay> probes;
    auto add = [&](GarmentBodyRegion region, const glm::vec3& origin,
                   const glm::vec3& direction) {
        const float len = glm::length(direction);
        if (len < 1.0e-5f) return;
        probes.push_back({region, origin, direction / len});
    };
    const glm::vec3 xAxis(1.0f, 0.0f, 0.0f);
    const glm::vec3 zAxis(0.0f, 0.0f, 1.0f);
    const glm::vec3 upAxis(0.0f, 1.0f, 0.0f);
    const glm::vec3 chestOrigin(0.0f, m.chest.y - 0.02f, 0.0f);
    add(GarmentBodyRegion::Chest, chestOrigin, xAxis);
    add(GarmentBodyRegion::Chest, chestOrigin, -xAxis);
    add(GarmentBodyRegion::Chest, chestOrigin, zAxis);
    add(GarmentBodyRegion::Chest, chestOrigin, -zAxis);
    const glm::vec3 waistOrigin(0.0f, m.waistY(), 0.0f);
    add(GarmentBodyRegion::Waist, waistOrigin, xAxis);
    add(GarmentBodyRegion::Waist, waistOrigin, -xAxis);
    add(GarmentBodyRegion::Waist, waistOrigin, zAxis);
    add(GarmentBodyRegion::Waist, waistOrigin, -zAxis);
    const glm::vec3 hipOrigin(0.0f, m.pelvis.y, 0.0f);
    add(GarmentBodyRegion::Hips, hipOrigin, xAxis);
    add(GarmentBodyRegion::Hips, hipOrigin, -xAxis);
    add(GarmentBodyRegion::Hips, hipOrigin, zAxis);
    add(GarmentBodyRegion::Hips, hipOrigin, -zAxis);
    const glm::vec3 shoulderOrigin(
        0.0f, 0.5f * (m.shoulder[0].y + m.shoulder[1].y) - 0.015f, 0.0f);
    add(GarmentBodyRegion::Shoulders, shoulderOrigin, xAxis);
    add(GarmentBodyRegion::Shoulders, shoulderOrigin, -xAxis);
    add(GarmentBodyRegion::Shoulders, shoulderOrigin, upAxis);
    const glm::vec3 neckOrigin(0.0f, m.neck.y - 0.04f, 0.0f);
    add(GarmentBodyRegion::Neck, neckOrigin, xAxis);
    add(GarmentBodyRegion::Neck, neckOrigin, -xAxis);
    const glm::vec3 headOrigin(0.0f, m.head.y + 0.04f, 0.0f);
    add(GarmentBodyRegion::Head, headOrigin, xAxis);
    add(GarmentBodyRegion::Head, headOrigin, -xAxis);
    for (int s = 0; s < 2; ++s) {
        const glm::vec3 upperMid = 0.5f * (m.shoulder[s] + m.elbow[s]);
        const glm::vec3 foreMid = 0.5f * (m.elbow[s] + m.wrist[s]);
        add(GarmentBodyRegion::UpperArms, upperMid, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::UpperArms, upperMid, zAxis);
        add(GarmentBodyRegion::UpperArms, upperMid, -zAxis);
        add(GarmentBodyRegion::Forearms, foreMid, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::Forearms, foreMid, zAxis);
        add(GarmentBodyRegion::Forearms, foreMid, -zAxis);
        const glm::vec3 thighMid = 0.5f * (m.hip[s] + m.knee[s]);
        const glm::vec3 kneeMid = m.knee[s];
        const glm::vec3 calfMid = 0.5f * (m.knee[s] + m.ankle[s]);
        add(GarmentBodyRegion::Thighs, thighMid, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::Thighs, thighMid, zAxis);
        add(GarmentBodyRegion::Thighs, thighMid, -zAxis);
        add(GarmentBodyRegion::Knees, kneeMid, zAxis);
        add(GarmentBodyRegion::Knees, kneeMid, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::Calves, calfMid, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::Calves, calfMid, zAxis);
        add(GarmentBodyRegion::Calves, calfMid, -zAxis);
        const glm::vec3 footOrigin(m.ankle[s].x,
                                   std::max(0.015f, m.ankle[s].y - 0.04f),
                                   m.ankle[s].z + m.footLength[s] * 0.22f);
        add(GarmentBodyRegion::Feet, footOrigin, upAxis);
        add(GarmentBodyRegion::Feet, footOrigin, xAxis * (s == 0 ? 1.0f : -1.0f));
        add(GarmentBodyRegion::Feet, footOrigin, zAxis);
    }
    return probes;
}

}  // namespace

GarmentBodyMeasurements GarmentBodyFitter::measure(
    const CharacterSkeleton& skeleton, const BodyProportions& proportions,
    const std::array<float, 2>& footLengthScale,
    const std::array<float, 2>& footWidthScale) {
    return GarmentBodyMeasurements::fromRestPose(skeleton, proportions,
                                                 footLengthScale,
                                                 footWidthScale);
}

GarmentFitParameters GarmentBodyFitter::resolveFit(
    const GarmentDefinition& definition, GarmentFitProfile profile) {
    GarmentFitParameters fit = GarmentFitParameters::forProfile(profile);
    // Preserve garment-specific fabric thickness (material construction)
    // while fit profile controls clearance/volume/ease.
    fit.fabricThickness = definition.defaultFit.fabricThickness;
    fit.sanitize();
    return fit;
}

bool GarmentBodyFitter::applyOverrides(
    GarmentFitParameters& fit, const std::map<std::string, float>& overrides,
    std::string* error) {
    for (const auto& [key, value] : overrides) {
        const int index = garmentFitParameterIndex(key.c_str());
        if (index < 0) {
            if (error) *error = "unknown fit parameter: " + key;
            return false;
        }
        if (!std::isfinite(value)) {
            if (error) *error = "fit override is not finite: " + key;
            return false;
        }
        setGarmentFitParameter(fit, index, value);
    }
    fit.sanitize();
    return true;
}

bool GarmentBodyFitter::resolveFit(
    const GarmentDefinition& definition, GarmentFitProfile profile,
    const std::map<std::string, float>& overrides,
    GarmentFitParameters& outFit, std::string* error) {
    GarmentFitParameters fit = resolveFit(definition, profile);
    if (!applyOverrides(fit, overrides, error)) return false;
    outFit = fit;
    return true;
}

GarmentGeometryTemplate GarmentBodyFitter::fit(
    const GarmentDefinition& definition,
    const GarmentBodyMeasurements& measurements,
    const GarmentFitParameters& fit, std::string* error) {
    return GarmentGeometryBuilder::build(definition, measurements, fit, error);
}

GarmentGeometryTemplate GarmentBodyFitter::fitAtDetailLod(
    const GarmentDefinition& definition,
    const GarmentBodyMeasurements& measurements,
    const GarmentFitParameters& fit, GarmentDetailLod lod,
    std::string* error) {
    return GarmentGeometryBuilder::buildAtDetailLod(
        definition, measurements, fit, lod, error);
}

uint32_t GarmentBodyFitter::allBodyRegionMask() {
    return (uint32_t{1} << static_cast<uint32_t>(GarmentBodyRegion::Count)) -
           uint32_t{1};
}

uint32_t GarmentBodyFitter::regionBit(GarmentBodyRegion region) {
    return uint32_t{1} << static_cast<uint32_t>(region);
}

void GarmentBodyFitter::accountInnerLayer(
    GarmentFitParameters& outerFit, const GarmentFitParameters& innerFit,
    float interGarmentClearance, uint32_t regionMask) {
    const float gap = std::max(0.0f, std::isfinite(interGarmentClearance)
                                         ? interGarmentClearance : 0.0f);
    const float innerThickness =
        std::max(0.0f, std::isfinite(innerFit.fabricThickness)
                           ? innerFit.fabricThickness : 0.0f);
    if (innerThickness + gap <= 0.0f) return;
    // For each region, the outer garment's inner boundary must lie beyond
    // the inner garment's outer envelope (base clearance + ease/volume shape)
    // plus inner fabric thickness and the explicit inter-garment gap. Only
    // the difference is added to the outer garment's regional clearance, so
    // an already-roomy outer silhouette is not inflated and the inner
    // garment keeps its own fit profile.
    for (uint32_t i = 0; i < static_cast<uint32_t>(GarmentBodyRegion::Count);
         ++i) {
        const uint32_t bit = uint32_t{1} << i;
        if ((regionMask & bit) == 0u) continue;
        const auto region = static_cast<GarmentBodyRegion>(i);
        const float innerOuterEnvelope =
            regionEnvelope(innerFit, region) + innerThickness + gap;
        const float outerEnvelope = regionEnvelope(outerFit, region);
        const float need = innerOuterEnvelope - outerEnvelope;
        if (need > 0.0f) addClearance(outerFit, region, need);
    }
    outerFit.sanitize();
}

GarmentClearanceReport GarmentBodyFitter::analyzeClearance(
    const GarmentGeometryTemplate& garment, const CharacterSdfModel& body,
    const GarmentBodyMeasurements& measurements) {
    GarmentClearanceReport report;
    if (!garment.valid() || !body.valid()) {
        report.finalize();
        return report;
    }
    report.minClearance = std::numeric_limits<float>::infinity();
    report.maxClearance = -std::numeric_limits<float>::infinity();
    report.minFabricThickness = std::numeric_limits<float>::infinity();
    for (size_t i = 0; i < kGarmentBodyRegionCount; ++i)
        report.regionMinClearance[i] =
            std::numeric_limits<float>::infinity();
    float sumClearance = 0.0f;
    const auto probes = buildProbes(measurements);
    for (const ProbeRay& probe : probes) {
        float bodyExit = 0.0f;
        if (!marchFromInsideToSurface(body, probe.origin, probe.direction,
                                      1.5f, bodyExit))
            continue;
        // Trace the garment shell from the anatomical origin outwards. This
        // detects both the normal case (garment inner wall beyond the body
        // surface) and full protrusion where the garment wall lies inside the
        // body volume.
        float entryDistance = 0.0f;
        float thickness = 0.0f;
        if (!findGarmentEntryAndExit(garment, probe.origin, probe.direction,
                                     1.4f, entryDistance, thickness))
            continue;
        const float clearance = entryDistance - bodyExit;
        const bool penetrating = clearance < -1.0e-4f;
        ++report.sampleCount;
        if (penetrating) ++report.penetrationCount;
        updateRegionMin(report, probe.region, clearance);
        report.minClearance = std::min(report.minClearance, clearance);
        report.maxClearance = std::max(report.maxClearance, clearance);
        if (penetrating)
            report.maxPenetration =
                std::max(report.maxPenetration, -clearance);
        sumClearance += clearance;
        if (thickness > 0.0f && !penetrating)
            report.minFabricThickness =
                std::min(report.minFabricThickness, thickness);
    }
    report.meanClearance =
        report.sampleCount > 0u
            ? sumClearance / static_cast<float>(report.sampleCount)
            : 0.0f;
    if (report.sampleCount == 0u) {
        report.minClearance = 0.0f;
        report.maxClearance = 0.0f;
        report.minFabricThickness = 0.0f;
    } else if (!std::isfinite(report.minFabricThickness)) {
        report.minFabricThickness = 0.0f;
    }
    report.finalize();
    return report;
}

bool GarmentBodyFitter::correctPenetration(
    const GarmentDefinition& definition,
    const GarmentBodyMeasurements& measurements, GarmentFitParameters& fit,
    const CharacterSdfModel& body, int maxIterations,
    GarmentClearanceReport* finalReport, std::string* error) {
    fit.sanitize();
    GarmentClearanceReport report;
    for (int iteration = 0; iteration <= std::max(0, maxIterations);
         ++iteration) {
        GarmentGeometryTemplate garment = GarmentBodyFitter::fit(
            definition, measurements, fit, error);
        if (!garment.valid()) return false;
        report = analyzeClearance(garment, body, measurements);
        if (!report.hasPenetration()) {
            if (finalReport) *finalReport = report;
            return true;
        }
        if (iteration == maxIterations) break;
        bool adjusted = false;
        for (uint32_t i = 0;
             i < static_cast<uint32_t>(GarmentBodyRegion::Count); ++i) {
            const auto region = static_cast<GarmentBodyRegion>(i);
            const size_t index = static_cast<size_t>(region);
            if (report.regionSamples[index] == 0u ||
                report.regionMinClearance[index] >= -1.0e-5f)
                continue;
            const float penetration = -report.regionMinClearance[index];
            // Conservative swept-tube distances under-estimate penetration
            // depth; scale the local correction and iterate until clear.
            const float amount =
                std::max(0.0015f, penetration * 6.0f + 0.0015f);
            addClearance(fit, region, amount);
            adjusted = true;
        }
        if (!adjusted) break;
        fit.sanitize();
    }
    if (finalReport) *finalReport = report;
    return !report.hasPenetration();
}
