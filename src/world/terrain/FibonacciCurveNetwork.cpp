#include "src/world/terrain/FibonacciCurveNetwork.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>

namespace {

constexpr std::array<int, 8> kFibonacci = {1, 2, 3, 5, 8, 13, 21, 34};
constexpr int kMaxCurves = 4096;
constexpr int kMaxSegments = 64;

std::uint32_t mix32(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

std::uint32_t hash32(std::uint32_t seed, std::uint32_t a,
                     std::uint32_t b, std::uint32_t c) {
    std::uint32_t h = seed;
    h = mix32(h ^ (a + 0x9e3779b9u + (h << 6) + (h >> 2)));
    h = mix32(h ^ (b + 0x85ebca6bu + (h << 6) + (h >> 2)));
    h = mix32(h ^ (c + 0xc2b2ae35u + (h << 6) + (h >> 2)));
    return h;
}

float rand01(std::uint32_t seed, std::uint32_t a,
             std::uint32_t b, std::uint32_t c = 0) {
    return static_cast<float>(hash32(seed, a, b, c) >> 8) *
           (1.0f / 16777216.0f);
}

float signedRand(std::uint32_t seed, std::uint32_t a,
                 std::uint32_t b, std::uint32_t c = 0) {
    return rand01(seed, a, b, c) * 2.0f - 1.0f;
}

float smoothstep(float edge0, float edge1, float x) {
    if (!(edge1 > edge0)) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

int primaryCurveCount(const FibonacciTerrainParameters& p) {
    const float referenceArea = 8192.0f * 8192.0f;
    const float areaRatio =
        std::sqrt((p.mapWidth * p.mapDepth) / referenceArea);
    const float target = 24.0f * areaRatio *
        p.primaryCurveDensity * p.curveDensity;
    return std::clamp(static_cast<int>(std::lround(target)), 4, 96);
}

struct ProfileShape {
    float coreScale = 1.0f;
    float exponent = 2.0f;
    float shoulder = 0.0f;
    float cutoffScale = 3.0f;
};

ProfileShape profileShapeFor(const FibonacciTerrainParameters& p) {
    ProfileShape shape;
    shape.shoulder = std::clamp(p.ridgeShoulderWidth, 0.0f, 1.0f);
    const float sharp = std::clamp(p.ridgeSharpness, 0.0f, 1.0f);
    switch (p.ridgeProfile) {
        case FibonacciRidgeProfile::SharpCrest:
            shape.coreScale = lerp(0.82f, 0.55f, sharp);
            shape.exponent = lerp(1.55f, 1.10f, sharp);
            break;
        case FibonacciRidgeProfile::BroadShoulder:
            shape.coreScale = lerp(1.28f, 1.00f, sharp);
            shape.exponent = lerp(2.80f, 2.00f, sharp);
            break;
        case FibonacciRidgeProfile::Gaussian:
        default:
            shape.coreScale = lerp(1.00f, 0.78f, sharp);
            shape.exponent = lerp(2.00f, 1.55f, sharp);
            break;
    }
    const float broadScale = 1.0f + 1.5f * shape.shoulder;
    shape.cutoffScale =
        3.0f * std::max(shape.coreScale, broadScale);
    return shape;
}

float profileCutoff(float width, const FibonacciTerrainParameters& p,
                    const ProfileShape& shape) {
    const float sigma = std::max(width, p.minimumFeatureWidth);
    return sigma * shape.cutoffScale;
}

float valleySigma(const FibonacciTerrainParameters& p) {
    return std::max(p.valleyWidth, p.minimumFeatureWidth);
}

float valleyCutoff(const FibonacciTerrainParameters& p) {
    return valleySigma(p) * 2.8f;
}

float ridgeProfileValue(float distance, float width,
                        const FibonacciTerrainParameters& p,
                        const ProfileShape& shape) {
    if (!(distance >= 0.0f)) return 0.0f;
    const float sigma = std::max(width, p.minimumFeatureWidth);
    const float cutoff = sigma * shape.cutoffScale;
    if (distance >= cutoff) return 0.0f;
    const float u = distance / sigma;
    const float core = std::exp(
        -0.5f * std::pow(std::max(u / shape.coreScale, 0.0f),
                         shape.exponent));
    const float broadScale = 1.0f + 1.5f * shape.shoulder;
    const float broad = std::exp(
        -0.5f * std::pow(std::max(u / broadScale, 0.0f), 2.0f));
    const float profile = lerp(core, broad, shape.shoulder);
    const float x = distance / cutoff;
    const float window = 1.0f - x * x;
    return profile * window * window;
}

float valleyCoverageValue(float distance, const FibonacciTerrainParameters& p) {
    if (!(distance >= 0.0f)) return 0.0f;
    const float sigma = valleySigma(p);
    const float cutoff = sigma * 2.8f;
    if (distance >= cutoff) return 0.0f;
    const float u = distance / sigma;
    const float value = std::exp(-0.5f * u * u);
    const float x = distance / cutoff;
    const float window = 1.0f - x * x;
    return value * window * window;
}

// Bounded, zero-preserving smooth maximum: if either input is zero it reduces
// exactly to the larger input; the added blend is at most half of the smaller
// contribution so intersecting curves cannot spike without bound.
float boundedSmoothMax(float a, float b, float smoothing) {
    const float hi = std::max(a, b);
    const float lo = std::min(a, b);
    if (!(lo > 0.0f)) return hi;
    const float k = std::min(std::max(smoothing, 0.0f), 2.0f * lo);
    if (!(k > 1.0e-5f)) return hi;
    const float h = std::clamp(0.5f + 0.5f * (a - b) / k, 0.0f, 1.0f);
    const float blended = b + (a - b) * h;
    return blended + k * h * (1.0f - h);
}

float hierarchyRatio(const FibonacciTerrainParameters& p, int level) {
    if (level <= 0) return 1.0f;
    const float prev = FibonacciCurveNetwork::fibonacciScale(
        p.fibonacciLevels, p.scaleNormalization, level - 1);
    const float next = FibonacciCurveNetwork::fibonacciScale(
        p.fibonacciLevels, p.scaleNormalization, level);
    if (!(prev > 1.0e-8f)) return 1.0f;
    return next / prev;
}

} // namespace

float FibonacciCurveNetwork::goldenAngle() {
    const float phi =
        0.5f * (1.0f + std::sqrt(5.0f));
    return 2.0f * std::numbers::pi_v<float> * (1.0f - 1.0f / phi);
}

float FibonacciCurveNetwork::goldenAngleFraction() {
    return goldenAngle() / (2.0f * std::numbers::pi_v<float>);
}

float FibonacciCurveNetwork::fibonacciScale(int fibonacciLevels,
                                            float scaleNormalization,
                                            int level) {
    const int levels = std::clamp(fibonacciLevels, 2, 8);
    const int lvl = std::clamp(level, 0, levels - 1);
    const int index = std::clamp(levels - 1 - lvl, 0, 7);
    const float ratio =
        static_cast<float>(kFibonacci[static_cast<std::size_t>(index)]) /
        static_cast<float>(kFibonacci[static_cast<std::size_t>(levels - 1)]);
    const float eta = std::clamp(scaleNormalization, 0.25f, 2.0f);
    return std::isfinite(ratio) && ratio > 0.0f
        ? std::pow(ratio, eta)
        : 1.0f;
}

std::vector<glm::vec2> FibonacciCurveNetwork::goldenAnchors(
    const FibonacciTerrainParameters& parameters, glm::vec2 mapCenter) {
    const FibonacciTerrainParameters p = parameters.validated();
    const int count = primaryCurveCount(p);
    const float thetaGolden = goldenAngle();
    const float theta0 = p.angularPhase +
        2.0f * std::numbers::pi_v<float> *
            rand01(p.seed, 101u, 7u);
    const float halfWidth = p.mapWidth * 0.5f;
    const float halfDepth = p.mapDepth * 0.5f;
    const float margin = 0.88f;
    std::vector<glm::vec2> anchors;
    anchors.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float indexJitter =
            (rand01(p.seed, static_cast<std::uint32_t>(i), 201u) - 0.5f) *
            0.35f;
        const float normalised = std::clamp(
            (static_cast<float>(i) + 0.5f + indexJitter) /
                static_cast<float>(count),
            0.0f, 1.0f);
        const float radius = std::sqrt(normalised);
        const float theta = static_cast<float>(i) * thetaGolden + theta0 +
            (rand01(p.seed, static_cast<std::uint32_t>(i), 202u) - 0.5f) *
                0.12f;
        const float sx = radius * std::cos(theta);
        const float sy = radius * std::sin(theta);
        // Equal-area disk-to-square mapping (Shirley-Chiu), adapted to the
        // actual rectangular map dimensions so the terrain is not a disk.
        const float u = sx * std::sqrt(std::max(0.0f, 1.0f - 0.5f * sy * sy));
        const float v = sy * std::sqrt(std::max(0.0f, 1.0f - 0.5f * sx * sx));
        glm::vec2 anchor(
            mapCenter.x + u * halfWidth * margin,
            mapCenter.y + v * halfDepth * margin);
        anchor.x = std::clamp(anchor.x,
                              mapCenter.x - halfWidth,
                              mapCenter.x + halfWidth);
        anchor.y = std::clamp(anchor.y,
                              mapCenter.y - halfDepth,
                              mapCenter.y + halfDepth);
        anchors.push_back(anchor);
    }
    return anchors;
}

FibonacciCurveNetwork::FibonacciCurveNetwork(
    const FibonacciTerrainParameters& parameters, glm::vec2 mapCenter)
    : params_(parameters.validated()),
      mapCenter_(mapCenter) {
    mapSize_ = glm::vec2(params_.mapWidth, params_.mapDepth);
    mapOrigin_ = mapCenter_ - mapSize_ * 0.5f;

    const std::vector<glm::vec2> anchors = goldenAnchors(params_, mapCenter_);
    curves_.reserve(static_cast<std::size_t>(anchors.size()) * 4u);
    const float twoPi = 2.0f * std::numbers::pi_v<float>;

    // ── Primary curves ───────────────────────────────────────────────────
    for (std::size_t i = 0; i < anchors.size(); ++i) {
        const std::uint32_t index = static_cast<std::uint32_t>(i);
        const float angle = params_.angularPhase +
            twoPi * rand01(params_.seed, index, 301u);
        const glm::vec2 direction(std::cos(angle), std::sin(angle));
        const glm::vec2 normal(-direction.y, direction.x);
        const float lengthVar =
            1.0f + params_.curveVariation *
                       signedRand(params_.seed, index, 302u) * 0.35f;
        const float widthVar =
            1.0f + params_.curveVariation *
                       signedRand(params_.seed, index, 303u) * 0.25f;
        const float ampVar =
            1.0f + params_.curveVariation *
                       signedRand(params_.seed, index, 304u) * 0.25f;
        const float length = std::max(
            params_.minimumFeatureWidth * 2.0f,
            params_.primaryLength * params_.globalScale * lengthVar);
        const float width = std::max(
            params_.minimumFeatureWidth,
            params_.primaryRidgeWidth * params_.globalScale * widthVar);
        const float amplitude = std::max(
            0.0f, params_.primaryRidgeAmplitude * ampVar);
        const float curvatureStrength = std::clamp(
            params_.curvatureStrength *
                (1.0f + params_.curveVariation *
                            signedRand(params_.seed, index, 305u) * 0.45f),
            0.0f, 0.55f);
        const float curvature = length * curvatureStrength;
        const float frequency = std::clamp(
            params_.curvatureFrequency *
                (1.0f + params_.curveVariation *
                            signedRand(params_.seed, index, 306u) * 0.25f),
            0.25f, 8.0f);

        FibonacciTerrainCurve curve;
        curve.direction = direction;
        curve.normal = normal;
        curve.length = length;
        curve.width = width;
        curve.amplitude = amplitude;
        curve.curvature = curvature;
        curve.curvatureFrequency = frequency;
        curve.phase = params_.angularPhase +
            twoPi * rand01(params_.seed, index, 307u);
        curve.seed = hash32(params_.seed, index, 300u, 0x1u);
        curve.level = 0;
        curve.parent = -1;
        // The Golden Angle anchor is the midpoint of the straight baseline;
        // the curve origin is its actual t=0 start point.
        const glm::vec2 midpoint = anchors[i];
        curve.origin = midpoint - direction * (length * 0.5f);
        finalizeCurve(curve);
        curves_.push_back(std::move(curve));
    }

    // ── Recursive hierarchical branching (breadth-first level order) ────
    std::size_t levelBegin = 0;
    std::size_t levelEnd = curves_.size();
    for (int level = 0;
         level + 1 < params_.hierarchyDepth && levelBegin < levelEnd &&
         curves_.size() < static_cast<std::size_t>(kMaxCurves);
         ++level) {
        const std::size_t nextBegin = curves_.size();
        const float fibRatio = hierarchyRatio(params_, level + 1);
        const float baseWidthFactor = fibRatio * params_.widthScale *
                                      params_.childWidthScale;
        const float baseLengthFactor = fibRatio * params_.lengthScale *
                                       params_.childLengthScale;
        const float baseAmpFactor = fibRatio * params_.amplitudeScale *
                                    params_.childAmplitudeScale;
        const float baseExpected = 2.0f * params_.branchDensity *
            params_.hierarchicalDensity *
            std::pow(0.72f, static_cast<float>(level));

        for (std::size_t parentIndex = levelBegin;
             parentIndex < levelEnd &&
             curves_.size() < static_cast<std::size_t>(kMaxCurves);
             ++parentIndex) {
            const FibonacciTerrainCurve parent = curves_[parentIndex];
            const float baseChildWidth = parent.width * baseWidthFactor;
            if (!(baseChildWidth >= params_.minimumFeatureWidth)) {
                continue;
            }
            const float baseChildLength = parent.length * baseLengthFactor;
            if (!(baseChildLength >= params_.minimumFeatureWidth * 2.0f)) {
                continue;
            }
            if (!(baseAmpFactor > 1.0e-5f) || !(parent.amplitude > 0.0f)) {
                continue;
            }
            if (!(baseExpected > 0.01f) || !(parent.amplitude > 0.0f)) {
                continue;
            }
            const float chance = rand01(
                parent.seed, static_cast<std::uint32_t>(level), 401u);
            int childCount = static_cast<int>(
                std::floor(baseExpected + chance));
            childCount = std::clamp(childCount, 0, 5);
            if (childCount <= 0) continue;
            if (curves_.size() + static_cast<std::size_t>(childCount) >
                static_cast<std::size_t>(kMaxCurves)) {
                childCount = static_cast<int>(
                    static_cast<std::size_t>(kMaxCurves) - curves_.size());
            }
            if (childCount <= 0) break;

            std::array<float, 5> positions{};
            const float goldenFraction = goldenAngleFraction();
            for (int j = 0; j < childCount; ++j) {
                const float jitter = (rand01(
                    parent.seed, static_cast<std::uint32_t>(j), 402u) -
                    0.5f) * params_.branchVariation * 0.30f;
                float fraction = 0.5f +
                    static_cast<float>(j + 1) * goldenFraction + jitter;
                fraction -= std::floor(fraction);
                positions[static_cast<std::size_t>(j)] =
                    0.14f + 0.72f * fraction;
            }
            std::sort(positions.begin(), positions.begin() + childCount);

            for (int j = 0; j < childCount; ++j) {
                const std::uint32_t branch =
                    static_cast<std::uint32_t>(level * 16 + j);
                const float t = positions[static_cast<std::size_t>(j)];
                const glm::vec2 branchOrigin = parent.positionAt(t);
                const glm::vec2 parentTangent = parent.tangentAt(t);
                const float parentAngle =
                    std::atan2(parentTangent.y, parentTangent.x);
                const float goldenPhase = std::fmod(
                    rand01(parent.seed, branch, 403u) +
                        static_cast<float>(j + 1) * goldenFraction + 0.5f,
                    1.0f);
                const float goldenSigned = std::sin(twoPi * goldenPhase);
                const float variationSigned =
                    signedRand(parent.seed, branch, 404u);
                const float goldenInfluence =
                    std::clamp(params_.goldenAngleInfluence, 0.0f, 1.0f);
                const float mixed =
                    (1.0f - goldenInfluence) * variationSigned +
                    goldenInfluence * goldenSigned;
                const float magnitude =
                    0.65f + 0.35f *
                        rand01(parent.seed, branch, 405u);
                const float childAngle = parentAngle +
                    params_.branchAngle * mixed * magnitude;
                const glm::vec2 childDirection(
                    std::cos(childAngle), std::sin(childAngle));
                const glm::vec2 childNormal(
                    -childDirection.y, childDirection.x);

                const float lengthVar = 1.0f +
                    params_.branchVariation *
                        signedRand(parent.seed, branch, 406u) * 0.22f;
                const float widthVar = 1.0f +
                    params_.branchVariation *
                        signedRand(parent.seed, branch, 407u) * 0.18f;
                const float ampVar = 1.0f +
                    params_.branchVariation *
                        signedRand(parent.seed, branch, 408u) * 0.18f;
                const float childLength = std::max(
                    params_.minimumFeatureWidth * 2.0f,
                    baseChildLength * lengthVar);
                const float childWidth = std::max(
                    params_.minimumFeatureWidth,
                    baseChildWidth * widthVar);
                const float childAmplitude = std::max(
                    0.0f, parent.amplitude * baseAmpFactor * ampVar);

                const float parentCurvatureStrength =
                    parent.length > 1.0e-5f
                        ? parent.curvature / parent.length
                        : params_.curvatureStrength;
                const float curvatureVar = 1.0f +
                    params_.branchCurvatureVariation *
                        signedRand(parent.seed, branch, 409u) * 0.5f;
                const float childCurvatureStrength = std::clamp(
                    parentCurvatureStrength * curvatureVar, 0.0f, 0.55f);
                const float childFrequency = std::clamp(
                    parent.curvatureFrequency *
                        (1.0f + params_.branchCurvatureVariation *
                                    signedRand(parent.seed, branch, 410u) *
                                    0.35f),
                    0.25f, 8.0f);

                FibonacciTerrainCurve child;
                child.origin = branchOrigin;
                child.direction = childDirection;
                child.normal = childNormal;
                child.length = childLength;
                child.width = childWidth;
                child.amplitude = childAmplitude;
                child.curvature = childLength * childCurvatureStrength;
                child.curvatureFrequency = childFrequency;
                child.phase = twoPi *
                    rand01(parent.seed, branch, 411u);
                child.seed = hash32(parent.seed, branch, 412u, 0x2u);
                child.level = level + 1;
                child.parent = static_cast<int>(parentIndex);
                finalizeCurve(child);
                curves_.push_back(std::move(child));
            }
        }
        levelBegin = nextBegin;
        levelEnd = curves_.size();
    }

    binSize_ = std::max(128.0f, std::min(mapSize_.x, mapSize_.y) / 32.0f);
    buildSpatialIndex();
}

void FibonacciCurveNetwork::finalizeCurve(FibonacciTerrainCurve& curve) const {
    const int segments = std::clamp(params_.curveDetailLevel, 8, kMaxSegments);
    curve.points.resize(static_cast<std::size_t>(segments) + 1);
    for (int i = 0; i <= segments; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(segments);
        curve.points[static_cast<std::size_t>(i)] = curve.positionAt(t);
    }

    // Conservative analytic bounding box: linear baseline endpoints plus the
    // full lateral sine amplitude (sin(...)-sin(phase) lies in [-2, 2]).
    const glm::vec2 baselineEnd =
        curve.origin + curve.direction * curve.length;
    const float lateralReach = 2.0f * std::abs(curve.curvature);
    const glm::vec2 normalExtent(
        std::abs(curve.normal.x) * lateralReach,
        std::abs(curve.normal.y) * lateralReach);
    glm::vec2 centerMin(
        std::min(curve.origin.x, baselineEnd.x) - normalExtent.x,
        std::min(curve.origin.y, baselineEnd.y) - normalExtent.y);
    glm::vec2 centerMax(
        std::max(curve.origin.x, baselineEnd.x) + normalExtent.x,
        std::max(curve.origin.y, baselineEnd.y) + normalExtent.y);

    const ProfileShape shape = profileShapeFor(params_);
    const float ridgeReach = profileCutoff(curve.width, params_, shape);
    const float valleyReach = valleyCutoff(params_);
    curve.influenceRadius = std::max(ridgeReach, valleyReach);
    curve.boundsMin = centerMin - glm::vec2(curve.influenceRadius);
    curve.boundsMax = centerMax + glm::vec2(curve.influenceRadius);
}

void FibonacciCurveNetwork::buildSpatialIndex() {
    binsX_ = std::max(1, static_cast<int>(std::ceil(mapSize_.x / binSize_)));
    binsZ_ = std::max(1, static_cast<int>(std::ceil(mapSize_.y / binSize_)));
    bins_.assign(static_cast<std::size_t>(binsX_) *
                     static_cast<std::size_t>(binsZ_),
                 {});
    const glm::vec2 mapMin = mapOrigin_;
    const glm::vec2 mapMax = mapOrigin_ + mapSize_;
    for (std::size_t i = 0; i < curves_.size(); ++i) {
        const FibonacciTerrainCurve& curve = curves_[i];
        glm::vec2 bmin = curve.boundsMin - glm::vec2(1.0e-3f);
        glm::vec2 bmax = curve.boundsMax + glm::vec2(1.0e-3f);
        if (bmax.x < mapMin.x || bmin.x > mapMax.x ||
            bmax.y < mapMin.y || bmin.y > mapMax.y) {
            continue;
        }
        bmin = glm::max(bmin, mapMin);
        bmax = glm::min(bmax, mapMax);
        const int x0 = std::clamp(
            static_cast<int>(std::floor((bmin.x - mapMin.x) / binSize_)),
            0, binsX_ - 1);
        const int x1 = std::clamp(
            static_cast<int>(std::floor((bmax.x - mapMin.x) / binSize_)),
            0, binsX_ - 1);
        const int z0 = std::clamp(
            static_cast<int>(std::floor((bmin.y - mapMin.y) / binSize_)),
            0, binsZ_ - 1);
        const int z1 = std::clamp(
            static_cast<int>(std::floor((bmax.y - mapMin.y) / binSize_)),
            0, binsZ_ - 1);
        for (int z = z0; z <= z1; ++z) {
            for (int x = x0; x <= x1; ++x) {
                bins_[static_cast<std::size_t>(z) *
                          static_cast<std::size_t>(binsX_) +
                      static_cast<std::size_t>(x)]
                    .push_back(static_cast<std::uint32_t>(i));
            }
        }
    }
}

const std::vector<std::uint32_t>& FibonacciCurveNetwork::candidatesAt(
    float x, float z) const {
    constexpr float kEdgeEpsilon = 1.0e-3f;
    if (x < mapOrigin_.x - kEdgeEpsilon ||
        x > mapOrigin_.x + mapSize_.x + kEdgeEpsilon ||
        z < mapOrigin_.y - kEdgeEpsilon ||
        z > mapOrigin_.y + mapSize_.y + kEdgeEpsilon) {
        return emptyCandidates_;
    }
    const int bx = std::clamp(
        static_cast<int>(std::floor((x - mapOrigin_.x) / binSize_)),
        0, binsX_ - 1);
    const int bz = std::clamp(
        static_cast<int>(std::floor((z - mapOrigin_.y) / binSize_)),
        0, binsZ_ - 1);
    return bins_[static_cast<std::size_t>(bz) *
                     static_cast<std::size_t>(binsX_) +
                 static_cast<std::size_t>(bx)];
}

std::size_t FibonacciCurveNetwork::candidateCount(float x, float z) const {
    return candidatesAt(x, z).size();
}

float FibonacciCurveNetwork::heightAt(float x, float z) const {
    if (!std::isfinite(x) || !std::isfinite(z)) {
        return params_.baseElevation;
    }
    const std::vector<std::uint32_t>& candidates = candidatesAt(x, z);
    const ProfileShape shape = profileShapeFor(params_);
    float ridgeField = 0.0f;
    float coverage = 0.0f;
    const float twoPi = 2.0f * std::numbers::pi_v<float>;

    for (const std::uint32_t index : candidates) {
        if (index >= curves_.size()) continue;
        const FibonacciTerrainCurve& curve = curves_[index];
        const glm::vec2 coreMin =
            curve.boundsMin + glm::vec2(curve.influenceRadius);
        const glm::vec2 coreMax =
            curve.boundsMax - glm::vec2(curve.influenceRadius);
        const float dx = std::max(
            std::max(coreMin.x - x, 0.0f), x - coreMax.x);
        const float dz = std::max(
            std::max(coreMin.y - z, 0.0f), z - coreMax.y);
        const float reach = curve.influenceRadius + 0.05f;
        if (dx * dx + dz * dz > reach * reach) {
            continue;
        }

        float closestT = 0.0f;
        const float distance = curve.distanceTo(x, z, &closestT);
        if (!(distance <= curve.influenceRadius)) continue;

        const float profileReach = profileCutoff(curve.width, params_, shape);
        if (distance <= profileReach) {
            const float profile =
                ridgeProfileValue(distance, curve.width, params_, shape);
            if (profile > 0.0f) {
                const float modulationPhase =
                    twoPi * rand01(curve.seed, 501u, 0u);
                const float modulationFrequency =
                    1.0f + 0.8f * rand01(curve.seed, 502u, 0u);
                const float modulation = 1.0f +
                    params_.curveVariation * 0.22f *
                        std::sin(twoPi * modulationFrequency * closestT +
                                 modulationPhase);
                const float contribution = std::max(
                    0.0f, curve.amplitude * params_.amplitude * profile *
                              modulation);
                ridgeField = boundedSmoothMax(
                    ridgeField, contribution, params_.compositionSmoothing);
            }
        }
        const float localCoverage = valleyCoverageValue(distance, params_);
        if (localCoverage > coverage) coverage = localCoverage;
    }

    const float cappedRidge =
        std::min(ridgeField, params_.maxHeightContribution);
    const float valleyDepth =
        std::max(0.0f, params_.valleyDepth * params_.amplitude);
    const float carve = valleyDepth *
        (1.0f - smoothstep(0.10f, 0.80f, coverage));
    float height = params_.baseElevation + cappedRidge - carve;
    const float lower = params_.baseElevation - valleyDepth;
    const float upper = params_.maxHeight;
    if (lower <= upper) {
        height = std::clamp(height, lower, upper);
    } else {
        height = std::min(height, upper);
    }
    return std::isfinite(height) ? height : params_.baseElevation;
}

std::size_t FibonacciCurveNetwork::spatialEntryCount() const {
    std::size_t entries = 0;
    for (const auto& bin : bins_) entries += bin.size();
    return entries;
}

std::size_t FibonacciCurveNetwork::curvePointCount() const {
    std::size_t points = 0;
    for (const auto& curve : curves_) points += curve.points.size();
    return points;
}

std::size_t FibonacciCurveNetwork::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    bytes += curves_.capacity() * sizeof(FibonacciTerrainCurve);
    for (const auto& curve : curves_) {
        bytes += curve.points.capacity() * sizeof(glm::vec2);
    }
    bytes += bins_.capacity() * sizeof(std::vector<std::uint32_t>);
    for (const auto& bin : bins_) {
        bytes += bin.capacity() * sizeof(std::uint32_t);
    }
    return bytes;
}
