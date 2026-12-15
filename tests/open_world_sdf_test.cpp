// Standalone CPU tests for the OpenWorldSurface fBM SDF terrain field.
//
// Build/run: scripts/test_open_world_sdf.sh

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include <glm/glm.hpp>

#include "../math/OpenWorldSurface.hpp"
#include "../math/geometry/BoundingCube.hpp"
#include "../math/geometry/ContainmentType.hpp"
#include "../math/geometry/Transformation.hpp"
#include "../sdf/operations/IntersectedDistanceFunction.hpp"
#include "../sdf/primitives/BoxDistanceFunction.hpp"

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

    // ── Parameters mirror MainSceneLoader's HeightMap noise constants ─────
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

    OpenWorldSurface::Parameters custom;
    custom.octaves = 4;
    custom.smoothness = 0.1f;
    const OpenWorldSurface customSurface(custom);
    check(customSurface.parameters().octaves == 4 &&
              customSurface.parameters().smoothness == 0.1f &&
              customSurface.parameters().amplitude == defaults.amplitude,
          "explicit Parameters are stored by the constructor");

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
    constexpr float kScanHigh = 800.0f;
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

    std::printf("open world sdf test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
