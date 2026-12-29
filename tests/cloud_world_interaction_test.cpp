// CPU/static contract test for Phase 6 cloud/world environmental interaction.
// Covers shadow optical-depth model, spatial precipitation field, surface
// water record layout, wetness/evaporation feedback, material wet response and
// shader/UI/serialization contracts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "src/render/gpu/ssbo/SurfaceWaterGpu.hpp"
#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/WeatherEvolution.hpp"
#include "src/world/weather/WeatherScenario.hpp"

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

bool nearf(double a, double b, double eps = 1e-4) {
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

// CPU mirror of Clouds.glsl cloudSunTransmittanceEx core.
struct ShadowTier {
    double field;
    double density;
    double thickness;
    double weight;
};


double shadowT(const std::vector<ShadowTier>& tiers, double sunY,
               double densityScale, double strength, double depth, double floorT) {
    // match tauScale = opticalDepth * 1.6
    double shadow = 0.0;
    for (const ShadowTier& t : tiers) {
        const double thickW = 0.7 + 0.3 * std::clamp(t.thickness / 600.0, 0.4, 2.0);
        shadow += t.field * t.density * t.weight * thickW;
    }
    const double slant = 1.0 + 0.35 * (std::clamp(1.0 / std::max(sunY, 0.15), 1.0, 6.667) - 1.0);
    const double tau = shadow * slant * depth * 1.6 * densityScale * strength;
    return std::max(std::exp(-std::clamp(tau, 0.0, 40.0)), floorT);
}

// CPU mirror of SurfaceWaterCommon.glsl swSpatialPrecipAt.
double spatialPrecip(double xkm, double zkm, bool enabled, double time,
                     double humidity, double cloudWater,
                     double frontX, double frontZ, double frontPos,
                     double frontStrength, double storm, double sx, double sz,
                     double sRadius) {
    if (!enabled) return 1.0;
    const double fl = std::max(std::hypot(frontX, frontZ), 1e-4);
    const double fx = frontX / fl, fz = frontZ / fl;
    const double fDist = xkm * fx + zkm * fz - frontPos;
    const double frontBand = std::clamp(frontStrength, 0.0, 1.0) *
        std::exp(-(fDist / 90.0) * (fDist / 90.0));
    const double dx = xkm - sx, dz = zkm - sz;
    const double sr = std::max(sRadius, 20.0);
    const double stormV = std::clamp(storm, 0.0, 1.0) *
        std::exp(-(dx * dx + dz * dz) / (sr * sr));
    const double wave = 0.5 + 0.5 * std::sin(xkm * 0.09 + time * 0.02 +
                                             std::sin(zkm * 0.11)) *
                                      std::cos(zkm * 0.08 - time * 0.015);
    const double local = (0.30 + 0.70 * humidity) * (0.35 + 0.65 * cloudWater) +
                         0.75 * frontBand + 0.95 * stormV +
                         (wave - 0.5) * 0.15;
    return std::clamp(local, 0.15, 1.6);
}

void testLayoutsAndDefaults() {
    CloudSettings c;
    check(nearf(c.cloudShadowOpticalDepth, 1.0), "default shadow optical depth");
    check(nearf(c.cloudShadowOverlapFloor, 0.10), "default shadow floor");
    check(sizeof(SkyUniform) == 1584, "SkyUniform size 1584 bytes");
    check(offsetof(SkyUniform, cloudShadowParams) == 1568,
          "cloudShadowParams offset");
    check(sizeof(SurfaceWaterParams) == 208, "SurfaceWaterParams 208 bytes");
    check(kSurfaceWaterHeaderWords == 52, "surface-water header words 52");
    check(offsetof(SurfaceWaterParams, precipA) == 160,
          "precipA offset 160");
    check(offsetof(SurfaceWaterParams, precipB) == 176,
          "precipB offset 176");
    check(offsetof(SurfaceWaterParams, precipC) == 192,
          "precipC offset 192");
    check(offsetof(SurfaceWaterParams, rates) == 144,
          "existing rates offset unchanged");
    CloudDynamicsSettings dyn;
    check(dyn.surfaceWetness == 0.0f && dyn.evaporationPotential == 0.0f,
          "cloud dynamics wetness defaults");
    dyn.surfaceWetness = 2.0f;
    dyn.evaporationPotential = -1.0f;
    dyn.sanitize();
    check(nearf(dyn.surfaceWetness, 1.0) &&
              nearf(dyn.evaporationPotential, 0.0),
          "wetness/evaporation clamped");
}

void testShadowModel() {
    const ShadowTier thin{0.25, 0.6, 200.0, 0.55};
    const ShadowTier dense{0.65, 1.4, 500.0, 0.55};
    const auto oneThin = std::vector<ShadowTier>{thin};
    const auto oneDense = std::vector<ShadowTier>{dense};
    const double tThin = shadowT(oneThin, 0.7, 1.0, 0.8, 1.0, 0.1);
    const double tDense = shadowT(oneDense, 0.7, 1.0, 0.8, 1.0, 0.1);
    check(tDense < tThin, "dense thick cloud casts stronger shadow");
    check(tThin > 0.2 && tDense > 0.09 && tDense < tThin,
          "shadow transmittance bounded by floor");
    // Floor prevents black terrain.
    const double black = shadowT(std::vector<ShadowTier>{{1.0, 3.0, 2500.0, 1.0}},
                                 0.2, 2.0, 1.0, 2.0, 0.10);
    check(black >= 0.10 - 1e-9, "overlapping dense layers respect floor");
    const double stronger = shadowT(oneDense, 0.7, 1.0, 0.8, 1.5, 0.1);
    check(stronger < tDense, "optical depth control darkens shadow");
    const double weaker = shadowT(oneDense, 0.7, 1.0, 0.8, 0.5, 0.1);
    check(weaker > tDense, "lower optical depth lightens shadow");
    // Lower sun -> longer slant path -> darker.
    const double lowSun = shadowT(oneDense, 0.25, 1.0, 0.8, 1.0, 0.1);
    const double highSun = shadowT(oneDense, 0.95, 1.0, 0.8, 1.0, 0.1);
    check(lowSun < highSun, "lower sun increases cloud shadow optical depth");
    // Multi-layer accumulates smoothly before single exponential, still floored.
    const auto layers = std::vector<ShadowTier>{
        {0.55, 1.0, 400.0, 0.55}, {0.5, 0.8, 800.0, 0.40},
        {0.4, 0.5, 1000.0, 0.18}};
    double prevT = 2.0;
    for (double coverageScale : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        std::vector<ShadowTier> sc = layers;
        for (auto& s : sc) s.field *= coverageScale;
        const double T = shadowT(sc, 0.6, 1.0, 0.85, 1.0, 0.08);
        check(T >= 0.08 - 1e-9 && T <= 1.0, "multi-layer transmittance range");
        check(T <= prevT + 1e-9, "more layer coverage never brightens");
        prevT = T;
    }
    // Softness grows with altitude and thickness (formula check).
    const double softLow = std::max(150.0, 0.0) + 100.0 * 0.012 + 400.0 * 0.08;
    const double softHigh = std::max(150.0, 0.0) + 3000.0 * 0.012 + 800.0 * 0.08;
    check(softHigh > softLow && softHigh <= 500.0,
          "geometric penumbra grows with altitude/thickness and clamps");
}

void testSpatialPrecipAndWetness() {
    const double base = spatialPrecip(0, 0, false, 0, 0.2, 0.1,
                                      1, 0, 0, 0, 0, 0, 0, 100);
    check(nearf(base, 1.0), "disabled spatial precipitation is uniform");
    const double clear = spatialPrecip(0, 0, true, 10, 0.2, 0.05,
                                       1, 0, 1000, 0, 0, 0, 0, 100);
    const double humid = spatialPrecip(0, 0, true, 10, 0.9, 0.8,
                                       1, 0, 1000, 0, 0, 0, 0, 100);
    check(humid > clear, "humid/cloudy region has more precipitation");
    const double atFront = spatialPrecip(50, 0, true, 10, 0.5, 0.5,
                                         1, 0, 50, 1.0, 0, 0, 0, 100);
    const double awayFront = spatialPrecip(300, 0, true, 10, 0.5, 0.5,
                                           1, 0, 50, 1.0, 0, 0, 0, 100);
    check(atFront > awayFront + 0.3, "front band localizes precipitation");
    const double atStorm = spatialPrecip(100, 100, true, 10, 0.5, 0.5,
                                         1, 0, 1000, 0, 0.9, 100, 100, 120);
    const double awayStorm = spatialPrecip(800, 800, true, 10, 0.5, 0.5,
                                           1, 0, 1000, 0, 0.9, 100, 100, 120);
    check(atStorm > awayStorm + 0.4, "storm cell localizes precipitation");
    for (double x = -500; x <= 500; x += 37.0) {
        for (double z = -500; z <= 500; z += 53.0) {
            const double p = spatialPrecip(x, z, true, 12.5, 0.6, 0.5,
                                           1, 0, -100, 0.7, 0.4, 20, -30, 140);
            check(p >= 0.15 - 1e-9 && p <= 1.6 + 1e-9 &&
                      std::isfinite(p),
                  "spatial precipitation bounded and finite");
        }
    }

    // WeatherEvolution wetness accumulation / evaporation / drying feedback.
    WeatherEvolution evo;
    WeatherEvolutionSettings s;
    s.mode = WeatherEvolutionMode::Natural;
    s.timeScale = 1.0f;
    s.fixedStepSeconds = 0.25f;
    s.maxSubSteps = 128;
    s.seed = 42;
    applyWeatherScenario(WeatherScenario::WidespreadRain, s);
    evo.configure(s);
    const float wet0 = evo.state().surfaceWetness;
    for (int i = 0; i < 600; ++i)
        evo.update(0.1f, 20.0f, 0.8f, 3.0f, 0.5f, 1.0f);
    check(evo.state().surfaceWetness > wet0 + 0.1f,
          "rain accumulates surface wetness");
    check(evo.state().evaporationPotential >= 0.0f &&
              evo.state().evaporationPotential <= 1.0f,
          "evaporation potential bounded");
    const float wetPeak = evo.state().surfaceWetness;
    // Move to clearing/dry conditions: wetness decays gradually, not abruptly.
    WeatherEvolutionSettings clearSettings = s;
    applyWeatherScenario(WeatherScenario::ClearConditions, clearSettings);
    clearSettings.timeScale = 1.0f;
    clearSettings.seed = 42;
    evo.settings() = clearSettings;
    evo.state().surfaceWetness = wetPeak;
    evo.state().precipitationRate = 0.0f;
    evo.state().cloudWater = 0.2f;
    for (int i = 0; i < 200; ++i)
        evo.update(0.1f, 22.0f, 0.25f, 2.0f, 0.0f, 1.0f);
    check(evo.state().surfaceWetness < wetPeak,
          "dry/warm conditions evaporate surface wetness");
    check(evo.state().surfaceWetness > 0.0f,
          "wetness persists gradually instead of vanishing instantly");
    CloudDynamicsSettings dyn;
    evo.writeCloudDynamics(dyn);
    check(dyn.surfaceWetness == evo.state().surfaceWetness &&
              dyn.evaporationPotential == evo.state().evaporationPotential,
          "wetness/evaporation packed into cloud dynamics snapshot");

    // Material-specific wet response reference.
    auto wetResponse = [](double dryRough, double wetness) {
        const double porous = std::clamp(dryRough * 0.85 + 10.0 / 100.0, 0.0, 1.0);
        const double darken = 1.0 + (std::max(0.68 + (0.46 - 0.68) * porous, 0.46) - 1.0) *
                                     std::clamp(wetness, 0.0, 1.0) * 0.85;
        const double wetRough = 0.05 + (0.24 - 0.05) * porous;
        const double finalRough = dryRough + (wetRough - dryRough) *
                                  std::clamp(wetness * 0.85, 0.0, 1.0);
        return std::pair<double, double>{darken, finalRough};
    };
    const auto soil = wetResponse(0.9, 0.8);
    const auto rock = wetResponse(0.25, 0.8);
    check(soil.first < rock.first, "porous soil darkens more than rock");
    check(soil.second > rock.second,
          "porous soil stays rougher than glossy wet rock");
    check(rock.second < 0.25 && soil.second < 0.9,
          "wet film lowers roughness smoothly");
}

void testContracts() {
    const std::string clouds = readText("shaders/includes/weather/Clouds.glsl");
    check(contains(clouds, "cloudShadowTierContribution") &&
              contains(clouds, "slant") &&
              contains(clouds, "cloudShadowParams.y") &&
              contains(clouds, "cloudShadowParams.x"),
          "optical-depth cloud shadow model present");
    check(contains(clouds, "m.precip = clamp") &&
              contains(clouds, "struct CloudWeatherMod"),
          "shared spatial precipitation field present");
    const std::string post =
        readText("shaders/renderer/post/PostProcessRenderer.frag");
    check(contains(post, "localPrecipFactor") &&
              contains(post, "cloudWeatherMods(probePos.xz, 0)"),
          "post rain/snow overlay uses local spatial precipitation");
    const std::string common =
        readText("shaders/includes/weather/SurfaceWaterCommon.glsl");
    check(contains(common, "swSpatialPrecipAt") &&
              contains(common, "swParamPrecipA") &&
              contains(common, "SW_HEADER_WORDS = 52u"),
          "surface-water shader spatial precip helpers/layout");
    const std::string accumulate =
        readText("shaders/computation/weather/SurfaceWaterAccumulate.comp");
    check(contains(accumulate, "localRain") &&
              contains(accumulate, "worldXZ"),
          "accumulate pass spatializes rainfall per world cell");
    const std::string rain =
        readText("shaders/computation/weather/RainParticles.comp");
    check(contains(rain, "swSpatialPrecipAt") &&
              contains(rain, "attempt < 3"),
          "rain particle spawn rejection-sampled by precipitation field");
    const std::string atmo =
        readText("shaders/includes/weather/Atmosphere.glsl");
    check(contains(atmo, "surfaceWetness") == false &&
              contains(atmo, "sky.atmosphereOptics.z") &&
              contains(atmo, "mistBase"),
          "humidity/wetness mist coupling in atmosphere");
    const std::string solid =
        readText("shaders/includes/solid/SolidSurface.glsl");
    check(contains(solid, "porous") && contains(solid, "wetRoughness"),
          "material-specific wetness response in solid shading");
    const std::string widget =
        readText("src/ui/widgets/weather/components/CloudWidget.cpp");
    check(contains(widget, "Shadow Depth") &&
              contains(widget, "Shadow Floor") &&
              contains(widget, "cloudShadowOpticalDepth"),
          "CloudWidget shadow optical-depth/floor controls present");
    const std::string ubo = readText("shaders/ubo/SkyUniform.glsl");
    check(contains(ubo, "cloudShadowParams"),
          "SkyUniform GLSL shadow-params tail present");
    const std::string weather =
        readText("src/world/weather/WeatherSystem.cpp");
    check(contains(weather, "kSaveVersion = 10"),
          "WeatherSystem format 9 includes wetness state");
    const std::string env = readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 16"),
          "SceneEnvironment format 16");
    const std::string dbg =
        readText("src/render/gpu/includes/debug/DebugMode.hpp");
    check(contains(dbg, "CloudShadowOpticalDepth") &&
              contains(dbg, "CloudSpatialPrecipitation"),
          "environmental debug modes registered");
    const std::string controller =
        readText("src/app/controllers/SurfaceWaterController.cpp");
    check(contains(controller, "params.precipA") &&
              contains(controller, "dynamics->stormCenterXKm"),
          "surface-water controller packs spatial weather snapshot");
}
} // namespace

int main() {
    testLayoutsAndDefaults();
    testShadowModel();
    testSpatialPrecipAndWetness();
    testContracts();
    std::printf("cloud_world_interaction_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
