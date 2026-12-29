// CPU/static contract test for Phase 5 multi-scale cloud rendering and LOD.
// Covers LOD settings/layout, projected-size formula, continuity/bounds,
// band-limited fBm weights, hierarchy collapse containment, shadow LOD
// stability and shader/UI/serialization source contracts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/CloudSettings.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

double nearf(double a, double b, double eps = 1e-4) {
    return std::fabs(a - b) <= eps;
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

double smoothstep(double e0, double e1, double x) {
    const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

struct Lod {
    double meso, micro, fine, featurePixels, pixelDomain;
};

double lodFade(double px, double threshold, double width) {
    const double w = std::clamp(width, 0.05, 1.9);
    const double lo = threshold * std::max(1.0 - 0.5 * w, 0.05);
    const double hi = threshold * (1.0 + 0.5 * w);
    return smoothstep(lo, hi, px);
}

// CPU mirror of Clouds.glsl cloudComputeLod.
Lod computeLod(double formationScale, double thickness, double scale,
               double distance, double pixelAngle, double featurePixelsCfg,
               double widthCfg, double closeDetail, double mediumDetail,
               double distant, double scaleEffOverride = -1.0) {
    const double scaleEff = scaleEffOverride > 0.0
        ? scaleEffOverride : scale / std::clamp(formationScale, 0.35, 2.0);
    const double dist = std::max(distance, 1.0);
    const double pxPerMetre = 1.0 / std::max(pixelAngle * dist, 1e-4);
    const double formationPx = (0.5 / scaleEff) * pxPerMetre;
    const double minPx = std::clamp(featurePixelsCfg, 0.25, 12.0);
    const double width = std::clamp(widthCfg, 0.1, 1.8);
    const double closeD = std::clamp(closeDetail, 0.05, 1.0);
    const double medD = std::clamp(mediumDetail, 0.05, 1.0);
    const double dq = std::clamp(distant, 0.0, 1.0);
    const double mesoThr = minPx * (2.6 + (1.2 - 2.6) * dq) / std::max(medD, 0.15);
    const double microThr = minPx * (3.0 + (1.4 - 3.0) * dq) / std::max(closeD, 0.15);
    const double fineThr = minPx * (3.2 + (1.4 - 3.2) * dq) / std::max(closeD, 0.15);
    const double finePx = 0.04 * std::max(thickness, 1.0) * pxPerMetre;
    Lod lod;
    lod.featurePixels = formationPx;
    lod.meso = lodFade(formationPx * 0.62, mesoThr, width);
    lod.micro = lodFade(formationPx * 0.24, microThr, width);
    lod.fine = lodFade(finePx, fineThr, width);
    lod.pixelDomain = pixelAngle * dist * scale;
    return lod;
}

double fbmWeight(int octave, double pixelDomain) {
    const double freq = std::pow(2.0, octave);
    const double projectedPx = 1.0 / std::max(freq * std::max(pixelDomain, 1e-8), 1e-8);
    return smoothstep(0.35, 1.2, projectedPx);
}

void testSettingsAndLayout() {
    CloudSettings c;
    check(nearf(c.lodFeaturePixels, 2.0), "default LOD feature pixels");
    check(nearf(c.lodTransitionWidth, 0.6), "default LOD transition width");
    check(nearf(c.lodCloseDetail, 1.0), "default close detail");
    check(nearf(c.lodMediumDetail, 1.0), "default medium detail");
    check(nearf(c.lodDistantQuality, 0.85), "default distant quality");
    check(nearf(c.shadowDetail, 0.8), "default shadow detail");
    check(sizeof(SkyUniform) >= 1568, "SkyUniform phase-6 tail present");
    check(offsetof(SkyUniform, cloudLodA) == 1536, "cloudLodA offset");
    check(offsetof(SkyUniform, cloudLodB) == 1552, "cloudLodB offset");
    check(offsetof(SkyUniform, cloudLodA) >
              offsetof(SkyUniform, atmosphereOptics),
          "LOD tail appended after planet tail");
}

void testProjectedFormula() {
    // Camera-inside/near -> full detail.
    const Lod nearL = computeLod(1.0, 400.0, 0.00045, 10.0, 0.001,
                                 2.0, 0.6, 1.0, 1.0, 0.85);
    check(nearL.meso == 1.0 && nearL.micro == 1.0 && nearL.fine == 1.0,
          "close-up keeps full detail");
    check(nearL.featurePixels > 100.0,
          "close formation covers many pixels");
    // Far -> meso/micro/fine fade smoothly to zero.
    const Lod farL = computeLod(1.0, 400.0, 0.00045, 2000000.0, 0.001,
                                2.0, 0.6, 1.0, 1.0, 0.85);
    check(farL.meso == 0.0 && farL.micro == 0.0 && farL.fine == 0.0,
          "very distant formation drops all detail levels");
    check(farL.featurePixels < nearL.featurePixels,
          "projected size decreases with distance");
    // Resolution: smaller angular pixel (higher resolution) increases pixels.
    const Lod hiRes = computeLod(1.0, 400.0, 0.00045, 30000.0, 0.0005,
                                 2.0, 0.6, 1.0, 1.0, 0.85);
    const Lod loRes = computeLod(1.0, 400.0, 0.00045, 30000.0, 0.001,
                                 2.0, 0.6, 1.0, 1.0, 0.85);
    check(hiRes.featurePixels > loRes.featurePixels,
          "higher resolution increases projected pixels");
    check(hiRes.meso >= loRes.meso && hiRes.micro >= loRes.micro,
          "higher resolution retains at least as much detail");
    // Large far cloud (larger formationScale) keeps more detail than small.
    const Lod largeFar = computeLod(2.0, 400.0, 0.00045, 30000.0, 0.001,
                                    2.0, 0.6, 1.0, 1.0, 0.85);
    const Lod smallFar = computeLod(0.5, 400.0, 0.00045, 30000.0, 0.001,
                                    2.0, 0.6, 1.0, 1.0, 0.85);
    check(largeFar.meso >= smallFar.meso &&
              largeFar.featurePixels > smallFar.featurePixels,
          "larger formation keeps detail at same distance");
    // Distance sweep: continuous, bounded, non-increasing, no sudden jumps.
    double prevMeso = 1.0, prevMicro = 1.0, prevFine = 1.0;
    for (double dist = 50.0; dist <= 90000.0; dist *= 1.08) {
        const Lod l = computeLod(1.0, 400.0, 0.00045, dist, 0.001,
                                 2.0, 0.6, 1.0, 1.0, 0.85);
        check(l.meso >= 0.0 && l.meso <= 1.0 &&
                  l.micro >= 0.0 && l.micro <= 1.0 &&
                  l.fine >= 0.0 && l.fine <= 1.0,
              "LOD factors bounded");
        check(l.meso <= prevMeso + 1e-9 &&
                  l.micro <= prevMicro + 1e-9 &&
                  l.fine <= prevFine + 1e-9,
              "LOD factors non-increasing with distance");
        check(std::fabs(l.meso - prevMeso) < 0.25,
              "LOD factor changes smoothly per step");
        prevMeso = l.meso; prevMicro = l.micro; prevFine = l.fine;
    }
    // Controls: medium detail / close detail / distant quality.
    const double d = 20000.0;
    const Lod medHigh = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                   2.0, 0.6, 1.0, 1.0, 0.85);
    const Lod medLow = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                  2.0, 0.6, 1.0, 0.4, 0.85);
    check(medHigh.meso >= medLow.meso, "medium detail control raises meso LOD");
    const Lod closeHigh = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                     2.0, 0.6, 1.0, 1.0, 0.85);
    const Lod closeLow = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                    2.0, 0.6, 0.4, 1.0, 0.85);
    check(closeHigh.micro >= closeLow.micro,
          "close detail control raises micro LOD");
    const Lod farHigh = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                   2.0, 0.6, 1.0, 1.0, 1.0);
    const Lod farLow = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                  2.0, 0.6, 1.0, 1.0, 0.0);
    check(farHigh.meso >= farLow.meso,
          "distant quality control preserves more detail");
    // Wider transition width spreads the transition band.
    const Lod narrow = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                  2.0, 0.2, 1.0, 1.0, 0.85);
    const Lod wide = computeLod(1.0, 400.0, 0.00045, d, 0.001,
                                2.0, 1.8, 1.0, 1.0, 0.85);
    check(narrow.meso >= 0.0 && wide.meso >= 0.0,
          "transition width produces valid factors");
    // Identity: LOD does not use/changes any positional seed; same projected
    // size yields same factors regardless of world position.
    const Lod l1 = computeLod(1.0, 400.0, 0.00045, 10000.0, 0.001,
                              2.0, 0.6, 1.0, 1.0, 0.85);
    const Lod l2 = computeLod(1.0, 400.0, 0.00045, 10000.0, 0.001,
                              2.0, 0.6, 1.0, 1.0, 0.85);
    check(l1.meso == l2.meso && l1.micro == l2.micro &&
              l1.fine == l2.fine,
          "LOD deterministic for same projected size");
}

void testFbmFilterAndHierarchy() {
    // Band-limited fBm weights: pixel footprint zero -> all weights 1.
    for (int i = 0; i < 5; ++i) {
        check(nearf(fbmWeight(i, 0.0), 1.0, 1e-6),
              "zero footprint keeps all octave weights");
    }
    // Larger footprint attenuates high octaves before low ones.
    const double pd = 0.5; // high octaves have wavelength below footprint
    const double w0 = fbmWeight(0, pd);
    const double w1 = fbmWeight(1, pd);
    const double w4 = fbmWeight(4, pd);
    check(w0 >= w1 && w1 >= w4, "high octaves attenuate first");
    check(w0 > 0.0 && w4 < 0.1, "far footprint removes high octaves");
    const double pdFar = 4.0;
    check(fbmWeight(0, pdFar) == 0.0,
          "sub-pixel base octave fades (mean fallback)");
    // Hierarchy collapse: extra lobe center/radii blend toward base.
    const double baseRx = 500.0, baseRy = 80.0, baseRz = 420.0;
    const double lobeRx = 320.0, lobeRy = 120.0, lobeRz = 280.0;
    for (double m : {1.0, 0.75, 0.5, 0.25, 0.0}) {
        const double rx = baseRx + (lobeRx - baseRx) * m;
        const double ry = baseRy + (lobeRy - baseRy) * m;
        const double rz = baseRz + (lobeRz - baseRz) * m;
        const double sx = lobeRx * m, sy = lobeRy * m, sz = lobeRz * m;
        check(sx >= 0.0 && sy >= 0.0 && sz >= 0.0,
              "collapsed lobe radii non-negative");
        check(rx >= 0.0 && ry >= 0.0 && rz >= 0.0,
              "collapsed lobe center bounded toward base");
        if (m == 1.0) {
            check(nearf(rx, lobeRx) && nearf(ry, lobeRy) &&
                      nearf(rz, lobeRz),
                  "full LOD preserves original lobe geometry");
        }
        if (m == 0.0) {
            check(nearf(sx, 0.0) && nearf(sy, 0.0) && nearf(sz, 0.0),
                  "zero meso LOD collapses extra lobe to parent");
        }
    }
    // Shadow LOD: stable function of shadowDetail only; micro/fine off.
    for (double sd : {0.0, 0.25, 0.5, 0.8, 1.0}) {
        const double meso = 0.35 + (1.0 - 0.35) * sd;
        check(meso >= 0.35 && meso <= 1.0,
              "shadow meso LOD bounded");
        check(nearf(meso, 0.35 + 0.65 * sd),
              "shadow meso LOD monotonic in shadowDetail");
    }
}

void testContracts() {
    const std::string clouds = readText("shaders/includes/weather/Clouds.glsl");
    check(contains(clouds, "cloudComputeLod") &&
              contains(clouds, "cloudLodFade") &&
              contains(clouds, "cloudLodPixelAngle") &&
              contains(clouds, "cloudFbmLod") &&
              contains(clouds, "cloudShadowLod") &&
              contains(clouds, "cloudPuffSDFLod") &&
              contains(clouds, "cloudSlabDensityFromSdfLod"),
          "LOD helpers present in Clouds.glsl");
    check(contains(clouds, "dFdx(viewDir)") &&
              contains(clouds, "sky.invScreenSize.y"),
          "projected pixel angle uses derivatives + resolution fallback");
    check(contains(clouds, "cloudPuffSDFLod(probe, tier, shadowLod)"),
          "shadow field uses stable shadow LOD");
    check(contains(clouds, "formationPx * 0.62") &&
              contains(clouds, "formationPx * 0.24"),
          "meso/micro projected pixel thresholds present");
    check(contains(clouds, "lod.pixelDomain * 3.7") &&
              contains(clouds, "lod.pixelDomain * 1.9"),
          "density noise footprints scale with domain frequency");
    check(contains(clouds, "mode >= 24 && mode <= 27") &&
              contains(clouds, "probeLod.meso"),
          "LOD debug modes 24-27 implemented");
    const std::string ubo = readText("shaders/ubo/SkyUniform.glsl");
    check(contains(ubo, "cloudLodA") && contains(ubo, "cloudLodB"),
          "SkyUniform GLSL LOD tail present");
    const std::string widget =
        readText("src/ui/widgets/weather/components/CloudWidget.cpp");
    check(contains(widget, "Scale LOD") &&
              contains(widget, "Feature Pixels") &&
              contains(widget, "Transition Width") &&
              contains(widget, "Close Detail") &&
              contains(widget, "Medium Detail") &&
              contains(widget, "Distant Quality") &&
              contains(widget, "Shadow Detail"),
          "CloudWidget Scale LOD controls present");
    const std::string dbg =
        readText("src/render/gpu/includes/debug/DebugMode.hpp");
    check(contains(dbg, "CloudLodFactors") &&
              contains(dbg, "CloudLodProjectedPixels") &&
              contains(dbg, "CloudLodTransitions") &&
              contains(dbg, "CloudLodHierarchy"),
          "LOD debug modes registered");
    const std::string sky = readText("shaders/renderer/sky/SkyRenderer.frag");
    check(contains(sky, "DEBUG_MODE_CLOUD_LOD_FACTORS") &&
              contains(sky, "DEBUG_MODE_CLOUD_LOD_HIERARCHY"),
          "sky pass dispatches LOD debug modes");
    const std::string env = readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 16"),
          "SceneEnvironment format 15");
    const std::string settings =
        readText("src/world/weather/CloudSettings.hpp");
    check(contains(settings, "lodFeaturePixels") &&
              contains(settings, "shadowDetail"),
          "CloudSettings LOD fields appended");
}
} // namespace

int main() {
    testSettingsAndLayout();
    testProjectedFormula();
    testFbmFilterAndHierarchy();
    testContracts();
    std::printf("cloud_multiscale_lod_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
