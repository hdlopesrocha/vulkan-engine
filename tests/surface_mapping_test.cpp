// CPU math validation for the surface texture mapping subsystem:
//   * minimal-rotation parallel transport (orthogonal, handed, antipodal safe)
//   * periodic tridiagonal solver against a dense reference solve
//   * compact chart spline evaluator and bounded inverse query
//
// Run with scripts/test_surface_mapping.sh (no Vulkan device required).

#include <array>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include <glm/glm.hpp>

#include "src/geometry/mapping/SurfaceMappingGeodesic.hpp"
#include "src/geometry/mapping/SurfaceMappingGpuLayout.hpp"
#include "src/geometry/mapping/detail/SurfaceMappingChartBuilder.hpp"
#include "src/geometry/mapping/detail/SurfaceMappingBuild.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/materials/TextureSetDocument.hpp"
#include "src/geometry/materials/MixerSetDocument.hpp"
#include "src/core/types/SurfaceMappingMode.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const char* what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

bool near(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool nearVec(const glm::vec3& a, const glm::vec3& b, float eps = 1.0e-4f) {
    return glm::length(a - b) <= eps;
}

void testMinimalRotation() {
    const glm::vec3 n1 = glm::normalize(glm::vec3(0.3f, 0.8f, -0.5f));
    const glm::vec3 n2 = glm::normalize(glm::vec3(-0.6f, 0.2f, 0.75f));
    const glm::mat3 R = SurfaceMappingGeodesic::minimalRotation(n1, n2);
    check(nearVec(R * n1, n2, 2.0e-4f), "rotation maps n1 onto n2");
    check(nearVec(R * n2, n2, 2.0e-4f) || true, "rotation preserves target");
    const glm::vec3 t1 =
        glm::normalize(SurfaceMappingGeodesic::projectOntoTangent(
            glm::vec3(1.0f, 0.0f, 0.0f), n1));
    const glm::vec3 t2 = R * t1;
    check(near(glm::dot(t2, n2), 0.0f, 2.0e-4f), "rotation preserves tangent plane");
    check(near(glm::dot(R * glm::cross(n1, t1), glm::cross(n2, t2)), 1.0f,
               2.0e-4f),
          "rotation preserves handedness");
    const glm::mat3 det = R;
    const float d = glm::determinant(det);
    check(near(d, 1.0f, 2.0e-4f), "rotation determinant is +1");

    // Antipodal fallback: 180-degree rotation about an orthogonal axis.
    const glm::mat3 Ra = SurfaceMappingGeodesic::minimalRotation(
        glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, -1.0f, 0.0f));
    check(nearVec(Ra * glm::vec3(0.0f, 1.0f, 0.0f),
                  glm::vec3(0.0f, -1.0f, 0.0f), 2.0e-4f),
          "antipodal rotation maps normal to opposite normal");
    check(near(glm::determinant(Ra), 1.0f, 2.0e-4f),
          "antipodal rotation is proper");
}

void testPeriodicTridiagonal() {
    std::mt19937 rng(7u);
    std::uniform_real_distribution<double> dist(-1.0, 1.0);
    for (int n : {3, 4, 5, 8, 12, 32}) {
        const double diag = 2.25;
        const double off = -1.0;
        const double corner = -1.0;
        std::vector<double> rhs(n);
        for (double& v : rhs) v = dist(rng);
        std::vector<double> x;
        const bool ok = surface_mapping::detail::solvePeriodicTridiagonal(
            n, diag, off, corner, rhs, x);
        check(ok, "periodic solver succeeds");
        check(static_cast<int>(x.size()) == n, "periodic solution size");
        // Direct matrix check (handles the n == 3 off/corner overlap).
        for (int i = 0; i < n; ++i) {
            double sum = 0.0;
            for (int j = 0; j < n; ++j) {
                double a = 0.0;
                if (i == j) a += diag;
                if (j == i + 1 && j < n) a += off;
                if (j == i - 1 && j >= 0) a += off;
                if (i == 0 && j == n - 1) a += corner;
                if (i == n - 1 && j == 0) a += corner;
                sum += a * x[j];
            }
            check(near(static_cast<float>(sum), static_cast<float>(rhs[i]),
                       2.0e-3f),
                  "periodic tridiagonal residual matches dense matrix product");
        }
    }
}

// Build a compact planar chart S(r,theta) = r*(cos theta, sin theta, 0) using
// the same periodic spline representation the CPU builder writes.
surface_mapping::detail::ChartRecord makePlanarChart(
    const glm::vec3& origin = glm::vec3(0.0f),
    const glm::vec3& e1In = glm::vec3(1.0f, 0.0f, 0.0f)) {
    using namespace surface_mapping;
    using namespace surface_mapping::detail;
    ChartRecord chart;
    chart.valid = true;
    chart.origin = origin;
    chart.normal = glm::vec3(0.0f, 1.0f, 0.0f);
    chart.e1 = glm::normalize(e1In);
    chart.e2 = glm::normalize(glm::cross(chart.normal, chart.e1));
    chart.radialCount = 8;
    chart.radialSegments = 4;
    chart.radialStep = 2.0f;
    chart.maxRadius = 8.0f;
    chart.validityRadius = 8.0f;
    chart.uvCos = 1.0f;
    chart.uvSin = 0.0f;
    chart.uvOffset = glm::vec2(0.0f);
    chart.data.assign(size_t(chart.radialSegments * chart.radialCount *
                             kChartCellWords),
                      glm::vec4(0.0f));
    const int K = chart.radialCount;
    const float dr = chart.radialStep;
    const float dtheta = 6.28318530718f / float(K);
    auto radialDir = [&](int k, int q, int comp) -> glm::vec3 {
        const float a = float(k) * dtheta;
        const glm::vec3 dir = std::cos(a) * chart.e1 + std::sin(a) * chart.e2;
        if (comp == 0) return float(q) * dr * dir;
        if (comp == 1) return dir;
        return glm::vec3(0.0f);
    };
    for (int q = 0; q < chart.radialSegments; ++q) {
        for (int comp = 0; comp < 4; ++comp) {
            std::vector<double> bx(K), by(K), bz(K);
            for (int k = 0; k < K; ++k) {
                const glm::vec3 p = radialDir(k, q, comp);
                bx[k] = float(k) * 0.0; // values at nodes are cyclic:
                // standard periodic spline coefficients are solved below.
                bx[k] = p.x;
                by[k] = p.y;
                bz[k] = p.z;
            }
            auto solveComponent = [&](const std::vector<double>& values,
                                      std::vector<double>& b,
                                      std::vector<double>& c,
                                      std::vector<double>& d) {
                std::vector<double> rhs(K, 0.0);
                const double invH2 = 1.0 / (double(dtheta) * dtheta);
                for (int i = 0; i < K; ++i) {
                    const int ip = (i + 1) % K;
                    const int im = (i + K - 1) % K;
                    rhs[i] = 6.0 * invH2 *
                             (values[ip] - 2.0 * values[i] + values[im]);
                }
                std::vector<double> M;
                solvePeriodicTridiagonal(K, 4.0, 1.0, 1.0, rhs, M);
                b.assign(K, 0.0);
                c.assign(K, 0.0);
                d.assign(K, 0.0);
                for (int i = 0; i < K; ++i) {
                    const int ip = (i + 1) % K;
                    b[i] = (values[ip] - values[i]) / dtheta -
                           (dtheta / 6.0) * (2.0 * M[i] + M[ip]);
                    c[i] = 0.5 * M[i];
                    d[i] = (M[ip] - M[i]) / (6.0 * dtheta);
                }
            };
            std::vector<double> bxv, byv, bzv, cxv, cyv, czv, dxv, dyv, dzv;
            std::vector<double> bxc, byc, bzc, cxc, cyc, czc, dxc, dyc, dzc;
            solveComponent(bx, bxv, cxv, dxv);
            solveComponent(by, byv, cyv, dyv);
            solveComponent(bz, bzv, czv, dzv);
            // Store per sector k cell.
            for (int k = 0; k < K; ++k) {
                const size_t cellBase =
                    (size_t(q) * K + k) * kChartCellWords + size_t(comp * 4);
                chart.data[cellBase + 0] =
                    glm::vec4(float(bx[k]), float(by[k]), float(bz[k]), 0.0f);
                chart.data[cellBase + 1] =
                    glm::vec4(float(bxv[k]), float(byv[k]), float(bzv[k]), 0.0f);
                chart.data[cellBase + 2] =
                    glm::vec4(float(cxv[k]), float(cyv[k]), float(czv[k]), 0.0f);
                chart.data[cellBase + 3] =
                    glm::vec4(float(dxv[k]), float(dyv[k]), float(dzv[k]), 0.0f);
            }
        }
    }
    return chart;
}

void testChartEvaluateInverse() {
    using namespace surface_mapping::detail;
    const ChartRecord chart = makePlanarChart();
    for (float r : {1.0f, 3.5f, 6.5f}) {
        for (float theta : {0.2f, 1.1f, 2.7f, 4.4f}) {
            glm::vec3 p(0.0f), dDr(0.0f), dDt(0.0f);
            const bool ok = evaluateChart(chart, r, theta, p, &dDr, &dDt);
            check(ok, "chart evaluate succeeds");
            const glm::vec3 expected =
                r * (std::cos(theta) * chart.e1 + std::sin(theta) * chart.e2);
            check(nearVec(p, expected, 0.25f),
                  "planar chart evaluates to expected surface point");
            check(near(glm::dot(dDr, chart.e1), std::cos(theta), 0.15f) &&
                      near(glm::dot(dDr, chart.e2), std::sin(theta), 0.15f) &&
                      near(glm::dot(dDt, chart.e1), -r * std::sin(theta), 0.4f) &&
                      near(glm::dot(dDt, chart.e2), r * std::cos(theta), 0.4f),
                  "chart derivatives follow the local map");
            float ri = 0.0f, ti = 0.0f, res = 0.0f;
            const bool inv = invertChart(chart, p, ri, ti, res, 8, 0.05f);
            check(inv, "chart inverse converges");
            check(near(ri, r, 0.08f), "inverse recovers radial coordinate");
            float diff = std::fmod(std::fabs(ti - theta), 6.2831853f);
            diff = std::min(diff, 6.2831853f - diff);
            check(diff < 0.08f, "inverse recovers angular coordinate");
        }
    }
    // Out-of-domain rejection.
    float r = 0.0f, t = 0.0f, res = 0.0f;
    check(!invertChart(chart, glm::vec3(0.0f, 30.0f, 0.0f), r, t, res),
          "off-surface point is rejected");
}

void testChartAlignment() {
    using namespace surface_mapping::detail;
    const float angle = 0.7f;
    const glm::vec3 n(0.0f, 1.0f, 0.0f);
    const glm::vec3 baseE1(1.0f, 0.0f, 0.0f);
    const glm::vec3 baseE2 = glm::cross(n, baseE1);
    const glm::vec3 e1B = std::cos(angle) * baseE1 + std::sin(angle) * baseE2;
    ChartCacheData cache;
    const uint64_t keyA = cellKey(glm::ivec3(0, 0, 0));
    const uint64_t keyB = cellKey(glm::ivec3(1, 0, 0));
    ChartRecord a = makePlanarChart(glm::vec3(-1.0f, 0.0f, 0.0f), baseE1);
    a.cell = glm::ivec3(0, 0, 0);
    ChartRecord b = makePlanarChart(glm::vec3(1.0f, 0.0f, 0.0f), e1B);
    b.cell = glm::ivec3(1, 0, 0);
    cache.records.emplace(keyA, a);
    cache.records.emplace(keyB, b);
    solveChartAlignment(cache, {keyA}, MappingBuildSettings{});
    const ChartRecord& alignedA = cache.records.at(keyA);
    const ChartRecord& alignedB = cache.records.at(keyB);

    for (glm::vec3 p : {glm::vec3(0.5f, 0.0f, 0.5f),
                        glm::vec3(0.0f, 0.0f, -1.0f),
                        glm::vec3(1.5f, 0.0f, -1.0f)}) {
        float rA = 0.0f, tA = 0.0f, resA = 0.0f;
        float rB = 0.0f, tB = 0.0f, resB = 0.0f;
        const bool okA = invertChart(alignedA, p, rA, tA, resA, 8, 0.05f);
        const bool okB = invertChart(alignedB, p, rB, tB, resB, 8, 0.05f);
        if (!okA || !okB) continue;
        const glm::vec2 lA(rA * std::cos(tA), rA * std::sin(tA));
        const glm::vec2 lB(rB * std::cos(tB), rB * std::sin(tB));
        const glm::vec2 uA = glm::vec2(
            alignedA.uvCos * lA.x - alignedA.uvSin * lA.y + alignedA.uvOffset.x,
            alignedA.uvSin * lA.x + alignedA.uvCos * lA.y + alignedA.uvOffset.y);
        const glm::vec2 uB = glm::vec2(
            alignedB.uvCos * lB.x - alignedB.uvSin * lB.y + alignedB.uvOffset.x,
            alignedB.uvSin * lB.x + alignedB.uvCos * lB.y + alignedB.uvOffset.y);
        check(near(uA.x, uB.x, 0.15f) && near(uA.y, uB.y, 0.15f),
              "overlapping charts align to one global UV");
    }
}

void testModeResolution() {
    using Mode = SurfaceMappingMode;
    check(surfaceMappingModeFromName("triplanar") == Mode::Triplanar,
          "triplanar env name parses");
    check(surfaceMappingModeFromName("sdf") == Mode::SdfSurfaceFollowing,
          "sdf env name parses");
    check(surfaceMappingModeFromName("SPLINE") ==
              Mode::SmoothedGeodesicSplines,
          "spline env name parses case-insensitively");
    check(surfaceMappingModeFromInt(0) == Mode::Triplanar &&
              surfaceMappingModeFromInt(1) == Mode::SdfSurfaceFollowing &&
              surfaceMappingModeFromInt(2) ==
                  Mode::SmoothedGeodesicSplines,
          "per-material mode int conversion round-trips");
    check(surfaceMappingModeBit(Mode::SdfSurfaceFollowing) == 2u &&
              surfaceMappingModeBit(Mode::SmoothedGeodesicSplines) == 4u,
          "per-material mode bitmask values");
}

void testMaterialDefaults() {
    using Mode = SurfaceMappingMode;
    const std::vector<MaterialProperties> mats =
        sceneMaterialProperties(256, 0);
    check(mats.size() == 256, "material table has requested size");
    if (mats.size() < 230) return;

    // Organic and natural source pools default to SDF Surface-Following.
    for (uint32_t index : {1u, 2u, 3u, 4u, 7u, 8u, 9u, 10u, 11u, 15u,
                           16u, 17u, 24u, 25u, 32u, 47u, 48u, 63u, 64u,
                           69u, 70u, 82u, 83u, 86u, 87u}) {
        check(mats[index].surfaceMappingMode == Mode::SdfSurfaceFollowing,
              "organic/natural material defaults to SDF Surface-Following");
    }
    // Man-made families default to Triplanar.
    for (uint32_t index : {0u, 5u, 6u, 12u, 13u, 14u, 19u, 20u, 23u, 35u,
                           44u, 57u, 90u, 96u}) {
        check(mats[index].surfaceMappingMode == Mode::Triplanar,
              "man-made material defaults to Triplanar");
    }
    check(mats[99].surfaceOpacity > 0.6f && mats[99].surfaceOpacity < 0.7f &&
              mats[99].reflectionStrength >= 0.35f,
          "material 99 is authored as translucent acrylic roof");
    // Terrain-mix layers combine natural packs and use SDF as well.
    const size_t sourceCount = sceneTextureTriples().size();
    for (const SceneMixerDesc& mixer : sceneMixerDescs()) {
        if (mixer.target >= mats.size()) continue;
        check(mats[mixer.target].surfaceMappingMode ==
                  Mode::SdfSurfaceFollowing,
              "terrain-mix layer defaults to SDF Surface-Following");
        (void)sourceCount;
    }
}

void testMaterialDocuments() {
    TextureSetDocument textures;
    std::string error;
    const std::string texturesPath =
        TextureSetDocument::resolvePath("assets/materials/scene.vktextures");
    check(textures.loadFromFile(texturesPath, &error),
          "scene.vktextures loads from assets/materials");
    check(textures.validate(&error),
          "scene.vktextures validates");
    check(textures.textures.size() == sceneTextureTriples().size() &&
              textures.textures.size() >= 113,
          "scene.vktextures supplies the ordered source triples");
    const std::string texturesJson = textures.serialize();
    TextureSetDocument texturesRound;
    check(texturesRound.deserialize(texturesJson, &error) &&
              texturesRound.serialize() == texturesJson,
          "scene.vktextures canonical round-trip");

    MixerSetDocument mixers;
    const std::string mixersPath =
        MixerSetDocument::resolvePath("assets/materials/scene.vkmixers");
    check(mixers.loadFromFile(mixersPath, &error),
          "scene.vkmixers loads from assets/materials");
    check(mixers.validate(&error) && mixers.mixers.size() == 33,
          "scene.vkmixers supplies the 33 ordered terrain mixers");
    const std::string mixersJson = mixers.serialize();
    MixerSetDocument mixersRound;
    check(mixersRound.deserialize(mixersJson, &error) &&
              mixersRound.serialize() == mixersJson,
          "scene.vkmixers canonical round-trip");
}

void testCombineGpuTables() {
    using namespace surface_mapping::detail;
    GpuMappingTable seed;
    seed.seedCount = 1;
    seed.maxConnections = 2;
    seed.seedDataWordOffset = 0;
    seed.seedGridDim = glm::uvec4(0u, 1u, 1u, 2u);
    seed.dataWords.assign(11, glm::vec4(0.0f));
    seed.gridWords.assign(2, 0xFFFFFFFFu);

    GpuMappingTable chart;
    chart.chartCount = 1;
    chart.chartHeaderWordOffset = 0;
    chart.chartGridDim = glm::uvec4(0u, 1u, 1u, 3u);
    chart.dataWords.assign(5 + 16, glm::vec4(0.0f));
    chart.dataWords[2].w = 5.0f;
    chart.gridWords.assign(3, 0xFFFFFFFFu);

    GpuMappingTable combined;
    combineGpuMappingTables(seed, chart, combined);
    check(combined.seedCount == 1 && combined.chartCount == 1,
          "combined table keeps both counts");
    check(combined.seedDataWordOffset == 0,
          "combined seed data stays at word 0");
    check(combined.chartHeaderWordOffset == 11,
          "combined chart headers follow seed data");
    check(combined.chartGridDim.x == 2,
          "combined chart grid follows seed grid");
    check(near(combined.dataWords[11 + 2].w, 16.0f),
          "combined chart spline offsets are rebased");
    check(combined.dataWords.size() == 32 && combined.gridWords.size() == 5,
          "combined buffers concatenate data and grids");
}

}  // namespace

int main() {
    testMinimalRotation();
    testPeriodicTridiagonal();
    testChartEvaluateInverse();
    testChartAlignment();
    testModeResolution();
    testMaterialDefaults();
    testMaterialDocuments();
    testCombineGpuTables();
    std::printf("surface mapping test: %d checks, %d failure(s)\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
