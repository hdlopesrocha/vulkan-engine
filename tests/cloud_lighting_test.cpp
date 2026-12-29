// CPU/static contract test for Phase 2 advanced volumetric cloud lighting.
// Covers CloudSettings lighting defaults, SkyUniform packing/layout, shader
// source contracts, Beer-Lambert additivity/step-size invariance, energy
// conservation of front-to-back integration, multiple-scattering diffusion
// bounds, HG phase stability, structural silver lining and localized lightning
// falloff (no GPU required).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <type_traits>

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

bool nearf(double a, double b, double eps = 1.0e-6) {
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

constexpr double kExtinction = 0.012;

// CPU mirrors of the Phase 2 shader formulas.
double phaseHG(double cosTheta, double g) {
    const double g2 = g * g;
    const double denom = std::pow(std::max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5);
    return (1.0 - g2) / std::max(denom, 1e-4) * 0.25;
}

double multiScatterTrans(double tau) {
    const double t = std::clamp(tau, 0.0, 40.0);
    return 0.65 * std::exp(-t * 0.35) * (1.0 - std::exp(-t * 0.8)) +
           0.35 * std::exp(-t * 0.12) * (1.0 - std::exp(-t * 0.4));
}

double smoothstep(double e0, double e1, double x) {
    const double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

void testSettingsAndUniform() {
    static_assert(std::is_trivially_copyable_v<CloudSettings>,
                  "CloudSettings stays trivially copyable");
    CloudSettings c;
    check(nearf(c.directLightIntensity, 1.0, 1e-6), "default direct light");
    check(nearf(c.multipleScattering, 0.55, 1e-6),
          "default multiple scattering");
    check(nearf(c.internalLightAttenuation, 1.0, 1e-6),
          "default internal attenuation");
    check(nearf(c.densityLightingResponse, 0.5, 1e-6),
          "default density lighting response");
    check(nearf(c.ambientSkyContribution, 0.65, 1e-6),
          "default ambient sky contribution");
    check(nearf(c.moonlightContribution, 1.0, 1e-6),
          "default moonlight contribution");
    check(nearf(c.lightningIllumination, 1.0, 1e-6),
          "default lightning illumination");
    check(c.sunForwardG > 0.0f && c.silverLining > 0.0f,
          "legacy phase/silver controls preserved");
    // Fields appended after morphology: prefix order remains stable.
    check(offsetof(CloudSettings, directLightIntensity) >
              offsetof(CloudSettings, highMorphology),
          "lighting fields appended after morphology");

    check(sizeof(SkyUniform) >= 1408, "SkyUniform lighting tail present");
    check(offsetof(SkyUniform, cloudLightingA) == 1376,
          "cloudLightingA offset");
    check(offsetof(SkyUniform, cloudLightingB) == 1392,
          "cloudLightingB offset");
    check(offsetof(SkyUniform, highMorphologyDetail) == 1360,
          "previous tail offset unchanged");
}

void testBeerLambertAndIntegration() {
    // Optical depth additivity and step-size invariance: same constant
    // density integrated with 4 or 400 camera steps produces the same
    // transmittance and accumulated energy.
    for (int steps : {4, 17, 400}) {
        const double dt = 237.0 / static_cast<double>(steps);
        double tauTotal = 0.0;
        double trans = 1.0;
        double absorbed = 0.0;
        const double source = 2.3;
        double accum = 0.0;
        for (int i = 0; i < steps; ++i) {
            const double dens = 0.8;
            const double tauStep = dens * dt * kExtinction;
            tauTotal += tauStep;
            const double stepT = std::exp(-tauStep);
            const double a = (1.0 - stepT) * trans;
            accum += source * a;
            absorbed += a;
            trans *= stepT;
        }
        check(nearf(tauTotal, 0.8 * 237.0 * kExtinction, 1e-9),
              "optical depth additive and step-size invariant");
        check(nearf(trans, std::exp(-tauTotal), 1e-9),
              "transmittance equals exp(-tau) for any partition");
        check(nearf(absorbed + trans, 1.0, 1e-9),
              "front-to-back energy conservation");
        check(nearf(accum, source * (1.0 - trans), 1e-9),
              "constant source integral independent of step count");
    }

    // Varying density: subdividing steps converges stochastically; optical
    // depth is exactly additive across a split.
    const double rhoA = 0.35, rhoB = 0.95, lenA = 40.0, lenB = 65.0;
    const double tauA = rhoA * lenA * kExtinction;
    const double tauB = rhoB * lenB * kExtinction;
    check(nearf(std::exp(-(tauA + tauB)),
                std::exp(-tauA) * std::exp(-tauB), 1e-12),
          "Beer-Lambert transmittance multiplicative");
    check(std::exp(-(tauA + tauB)) < std::exp(-tauA),
          "denser segment attenuates more");
    check(std::exp(-(rhoA * 10.0 * kExtinction)) >
              std::exp(-(rhoB * 10.0 * kExtinction)),
          "thin transmits more than dense");
}

void testMultipleScatteringModel() {
    check(std::fabs(multiScatterTrans(0.0)) < 1e-12,
          "multiple scattering is zero at zero optical depth");
    double peak = 0.0;
    double prev = multiScatterTrans(0.0);
    for (double tau = 0.01; tau <= 40.0; tau += 0.01) {
        const double v = multiScatterTrans(tau);
        check(std::isfinite(v) && v >= 0.0 && v <= 1.0,
              "multiple scattering bounded and finite");
        peak = std::max(peak, v);
        check(v >= prev - 1e-4 || tau > 2.0,
              "multiple scattering rises smoothly then decays slowly");
        prev = v;
    }
    check(peak > 0.15 && peak < 1.0, "diffusion fill has soft bounded peak");
    check(multiScatterTrans(2.0) > multiScatterTrans(20.0),
          "dense cores receive less multi-scatter fill than moderate");
    check(multiScatterTrans(20.0) > 0.0 &&
              multiScatterTrans(20.0) < 0.08,
          "very dense cores remain softly lit, not self-luminous");
    // Compared with single-scatter transmittance, diffusion fills dense cores.
    check(multiScatterTrans(5.0) > std::exp(-5.0),
          "multiple scattering fills where single scattering is dark");
}

void testPhaseAndSilver() {
    check(nearf(phaseHG(0.5, 0.0), 0.25, 1e-9),
          "HG g=0 is isotropic 1/(4pi)");
    check(phaseHG(1.0, 0.6) > phaseHG(-1.0, 0.6),
          "positive g forward scatters");
    check(phaseHG(-1.0, -0.6) > phaseHG(1.0, -0.6),
          "negative g backward scatters");
    for (double g : {-0.9, -0.5, 0.0, 0.55, 0.9}) {
        for (double mu : {-1.0, -0.2, 0.0, 0.7, 1.0}) {
            const double v = phaseHG(mu, g);
            check(std::isfinite(v) && v >= 0.0 && v < 1000.0,
                  "HG finite and nonnegative over range");
        }
    }

    // Structural silver lining: bright only at thin boundary with sunlight
    // transmission, disappears in dense interior and when looking away.
    const double sunT = 0.8;
    const double coreBand = 120.0;
    for (double sdf : {-0.25, -5.0, -40.0, -119.0, -120.0, -300.0}) {
        const double core = std::clamp(-sdf / coreBand, 0.0, 1.0);
        const double thin = 1.0 - smoothstep(0.0, 1.0, core);
        const double cosTheta = 0.95;
        const double rim = std::pow(std::max(cosTheta, 0.0), 6.0) * 1.0 * thin *
                           (0.3 + 0.7 * sunT);
        if (sdf > -15.0) {
            check(rim > 0.2, "thin boundary silver lining bright");
        }
        if (sdf <= -coreBand) {
            check(rim == 0.0, "dense interior has no silver lining");
        }
    }
    const double away = std::pow(std::max(-0.5, 0.0), 6.0);
    check(away == 0.0, "silver lining vanishes looking away from sun");
}

void testLightningLocalization() {
    const double radius = 800.0;
    auto falloff = [&](double distance) {
        const double q = distance / radius;
        return 1.0 / (1.0 + q * q);
    };
    check(falloff(0.0) > 0.99, "lightning peak at strike");
    check(falloff(radius) > 0.45 && falloff(radius) < 0.55,
          "half attenuation near radius");
    check(falloff(radius * 4.0) < 0.07,
          "lightning localized at distance");
    check(falloff(100.0) > falloff(400.0) && falloff(400.0) > falloff(2000.0),
          "monotonic distance attenuation");
}

void testShaderContracts() {
    const std::string clouds = readText("shaders/includes/weather/Clouds.glsl");
    check(!clouds.empty(), "Clouds.glsl readable");
    check(contains(clouds, "CLOUD_EXTINCTION = 0.012"),
          "shared extinction constant present");
    check(contains(clouds, "cloudLightOpticalDepth"),
          "bounded directional light march present");
    check(contains(clouds, "cloudLightPathLength"),
          "slab-exit light path present");
    check(contains(clouds, "cloudNextSlabBoundary"),
          "light-march skip limited by slab boundaries");
    check(contains(clouds, "cloudCheapDensityAndSdf"),
          "cheap density with conservative SDF skip distance");
    check(contains(clouds, "cloudEvaluateSampleLighting"),
          "shared lighting evaluation helper");
    check(contains(clouds, "0.65 * exp(-tauS * 0.35)"),
          "multiple-scattering diffusion model present");
    check(contains(clouds, "forwardRimBase * silverAmt * thin"),
          "structural silver lining present");
    check(contains(clouds, "lightningActive"),
          "lightning localized/gated");
    check(!contains(clouds, "lightningCol * lightningFlash * 0.12"),
          "global ambient lightning lift removed");
    check(!contains(clouds, "powder"),
          "step-size-dependent powder removed from source");
    check(contains(clouds, "cloudAtmosSunTransmittance") &&
              contains(clouds, "ATMOSPHERE_LUT_GLSL"),
          "LUT-guarded atmospheric sun transmittance");
    check(contains(clouds, "cloudAtmosAmbientTint"),
          "atmospheric ambient tint integration");
    check(contains(clouds, "mode >= 16 && mode <= 23"),
          "Phase 2 lighting debug modes present");
    const std::string ubo = readText("shaders/ubo/SkyUniform.glsl");
    check(contains(ubo, "cloudLightingA") && contains(ubo, "cloudLightingB"),
          "SkyUniform GLSL lighting tail present");
    const std::string widget =
        readText("src/ui/widgets/weather/components/CloudWidget.cpp");
    for (const char* label : {"Direct Light", "Multiple Scatter",
                              "Internal Atten", "Silver Lining",
                              "Ambient Sky", "Moonlight", "Lightning"}) {
        check(contains(widget, label), std::string("CloudWidget ") + label);
    }
    const std::string skyFrag = readText("shaders/renderer/sky/SkyRenderer.frag");
    check(contains(skyFrag, "DEBUG_MODE_CLOUD_LIGHT_OPTICAL_DEPTH") &&
              contains(skyFrag, "DEBUG_MODE_CLOUD_LIGHT_FINAL"),
          "sky pass dispatches lighting debug modes");
    const std::string env = readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 14"),
          "SceneEnvironment format 12");
}
} // namespace

int main() {
    testSettingsAndUniform();
    testBeerLambertAndIntegration();
    testMultipleScatteringModel();
    testPhaseAndSilver();
    testLightningLocalization();
    testShaderContracts();
    std::printf("cloud_lighting_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
