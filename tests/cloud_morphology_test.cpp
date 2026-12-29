// CPU/static contract test for the Phase 1 cloud morphology upgrade.
// Covers profile parsing/defaults, sanitisation, CloudSettings defaults,
// SkyUniform packing/layout, shader source contracts and CPU reference checks
// of the conservative ellipsoid bound, cloud-local smooth union and inward-only
// erosion support contract (no GPU required).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#include "src/render/gpu/ubo/SkyUniform.hpp"
#include "src/world/weather/CloudMorphologyProfile.hpp"
#include "src/world/weather/CloudMorphologySettings.hpp"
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

bool nearf(double a, double b, double eps = 1.0e-9) {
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

double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double length(Vec3 a) { return std::sqrt(dot(a, a)); }

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

// CPU mirror of shaders/includes/weather/Clouds.glsl:cloudEllipsoidBound.
double ellipsoidBound(Vec3 p, Vec3 center, Vec3 radii) {
    const double rmin = std::min(radii.x, std::min(radii.y, radii.z));
    Vec3 q = sub(p, center);
    Vec3 s{q.x / radii.x, q.y / radii.y, q.z / radii.z};
    return (length(s) - 1.0) * rmin;
}

double smoothstep(double e0, double e1, double x) {
    double t = std::clamp((x - e0) / (e1 - e0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// CPU mirror of the cloud-local polynomial smooth union (world-metre k).
double cloudSmoothUnion(double a, double b, double k) {
    if (k <= 1.0e-4) return std::min(a, b);
    double h = std::clamp(0.5 + 0.5 * (b - a) / k, 0.0, 1.0);
    return (b * (1.0 - h) + a * h) - k * h * (1.0 - h);
}

void testProfilesAndDefaults() {
    using namespace std::string_literals;
    check(kCloudMorphologyProfileCount == 6,
          "six morphology profiles registered");
    check(std::string(kCloudMorphologyProfileNames[0]) == "Cumulus",
          "cumulus display name");
    check(std::string(kCloudMorphologyProfileNames[1]) == "Towering Cumulus",
          "towering cumulus display name");
    check(std::string(kCloudMorphologyProfileNames[2]) == "Cumulonimbus",
          "cumulonimbus display name");
    check(std::string(cloudMorphologyProfileSlug(
              CloudMorphologyProfile::ToweringCumulus)) == "towering-cumulus",
          "towering cumulus slug");

    CloudMorphologyProfile p = CloudMorphologyProfile::Stratus;
    check(cloudMorphologyProfileFromString("cumulus", p) &&
              p == CloudMorphologyProfile::Cumulus,
          "parse cumulus");
    check(cloudMorphologyProfileFromString("Towering_Cumulus", p) &&
              p == CloudMorphologyProfile::ToweringCumulus,
          "parse case/separator-insensitive towering cumulus");
    check(cloudMorphologyProfileFromString("Cb", p) &&
              p == CloudMorphologyProfile::Cumulonimbus,
          "parse cb alias");
    check(cloudMorphologyProfileFromString("3", p) &&
              p == CloudMorphologyProfile::Stratocumulus,
          "parse numeric profile id");
    check(cloudMorphologyProfileFromString("cirrus", p) &&
              p == CloudMorphologyProfile::Cirrus,
          "parse cirrus");
    check(!cloudMorphologyProfileFromString("cumulonimbus-max", p),
          "unknown profile rejected");

    const CloudMorphologySettings cumulus =
        CloudMorphologySettings::forProfile(CloudMorphologyProfile::Cumulus);
    const CloudMorphologySettings cb =
        CloudMorphologySettings::forProfile(CloudMorphologyProfile::Cumulonimbus);
    const CloudMorphologySettings tower =
        CloudMorphologySettings::forProfile(
            CloudMorphologyProfile::ToweringCumulus);
    check(cumulus.profile == CloudMorphologyProfile::Cumulus,
          "cumulus defaults profile");
    check(cb.profile == CloudMorphologyProfile::Cumulonimbus,
          "cumulonimbus defaults profile");
    check(cb.anvilDevelopment > 0.5f && cumulus.anvilDevelopment == 0.0f,
          "cumulonimbus defaults anvil on; cumulus off");
    check(cb.verticalDevelopment > cumulus.verticalDevelopment &&
              tower.verticalDevelopment > cumulus.verticalDevelopment,
          "convective profiles default taller than cumulus");
    check(cb.structuralComplexity >= tower.structuralComplexity &&
              tower.structuralComplexity > cumulus.structuralComplexity,
          "convective complexity ordering");
    for (int i = 0; i < kCloudMorphologyProfileCount; ++i) {
        CloudMorphologySettings s = CloudMorphologySettings::forProfile(
            static_cast<CloudMorphologyProfile>(i));
        check(s.profile == static_cast<CloudMorphologyProfile>(i),
              "defaults profile identity");
        check(s.formationScale >= 0.35f && s.formationScale <= 2.0f,
              "default formation scale in range");
        check(s.verticalDevelopment >= 0.0f && s.verticalDevelopment <= 1.5f,
              "default vertical development in range");
        check(s.lobeScale >= 0.4f && s.lobeScale <= 1.8f,
              "default lobe scale in range");
        check(s.structuralComplexity >= 0.0f && s.structuralComplexity <= 1.0f,
              "default complexity in range");
        check(s.anvilDevelopment >= 0.0f && s.anvilDevelopment <= 1.0f,
              "default anvil in range");
        check(s.edgeErosion >= 0.0f && s.edgeErosion <= 1.0f,
              "default erosion in range");
        check(s.internalDensityVariation >= 0.0f &&
                  s.internalDensityVariation <= 1.0f,
              "default internal variation in range");
    }

    CloudMorphologySettings bad;
    bad.profile = static_cast<CloudMorphologyProfile>(99);
    bad.formationScale = 99.0f;
    bad.verticalDevelopment = -4.0f;
    bad.lobeScale = 0.0f;
    bad.structuralComplexity = 5.0f;
    bad.anvilDevelopment = -1.0f;
    bad.edgeErosion = 2.0f;
    bad.internalDensityVariation = 9.0f;
    bad.sanitize();
    check(bad.profile == CloudMorphologyProfile::Cumulus,
          "invalid profile sanitises to cumulus");
    check(nearf(bad.formationScale, 2.0, 1e-6), "formation scale clamp");
    check(nearf(bad.verticalDevelopment, 0.0, 1e-6), "vertical clamp");
    check(nearf(bad.lobeScale, 0.4, 1e-6), "lobe scale clamp");
    check(nearf(bad.structuralComplexity, 1.0, 1e-6), "complexity clamp");
    check(nearf(bad.anvilDevelopment, 0.0, 1e-6), "anvil clamp");
    check(nearf(bad.edgeErosion, 1.0, 1e-6), "erosion clamp");
    check(nearf(bad.internalDensityVariation, 1.0, 1e-6),
          "internal variation clamp");
}

void testCloudSettingsAndUniform() {
    static_assert(std::is_trivially_copyable_v<CloudSettings>,
                  "CloudSettings must stay trivially copyable");
    static_assert(std::is_trivially_copyable_v<CloudMorphologySettings>,
                  "CloudMorphologySettings must stay trivially copyable");
    CloudSettings s;
    check(s.lowMorphology.profile == CloudMorphologyProfile::Cumulus,
          "default low tier is cumulus");
    check(s.midMorphology.profile == CloudMorphologyProfile::Stratocumulus,
          "default mid tier is stratocumulus");
    check(s.highMorphology.profile == CloudMorphologyProfile::Cirrus,
          "default high tier is cirrus");
    check(s.lowMorphology.anvilDevelopment == 0.0f,
          "default low anvil off");
    // New blocks are appended after the legacy fields: old prefixes still
    // align at the start of the struct.
    const size_t legacyEnd = offsetof(CloudSettings, lowMorphology);
    check(legacyEnd > 0 && legacyEnd < sizeof(CloudSettings),
          "morphology blocks appended after legacy fields");
    check(sizeof(CloudSettings) >= legacyEnd +
              sizeof(CloudMorphologySettings) * 3,
          "three morphology blocks present");

    check(sizeof(SkyUniform) >= 1376, "SkyUniform morphology tail present");
    check(offsetof(SkyUniform, lowMorphology) == 1280,
          "lowMorphology offset");
    check(offsetof(SkyUniform, lowMorphologyDetail) == 1296,
          "lowMorphologyDetail offset");
    check(offsetof(SkyUniform, midMorphology) == 1312, "midMorphology offset");
    check(offsetof(SkyUniform, midMorphologyDetail) == 1328,
          "midMorphologyDetail offset");
    check(offsetof(SkyUniform, highMorphology) == 1344,
          "highMorphology offset");
    check(offsetof(SkyUniform, highMorphologyDetail) == 1360,
          "highMorphologyDetail offset");
    SkyUniform u;
    check(offsetof(SkyUniform, precipitationParams) == 1264,
          "legacy precipitation offset unchanged");
    (void)u;
}

void testConservativeMath() {
    // Ellipsoid bound: 1/min(r)-Lipschitz and <= distance to sampled surface.
    const Vec3 radii{600.0, 120.0, 420.0};
    const Vec3 center{100.0, 2200.0, -300.0};
    double worstLipschitzRatio = 0.0;
    const int N = 16;
    std::vector<Vec3> pts;
    pts.reserve(N * N * N);
    for (int i = 0; i < N; ++i) {
        for (int j = 0; j < N; ++j) {
            for (int k = 0; k < N; ++k) {
                pts.push_back({
                    center.x + (i - N / 2.0) * 140.0,
                    center.y + (j - N / 2.0) * 80.0,
                    center.z + (k - N / 2.0) * 120.0});
            }
        }
    }
    // Parametric surface samples for a reference upper bound on distance.
    std::vector<Vec3> surface;
    for (int a = 0; a < 24; ++a) {
        for (int b = 0; b < 24; ++b) {
            double theta = 3.141592653589793 * a / 23.0;
            double phi = 6.283185307179586 * b / 24.0;
            surface.push_back({
                center.x + radii.x * std::sin(theta) * std::cos(phi),
                center.y + radii.y * std::cos(theta),
                center.z + radii.z * std::sin(theta) * std::sin(phi)});
        }
    }
    for (size_t i = 0; i < pts.size(); i += 13) {
        const double bound = ellipsoidBound(pts[i], center, radii);
        double trueDist = 1e30;
        for (const Vec3& s : surface) {
            trueDist = std::min(trueDist, length(sub(pts[i], s)));
        }
        // Sampled surface points make trueDist an upper bound of the true
        // surface distance; the bound must not exceed it by more than the
        // sampling error (> convex ellipsoid interior bound is negative).
        if (bound > 0.0) {
            check(bound <= trueDist + 25.0,
                  "ellipsoid bound does not overestimate distance");
        }
        for (size_t j = i + 1; j < std::min(pts.size(), i + 40); j += 7) {
            const double gi = ellipsoidBound(pts[i], center, radii);
            const double gj = ellipsoidBound(pts[j], center, radii);
            // d = (length(q/r)-1)*rmin is 1-Lipschitz.
            const double lhs = std::fabs(gi - gj);
            const double rhs = length(sub(pts[i], pts[j])) + 1e-6;
            worstLipschitzRatio = std::max(worstLipschitzRatio, lhs / rhs);
            check(lhs <= rhs + 1e-5,
                  "ellipsoid bound respects 1-Lipschitz property");
        }
    }
    check(worstLipschitzRatio <= 1.00001,
          "measured Lipschitz ratio <= 1");

    // Cloud-local smooth union: conservative (<= min), exact outside blend,
    // and large world-metre blend widths are not clamped to 2 m.
    check(nearf(cloudSmoothUnion(10.0, 20.0, 4.0), 10.0, 1e-9),
          "smooth union exact beyond k");
    check(cloudSmoothUnion(10.0, 10.0, 100.0) < 10.0,
          "smooth union blends at large k (not clamped to 2)");
    check(nearf(cloudSmoothUnion(10.0, 10.0, 100.0), 10.0 - 25.0, 1e-9),
          "smooth union max subtraction k/4");
    for (double a = -200.0; a <= 200.0; a += 23.0) {
        for (double b = -200.0; b <= 200.0; b += 31.0) {
            for (double k : {0.0, 2.0, 20.0, 120.0}) {
                double s = cloudSmoothUnion(a, b, k);
                check(s <= std::min(a, b) + 1e-9,
                      "smooth union is conservative (<= min)");
                check(s >= std::min(a, b) - k * 0.25 - 1e-9,
                      "smooth union bounded below by min - k/4");
            }
        }
    }

    // Inward-only edge erosion support contract: for sdf >= 0 the edge mask
    // must be exactly zero for any fine-noise value.
    for (double sdf = 0.0; sdf <= 50.0; sdf += 1.7) {
        for (double fine = 0.0; fine <= 1.0; fine += 0.11) {
            const double w = 24.0;
            const double erosion = 0.8;
            const double carve =
                std::min(fine - 0.5, 0.0) * 2.0 * w * erosion;
            const double edge = smoothstep(0.0, w, -sdf + carve);
            check(edge == 0.0, "edge erosion is inward-only for sdf >= 0");
        }
    }
}

void testShaderContracts() {
    const std::string clouds =
        readText("shaders/includes/weather/Clouds.glsl");
    check(!clouds.empty(), "Clouds.glsl readable");
    check(contains(clouds, "cloudSmoothUnion"),
          "cloud-local smooth union present");
    check(contains(clouds, "cloudEllipsoidBound"),
          "conservative ellipsoid bound present");
    check(contains(clouds, "min(fine - 0.5, 0.0)"),
          "inward-only fine edge erosion present");
    check(contains(clouds, "if (sdfW >= 0.0) return 0.0;"),
          "density hard-gated inside SDF envelope");
    check(contains(clouds, "if (sdfW > 0.0)"),
          "empty-space skip present");
    check(contains(clouds, "float skip = min(sdfW * 0.9 + 1e-3, t1 - t);"),
          "conservative skip uses distance only");
    check(!contains(clouds, "max(sdfW * 0.9, dtSmall)"),
          "old forced-minimum skip removed");
    check(contains(clouds, "CLOUD_PROFILE_CUMULONIMBUS") &&
              contains(clouds, "anvil"),
          "cumulonimbus anvil morphology present");
    check(contains(clouds, "cloudCellCluster") &&
              contains(clouds, "cloudTierMorphology"),
          "hierarchical cell cluster + uniform morphology params present");
    check(contains(clouds, "mode == 11") && contains(clouds, "mode == 15"),
          "new morphology debug modes implemented");
    const std::string ubo = readText("shaders/ubo/SkyUniform.glsl");
    check(contains(ubo, "lowMorphology") &&
              contains(ubo, "lowMorphologyDetail") &&
              contains(ubo, "midMorphology") &&
              contains(ubo, "highMorphologyDetail"),
          "SkyUniform GLSL morphology fields present");
    const std::string skyFrag =
        readText("shaders/renderer/sky/SkyRenderer.frag");
    check(contains(skyFrag, "DEBUG_MODE_CLOUD_MORPH_COMPONENTS"),
          "sky pass dispatches morphology debug modes");
    const std::string widget =
        readText("src/ui/widgets/weather/components/CloudWidget.cpp");
    check(contains(widget, "drawMorphology") &&
              contains(widget, "SliderFloatField") &&
              contains(widget, "Reset Profile Defaults"),
          "CloudWidget morphology controls present");
    const std::string env =
        readText("src/world/scenes/SceneEnvironment.cpp");
    check(contains(env, "kSceneEnvironmentSaveVersion = 14") &&
              contains(env, "T loaded = value;"),
          "SceneEnvironment current version + default-preserving compat reader");
}
} // namespace

int main() {
    testProfilesAndDefaults();
    testCloudSettingsAndUniform();
    testConservativeMath();
    testShaderContracts();
    std::printf("cloud_morphology_test: %d checks, %d failures\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
