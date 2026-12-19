// Standalone CPU acceptance tests for the Open World Fibonacci Curves terrain
// generator and its Classic fBM / per-scene integration.
//
// Build/run: scripts/test_fibonacci_terrain.sh

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <limits>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/terrain/FibonacciCurveNetwork.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"
#include "src/world/terrain/FibonacciTerrainSurface.hpp"
#include "src/world/terrain/OpenWorldSurface.hpp"
#include "src/world/scenes/DynamicMaterialsLoader.hpp"
#include "src/world/scenes/LoadOptions.hpp"
#include "src/world/scenes/OpenWorldLoader.hpp"
#include "src/world/scenes/OpenWorldTerrainConfig.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/scenes/SceneType.hpp"
#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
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
    if (!(std::isfinite(a) && std::isfinite(b) &&
          std::fabs(a - b) <= tolerance)) {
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
    // ── Golden Angle and parameter validation ────────────────────────────
    const float golden = FibonacciCurveNetwork::goldenAngle();
    const float goldenFraction = FibonacciCurveNetwork::goldenAngleFraction();
    near(golden, 2.3999632297f, 1.0e-6f,
         "Golden Angle is 2*pi*(1 - 1/phi)");
    near(goldenFraction, 0.3819660113f, 1.0e-6f,
         "Golden Angle fractional turn is 1 - 1/phi");
    near(golden / (2.0f * 3.14159265358979323846f), goldenFraction,
         1.0e-6f, "Golden Angle fraction matches angle/(2*pi)");
    near(FibonacciCurveNetwork::fibonacciScale(6, 1.0f, 0), 1.0f, 1.0e-6f,
         "Fibonacci scale level 0 is 1");
    near(FibonacciCurveNetwork::fibonacciScale(6, 1.0f, 1), 8.0f / 13.0f,
         1.0e-6f, "Fibonacci scale level 1 uses 8/13 ratio");
    near(FibonacciCurveNetwork::fibonacciScale(6, 1.0f, 2), 5.0f / 13.0f,
         1.0e-6f, "Fibonacci scale level 2 uses 5/13 ratio");
    const float normalized = FibonacciCurveNetwork::fibonacciScale(8, 1.5f, 2);
    const float expectedNormalized = std::pow(13.0f / 34.0f, 1.5f);
    near(normalized, expectedNormalized, 1.0e-5f,
         "Fibonacci scale normalization applies its exponent");
    check(FibonacciCurveNetwork::fibonacciScale(8, 1.0f, 0) == 1.0f &&
              FibonacciCurveNetwork::fibonacciScale(2, 1.0f, 1) == 0.5f,
          "Fibonacci scale normalization maps level ratios to [0,1]");

    FibonacciTerrainParameters defaults = FibonacciTerrainParameters{};
    const FibonacciTerrainParameters validatedDefaults = defaults.validated();
    check(validatedDefaults.mapWidth == 8192.0f &&
              validatedDefaults.mapDepth == 8192.0f &&
              validatedDefaults.maxHeight == 640.0f,
          "default Fibonacci parameters target the 8,192 m Open World map");
    FibonacciTerrainParameters invalid;
    invalid.seed = 42u;
    invalid.baseElevation = std::numeric_limits<float>::quiet_NaN();
    invalid.maxHeight = 1.0e9f;
    invalid.amplitude = -5.0f;
    invalid.mapWidth = std::numeric_limits<float>::infinity();
    invalid.mapDepth = -1.0f;
    invalid.primaryLength = std::numeric_limits<float>::quiet_NaN();
    invalid.primaryRidgeWidth = -20.0f;
    invalid.curvatureStrength = 9.0f;
    invalid.curvatureFrequency = std::numeric_limits<float>::infinity();
    invalid.angularPhase = 100.0f;
    invalid.hierarchyDepth = 99;
    invalid.fibonacciLevels = -4;
    invalid.branchDensity = 10.0f;
    invalid.branchAngle = -1.0f;
    invalid.valleyWidth = 1.0e9f;
    invalid.minimumFeatureWidth = -50.0f;
    invalid.curveDetailLevel = 500;
    invalid.columnSamplingResolution = 1.0e6f;
    invalid.biomeInfluence = 100.0f;
    const FibonacciTerrainParameters fixed = invalid.validated();
    auto finiteParams = [&]() {
        const float values[] = {
            fixed.baseElevation, fixed.maxHeight, fixed.amplitude,
            fixed.mapWidth, fixed.mapDepth, fixed.globalScale,
            fixed.curveDensity, fixed.primaryCurveDensity,
            fixed.primaryLength, fixed.primaryRidgeWidth,
            fixed.primaryRidgeAmplitude, fixed.curvatureStrength,
            fixed.curvatureFrequency, fixed.angularPhase,
            fixed.curveVariation, fixed.scaleNormalization,
            fixed.lengthScale, fixed.widthScale, fixed.amplitudeScale,
            fixed.hierarchicalDensity, fixed.branchDensity,
            fixed.branchAngle, fixed.goldenAngleInfluence,
            fixed.branchVariation, fixed.childLengthScale,
            fixed.childWidthScale, fixed.childAmplitudeScale,
            fixed.branchCurvatureVariation, fixed.ridgeSharpness,
            fixed.ridgeShoulderWidth, fixed.valleyDepth, fixed.valleyWidth,
            fixed.compositionSmoothing, fixed.maxHeightContribution,
            fixed.minimumFeatureWidth, fixed.columnSamplingResolution,
            fixed.waterLevel, fixed.flattenTargetOffset,
            fixed.flattenBiomeScale, fixed.flattenBiomeThreshold,
            fixed.flattenBiomeBlend, fixed.flattenBiomeSeed,
            fixed.flattenEdgeSoftness, fixed.biomeInfluence
        };
        for (float value : values) {
            if (!std::isfinite(value)) return false;
        }
        return true;
    };
    check(finiteParams(), "validated Fibonacci parameters are all finite");
    check(fixed.maxHeight <= 1024.0f &&
              fixed.mapWidth >= 256.0f && fixed.mapDepth >= 256.0f &&
              fixed.minimumFeatureWidth >= fixed.columnSamplingResolution &&
              fixed.curveDetailLevel >= 8 && fixed.curveDetailLevel <= 64 &&
              fixed.hierarchyDepth >= 1 && fixed.hierarchyDepth <= 4 &&
              fixed.fibonacciLevels >= 2 && fixed.fibonacciLevels <= 8 &&
              fixed.valleyWidth >= fixed.minimumFeatureWidth &&
              fixed.biomeInfluence <= 1.0f,
          "validated Fibonacci parameters clamp every invalid range");
    check(fixed.seed == 42u && std::isfinite(fixed.angularPhase) &&
              std::fabs(fixed.angularPhase) <= 3.1415928f,
          "validation preserves seed and wraps angular phase");
    const FibonacciTerrainParameters fixedAgain = fixed.validated();
    check(fixedAgain.maxHeight == fixed.maxHeight &&
              fixedAgain.mapWidth == fixed.mapWidth &&
              fixedAgain.primaryLength == fixed.primaryLength,
          "parameter validation is idempotent");
    {
        const FibonacciCurveNetwork sanitizedNetwork(invalid);
        bool sanitizedFinite = true;
        for (const auto& curve : sanitizedNetwork.curves()) {
            if (!std::isfinite(curve.length) || !std::isfinite(curve.width) ||
                !std::isfinite(curve.amplitude) ||
                !std::isfinite(curve.origin.x) ||
                !std::isfinite(curve.origin.y)) {
                sanitizedFinite = false;
                break;
            }
        }
        check(sanitizedFinite && !sanitizedNetwork.curves().empty(),
              "invalid parameter block still produces finite non-degenerate curves");
    }

    // ── Golden Angle primary distribution ────────────────────────────────
    {
        FibonacciTerrainParameters p = FibonacciTerrainParameters{};
        p.seed = 12345u;
        const auto anchorsA = FibonacciCurveNetwork::goldenAnchors(p);
        const auto anchorsB = FibonacciCurveNetwork::goldenAnchors(p);
        check(anchorsA.size() >= 4, "Golden Angle distribution generates anchors");
        check(anchorsA.size() == anchorsB.size(),
              "Golden Angle distribution count is deterministic");
        bool sameBits = true;
        bool inBounds = true;
        bool finite = true;
        for (std::size_t i = 0; i < anchorsA.size(); ++i) {
            if (bits(anchorsA[i].x) != bits(anchorsB[i].x) ||
                bits(anchorsA[i].y) != bits(anchorsB[i].y)) {
                sameBits = false;
            }
            if (!std::isfinite(anchorsA[i].x) ||
                !std::isfinite(anchorsA[i].y)) {
                finite = false;
            }
            if (std::fabs(anchorsA[i].x) > 4096.0f + 1.0e-3f ||
                std::fabs(anchorsA[i].y) > 4096.0f + 1.0e-3f) {
                inBounds = false;
            }
        }
        check(sameBits, "Golden Angle anchors are deterministic (bit-exact)");
        check(finite && inBounds,
              "Golden Angle anchors are finite and inside the Open World map");

        FibonacciTerrainParameters seeded = p;
        seeded.seed = 54321u;
        const auto anchorsSeed = FibonacciCurveNetwork::goldenAnchors(seeded);
        bool seedDiffers = anchorsSeed.size() != anchorsA.size();
        if (!seedDiffers) {
            for (std::size_t i = 0; i < anchorsA.size(); ++i) {
                if (glm::distance(anchorsSeed[i], anchorsA[i]) > 1.0e-2f) {
                    seedDiffers = true;
                    break;
                }
            }
        }
        check(seedDiffers, "changing the seed changes Golden Angle anchors");

        FibonacciTerrainParameters phase = p;
        phase.angularPhase = 0.75f;
        const auto anchorsPhase = FibonacciCurveNetwork::goldenAnchors(phase);
        bool phaseDiffers = false;
        for (std::size_t i = 0;
             i < std::min(anchorsPhase.size(), anchorsA.size()); ++i) {
            if (glm::distance(anchorsPhase[i], anchorsA[i]) > 1.0f) {
                phaseDiffers = true;
                break;
            }
        }
        check(phaseDiffers, "angular phase rotates the Golden Angle distribution");

        FibonacciTerrainParameters rect = p;
        rect.mapWidth = 4096.0f;
        rect.mapDepth = 2048.0f;
        const glm::vec2 center(150.0f, -80.0f);
        const auto anchorsRect =
            FibonacciCurveNetwork::goldenAnchors(rect, center);
        bool rectInBounds = true;
        for (const glm::vec2& a : anchorsRect) {
            if (std::fabs(a.x - center.x) > 2048.0f + 1.0e-3f ||
                std::fabs(a.y - center.y) > 1024.0f + 1.0e-3f) {
                rectInBounds = false;
            }
        }
        check(rectInBounds,
              "Golden Angle distribution adapts to rectangular map dimensions");

        FibonacciTerrainParameters dense = p;
        dense.primaryCurveDensity = 2.0f;
        dense.curveDensity = 1.5f;
        const auto anchorsDense = FibonacciCurveNetwork::goldenAnchors(dense);
        check(anchorsDense.size() > anchorsA.size(),
              "primary density and curve density increase anchor count");
    }

    // ── Curve network structure, hierarchy and spatial index ──────────────
    FibonacciTerrainParameters networkParams = FibonacciTerrainParameters{};
    networkParams.hierarchyDepth = 3;
    networkParams.fibonacciLevels = 6;
    networkParams.curveVariation = 0.0f;
    networkParams.branchVariation = 0.0f;
    const FibonacciCurveNetwork network(networkParams);
    const FibonacciCurveNetwork networkCopy(networkParams);
    const auto& curves = network.curves();
    check(!curves.empty(), "curve network generates curves");
    check(curves.size() == networkCopy.curves().size(),
          "curve network count is deterministic");
    int levelCounts[5] = {0, 0, 0, 0, 0};
    int maxLevel = 0;
    bool curvesFinite = true;
    bool boundsValid = true;
    bool pointsValid = true;
    bool widthsValid = true;
    bool amplitudesValid = true;
    for (const auto& curve : curves) {
        ++levelCounts[std::clamp(curve.level, 0, 4)];
        maxLevel = std::max(maxLevel, curve.level);
        const float fields[] = {
            curve.origin.x, curve.origin.y, curve.direction.x,
            curve.direction.y, curve.normal.x, curve.normal.y, curve.length,
            curve.width, curve.amplitude, curve.curvature,
            curve.curvatureFrequency, curve.phase, curve.influenceRadius,
            curve.boundsMin.x, curve.boundsMin.y, curve.boundsMax.x,
            curve.boundsMax.y
        };
        for (float value : fields) {
            if (!std::isfinite(value)) curvesFinite = false;
        }
        if (!(curve.length > 0.0f) || !(curve.width > 0.0f)) {
            curvesFinite = false;
        }
        if (curve.width < network.parameters().minimumFeatureWidth - 1.0e-4f)
            widthsValid = false;
        if (curve.amplitude < 0.0f) amplitudesValid = false;
        if (!(curve.boundsMin.x <= curve.boundsMax.x &&
              curve.boundsMin.y <= curve.boundsMax.y)) {
            boundsValid = false;
        }
        if (curve.points.size() !=
            static_cast<std::size_t>(
                network.parameters().curveDetailLevel) + 1u) {
            pointsValid = false;
        }
        for (const glm::vec2& point : curve.points) {
            if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
                pointsValid = false;
                continue;
            }
            const float margin = curve.influenceRadius + 1.0e-3f;
            if (point.x < curve.boundsMin.x - margin ||
                point.x > curve.boundsMax.x + margin ||
                point.y < curve.boundsMin.y - margin ||
                point.y > curve.boundsMax.y + margin) {
                boundsValid = false;
            }
        }
    }
    check(curvesFinite, "all curve fields are finite and non-degenerate");
    check(widthsValid, "all curve widths respect minimumFeatureWidth");
    check(amplitudesValid, "all curve amplitudes are non-negative");
    check(pointsValid, "all curves store curveDetailLevel+1 finite points");
    check(boundsValid, "curve influence bounds are valid and contain points");
    check(maxLevel == networkParams.hierarchyDepth - 1,
          "maximum curve hierarchy level matches hierarchyDepth-1");
    check(levelCounts[0] > 0 && levelCounts[1] > 0 && levelCounts[2] > 0 &&
              levelCounts[3] == 0,
          "default hierarchy generates primary, secondary and tertiary curves");

    bool parentLinksValid = true;
    bool childOnParent = true;
    bool childScalesValid = true;
    int childCount = 0;
    for (std::size_t i = 0; i < curves.size(); ++i) {
        const FibonacciTerrainCurve& child = curves[i];
        if (child.level == 0) {
            if (child.parent != -1) parentLinksValid = false;
            continue;
        }
        ++childCount;
        if (child.parent < 0 ||
            static_cast<std::size_t>(child.parent) >= i) {
            parentLinksValid = false;
            continue;
        }
        const FibonacciTerrainCurve& parent =
            curves[static_cast<std::size_t>(child.parent)];
        if (parent.level != child.level - 1) parentLinksValid = false;
        const float d = parent.distanceTo(child.origin.x, child.origin.y);
        if (!(d <= 0.1f)) childOnParent = false;
        const float expectedRatio = FibonacciCurveNetwork::fibonacciScale(
            networkParams.fibonacciLevels,
            networkParams.scaleNormalization, child.level) /
            FibonacciCurveNetwork::fibonacciScale(
                networkParams.fibonacciLevels,
                networkParams.scaleNormalization, parent.level);
        const float widthRatio = child.width / std::max(parent.width, 1.0e-5f);
        const float lengthRatio =
            child.length / std::max(parent.length, 1.0e-5f);
        const float amplitudeRatio =
            child.amplitude / std::max(parent.amplitude, 1.0e-5f);
        near(widthRatio, expectedRatio *
                             networkParams.widthScale *
                             networkParams.childWidthScale,
             1.0e-3f, "child width follows Fibonacci hierarchy ratio");
        near(lengthRatio, expectedRatio *
                              networkParams.lengthScale *
                              networkParams.childLengthScale,
             1.0e-3f, "child length follows Fibonacci hierarchy ratio");
        near(amplitudeRatio, expectedRatio *
                                 networkParams.amplitudeScale *
                                 networkParams.childAmplitudeScale,
             1.0e-3f, "child amplitude follows Fibonacci hierarchy ratio");
        if (!(child.curvature >= 0.0f &&
              child.curvature <= child.length * 0.56f + 1.0e-3f)) {
            childScalesValid = false;
        }
    }
    check(parentLinksValid,
          "every child curve has a valid earlier parent at level-1");
    check(childOnParent,
          "child curve origins lie on their parent curve centerline");
    check(childScalesValid,
          "child curvature stays within fraction-of-length bounds");
    check(childCount > 0, "recursive branching generated child curves");

    bool childDeterminism = true;
    for (std::size_t i = 0; i < curves.size(); ++i) {
        const auto& a = curves[i];
        const auto& b = networkCopy.curves()[i];
        if (bits(a.length) != bits(b.length) ||
            bits(a.width) != bits(b.width) ||
            bits(a.amplitude) != bits(b.amplitude) ||
            bits(a.origin.x) != bits(b.origin.x) ||
            bits(a.origin.y) != bits(b.origin.y) ||
            a.parent != b.parent || a.level != b.level ||
            a.points.size() != b.points.size()) {
            childDeterminism = false;
            break;
        }
        for (std::size_t j = 0; j < a.points.size(); ++j) {
            if (bits(a.points[j].x) != bits(b.points[j].x) ||
                bits(a.points[j].y) != bits(b.points[j].y)) {
                childDeterminism = false;
                break;
            }
        }
        if (!childDeterminism) break;
    }
    check(childDeterminism,
          "curve network is deterministic (bit-exact points and attributes)");

    // Hierarchy depth / branch density / seed / Fibonacci-level sensitivity.
    FibonacciTerrainParameters depth1 = networkParams;
    depth1.hierarchyDepth = 1;
    const FibonacciCurveNetwork depth1Network(depth1);
    check(depth1Network.curves().size() ==
              static_cast<std::size_t>(levelCounts[0]),
          "hierarchyDepth=1 keeps only primary curves");
    FibonacciTerrainParameters deeper = networkParams;
    deeper.hierarchyDepth = 4;
    const FibonacciCurveNetwork deeperNetwork(deeper);
    int deepestLevel = 0;
    for (const auto& curve : deeperNetwork.curves())
        deepestLevel = std::max(deepestLevel, curve.level);
    check(deeperNetwork.curves().size() > curves.size() &&
              deepestLevel == 3,
          "hierarchyDepth=4 adds a fourth hierarchy level");

    FibonacciTerrainParameters noBranches = networkParams;
    noBranches.branchDensity = 0.0f;
    const FibonacciCurveNetwork noBranchesNetwork(noBranches);
    check(noBranchesNetwork.curves().size() ==
              static_cast<std::size_t>(levelCounts[0]),
          "branchDensity=0 disables recursive child curves");

    FibonacciTerrainParameters fibLevels = networkParams;
    fibLevels.fibonacciLevels = 8;
    const FibonacciCurveNetwork fibLevelsNetwork(fibLevels);
    check(fibLevelsNetwork.curves().size() > 0 &&
              fibLevelsNetwork.curves().size() == curves.size(),
          "changing Fibonacci scale range preserves deterministic curve topology");

    // Spatial acceleration structure: conservative coverage, sorted unique
    // entries, and no missing curve on bin boundaries.
    const float cell = network.spatialCellSize();
    const glm::vec2 origin = network.spatialOrigin();
    const glm::vec2 maximum = network.spatialMax();
    bool binCoverage = true;
    bool binSortedUnique = true;
    std::vector<glm::vec2> boundaryPoints;
    for (int iz = 0; iz <= network.spatialBinsZ() && iz < 12; ++iz) {
        for (int ix = 0; ix <= network.spatialBinsX() && ix < 12; ++ix) {
            const float bx = origin.x + static_cast<float>(ix) * cell;
            const float bz = origin.y + static_cast<float>(iz) * cell;
            for (float dx : {-0.01f, 0.0f, 0.01f}) {
                for (float dz : {-0.01f, 0.0f, 0.01f}) {
                    boundaryPoints.push_back(glm::vec2(
                        std::clamp(bx + dx, origin.x, maximum.x),
                        std::clamp(bz + dz, origin.y, maximum.y)));
                }
            }
        }
    }
    for (const glm::vec2& p : boundaryPoints) {
        const auto& candidates = network.candidatesAt(p.x, p.y);
        for (std::size_t i = 0; i < candidates.size(); ++i) {
            if (candidates[i] >= curves.size()) binCoverage = false;
            if (i > 0 && candidates[i] <= candidates[i - 1])
                binSortedUnique = false;
        }
        for (std::size_t c = 0; c < curves.size(); ++c) {
            const auto& curve = curves[c];
            if (p.x >= curve.boundsMin.x && p.x <= curve.boundsMax.x &&
                p.y >= curve.boundsMin.y && p.y <= curve.boundsMax.y) {
                if (std::find(candidates.begin(), candidates.end(),
                              static_cast<std::uint32_t>(c)) ==
                    candidates.end()) {
                    binCoverage = false;
                }
            }
        }
    }
    check(binCoverage,
          "spatial bins contain every curve whose influence bounds cover the point");
    check(binSortedUnique,
          "spatial bin curve indices are valid, sorted and duplicate-free");
    check(network.candidatesAt(origin.x - 100.0f, origin.y).empty() &&
              network.candidatesAt(maximum.x + 100.0f, maximum.y + 100.0f)
                  .empty(),
          "spatial lookup returns no candidates outside the map");
    check(network.spatialEntryCount() > 0 &&
              network.curvePointCount() ==
                  curves.size() * (static_cast<std::size_t>(
                      networkParams.curveDetailLevel) + 1u),
          "spatial entries and curve point totals are reported consistently");

    // Continuity across spatial-bin boundaries (no missing influence seams).
    float maxBinSeamJump = 0.0f;
    for (int iz = 1; iz < network.spatialBinsZ(); iz += 5) {
        const float z = origin.y + static_cast<float>(iz) * cell;
        for (int ix = 0; ix < 16; ++ix) {
            const float x = origin.x +
                (static_cast<float>(ix) + 0.37f) *
                    network.parameters().mapWidth / 16.0f;
            if (x <= origin.x + 0.5f || x >= maximum.x - 0.5f ||
                z <= origin.y + 0.5f || z >= maximum.y - 0.5f) {
                continue;
            }
            const float a = network.heightAt(x, z - 0.05f);
            const float b = network.heightAt(x, z + 0.05f);
            maxBinSeamJump =
                std::max(maxBinSeamJump, std::fabs(a - b));
        }
    }
    check(maxBinSeamJump < 1.0f,
          "height is continuous across spatial-bin boundaries");

    // Deterministic height queries and sensitivity to seed/structure.
    const glm::vec2 heightSamples[] = {
        glm::vec2(0.0f, 0.0f), glm::vec2(137.0f, -413.0f),
        glm::vec2(-1700.0f, 900.0f), glm::vec2(2500.0f, 2100.0f),
        glm::vec2(-3200.0f, -2800.0f)
    };
    bool networkDeterministic = true;
    bool networkFinite = true;
    for (const glm::vec2& s : heightSamples) {
        const float a = network.heightAt(s.x, s.y);
        const float b = network.heightAt(s.x, s.y);
        const float c = networkCopy.heightAt(s.x, s.y);
        if (!std::isfinite(a)) networkFinite = false;
        if (bits(a) != bits(b) || bits(a) != bits(c))
            networkDeterministic = false;
    }
    check(networkDeterministic,
          "network height queries are deterministic (bit-exact)");
    check(networkFinite, "network height queries are finite");

    FibonacciTerrainParameters seededNetworkParams = networkParams;
    seededNetworkParams.seed = networkParams.seed + 777u;
    const FibonacciCurveNetwork seededNetwork(seededNetworkParams);
    bool seedChangesHeight = false;
    for (const glm::vec2& s : heightSamples) {
        if (std::fabs(network.heightAt(s.x, s.y) -
                      seededNetwork.heightAt(s.x, s.y)) > 5.0f) {
            seedChangesHeight = true;
            break;
        }
    }
    check(seedChangesHeight, "changing the seed changes generated terrain");

    FibonacciTerrainParameters depthChanged = networkParams;
    depthChanged.hierarchyDepth = 2;
    const FibonacciCurveNetwork depth2Network(depthChanged);
    bool depthChangesHeight = false;
    for (const glm::vec2& s : heightSamples) {
        if (std::fabs(network.heightAt(s.x, s.y) -
                      depth2Network.heightAt(s.x, s.y)) > 1.0f) {
            depthChangesHeight = true;
            break;
        }
    }
    check(depthChangesHeight,
          "changing hierarchy depth changes the generated terrain field");

    // Curve-distance accuracy: dense polyline vs local analytic refinement.
    bool distanceFinite = true;
    bool distanceNonNegative = true;
    for (std::size_t ci = 0; ci < std::min<std::size_t>(curves.size(), 8);
         ++ci) {
        const auto& curve = curves[ci];
        for (int k = 0; k < 12; ++k) {
            const float t =
                (static_cast<float>(k) + 0.5f) / 12.0f;
            const glm::vec2 p = curve.positionAt(t);
            float closestT = 0.0f;
            const float d = curve.distanceTo(p.x, p.y, &closestT);
            if (!std::isfinite(d)) distanceFinite = false;
            if (d < -1.0e-5f) distanceNonNegative = false;
            if (d > 0.2f) distanceNonNegative = false;
            if (!std::isfinite(closestT) || closestT < 0.0f ||
                closestT > 1.0f) {
                distanceNonNegative = false;
            }
        }
    }
    check(distanceFinite && distanceNonNegative,
          "curve distance and closest parameter are finite and accurate near curves");

    // ── Heightfield tests over representative map samples ────────────────
    const BoundingBox mapBox(
        glm::vec3(-OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMinY,
                  -OpenWorldTerrainConfig::kHalfExtent),
        glm::vec3(OpenWorldTerrainConfig::kHalfExtent,
                  OpenWorldTerrainConfig::kMaxY,
                  OpenWorldTerrainConfig::kHalfExtent));
    const FibonacciTerrainParameters worldFibonacci =
        OpenWorldTerrainConfig::fibonacciParameters();
    const FibonacciTerrainSurface surface(worldFibonacci, mapBox,
                                          worldFibonacci.columnSamplingResolution);
    check(surface.hasBakedGrid(),
          "Fibonacci surface bakes the map column grid");
    check(surface.network().curves().size() == curves.size(),
          "default Open World Fibonacci surface uses the default network");

    float minHeight = 1.0e9f;
    float maxHeight = -1.0e9f;
    int heightLand = 0;
    int heightOcean = 0;
    int heightFlat = 0;
    int heightCount = 0;
    bool heightsFinite = true;
    for (int gz = -32; gz <= 32; ++gz) {
        for (int gx = -32; gx <= 32; ++gx) {
            const float x = static_cast<float>(gx) * 128.0f;
            const float z = static_cast<float>(gz) * 128.0f;
            const float h = surface.getHeightAt(x, z);
            if (!std::isfinite(h)) heightsFinite = false;
            minHeight = std::min(minHeight, h);
            maxHeight = std::max(maxHeight, h);
            ++heightCount;
            if (h > 0.5f) ++heightLand;
            if (h < -0.5f) ++heightOcean;
            if (std::fabs(h - OpenWorldTerrainConfig::kFlattenTargetOffset) <
                0.5f) {
                ++heightFlat;
            }
        }
    }
    check(heightsFinite, "Fibonacci terrain heights are finite over the map");
    check(heightCount == 65 * 65,
          "Fibonacci representative and full-map sample grid evaluated");
    check(minHeight >= OpenWorldTerrainConfig::kMinY &&
              maxHeight <= worldFibonacci.maxHeight + 1.0e-3f,
          "Fibonacci terrain stays within vertical map/height bounds");
    check(maxHeight > 250.0f && maxHeight < 700.0f,
          "default Fibonacci terrain reaches plausible mountain relief");
    check(heightLand > heightCount / 2 && heightOcean > 0,
          "default Fibonacci terrain has land and ocean coverage");
    check(heightFlat > 0,
          "default Fibonacci terrain preserves open-field flattening");

    bool heightDeterministic = true;
    const FibonacciTerrainSurface surfaceCopy(worldFibonacci, mapBox,
                                              worldFibonacci.columnSamplingResolution);
    for (const glm::vec2& s : heightSamples) {
        if (bits(surface.getHeightAt(s.x, s.y)) !=
            bits(surfaceCopy.getHeightAt(s.x, s.y))) {
            heightDeterministic = false;
            break;
        }
    }
    check(heightDeterministic,
          "baked Fibonacci height queries are deterministic (bit-exact)");

    FibonacciTerrainParameters seededWorld = worldFibonacci;
    seededWorld.seed += 4242u;
    const FibonacciTerrainSurface seedSurface(seededWorld, mapBox, 32.0f);
    bool seededHeightDiffers = false;
    for (const glm::vec2& s : heightSamples) {
        if (std::fabs(surface.getHeightAt(s.x, s.y) -
                      seedSurface.getHeightAt(s.x, s.y)) > 5.0f) {
            seededHeightDiffers = true;
            break;
        }
    }
    check(seededHeightDiffers,
          "changing the seed changes the baked Fibonacci heightfield");

    // Continuity around curve intersections/branch transitions.
    float maxTransitionJump = 0.0f;
    bool transitionFinite = true;
    bool transitionWithinBounds = true;
    int transitionSamples = 0;
    for (const auto& curve : curves) {
        if (curve.level == 0 && transitionSamples > 0) continue;
        if (curve.level >= 2) break;
        const glm::vec2 p = curve.positionAt(0.5f);
        if (std::fabs(p.x) > 4000.0f || std::fabs(p.y) > 4000.0f) continue;
        const float h0 = surface.getHeightAt(p.x, p.y);
        for (float dx : {-12.0f, -0.5f, 0.0f, 0.5f, 12.0f}) {
            for (float dz : {-12.0f, -0.5f, 0.0f, 0.5f, 12.0f}) {
                const float x = std::clamp(p.x + dx, -4096.0f, 4096.0f);
                const float z = std::clamp(p.y + dz, -4096.0f, 4096.0f);
                const float h = surface.getHeightAt(x, z);
                if (!std::isfinite(h)) transitionFinite = false;
                if (h > worldFibonacci.maxHeight + 1.0e-3f ||
                    h < worldFibonacci.baseElevation -
                            worldFibonacci.valleyDepth - 1.0f) {
                    transitionWithinBounds = false;
                }
                maxTransitionJump =
                    std::max(maxTransitionJump, std::fabs(h - h0));
            }
        }
        ++transitionSamples;
    }
    check(transitionSamples > 0 && transitionFinite,
          "branch/intersection transition probes produce finite heights");
    check(transitionWithinBounds,
          "branch/intersection transition heights remain bounded");
    check(maxTransitionJump > 0.0f && maxTransitionJump < 350.0f,
          "curve transitions are continuous without extreme height spikes");

    // Max-height parameter clamps unbounded terrain; hierarchy/seed/fBM
    // independence at parameter level.
    FibonacciTerrainParameters capped = worldFibonacci;
    capped.maxHeight = 180.0f;
    const FibonacciTerrainSurface cappedSurface(capped, mapBox, 64.0f);
    bool cappedRespected = true;
    for (int iz = -4; iz <= 4; ++iz) {
        for (int ix = -4; ix <= 4; ++ix) {
            const float h = cappedSurface.getHeightAt(
                static_cast<float>(ix) * 512.0f,
                static_cast<float>(iz) * 512.0f);
            if (!(h <= 180.0f + 1.0e-3f)) cappedRespected = false;
        }
    }
    check(cappedRespected, "maxHeight parameter bounds generated terrain");

    // Concurrent CPU sampling safety (immutable network / baked grid).
    const int threadCount = 4;
    std::vector<float> threadResults(threadCount *
                                     static_cast<int>(std::size(heightSamples)),
                                     0.0f);
    std::vector<std::thread> workers;
    for (int t = 0; t < threadCount; ++t) {
        workers.emplace_back([&, t]() {
            for (std::size_t i = 0; i < std::size(heightSamples); ++i) {
                threadResults[static_cast<std::size_t>(t) *
                                  std::size(heightSamples) + i] =
                    surface.getHeightAt(heightSamples[i].x,
                                        heightSamples[i].y);
            }
        });
    }
    for (auto& worker : workers) worker.join();
    bool concurrentMatches = true;
    for (int t = 0; t < threadCount; ++t) {
        for (std::size_t i = 0; i < std::size(heightSamples); ++i) {
            if (bits(threadResults[static_cast<std::size_t>(t) *
                                       std::size(heightSamples) + i]) !=
                bits(surface.getHeightAt(heightSamples[i].x,
                                         heightSamples[i].y))) {
                concurrentMatches = false;
            }
        }
    }
    check(concurrentMatches,
          "concurrent immutable Fibonacci height queries match exactly");

    // ── SDF sign, root, conservative bound and capped-cylinder mantles ────
    check(surface.isInfinite(), "Fibonacci terrain SDF is infinite");
    const BoundingCube testCube(glm::vec3(-1.0f), 2.0f);
    check(surface.check(testCube) == ContainmentType::Intersects &&
              !surface.isContained(testCube),
          "Fibonacci terrain check/isContained report an unbounded field");
    check(surface.distance(glm::vec3(0.0f, -5000.0f, 0.0f)) < 0.0f &&
              surface.distance(glm::vec3(0.0f, 5000.0f, 0.0f)) > 0.0f,
          "Fibonacci SDF is negative far below and positive far above terrain");

    bool sdfSignsValid = true;
    bool sdfRootSmall = true;
    bool sdfConservative = true;
    bool sdfLipschitz = true;
    bool sdfFinite = true;
    const glm::vec2 sdfColumns[] = {
        glm::vec2(0.0f, 0.0f), glm::vec2(137.0f, -413.0f),
        glm::vec2(1700.0f, 1700.0f), glm::vec2(-300.0f, 250.0f),
        glm::vec2(-3500.0f, 2000.0f), glm::vec2(4070.0f, 0.0f),
        glm::vec2(0.0f, -4070.0f)
    };
    for (const glm::vec2& c : sdfColumns) {
        const float h = surface.getHeightAt(c.x, c.y);
        const float above = surface.distance(glm::vec3(c.x, h + 10.0f, c.y));
        const float below = surface.distance(glm::vec3(c.x, h - 10.0f, c.y));
        const float root = surface.distance(glm::vec3(c.x, h, c.y));
        if (!std::isfinite(above) || !std::isfinite(below) ||
            !std::isfinite(root)) {
            sdfFinite = false;
        }
        if (!(above > 0.0f && below < 0.0f)) sdfSignsValid = false;
        if (!(std::fabs(root) <= 0.1f)) sdfRootSmall = false;
        if (!(std::fabs(above) <= 10.0f + 1.0e-3f &&
              std::fabs(below) <= 10.0f + 1.0e-3f)) {
            sdfConservative = false;
        }
        // Vertical slope of the conservative bound must not exceed 1.
        const float d0 = surface.distance(glm::vec3(c.x, h + 0.5f, c.y));
        const float d1 = surface.distance(glm::vec3(c.x, h + 1.0f, c.y));
        if (std::fabs(d1 - d0) > 0.55f) sdfLipschitz = false;
        // Horizontal Lipschitz check on a small step around the column.
        const float dA = surface.distance(glm::vec3(c.x, h + 3.0f, c.y));
        const float dB =
            surface.distance(glm::vec3(c.x + 1.0f, h + 3.0f, c.y));
        if (std::fabs(dB - dA) > 1.05f) sdfLipschitz = false;
    }
    check(sdfFinite, "Fibonacci SDF queries are finite");
    check(sdfSignsValid, "Fibonacci SDF is negative below and positive above");
    check(sdfRootSmall, "Fibonacci SDF is near zero at the baked surface");
    check(sdfConservative,
          "Fibonacci SDF magnitudes never overestimate the vertical gap");
    check(sdfLipschitz,
          "Fibonacci SDF respects local conservative/Lipschitz bounds");

    // Columns are contiguous capped-cylinder solids with no holes/layers.
    bool columnsContiguous = true;
    bool columnsAirAbove = true;
    const glm::vec2 columnSamples[] = {
        glm::vec2(0.0f, 0.0f), glm::vec2(17.0f, -9.0f),
        glm::vec2(-103.0f, 111.0f), glm::vec2(127.0f, 127.0f),
        glm::vec2(-128.0f, -128.0f), glm::vec2(3000.0f, -2500.0f),
        glm::vec2(-3500.0f, 2000.0f), glm::vec2(4070.0f, 0.0f),
        glm::vec2(0.0f, -4070.0f), glm::vec2(4096.0f, 4096.0f),
        glm::vec2("city" == std::string("city") ? 0.0f : 0.0f, 4096.0f)
    };
    for (const glm::vec2& c : columnSamples) {
        bool wasInside =
            surface.distance(glm::vec3(c.x, -200.0f, c.y)) < 0.0f;
        if (!wasInside) columnsContiguous = false;
        int transitions = 0;
        bool sawAirAbove = false;
        for (int step = 1; step <= 256; ++step) {
            const float y = -200.0f + 1000.0f *
                static_cast<float>(step) / 256.0f;
            const bool inside =
                surface.distance(glm::vec3(c.x, y, c.y)) < 0.0f;
            if (inside != wasInside) ++transitions;
            if (!inside && y > 650.0f) sawAirAbove = true;
            wasInside = inside;
        }
        if (transitions != 1) columnsContiguous = false;
        if (!sawAirAbove) columnsAirAbove = false;
    }
    check(columnsContiguous,
          "Fibonacci capped-cylinder columns are contiguous solid-to-air (no holes)");
    check(columnsAirAbove,
          "Fibonacci capped-cylinder columns have air above the terrain");

    // Map-boundary handling and map-box clipping.
    const float edgeDistance =
        surface.distance(glm::vec3(4096.0f, 5000.0f, 4096.0f));
    check(std::isfinite(edgeDistance) && edgeDistance > 0.0f,
          "Fibonacci SDF is finite and positive at the map boundary");
    const float outsideDistance =
        surface.distance(glm::vec3(5000.0f, 5000.0f, 5000.0f));
    check(std::isfinite(outsideDistance) && outsideDistance > 0.0f,
          "Fibonacci SDF fallback is finite outside the baked rectangle");
    const Transformation boxModel(mapBox.getLength() * 0.5f,
                                  mapBox.getCenter(), 0.0f, 0.0f, 0.0f);
    const BoxDistanceFunction mapBoundary(boxModel, OpenWorldTerrainConfig::kTileSize);
    const IntersectedDistanceFunction clipped(surface, mapBoundary);
    bool clipMatches = true;
    const glm::vec3 clipSamples[] = {
        glm::vec3(0.0f, surface.getHeightAt(0.0f, 0.0f) + 10.0f, 0.0f),
        glm::vec3(0.0f, -1000.0f, 0.0f),
        glm::vec3(5000.0f, 500.0f, 5000.0f),
        glm::vec3(50.0f, 50.0f, 75.0f)
    };
    for (const glm::vec3& p : clipSamples) {
        const float expected = std::max(surface.distance(p),
                                         mapBoundary.distance(p));
        const float actual = clipped.distance(p);
        if (!std::isfinite(actual) ||
            std::fabs(actual - expected) > 1.0e-3f) {
            clipMatches = false;
        }
    }
    check(clipMatches,
          "map-box-clipped Fibonacci terrain distance equals max(surface, box)");
    check(!clipped.isInfinite() &&
              clipped.check(BoundingCube(glm::vec3(-10.0f), 20.0f)) ==
                  ContainmentType::Intersects &&
              clipped.check(BoundingCube(glm::vec3(7000.0f, 0.0f, 7000.0f),
                                         1000.0f)) ==
                  ContainmentType::Disjoint &&
              clipped.isContained(
                  BoundingCube(glm::vec3(-10000.0f), 20000.0f)),
          "clipped Fibonacci terrain check/isContained follow finite box semantics");

    // Unbounded (unbaked) surface still exposes finite heightfield SDF signs.
    {
        const FibonacciTerrainSurface unbounded(worldFibonacci);
        check(!unbounded.hasBakedGrid(), "unbounded surface starts without a grid");
        const float h = unbounded.getHeightAt(123.0f, -456.0f);
        const float above = unbounded.distance(glm::vec3(123.0f, h + 10.0f, -456.0f));
        const float below = unbounded.distance(glm::vec3(123.0f, h - 10.0f, -456.0f));
        check(std::isfinite(h) && above > 0.0f && below < 0.0f &&
                  std::fabs(above) <= 10.0f + 1.0e-3f &&
                  std::fabs(below) <= 10.0f + 1.0e-3f,
              "unbounded Fibonacci surface gives conservative heightfield SDF signs");
    }

    // ── Settings ownership, fBM regression and loader selection ──────────
    OpenWorldTerrainSettings terrainDefaults;
    check(terrainDefaults.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm,
          "Open World terrain defaults select Classic fBM");
    const OpenWorldSurface::Parameters configFbm =
        OpenWorldTerrainConfig::terrainParameters();
    check(terrainDefaults.classicFbm.amplitude == configFbm.amplitude &&
              terrainDefaults.classicFbm.frequency == configFbm.frequency &&
              terrainDefaults.classicFbm.offset == configFbm.offset &&
              terrainDefaults.classicFbm.octaves == configFbm.octaves &&
              terrainDefaults.classicFbm.gain == configFbm.gain &&
              terrainDefaults.classicFbm.flattenOpenFields &&
              terrainDefaults.classicFbm.ridgedMountains &&
              terrainDefaults.classicFbm.baseShape ==
                  OpenWorldSurface::BaseShape::CappedCylinder,
          "default Classic fBM settings match OpenWorldTerrainConfig unchanged");
    const FibonacciTerrainParameters configFib =
        OpenWorldTerrainConfig::fibonacciParameters();
    check(terrainDefaults.fibonacci.seed == configFib.seed &&
              terrainDefaults.fibonacci.mapWidth == configFib.mapWidth &&
              terrainDefaults.fibonacci.mapDepth == configFib.mapDepth &&
              terrainDefaults.fibonacci.columnSamplingResolution ==
                  OpenWorldTerrainConfig::kTileSize &&
              terrainDefaults.fibonacci.waterLevel ==
                  OpenWorldTerrainConfig::kWaterLevel,
          "default Fibonacci settings match OpenWorldTerrainConfig");

    OpenWorldTerrainSettings copy = terrainDefaults;
    copy.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
    copy.fibonacci.seed = 999u;
    copy.fibonacci.primaryRidgeAmplitude = 777.0f;
    check(terrainDefaults.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm &&
              terrainDefaults.fibonacci.seed != 999u &&
              terrainDefaults.fibonacci.primaryRidgeAmplitude != 777.0f,
          "editing Fibonacci settings never mutates the Classic fBM block/source");
    copy.classicFbm.amplitude = 123.0f;
    check(copy.fibonacci.primaryRidgeAmplitude == 777.0f &&
              terrainDefaults.classicFbm.amplitude == 512.0f,
          "editing Classic fBM settings never mutates Fibonacci settings");

    scene::LoadOptions loadA;
    check(loadA.openWorldTerrain.algorithm ==
              OpenWorldTerrainAlgorithm::ClassicFbm,
          "LoadOptions defaults to Classic fBM Open World terrain");
    loadA.openWorldTerrain.algorithm =
        OpenWorldTerrainAlgorithm::FibonacciCurves;
    loadA.openWorldTerrain.fibonacci.seed = 31415u;
    scene::LoadOptions loadB = loadA;
    loadB.openWorldTerrain.fibonacci.seed = 27182u;
    loadB.openWorldTerrain.algorithm =
        OpenWorldTerrainAlgorithm::ClassicFbm;
    check(loadA.openWorldTerrain.algorithm ==
              OpenWorldTerrainAlgorithm::FibonacciCurves &&
              loadA.openWorldTerrain.fibonacci.seed == 31415u &&
              loadB.openWorldTerrain.fibonacci.seed == 27182u &&
              loadB.openWorldTerrain.algorithm ==
                  OpenWorldTerrainAlgorithm::ClassicFbm,
          "LoadOptions value copies keep independent per-tab terrain snapshots");

    OpenWorldTerrainSettings loaderSettings = terrainDefaults;
    loaderSettings.algorithm = OpenWorldTerrainAlgorithm::FibonacciCurves;
    loaderSettings.fibonacci.seed = 8888u;
    loaderSettings.fibonacci.maxHeight = 1.0e9f;
    loaderSettings.sanitize();
    check(loaderSettings.algorithm ==
              OpenWorldTerrainAlgorithm::FibonacciCurves &&
              loaderSettings.fibonacci.seed == 8888u &&
              loaderSettings.fibonacci.maxHeight <= 1024.0f,
          "Open World terrain snapshots sanitize per-scene Fibonacci settings");

    const OpenWorldTerrainSettings dynamicDefaults =
        DynamicMaterialsLoader::defaultTerrainSettings();
    check(dynamicDefaults.algorithm ==
              OpenWorldTerrainAlgorithm::ClassicFbm &&
              dynamicDefaults.classicFbm.amplitude == configFbm.amplitude &&
              dynamicDefaults.classicFbm.ridgedMountains &&
              dynamicDefaults.classicFbm.flattenOpenFields &&
              dynamicDefaults.fibonacci.seed == configFib.seed,
          "DynamicMaterialsLoader keeps Classic fBM terrain unchanged");

    // Classic fBM surface still behaves after the shared grid extraction.
    const OpenWorldSurface fbmSurface(configFbm, mapBox, 16.0f);
    const OpenWorldSurface::Parameters fbmParams = fbmSurface.parameters();
    check(fbmParams.amplitude == configFbm.amplitude &&
              fbmParams.frequency == configFbm.frequency &&
              fbmParams.offset == configFbm.offset &&
              fbmParams.octaves == configFbm.octaves &&
              fbmParams.baseShape == OpenWorldSurface::BaseShape::CappedCylinder,
          "existing OpenWorldSurface parameters and BaseShape remain intact");
    const glm::vec3 fbmSample(137.0f, 251.0f, -413.0f);
    const OpenWorldSurface fbmFresh(configFbm, mapBox, 16.0f);
    check(bits(fbmSurface.distance(fbmSample)) ==
              bits(fbmFresh.distance(fbmSample)),
          "Classic fBM baked SDF remains deterministic after shared grid extraction");
    bool fieldsDiffer = false;
    bool fieldsFinite = true;
    for (const glm::vec2& s : heightSamples) {
        const float fibAtSample = surface.getHeightAt(s.x, s.y);
        const float fbmAtSample = fbmSurface.getHeightAt(s.x, s.y);
        if (!std::isfinite(fibAtSample) || !std::isfinite(fbmAtSample))
            fieldsFinite = false;
        if (std::fabs(fibAtSample - fbmAtSample) > 10.0f)
            fieldsDiffer = true;
    }
    check(fieldsFinite && fieldsDiffer,
          "Fibonacci and Classic fBM produce distinct terrain fields");

    // Default Open World generator selection is independent of Fibonacci edits.
    OpenWorldTerrainSettings selection = terrainDefaults;
    selection.fibonacci.seed = 104729u;
    selection.fibonacci.hierarchyDepth = 4;
    check(selection.algorithm == OpenWorldTerrainAlgorithm::ClassicFbm &&
              selection.classicFbm.amplitude == 512.0f &&
              selection.classicFbm.frequency == 1.0f / 4096.0f &&
              selection.classicFbm.ridgeAmplitude == 160.0f,
          "Fibonacci edits leave the default Classic fBM selection/parameters untouched");

    std::printf("fibonacci terrain test: %d checks, %d failure(s)\n",
                checks, failures);
    return failures == 0 ? 0 : 1;
}
