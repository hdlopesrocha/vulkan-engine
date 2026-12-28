#include "src/world/climate/ClimateField.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

#include "src/world/climate/ClimateWeatherModifiers.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

inline float mixValue(float a, float b, float t) { return a + (b - a) * t; }

inline float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0 + 1.0e-8f)) return x >= e1 ? 1.0f : 0.0f;
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

inline float wrapDegrees(float deg) {
    float out = std::fmod(deg, 360.0f);
    if (out < 0.0f) out += 360.0f;
    return out;
}

inline float finiteOr(float v, float fallback) {
    return std::isfinite(v) ? v : fallback;
}

std::uint64_t mix64(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hashWorld(float x, float z, std::uint32_t seed) {
    const std::uint64_t xb = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(x) * 64.0)));
    const std::uint64_t zb = static_cast<std::uint64_t>(
        static_cast<std::uint32_t>(std::llround(static_cast<double>(z) * 64.0)));
    const std::uint64_t h = mix64(((xb << 32) | zb) ^
                                  (static_cast<std::uint64_t>(seed) *
                                   0x9e3779b97f4a7c15ull));
    return static_cast<float>((h >> 40) & 0x00ffffffull) / 16777216.0f;
}

// Deterministic value noise in [0,1]; smooth across cell-sized patches.
float valueNoise(float x, float z, std::uint32_t seed) {
    const float fx = std::floor(x);
    const float fz = std::floor(z);
    const float tx = x - fx;
    const float tz = z - fz;
    const float sx = tx * tx * (3.0f - 2.0f * tx);
    const float sz = tz * tz * (3.0f - 2.0f * tz);
    const float a = hashWorld(fx, fz, seed);
    const float b = hashWorld(fx + 1.0f, fz, seed);
    const float c = hashWorld(fx, fz + 1.0f, seed);
    const float d = hashWorld(fx + 1.0f, fz + 1.0f, seed);
    return mixValue(mixValue(a, b, sx), mixValue(c, d, sx), sz);
}

float seasonDayOfYear(float seasonPosition) {
    static constexpr float midpoints[5] = {80.0f, 172.0f, 266.0f, 355.0f,
                                           445.0f};
    const float pos = wrapClimateSeasonPosition(seasonPosition);
    const int i = std::clamp(static_cast<int>(std::floor(pos)), 0, 3);
    const float f = pos - static_cast<float>(i);
    return mixValue(midpoints[i], midpoints[i + 1], f);
}

// Noon sun direction (toward the sun) in world XZ where +Z is the equatorward
// side for the northern hemisphere and -Z for the southern hemisphere.
glm::vec3 noonSunDirection(float seasonPosition, float latitudeDeg) {
    const float doy = seasonDayOfYear(seasonPosition);
    const float declination =
        23.44f * kDegToRad * std::sin(2.0f * kPi * (doy - 80.0f) / 365.0f);
    const float lat = std::clamp(latitudeDeg, -90.0f, 90.0f) * kDegToRad;
    const float altitude =
        std::clamp(1.57079632679f - std::fabs(lat - declination),
                   -1.57079632679f, 1.57079632679f);
    const float equatorZ = latitudeDeg >= 0.0f ? 1.0f : -1.0f;
    const glm::vec3 dir(0.0f, std::sin(altitude),
                        equatorZ * std::cos(altitude));
    const float len = glm::length(dir);
    return len > 1.0e-6f ? dir / len : glm::vec3(0.0f, 1.0f, 0.0f);
}

// Weighted morning/noon/afternoon solar exposure and the flat-ground zonal
// reference (used for aspect warmth). Returns raw direct cosine [0,1].
float solarExposureFor(glm::vec3 normal, float seasonPosition,
                       float latitudeDeg, float& zonalRaw) {
    const float doy = seasonDayOfYear(seasonPosition);
    const float declination =
        23.44f * kDegToRad * std::sin(2.0f * kPi * (doy - 80.0f) / 365.0f);
    const float lat = std::clamp(latitudeDeg, -90.0f, 90.0f) * kDegToRad;
    const float altitude =
        std::clamp(1.57079632679f - std::fabs(lat - declination),
                   -1.57079632679f, 1.57079632679f);
    const float sinAlt = std::sin(altitude);
    zonalRaw = std::max(0.0f, sinAlt);
    if (!(sinAlt > 0.0f)) return 0.0f;
    const float cosAlt = std::cos(altitude);
    const float equatorZ = latitudeDeg >= 0.0f ? 1.0f : -1.0f;
    static constexpr float offsets[3] = {-55.0f, 0.0f, 55.0f};
    static constexpr float weights[3] = {0.25f, 0.50f, 0.25f};
    float raw = 0.0f;
    const glm::vec3 n = glm::normalize(normal);
    for (int i = 0; i < 3; ++i) {
        const float angle = offsets[i] * kDegToRad;
        const float x = equatorZ * std::sin(angle) * cosAlt;
        const float z = equatorZ * std::cos(angle) * cosAlt;
        const glm::vec3 dir(x, sinAlt, z);
        raw += weights[i] * std::max(0.0f, glm::dot(n, glm::normalize(dir)));
    }
    return std::clamp(raw, 0.0f, 1.0f);
}

} // namespace

ClimateField::ClimateField() { config_.sanitize(); }

ClimateField::ClimateField(std::shared_ptr<const HeightFunction> terrain,
                           const BoundingBox& bounds, float waterLevelMeters,
                           const ClimateConfig& config,
                           const HydrologyField* hydrology)
    : config_(config), bounds_(bounds) {
    config_.sanitize();
    waterLevel_ =
        std::isfinite(waterLevelMeters) ? waterLevelMeters : 0.0f;
    build(std::move(terrain), hydrology);
}

void ClimateField::build(std::shared_ptr<const HeightFunction> terrain,
                         const HydrologyField* hydrology) {
    valid_ = false;
    heights_.clear();
    slope_.clear();
    normalX_.clear();
    normalY_.clear();
    normalZ_.clear();
    windward_.clear();
    rainShadow_.clear();
    windExposure_.clear();
    waterProximity_.clear();
    if (!terrain) return;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float width = mx.x - mn.x;
    const float depth = mx.z - mn.z;
    step_ = config_.resolutionMeters;
    if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
        !std::isfinite(mx.x) || !std::isfinite(mx.z) || !(width > 0.0f) ||
        !(depth > 0.0f) || !(mx.y >= mn.y) || !(step_ > 0.0f)) {
        return;
    }
    cols_ = std::max(2, static_cast<int>(std::ceil(width / step_)) + 1);
    rows_ = std::max(2, static_cast<int>(std::ceil(depth / step_)) + 1);
    const std::size_t n =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    auto cellX = [&](int col) {
        return mn.x + static_cast<float>(col) * step_;
    };
    auto cellZ = [&](int row) {
        return mn.z + static_cast<float>(row) * step_;
    };
    auto indexOf = [&](int col, int row) -> std::size_t {
        return static_cast<std::size_t>(row) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    };

    heights_.assign(n, waterLevel_);
    minHeight_ = std::numeric_limits<float>::max();
    maxHeight_ = std::numeric_limits<float>::lowest();
    for (int row = 0; row < rows_; ++row) {
        const float z = cellZ(row);
        for (int col = 0; col < cols_; ++col) {
            const float x = cellX(col);
            float h = terrain->getHeightAt(x, z);
            if (!std::isfinite(h)) h = waterLevel_;
            heights_[indexOf(col, row)] = h;
            minHeight_ = std::min(minHeight_, h);
            maxHeight_ = std::max(maxHeight_, h);
        }
    }
    if (!std::isfinite(minHeight_) || !std::isfinite(maxHeight_)) return;
    relief_ = std::max(maxHeight_ - minHeight_, 20.0f);
    const float scale = std::max(0.30f * relief_, 40.0f);

    auto sampleHeight = [&](float x, float z) -> float {
        const float gx = std::clamp((x - mn.x) / step_, 0.0f,
                                    static_cast<float>(cols_ - 1));
        const float gz = std::clamp((z - mn.z) / step_, 0.0f,
                                    static_cast<float>(rows_ - 1));
        const int c0 =
            std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
        const int r0 =
            std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
        const float tx = clamp01(gx - static_cast<float>(c0));
        const float tz = clamp01(gz - static_cast<float>(r0));
        const float h00 = heights_[indexOf(c0, r0)];
        const float h10 = heights_[indexOf(c0 + 1, r0)];
        const float h01 = heights_[indexOf(c0, r0 + 1)];
        const float h11 = heights_[indexOf(c0 + 1, r0 + 1)];
        return mixValue(mixValue(h00, h10, tx),
                        mixValue(h01, h11, tx), tz);
    };

    slope_.assign(n, 0.0f);
    normalX_.assign(n, 0.0f);
    normalY_.assign(n, 1.0f);
    normalZ_.assign(n, 0.0f);
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const int cl = std::max(0, col - 1);
            const int cr = std::min(cols_ - 1, col + 1);
            const int ru = std::max(0, row - 1);
            const int rd = std::min(rows_ - 1, row + 1);
            const float dxDist = static_cast<float>(cr - cl) * step_;
            const float dzDist = static_cast<float>(rd - ru) * step_;
            const float dhdx =
                (heights_[indexOf(cr, row)] - heights_[indexOf(cl, row)]) /
                std::max(dxDist, 1.0e-4f);
            const float dhdz =
                (heights_[indexOf(col, rd)] - heights_[indexOf(col, ru)]) /
                std::max(dzDist, 1.0e-4f);
            const glm::vec3 nrm =
                glm::normalize(glm::vec3(-dhdx, 1.0f, -dhdz));
            const std::size_t i = indexOf(col, row);
            slope_[i] = std::sqrt(dhdx * dhdx + dhdz * dhdz);
            normalX_[i] = nrm.x;
            normalY_[i] = nrm.y;
            normalZ_[i] = nrm.z;
        }
    }

    windward_.assign(n, 0.5f);
    rainShadow_.assign(n, 0.0f);
    windExposure_.assign(n, 0.5f);
    waterProximity_.assign(n, 0.0f);
    const float windDeg = config_.prevailingWindDirectionDeg * kDegToRad;
    const glm::vec2 windDir(std::sin(windDeg), std::cos(windDeg));
    const float extent = std::max(width, depth);
    static constexpr float fractions[5] = {0.04f, 0.09f, 0.16f, 0.25f, 0.36f};
    std::array<float, 5> upDist{};
    for (int k = 0; k < 5; ++k) {
        upDist[static_cast<std::size_t>(k)] =
            std::max(step_, extent * fractions[k]);
    }
    const float surroundDist = std::max(step_ * 2.0f, extent * 0.10f);
    for (int row = 0; row < rows_; ++row) {
        const float z = cellZ(row);
        for (int col = 0; col < cols_; ++col) {
            const float x = cellX(col);
            const std::size_t i = indexOf(col, row);
            const float h = heights_[i];
            float up[5] = {};
            float maxUp = h;
            for (int k = 0; k < 5; ++k) {
                const float d = upDist[static_cast<std::size_t>(k)];
                up[k] = sampleHeight(x - windDir.x * d,
                                     z - windDir.y * d);
                maxUp = std::max(maxUp, up[k]);
            }
            const float ascent =
                (0.30f * (h - up[0]) + 0.25f * (h - up[1]) +
                 0.20f * (h - up[2]) + 0.15f * (h - up[3]) +
                 0.10f * (h - up[4])) /
                scale;
            const float windward =
                clamp01(0.5f + 0.85f * ascent);
            const float barrier = std::max(0.0f, maxUp - h) / scale;
            const float leeDescent = smoothstep(0.0f, 0.35f, -ascent);
            const float rainShadow =
                clamp01(smoothstep(0.06f, 0.80f, barrier) * leeDescent);
            const float surround =
                0.25f * (sampleHeight(x - surroundDist, z) +
                         sampleHeight(x + surroundDist, z) +
                         sampleHeight(x, z - surroundDist) +
                         sampleHeight(x, z + surroundDist));
            const float relative = (h - surround) / scale;
            const float exposure = clamp01(
                0.50f + 0.55f * relative + 0.35f * (windward - 0.5f) -
                0.25f * rainShadow);
            float waterProx = 1.0f;
            if (h > waterLevel_ + 0.5f) {
                waterProx =
                    std::exp(-(h - waterLevel_) / 250.0f);
            }
            if (hydrology && hydrology->valid()) {
                HydrologySample hyd;
                if (hydrology->sample(x, z, hyd) && hyd.valid) {
                    waterProx =
                        std::max(waterProx, clamp01(hyd.waterProximity));
                }
            }
            windward_[i] = windward;
            rainShadow_[i] = rainShadow;
            windExposure_[i] = exposure;
            waterProximity_[i] = clamp01(waterProx);
        }
    }
    valid_ = true;
    summarize();
}

void ClimateField::summarize() {
    summaryMeanTemperatureC_ = 0.0f;
    summaryMeanPrecipitationMmPerYear_ = 0.0f;
    summaryMeanRainShadow_ = 0.0f;
    summaryMeanWindExposure_ = 0.0f;
    summaryMeanSnowlineMeters_ = 0.0f;
    if (!valid_) return;
    const ClimateQueryState query = queryFromConfig();
    constexpr int kGrid = 9;
    double sumTemp = 0.0;
    double sumPrecip = 0.0;
    double sumShadow = 0.0;
    double sumExposure = 0.0;
    double sumSnowline = 0.0;
    int samples = 0;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    for (int r = 0; r < kGrid; ++r) {
        const float z = mixValue(mn.z, mx.z,
                                 (static_cast<float>(r) + 0.5f) / kGrid);
        for (int c = 0; c < kGrid; ++c) {
            const float x = mixValue(mn.x, mx.x,
                                     (static_cast<float>(c) + 0.5f) / kGrid);
            ClimateSample s;
            if (!sample(x, z, query, s)) continue;
            sumTemp += s.temperatureC;
            sumPrecip += s.precipitationMmPerYear;
            sumShadow += s.rainShadow;
            sumExposure += s.windExposure;
            sumSnowline += s.snowlineElevationMeters;
            ++samples;
        }
    }
    if (samples > 0) {
        const double inv = 1.0 / static_cast<double>(samples);
        summaryMeanTemperatureC_ = static_cast<float>(sumTemp * inv);
        summaryMeanPrecipitationMmPerYear_ =
            static_cast<float>(sumPrecip * inv);
        summaryMeanRainShadow_ = static_cast<float>(sumShadow * inv);
        summaryMeanWindExposure_ = static_cast<float>(sumExposure * inv);
        summaryMeanSnowlineMeters_ = static_cast<float>(sumSnowline * inv);
    }
}

ClimateQueryState ClimateField::queryFromConfig() const {
    ClimateQueryState q;
    q.seasonPosition = config_.seasonPosition();
    q.weatherState = config_.weatherState;
    q.temperatureOffsetC = 0.0f;
    q.precipitationIntensity = 1.0f;
    q.cloudCoverage = -1.0f;
    q.windDirectionDeg = -1.0f;
    q.windIntensity = -1.0f;
    q.snowAccumulation = 1.0f;
    q.snowMelt = 1.0f;
    return q;
}

bool ClimateField::sample(float x, float z, ClimateSample& out) const {
    return sample(x, z, queryFromConfig(), out);
}

bool ClimateField::sample(float x, float z, const ClimateQueryState& query,
                          ClimateSample& out) const {
    out = ClimateSample{};
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    const glm::vec3 mn = bounds_.getMin();
    const float gx = std::clamp((x - mn.x) / step_, 0.0f,
                                static_cast<float>(cols_ - 1));
    const float gz = std::clamp((z - mn.z) / step_, 0.0f,
                                static_cast<float>(rows_ - 1));
    const int c0 = std::min(cols_ - 2, static_cast<int>(std::floor(gx)));
    const int r0 = std::min(rows_ - 2, static_cast<int>(std::floor(gz)));
    const float tx = clamp01(gx - static_cast<float>(c0));
    const float tz = clamp01(gz - static_cast<float>(r0));
    auto idx = [&](int c, int r) -> std::size_t {
        return static_cast<std::size_t>(r) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(c);
    };
    auto bilinear = [&](const std::vector<float>& field) -> float {
        const float f00 = field[idx(c0, r0)];
        const float f10 = field[idx(c0 + 1, r0)];
        const float f01 = field[idx(c0, r0 + 1)];
        const float f11 = field[idx(c0 + 1, r0 + 1)];
        return mixValue(mixValue(f00, f10, tx),
                        mixValue(f01, f11, tx), tz);
    };
    const float elevation = bilinear(heights_);
    float nx = bilinear(normalX_);
    float ny = bilinear(normalY_);
    float nz = bilinear(normalZ_);
    const float nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
    if (nlen > 1.0e-8f) {
        nx /= nlen;
        ny /= nlen;
        nz /= nlen;
    } else {
        nx = 0.0f;
        ny = 1.0f;
        nz = 0.0f;
    }
    const float slope = bilinear(slope_);
    const float windward = clamp01(bilinear(windward_));
    const float rainShadow = clamp01(bilinear(rainShadow_));
    const float exposure = clamp01(bilinear(windExposure_));
    const float waterProx = clamp01(bilinear(waterProximity_));
    const float seasonPos =
        wrapClimateSeasonPosition(finiteOr(query.seasonPosition,
                                           config_.seasonPosition()));
    ClimateWeatherState weather = query.weatherState;
    if (static_cast<int>(weather) < 0 ||
        static_cast<int>(weather) >= kClimateWeatherStateCount) {
        weather = ClimateWeatherState::Clear;
    }
    const ClimateWeatherModifiers wm = climateWeatherModifiers(weather);
    const float queryTempOffset =
        std::isfinite(query.temperatureOffsetC) ? query.temperatureOffsetC
                                                : 0.0f;
    const float queryPrecip =
        std::isfinite(query.precipitationIntensity) && query.precipitationIntensity > 0.0f
            ? std::min(query.precipitationIntensity, 4.0f)
            : 0.0f;
    const float querySnowAccum =
        std::isfinite(query.snowAccumulation)
            ? std::clamp(query.snowAccumulation, 0.0f, 3.0f)
            : 1.0f;
    const float querySnowMelt =
        std::isfinite(query.snowMelt)
            ? std::clamp(query.snowMelt, 0.0f, 4.0f)
            : 1.0f;
    const float cloudBase =
        (std::isfinite(query.cloudCoverage) && query.cloudCoverage >= 0.0f)
            ? std::clamp(query.cloudCoverage, 0.0f, 1.0f)
            : config_.cloudCoverage;
    const float cloud = clamp01(cloudBase + wm.cloudCoverageOffset);
    const float windDeg = wrapDegrees(
        (std::isfinite(query.windDirectionDeg) &&
         query.windDirectionDeg >= 0.0f)
            ? query.windDirectionDeg
            : config_.prevailingWindDirectionDeg);
    const float windRad = windDeg * kDegToRad;
    const glm::vec2 windDir(std::sin(windRad), std::cos(windRad));

    const float latitude = config_.latitudeDegrees;
    const float hemisphereSign = latitude >= 0.0f ? 1.0f : -1.0f;
    const float seasonalCos =
        std::cos((seasonPos - 1.0f) * (kPi * 0.5f));
    const float seasonalTempOffset =
        hemisphereSign * config_.seasonalTemperatureAmplitudeC *
        seasonalCos;
    const float lapse = std::max(config_.lapseRateCPerKm, 0.1f);
    const float elevationOffset =
        (elevation - waterLevel_) * 0.001f;
    const float baseTemp = config_.baseTemperatureC +
                           config_.temperatureOffsetC + queryTempOffset +
                           wm.temperatureOffsetC;
    float zonalRaw = 0.0f;
    const float solar =
        solarExposureFor(glm::vec3(nx, ny, nz), seasonPos, latitude,
                         zonalRaw);
    const float aspectWarmth =
        (solar - zonalRaw) * config_.solarExposureStrength * 6.0f;
    const float meanTemperature =
        baseTemp - lapse * elevationOffset;
    const float temperature =
        meanTemperature + seasonalTempOffset + aspectWarmth;

    const float windwardAscent = clamp01((windward - 0.5f) * 2.0f);
    const float orographic =
        1.0f + config_.orographicStrength * 0.90f * windwardAscent;
    const float shadow = std::clamp(
        1.0f - config_.rainShadowStrength * 0.80f * rainShadow, 0.10f, 1.0f);
    const float elevFactor = std::clamp(
        1.0f + config_.elevationPrecipitationGain *
                   std::max(0.0f, elevation - waterLevel_) * 0.001f,
        0.20f, 4.0f);
    const float seasonalPrecip = std::clamp(
        1.0f - hemisphereSign * config_.seasonalPrecipitationAmplitude *
                   seasonalCos,
        0.10f, 2.0f);
    const float orographicFactor = orographic * shadow * elevFactor;
    const float precipitationAnnual =
        std::max(0.0f, config_.precipitationMmPerYear *
                           config_.precipitationIntensity * queryPrecip *
                           orographicFactor * seasonalPrecip);
    const float referencePrecip = std::max(
        config_.precipitationMmPerYear * config_.precipitationIntensity, 1.0f);
    const float precipitationRelative =
        std::clamp(precipitationAnnual / referencePrecip, 0.0f, 4.0f);
    const float precipitationMmPerHour =
        (precipitationAnnual / 8760.0f) * 8.0f * wm.precipitationScale;

    const float seasonalPrecipHumidity =
        clamp01(precipitationAnnual / 1800.0f);
    const float evaporation =
        clamp01((temperature - 5.0f) / 30.0f) * (1.0f - 0.35f * cloud) *
        (0.45f + 0.55f * solar);
    const float moisture = clamp01(
        0.28f * config_.regionalMoisture +
        0.22f * seasonalPrecipHumidity +
        0.30f * waterProx *
            (0.50f + 0.50f * config_.waterMoistureInfluence) +
        0.20f * wm.wetness + 0.06f * cloud - 0.18f * evaporation +
        0.08f * (1.0f - clamp01(slope)));
    const float relativeHumidity = clamp01(
        config_.humidityBaseline + 0.22f * (moisture - 0.5f) +
        0.18f * wm.wetness + 0.10f * seasonalPrecipHumidity -
        0.15f * clamp01((temperature - 15.0f) / 25.0f));
    const float snowProb =
        1.0f - smoothstep(-1.0f, 2.0f, temperature);
    const float freezing = 1.0f - smoothstep(-2.0f, 2.0f, temperature);
    const float soilMoisture = clamp01(
        moisture * (1.0f - 0.30f * snowProb) +
        0.10f * waterProx * config_.waterMoistureInfluence);
    const float surfaceWetness = clamp01(
        0.35f * soilMoisture + 0.55f * wm.wetness + 0.25f * waterProx -
        0.25f * clamp01((temperature - 18.0f) / 20.0f) *
            (1.0f - wm.wetness));

    const float seaTemp = baseTemp + seasonalTempOffset;
    const float snowline =
        waterLevel_ + (seaTemp / lapse) * 1000.0f +
        config_.snowlineOffsetMeters;
    const float slopeGate = smoothstep(0.30f, 0.62f, ny);
    const float snowDepthBase =
        precipitationAnnual * 0.001f * 2.0f * config_.snowAccumulation *
        querySnowAccum * wm.snowScale * snowProb * slopeGate;
    const float windRedistribution =
        std::clamp(1.15f - 0.35f * exposure, 0.55f, 1.15f);
    const float solarMelt =
        clamp01(solar * config_.solarExposureStrength);
    const float meltTemp = clamp01((temperature + 2.0f) / 18.0f);
    const float meltRate = std::clamp(
        config_.snowMelt * querySnowMelt * meltTemp *
            (0.40f + 0.60f * solar) * (1.20f - 0.40f * cloud),
        0.0f, 4.0f);
    const float meltFraction = clamp01(0.22f * meltRate);
    const float snowAccumulation = std::max(
        0.0f, snowDepthBase * windRedistribution *
                  (1.0f - 0.35f * solarMelt) * (1.0f - meltFraction));
    const float snowCoverage = clamp01(
        snowProb * smoothstep(0.01f, 0.25f, snowAccumulation) *
        (1.0f - 0.50f * meltFraction));

    const float windBase = (std::isfinite(query.windIntensity) &&
                            query.windIntensity >= 0.0f)
                               ? std::min(query.windIntensity, 60.0f)
                               : config_.windIntensity;
    const float windFactor = mixValue(
        1.0f, 0.35f + 0.65f * exposure,
        clamp01(config_.windShelterStrength));
    const float windSpeed =
        std::max(0.0f, windBase * wm.windScale * windFactor);
    const float gustNoise =
        valueNoise(x * 0.011f + static_cast<float>(config_.seed & 255u),
                   z * 0.011f - static_cast<float>((config_.seed >> 8u) &
                                                  255u),
                   config_.seed);
    const float windGust =
        windSpeed * (1.0f + config_.gustStrength *
                                (0.25f + 0.75f * gustNoise));

    const float rainfall =
        clamp01(wm.precipitationScale * 0.50f *
                (0.35f + 0.35f * wm.wetness + 0.30f * clamp01(slope)) *
                clamp01(precipitationRelative) * (1.0f - snowProb));
    const float snowmelt =
        clamp01(meltFraction * snowCoverage *
                (0.50f + 0.50f * clamp01(slope)) * 1.50f);
    const float growing = clamp01((temperature - 2.0f) / 15.0f);
    const float seasonalVegetation =
        clamp01((0.55f + 0.45f * growing) * (1.0f - 0.45f * snowCoverage));

    out.valid = true;
    out.elevationMeters = elevation;
    out.slope = slope;
    out.normal = glm::vec3(nx, ny, nz);
    out.seasonPosition = seasonPos;
    out.weatherState = weather;
    out.meanTemperatureC = meanTemperature;
    out.seasonalTemperatureOffsetC =
        seasonalTempOffset + wm.temperatureOffsetC;
    out.temperatureC = temperature;
    out.precipitationMmPerYear = precipitationAnnual;
    out.precipitationMmPerHour = std::max(0.0f, precipitationMmPerHour);
    out.precipitationRelative = precipitationRelative;
    out.orographicFactor = orographicFactor;
    out.windwardFactor = windward;
    out.rainShadow = rainShadow;
    out.relativeHumidity = relativeHumidity;
    out.moistureAvailability = moisture;
    out.soilMoisture = soilMoisture;
    out.surfaceWetness = surfaceWetness;
    out.cloudCoverage = cloud;
    out.windDirectionDeg = windDeg;
    out.windDirectionXZ = windDir;
    out.windSpeedMps = windSpeed;
    out.windGustMps = windGust;
    out.windExposure = exposure;
    out.solarExposure = solar;
    out.snowProbability = snowProb;
    out.snowlineElevationMeters = snowline;
    out.snowAccumulationMeters = snowAccumulation;
    out.snowCoverage = snowCoverage;
    out.snowMeltRate = meltRate;
    out.freezingFraction = freezing;
    out.rainfallRunoff = rainfall;
    out.snowmeltRunoff = snowmelt;
    out.seasonalVegetationFactor = seasonalVegetation;
    return true;
}

bool ClimateField::buildHydrologyRunoffInput(
    int gridCols, int gridRows, float cellStepMeters,
    const glm::vec2& gridOriginXZ, const ClimateQueryState& query,
    HydrologyRunoffInput& out) const {
    out = HydrologyRunoffInput{};
    if (!valid_ || !config_.enabled || gridCols < 2 || gridRows < 2 ||
        !(cellStepMeters > 0.0f) || !std::isfinite(gridOriginXZ.x) ||
        !std::isfinite(gridOriginXZ.y)) {
        return false;
    }
    const std::size_t count =
        static_cast<std::size_t>(gridCols) *
        static_cast<std::size_t>(gridRows);
    out.enabled = true;
    out.strength = clamp01(config_.hydrologyInfluence);
    out.gridWidth = gridCols;
    out.gridHeight = gridRows;
    out.cellStepMeters = cellStepMeters;
    out.originXZ = gridOriginXZ;
    out.rainRunoff.assign(count, 0.0f);
    out.snowmeltRunoff.assign(count, 0.0f);
    out.soilMoisture.assign(count, 0.0f);
    for (int row = 0; row < gridRows; ++row) {
        const float z = gridOriginXZ.y +
                        static_cast<float>(row) * cellStepMeters;
        for (int col = 0; col < gridCols; ++col) {
            const float x = gridOriginXZ.x +
                            static_cast<float>(col) * cellStepMeters;
            ClimateSample climateSample;
            if (!sample(x, z, query, climateSample)) return false;
            const std::size_t i =
                static_cast<std::size_t>(row) *
                    static_cast<std::size_t>(gridCols) +
                static_cast<std::size_t>(col);
            out.rainRunoff[i] = clamp01(climateSample.rainfallRunoff);
            out.snowmeltRunoff[i] = clamp01(climateSample.snowmeltRunoff);
            out.soilMoisture[i] = clamp01(climateSample.soilMoisture);
        }
    }
    return true;
}

ClimateRenderSettings ClimateField::renderSettings(
    const ClimateQueryState& query) const {
    ClimateRenderSettings out;
    out.enabled = config_.enabled;
    if (!valid_) return out;
    ClimateQueryState q = query;
    const float windDeg = wrapDegrees(
        (std::isfinite(q.windDirectionDeg) && q.windDirectionDeg >= 0.0f)
            ? q.windDirectionDeg
            : config_.prevailingWindDirectionDeg);
    const float windRad = windDeg * kDegToRad;
    out.prevailingWindXZ = glm::vec2(std::sin(windRad), std::cos(windRad));
    ClimateWeatherState weather = q.weatherState;
    if (static_cast<int>(weather) < 0 ||
        static_cast<int>(weather) >= kClimateWeatherStateCount) {
        weather = ClimateWeatherState::Clear;
    }
    const ClimateWeatherModifiers wm = climateWeatherModifiers(weather);
    out.snowAccumulationScale = config_.snowAccumulation *
        (std::isfinite(q.snowAccumulation)
             ? std::clamp(q.snowAccumulation, 0.0f, 3.0f)
             : 1.0f) * wm.snowScale;
    out.snowMeltScale = config_.snowMelt *
        (std::isfinite(q.snowMelt) ? std::clamp(q.snowMelt, 0.0f, 4.0f)
                                   : 1.0f);
    out.snowlineOffsetMeters = config_.snowlineOffsetMeters;
    const float seasonPos = wrapClimateSeasonPosition(q.seasonPosition);
    const float hemisphereSign = config_.latitudeDegrees >= 0.0f ? 1.0f : -1.0f;
    const float seasonalTempOffset =
        hemisphereSign * config_.seasonalTemperatureAmplitudeC *
        std::cos((seasonPos - 1.0f) * (3.14159265358979323846f * 0.5f));
    out.snowTemperatureC = config_.baseTemperatureC +
                           config_.temperatureOffsetC +
                           (std::isfinite(q.temperatureOffsetC)
                                ? q.temperatureOffsetC : 0.0f) +
                           seasonalTempOffset + wm.temperatureOffsetC;
    out.snowReferenceAltitudeMeters = waterLevel_;
    out.orographicStrength = config_.orographicStrength;
    out.rainShadowStrength = config_.rainShadowStrength;
    out.solarExposureStrength = config_.solarExposureStrength;
    out.sunDirectionToSun =
        noonSunDirection(wrapClimateSeasonPosition(q.seasonPosition),
                         config_.latitudeDegrees);
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    constexpr int kGrid = 9;
    double sumPrecipRel = 0.0;
    double sumWetness = 0.0;
    double sumHumidity = 0.0;
    double sumMoisture = 0.0;
    double sumCloud = 0.0;
    double sumTemp = 0.0;
    double sumSnowline = 0.0;
    double sumSnowCoverage = 0.0;
    double sumShadow = 0.0;
    int samples = 0;
    for (int r = 0; r < kGrid; ++r) {
        const float z = mixValue(mn.z, mx.z,
                                 (static_cast<float>(r) + 0.5f) / kGrid);
        for (int c = 0; c < kGrid; ++c) {
            const float x = mixValue(mn.x, mx.x,
                                     (static_cast<float>(c) + 0.5f) / kGrid);
            ClimateSample s;
            if (!sample(x, z, q, s)) continue;
            sumPrecipRel += s.precipitationRelative;
            sumWetness += s.surfaceWetness;
            sumHumidity += s.relativeHumidity;
            sumMoisture += s.moistureAvailability;
            sumCloud += s.cloudCoverage;
            sumTemp += s.temperatureC;
            sumSnowline += s.snowlineElevationMeters;
            sumSnowCoverage += s.snowCoverage;
            sumShadow += s.rainShadow;
            ++samples;
        }
    }
    if (samples > 0) {
        const double inv = 1.0 / static_cast<double>(samples);
        out.precipitationScale =
            static_cast<float>(sumPrecipRel * inv);
        out.ambientWetness = static_cast<float>(sumWetness * inv);
        out.relativeHumidity = static_cast<float>(sumHumidity * inv);
        out.moistureAvailability = static_cast<float>(sumMoisture * inv);
        out.cloudCoverage = static_cast<float>(sumCloud * inv);
        out.meanTemperatureC = static_cast<float>(sumTemp * inv);
        out.meanSnowlineMeters = static_cast<float>(sumSnowline * inv);
        out.meanSnowCoverage = static_cast<float>(sumSnowCoverage * inv);
        out.meanRainShadow = static_cast<float>(sumShadow * inv);
    }
    return out;
}

std::size_t ClimateField::memoryBytes() const {
    auto floatsBytes = [](const std::vector<float>& v) {
        return v.capacity() * sizeof(float);
    };
    return sizeof(*this) + floatsBytes(heights_) + floatsBytes(slope_) +
           floatsBytes(normalX_) + floatsBytes(normalY_) +
           floatsBytes(normalZ_) + floatsBytes(windward_) +
           floatsBytes(rainShadow_) + floatsBytes(windExposure_) +
           floatsBytes(waterProximity_);
}
