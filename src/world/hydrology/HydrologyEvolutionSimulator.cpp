#include "src/world/hydrology/HydrologyEvolutionSimulator.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/core/math/Perlin2D.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/GeologicalExposureProvider.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/geotime/GeologicalState.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyRunoffInput.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}
float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}
double msSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start)
        .count();
}
float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0 + 1.0e-8f)) return x >= e1 ? 1.0f : 0.0f;
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

std::array<float, 4> grainMixForClass(GeologicalClass cls, float energy,
                                      bool sorting, float strength) {
    std::array<float, 4> mix{0.20f, 0.30f, 0.30f, 0.20f};
    switch (cls) {
        case GeologicalClass::ExposedRock:
            mix = {0.35f, 0.35f, 0.20f, 0.10f};
            break;
        case GeologicalClass::Sedimentary:
            mix = {0.10f, 0.30f, 0.35f, 0.25f};
            break;
        case GeologicalClass::Soil:
            mix = {0.08f, 0.22f, 0.38f, 0.32f};
            break;
        case GeologicalClass::Sand:
            mix = {0.05f, 0.65f, 0.22f, 0.08f};
            break;
        case GeologicalClass::Gravel:
            mix = {0.60f, 0.30f, 0.07f, 0.03f};
            break;
        case GeologicalClass::AlluvialDeposit:
            mix = {0.10f, 0.32f, 0.36f, 0.22f};
            break;
        default:
            break;
    }
    if (sorting) {
        const float e = clamp01(energy);
        const float s = clamp01(strength);
        const std::array<float, 4> bias{
            0.50f + 1.50f * e, 0.70f + 0.60f * e,
            1.10f - 0.40f * e, 1.30f - 0.70f * e};
        float sum = 0.0f;
        for (int i = 0; i < 4; ++i) {
            const float factor = 1.0f + (bias[static_cast<std::size_t>(i)] - 1.0f) * s;
            mix[static_cast<std::size_t>(i)] *= factor;
            sum += mix[static_cast<std::size_t>(i)];
        }
        if (sum > 1.0e-6f)
            for (float& value : mix) value /= sum;
    }
    float sum = 0.0f;
    for (float value : mix) sum += std::max(0.0f, value);
    if (sum < 1.0e-6f) {
        mix = {0.25f, 0.25f, 0.25f, 0.25f};
        sum = 1.0f;
    }
    for (float& value : mix) value = std::max(0.0f, value) / sum;
    return mix;
}

class StateHeightAdapter : public HeightFunction {
public:
    explicit StateHeightAdapter(const HydrologyEvolutionField* field)
        : field_(field) {}
    float getHeightAt(float x, float z) const override {
        return field_ ? field_->heightAt(x, z) : 0.0f;
    }

private:
    const HydrologyEvolutionField* field_;
};

std::vector<HydrologyRiverPoint> resamplePoints(
    const std::vector<HydrologyRiverPoint>& input, float spacing) {
    if (input.size() < 2u || !(spacing > 0.01f)) return input;
    std::vector<float> cumulative(input.size(), 0.0f);
    for (std::size_t i = 1; i < input.size(); ++i) {
        cumulative[i] = cumulative[i - 1u] +
            glm::length(input[i].position - input[i - 1u].position);
    }
    const float total = cumulative.back();
    if (!(total > spacing * 0.5f)) return input;
    const int count = std::clamp(
        static_cast<int>(std::ceil(total / spacing)) + 1, 2, 2048);
    std::vector<HydrologyRiverPoint> out;
    out.reserve(static_cast<std::size_t>(count));
    std::size_t segment = 0u;
    for (int k = 0; k < count; ++k) {
        const float target = total * static_cast<float>(k) /
                             static_cast<float>(count - 1);
        while (segment + 2u < input.size() &&
               cumulative[segment + 1u] < target) {
            ++segment;
        }
        const float segLen =
            cumulative[segment + 1u] - cumulative[segment];
        const float t = segLen > 1.0e-5f
            ? clamp01((target - cumulative[segment]) / segLen)
            : 0.0f;
        const HydrologyRiverPoint& a = input[segment];
        const HydrologyRiverPoint& b = input[segment + 1u];
        HydrologyRiverPoint point = a;
        point.position = a.position + (b.position - a.position) * t;
        point.elevation = a.elevation + (b.elevation - a.elevation) * t;
        point.distance = target;
        point.width = a.width + (b.width - a.width) * t;
        point.flowAccumulation =
            a.flowAccumulation + (b.flowAccumulation - a.flowAccumulation) * t;
        point.relativeDischarge =
            a.relativeDischarge + (b.relativeDischarge - a.relativeDischarge) * t;
        point.slope = a.slope + (b.slope - a.slope) * t;
        point.confluenceWidening =
            a.confluenceWidening + (b.confluenceWidening - a.confluenceWidening) * t;
        point.depth = a.depth + (b.depth - a.depth) * t;
        point.discharge = a.discharge + (b.discharge - a.discharge) * t;
        point.sedimentLoad = a.sedimentLoad + (b.sedimentLoad - a.sedimentLoad) * t;
        out.push_back(point);
    }
    return out;
}

} // namespace

struct HydrologyEvolutionSimulatorImpl {
    HydrologyEvolutionField data_;
    HydrologyEvolutionField initialState_;
    HydrologyEvolutionConfig config_;
    HydrologyEvolutionInput inputs_;
    BoundingBox bounds_;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    float waterLevel_ = 0.0f;
    double stepYears_ = 25.0;
    int totalSteps_ = 1;
    bool initialized_ = false;
    bool paused_ = false;
    bool cancelled_ = false;
    std::string lastError_;
    std::vector<std::pair<std::string, HydrologyEvolutionField>> checkpoints_;
    std::uint32_t nextChannelId_ = 100000u;
    std::uint32_t nextLakeId_ = 500000u;
    std::uint32_t nextWaterfallId_ = 1u;
    std::uint32_t nextDeltaId_ = 1u;
    double suspendedSedimentVolume_ = 0.0;
    double initialSuspendedVolume_ = 0.0;
    double lastSimulationMs_ = 0.0;
    std::vector<float> seedVariation_;

    std::size_t indexOf(int col, int row) const {
        return static_cast<std::size_t>(row) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    float cellX(int col) const {
        return bounds_.getMin().x + static_cast<float>(col) * step_;
    }
    float cellZ(int row) const {
        return bounds_.getMin().z + static_cast<float>(row) * step_;
    }
    float variationAt(float x, float z) const {
        if (seedVariation_.size() !=
            static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_)) {
            return 0.5f;
        }
        const glm::vec3 mn = bounds_.getMin();
        const int col = std::clamp(
            static_cast<int>(std::floor((x - mn.x) / step_)), 0, cols_ - 1);
        const int row = std::clamp(
            static_cast<int>(std::floor((z - mn.z) / step_)), 0, rows_ - 1);
        return seedVariation_[indexOf(col, row)];
    }
    bool activeCell(int col, int row, float x, float z) const {
        if (!config_.regionalUpdateEnabled) return true;
        (void)col;
        (void)row;
        return x >= config_.regionMinX && x <= config_.regionMaxX &&
               z >= config_.regionMinZ && z <= config_.regionMaxZ;
    }
    float clampHeight(float height) const {
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float margin =
            std::min(1.0f, 0.25f * std::max(0.0f, mx.y - mn.y));
        if (!std::isfinite(height)) height = 0.0f;
        return std::clamp(height, mn.y + margin, mx.y - margin);
    }
    float lakeSurfaceAt(std::uint32_t lakeId) const {
        for (const HydrologyLakeState& lake : data_.lakes_) {
            if (lake.id == lakeId) return lake.waterLevel;
        }
        return waterLevel_;
    }
    bool geotimeExposure(float x, float z, float elevation,
                         GeologicalExposureSample& out) const {
        if (!inputs_.geologicalState ||
            !inputs_.geologicalState->valid()) {
            return false;
        }
        return inputs_.geologicalState->sampleGeologicalExposure(
            x, z, elevation, out);
    }
    void provenanceAt(float x, float z, float elevation,
                      GeologicalExposureSample& exposure,
                      GeologicalClass& outClass, std::uint8_t& outLayer,
                      float& outResistance) const {
        if (geotimeExposure(x, z, elevation, exposure) && exposure.valid) {
            outClass = exposure.geologicalClass;
            outLayer = exposure.geologicalLayerId;
            outResistance = clamp01(exposure.rockHardness);
            return;
        }
        outClass = GeologicalClass::Sedimentary;
        outLayer = 0u;
        outResistance = 0.55f;
    }
    std::vector<float> computeDistanceToWater() const {
        const std::size_t n =
            static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
        const float inf = std::numeric_limits<float>::max() * 0.25f;
        std::vector<float> dist(n, inf);
        for (std::size_t i = 0; i < n; ++i) {
            const bool water = data_.channelMask_[i] != 0u ||
                               data_.lakeMask_[i] != 0u ||
                               data_.heights_[i] <= waterLevel_ + 0.02f;
            if (water) dist[i] = 0.0f;
        }
        auto at = [&](int c, int r) -> float& {
            return dist[indexOf(c, r)];
        };
        const float straight = step_;
        const float diagonal = step_ * 1.41421356f;
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                float best = at(col, row);
                auto relax = [&](int c, int r, float w) {
                    if (c < 0 || r < 0 || c >= cols_ || r >= rows_) return;
                    best = std::min(best, at(c, r) + w);
                };
                relax(col - 1, row, straight);
                relax(col, row - 1, straight);
                relax(col - 1, row - 1, diagonal);
                relax(col + 1, row - 1, diagonal);
                at(col, row) = best;
            }
        }
        for (int row = rows_ - 1; row >= 0; --row) {
            for (int col = cols_ - 1; col >= 0; --col) {
                float best = at(col, row);
                auto relax = [&](int c, int r, float w) {
                    if (c < 0 || r < 0 || c >= cols_ || r >= rows_) return;
                    best = std::min(best, at(c, r) + w);
                };
                relax(col + 1, row, straight);
                relax(col, row + 1, straight);
                relax(col + 1, row + 1, diagonal);
                relax(col - 1, row + 1, diagonal);
                at(col, row) = best;
            }
        }
        for (float& value : dist)
            if (value > step_ * 1000.0f) value = step_ * 1000.0f;
        return dist;
    }
    float channelDischargeReference() const {
        float maxQ = 0.5f;
        for (const HydrologyRiverSegment& segment : data_.channels_)
            maxQ = std::max(maxQ, segment.dischargeProxy);
        return maxQ;
    }
    void resampleChannel(HydrologyRiverSegment& segment) const {
        if (segment.points.size() < 2u) return;
        const float spacing = std::max(2.0f, config_.channelSampleSpacingMeters);
        auto resampled = resamplePoints(segment.points, spacing);
        if (resampled.size() >= 2u) {
            segment.points = std::move(resampled);
            segment.lengthMeters = segment.points.back().distance;
        }
    }
    void computeCurvature(HydrologyRiverSegment& segment) const {
        auto& pts = segment.points;
        if (pts.size() < 3u) return;
        double sumCurvature = 0.0;
        std::size_t count = 0u;
        for (std::size_t i = 1u; i + 1u < pts.size(); ++i) {
            const glm::vec2 a = pts[i].position - pts[i - 1u].position;
            const glm::vec2 b = pts[i + 1u].position - pts[i].position;
            const float la = glm::length(a);
            const float lb = glm::length(b);
            if (la < 1.0e-4f || lb < 1.0e-4f) {
                pts[i].curvature = 0.0f;
                continue;
            }
            const glm::vec2 ua = a / la;
            const glm::vec2 ub = b / lb;
            const float cross = ua.x * ub.y - ua.y * ub.x;
            const float dot = std::clamp(glm::dot(ua, ub), -1.0f, 1.0f);
            const float turn = std::atan2(cross, dot);
            const float kappa = turn / (0.5f * (la + lb));
            pts[i].curvature = kappa;
            sumCurvature += kappa;
            ++count;
        }
        segment.meanCurvature =
            count > 0u ? static_cast<float>(sumCurvature /
                                            static_cast<double>(count))
                       : 0.0f;
    }
    void refreshChannelAttributes(HydrologyField* hydro,
                                  float precipFactor) {
        const float qRef = std::max(0.5f, channelDischargeReference());
        for (HydrologyRiverSegment& segment : data_.channels_) {
            resampleChannel(segment);
            for (std::size_t i = 0; i < segment.points.size(); ++i) {
                HydrologyRiverPoint& point = segment.points[i];
                const float h = data_.heightAt(point.position.x,
                                               point.position.y);
                point.elevation = h;
                float accum = point.flowAccumulation;
                float width = point.width;
                float slope = point.slope;
                if (hydro && hydro->valid()) {
                    HydrologySample hs;
                    if (hydro->sample(point.position.x, point.position.y, hs) &&
                        hs.valid) {
                        if (hs.flowAccumulation > 0.0f)
                            accum = std::max(accum, hs.flowAccumulation);
                        if (hs.riverWidthMeters > 0.0f)
                            width = 0.5f * width + 0.5f * hs.riverWidthMeters;
                        slope = 0.5f * slope + 0.5f * hs.slope;
                    }
                }
                if (i > 0u) {
                    const float dist =
                        glm::length(point.position -
                                    segment.points[i - 1u].position);
                    if (dist > 1.0e-4f) {
                        const float drop = segment.points[i - 1u].elevation -
                                           point.elevation;
                        slope = 0.5f * slope + 0.5f * std::max(0.0f, drop / dist);
                    }
                }
                point.flowAccumulation = std::max(0.0f, accum);
                point.width = std::max(0.25f, width);
                point.slope = std::max(0.0f, slope);
                point.discharge =
                    std::max(0.05f, point.flowAccumulation / 10000.0f *
                                        (0.65f + 0.35f * precipFactor));
                point.depth = std::clamp(
                    0.35f + 0.05f * point.width +
                        0.25f * std::sqrt(std::max(0.0f,
                                                   point.flowAccumulation) /
                                          1.0e6f),
                    0.25f, 12.0f);
                float resist = 0.55f;
                GeologicalExposureSample pointExposure;
                if (geotimeExposure(point.position.x, point.position.y,
                                    point.elevation, pointExposure) &&
                    pointExposure.valid) {
                    resist = clamp01(pointExposure.rockHardness);
                }
                point.sedimentLoad =
                    point.discharge * std::max(0.01f, point.slope) *
                    config_.sedimentTransport * (0.5f + 0.8f * resist);
            }
            if (!segment.points.empty()) {
                segment.upstreamAreaMeters2 = std::max(
                    segment.upstreamAreaMeters2,
                    segment.points.front().flowAccumulation);
                segment.meanWidthMeters = 0.0f;
                segment.minWidthMeters = std::numeric_limits<float>::max();
                segment.maxWidthMeters = 0.0f;
                segment.meanCurvature = 0.0f;
                segment.dischargeProxy = 0.0f;
                segment.sedimentLoadProxy = 0.0f;
                segment.depthMeters = 0.0f;
                segment.maxSlope = 0.0f;
                double widthSum = 0.0;
                double depthSum = 0.0;
                double qSum = 0.0;
                double sSum = 0.0;
                for (const HydrologyRiverPoint& p : segment.points) {
                    widthSum += p.width;
                    depthSum += p.depth;
                    qSum += p.discharge;
                    sSum += p.sedimentLoad;
                    segment.minWidthMeters =
                        std::min(segment.minWidthMeters, p.width);
                    segment.maxWidthMeters =
                        std::max(segment.maxWidthMeters, p.width);
                    segment.maxSlope = std::max(segment.maxSlope, p.slope);
                }
                const double inv = 1.0 / static_cast<double>(
                                              segment.points.size());
                segment.meanWidthMeters =
                    static_cast<float>(widthSum * inv);
                segment.depthMeters = static_cast<float>(depthSum * inv);
                segment.dischargeProxy = static_cast<float>(qSum * inv);
                segment.sedimentLoadProxy = static_cast<float>(sSum * inv);
                computeCurvature(segment);
            }
            segment.sourceRegion = segment.upstreamSegmentIds.empty();
            segment.sourceWatershedId = segment.watershedId;
            segment.maxMigrationPerStepMeters =
                std::max(segment.maxMigrationPerStepMeters, 0.0f);
            (void)qRef;
        }
        std::unordered_map<std::uint32_t, float> maxAreaByRiver;
        for (const HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.isDistributary) continue;
            maxAreaByRiver[segment.riverId] =
                std::max(maxAreaByRiver[segment.riverId],
                         segment.upstreamAreaMeters2);
        }
        for (HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.isDistributary ||
                segment.channelClass ==
                    HydrologyChannelClass::Distributary) {
                segment.channelClass = HydrologyChannelClass::Distributary;
                segment.isDistributary = true;
                continue;
            }
            const float maxArea = maxAreaByRiver[segment.riverId];
            if (maxArea > 0.0f &&
                segment.upstreamAreaMeters2 >= maxArea * 0.999f &&
                segment.points.size() >= 2u) {
                segment.channelClass = HydrologyChannelClass::MainRiver;
            }
        }
    }
    void initializeProvenanceAndGrain() {
        const std::size_t n = data_.heights_.size();
        data_.grainFractions_.assign(
            n, std::array<float, 4>{0.10f, 0.32f, 0.36f, 0.22f});
        data_.provenanceClass_.assign(n, static_cast<std::uint8_t>(
            GeologicalClass::Sedimentary));
        data_.provenanceLayer_.assign(n, 0u);
        data_.provenanceResistance_.assign(n, 0.55f);
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                GeologicalExposureSample exposure;
                GeologicalClass cls = GeologicalClass::Unknown;
                std::uint8_t layer = 0u;
                float resistance = 0.55f;
                provenanceAt(cellX(col), cellZ(row), data_.heights_[i],
                             exposure, cls, layer, resistance);
                data_.provenanceClass_[i] = static_cast<std::uint8_t>(cls);
                data_.provenanceLayer_[i] = layer;
                data_.provenanceResistance_[i] = resistance;
                data_.grainFractions_[i] =
                    grainMixForClass(cls, 0.35f, config_.grainSizeSorting,
                                     config_.grainSortingStrength);
            }
        }
    }
    void updateGroundwater(float season, float precipFactor,
                           float seasonalTableOffset) {
        const std::vector<float> dist = computeDistanceToWater();
        const float maxDepthCap =
            std::max(0.5f, step_ * 1.6f * config_.groundwaterDepthScale);
        const std::size_t n = data_.heights_.size();
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                const float h = data_.heights_[i];
                const float slope = std::max(0.0f, data_.slope_[i]);
                const float relative =
                    std::max(0.0f, h - waterLevel_) * 0.015f;
                const float baseDepth = dist[i] * 0.18f *
                                            config_.groundwaterDepthScale /
                                            std::max(0.2f,
                                                     config_.groundwaterStrength) +
                                        relative -
                                        1.2f * config_.groundwaterStrength *
                                            precipFactor;
                float depth = std::clamp(
                    baseDepth - seasonalTableOffset, 0.0f, maxDepthCap);
                if (data_.channelMask_[i] != 0u ||
                    data_.lakeMask_[i] != 0u ||
                    h <= waterLevel_ + 0.02f) {
                    depth = 0.0f;
                }
                const float saturation =
                    clamp01(1.0f - depth / std::max(0.4f, step_ * 0.28f));
                const float flatness = 1.0f / (1.0f + 3.0f * slope);
                const float retention = clamp01(
                    flatness * (0.55f + 0.45f * saturation) +
                    0.15f * precipFactor);
                const float drainage = clamp01(
                    0.25f + std::min(1.0f, slope * 4.0f) * 0.55f +
                    (1.0f - clamp01(dist[i] /
                                    std::max(step_ * 3.0f, 1.0f))) * 0.20f);
                const float lakeWet =
                    data_.lakeMask_[i] != 0u ? 0.25f : 0.0f;
                const float floodWet =
                    clamp01(data_.floodFrequency_[i] * 0.5f +
                            data_.floodExtent_[i] * 0.35f);
                const float wetland = clamp01(
                    config_.wetlandFormation *
                    (0.38f * saturation + 0.24f * floodWet +
                     0.20f * (1.0f - drainage) + 0.18f * flatness) *
                    (0.72f + 0.28f * season) - 0.18f * lakeWet);
                const float baseMoisture = clamp01(
                    0.18f + 0.34f * precipFactor + 0.30f * saturation +
                    0.20f * floodWet + 0.18f * data_.floodExtent_[i] +
                    0.15f * data_.wetlandSuitability_[i]);
                const float newMoisture =
                    clamp01(0.55f * data_.soilMoisture_[i] +
                            0.45f * baseMoisture);
                data_.groundwaterDepth_[i] = depth;
                data_.waterTableElevation_[i] = h - depth;
                data_.saturatedSoil_[i] = saturation;
                data_.seasonalWaterTableOffset_[i] = seasonalTableOffset;
                data_.wetlandSuitability_[i] = wetland;
                data_.soilMoisture_[i] = newMoisture;
                data_.waterRetention_[i] = retention;
                data_.drainage_[i] = drainage;
                data_.wetlandMask_[i] =
                    (wetland >= 0.42f && data_.lakeMask_[i] == 0u) ? 1u : 0u;
            }
        }
        (void)n;
    }
    void updateHistoryEntry(int step, double timeYears, float season) {
        HydrologyEvolutionHistoryEntry entry;
        entry.step = step;
        entry.timeYears = timeYears;
        const float cellArea = step_ * step_;
        float floodCells = 0.0f;
        float floodDepthSum = 0.0f;
        float wetlandCells = 0.0f;
        float lakeCells = 0.0f;
        float deltaCells = 0.0f;
        float gwSum = 0.0f;
        const std::size_t n = data_.heights_.size();
        for (std::size_t i = 0; i < n; ++i) {
            if (data_.floodExtent_[i] > 0.1f) {
                floodCells += 1.0f;
                floodDepthSum += data_.floodDepth_[i];
            }
            if (data_.wetlandMask_[i] != 0u) wetlandCells += 1.0f;
            if (data_.lakeMask_[i] != 0u) lakeCells += 1.0f;
            if (data_.deltaMask_[i] > 0.05f) deltaCells += 1.0f;
            gwSum += data_.groundwaterDepth_[i];
        }
        entry.floodAreaSquareMeters = floodCells * cellArea;
        entry.meanFloodDepthMeters =
            floodCells > 0.0f ? floodDepthSum / floodCells : 0.0f;
        entry.wetlandAreaSquareMeters = wetlandCells * cellArea;
        entry.lakeAreaSquareMeters = lakeCells * cellArea;
        entry.deltaAreaSquareMeters = deltaCells * cellArea;
        entry.meanGroundwaterDepthMeters =
            n > 0u ? gwSum / static_cast<float>(n) : 0.0f;
        float maxMigration = 0.0f;
        for (const HydrologyRiverSegment& segment : data_.channels_) {
            maxMigration = std::max(maxMigration,
                                    segment.migrationDistanceMeters);
        }
        entry.maxChannelMigrationMeters = maxMigration;
        for (const HydrologyDeltaLobe& delta : data_.deltas_)
            entry.maxDeltaProgradationMeters =
                std::max(entry.maxDeltaProgradationMeters,
                         delta.progradationMeters);
        entry.activeChannelCount = data_.channels_.size();
        for (const HydrologyLakeState& lake : data_.lakes_) {
            if (lake.oxbow &&
                (lake.status == HydrologyLakeStatus::Oxbow ||
                 lake.status == HydrologyLakeStatus::Filling)) {
                ++entry.oxbowLakeCount;
            }
        }
        for (const HydrologyWaterfall& waterfall : data_.waterfalls_) {
            if (!waterfall.active) continue;
            ++entry.activeWaterfallCount;
            entry.maxWaterfallRetreatMeters =
                std::max(entry.maxWaterfallRetreatMeters,
                         waterfall.retreatMeters);
        }
        entry.erodedVolumeMeters3 = data_.budget_.erodedVolumeMeters3;
        entry.depositedVolumeMeters3 = data_.budget_.depositedVolumeMeters3;
        entry.exportedVolumeMeters3 = data_.budget_.exportedVolumeMeters3;
        entry.balanceErrorMeters3 = data_.budget_.balanceErrorMeters3;
        (void)season;
        data_.history_.push_back(entry);
    }

    bool initialize(const HydrologyEvolutionConfig& rawConfig,
                    std::shared_ptr<const HeightFunction> initialTerrain,
                    const BoundingBox& bounds,
                    const HydrologyEvolutionInput& inputs) {
        initialized_ = false;
        paused_ = false;
        cancelled_ = false;
        lastError_.clear();
        checkpoints_.clear();
        suspendedSedimentVolume_ = 0.0;
        initialSuspendedVolume_ = 0.0;
        lastSimulationMs_ = 0.0;
        nextChannelId_ = 100000u;
        nextLakeId_ = 500000u;
        nextWaterfallId_ = 1u;
        nextDeltaId_ = 1u;
        config_ = rawConfig;
        config_.sanitize();
        inputs_ = inputs;
        bounds_ = bounds;
        waterLevel_ = finiteOr(inputs_.waterLevelMeters, 0.0f);
        if (!initialTerrain) {
            lastError_ = "hydrological evolution requires initial terrain";
            return false;
        }
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        if (!std::isfinite(mn.x) || !std::isfinite(mn.z) ||
            !std::isfinite(mx.x) || !std::isfinite(mx.z) ||
            !(mx.x > mn.x) || !(mx.z > mn.z) || !(mx.y > mn.y)) {
            lastError_ = "invalid hydrological evolution bounds";
            return false;
        }
        step_ = config_.resolutionMeters;
        cols_ = std::max(2, static_cast<int>(
            std::ceil((mx.x - mn.x) / step_)) + 1);
        rows_ = std::max(2, static_cast<int>(
            std::ceil((mx.z - mn.z) / step_)) + 1);
        const std::size_t n =
            static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
        if (n > 250000u) {
            lastError_ = "hydrological evolution resolution exceeds cell budget";
            return false;
        }
        stepYears_ = config_.effectiveTimeStepYears();
        totalSteps_ = config_.effectiveStepCount();
        seedVariation_.assign(n, 0.5f);
        {
            // Deterministic process-rate variation derived from the configured
            // seed (continuous Perlin sample at a seed-dependent world offset).
            const float offsetX =
                static_cast<float>((config_.seed & 0xffffu) % 4096u) * 0.0113f;
            const float offsetZ =
                static_cast<float>(((config_.seed >> 16u) & 0xffffu) % 4096u) *
                0.0137f;
            const float invScale = 1.0f / std::max(1.0f, step_ * 8.0f);
            for (int row = 0; row < rows_; ++row) {
                for (int col = 0; col < cols_; ++col) {
                    const float nx = static_cast<float>(col) * invScale + offsetX;
                    const float nz = static_cast<float>(row) * invScale + offsetZ;
                    seedVariation_[indexOf(col, row)] = clamp01(
                        0.5f + 0.5f * Perlin2D::sample(glm::vec2(nx, nz)));
                }
            }
        }
        data_ = HydrologyEvolutionField{};
        data_.config_ = config_;
        data_.bounds_ = bounds_;
        data_.step_ = step_;
        data_.cols_ = cols_;
        data_.rows_ = rows_;
        data_.waterLevel_ = waterLevel_;
        data_.effectiveStepYears_ = stepYears_;
        data_.totalSteps_ = totalSteps_;
        data_.stepsCompleted_ = 0;
        data_.currentTimeYears_ = 0.0;
        auto zeros = [n]() { return std::vector<float>(n, 0.0f); };
        data_.initialHeights_ = zeros();
        data_.heights_ = zeros();
        data_.channelMask_.assign(n, 0u);
        data_.channelWidth_ = zeros();
        data_.channelDepth_ = zeros();
        data_.channelDischarge_ = zeros();
        data_.flowAccumulation_ = zeros();
        data_.flowDirection_.assign(n, 8u);
        data_.slope_ = zeros();
        data_.streamPower_ = zeros();
        data_.sedimentConcentration_ = zeros();
        data_.sedimentLoad_ = zeros();
        data_.channelMigration_ = zeros();
        data_.erosionDepth_ = zeros();
        data_.depositionHeight_ = zeros();
        data_.pointBarThickness_ = zeros();
        data_.floodDepositThickness_ = zeros();
        data_.deltaDepositThickness_ = zeros();
        data_.lakeDepositThickness_ = zeros();
        data_.alluvialThickness_ = zeros();
        data_.floodExtent_ = zeros();
        data_.floodDepth_ = zeros();
        data_.floodFrequency_ = zeros();
        data_.floodplainExtent_ = zeros();
        data_.floodplainSoil_ = zeros();
        data_.leveeHeight_ = zeros();
        data_.groundwaterDepth_ = zeros();
        data_.waterTableElevation_ = zeros();
        data_.saturatedSoil_ = zeros();
        data_.seasonalWaterTableOffset_ = zeros();
        data_.wetlandSuitability_ = zeros();
        data_.soilMoisture_ = zeros();
        data_.waterRetention_ = zeros();
        data_.drainage_.assign(n, 0.5f);
        data_.wetlandMask_.assign(n, 0u);
        data_.lakeMask_.assign(n, 0u);
        data_.lakeDepth_ = zeros();
        data_.lakeWaterLevel_ = zeros();
        data_.lakeIdGrid_.assign(n, 0u);
        data_.deltaMask_ = zeros();
        data_.deltaThickness_ = zeros();
        data_.deltaProgradation_ = zeros();
        data_.deltaLobeGrid_.assign(n, 0u);
        data_.grainFractions_.assign(
            n, std::array<float, 4>{0.10f, 0.32f, 0.36f, 0.22f});
        data_.provenanceClass_.assign(n, static_cast<std::uint8_t>(
            GeologicalClass::Sedimentary));
        data_.provenanceLayer_.assign(n, 0u);
        data_.provenanceResistance_.assign(n, 0.55f);
        data_.channelIdGrid_.assign(n, 0u);
        data_.waterfallMask_.assign(n, 0u);
        data_.channels_.clear();
        data_.lakes_.clear();
        data_.waterfalls_.clear();
        data_.deltas_.clear();
        data_.history_.clear();
        data_.budget_ = HydrologySedimentBudget{};
        for (int row = 0; row < rows_; ++row) {
            const float z = cellZ(row);
            for (int col = 0; col < cols_; ++col) {
                const float x = cellX(col);
                float h = initialTerrain->getHeightAt(x, z);
                if (!std::isfinite(h)) h = waterLevel_;
                h = clampHeight(h);
                const std::size_t i = indexOf(col, row);
                data_.initialHeights_[i] = h;
                data_.heights_[i] = h;
            }
        }
        data_.valid_ = true;
        auto adapter = std::make_shared<StateHeightAdapter>(&data_);
        HydrologyConfig hydroConfig = inputs_.hydrologyConfig;
        hydroConfig.enabled = true;
        hydroConfig.resolutionMeters = step_;
        hydroConfig.sanitize();
        EnvironmentFieldConfig envConfig = inputs_.environmentConfig;
        envConfig.sanitize();
        if (envConfig.cacheCapacity == 0u) envConfig.cacheCapacity = 512u;
        const GeologicalExposureProvider* exposure =
            inputs_.geologicalState && inputs_.geologicalState->valid()
                ? static_cast<const GeologicalExposureProvider*>(
                      inputs_.geologicalState)
                : nullptr;
        EnvironmentalField environment(adapter, bounds_, envConfig,
                                       waterLevel_, nullptr, exposure,
                                       &data_);
        HydrologyRunoffInput runoff;
        const HydrologyRunoffInput* runoffPtr = nullptr;
        if (environment.valid() && inputs_.climate &&
            inputs_.climate->valid() &&
            inputs_.climate->buildHydrologyRunoffInput(
                cols_, rows_, step_, glm::vec2(mn.x, mn.z),
                inputs_.climate->queryFromConfig(), runoff)) {
            runoffPtr = &runoff;
        }
        HydrologyField hydro(adapter, environment.valid() ? &environment : nullptr,
                             bounds_, waterLevel_, hydroConfig, runoffPtr);
        HydrologySample hs;
        float precipFactor = 1.0f;
        if (inputs_.climate && inputs_.climate->valid()) {
            ClimateSample cs;
            if (inputs_.climate->sample(0.5f * (mn.x + mx.x),
                                        0.5f * (mn.z + mx.z), cs) &&
                cs.valid) {
                precipFactor = clamp01(cs.precipitationMmPerYear / 1000.0f);
            }
        } else if (inputs_.climateConfig.precipitationMmPerYear > 0.0f) {
            precipFactor = clamp01(
                inputs_.climateConfig.precipitationMmPerYear / 1000.0f *
                inputs_.climateConfig.precipitationIntensity);
        }
        if (hydro.valid()) {
            for (int row = 0; row < rows_; ++row) {
                for (int col = 0; col < cols_; ++col) {
                    const std::size_t i = indexOf(col, row);
                    if (!hydro.sampleCell(i, hs)) continue;
                    data_.channelMask_[i] = hs.channelMember ? 1u : 0u;
                    data_.channelWidth_[i] = hs.riverWidthMeters;
                    data_.flowAccumulation_[i] = hs.flowAccumulation;
                    data_.flowDirection_[i] =
                        static_cast<std::uint8_t>(hs.flowDirection);
                    data_.slope_[i] = hs.slope;
                    data_.channelDischarge_[i] =
                        std::max(0.0f, hs.flowAccumulation / 10000.0f *
                                          (0.65f + 0.35f * precipFactor));
                    data_.sedimentConcentration_[i] =
                        data_.channelMask_[i] ? 0.15f : 0.0f;
                    data_.sedimentLoad_[i] = data_.channelDischarge_[i] *
                                             std::max(0.01f, hs.slope) *
                                             config_.sedimentTransport;
                    data_.soilMoisture_[i] = hs.hydrologyMoisture;
                    data_.wetlandSuitability_[i] = hs.wetlandSuitability;
                    data_.drainage_[i] = hs.drainageDensity;
                    data_.floodplainExtent_[i] = hs.floodSusceptibility;
                }
            }
            data_.channels_ = hydro.rivers();
            for (HydrologyRiverSegment& segment : data_.channels_) {
                if (segment.id == 0u || segment.id < 100000u)
                    segment.id = nextChannelId_++;
                resampleChannel(segment);
                for (HydrologyRiverPoint& pt : segment.points) {
                    pt.discharge =
                        std::max(0.05f, pt.flowAccumulation / 10000.0f *
                                            (0.65f + 0.35f * precipFactor));
                    pt.depth = std::clamp(
                        0.35f + 0.05f * pt.width +
                            0.25f * std::sqrt(std::max(0.0f,
                                                       pt.flowAccumulation) /
                                              1.0e6f),
                        0.25f, 12.0f);
                    pt.sedimentLoad = pt.discharge *
                                      std::max(0.01f, pt.slope) *
                                      config_.sedimentTransport;
                }
            }
            refreshChannelAttributes(&hydro, precipFactor);
            for (const HydrologyLake& lake : hydro.lakes()) {
                HydrologyLakeState state;
                state.id = nextLakeId_++;
                state.sourceHydrologyLakeId = lake.id;
                state.watershedId = lake.watershedId;
                state.outletCell = lake.outletCell;
                state.status = HydrologyLakeStatus::Lake;
                state.center = lake.center;
                state.waterLevel = lake.waterSurfaceElevation;
                state.spillElevation = lake.spillElevation;
                state.bedElevation = lake.minBedElevation;
                state.maxDepthMeters = lake.maxDepthMeters;
                state.areaSquareMeters = lake.areaSquareMeters;
                state.volumeCubicMeters = lake.volumeCubicMeters;
                state.initialWaterLevel = lake.waterSurfaceElevation;
                state.initialAreaSquareMeters = lake.areaSquareMeters;
                state.initialVolumeCubicMeters = lake.volumeCubicMeters;
                state.closedBasin = lake.closedBasin;
                state.shoreline = lake.shoreline;
                state.sourceLabel = "hydrology-depression";
                data_.lakes_.push_back(std::move(state));
            }
            for (int row = 0; row < rows_; ++row) {
                for (int col = 0; col < cols_; ++col) {
                    const std::size_t i = indexOf(col, row);
                    if (!hydro.sampleCell(i, hs) || !hs.lake) continue;
                    const std::uint32_t hydroLakeId = hs.lakeId;
                    for (std::size_t li = 0; li < data_.lakes_.size(); ++li) {
                        if (data_.lakes_[li].sourceHydrologyLakeId !=
                            hydroLakeId)
                            continue;
                        HydrologyLakeState& lake = data_.lakes_[li];
                        data_.lakeMask_[i] = 1u;
                        data_.lakeIdGrid_[i] = lake.id;
                        data_.lakeWaterLevel_[i] = lake.waterLevel;
                        const float depth =
                            std::max(0.0f, lake.waterLevel -
                                               data_.heights_[i]);
                        data_.lakeDepth_[i] = depth;
                        lake.cells.push_back(static_cast<std::uint32_t>(i));
                        break;
                    }
                }
            }
        }
        initializeProvenanceAndGrain();
        const float season0 = 0.5f +
            0.5f * std::sin(kTwoPi * config_.seasonalFloodPhase);
        updateGroundwater(season0, precipFactor,
                          config_.seasonalWaterTableAmplitude *
                              (2.0f * season0 - 1.0f));
        for (std::size_t i = 0; i < n; ++i) {
            if (!std::isfinite(data_.heights_[i]))
                data_.heights_[i] = data_.initialHeights_[i];
        }
        data_.valid_ = true;
        data_.currentTimeYears_ = 0.0;
        data_.budget_.remainingSuspendedVolumeMeters3 = 0.0;
        updateHistoryEntry(0, 0.0, season0);
        initialState_ = data_;
        initialized_ = true;
        return true;
    }

    void recomputeFlowDirectionsFromTerrain() {
        constexpr int kDx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
        constexpr int kDz[8] = {0, 1, 1, 1, 0, -1, -1, -1};
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                const float h = data_.heights_[i];
                float bestDrop = 1.0e-5f;
                std::uint8_t bestDir = static_cast<std::uint8_t>(
                    HydrologyFlowDirection::Outlet);
                for (int k = 0; k < 8; ++k) {
                    const int nc = col + kDx[k];
                    const int nr = row + kDz[k];
                    if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_)
                        continue;
                    const float dist =
                        (kDx[k] != 0 && kDz[k] != 0) ? step_ * 1.41421356f
                                                     : step_;
                    const float drop =
                        (h - data_.heights_[indexOf(nc, nr)]) / dist;
                    if (drop > bestDrop) {
                        bestDrop = drop;
                        bestDir = static_cast<std::uint8_t>(k);
                    }
                }
                data_.flowDirection_[i] = bestDir;
            }
        }
    }

    bool runStepImpl(int stepNumber) {
        const std::size_t n = data_.heights_.size();
        const float cellArea = step_ * step_;
        const glm::vec3 mn = bounds_.getMin();
        const glm::vec3 mx = bounds_.getMax();
        const float margin =
            std::min(1.0f, 0.25f * std::max(0.0f, mx.y - mn.y));
        const float lowerY = mn.y + margin;

        const double dtScale =
            std::clamp(stepYears_ / 25.0, 0.1, 8.0);
        float seasonPhase = config_.seasonalFloodPhase +
                            0.173f * static_cast<float>(stepNumber - 1);
        seasonPhase -= std::floor(seasonPhase);
        const float season =
            0.5f + 0.5f * std::sin(kTwoPi * seasonPhase);
        const float seasonalOffset =
            config_.seasonalWaterTableAmplitude * (2.0f * season - 1.0f);
        const float seasonalFloodFactor =
            1.0f + 0.5f * config_.seasonalFlooding * (2.0f * season - 1.0f);
        float precipFactor = 1.0f;
        if (inputs_.climate && inputs_.climate->valid()) {
            ClimateSample cs;
            if (inputs_.climate->sample(0.5f * (mn.x + mx.x),
                                        0.5f * (mn.z + mx.z), cs) &&
                cs.valid) {
                precipFactor = clamp01(cs.precipitationMmPerYear / 1000.0f);
            }
        } else if (inputs_.climateConfig.precipitationMmPerYear > 0.0f) {
            precipFactor = clamp01(
                inputs_.climateConfig.precipitationMmPerYear / 1000.0f *
                inputs_.climateConfig.precipitationIntensity);
        }
        auto activeAt = [&](int col, int row) {
            return activeCell(col, row, cellX(col), cellZ(row));
        };

        if (config_.upliftRateMetersPerYear != 0.0f) {
            const float uplift =
                config_.upliftRateMetersPerYear *
                static_cast<float>(stepYears_);
            for (int row = 0; row < rows_; ++row) {
                for (int col = 0; col < cols_; ++col) {
                    const std::size_t i = indexOf(col, row);
                    if (!activeAt(col, row)) continue;
                    if (data_.heights_[i] <= waterLevel_ + 0.01f) continue;
                    data_.heights_[i] =
                        clampHeight(data_.heights_[i] + uplift);
                }
            }
        }

        // Reset per-step geometry masks while preserving cumulative fields.
        std::fill(data_.channelMask_.begin(), data_.channelMask_.end(), 0u);
        std::fill(data_.channelWidth_.begin(), data_.channelWidth_.end(), 0.0f);
        std::fill(data_.channelDepth_.begin(), data_.channelDepth_.end(), 0.0f);
        std::fill(data_.channelDischarge_.begin(),
                  data_.channelDischarge_.end(), 0.0f);
        std::fill(data_.streamPower_.begin(), data_.streamPower_.end(), 0.0f);
        std::fill(data_.channelIdGrid_.begin(), data_.channelIdGrid_.end(), 0u);
        std::fill(data_.waterfallMask_.begin(),
                  data_.waterfallMask_.end(), 0u);
        std::fill(data_.lakeMask_.begin(), data_.lakeMask_.end(), 0u);
        std::fill(data_.lakeDepth_.begin(), data_.lakeDepth_.end(), 0.0f);
        std::fill(data_.lakeWaterLevel_.begin(), data_.lakeWaterLevel_.end(),
                  0.0f);
        std::fill(data_.lakeIdGrid_.begin(), data_.lakeIdGrid_.end(), 0u);

        auto adapter = std::make_shared<StateHeightAdapter>(&data_);
        HydrologyConfig hydroConfig = inputs_.hydrologyConfig;
        hydroConfig.enabled = true;
        hydroConfig.resolutionMeters = step_;
        hydroConfig.sanitize();
        EnvironmentFieldConfig envConfig = inputs_.environmentConfig;
        envConfig.sanitize();
        if (envConfig.cacheCapacity == 0u) envConfig.cacheCapacity = 512u;
        const GeologicalExposureProvider* exposure =
            inputs_.geologicalState && inputs_.geologicalState->valid()
                ? static_cast<const GeologicalExposureProvider*>(
                      inputs_.geologicalState)
                : nullptr;
        EnvironmentalField environment(adapter, bounds_, envConfig,
                                       waterLevel_, nullptr, exposure,
                                       &data_);
        HydrologyRunoffInput runoff;
        const HydrologyRunoffInput* runoffPtr = nullptr;
        if (environment.valid() && inputs_.climate &&
            inputs_.climate->valid() &&
            inputs_.climate->buildHydrologyRunoffInput(
                cols_, rows_, step_, glm::vec2(mn.x, mn.z),
                inputs_.climate->queryFromConfig(), runoff)) {
            runoffPtr = &runoff;
        }
        HydrologyField hydro(
            adapter, environment.valid() ? &environment : nullptr, bounds_,
            waterLevel_, hydroConfig, runoffPtr);
        if (!hydro.valid()) {
            lastError_ = "existing HydrologyField unavailable in evolution step";
            return false;
        }
        HydrologySample hs;
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                if (!hydro.sampleCell(i, hs)) continue;
                data_.flowAccumulation_[i] = hs.flowAccumulation;
                data_.flowDirection_[i] =
                    static_cast<std::uint8_t>(hs.flowDirection);
                data_.slope_[i] =
                    std::isfinite(hs.slope) ? hs.slope : data_.slope_[i];
                if (data_.soilMoisture_[i] <= 0.0f)
                    data_.soilMoisture_[i] = hs.hydrologyMoisture;
                if (data_.wetlandSuitability_[i] <= 0.0f)
                    data_.wetlandSuitability_[i] = hs.wetlandSuitability;
            }
        }
        refreshChannelAttributes(&hydro, precipFactor);

        auto provenanceForCell = [&](int col, int row, GeologicalClass& cls,
                                     std::uint8_t& layer,
                                     float& resistance) {
            GeologicalExposureSample exp;
            provenanceAt(cellX(col), cellZ(row), data_.heights_[indexOf(col, row)],
                         exp, cls, layer, resistance);
        };
        auto erodeOwn = [&](std::size_t i, float desired) -> float {
            if (!(desired > 1.0e-6f)) return 0.0f;
            const float floorY =
                data_.heights_[i] >= waterLevel_ - 1.0e-3f
                    ? std::max(lowerY, waterLevel_ + 0.02f)
                    : lowerY;
            const float available =
                std::max(0.0f, data_.heights_[i] - floorY);
            const float amount = std::min(desired, available);
            if (!(amount > 1.0e-6f)) return 0.0f;
            data_.heights_[i] -= amount;
            data_.erosionDepth_[i] += amount;
            const double volume = static_cast<double>(amount) * cellArea;
            data_.budget_.erodedVolumeMeters3 += volume;
            suspendedSedimentVolume_ += volume;
            return amount;
        };
        auto depositOwn = [&](std::size_t i, float desiredThickness,
                              int kind, float energy,
                              GeologicalClass sourceClass, std::uint8_t layer,
                              float resistance,
                              const char* provenanceSource) -> float {
            (void)provenanceSource;
            if (!(desiredThickness > 1.0e-6f) ||
                !(suspendedSedimentVolume_ > 1.0e-9)) {
                return 0.0f;
            }
            const double desiredVolume =
                static_cast<double>(desiredThickness) * cellArea;
            const double volume =
                std::min(desiredVolume, suspendedSedimentVolume_);
            if (!(volume > 1.0e-12)) return 0.0f;
            const float thickness =
                static_cast<float>(volume / cellArea);
            suspendedSedimentVolume_ -= volume;
            data_.budget_.depositedVolumeMeters3 += volume;
            switch (kind) {
                case 1:
                    data_.budget_.pointBarDepositionMeters3 += volume;
                    data_.pointBarThickness_[i] += thickness;
                    break;
                case 2:
                    data_.budget_.floodDepositionMeters3 += volume;
                    data_.floodDepositThickness_[i] += thickness;
                    break;
                case 3:
                    data_.budget_.deltaDepositionMeters3 += volume;
                    data_.deltaDepositThickness_[i] += thickness;
                    break;
                case 4:
                    data_.budget_.lakeDepositionMeters3 += volume;
                    data_.lakeDepositThickness_[i] += thickness;
                    break;
                case 5:
                    data_.budget_.coastalRedistributionMeters3 += volume;
                    data_.deltaDepositThickness_[i] += thickness;
                    break;
                default:
                    data_.budget_.channelDepositionMeters3 += volume;
                    break;
            }
            data_.heights_[i] =
                clampHeight(data_.heights_[i] + thickness);
            data_.depositionHeight_[i] += thickness;
            const float oldAlluvial = data_.alluvialThickness_[i];
            data_.alluvialThickness_[i] += thickness;
            const auto mix = grainMixForClass(
                sourceClass, clamp01(energy), config_.grainSizeSorting,
                config_.grainSortingStrength);
            std::array<float, 4> updated = mix;
            if (oldAlluvial > 1.0e-4f) {
                const float total = oldAlluvial + thickness;
                for (std::size_t g = 0; g < 4u; ++g) {
                    updated[g] =
                        (data_.grainFractions_[i][g] * oldAlluvial +
                         mix[g] * thickness) /
                        total;
                }
            }
            float sum = 0.0f;
            for (float v : updated) sum += std::max(0.0f, v);
            if (sum > 1.0e-6f)
                for (float& v : updated) v = std::max(0.0f, v) / sum;
            data_.grainFractions_[i] = updated;
            data_.provenanceClass_[i] =
                static_cast<std::uint8_t>(sourceClass);
            data_.provenanceLayer_[i] = layer;
            data_.provenanceResistance_[i] = resistance;
            return thickness;
        };

        // Delegate regional hillslope/thermal/weathering/transport pass to
        // the existing ErosionField solver (own accounting preserved
        // separately in HydrologySedimentBudget).
        if (config_.useExistingErosionSolver) {
            ErosionConfig erosionConfig = inputs_.erosionConfig;
            erosionConfig.enabled = true;
            erosionConfig.resolutionMeters = step_;
            erosionConfig.iterations = config_.erosionIterationsPerStep;
            erosionConfig.hydraulicErosion = true;
            erosionConfig.thermalErosion = true;
            erosionConfig.geologicalWeathering = true;
            erosionConfig.multiScale = true;
            erosionConfig.erosionIntensity = config_.erosionIntensity;
            erosionConfig.regionBoundsEnabled = config_.regionalUpdateEnabled;
            erosionConfig.regionMinX = config_.regionMinX;
            erosionConfig.regionMinZ = config_.regionMinZ;
            erosionConfig.regionMaxX = config_.regionMaxX;
            erosionConfig.regionMaxZ = config_.regionMaxZ;
            erosionConfig.sanitize();
            const ErosionResistanceProvider* resistance =
                inputs_.geologicalState && inputs_.geologicalState->valid()
                    ? static_cast<const ErosionResistanceProvider*>(
                          inputs_.geologicalState)
                    : nullptr;
            ErosionField erosion(adapter, &environment, &hydro, bounds_,
                                 waterLevel_, erosionConfig, resistance);
            if (erosion.valid()) {
                for (int row = 0; row < rows_; ++row) {
                    for (int col = 0; col < cols_; ++col) {
                        const std::size_t i = indexOf(col, row);
                        if (!activeAt(col, row)) continue;
                        ErosionSample es;
                        if (!erosion.sampleCell(i, es) || !es.valid) continue;
                        const float originalHeight = data_.heights_[i];
                        float delta = es.finalHeightMeters - originalHeight;
                        if (!std::isfinite(delta) ||
                            std::abs(delta) < 1.0e-6f) {
                            continue;
                        }
                        if (delta < 0.0f &&
                            originalHeight >= waterLevel_ - 1.0e-3f) {
                            const float floorY =
                                std::max(lowerY, waterLevel_ + 0.02f);
                            delta = std::max(delta, floorY - originalHeight);
                        }
                        const float newHeight =
                            clampHeight(originalHeight + delta);
                        delta = newHeight - originalHeight;
                        data_.heights_[i] = newHeight;
                        if (delta < 0.0f) {
                            data_.erosionDepth_[i] += -delta;
                        } else if (delta > 0.0f) {
                            data_.depositionHeight_[i] += delta;
                            data_.alluvialThickness_[i] += delta;
                            GeologicalClass sourceClass =
                                GeologicalClass::Sedimentary;
                            std::uint8_t layer = 0u;
                            float resistanceValue = 0.55f;
                            provenanceForCell(col, row, sourceClass, layer,
                                              resistanceValue);
                            const auto mix = grainMixForClass(
                                sourceClass, 0.35f,
                                config_.grainSizeSorting,
                                config_.grainSortingStrength);
                            data_.grainFractions_[i] = mix;
                            data_.provenanceClass_[i] =
                                static_cast<std::uint8_t>(sourceClass);
                            data_.provenanceLayer_[i] = layer;
                            data_.provenanceResistance_[i] = resistanceValue;
                        }
                    }
                }
                const double solverEroded =
                    erosion.totalErodedVolumeMeters3();
                const double solverDeposited =
                    erosion.totalDepositedVolumeMeters3();
                const double solverExported =
                    erosion.exportedSedimentVolumeMeters3();
                data_.budget_.existingSolverErodedMeters3 += solverEroded;
                data_.budget_.existingSolverDepositedMeters3 +=
                    solverDeposited;
                data_.budget_.existingSolverExportedMeters3 +=
                    solverExported;
                // Downstream hydrological evolution receives part of the
                // existing solver's exported sediment load (real erosion
                // supply, not sediment created from nothing).
                const double imported = solverExported * 0.5;
                data_.budget_.importedSedimentVolumeMeters3 += imported;
                suspendedSedimentVolume_ += imported;
            }
        }

        const float qRef = channelDischargeReference();
        const float spacing =
            std::max(2.0f, config_.channelSampleSpacingMeters);

        // 1. Meander migration + coherent cutoff/oxbow formation.
        for (HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.points.size() < 3u) continue;
            computeCurvature(segment);
            for (HydrologyRiverPoint& pt : segment.points)
                pt.elevation = data_.heightAt(pt.position.x, pt.position.y);
            if (!config_.riverMigration || !(config_.migrationRate > 0.0f))
                continue;
            const std::vector<HydrologyRiverPoint> oldPoints =
                segment.points;
            std::vector<HydrologyRiverPoint> moved = oldPoints;
            double stepMigrationSum = 0.0;
            std::size_t migratedPoints = 0u;
            for (std::size_t i = 1u; i + 1u < oldPoints.size(); ++i) {
                const glm::vec2 a =
                    oldPoints[i].position - oldPoints[i - 1u].position;
                const glm::vec2 b =
                    oldPoints[i + 1u].position - oldPoints[i].position;
                const float la = glm::length(a);
                const float lb = glm::length(b);
                if (la < 1.0e-3f || lb < 1.0e-3f) continue;
                const glm::vec2 ua = a / la;
                const glm::vec2 ub = b / lb;
                const float cross =
                    ua.x * ub.y - ua.y * ub.x;
                const float dot =
                    std::clamp(glm::dot(ua, ub), -1.0f, 1.0f);
                const float turn = std::atan2(cross, dot);
                if (std::abs(turn) < 1.0e-4f) continue;
                const float curvatureFactor = clamp01(
                    std::abs(turn) * 1.8f * config_.meanderCurvatureGain);
                const float qNorm = clamp01(oldPoints[i].discharge /
                                            std::max(0.5f, qRef));
                GeologicalExposureSample exp;
                GeologicalClass cls = GeologicalClass::Unknown;
                std::uint8_t layer = 0u;
                float resistance = 0.55f;
                provenanceAt(oldPoints[i].position.x, oldPoints[i].position.y,
                             data_.heightAt(oldPoints[i].position.x,
                                            oldPoints[i].position.y),
                             exp, cls, layer, resistance);
                resistance = std::max(
                    0.15f, resistance * config_.rockResistanceScale);
                const float rateVariation =
                    0.75f + 0.50f *
                                 variationAt(oldPoints[i].position.x,
                                             oldPoints[i].position.y);
                float amount =
                    config_.migrationRate *
                    static_cast<float>(dtScale) * step_ * 0.22f *
                    curvatureFactor * (0.35f + 0.65f * qNorm) *
                    (0.55f / resistance) * rateVariation;
                amount =
                    std::min(amount, step_ * 0.35f);
                if (!(amount > 1.0e-5f)) continue;
                const glm::vec2 tangent = glm::normalize(ua + ub);
                const glm::vec2 left(-tangent.y, tangent.x);
                const glm::vec2 outer = turn > 0.0f ? -left : left;
                moved[i].position += outer * amount;
                moved[i].position.x = std::clamp(
                    moved[i].position.x, mn.x + 0.02f * step_,
                    mx.x - 0.02f * step_);
                moved[i].position.y = std::clamp(
                    moved[i].position.y, mn.z + 0.02f * step_,
                    mx.z - 0.02f * step_);
                moved[i].curvature = turn / (0.5f * (la + lb));
                stepMigrationSum += amount;
                ++migratedPoints;
            }
            if (migratedPoints == 0u) continue;
            // Smooth migrated interior points while preserving endpoints.
            std::vector<HydrologyRiverPoint> smoothed = moved;
            for (std::size_t i = 1u; i + 1u < moved.size(); ++i) {
                smoothed[i].position =
                    0.25f * moved[i - 1u].position +
                    0.50f * moved[i].position +
                    0.25f * moved[i + 1u].position;
            }
            // Remove points that collapse below coherent spacing.
            std::vector<HydrologyRiverPoint> cleaned;
            cleaned.reserve(smoothed.size());
            cleaned.push_back(smoothed.front());
            for (std::size_t i = 1u; i + 1u < smoothed.size(); ++i) {
                if (glm::length(smoothed[i].position -
                                cleaned.back().position) >=
                    std::max(1.0f, spacing * 0.35f)) {
                    cleaned.push_back(smoothed[i]);
                }
            }
            if (glm::length(smoothed.back().position -
                            cleaned.back().position) < 1.0e-3f) {
                if (cleaned.size() > 1u) cleaned.back() = smoothed.back();
                else cleaned.push_back(smoothed.back());
            } else {
                cleaned.push_back(smoothed.back());
            }
            if (cleaned.size() < 2u) continue;
            bool cutoff = false;
            for (std::size_t i = 1u; i + 2u < cleaned.size() && !cutoff;
                 ++i) {
                for (std::size_t j = i + 2u; j + 1u < cleaned.size(); ++j) {
                    const float dist = glm::length(cleaned[i].position -
                                                  cleaned[j].position);
                    if (dist > config_.cutoffThresholdMeters) continue;
                    float loopArcLength = 0.0f;
                    for (std::size_t k = i; k < j; ++k) {
                        loopArcLength += glm::length(
                            cleaned[k + 1u].position -
                            cleaned[k].position);
                    }
                    if (loopArcLength <
                            config_.cutoffThresholdMeters * 1.8f ||
                        loopArcLength < dist * 2.2f) {
                        continue;
                    }
                    // Form oxbow lake from the abandoned meander loop.
                    const std::size_t loopCount = j - i + 1u;
                    if (loopCount >= 3u) {
                        std::vector<glm::vec2> loop;
                        loop.reserve(loopCount);
                        glm::vec2 center(0.0f);
                        double minElevation = 1.0e30;
                        double meanElevation = 0.0;
                        for (std::size_t k = i; k <= j; ++k) {
                            loop.push_back(cleaned[k].position);
                            center += cleaned[k].position;
                            const float h = data_.heightAt(
                                cleaned[k].position.x,
                                cleaned[k].position.y);
                            minElevation = std::min(minElevation,
                                                    static_cast<double>(h));
                            meanElevation += h;
                        }
                        center /= static_cast<float>(loopCount);
                        meanElevation /= static_cast<double>(loopCount);
                        double twiceArea = 0.0;
                        for (std::size_t k = 0; k < loop.size(); ++k) {
                            const glm::vec2& p0 = loop[k];
                            const glm::vec2& p1 = loop[(k + 1u) % loop.size()];
                            twiceArea += static_cast<double>(p0.x) * p1.y -
                                         static_cast<double>(p1.x) * p0.y;
                        }
                        const float polygonArea = static_cast<float>(
                            std::fabs(twiceArea) * 0.5);
                        HydrologyLakeState oxbow;
                        oxbow.id = nextLakeId_++;
                        oxbow.sourceLabel = "meander-cutoff";
                        oxbow.status = HydrologyLakeStatus::Oxbow;
                        oxbow.oxbow = true;
                        oxbow.center = center;
                        oxbow.bedElevation =
                            static_cast<float>(minElevation);
                        oxbow.waterLevel = std::max(
                            oxbow.bedElevation + 0.15f,
                            std::min(static_cast<float>(meanElevation),
                                     oxbow.bedElevation + 1.6f));
                        oxbow.spillElevation = oxbow.waterLevel + 0.15f;
                        oxbow.maxDepthMeters =
                            std::max(0.1f, oxbow.waterLevel -
                                               oxbow.bedElevation);
                        oxbow.areaSquareMeters =
                            std::max(polygonArea, cellArea * 1.5f);
                        oxbow.volumeCubicMeters =
                            oxbow.areaSquareMeters *
                            std::max(0.1f, 0.45f * oxbow.maxDepthMeters);
                        oxbow.initialWaterLevel = oxbow.waterLevel;
                        oxbow.initialAreaSquareMeters =
                            oxbow.areaSquareMeters;
                        oxbow.initialVolumeCubicMeters =
                            oxbow.volumeCubicMeters;
                        oxbow.watershedId = segment.watershedId;
                        oxbow.closedBasin = true;
                        for (std::size_t k = 0; k < loopCount; k += 2u)
                            oxbow.shoreline.push_back(loop[k]);
                        data_.lakes_.push_back(std::move(oxbow));
                        ++segment.cutoffCount;
                    }
                    // Shortcut: retain points before i and jump to j.
                    std::vector<HydrologyRiverPoint> shortcut;
                    shortcut.insert(shortcut.end(), cleaned.begin(),
                                    cleaned.begin() + static_cast<std::ptrdiff_t>(i + 1u));
                    shortcut.insert(shortcut.end(),
                                    cleaned.begin() + static_cast<std::ptrdiff_t>(j),
                                    cleaned.end());
                    if (shortcut.size() >= 2u) cleaned = std::move(shortcut);
                    cutoff = true;
                    break;
                }
            }
            segment.points = std::move(cleaned);
            segment.lengthMeters = segment.points.back().distance;
            segment.maxMigrationPerStepMeters = std::max(
                segment.maxMigrationPerStepMeters,
                static_cast<float>(stepMigrationSum /
                                   static_cast<double>(migratedPoints)));
            segment.migrationDistanceMeters +=
                static_cast<float>(stepMigrationSum /
                                   static_cast<double>(migratedPoints));
            computeCurvature(segment);
        }

        // 2. Channel rasterization, channel-bed/bank erosion, stream power
        // incision and per-cell hydraulic geometry.
        auto applyChannelGeometry = [&](bool erodePass) {
            for (std::size_t si = 0; si < data_.channels_.size(); ++si) {
                HydrologyRiverSegment& segment = data_.channels_[si];
                if (segment.points.size() < 2u) continue;
                for (std::size_t k = 1u; k < segment.points.size(); ++k) {
                    const HydrologyRiverPoint& a = segment.points[k - 1u];
                    const HydrologyRiverPoint& b = segment.points[k];
                    const glm::vec2 aPos = a.position;
                    const glm::vec2 bPos = b.position;
                    const glm::vec2 ab = bPos - aPos;
                    const float len2 = glm::dot(ab, ab);
                    if (len2 < 1.0e-6f) continue;
                    const float len = std::sqrt(len2);
                    const glm::vec2 tangent = ab / len;
                    const glm::vec2 left(-tangent.y, tangent.x);
                    const float turn =
                        0.5f * (a.curvature + b.curvature) * len;
                    const float curvatureFactor = clamp01(
                        std::abs(turn) * 1.8f *
                        config_.meanderCurvatureGain);
                    const glm::vec2 outer =
                        turn > 0.0f ? -left : left;
                    const float width = 0.5f * (a.width + b.width);
                    const float halfW = std::max(0.25f, width * 0.5f);
                    const float effectiveHalfW =
                        std::max(halfW, step_ * 0.58f);
                    const float depth = 0.5f * (a.depth + b.depth);
                    const float discharge = 0.5f * (a.discharge + b.discharge);
                    const float slope = 0.5f * (a.slope + b.slope);
                    const float radius = effectiveHalfW + step_ * 1.75f;
                    const int c0 = std::clamp(
                        static_cast<int>(std::floor(
                            (std::min(aPos.x, bPos.x) - radius - mn.x) /
                            step_)),
                        0, cols_ - 1);
                    const int c1 = std::clamp(
                        static_cast<int>(std::ceil(
                            (std::max(aPos.x, bPos.x) + radius - mn.x) /
                            step_)),
                        0, cols_ - 1);
                    const int r0 = std::clamp(
                        static_cast<int>(std::floor(
                            (std::min(aPos.y, bPos.y) - radius - mn.z) /
                            step_)),
                        0, rows_ - 1);
                    const int r1 = std::clamp(
                        static_cast<int>(std::ceil(
                            (std::max(aPos.y, bPos.y) + radius - mn.z) /
                            step_)),
                        0, rows_ - 1);
                    for (int row = r0; row <= r1; ++row) {
                        for (int col = c0; col <= c1; ++col) {
                            if (!activeAt(col, row)) continue;
                            const glm::vec2 p(cellX(col), cellZ(row));
                            const float t = std::clamp(
                                glm::dot(p - aPos, ab) / len2, 0.0f, 1.0f);
                            const glm::vec2 closest = aPos + ab * t;
                            const float d = glm::length(p - closest);
                            if (d > radius) continue;
                            const std::size_t i = indexOf(col, row);
                            const float elev =
                                a.elevation + (b.elevation - a.elevation) * t -
                                depth * (1.0f - std::min(1.0f, d / effectiveHalfW));
                            if (erodePass) {
                                GeologicalExposureSample exp;
                                GeologicalClass cls = GeologicalClass::Unknown;
                                std::uint8_t layer = 0u;
                                float resistance = 0.55f;
                                provenanceAt(cellX(col), cellZ(row),
                                             data_.heights_[i], exp, cls, layer,
                                             resistance);
                                resistance = std::max(
                                    0.15f, resistance * config_.rockResistanceScale);
                                const float qNorm = clamp01(
                                    discharge / std::max(0.5f, qRef));
                                if (d <= effectiveHalfW + 0.01f) {
                                    data_.channelMask_[i] = 1u;
                                    data_.channelWidth_[i] = width;
                                    data_.channelDepth_[i] = depth;
                                    data_.channelDischarge_[i] = discharge;
                                    data_.channelIdGrid_[i] = segment.id;
                                    data_.slope_[i] = slope;
                                    const float streamPower =
                                        std::pow(std::max(0.02f, discharge),
                                                 0.5f) *
                                        std::pow(std::max(0.004f, slope),
                                                 0.6f) *
                                        config_.erosionIntensity *
                                        (0.55f / resistance) *
                                        (1.0f + 0.6f *
                                            clamp01(config_
                                                .upliftRateMetersPerYear *
                                                500.0f));
                                    data_.streamPower_[i] =
                                        std::max(data_.streamPower_[i],
                                                 streamPower);
                                    const float baseLevel =
                                        waterLevel_ + 0.02f;
                                    const float h = data_.heights_[i];
                                    if (h > baseLevel) {
                                        const float target = std::max(
                                            baseLevel,
                                            std::min(h, elev)); // channel bed
                                        const float cap =
                                            std::max(0.02f, step_ * 0.16f *
                                                                static_cast<float>(dtScale));
                                        const float carve = std::min(
                                            cap, std::max(0.0f, h - target));
                                        const float removed = erodeOwn(i, carve);
                                        data_.budget_.channelIncisionMeters3 +=
                                            static_cast<double>(removed) *
                                            cellArea;
                                        const float streamIncision =
                                            config_.erosionIntensity *
                                            static_cast<float>(dtScale) *
                                            step_ * 0.035f *
                                            std::pow(0.25f + qNorm, 0.35f) *
                                            std::pow(clamp01(slope / 0.3f),
                                                     0.6f) *
                                            (0.55f / resistance) *
                                            (1.0f + 0.5f *
                                                clamp01(config_
                                                    .upliftRateMetersPerYear *
                                                    500.0f)) *
                                            (0.75f + 0.50f * variationAt(
                                                cellX(col), cellZ(row)));
                                        const float streamRemoved = erodeOwn(
                                            i, std::min(streamIncision,
                                                        std::max(0.0f,
                                                                 data_.heights_[i] -
                                                                     baseLevel)));
                                        data_.budget_.channelIncisionMeters3 +=
                                            static_cast<double>(streamRemoved) *
                                            cellArea;
                                    }
                                } else {
                                    const float side =
                                        glm::dot(p - closest, outer);
                                    const float falloff = 1.0f - smoothstep(
                                        effectiveHalfW + step_ * 0.45f,
                                        effectiveHalfW + step_ * 1.45f, d);
                                    if (side > 0.0f && falloff > 0.01f &&
                                        curvatureFactor > 0.02f) {
                                        const float bankAmount =
                                            config_.migrationErosionIntensity *
                                            static_cast<float>(dtScale) *
                                            step_ * 0.075f *
                                            curvatureFactor * falloff *
                                            (0.4f + 0.6f * qNorm) *
                                            (0.55f / resistance) *
                                            (0.75f + 0.50f * variationAt(
                                                cellX(col), cellZ(row)));
                                        const float removed = erodeOwn(
                                            i, std::min(bankAmount,
                                                        step_ * 0.12f));
                                        data_.budget_.bankErosionMeters3 +=
                                            static_cast<double>(removed) *
                                            cellArea;
                                        data_.channelMigration_[i] = std::max(
                                            data_.channelMigration_[i],
                                            segment.migrationDistanceMeters +
                                                segment.maxMigrationPerStepMeters);
                                    }
                                }
                            }
                        }
                    }
                }
            }
        };
        applyChannelGeometry(true);

        // 3. Point-bar deposition on inner bends (uses sediment supply from
        // channel/bank erosion and imported suspended load).
        for (const HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.points.size() < 3u) continue;
            for (std::size_t k = 1u; k < segment.points.size(); ++k) {
                const HydrologyRiverPoint& a = segment.points[k - 1u];
                const HydrologyRiverPoint& b = segment.points[k];
                const glm::vec2 ab = b.position - a.position;
                const float len2 = glm::dot(ab, ab);
                if (len2 < 1.0e-6f) continue;
                const float len = std::sqrt(len2);
                const glm::vec2 tangent = ab / len;
                const glm::vec2 left(-tangent.y, tangent.x);
                const float turn =
                    0.5f * (a.curvature + b.curvature) * len;
                const float curvatureFactor = clamp01(
                    std::abs(turn) * 1.8f * config_.meanderCurvatureGain);
                if (curvatureFactor <= 0.04f) continue;
                const glm::vec2 outer = turn > 0.0f ? -left : left;
                const float halfW =
                    std::max(0.25f, 0.5f * (a.width + b.width) * 0.5f);
                const float effectiveHalfW = std::max(halfW, step_ * 0.58f);
                const float radius = effectiveHalfW + step_ * 1.4f;
                const glm::vec2 aPos = a.position;
                const glm::vec2 bPos = b.position;
                const int c0 = std::clamp(
                    static_cast<int>(std::floor(
                        (std::min(aPos.x, bPos.x) - radius - mn.x) / step_)),
                    0, cols_ - 1);
                const int c1 = std::clamp(
                    static_cast<int>(std::ceil(
                        (std::max(aPos.x, bPos.x) + radius - mn.x) / step_)),
                    0, cols_ - 1);
                const int r0 = std::clamp(
                    static_cast<int>(std::floor(
                        (std::min(aPos.y, bPos.y) - radius - mn.z) / step_)),
                    0, rows_ - 1);
                const int r1 = std::clamp(
                    static_cast<int>(std::ceil(
                        (std::max(aPos.y, bPos.y) + radius - mn.z) / step_)),
                    0, rows_ - 1);
                for (int row = r0; row <= r1; ++row) {
                    for (int col = c0; col <= c1; ++col) {
                        if (!activeAt(col, row)) continue;
                        const glm::vec2 p(cellX(col), cellZ(row));
                        const float t = std::clamp(
                            glm::dot(p - aPos, ab) / len2, 0.0f, 1.0f);
                        const glm::vec2 closest = aPos + ab * t;
                        const float d = glm::length(p - closest);
                        if (d <= effectiveHalfW + 0.05f ||
                            d > effectiveHalfW + step_ * 1.35f)
                            continue;
                        if (glm::dot(p - closest, outer) >= 0.0f) continue;
                        const std::size_t i = indexOf(col, row);
                        if (data_.channelMask_[i] != 0u) continue;
                        const float falloff =
                            1.0f - smoothstep(effectiveHalfW + 0.04f,
                                              effectiveHalfW + step_ * 1.35f,
                                              d);
                        const float desired =
                            config_.sedimentDeposition *
                            config_.migrationErosionIntensity *
                            static_cast<float>(dtScale) * step_ * 0.085f *
                            curvatureFactor * falloff *
                            (0.4f + 0.6f * clamp01(a.discharge /
                                                   std::max(0.5f, qRef))) *
                            (0.75f + 0.50f * variationAt(cellX(col),
                                                         cellZ(row)));
                        GeologicalClass src = GeologicalClass::Sedimentary;
                        std::uint8_t layer = 0u;
                        float resistance = 0.55f;
                        provenanceForCell(col, row, src, layer, resistance);
                        depositOwn(i, desired, 1, 0.85f, src, layer,
                                   resistance, "point-bar");
                    }
                }
            }
        }

        // 4. Waterfall detection / upstream knickpoint retreat.
        for (HydrologyWaterfall& waterfall : data_.waterfalls_) {
            if (!waterfall.active) continue;
            HydrologyRiverSegment* channel = nullptr;
            for (HydrologyRiverSegment& segment : data_.channels_) {
                if (segment.id == waterfall.channelId) {
                    channel = &segment;
                    break;
                }
            }
            if (!channel || channel->points.size() < 2u) {
                waterfall.active = false;
                continue;
            }
            for (HydrologyRiverPoint& pt : channel->points)
                pt.elevation = data_.heightAt(pt.position.x, pt.position.y);
            const float qRefLocal =
                std::max(0.5f, channel->dischargeProxy);
            const float localQ =
                channel->points[std::min<std::size_t>(
                    static_cast<std::size_t>(waterfall.pointIndex),
                    channel->points.size() - 1u)]
                    .discharge;
            const float retreat =
                config_.waterfallRetreatRate *
                static_cast<float>(dtScale) * step_ * 0.16f *
                (0.4f + 0.6f * clamp01(localQ / qRefLocal)) /
                std::max(0.2f,
                         waterfall.sourceResistance *
                             config_.rockResistanceScale);
            const float spacingLocal =
                std::max(1.0f, config_.channelSampleSpacingMeters);
            waterfall.retreatAccumulatorMeters += retreat;
            while (waterfall.retreatAccumulatorMeters >=
                       spacingLocal * 0.6f &&
                   waterfall.pointIndex > 0u) {
                waterfall.retreatAccumulatorMeters -= spacingLocal * 0.6f;
                const std::uint32_t newIndex =
                    waterfall.pointIndex - 1u;
                waterfall.retreatMeters +=
                    glm::length(channel->points[newIndex].position -
                                waterfall.position);
                waterfall.pointIndex = newIndex;
                waterfall.position = channel->points[newIndex].position;
            }
            const std::size_t crestIdx = waterfall.pointIndex;
            const std::size_t baseIdx =
                std::min(crestIdx + 1u, channel->points.size() - 1u);
            waterfall.crestElevation = channel->points[crestIdx].elevation;
            waterfall.baseElevation = channel->points[baseIdx].elevation;
            waterfall.dropHeightMeters = std::max(
                0.0f, waterfall.crestElevation - waterfall.baseElevation);
            if (waterfall.dropHeightMeters < 0.25f ||
                crestIdx == 0u) {
                if (waterfall.dropHeightMeters < 0.25f)
                    waterfall.active = false;
            }
            // Progressive knickpoint notch erosion at the updated position.
            const float notch =
                std::min(step_ * 0.16f,
                         waterfall.dropHeightMeters * 0.12f *
                             config_.erosionIntensity *
                             static_cast<float>(dtScale) /
                             std::max(0.2f, waterfall.sourceResistance *
                                                 config_.rockResistanceScale));
            if (notch > 1.0e-5f) {
                const int col = std::clamp(
                    static_cast<int>(std::floor(
                        (waterfall.position.x - mn.x) / step_)),
                    0, cols_ - 1);
                const int row = std::clamp(
                    static_cast<int>(std::floor(
                        (waterfall.position.y - mn.z) / step_)),
                    0, rows_ - 1);
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        const int c = col + dc;
                        const int r = row + dr;
                        if (c < 0 || r < 0 || c >= cols_ || r >= rows_)
                            continue;
                        if (!activeAt(c, r)) continue;
                        const float falloff =
                            (dc == 0 && dr == 0) ? 1.0f : 0.35f;
                        const float removed = erodeOwn(
                            indexOf(c, r), notch * falloff);
                        data_.budget_.channelIncisionMeters3 +=
                            static_cast<double>(removed) * cellArea;
                    }
                }
            }
        }
        for (HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.points.size() < 2u) continue;
            for (std::size_t k = 1u; k < segment.points.size(); ++k) {
                HydrologyRiverPoint& p0 = segment.points[k - 1u];
                HydrologyRiverPoint& p1 = segment.points[k];
                p0.elevation = data_.heightAt(p0.position.x, p0.position.y);
                p1.elevation = data_.heightAt(p1.position.x, p1.position.y);
                const float dist = glm::length(p1.position - p0.position);
                if (!(dist > 1.0e-4f)) continue;
                const float slope = std::max(
                    0.0f, (p0.elevation - p1.elevation) / dist);
                p1.slope = 0.5f * p1.slope + 0.5f * slope;
                if (slope <= config_.waterfallSlopeThreshold) continue;
                bool exists = false;
                for (const HydrologyWaterfall& wf : data_.waterfalls_) {
                    if (!wf.active || wf.channelId != segment.id) continue;
                    if (glm::length(wf.position - p1.position) <
                        step_ * 1.5f) {
                        exists = true;
                        break;
                    }
                }
                if (exists) continue;
                HydrologyWaterfall wf;
                wf.id = nextWaterfallId_++;
                wf.channelId = segment.id;
                wf.pointIndex = static_cast<std::uint32_t>(k);
                wf.position = p1.position;
                wf.crestElevation = p0.elevation;
                wf.baseElevation = p1.elevation;
                wf.dropHeightMeters =
                    std::max(0.0f, p0.elevation - p1.elevation);
                wf.initialDropHeightMeters = wf.dropHeightMeters;
                GeologicalExposureSample exp;
                GeologicalClass cls = GeologicalClass::Unknown;
                std::uint8_t layer = 0u;
                float resistance = 0.55f;
                provenanceAt(p1.position.x, p1.position.y, p1.elevation, exp,
                             cls, layer, resistance);
                wf.sourceResistance = resistance;
                wf.geologicalLayerId = layer;
                wf.formationStep = stepNumber;
                const float minWaterfallDrop =
                    std::max(1.5f, step_ * 0.22f);
                wf.active = wf.dropHeightMeters >= minWaterfallDrop;
                if (wf.active) data_.waterfalls_.push_back(std::move(wf));
            }
        }
        for (const HydrologyWaterfall& wf : data_.waterfalls_) {
            if (!wf.active) continue;
            const int col = std::clamp(
                static_cast<int>(std::floor((wf.position.x - mn.x) / step_)),
                0, cols_ - 1);
            const int row = std::clamp(
                static_cast<int>(std::floor((wf.position.y - mn.z) / step_)),
                0, rows_ - 1);
            data_.waterfallMask_[indexOf(col, row)] = 1u;
        }

        // 5. Floodplain / natural flood approximation.
        std::vector<float> stepFloodExtent(n, 0.0f);
        std::vector<float> stepFloodDepth(n, 0.0f);
        struct FloodNode {
            std::size_t cell = 0u;
            float level = 0.0f;
            int dist = 0;
        };
        std::queue<FloodNode> queue;
        const int maxFloodDistance = std::max(
            1, static_cast<int>(std::lround(
                   1.0f + 6.0f * config_.floodFrequency *
                              (0.75f + 0.25f * seasonalFloodFactor))));
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                if (data_.channelMask_[i] == 0u) continue;
                const float width = std::max(0.25f, data_.channelWidth_[i]);
                const float depth = std::max(0.2f, data_.channelDepth_[i]);
                const float discharge = data_.channelDischarge_[i];
                const float slope = std::max(0.0f, data_.slope_[i]);
                const float capacity =
                    std::max(0.05f, 0.5f * width * depth *
                                        std::sqrt(slope + 0.01f) *
                                        config_.channelCapacityScale);
                const float qEff =
                    discharge * (0.55f + 0.85f * config_.floodFrequency) *
                    seasonalFloodFactor;
                const float ratio = qEff / capacity;
                float excess = 0.0f;
                if (ratio > 1.0f) {
                    excess = (ratio - 1.0f) * depth;
                } else if (config_.floodFrequency > 0.18f && slope < 0.12f &&
                           discharge > 0.03f) {
                    excess = config_.floodFrequency * depth * 0.35f;
                }
                if (!(excess > 0.005f)) continue;
                const float floodDepthEstimate = std::min(
                    step_ * 0.6f,
                    excess * config_.floodDepthScale *
                        (0.4f + 0.6f * config_.floodFrequency));
                if (!(floodDepthEstimate > 0.005f)) continue;
                const float level = data_.heights_[i] + depth * 0.65f +
                                    floodDepthEstimate;
                queue.push(FloodNode{i, level, 0});
            }
        }
        constexpr int kDr[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
        constexpr int kDc[8] = {-1, -1, -1, 0, 0, 1, 1, 1};
        while (!queue.empty()) {
            const FloodNode node = queue.front();
            queue.pop();
            if (node.dist >= maxFloodDistance) continue;
            const int col =
                static_cast<int>(node.cell % static_cast<std::size_t>(cols_));
            const int row =
                static_cast<int>(node.cell / static_cast<std::size_t>(cols_));
            for (int k = 0; k < 8; ++k) {
                const int nc = col + kDc[k];
                const int nr = row + kDr[k];
                if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_) continue;
                if (!activeAt(nc, nr)) continue;
                const std::size_t ni = indexOf(nc, nr);
                if (data_.channelMask_[ni] != 0u ||
                    data_.lakeMask_[ni] != 0u)
                    continue;
                const float h = data_.heights_[ni];
                if (h >= node.level - 0.005f) continue;
                const float depth = node.level - h;
                if (!(depth > stepFloodDepth[ni] + 0.01f)) continue;
                stepFloodDepth[ni] = depth;
                stepFloodExtent[ni] = 1.0f;
                queue.push(FloodNode{ni, node.level, node.dist + 1});
            }
        }
        // 6. Point-bar/flood/levee/floodplain-soil deposition and fields.
        for (std::size_t i = 0; i < n; ++i) {
            if (data_.channelMask_[i] != 0u) continue;
            const bool flooded = stepFloodExtent[i] > 0.5f;
            if (flooded) {
                const int col = static_cast<int>(
                    i % static_cast<std::size_t>(cols_));
                const int row = static_cast<int>(
                    i / static_cast<std::size_t>(cols_));
                bool adjacentChannel = false;
                for (int k = 0; k < 8; ++k) {
                    const int nc = col + kDc[k];
                    const int nr = row + kDr[k];
                    if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_)
                        continue;
                    if (data_.channelMask_[indexOf(nc, nr)] != 0u) {
                        adjacentChannel = true;
                        break;
                    }
                }
                const float depth = stepFloodDepth[i];
                const float energy =
                    adjacentChannel ? 0.85f
                                    : std::max(0.15f,
                                               1.0f - depth /
                                                   std::max(0.5f,
                                                            step_ * 0.6f));
                float desired =
                    depth * 0.085f * config_.floodplainDeposition *
                    static_cast<float>(dtScale) *
                    (0.35f + 0.65f * config_.floodFrequency) /
                    (1.0f + 4.0f * energy) *
                    (0.75f + 0.50f * variationAt(
                        cellX(static_cast<int>(i % static_cast<std::size_t>(cols_))),
                        cellZ(static_cast<int>(i / static_cast<std::size_t>(cols_)))));
                if (adjacentChannel)
                    desired *= 1.0f + 2.2f * config_.leveeFormation;
                GeologicalClass src = GeologicalClass::Sedimentary;
                std::uint8_t layer = 0u;
                float resistance = 0.55f;
                provenanceForCell(col, row, src, layer, resistance);
                const float deposited =
                    depositOwn(i, desired, 2, energy, src, layer, resistance,
                               "flood");
                if (adjacentChannel) {
                    data_.leveeHeight_[i] +=
                        deposited * (0.4f + 0.8f * config_.leveeFormation);
                }
            }
            // Floodplain soil formation updates even on untouched floodplain.
            float soilDelta =
                0.035f * config_.floodplainSoilFormation *
                static_cast<float>(dtScale) *
                (0.25f + 0.55f * config_.floodFrequency);
            if (flooded) soilDelta *= 1.8f;
            if (data_.floodplainExtent_[i] > 0.1f) {
                data_.floodplainSoil_[i] = clamp01(
                    data_.floodplainSoil_[i] + soilDelta);
            }
            if (stepFloodExtent[i] > 0.1f) {
                data_.floodExtent_[i] =
                    std::max(data_.floodExtent_[i], stepFloodExtent[i]);
                data_.floodDepth_[i] =
                    std::max(data_.floodDepth_[i], stepFloodDepth[i]);
                data_.floodFrequency_[i] = std::max(
                    data_.floodFrequency_[i],
                    clamp01(0.35f * config_.floodFrequency +
                            0.65f * config_.floodFrequency *
                                clamp01(stepFloodDepth[i] /
                                        std::max(0.25f, step_ * 0.18f))));
                data_.floodplainExtent_[i] = 1.0f;
            }
        }

        // 7. Lake / oxbow evolution: water balance, sediment filling,
        // shoreline migration and lake/wetland/drained transition.
        {
            std::vector<std::uint8_t> newLakeMask(n, 0u);
            std::vector<float> newLakeDepth(n, 0.0f);
            std::vector<float> newLakeLevel(n, 0.0f);
            std::vector<std::uint32_t> newLakeId(n, 0u);
            for (HydrologyLakeState& lake : data_.lakes_) {
                const float radiusInitial = std::sqrt(
                    std::max(lake.areaSquareMeters, cellArea) / kPi);
                const float maxRadius = radiusInitial * 1.9f + step_ * 2.5f;
                double inflow = 0.0;
                for (std::uint32_t cell : lake.cells) {
                    if (cell >= n) continue;
                    const int col = static_cast<int>(
                        cell % static_cast<std::size_t>(cols_));
                    const int row = static_cast<int>(
                        cell / static_cast<std::size_t>(cols_));
                    for (int k = 0; k < 8; ++k) {
                        const int nc = col + kDc[k];
                        const int nr = row + kDr[k];
                        if (nc < 0 || nr < 0 || nc >= cols_ ||
                            nr >= rows_)
                            continue;
                        const std::size_t ni = indexOf(nc, nr);
                        if (data_.channelMask_[ni] != 0u)
                            inflow += 0.5 * data_.channelDischarge_[ni];
                    }
                }
                if (lake.oxbow) inflow *= 0.45;
                // Local runoff contribution scales with basin area.
                inflow += 0.03f *
                          std::sqrt(std::max(0.0f, lake.areaSquareMeters) /
                                    1000.0f) *
                          precipFactor;
                const float inflowNorm =
                    std::clamp(static_cast<float>(inflow), 0.0f, 4.0f);
                const float outflowFraction = lake.closedBasin
                    ? 0.08f
                    : std::clamp(
                          0.30f +
                              (lake.waterLevel - lake.spillElevation) /
                                  std::max(1.0f, lake.spillElevation -
                                                     lake.bedElevation),
                          0.18f, 1.0f);
                const float levelDelta =
                    config_.lakeEvolution *
                    static_cast<float>(dtScale) *
                    (0.055f * inflowNorm -
                     0.04f * outflowFraction * (0.5f + inflowNorm) -
                     0.022f * (1.0f + 0.35f * (2.0f * season - 1.0f)));
                const float maxDelta =
                    std::max(0.08f, 0.22f * std::max(0.2f,
                                                      lake.maxDepthMeters));
                lake.waterLevel = std::clamp(
                    lake.waterLevel +
                        std::clamp(levelDelta, -maxDelta, maxDelta),
                    lake.bedElevation + 0.02f,
                    lake.closedBasin
                        ? lake.bedElevation + maxDelta * 4.0f +
                              lake.initialWaterLevel
                        : lake.spillElevation + 0.35f);
                lake.inflow = inflowNorm;
                lake.outflow = inflowNorm * outflowFraction;
                // Sediment filling across wet lake cells.
                std::vector<std::uint32_t> oldCells = lake.cells;
                float depositedSum = 0.0f;
                for (std::uint32_t cell : oldCells) {
                    if (cell >= n) continue;
                    if (newLakeMask[cell] != 0u) continue;
                    const float depth = std::max(
                        0.0f, lake.waterLevel - data_.heights_[cell]);
                    if (depth <= 0.02f) continue;
                    const float desired =
                        std::min(0.35f, depth * 0.5f) *
                        config_.lakeSedimentFilling *
                        static_cast<float>(dtScale) * 0.035f *
                        (0.35f + 0.65f * inflowNorm);
                    GeologicalClass src = GeologicalClass::Sedimentary;
                    std::uint8_t layer = 0u;
                    float resistance = 0.55f;
                    const int col = static_cast<int>(
                        cell % static_cast<std::size_t>(cols_));
                    const int row = static_cast<int>(
                        cell / static_cast<std::size_t>(cols_));
                    provenanceForCell(col, row, src, layer, resistance);
                    const float dep = depositOwn(
                        cell, desired, 4, 0.15f, src, layer, resistance,
                        "lake");
                    depositedSum += dep;
                }
                if (!oldCells.empty()) {
                    lake.sedimentThicknessMeters +=
                        depositedSum / static_cast<float>(oldCells.size());
                }
                // Recompute connected water cells (shoreline migration).
                std::vector<std::uint32_t> cells;
                const int centerCol = std::clamp(
                    static_cast<int>(std::floor(
                        (lake.center.x - mn.x) / step_)),
                    0, cols_ - 1);
                const int centerRow = std::clamp(
                    static_cast<int>(std::floor(
                        (lake.center.y - mn.z) / step_)),
                    0, rows_ - 1);
                const int search = std::max(
                    1, static_cast<int>(std::ceil(maxRadius / step_)));
                std::queue<std::size_t> bfs;
                std::vector<std::uint8_t> visited(n, 0u);
                const std::size_t centerCell = indexOf(centerCol, centerRow);
                auto wetAt = [&](int col, int row, std::size_t idx) {
                    if (col < 0 || row < 0 || col >= cols_ ||
                        row >= rows_)
                        return false;
                    if (!activeAt(col, row)) return false;
                    if (newLakeMask[idx] != 0u) return false;
                    const glm::vec2 pos(cellX(col), cellZ(row));
                    if (glm::length(pos - lake.center) > maxRadius)
                        return false;
                    return data_.heights_[idx] < lake.waterLevel - 0.01f;
                };
                if (wetAt(centerCol, centerRow, centerCell)) {
                    visited[centerCell] = 1u;
                    bfs.push(centerCell);
                } else {
                    std::size_t best = centerCell;
                    float bestDist = std::numeric_limits<float>::max();
                    for (int r = std::max(0, centerRow - search);
                         r <= std::min(rows_ - 1, centerRow + search); ++r) {
                        for (int c = std::max(0, centerCol - search);
                             c <= std::min(cols_ - 1, centerCol + search);
                             ++c) {
                            const std::size_t idx = indexOf(c, r);
                            if (!wetAt(c, r, idx)) continue;
                            const float d =
                                glm::length(glm::vec2(cellX(c), cellZ(r)) -
                                            lake.center);
                            if (d < bestDist) {
                                bestDist = d;
                                best = idx;
                            }
                        }
                    }
                    if (bestDist < maxRadius) {
                        visited[best] = 1u;
                        bfs.push(best);
                    }
                }
                while (!bfs.empty()) {
                    const std::size_t cell = bfs.front();
                    bfs.pop();
                    cells.push_back(static_cast<std::uint32_t>(cell));
                    const int col = static_cast<int>(
                        cell % static_cast<std::size_t>(cols_));
                    const int row = static_cast<int>(
                        cell / static_cast<std::size_t>(cols_));
                    for (int k = 0; k < 8; ++k) {
                        const int nc = col + kDc[k];
                        const int nr = row + kDr[k];
                        if (nc < 0 || nr < 0 || nc >= cols_ ||
                            nr >= rows_)
                            continue;
                        const std::size_t ni = indexOf(nc, nr);
                        if (visited[ni] != 0u) continue;
                        if (!wetAt(nc, nr, ni)) continue;
                        visited[ni] = 1u;
                        bfs.push(ni);
                    }
                }
                lake.cells = std::move(cells);
                float area = 0.0f;
                float volume = 0.0f;
                float minBed = lake.bedElevation;
                if (!lake.cells.empty()) {
                    minBed = std::numeric_limits<float>::max();
                    for (std::uint32_t cell : lake.cells) {
                        const float h = data_.heights_[cell];
                        const float depth =
                            std::max(0.0f, lake.waterLevel - h);
                        area += cellArea;
                        volume += depth * cellArea;
                        minBed = std::min(minBed, h);
                        newLakeMask[cell] = 1u;
                        newLakeDepth[cell] = depth;
                        newLakeLevel[cell] = lake.waterLevel;
                        newLakeId[cell] = lake.id;
                    }
                    lake.bedElevation = minBed;
                }
                lake.areaSquareMeters = area;
                lake.volumeCubicMeters = volume;
                lake.maxDepthMeters =
                    std::max(0.0f, lake.waterLevel - lake.bedElevation);
                const float initialRadius =
                    std::sqrt(std::max(lake.initialAreaSquareMeters,
                                       cellArea) / kPi);
                const float radius =
                    std::sqrt(std::max(lake.areaSquareMeters, cellArea) / kPi);
                lake.shorelineMigrationMeters = radius - initialRadius;
                const float fillRatio =
                    lake.maxDepthMeters > 1.0e-4f
                        ? lake.sedimentThicknessMeters /
                              std::max(0.2f, lake.initialWaterLevel -
                                                 lake.bedElevation +
                                                 lake.sedimentThicknessMeters)
                        : 1.0f;
                if (lake.cells.empty() ||
                    lake.maxDepthMeters <= 0.08f) {
                    lake.status = fillRatio > 0.45f
                        ? HydrologyLakeStatus::Filled
                        : HydrologyLakeStatus::Drained;
                } else if (lake.maxDepthMeters <= 0.65f ||
                           fillRatio > 0.58f) {
                    lake.status = HydrologyLakeStatus::Wetland;
                } else if (lake.oxbow) {
                    lake.status = HydrologyLakeStatus::Oxbow;
                } else if (fillRatio > 0.22f) {
                    lake.status = HydrologyLakeStatus::Filling;
                } else {
                    lake.status = HydrologyLakeStatus::Lake;
                }
            }
            data_.lakeMask_ = std::move(newLakeMask);
            data_.lakeDepth_ = std::move(newLakeDepth);
            data_.lakeWaterLevel_ = std::move(newLakeLevel);
            data_.lakeIdGrid_ = std::move(newLakeId);
        }

        // 8. Delta growth at river mouths discharging into standing water +
        // deterministic distributary branching / lobe switching.
        {
            std::vector<HydrologyRiverSegment> newDistributaries;
            std::size_t channelCount = data_.channels_.size();
            for (std::size_t si = 0; si < channelCount; ++si) {
                HydrologyRiverSegment& segment = data_.channels_[si];
                if (segment.points.size() < 2u ||
                    segment.isDistributary)
                    continue;
                if (segment.channelClass !=
                        HydrologyChannelClass::MainRiver &&
                    segment.channelClass != HydrologyChannelClass::River) {
                    continue;
                }
                const HydrologyRiverPoint& mouth = segment.points.back();
                const int col = std::clamp(
                    static_cast<int>(std::floor((mouth.position.x - mn.x) /
                                                step_)),
                    0, cols_ - 1);
                const int row = std::clamp(
                    static_cast<int>(std::floor((mouth.position.y - mn.z) /
                                                step_)),
                    0, rows_ - 1);
                const std::size_t mouthCell = indexOf(col, row);
                bool standingWater =
                    data_.heights_[mouthCell] <= waterLevel_ + 0.25f ||
                    data_.lakeMask_[mouthCell] != 0u;
                if (!standingWater) {
                    for (int k = 0; k < 8 && !standingWater; ++k) {
                        const int nc = col + kDc[k];
                        const int nr = row + kDr[k];
                        if (nc < 0 || nr < 0 || nc >= cols_ ||
                            nr >= rows_)
                            continue;
                        const std::size_t ni = indexOf(nc, nr);
                        if (data_.heights_[ni] <= waterLevel_ + 0.05f ||
                            data_.lakeMask_[ni] != 0u) {
                            standingWater = true;
                        }
                    }
                }
                if (!standingWater || !(config_.deltaDevelopment > 0.0f))
                    continue;
                const glm::vec2 dir = glm::normalize(
                    mouth.position -
                    segment.points[segment.points.size() - 2u].position);
                HydrologyDeltaLobe* activeLobe = nullptr;
                int lobeIndex = -1;
                for (std::size_t di = 0; di < data_.deltas_.size(); ++di) {
                    HydrologyDeltaLobe& lobe = data_.deltas_[di];
                    if (!lobe.active || lobe.channelId != segment.id)
                        continue;
                    activeLobe = &lobe;
                    lobeIndex = static_cast<int>(di);
                    break;
                }
                bool created = false;
                if (activeLobe == nullptr) {
                    HydrologyDeltaLobe lobe;
                    lobe.id = nextDeltaId_++;
                    lobe.channelId = segment.id;
                    lobe.mouthCell =
                        static_cast<std::uint32_t>(mouthCell);
                    lobe.mouth = mouth.position;
                    lobe.direction = dir;
                    lobe.initialWaterLevel = waterLevel_;
                    lobe.formationStep = stepNumber;
                    GeologicalExposureSample exp;
                    GeologicalClass cls = GeologicalClass::Unknown;
                    std::uint8_t layer = 0u;
                    float resistance = 0.55f;
                    provenanceAt(mouth.position.x, mouth.position.y, mouth.elevation,
                                 exp, cls, layer, resistance);
                    lobe.provenanceClass = cls;
                    data_.deltas_.push_back(std::move(lobe));
                    activeLobe = &data_.deltas_.back();
                    lobeIndex = static_cast<int>(data_.deltas_.size() - 1);
                    created = true;
                } else if (stepNumber - activeLobe->formationStep >= 4 &&
                           activeLobe->progradationMeters > step_ * 0.45f &&
                           activeLobe->distributaryIds.size() >= 2u) {
                    activeLobe->active = false;
                    HydrologyDeltaLobe lobe;
                    lobe.id = nextDeltaId_++;
                    lobe.channelId = segment.id;
                    lobe.mouthCell = static_cast<std::uint32_t>(mouthCell);
                    lobe.mouth = mouth.position;
                    const float angle =
                        (stepNumber & 1) ? 0.65f : -0.65f;
                    const float c = std::cos(angle);
                    const float s = std::sin(angle);
                    lobe.direction = glm::vec2(
                        dir.x * c - dir.y * s,
                        dir.x * s + dir.y * c);
                    lobe.initialWaterLevel = waterLevel_;
                    lobe.formationStep = stepNumber;
                    lobe.provenanceClass =
                        data_.deltas_[static_cast<std::size_t>(lobeIndex)]
                            .provenanceClass;
                    data_.deltas_.push_back(std::move(lobe));
                    activeLobe = &data_.deltas_.back();
                    lobeIndex = static_cast<int>(data_.deltas_.size() - 1);
                    created = true;
                }
                if (activeLobe == nullptr) continue;
                if (created) {
                    // Distributary branching from the mouth.
                    for (int branch = 0; branch < 2; ++branch) {
                        const float angle =
                            (branch == 0 ? 0.42f : -0.42f) *
                            (0.9f + 0.2f * std::fmod(
                                static_cast<float>(stepNumber), 3.0f));
                        const float c = std::cos(angle);
                        const float s = std::sin(angle);
                        glm::vec2 bdir(
                            activeLobe->direction.x * c -
                                activeLobe->direction.y * s,
                            activeLobe->direction.x * s +
                                activeLobe->direction.y * c);
                        HydrologyRiverSegment branchSeg;
                        branchSeg.id = nextChannelId_++;
                        branchSeg.riverId = segment.riverId;
                        branchSeg.watershedId = segment.watershedId;
                        branchSeg.drainageBasinId = segment.drainageBasinId;
                        branchSeg.upstreamCell = segment.downstreamCell;
                        branchSeg.channelClass =
                            HydrologyChannelClass::Distributary;
                        branchSeg.isDistributary = true;
                        branchSeg.sourceRegion = false;
                        branchSeg.upstreamSegmentIds.push_back(segment.id);
                        branchSeg.lengthMeters =
                            std::max(2.0f * step_, 60.0f);
                        branchSeg.minWidthMeters =
                            std::max(0.5f, segment.meanWidthMeters * 0.5f);
                        branchSeg.maxWidthMeters = branchSeg.minWidthMeters;
                        branchSeg.meanWidthMeters = branchSeg.minWidthMeters;
                        branchSeg.upstreamAreaMeters2 =
                            segment.upstreamAreaMeters2 * 0.45f;
                        branchSeg.depthMeters =
                            std::max(0.3f, segment.depthMeters * 0.65f);
                        branchSeg.dischargeProxy =
                            segment.dischargeProxy * 0.45f;
                        branchSeg.sedimentLoadProxy =
                            segment.sedimentLoadProxy * 0.45f;
                        branchSeg.relativeFlowStrength = 0.55f;
                        const int branchPoints = std::max(
                            3, static_cast<int>(std::ceil(
                                   branchSeg.lengthMeters / spacing)) + 1);
                        for (int k = 0; k < branchPoints; ++k) {
                            const float t =
                                static_cast<float>(k) /
                                static_cast<float>(branchPoints - 1);
                            HydrologyRiverPoint pt;
                            pt.position =
                                mouth.position + bdir * (branchSeg.lengthMeters * t);
                            pt.position.x = std::clamp(pt.position.x, mn.x,
                                                       mx.x);
                            pt.position.y = std::clamp(pt.position.y, mn.z,
                                                       mx.z);
                            pt.elevation =
                                data_.heightAt(pt.position.x, pt.position.y);
                            pt.distance = branchSeg.lengthMeters * t;
                            pt.width = branchSeg.meanWidthMeters *
                                       (1.0f - 0.25f * t);
                            pt.flowAccumulation =
                                branchSeg.upstreamAreaMeters2 * (1.0f - 0.2f * t);
                            pt.discharge =
                                branchSeg.dischargeProxy * (1.0f - 0.2f * t);
                            pt.depth = branchSeg.depthMeters * (1.0f - 0.2f * t);
                            pt.sedimentLoad =
                                branchSeg.sedimentLoadProxy * (1.0f - 0.15f * t);
                            branchSeg.points.push_back(pt);
                        }
                        branchSeg.downstreamCell = segment.downstreamCell;
                        newDistributaries.push_back(std::move(branchSeg));
                        activeLobe->distributaryIds.push_back(
                            newDistributaries.back().id);
                    }
                }
                // Deposit delta lobe sediment around the mouth on shallow /
                // standing-water cells; consume only tracked suspended supply.
                const float maxRadius =
                    std::max(2.0f * step_, activeLobe->radiusMeters + 2.0f * step_);
                const int search = std::max(
                    1, static_cast<int>(std::ceil(maxRadius / step_)));
                const int centerCol = std::clamp(
                    static_cast<int>(std::floor(
                        (activeLobe->mouth.x - mn.x) / step_)),
                    0, cols_ - 1);
                const int centerRow = std::clamp(
                    static_cast<int>(std::floor(
                        (activeLobe->mouth.y - mn.z) / step_)),
                    0, rows_ - 1);
                float lobeThicknessMax = activeLobe->thicknessMeters;
                float maxDist = activeLobe->radiusMeters;
                double lobeDepositedVolume = 0.0;
                for (int dr = -search; dr <= search; ++dr) {
                    for (int dc = -search; dc <= search; ++dc) {
                        const int c = centerCol + dc;
                        const int r = centerRow + dr;
                        if (c < 0 || r < 0 || c >= cols_ || r >= rows_)
                            continue;
                        if (!activeAt(c, r)) continue;
                        const std::size_t i = indexOf(c, r);
                        const glm::vec2 pos(cellX(c), cellZ(r));
                        const glm::vec2 rel = pos - activeLobe->mouth;
                        const float dist = glm::length(rel);
                        if (dist > maxRadius) continue;
                        const float along =
                            glm::dot(rel, activeLobe->direction);
                        if (along < -0.5f * step_ && dist > step_) continue;
                        const float h = data_.heights_[i];
                        const bool shallowWater =
                            h <= waterLevel_ + 0.08f ||
                            data_.lakeMask_[i] != 0u;
                        if (!shallowWater && dist > 1.2f * step_) continue;
                        const float falloff =
                            std::max(0.15f, 1.0f - dist / maxRadius);
                        const float desired =
                            config_.deltaDevelopment *
                            static_cast<float>(dtScale) * step_ * 0.055f *
                            falloff * (0.75f + 0.50f * variationAt(pos.x,
                                                                   pos.y));
                        GeologicalClass src = activeLobe->provenanceClass;
                        std::uint8_t layer = 0u;
                        float resistance = 0.55f;
                        GeologicalExposureSample exp;
                        GeologicalClass tmpClass = GeologicalClass::Unknown;
                        provenanceAt(pos.x, pos.y, h, exp, tmpClass, layer,
                                     resistance);
                        if (src == GeologicalClass::Unknown) src = tmpClass;
                        const float dep = depositOwn(
                            i, desired, 3,
                            clamp01(1.0f - dist / maxRadius) * 0.85f, src,
                            layer, resistance, "delta");
                        if (dep > 1.0e-5f) {
                            data_.deltaMask_[i] = 1.0f;
                            data_.deltaThickness_[i] += dep;
                            data_.deltaLobeGrid_[i] = activeLobe->id;
                            lobeDepositedVolume +=
                                static_cast<double>(dep) * cellArea;
                            lobeThicknessMax =
                                std::max(lobeThicknessMax,
                                         data_.deltaThickness_[i]);
                            maxDist = std::max(maxDist, dist + 0.5f * step_);
                        }
                    }
                }
                activeLobe->radiusMeters = maxDist;
                activeLobe->thicknessMeters = lobeThicknessMax;
                activeLobe->volumeCubicMeters += lobeDepositedVolume;
                const float progradation =
                    std::max(0.0f, maxDist);
                activeLobe->progradationMeters = std::max(
                    activeLobe->progradationMeters, progradation);
                for (std::size_t i = 0; i < n; ++i) {
                    if (data_.deltaLobeGrid_[i] != activeLobe->id) continue;
                    data_.deltaProgradation_[i] = std::max(
                        data_.deltaProgradation_[i],
                        activeLobe->progradationMeters *
                            clamp01(1.0f -
                                    glm::length(
                                        glm::vec2(cellX(static_cast<int>(
                                                      i % static_cast<std::size_t>(cols_))),
                                                  cellZ(static_cast<int>(
                                                      i / static_cast<std::size_t>(cols_)))) -
                                        activeLobe->mouth) /
                                        std::max(maxRadius, 1.0f)));
                }
            }
            for (HydrologyRiverSegment& segment : newDistributaries) {
                data_.channels_.push_back(std::move(segment));
            }
            // Coastal redistribution: move a bounded part of the tracked
            // suspended load along the shoreline around existing delta lobes
            // (longshore/wave spreading), growing delta/coastal deposits
            // without consuming untracked sediment.
            if (config_.coastalRedistribution > 0.0f &&
                suspendedSedimentVolume_ > 1.0e-6 && !data_.deltas_.empty()) {
                std::vector<float> desired(n, 0.0f);
                std::vector<std::uint32_t> lobeForCell(n, 0u);
                std::vector<GeologicalClass> provenanceForCoast(
                    n, GeologicalClass::Sedimentary);
                for (const HydrologyDeltaLobe& lobe : data_.deltas_) {
                    if (!lobe.active && lobe.progradationMeters <= 0.0f)
                        continue;
                    const float radius = std::max(
                        step_ * 2.0f, lobe.radiusMeters + 2.0f * step_);
                    const int centerCol = std::clamp(
                        static_cast<int>(std::floor(
                            (lobe.mouth.x - mn.x) / step_)),
                        0, cols_ - 1);
                    const int centerRow = std::clamp(
                        static_cast<int>(std::floor(
                            (lobe.mouth.y - mn.z) / step_)),
                        0, rows_ - 1);
                    const int search = std::max(
                        1, static_cast<int>(std::ceil(radius / step_)));
                    for (int dr = -search; dr <= search; ++dr) {
                        for (int dc = -search; dc <= search; ++dc) {
                            const int c = centerCol + dc;
                            const int r = centerRow + dr;
                            if (c < 0 || r < 0 || c >= cols_ ||
                                r >= rows_)
                                continue;
                            if (!activeAt(c, r)) continue;
                            const std::size_t i = indexOf(c, r);
                            if (data_.channelMask_[i] != 0u) continue;
                            const glm::vec2 pos(cellX(c), cellZ(r));
                            const float dist =
                                glm::length(pos - lobe.mouth);
                            if (dist > radius) continue;
                            const float h = data_.heights_[i];
                            bool shoreline = h <= waterLevel_ + 0.08f;
                            if (!shoreline) {
                                for (int k = 0; k < 8 && !shoreline; ++k) {
                                    const int nc = c + kDc[k];
                                    const int nr = r + kDr[k];
                                    if (nc < 0 || nr < 0 || nc >= cols_ ||
                                        nr >= rows_)
                                        continue;
                                    if (data_.heights_[indexOf(nc, nr)] <=
                                        waterLevel_ + 0.08f)
                                        shoreline = true;
                                }
                            }
                            if (!shoreline) continue;
                            const float along = glm::dot(
                                pos - lobe.mouth, lobe.direction);
                            const float lateralWeight =
                                (along < -step_ && dist > step_)
                                    ? 0.35f
                                    : 1.0f;
                            const float falloff =
                                std::max(0.12f, 1.0f - dist / radius);
                            const float amount =
                                config_.coastalRedistribution *
                                static_cast<float>(dtScale) * step_ * 0.020f *
                                falloff * lateralWeight *
                                (0.75f + 0.50f * variationAt(pos.x, pos.y));
                            if (amount > desired[i]) {
                                desired[i] = amount;
                                lobeForCell[i] = lobe.id;
                                provenanceForCoast[i] = lobe.provenanceClass;
                            }
                        }
                    }
                }
                for (std::size_t i = 0; i < n; ++i) {
                    if (desired[i] <= 1.0e-6f || suspendedSedimentVolume_ <= 1.0e-9)
                        continue;
                    const int col = static_cast<int>(
                        i % static_cast<std::size_t>(cols_));
                    const int row = static_cast<int>(
                        i / static_cast<std::size_t>(cols_));
                    GeologicalClass src = provenanceForCoast[i];
                    std::uint8_t layer = 0u;
                    float resistance = 0.55f;
                    provenanceForCell(col, row, src, layer, resistance);
                    const float deposited = depositOwn(
                        i, desired[i], 5, 0.45f, src, layer, resistance,
                        "coastal-redistribution");
                    if (deposited > 1.0e-5f) {
                        data_.deltaMask_[i] = 1.0f;
                        data_.deltaThickness_[i] += deposited;
                        if (lobeForCell[i] != 0u) {
                            data_.deltaLobeGrid_[i] = lobeForCell[i];
                            data_.deltaProgradation_[i] = std::max(
                                data_.deltaProgradation_[i], 0.5f * step_);
                        }
                    }
                }
            }
        }

        // 9. Groundwater / seasonal water table / wetland suitability.
        updateGroundwater(season, precipFactor, seasonalOffset);

        // Merge channel migration grid metrics and export residual suspended
        // sediment while preserving exact managed sediment accounting.
        for (const HydrologyRiverSegment& segment : data_.channels_) {
            if (segment.migrationDistanceMeters <= 0.0f &&
                segment.maxMigrationPerStepMeters <= 0.0f)
                continue;
            for (const HydrologyRiverPoint& pt : segment.points) {
                const int col = std::clamp(
                    static_cast<int>(std::floor((pt.position.x - mn.x) / step_)),
                    0, cols_ - 1);
                const int row = std::clamp(
                    static_cast<int>(std::floor((pt.position.y - mn.z) / step_)),
                    0, rows_ - 1);
                const std::size_t i = indexOf(col, row);
                data_.channelMigration_[i] = std::max(
                    data_.channelMigration_[i],
                    segment.migrationDistanceMeters +
                        segment.maxMigrationPerStepMeters);
            }
        }
        const double exportVolume =
            suspendedSedimentVolume_ * 0.05;
        suspendedSedimentVolume_ -= exportVolume;
        data_.budget_.exportedVolumeMeters3 += exportVolume;
        data_.budget_.remainingSuspendedVolumeMeters3 =
            suspendedSedimentVolume_;
        data_.budget_.balanceErrorMeters3 = std::fabs(
            data_.budget_.erodedVolumeMeters3 +
            data_.budget_.importedSedimentVolumeMeters3 -
            data_.budget_.depositedVolumeMeters3 -
            data_.budget_.exportedVolumeMeters3 -
            data_.budget_.remainingSuspendedVolumeMeters3);
        recomputeFlowDirectionsFromTerrain();
        data_.currentTimeYears_ = static_cast<double>(stepNumber) * stepYears_;
        data_.stepsCompleted_ = stepNumber;
        data_.valid_ = true;
        updateHistoryEntry(stepNumber, data_.currentTimeYears_, season);
        return true;
    }
};

struct HydrologyEvolutionSimulator::Impl : HydrologyEvolutionSimulatorImpl {
    Impl() = default;
};

HydrologyEvolutionSimulator::HydrologyEvolutionSimulator()
    : impl_(std::make_unique<Impl>()) {}
HydrologyEvolutionSimulator::~HydrologyEvolutionSimulator() = default;
HydrologyEvolutionSimulator::HydrologyEvolutionSimulator(
    HydrologyEvolutionSimulator&&) noexcept = default;
HydrologyEvolutionSimulator& HydrologyEvolutionSimulator::operator=(
    HydrologyEvolutionSimulator&&) noexcept = default;

bool HydrologyEvolutionSimulator::initialize(
    const HydrologyEvolutionConfig& config,
    std::shared_ptr<const HeightFunction> initialTerrain,
    const BoundingBox& bounds,
    const HydrologyEvolutionInput& inputs) {
    if (!impl_) impl_ = std::make_unique<Impl>();
    return impl_->initialize(config, std::move(initialTerrain), bounds, inputs);
}

bool HydrologyEvolutionSimulator::initialized() const {
    return impl_ && impl_->initialized_;
}

bool HydrologyEvolutionSimulator::step() {
    if (!impl_ || !impl_->initialized_) return false;
    if (impl_->data_.stepsCompleted_ >= impl_->totalSteps_) return false;
    const int nextStep = impl_->data_.stepsCompleted_ + 1;
    const bool ok = impl_->runStepImpl(nextStep);
    if (!ok) {
        impl_->lastError_ =
            impl_->lastError_.empty()
                ? "hydrological evolution step failed"
                : impl_->lastError_;
    }
    return ok;
}

bool HydrologyEvolutionSimulator::simulate(
    const std::atomic<bool>* cancel,
    const std::function<void(const HydrologyEvolutionProgress&)>& progress) {
    if (!impl_ || !impl_->initialized_) return false;
    if (impl_->paused_) {
        if (progress) {
            HydrologyEvolutionProgress p;
            p.valid = true;
            p.paused = true;
            p.step = impl_->data_.stepsCompleted_;
            p.totalSteps = impl_->totalSteps_;
            p.timeYears = impl_->data_.currentTimeYears_;
            p.progress = impl_->totalSteps_ > 0
                ? static_cast<float>(impl_->data_.stepsCompleted_) /
                      static_cast<float>(impl_->totalSteps_)
                : 1.0f;
            p.message = "Paused";
            progress(p);
        }
        return false;
    }
    impl_->cancelled_ = false;
    impl_->lastError_.clear();
    const auto startClock = Clock::now();
    auto emit = [&](bool running, const char* process,
                    const std::string& message) {
        if (!progress) return;
        HydrologyEvolutionProgress p;
        p.valid = true;
        p.running = running;
        p.paused = impl_->paused_;
        p.cancelled = impl_->cancelled_;
        p.failed = !impl_->lastError_.empty();
        p.step = impl_->data_.stepsCompleted_;
        p.totalSteps = impl_->totalSteps_;
        p.timeYears = impl_->data_.currentTimeYears_;
        p.progress = impl_->totalSteps_ > 0
            ? clamp01(static_cast<float>(impl_->data_.stepsCompleted_) /
                      static_cast<float>(impl_->totalSteps_))
            : 1.0f;
        p.process = process ? process : "";
        p.message = message;
        progress(p);
    };
    emit(true, "initialize", "Starting hydrological landscape evolution");
    while (impl_->data_.stepsCompleted_ < impl_->totalSteps_) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            impl_->cancelled_ = true;
            impl_->lastError_ = "hydrological evolution cancelled";
            break;
        }
        if (impl_->paused_) break;
        const int next = impl_->data_.stepsCompleted_ + 1;
        emit(true, "step", "Advancing dynamic hydrology step " +
                                std::to_string(next));
        if (!impl_->runStepImpl(next)) {
            impl_->lastError_ = impl_->lastError_.empty()
                ? "hydrological evolution step failed"
                : impl_->lastError_;
            emit(false, "failed", impl_->lastError_);
            return false;
        }
        emit(true, "step", "Completed dynamic hydrology step " +
                                std::to_string(next));
        if (impl_->paused_) break;
    }
    impl_->lastSimulationMs_ = msSince(startClock);
    if (impl_->data_.stepsCompleted_ >= impl_->totalSteps_) {
        emit(false, "complete", "Hydrological landscape evolution complete");
        return true;
    }
    emit(false, impl_->cancelled_ ? "cancelled" : "paused",
         impl_->cancelled_ ? "Cancelled" : "Paused");
    return false;
}

bool HydrologyEvolutionSimulator::simulateToStep(
    int stepIndex, const std::atomic<bool>* cancel,
    const std::function<void(const HydrologyEvolutionProgress&)>& progress) {
    if (!impl_ || !impl_->initialized_) return false;
    if (stepIndex < 0) stepIndex = 0;
    if (stepIndex > impl_->totalSteps_) stepIndex = impl_->totalSteps_;
    if (!reset()) return false;
    impl_->paused_ = false;
    impl_->cancelled_ = false;
    impl_->lastError_.clear();
    while (impl_->data_.stepsCompleted_ < stepIndex) {
        if (cancel && cancel->load(std::memory_order_acquire)) {
            impl_->cancelled_ = true;
            impl_->lastError_ = "hydrological evolution cancelled";
            if (progress) {
                HydrologyEvolutionProgress p;
                p.valid = true;
                p.cancelled = true;
                p.step = impl_->data_.stepsCompleted_;
                p.totalSteps = stepIndex;
                p.message = impl_->lastError_;
                progress(p);
            }
            return false;
        }
        const int next = impl_->data_.stepsCompleted_ + 1;
        if (!impl_->runStepImpl(next)) {
            if (progress) {
                HydrologyEvolutionProgress p;
                p.valid = true;
                p.failed = true;
                p.step = next;
                p.totalSteps = stepIndex;
                p.message = impl_->lastError_;
                progress(p);
            }
            return false;
        }
        if (progress) {
            HydrologyEvolutionProgress p;
            p.valid = true;
            p.running = next < stepIndex;
            p.step = next;
            p.totalSteps = stepIndex;
            p.timeYears = impl_->data_.currentTimeYears_;
            p.progress = clamp01(static_cast<float>(next) /
                                 static_cast<float>(std::max(stepIndex, 1)));
            p.process = "step";
            p.message = "Advanced to step " + std::to_string(next);
            progress(p);
        }
    }
    return true;
}

void HydrologyEvolutionSimulator::pause() {
    if (impl_) impl_->paused_ = true;
}
void HydrologyEvolutionSimulator::resume() {
    if (impl_) impl_->paused_ = false;
}
bool HydrologyEvolutionSimulator::paused() const {
    return impl_ && impl_->paused_;
}
bool HydrologyEvolutionSimulator::complete() const {
    return impl_ && impl_->initialized_ &&
           impl_->data_.stepsCompleted_ >= impl_->totalSteps_;
}
bool HydrologyEvolutionSimulator::cancelled() const {
    return impl_ && impl_->cancelled_;
}
int HydrologyEvolutionSimulator::currentStep() const {
    return impl_ ? impl_->data_.stepsCompleted_ : 0;
}
int HydrologyEvolutionSimulator::totalSteps() const {
    return impl_ ? impl_->totalSteps_ : 0;
}
double HydrologyEvolutionSimulator::effectiveTimeStepYears() const {
    return impl_ ? impl_->stepYears_ : 0.0;
}
const std::string& HydrologyEvolutionSimulator::lastError() const {
    static const std::string empty;
    return impl_ ? impl_->lastError_ : empty;
}

bool HydrologyEvolutionSimulator::reset() {
    if (!impl_ || !impl_->initialized_) return false;
    const int totalSteps = impl_->totalSteps_;
    impl_->data_ = impl_->initialState_;
    impl_->data_.stepsCompleted_ = 0;
    impl_->data_.currentTimeYears_ = 0.0;
    impl_->data_.totalSteps_ = totalSteps;
    impl_->suspendedSedimentVolume_ = impl_->initialSuspendedVolume_;
    impl_->paused_ = false;
    impl_->cancelled_ = false;
    impl_->lastError_.clear();
    impl_->checkpoints_.clear();
    impl_->lastSimulationMs_ = 0.0;
    return true;
}

bool HydrologyEvolutionSimulator::replay(
    const std::atomic<bool>* cancel,
    const std::function<void(const HydrologyEvolutionProgress&)>& progress) {
    if (!reset()) return false;
    return simulate(cancel, progress);
}

bool HydrologyEvolutionSimulator::createCheckpoint(const std::string& name) {
    if (!impl_ || !impl_->initialized_) return false;
    const std::string checkpointName = name.empty() ? "manual" : name;
    for (auto& entry : impl_->checkpoints_) {
        if (entry.first == checkpointName) {
            entry.second = impl_->data_;
            return true;
        }
    }
    if (impl_->checkpoints_.size() >= 16u) return false;
    impl_->checkpoints_.emplace_back(checkpointName, impl_->data_);
    return true;
}

bool HydrologyEvolutionSimulator::restoreCheckpoint(const std::string& name) {
    if (!impl_ || !impl_->initialized_) return false;
    for (const auto& entry : impl_->checkpoints_) {
        if (entry.first != name) continue;
        impl_->data_ = entry.second;
        impl_->suspendedSedimentVolume_ =
            impl_->data_.budget_.remainingSuspendedVolumeMeters3;
        std::uint32_t maxChannel = 100000u;
        for (const HydrologyRiverSegment& s : impl_->data_.channels_)
            maxChannel = std::max(maxChannel, s.id);
        impl_->nextChannelId_ = maxChannel + 1u;
        std::uint32_t maxLake = 500000u;
        for (const HydrologyLakeState& l : impl_->data_.lakes_)
            maxLake = std::max(maxLake, l.id);
        impl_->nextLakeId_ = maxLake + 1u;
        std::uint32_t maxWaterfall = 1u;
        for (const HydrologyWaterfall& w : impl_->data_.waterfalls_)
            maxWaterfall = std::max(maxWaterfall, w.id);
        impl_->nextWaterfallId_ = maxWaterfall + 1u;
        std::uint32_t maxDelta = 1u;
        for (const HydrologyDeltaLobe& d : impl_->data_.deltas_)
            maxDelta = std::max(maxDelta, d.id);
        impl_->nextDeltaId_ = maxDelta + 1u;
        impl_->paused_ = true;
        impl_->cancelled_ = false;
        impl_->lastError_.clear();
        return true;
    }
    return false;
}

bool HydrologyEvolutionSimulator::removeCheckpoint(const std::string& name) {
    if (!impl_) return false;
    for (std::size_t i = 0; i < impl_->checkpoints_.size(); ++i) {
        if (impl_->checkpoints_[i].first == name) {
            impl_->checkpoints_.erase(
                impl_->checkpoints_.begin() +
                static_cast<std::ptrdiff_t>(i));
            return true;
        }
    }
    return false;
}

std::vector<std::string> HydrologyEvolutionSimulator::checkpointNames() const {
    std::vector<std::string> names;
    if (!impl_) return names;
    for (const auto& entry : impl_->checkpoints_)
        names.push_back(entry.first);
    return names;
}

HydrologyEvolutionResult HydrologyEvolutionSimulator::result() const {
    HydrologyEvolutionResult out;
    if (!impl_ || !impl_->initialized_) {
        out.error = "hydrological evolution not initialized";
        return out;
    }
    out.valid = impl_->data_.valid_;
    out.field = std::make_shared<const HydrologyEvolutionField>(impl_->data_);
    out.completedSteps =
        static_cast<std::size_t>(impl_->data_.stepsCompleted_);
    out.simulationMs = impl_->lastSimulationMs_;
    out.error = impl_->lastError_;
    return out;
}
