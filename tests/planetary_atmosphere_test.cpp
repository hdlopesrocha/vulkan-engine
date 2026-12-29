// CPU/static contract test for Phase 4 planetary atmosphere and sky rendering.
// Covers scale modes/settings, SkyUniform layout, configurable LUT baking,
// spherical ray-shell geometry reference checks, debug/source/UI contracts.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/AtmosphereLut.hpp"
#include "src/world/weather/AtmosphereScaleMode.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"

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

struct Vec3 {
    double x, y, z;
};
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(Vec3 a) { return std::sqrt(dot(a, a)); }
Vec3 normalize(Vec3 a) { const double l = len(a); return {a.x / l, a.y / l, a.z / l}; }

// CPU mirror of PlanetaryAtmosphere.glsl ray-sphere roots.
std::pair<double, double> raySphere(double altitude, Vec3 dir, double R,
                                    double sphereRadius) {
    const double r0 = R + std::max(altitude, -R * 0.5);
    const double b = r0 * dir.y;
    const double c = r0 * r0 - sphereRadius * sphereRadius;
    const double disc = b * b - c;
    if (disc < 0.0) return {-1.0, -1.0};
    const double s = std::sqrt(disc);
    return {-b - s, -b + s};
}

double columnIntegral(double altitude, Vec3 dir, double R, double top,
                      double scaleH) {
    const auto rt = raySphere(altitude, dir, R, R + top);
    double t0 = 0.0, t1 = 0.0;
    if (altitude < top) {
        if (rt.second > 1e-3) { t0 = 0.0; t1 = rt.second; } else return 0.0;
    } else {
        if (rt.second > 1e-3 && rt.first >= 0.0) {
            t0 = std::max(rt.first, 0.0); t1 = rt.second;
        } else return 0.0;
    }
    const auto rg = raySphere(altitude, dir, R, R);
    if (rg.second > 1e-3) {
        const double tg = rg.first >= 0.0 ? rg.first : rg.second;
        if (tg < t1) t1 = std::max(tg, t0);
    }
    if (t1 <= t0) return 0.0;
    const int N = 6;
    const double dt = (t1 - t0) / N;
    const double r0 = R + std::max(altitude, 0.0);
    double col = 0.0;
    for (int i = 0; i < N; ++i) {
        const double t = t0 + (i + 0.5) * dt;
        const Vec3 p = add(Vec3{0.0, r0, 0.0}, mul(dir, t));
        const double h = std::max(len(p) - R, 0.0);
        col += std::exp(-h / scaleH) * dt;
    }
    return col;
}

void testModesAndDefaults() {
    check(kAtmosphereScaleModeCount == 2, "two atmosphere scale modes");
    AtmosphereScaleMode mode = AtmosphereScaleMode::PlanetScale;
    check(atmosphereScaleModeFromString("local", mode) &&
              mode == AtmosphereScaleMode::LocalWorld, "parse local mode");
    check(atmosphereScaleModeFromString("Planet_Scale", mode) &&
              mode == AtmosphereScaleMode::PlanetScale, "parse planet mode");
    check(std::string(atmosphereScaleModeName(
              AtmosphereScaleMode::PlanetScale)) == "planet",
          "planet mode slug");
    AtmosphereSettings s;
    check(s.scaleMode == AtmosphereScaleMode::LocalWorld,
          "default local-world compatibility mode");
    check(nearf(s.planetRadiusKm, 6360.0, 1e-3), "default planet radius");
    check(nearf(s.atmosphereThicknessKm, 100.0, 1e-3),
          "default atmosphere thickness");
    check(nearf(s.aerosolDensity, 1.0), "default aerosol density");
    check(s.visibilityKm >= 1.0f && s.visibilityKm <= 200.0f,
          "default visibility range");
    check(nearf(s.cloudAtmosphereAttenuation, 1.0),
          "default cloud atmospheric attenuation");
    check(sizeof(SkyUniform) >= 1536, "SkyUniform planet tail present");
    check(offsetof(SkyUniform, atmospherePlanet) == 1504,
          "atmospherePlanet offset");
    check(offsetof(SkyUniform, atmosphereOptics) == 1520,
          "atmosphereOptics offset");
    check(offsetof(SkyUniform, atmospherePlanet) >
              offsetof(SkyUniform, cloudDynamicsF),
          "planet tail appended");
}

void testGeometryReference() {
    const double R = 6360000.0;
    const double top = 100000.0;
    const double H = 8000.0;
    // Horizon dip increases with altitude and matches acos(R/(R+h)).
    double prevDip = -1.0;
    for (double alt : {0.0, 1000.0, 10000.0, 50000.0, 100000.0, 200000.0}) {
        const double dip = std::acos(std::clamp(R / (R + alt), 0.0, 1.0));
        check(dip >= prevDip, "horizon dip monotonic with altitude");
        prevDip = dip;
    }
    check(std::acos(R / (R + 10000.0)) > 0.05 &&
              std::acos(R / (R + 10000.0)) < 0.06,
          "10 km horizon dip ~3.2 deg (0.05-0.06 rad)");
    // Upward ray from ground hits atmosphere; downward ray hits ground.
    const auto up = raySphere(0.0, Vec3{0.0, 1.0, 0.0}, R, R + top);
    check(up.second > 0.0, "upward ray intersects atmosphere");
    const auto groundDown = raySphere(5000.0, Vec3{0.0, -1.0, 0.0}, R, R);
    check(groundDown.first > 4000.0 && groundDown.first < 6000.0,
          "downward ray hits ground near altitude");
    // From space looking up: no shell intersection; looking down: shell hit.
    const auto spaceUp = raySphere(150000.0, Vec3{0.0, 1.0, 0.0}, R, R + top);
    check(spaceUp.second < 0.0, "space upward ray misses atmosphere");
    const auto spaceDown = raySphere(150000.0, Vec3{0.0, -1.0, 0.0}, R, R + top);
    check(spaceDown.second > 0.0 && spaceDown.first > 0.0,
          "space downward ray enters atmosphere shell");
    // Grazing column larger than zenith column; zero in space up; ground
    // downward path shorter than full atmosphere.
    const double colZenith = columnIntegral(0.0, Vec3{0.0, 1.0, 0.0}, R, top, H);
    const double colHorizon = columnIntegral(0.0, normalize(Vec3{1.0, 0.02, 0.0}), R, top, H);
    const double colSpaceUp = columnIntegral(150000.0, Vec3{0.0, 1.0, 0.0}, R, top, H);
    const double colHighDown = columnIntegral(40000.0, Vec3{0.0, -1.0, 0.0}, R, top, H);
    check(colZenith > 6000.0 && colZenith < 9000.0,
          "zenith column near scale height");
    check(colHorizon > colZenith * 2.0, "horizon column much larger than zenith");
    check(colSpaceUp == 0.0, "space upward column zero");
    check(colHighDown > H * 0.6 && colHighDown < H * 1.3 &&
              colZenith > H * 0.6 && colZenith < H * 1.3,
          "six-sample column integrals near scale height");
    // Presence monotonic and transmittance bounded.
    auto presence = [&](double col) {
        return 1.0 - std::exp(-col / (0.18 * H));
    };
    check(presence(colZenith) > 0.95, "ground zenith presence ~1");
    check(presence(colSpaceUp) == 0.0, "space presence zero");
    check(presence(colHorizon) >= presence(colZenith),
          "horizon presence >= zenith presence");
    const glm::vec3 beta(5.8e-6f, 13.5e-6f, 33.1e-6f);
    for (double c : {0.0, 1000.0, colZenith, colHorizon, 1.0e6}) {
        for (int k = 0; k < 3; ++k) {
            const double tau = beta[k] * c;
            const double T = std::exp(-std::clamp(tau, 0.0, 40.0));
            check(T >= 0.0 && T <= 1.0, "transmittance bounded 0..1");
            check(std::isfinite(T), "transmittance finite");
        }
    }
}

void testConfigurableLut() {
    AtmosphereSettings base;
    base.quality = AtmosphereQuality::Low;
    base.scaleMode = AtmosphereScaleMode::LocalWorld;
    AtmosphereLut a;
    a.bake(base, AtmosphereQuality::Low);
    check(a.valid(), "default LUT baked");
    check(nearf(a.planetRadiusMeters(), 6360000.0, 1.0),
          "default LUT planet radius");
    check(nearf(a.topAltitudeMeters(), 100000.0, 1.0),
          "default LUT top altitude");
    const glm::vec3 tGroundUp = a.sampleTransmittance(0.0f, 1.0f);
    const glm::vec3 tHigh = a.sampleTransmittance(60000.0f, 1.0f);
    check(tHigh.x >= tGroundUp.x && tHigh.z >= tGroundUp.z,
          "higher altitude transmittance increases");
    check(tGroundUp.x >= 0.0f && tGroundUp.x <= 1.0f &&
              tGroundUp.z <= 1.0f, "LUT transmittance bounded");
    check(std::isfinite(tGroundUp.x) && std::isfinite(tGroundUp.y) &&
              std::isfinite(tGroundUp.z), "LUT transmittance finite");

    AtmosphereLut b;
    b.bake(base, AtmosphereQuality::Low);
    check(a.transmittanceRGBA() == b.transmittanceRGBA() &&
              a.skyRGBA() == b.skyRGBA(),
          "LUT bake deterministic for same settings");

    AtmosphereSettings small = base;
    small.planetRadiusKm = 1700.0f;
    small.atmosphereThicknessKm = 60.0f;
    AtmosphereLut c;
    c.bake(small, AtmosphereQuality::Low);
    check(c.valid(), "custom planet LUT baked");
    check(nearf(c.planetRadiusMeters(), 1700000.0, 1.0) &&
              nearf(c.topAltitudeMeters(), 60000.0, 1.0),
          "custom shell parameters applied to LUT");
    const glm::vec3 tSmall = c.sampleTransmittance(0.0f, 1.0f);
    check(tSmall.x != tGroundUp.x || tSmall.y != tGroundUp.y ||
              tSmall.z != tGroundUp.z,
          "configurable shell changes transmittance LUT");
    check(tSmall.x >= 0.0f && tSmall.x <= 1.0f &&
              std::isfinite(tSmall.x), "custom LUT transmittance valid");

    AtmosphereSettings hazy = base;
    hazy.aerosolDensity = 3.0f;
    AtmosphereLut d;
    d.bake(hazy, AtmosphereQuality::Low);
    const glm::vec3 tHazy = d.sampleTransmittance(0.0f, 1.0f);
    check(tHazy.x <= tGroundUp.x && tHazy.y <= tGroundUp.y &&
              tHazy.z <= tGroundUp.z,
          "higher aerosol density reduces transmittance");

    const glm::vec3 sky = a.sampleSky(glm::vec3(0.0f, 1.0f, 0.0f),
                                      glm::vec3(0.0f, 0.8f, -0.6f), 0.0f);
    check(std::isfinite(sky.x) && std::isfinite(sky.y) &&
              std::isfinite(sky.z) && sky.x >= 0.0f && sky.y >= 0.0f &&
              sky.z >= 0.0f, "LUT sky sample finite/non-negative");
    check(a.memoryBytes() > 0, "LUT memory size reported");
}

void testContracts() {
    const std::string planet =
        readText("shaders/includes/weather/PlanetaryAtmosphere.glsl");
    check(contains(planet, "planetaryModeActive") &&
              contains(planet, "planetaryRayInfo") &&
              contains(planet, "planetaryRaySphere") &&
              contains(planet, "planetaryHorizonDipRadians") &&
              contains(planet, "planetaryDebugView"),
          "PlanetaryAtmosphere.glsl geometry/debug helpers present");
    const std::string sky = readText("shaders/renderer/sky/SkyRenderer.frag");
    check(contains(sky, "PlanetaryAtmosphere.glsl") &&
              contains(sky, "planetaryRayInfo") &&
              contains(sky, "spaceReveal") &&
              contains(sky, "DEBUG_MODE_ATMOSPHERE_PLANET_BOUNDARY"),
          "sky pass uses planet geometry/space reveal/debug modes");
    const std::string equirect =
        readText("shaders/renderer/sky/SkyRendererEquirect.frag");
    check(contains(equirect, "PlanetaryAtmosphere.glsl") &&
              contains(equirect, "planetaryRayInfo") &&
              contains(equirect, "spaceReveal"),
          "equirect probe uses planet geometry/space reveal");
    const std::string lutGlsl =
        readText("shaders/includes/weather/AtmosphereLut.glsl");
    check(contains(lutGlsl, "atmosphereLutTopMeters") &&
              contains(lutGlsl, "sky.atmospherePlanet.z"),
          "LUT shader uses dynamic configured top altitude");
    const std::string atmo =
        readText("shaders/includes/weather/Atmosphere.glsl");
    check(contains(atmo, "sky.atmospherePlanet.x >= 0.5") &&
              contains(atmo, "sky.atmosphereOptics.y"),
          "atmosphere visibility haze in planet mode");
    const std::string clouds =
        readText("shaders/includes/weather/Clouds.glsl");
    check(contains(clouds, "sky.atmospherePlanet.w") &&
              contains(clouds, "cloudAtmosSunTransmittance"),
          "cloud atmospheric attenuation control applied");
    const std::string settings =
        readText("src/world/weather/AtmosphereSettings.hpp");
    check(contains(settings, "AtmosphereScaleMode scaleMode") &&
              contains(settings, "planetRadiusKm") &&
              contains(settings, "cloudAtmosphereAttenuation"),
          "AtmosphereSettings planetary fields appended");
    const std::string widget =
        readText("src/ui/widgets/weather/components/AtmosphereWidget.cpp");
    check(contains(widget, "Planetary Atmosphere") &&
              contains(widget, "Planet Radius") &&
              contains(widget, "Aerosol Density") &&
              contains(widget, "Visibility") &&
              contains(widget, "Cloud Attenuation"),
          "AtmosphereWidget planetary controls present");
    const std::string skyCpp =
        readText("src/render/passes/sky/SkyRenderer.cpp");
    check(contains(skyCpp, "s.planetRadiusKm") &&
              contains(skyCpp, "s.atmosphereThicknessKm") &&
              contains(skyCpp, "s.aerosolDensity"),
          "LUT bake signature invalidates on planet parameters");
    const std::string env =
        readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 16"),
          "SceneEnvironment format 14");
    const std::string dbg =
        readText("src/render/gpu/includes/debug/DebugMode.hpp");
    check(contains(dbg, "AtmospherePlanetBoundary") &&
              contains(dbg, "AtmospherePlanetSpaceBlend"),
          "planet debug modes registered");
}
} // namespace

int main() {
    testModesAndDefaults();
    testGeometryReference();
    testConfigurableLut();
    testContracts();
    std::printf("planetary_atmosphere_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
