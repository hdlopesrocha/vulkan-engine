// Standalone CPU tests for the OpenWorldSurface fBM SDF terrain field.
//
// Build/run: scripts/test_open_world_sdf.sh

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include <glm/glm.hpp>

#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/ContainmentType.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/core/SDF.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"

namespace {

int failures = 0;
int checks = 0;

void check(bool condition, const char* what) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void near(float a, float b, float tolerance, const char* what) {
    ++checks;
    if (!(std::fabs(a - b) <= tolerance)) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s (%.6g vs %.6g, tol %.6g)\n",
                     what, a, b, tolerance);
    }
}

std::uint32_t bits(float value) {
    return std::bit_cast<std::uint32_t>(value);
}

} // namespace

int main() {
    const OpenWorldSurface surface;
    const OpenWorldSurface::Parameters defaults = surface.parameters();

    // ── Parameters mirror HeightmapIslandTerrain's HeightMap noise constants ─────
    check(OpenWorldSurface::kMainHeightMapTileSize == 16,
          "constant: kMainHeightMapTileSize == 16");
    check(OpenWorldSurface::kMainHeightMapAmplitude == 2048.0f,
          "constant: kMainHeightMapAmplitude == 2048");
    check(OpenWorldSurface::kMainHeightMapFrequency == 1.0f / (256.0f * 16.0f),
          "constant: kMainHeightMapFrequency == 1/(256*16)");
    check(OpenWorldSurface::kMainHeightMapOffset == -64.0f,
          "constant: kMainHeightMapOffset == -64");
    check(OpenWorldSurface::kMainHeightMapOctaves == 16,
          "constant: kMainHeightMapOctaves == 16");
    check(OpenWorldSurface::kMainHeightMapWeightDecay == 0.5f,
          "constant: kMainHeightMapWeightDecay == 0.5");

    check(defaults.amplitude == 2048.0f, "default: amplitude == 2048");
    check(defaults.frequency == 1.0f / (256.0f * 16.0f),
          "default: frequency == 1/(256*16)");
    check(defaults.offset == -64.0f, "default: offset == -64");
    check(defaults.octaves == 16, "default: octaves == 16");
    check(defaults.gain == 0.5f, "default: gain == 0.5");
    check(defaults.inflation == 0.1f, "default: inflation == 0.1");
    check(defaults.smoothness == 0.3f, "default: smoothness == 0.3");
    check(defaults.baseShape == OpenWorldSurface::BaseShape::CappedCylinder,
          "default: baseShape == CappedCylinder");

    OpenWorldSurface::Parameters custom;
    custom.octaves = 4;
    custom.smoothness = 0.1f;
    const OpenWorldSurface customSurface(custom);
    check(customSurface.parameters().octaves == 4 &&
              customSurface.parameters().smoothness == 0.1f &&
              customSurface.parameters().amplitude == defaults.amplitude &&
              customSurface.parameters().baseShape ==
                  OpenWorldSurface::BaseShape::CappedCylinder,
          "explicit Parameters are stored by the constructor");

    OpenWorldSurface::Parameters sphereParams;
    sphereParams.baseShape = OpenWorldSurface::BaseShape::Sphere;
    const OpenWorldSurface sphereSurface(sphereParams);
    check(sphereSurface.parameters().baseShape ==
              OpenWorldSurface::BaseShape::Sphere,
          "constructor stores explicit BaseShape::Sphere");

    const BoundingBox testBounds(glm::vec3(-4096.0f, -1024.0f, -4096.0f),
                                 glm::vec3(4096.0f, 4096.0f, 4096.0f));
    const OpenWorldSurface boundedSurface(OpenWorldSurface::Parameters{},
                                          testBounds, 16.0f);

    // ── SignedDistanceFunction behaviour ──────────────────────────────────
    check(surface.isInfinite(), "surface is infinite");
    check(surface.check(BoundingCube(glm::vec3(-1.0f), 2.0f)) ==
              ContainmentType::Intersects,
          "check(any cube) is Intersects (small cube)");
    check(surface.check(BoundingCube(glm::vec3(100000.0f), 50000.0f)) ==
              ContainmentType::Intersects,
          "check(any cube) is Intersects (distant cube)");
    check(!surface.isContained(BoundingCube(glm::vec3(-1.0f), 2.0f)),
          "isContained(any cube) is false (small cube)");
    check(!surface.isContained(BoundingCube(glm::vec3(-1000000.0f), 2000000.0f)),
          "isContained(any cube) is false (huge cube)");
    near(glm::length(surface.getCenter() - glm::vec3(0.0f, -64.0f, 0.0f)),
         0.0f, 1.0e-6f, "getCenter() == (0, offset, 0)");

    // ── Basic field semantics ─────────────────────────────────────────────
    check(surface.distance(glm::vec3(0.0f, -5000.0f, 0.0f)) < 0.0f,
          "far below host plane is inside (distance < 0)");
    check(surface.distance(glm::vec3(0.0f, 8000.0f, 0.0f)) > 0.0f,
          "far above octave stack is outside (distance > 0)");

    const glm::vec2 columns[] = {
        glm::vec2(0.0f, 0.0f),
        glm::vec2(1700.0f, 1700.0f),
        glm::vec2(-300.0f, 250.0f),
    };
    constexpr float kScanLow = -64.0f;
    constexpr float kScanHigh = 2048.0f;
    constexpr int kScanSteps = 64;
    bool scannedFinite = true;
    for (const glm::vec2& column : columns) {
        float prevY = kScanLow;
        float prevD = surface.distance(glm::vec3(column.x, prevY, column.y));
        if (!std::isfinite(prevD)) scannedFinite = false;
        bool found = false;
        float rootLow = kScanLow;
        float rootHigh = kScanHigh;
        float rootDLow = prevD;
        for (int step = 1; step <= kScanSteps; ++step) {
            const float y = kScanLow +
                (kScanHigh - kScanLow) * static_cast<float>(step) /
                    static_cast<float>(kScanSteps);
            const float d = surface.distance(glm::vec3(column.x, y, column.y));
            if (!std::isfinite(d)) scannedFinite = false;
            if (!found && ((prevD < 0.0f) != (d < 0.0f))) {
                found = true;
                rootLow = prevY;
                rootHigh = y;
                rootDLow = prevD;
            }
            prevY = y;
            prevD = d;
        }

        char label[128];
        std::snprintf(label, sizeof label,
                      "column (%.0f, %.0f): zero crossing found in [-64, 800]",
                      column.x, column.y);
        check(found, label);

        float a = rootLow;
        float b = rootHigh;
        float da = rootDLow;
        for (int i = 0; i < 64; ++i) {
            const float mid = 0.5f * (a + b);
            const float dm = surface.distance(glm::vec3(column.x, mid, column.y));
            if ((dm < 0.0f) == (da < 0.0f)) {
                a = mid;
                da = dm;
            } else {
                b = mid;
            }
        }
        const float rootD =
            surface.distance(glm::vec3(column.x, 0.5f * (a + b), column.y));
        std::snprintf(label, sizeof label,
                      "column (%.0f, %.0f): bisected root distance is finite",
                      column.x, column.y);
        check(std::isfinite(rootD), label);
        std::snprintf(label, sizeof label,
                      "column (%.0f, %.0f): bisected root is on the surface",
                      column.x, column.y);
        check(std::fabs(rootD) <= 0.1f, label);
    }
    check(scannedFinite, "all scanned column samples are finite");

    // ── fBM SDF construction behaviour ────────────────────────────────────
    const glm::vec3 samplePoint(137.0f, 251.0f, -413.0f);
    const float first = surface.distance(samplePoint);
    const float second = surface.distance(samplePoint);
    const OpenWorldSurface fresh;
    const float third = fresh.distance(samplePoint);
    check(bits(first) == bits(second) && bits(first) == bits(third),
          "default field is deterministic (bit-exact across calls/instances)");
    check(bits(sphereSurface.distance(samplePoint)) ==
              bits(OpenWorldSurface(sphereParams).distance(samplePoint)),
          "sphere field is deterministic across instances");
    const glm::vec3 overhangPocket(0.0f, 297.4f, 0.0f);
    check(sphereSurface.distance(overhangPocket) > 0.0f &&
              surface.distance(overhangPocket) < 0.0f &&
              boundedSurface.distance(overhangPocket) < 0.0f,
          "capped-cylinder fills an overhang air pocket while sphere leaves it open");

    // Capped-cylinder columns are capped and open toward -Y, so a vertical
    // column is solid from the map bottom up to its top surface with no
    // detached overhang/sign-change islands (the flyover failure mode of the
    // sphere lattice). Smoke-check the map-center column at fine y spacing.
    bool wasInside = surface.distance(glm::vec3(0.0f, -1024.0f, 0.0f)) < 0.0f;
    int transitions = 0;
    constexpr int kConnectivitySteps = 1024;
    for (int step = 1; step <= kConnectivitySteps; ++step) {
        const float y = -1024.0f + 3072.0f *
            static_cast<float>(step) /
            static_cast<float>(kConnectivitySteps);
        const bool inside = surface.distance(glm::vec3(0.0f, y, 0.0f)) < 0.0f;
        if (inside != wasInside) ++transitions;
        wasInside = inside;
    }
    check(transitions == 1,
          "capped-cylinder center column is contiguous solid-to-air (no detached layers)");

    // The baked map-bounded column grid is the runtime path. Scan columns on
    // grid nodes, inside grid cells and at the map border: each must be solid
    // from the map bottom to the top and air above, with exactly one sign
    // transition (residual overhang pockets above the fill height show up as
    // extra transitions and render as holes).
    const glm::vec2 heightColumns[] = {
        glm::vec2(0.0f, 0.0f),
        glm::vec2(17.0f, -9.0f),
        glm::vec2(-103.0f, 111.0f),
        glm::vec2(127.0f, 127.0f),
        glm::vec2(-128.0f, -128.0f),
        glm::vec2(3000.0f, -2500.0f),
        glm::vec2(-3500.0f, 2000.0f),
        glm::vec2(4070.0f, 0.0f),
        glm::vec2(0.0f, -4070.0f),
    };
    bool boundedColumnsContiguous = true;
    bool boundedHasAirAbove = true;
    for (const glm::vec2& column : heightColumns) {
        bool wasInside = boundedSurface.distance(
            glm::vec3(column.x, -1024.0f, column.y)) < 0.0f;
        if (!wasInside) boundedColumnsContiguous = false;
        int columnTransitions = 0;
        bool sawAirAbove = false;
        for (int step = 1; step <= 512; ++step) {
            const float y = -1024.0f + 5120.0f *
                static_cast<float>(step) / 512.0f;
            const bool inside =
                boundedSurface.distance(glm::vec3(column.x, y, column.y)) < 0.0f;
            if (inside != wasInside) ++columnTransitions;
            if (!inside && y > 2048.0f) sawAirAbove = true;
            wasInside = inside;
        }
        if (columnTransitions != 1) boundedColumnsContiguous = false;
        if (!sawAirAbove) boundedHasAirAbove = false;
    }
    check(boundedColumnsContiguous,
          "map-bounded capped-cylinder columns are contiguous solid-to-air (no holes)");
    check(boundedHasAirAbove,
          "map-bounded capped-cylinder columns have air above the terrain");

    const float originD = surface.distance(glm::vec3(0.0f));
    const float distantD = surface.distance(glm::vec3(1700.0f, 0.0f, 1700.0f));
    check(std::isfinite(originD) && std::isfinite(distantD) &&
              std::fabs(originD - distantD) > 10.0f,
          "field varies by location (non-flat)");

    // Near-surface point for parameter sensitivity checks.
    const glm::vec3 nearPoint(0.0f, 300.0f, 0.0f);
    const float nearDefault = surface.distance(nearPoint);

    OpenWorldSurface::Parameters params;
    params.octaves = 1;
    const OpenWorldSurface coarse(params);
    check(std::fabs(coarse.distance(nearPoint) - nearDefault) > 1.0f,
          "changing octaves (1 vs 16) changes the near-surface field");

    params = OpenWorldSurface::Parameters{};
    params.inflation = 0.4f;
    const OpenWorldSurface inflated(params);
    check(std::fabs(inflated.distance(nearPoint) - nearDefault) > 1.0f,
          "changing inflation changes the near-surface field");

    params = OpenWorldSurface::Parameters{};
    params.smoothness = 0.6f;
    const OpenWorldSurface smoothed(params);
    check(std::fabs(smoothed.distance(nearPoint) - nearDefault) > 1.0f,
          "changing smoothness changes the near-surface field");

    params = OpenWorldSurface::Parameters{};
    params.gain = 0.0f;
    const OpenWorldSurface zeroGain(params);
    check(std::fabs(zeroGain.distance(nearPoint) - nearDefault) > 1.0f,
          "gain=0 differs from default gain=0.5");

    params = OpenWorldSurface::Parameters{};
    params.frequency = 1.0f / 2048.0f;
    const OpenWorldSurface doubledFrequency(params);
    check(std::fabs(doubledFrequency.distance(nearPoint) - nearDefault) > 1.0f,
          "changing frequency changes the near-surface field");

    params = OpenWorldSurface::Parameters{};
    params.amplitude = 1024.0f;
    const OpenWorldSurface halfAmplitude(params);
    check(std::fabs(halfAmplitude.distance(nearPoint) - nearDefault) > 1.0f,
          "changing amplitude changes the near-surface field");

    params = OpenWorldSurface::Parameters{};
    params.offset = surface.parameters().offset + 500.0f;
    const OpenWorldSurface shifted(params);
    const glm::vec3 basePoint(123.0f, 45.0f, -456.0f);
    const float shiftError = std::fabs(
        shifted.distance(basePoint + glm::vec3(0.0f, 500.0f, 0.0f)) -
        surface.distance(basePoint));
    const float shiftErrorNear = std::fabs(
        shifted.distance(nearPoint + glm::vec3(0.0f, 500.0f, 0.0f)) -
        surface.distance(nearPoint));
    check(shiftError <= 1.0e-3f && shiftErrorNear <= 1.0e-3f,
          "offset shifts the host plane by the same y translation");

    const glm::vec3 lipschitzBases[] = {
        glm::vec3(0.0f, 300.0f, 0.0f),
        glm::vec3(137.0f, 260.0f, -211.0f),
        glm::vec3(-540.0f, 350.0f, 700.0f),
    };
    const glm::vec3 lipschitzDeltas[] = {
        glm::vec3(3.0f, 2.0f, 4.0f),
        glm::vec3(-6.0f, 5.0f, 1.0f),
    };
    bool lipschitzOk = true;
    for (const glm::vec3& base : lipschitzBases) {
        for (const glm::vec3& delta : lipschitzDeltas) {
            const float fa = surface.distance(base);
            const float fb = surface.distance(base + delta);
            const float bound = 2.0f * glm::length(delta) + 0.05f;
            if (!std::isfinite(fa) || !std::isfinite(fb) ||
                std::fabs(fa - fb) > bound) {
                lipschitzOk = false;
            }
        }
    }
    check(lipschitzOk, "near-surface field is locally Lipschitz within bound");

    // ── Composed terrain clip (IntersectedDistanceFunction + box) ─────────
    const Transformation boxModel(glm::vec3(1000.0f, 500.0f, 1000.0f),
                                  glm::vec3(0.0f, 200.0f, 0.0f),
                                  0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction box(boxModel, 0.0f);
    const IntersectedDistanceFunction clipped(surface, box);
    const glm::vec3 clipSamples[] = {
        nearPoint,
        glm::vec3(0.0f, -1000.0f, 0.0f),
        glm::vec3(2000.0f, 300.0f, 0.0f),
        glm::vec3(50.0f, -50.0f, 75.0f),
    };
    bool clipMatches = true;
    for (const glm::vec3& point : clipSamples) {
        const float expected =
            std::max(surface.distance(point), box.distance(point));
        const float actual = clipped.distance(point);
        if (!std::isfinite(actual) ||
            std::fabs(actual - expected) > 1.0e-4f) {
            clipMatches = false;
        }
    }
    check(clipMatches,
          "clipped terrain distance equals max(surface, box)");

    const BoundingCube nearCube(glm::vec3(-10.0f), 20.0f);
    const BoundingCube farCube(glm::vec3(1500.0f, 0.0f, 1500.0f), 1000.0f);
    const BoundingCube hugeCube(glm::vec3(-3000.0f), 6000.0f);
    check(clipped.check(nearCube) == ContainmentType::Intersects &&
              clipped.check(farCube) == ContainmentType::Disjoint &&
              clipped.isContained(hugeCube),
          "clipped terrain check/isContained follow finite box and infinite surface");

    check(!clipped.isInfinite() &&
              glm::length(clipped.getCenter() - box.getCenter()) <= 1.0e-5f,
          "clipped terrain is finite and centered on the clip box");

    // ── Biome-gated flat open fields and ridged erosion-mimic mountains ───
    check(!defaults.flattenOpenFields && !defaults.ridgedMountains,
          "defaults keep legacy OpenWorldSurface field when new post-process disabled");
    {
        OpenWorldSurface::Parameters feature = OpenWorldSurface::Parameters{};
        feature.octaves = 5;
        feature.amplitude = 1024.0f;
        feature.flattenOpenFields = true;
        feature.waterLevel = 0.0f;
        feature.flattenTargetOffset = 0.25f;
        feature.flattenBiomeScale = 1.0f / 650.0f;
        feature.flattenBiomeThreshold = 0.52f;
        feature.flattenBiomeBlend = 0.12f;
        feature.flattenEdgeSoftness = 8.0f;
        feature.ridgedMountains = true;
        feature.ridgeAmplitude = 180.0f;
        feature.ridgeFrequency = 1.0f / 320.0f;
        feature.ridgeOctaves = 3;
        feature.ridgeWarpFrequency = 1.0f / 900.0f;
        feature.ridgeBiomeThreshold = feature.flattenBiomeThreshold;
        feature.ridgeBiomeBlend = feature.flattenBiomeBlend;

        OpenWorldSurface::Parameters rawParams = feature;
        rawParams.flattenOpenFields = false;
        rawParams.ridgedMountains = false;
        const OpenWorldSurface rawSurface(rawParams);

        const BoundingBox featureBounds(glm::vec3(-900.0f, -512.0f, -900.0f),
                                         glm::vec3(900.0f, 2048.0f, 900.0f));
        const OpenWorldSurface featureSurface(feature, featureBounds, 30.0f);

        int flatColumns = 0;
        int ridgeColumns = 0;
        int checkedColumns = 0;
        float minHeight = 1.0e9f;
        float maxHeight = -1.0e9f;
        bool finite = true;
        bool contiguous = true;
        for (int gz = 0; gz <= 60; gz += 5) {
            for (int gx = 0; gx <= 60; gx += 5) {
                const float x = -900.0f + static_cast<float>(gx) * 30.0f;
                const float z = -900.0f + static_cast<float>(gz) * 30.0f;
                const float h = featureSurface.getHeightAt(x, z);
                const float raw = rawSurface.getHeightAt(x, z);
                if (!std::isfinite(h) || !std::isfinite(raw)) finite = false;
                minHeight = std::min(minHeight, h);
                maxHeight = std::max(maxHeight, h);
                ++checkedColumns;
                if (raw > 10.0f && std::fabs(h - feature.flattenTargetOffset) < 0.5f)
                    ++flatColumns;
                if (raw > -20.0f && h - raw > 20.0f) ++ridgeColumns;
                bool inside = featureSurface.distance(glm::vec3(x, -512.0f, z)) < 0.0f;
                int transitions = 0;
                for (int s = 1; s <= 64; ++s) {
                    const float y = -512.0f + 2560.0f * static_cast<float>(s) / 64.0f;
                    const bool next = featureSurface.distance(glm::vec3(x, y, z)) < 0.0f;
                    if (next != inside) ++transitions;
                    inside = next;
                }
                if (transitions != 1) contiguous = false;
            }
        }
        check(finite, "flatten/ridge feature heights are finite");
        check(checkedColumns == 13 * 13, "feature sample grid evaluated");
        check(flatColumns > 0,
              "biome-gated open fields flatten land toward the water-level target");
        check(ridgeColumns > 0,
              "mountain biome adds ridged erosion-mimic height beside low water-level areas");
        check(maxHeight - minHeight > 100.0f,
              "flatten/ridge terrain keeps mountains and open fields distinct");
        check(minHeight >= -512.0f && maxHeight < 2048.0f,
              "feature heights remain within the map box");
        check(contiguous,
              "feature columns remain contiguous solid-to-air without holes");
        check(bits(featureSurface.getHeightAt(137.0f, -413.0f)) ==
                  bits(featureSurface.getHeightAt(137.0f, -413.0f)),
              "feature terrain is deterministic");

        // Erosion-mimic strength changes mountain shape while staying finite.
        OpenWorldSurface::Parameters noErosion = feature;
        noErosion.flattenOpenFields = false;
        noErosion.ridgeErosionStrength = 0.0f;
        OpenWorldSurface::Parameters withErosion = noErosion;
        withErosion.ridgeErosionStrength = 0.9f;
        const OpenWorldSurface s0(noErosion);
        const OpenWorldSurface s1(withErosion);
        bool erosionDiffers = false;
        for (int i = 0; i < 32 && !erosionDiffers; ++i) {
            const float x = -500.0f + static_cast<float>(i) * 31.7f;
            const float z = 150.0f - static_cast<float>(i) * 23.3f;
            const float a = s0.getHeightAt(x, z);
            const float b = s1.getHeightAt(x, z);
            if (!std::isfinite(a) || !std::isfinite(b)) {
                finite = false;
                break;
            }
            erosionDiffers = std::fabs(a - b) > 1.0e-3f;
        }
        check(finite, "erosion-mimic heights are finite");
        check(erosionDiffers, "ridge erosion strength changes the mountain field");
    }

    // ── Open World real-world terrain scale ───────────────────────────────
    check(OpenWorldTerrainConfig::kTileSize == 16.0f &&
              OpenWorldTerrainConfig::kTiles == 512 &&
              OpenWorldTerrainConfig::kMapSize == 8192.0f &&
              OpenWorldTerrainConfig::kHalfExtent == 4096.0f,
          "OpenWorld config: 8.192 km square map at 16 m tiles");
    const OpenWorldSurface::Parameters worldParams =
        OpenWorldTerrainConfig::terrainParameters();
    check(worldParams.amplitude == 512.0f &&
              worldParams.frequency == 1.0f / 4096.0f &&
              worldParams.offset == -16.0f &&
              worldParams.ridgeAmplitude == 160.0f &&
              worldParams.flattenOpenFields && worldParams.ridgedMountains,
          "OpenWorld config: real-world metre relief and erosion-mimic ridges");
    const BoundingBox worldBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const OpenWorldSurface worldSurface(worldParams, worldBox, 16.0f);
    float worldMin = 1.0e9f;
    float worldMax = -1.0e9f;
    int worldSamples = 0;
    int worldLand = 0;
    int worldOcean = 0;
    int worldFlat = 0;
    bool worldFinite = true;
    for (int gz = -32; gz <= 32; ++gz) {
        for (int gx = -32; gx <= 32; ++gx) {
            const float x = static_cast<float>(gx) * 128.0f;
            const float z = static_cast<float>(gz) * 128.0f;
            const float h = worldSurface.getHeightAt(x, z);
            if (!std::isfinite(h)) worldFinite = false;
            worldMin = std::min(worldMin, h);
            worldMax = std::max(worldMax, h);
            ++worldSamples;
            if (h > 0.5f) ++worldLand;
            if (h < -0.5f) ++worldOcean;
            if (std::fabs(h - OpenWorldTerrainConfig::kFlattenTargetOffset) <
                0.5f)
                ++worldFlat;
        }
    }
    check(worldFinite, "OpenWorld real-world heights are finite");
    check(worldSamples == 65 * 65, "OpenWorld real-world grid evaluated");
    check(worldMin > -100.0f && worldMax > 250.0f && worldMax < 700.0f,
          "OpenWorld real-world relief stays in plausible metre bounds");
    check(worldLand > worldSamples / 2 && worldOcean > 0,
          "OpenWorld real-world map has land and ocean");
    check(worldMin < -10.0f && worldOcean > worldSamples / 8,
          "OpenWorld real-world map generates deep negative ocean altitudes");
    check(worldFlat > 0,
          "OpenWorld real-world heightmap keeps biome-gated flat fields");
    check(worldSurface.distance(glm::vec3(
              0.0f, OpenWorldTerrainConfig::kMaxY - 1.0f, 0.0f)) > 0.0f &&
              worldSurface.distance(glm::vec3(
                  0.0f, OpenWorldTerrainConfig::kMinY + 1.0f, 0.0f)) < 0.0f,
          "OpenWorld real-world map box brackets the terrain surface");

    // ── CPU trilinear normal mirrors the GPU SdfCell convention ───────────
    // Corner bit2=x, bit1=y, bit0=z. f(local) = y*(1 + x + 3z) has distinct
    // y-edge differences along x/z, so swapping the mixed dy weights gives
    // the wrong normal at an asymmetric local position.
    float normalSdf[8];
    for (int i = 0; i < 8; ++i) {
        const float x = (i & 4) ? 1.0f : 0.0f;
        const float y = (i & 2) ? 1.0f : 0.0f;
        const float z = (i & 1) ? 1.0f : 0.0f;
        normalSdf[i] = y * (1.0f + x + 3.0f * z);
    }
    const BoundingCube normalCube(glm::vec3(1.0f, -2.0f, 3.0f), 2.0f);
    const glm::vec3 localPoint(0.25f, 0.5f, 0.75f);
    const glm::vec3 worldPoint =
        normalCube.getMin() + localPoint * normalCube.getLength();
    const glm::vec3 normal = SDF::getNormalFromPosition(
        normalSdf, normalCube, worldPoint);
    const glm::vec3 expectedNormal =
        glm::normalize(glm::vec3(0.5f, 3.5f, 1.5f));
    check(glm::length(normal - expectedNormal) < 1.0e-4f,
          "SDF trilinear normal weights y-differences by (x,z) correctly");

    std::printf("open world sdf test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
