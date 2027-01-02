#include "src/world/planetary/EarthTerrainSdf.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

#include <stb/stb_perlin.h>

#include "src/core/math/geometry/BoundingCube.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

uint64_t splitmix64(uint64_t& state) {
    state += 0x9e3779b97f4a7c15ull;
    uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

glm::vec3 hashOffset(uint64_t seed, uint32_t salt) {
    uint64_t state = seed * 0x9e3779b97f4a7c15ull ^
                     (static_cast<uint64_t>(salt) * 0xbf58476d1ce4e5b9ull) ^
                     0x94d049bb133111ebull;
    auto component = [&](uint32_t index) {
        uint64_t s = state + static_cast<uint64_t>(index) * 0x632be59bd9b4e019ull;
        const uint64_t v = splitmix64(s);
        return static_cast<float>(v >> 40) * (1.0f / 16777216.0f) * 64.0f - 32.0f;
    };
    return glm::vec3(component(0), component(1), component(2));
}

glm::vec3 normalizedOrFallback(const glm::vec3& direction) {
    const float len = glm::length(direction);
    if (!std::isfinite(len) || len < 1.0e-6f)
        return glm::vec3(0.0f, 0.0f, 1.0f);
    return direction / len;
}

glm::vec3 directionFromLatLon(float latitudeDeg, float longitudeDeg) {
    const float lat = glm::radians(latitudeDeg);
    const float lon = glm::radians(longitudeDeg);
    const float cosLat = std::cos(lat);
    // Matches PlanetaryGeodeticCoordinate: +Y spin axis, +X longitude 0,
    // +Z longitude +90 degrees.
    return normalizedOrFallback(glm::vec3(cosLat * std::cos(lon),
                                          std::sin(lat),
                                          cosLat * std::sin(lon)));
}

} // namespace

EarthTerrainSdf::EarthTerrainSdf(const EarthTerrainParameters& parameters)
    : parameters_(parameters) {
    std::string error;
    if (!parameters_.isValid(&error)) {
        parameters_ = EarthTerrainParameters{};
    }
    baseRadius_ = parameters_.baseRadiusMeters;
    seaLevel_ = parameters_.seaLevelMeters;
    buildContinents();
    buildNoiseAndSlopeBounds();
    m_center = glm::vec3(0.0f);
    m_sphere = BoundingSphere(glm::vec3(0.0f),
                              baseRadius_ + maxRelief_ * 1.02f + 64.0f);
}

void EarthTerrainSdf::buildContinents() {
    continents_.clear();
    struct BlobSpec {
        float latitudeDeg;
        float longitudeDeg;
        float angularRadiusDeg;
        float weight;
    };
    // Deterministic fictional/procedural continental layout. These are not a
    // measured Earth coastline; the seed perturbs the noise field and coasts.
    const BlobSpec blobs[] = {
        {48.0f, -100.0f, 46.0f, 1.00f},   // large northern continent
        {-18.0f, -62.0f, 34.0f, 1.00f},   // southern continent
        {10.0f, 20.0f, 46.0f, 1.00f},     // central/equatorial continent
        {48.0f, 85.0f, 52.0f, 1.00f},     // broad eastern continent
        {-27.0f, 134.0f, 27.0f, 0.96f},   // southern island continent
        {-78.0f, 20.0f, 34.0f, 0.92f},    // south polar land
        {74.0f, -42.0f, 19.0f, 0.86f},    // northern island
        {19.0f, -156.0f, 14.0f, 0.88f},   // island chain
        {-42.0f, 171.0f, 13.0f, 0.86f},
        {6.0f, 112.0f, 12.0f, 0.84f},
        {-21.0f, 47.0f, 11.0f, 0.84f},
        {36.0f, -29.0f, 12.0f, 0.84f},
        {57.0f, 156.0f, 11.0f, 0.82f},
        {-52.0f, -72.0f, 10.0f, 0.82f},
    };
    continents_.reserve(sizeof(blobs) / sizeof(blobs[0]));
    for (const BlobSpec& spec : blobs) {
        ContinentBlob blob;
        blob.direction = directionFromLatLon(spec.latitudeDeg,
                                             spec.longitudeDeg);
        blob.angularRadiusRad = glm::radians(spec.angularRadiusDeg);
        blob.weight = spec.weight;
        continents_.push_back(blob);
    }
}

void EarthTerrainSdf::buildNoiseAndSlopeBounds() {
    landThreshold_ = 0.32f;
    landTransition_ = 0.085f;
    continentOctaves_.clear();
    baseOctaves_.clear();
    ridgeOctaves_.clear();
    detailOctaves_.clear();
    oceanOctaves_.clear();

    const float seed = static_cast<float>(parameters_.seed % 1000003ull);
    const auto offset = [&](uint32_t salt) {
        return hashOffset(parameters_.seed, salt);
    };

    struct OctaveSpec {
        uint32_t salt;
        float frequency;
        float amplitude;
    };
    const OctaveSpec continentSpecs[] = {
        {1u, 2.7f, 0.150f},
        {2u, 6.1f, 0.065f}};
    const OctaveSpec baseSpecs[] = {
        {11u, 2.4f, 280.0f},
        {12u, 5.1f, 120.0f},
        {13u, 10.3f, 45.0f}};
    const OctaveSpec ridgeSpecs[] = {
        {21u, 7.5f, 2300.0f},
        {22u, 16.0f, 900.0f},
        {23u, 34.0f, 320.0f}};
    const OctaveSpec detailSpecs[] = {
        {31u, 18.0f, 80.0f},
        {32u, 45.0f, 32.0f},
        {33u, 110.0f, 13.0f},
        {34u, 280.0f, 5.0f},
        {35u, 700.0f, 2.0f},
        {36u, 1800.0f, 0.8f},
        {37u, 5000.0f, 0.35f}};
    const OctaveSpec oceanSpecs[] = {
        {41u, 3.1f, 360.0f},
        {42u, 8.4f, 140.0f}};

    const float continentScale = parameters_.continentReliefScale;
    const float mountainScale = parameters_.mountainReliefScale;
    const float detailScale = parameters_.detailReliefScale;
    const float oceanScale = parameters_.oceanDepthScale;
    (void)seed;

    for (const OctaveSpec& spec : continentSpecs)
        continentOctaves_.push_back({spec.frequency, spec.amplitude,
                                     offset(spec.salt)});
    for (const OctaveSpec& spec : baseSpecs)
        baseOctaves_.push_back({spec.frequency, spec.amplitude * continentScale,
                                offset(spec.salt)});
    for (const OctaveSpec& spec : ridgeSpecs)
        ridgeOctaves_.push_back({spec.frequency, spec.amplitude * mountainScale,
                                 offset(spec.salt)});
    for (const OctaveSpec& spec : detailSpecs)
        detailOctaves_.push_back({spec.frequency, spec.amplitude * detailScale,
                                  offset(spec.salt)});
    for (const OctaveSpec& spec : oceanSpecs)
        oceanOctaves_.push_back({spec.frequency, spec.amplitude * oceanScale,
                                 offset(spec.salt)});

    plateauOffset_ = offset(51u);
    valleyOffset_ = offset(52u);
    riverOffset_ = offset(53u);
    lakeOffset_ = offset(54u);
    moistureOffset_ = offset(55u);
    mountainOffset_ = offset(56u);

    // Conservative analytic bounds. Every stb_perlin_noise3 derivative is
    // bounded by 3 per unit frequency; ridged (1-|n|)^2 contributes 6 per unit
    // frequency. Feature masks and smoothstep transitions add generous terms.
    float octaveSlope = 0.0f;
    auto addLinear = [&](const std::vector<NoiseOctave>& octaves, float mult) {
        for (const NoiseOctave& o : octaves)
            octaveSlope += o.amplitude * o.frequency * 3.0f * mult;
    };
    addLinear(continentOctaves_, 1.0f);
    addLinear(baseOctaves_, 1.0f);
    addLinear(ridgeOctaves_, 2.0f);
    addLinear(detailOctaves_, 1.0f);
    addLinear(oceanOctaves_, 1.0f);

    float blobSlope = 0.0f;
    for (const ContinentBlob& blob : continents_) {
        // max d/dtheta (1 - (theta/r)^2)^2 = 1.54 * weight / r
        blobSlope += blob.weight * 1.54f /
                     std::max(blob.angularRadiusRad, 0.05f);
    }
    const float macroFieldSlope =
        blobSlope + [&]() {
            float s = 0.0f;
            for (const NoiseOctave& o : continentOctaves_)
                s += o.amplitude * o.frequency * 3.0f;
            return s;
        }();
    const float maskSlope = (0.75f / std::max(landTransition_, 0.02f)) *
                            macroFieldSlope;

    const float mountainMaskSlope =
        (1.5f / 0.34f) * mountainFrequency_ * 3.0f;
    const float ridgeSum = [&]() {
        float s = 0.0f;
        for (const NoiseOctave& o : ridgeOctaves_) s += o.amplitude;
        return s;
    }();
    const float baseSum = [&]() {
        float s = 0.0f;
        for (const NoiseOctave& o : baseOctaves_) s += o.amplitude;
        return s;
    }();
    const float oceanSum = [&]() {
        float s = 0.0f;
        for (const NoiseOctave& o : oceanOctaves_) s += o.amplitude;
        return s;
    }();

    const float landPeak = 22.0f + 480.0f * continentScale +
                           baseSum * 0.9f + ridgeSum +
                           1400.0f * continentScale + 300.0f;
    const float oceanDepthPeak = (20.0f + 4300.0f + 3800.0f + 300.0f) * oceanScale +
                                 oceanSum;
    maxRelief_ = std::max(landPeak, oceanDepthPeak) + 128.0f;
    minRelief_ = -(oceanDepthPeak + 128.0f);

    // Height change per radian including masks, plateau/valley/river/lake
    // carving and polar ice. smoothstep derivative max is 1.5/edgeWidth.
    const float continentMaskDerivative =
        0.75f / std::max(landTransition_, 0.02f);
    const float shoreDerivative = 1.5f / 0.36f;
    const float plateauMaskSlope =
        (1.5f / 0.20f) * plateauFrequency_ * 3.0f;
    const float carvingMaskDerivative =
        std::max(1.5f / 0.11f * valleyFrequency_ * 3.0f,
                 std::max(1.5f / 0.055f * riverFrequency_ * 3.0f,
                          1.5f / 0.13f * lakeFrequency_ * 3.0f));
    const float heightSlope =
        octaveSlope +
        macroFieldSlope *
            (480.0f * continentScale * continentMaskDerivative +
             1400.0f * continentScale * continentMaskDerivative +
             (4300.0f + 300.0f + 300.0f) * oceanScale * shoreDerivative +
             300.0f * 1.5f) +
        ridgeSum * mountainMaskSlope +
        baseSum * maskSlope +
        (1400.0f * continentScale) * plateauMaskSlope +
        std::max(520.0f + 130.0f + 260.0f, 0.0f) *
            std::max(carvingMaskDerivative, 0.0f) * 0.35f;
    maxSlope_ = heightSlope / baseRadius_;
    if (!std::isfinite(maxSlope_) || maxSlope_ < 0.0f) maxSlope_ = 0.02f;
    // Extra 1.5 safety margin over the analytic estimate.
    maxSlope_ *= 1.5f;
    lipschitzFactor_ = std::sqrt(1.0f + maxSlope_ * maxSlope_);
    if (!std::isfinite(lipschitzFactor_) || lipschitzFactor_ < 1.0f)
        lipschitzFactor_ = 1.0f;

}

float EarthTerrainSdf::noiseFbm(
    const glm::vec3& unitDirection,
    const std::vector<NoiseOctave>& octaves) const {
    float total = 0.0f;
    for (const NoiseOctave& octave : octaves) {
        const glm::vec3 q = unitDirection * octave.frequency + octave.offset;
        total += octave.amplitude *
                 stb_perlin_noise3(q.x, q.y, q.z, 0, 0, 0);
    }
    return total;
}

float EarthTerrainSdf::ridgeFbm(
    const glm::vec3& unitDirection,
    const std::vector<NoiseOctave>& octaves) const {
    float total = 0.0f;
    for (const NoiseOctave& octave : octaves) {
        const glm::vec3 q = unitDirection * octave.frequency + octave.offset;
        const float n = stb_perlin_noise3(q.x, q.y, q.z, 0, 0, 0);
        const float ridge = 1.0f - std::fabs(n);
        total += octave.amplitude * ridge * ridge;
    }
    return total;
}

float EarthTerrainSdf::continentField(const glm::vec3& unitDirection) const {
    float total = 0.0f;
    for (const ContinentBlob& blob : continents_) {
        const float c = std::clamp(glm::dot(unitDirection, blob.direction),
                                   -1.0f, 1.0f);
        const float angle = std::acos(c);
        const float x = std::clamp(angle / blob.angularRadiusRad, 0.0f, 1.0f);
        const float t = 1.0f - x * x;
        total += blob.weight * t * t;
    }
    return total;
}

EarthTerrainSdf::FieldComponents EarthTerrainSdf::evaluateField(
    const glm::vec3& unitDirection) const {
    const glm::vec3 dir = unitDirection;
    const float continentScale = parameters_.continentReliefScale;
    const float detailScale = parameters_.detailReliefScale;
    const float oceanScale = parameters_.oceanDepthScale;

    const float continentSum = continentField(dir);
    const float macroNoise = noiseFbm(dir, continentOctaves_);
    const float macro = continentSum + macroNoise;
    const float landMask = [&]() {
        const float t = std::clamp(
            (macro - (landThreshold_ - landTransition_)) /
                (2.0f * landTransition_),
            0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }();

    const float base = noiseFbm(dir, baseOctaves_);
    const float ridge = ridgeFbm(dir, ridgeOctaves_);
    const float detail = noiseFbm(dir, detailOctaves_);
    const float oceanNoise = noiseFbm(dir, oceanOctaves_);

    auto perlinAt = [&](float frequency, const glm::vec3& offset) {
        const glm::vec3 q = dir * frequency + offset;
        return stb_perlin_noise3(q.x, q.y, q.z, 0, 0, 0);
    };
    const float mountainNoise = perlinAt(mountainFrequency_, mountainOffset_);
    const float plateauNoise = perlinAt(plateauFrequency_, plateauOffset_);
    const float valleyNoise = perlinAt(valleyFrequency_, valleyOffset_);
    const float riverNoise = perlinAt(riverFrequency_, riverOffset_);
    const float lakeNoise = perlinAt(lakeFrequency_, lakeOffset_);
    const float moistureNoise = perlinAt(moistureFrequency_, moistureOffset_);

    const float lat = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    const float absLat = std::fabs(lat);
    const float polarMask = [&]() {
        const float t = std::clamp(
            (absLat - glm::radians(66.0f)) /
                (glm::radians(78.0f) - glm::radians(66.0f)),
            0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }();

    const float landInterior = [&]() {
        const float t = std::clamp((landMask - 0.45f) / 0.40f, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }();
    const float mountainMask =
        [&]() {
            const float t = std::clamp((mountainNoise - 0.08f) / 0.36f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }() * landInterior;
    const float plateauMask =
        [&]() {
            const float t = std::clamp((plateauNoise - 0.16f) / 0.20f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }() * landInterior;
    const float valleyMask =
        (1.0f - [&]() {
            const float t = std::clamp(std::fabs(valleyNoise) / 0.11f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }()) * landInterior;
    const float riverMask =
        (1.0f - [&]() {
            const float t = std::clamp(std::fabs(riverNoise) / 0.055f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }()) *
        [&]() {
            const float t = std::clamp((landMask - 0.42f) / 0.28f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }() *
        [&]() {
            const float t = std::clamp((macro - landThreshold_ - 0.06f) /
                                           0.18f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }();
    const float lakeMask =
        [&]() {
            const float t = std::clamp((lakeNoise - 0.20f) / 0.13f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }() *
        [&]() {
            const float t = std::clamp((landMask - 0.46f) / 0.28f,
                                       0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }();

    const float shore = std::clamp(
        (landThreshold_ - macro) / 0.36f, 0.0f, 1.0f);
    const float shoreSmooth = shore * shore * (3.0f - 2.0f * shore);
    const float deepSmooth = [&]() {
        const float t = std::clamp((shore - 0.45f) / 0.55f, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }();
    const float oceanFloor =
        -(20.0f + 4300.0f * shoreSmooth + 3800.0f * deepSmooth +
          300.0f * shoreSmooth * shore) *
            oceanScale +
        oceanNoise * (0.28f + 0.72f * shoreSmooth);

    const float interiorRise = [&]() {
        const float t = std::clamp((macro - landThreshold_) / 0.26f,
                                   0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }();
    float landElevation =
        22.0f + 480.0f * interiorRise * continentScale +
        base * (0.55f + 0.35f * landInterior) +
        ridge * mountainMask +
        1400.0f * plateauMask * continentScale -
        520.0f * valleyMask * detailScale -
        130.0f * riverMask * detailScale -
        260.0f * lakeMask * detailScale +
        300.0f * polarMask * continentScale +
        detail;

    float elevation =
        oceanFloor * (1.0f - landMask) + landElevation * landMask;

    FieldComponents field;
    field.elevation = elevation;
    field.macro = macro;
    field.landMask = landMask;
    field.moisture = std::clamp(
        0.5f + 0.42f * moistureNoise + 0.12f * std::cos(2.0f * lat) -
            0.16f * polarMask,
        0.0f, 1.0f);
    field.mountainMask = mountainMask;
    field.plateauMask = plateauMask;
    field.valleyMask = valleyMask;
    field.riverMask = riverMask;
    field.lakeMask = lakeMask;
    field.polarMask = polarMask;
    field.oceanDepth = -(oceanFloor * (1.0f - landMask));
    field.surfaceClass = classify(dir, field);
    return field;
}

EarthSurfaceClass EarthTerrainSdf::classify(
    const glm::vec3& unitDirection, const FieldComponents& field) const {
    const float elevation = field.elevation;
    const float lat = std::asin(std::clamp(unitDirection.y, -1.0f, 1.0f));
    const float absLatDeg = glm::degrees(std::fabs(lat));
    if (elevation <= seaLevel_) {
        return (elevation > seaLevel_ - 180.0f)
                   ? EarthSurfaceClass::ShallowWater
                   : EarthSurfaceClass::Ocean;
    }
    if (field.riverMask > 0.58f) return EarthSurfaceClass::River;
    if (field.lakeMask > 0.56f) return EarthSurfaceClass::Lake;
    if (field.polarMask > 0.45f || absLatDeg >= 72.0f ||
        elevation > 4800.0f)
        return EarthSurfaceClass::SnowIce;
    if (elevation > 2900.0f ||
        (field.mountainMask > 0.55f && elevation > 1700.0f))
        return EarthSurfaceClass::MountainRock;
    if (elevation < 42.0f && field.landMask < 0.86f)
        return EarthSurfaceClass::Beach;
    if (field.plateauMask > 0.52f && elevation > 650.0f)
        return EarthSurfaceClass::Plateau;
    if (field.moisture < 0.38f && absLatDeg < 52.0f)
        return EarthSurfaceClass::Desert;
    if (field.moisture > 0.54f && absLatDeg < 68.0f)
        return EarthSurfaceClass::Forest;
    return EarthSurfaceClass::Grassland;
}

float EarthTerrainSdf::elevationAtDirection(const glm::vec3& direction) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    return evaluateField(dir).elevation;
}

float EarthTerrainSdf::surfaceRadiusAtDirection(
    const glm::vec3& direction) const {
    return baseRadius_ + elevationAtDirection(direction);
}

glm::vec3 EarthTerrainSdf::surfacePointAtDirection(
    const glm::vec3& direction) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    return dir * (baseRadius_ + evaluateField(dir).elevation);
}

EarthSurfaceClass EarthTerrainSdf::classifyDirection(
    const glm::vec3& direction) const {
    return evaluateField(normalizedOrFallback(direction)).surfaceClass;
}

float EarthTerrainSdf::moistureAtDirection(
    const glm::vec3& direction) const {
    return evaluateField(normalizedOrFallback(direction)).moisture;
}

float EarthTerrainSdf::distance(const glm::vec3& p) const {
    const float radial = glm::length(p);
    if (!std::isfinite(radial) || radial < 1.0e-3f) {
        return -(baseRadius_ + maxRelief_) / lipschitzFactor_;
    }
    const glm::vec3 dir = p / radial;
    const float raw = radial - baseRadius_ -
                      evaluateField(dir).elevation;
    return raw / lipschitzFactor_;
}

glm::vec3 EarthTerrainSdf::normalAtPoint(const glm::vec3& planetFixed,
                                         float stepMeters) const {
    const float h = std::max(std::isfinite(stepMeters) ? stepMeters : 2.0f,
                             1.0f);
    const float dx = distance(planetFixed +
                              glm::vec3(h, 0.0f, 0.0f)) -
                     distance(planetFixed -
                              glm::vec3(h, 0.0f, 0.0f));
    const float dy = distance(planetFixed +
                              glm::vec3(0.0f, h, 0.0f)) -
                     distance(planetFixed -
                              glm::vec3(0.0f, h, 0.0f));
    const float dz = distance(planetFixed +
                              glm::vec3(0.0f, 0.0f, h)) -
                     distance(planetFixed -
                              glm::vec3(0.0f, 0.0f, h));
    glm::vec3 n(dx, dy, dz);
    const float len = glm::length(n);
    if (!std::isfinite(len) || len < 1.0e-9f)
        return normalizedOrFallback(planetFixed);
    return n / len;
}

glm::vec3 EarthTerrainSdf::normalAtDirection(
    const glm::vec3& direction) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    const glm::vec3 point = dir * (baseRadius_ + evaluateField(dir).elevation);
    return normalAtPoint(point);
}

glm::vec3 EarthTerrainSdf::surfaceNormalAtDirection(
    const glm::vec3& direction) const {
    return normalAtDirection(direction);
}

EarthSurfaceSample EarthTerrainSdf::sampleDirection(
    const glm::vec3& direction, bool computeNormal) const {
    const glm::vec3 dir = normalizedOrFallback(direction);
    const FieldComponents field = evaluateField(dir);
    EarthSurfaceSample sample;
    sample.elevationMeters = field.elevation;
    sample.surfaceRadiusMeters = baseRadius_ + field.elevation;
    sample.surfacePoint = dir * sample.surfaceRadiusMeters;
    sample.normal = computeNormal ? normalAtPoint(sample.surfacePoint) : dir;
    sample.surfaceClass = field.surfaceClass;
    sample.isLand = field.elevation > seaLevel_;
    sample.isWater = earthSurfaceClassIsWater(field.surfaceClass);
    sample.moisture = field.moisture;
    if (field.elevation <= seaLevel_)
        sample.waterDepthMeters = seaLevel_ - field.elevation;
    else if (field.surfaceClass == EarthSurfaceClass::Lake)
        sample.waterDepthMeters = 8.0f * field.lakeMask;
    else if (field.surfaceClass == EarthSurfaceClass::River)
        sample.waterDepthMeters = 3.0f * field.riverMask;
    else
        sample.waterDepthMeters = 0.0f;
    return sample;
}

EarthSurfaceSample EarthTerrainSdf::samplePoint(
    const glm::vec3& planetFixed) const {
    const glm::vec3 dir = normalizedOrFallback(planetFixed);
    EarthSurfaceSample sample = sampleDirection(dir);
    sample.surfacePoint = planetFixed;
    sample.elevationMeters =
        glm::length(planetFixed) - baseRadius_;
    sample.surfaceRadiusMeters = glm::length(planetFixed);
    return sample;
}

ContainmentType EarthTerrainSdf::check(const BoundingCube& cube) const {
    return m_sphere.test(cube);
}

bool EarthTerrainSdf::isContained(const BoundingCube& cube) const {
    return cube.contains(m_sphere);
}
