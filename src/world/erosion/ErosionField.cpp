#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionResistanceProvider.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numeric>
#include <utility>

#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologyFlowDirection.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
inline float mixValue(float a, float b, float t) { return a + (b - a) * t; }
inline float smoothstep(float e0, float e1, float x) {
    if (!(e1 > e0 + 1.0e-8f)) return x >= e1 ? 1.0f : 0.0f;
    const float t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0f - 2.0f * t);
}

float formationResistance(GeologicalFormationClass formation) {
    switch (formation) {
        case GeologicalFormationClass::MountainRange: return 0.90f;
        case GeologicalFormationClass::RidgeBelt: return 0.85f;
        case GeologicalFormationClass::Escarpment: return 0.75f;
        case GeologicalFormationClass::StrataBench: return 0.60f;
        case GeologicalFormationClass::Lowland: return 0.35f;
        case GeologicalFormationClass::Basin: return 0.20f;
        case GeologicalFormationClass::Valley: return 0.32f;
        case GeologicalFormationClass::Unknown:
        case GeologicalFormationClass::Count:
        default: return 0.50f;
    }
}

float soilErodibility(SoilClass soil) {
    switch (soil) {
        case SoilClass::Bedrock: return 0.18f;
        case SoilClass::ThinSoil: return 0.45f;
        case SoilClass::Sandy: return 0.85f;
        case SoilClass::Gravelly: return 0.70f;
        case SoilClass::Alluvial: return 0.95f;
        case SoilClass::Loam: return 0.75f;
        case SoilClass::Count:
        default: return 0.50f;
    }
}

} // namespace

ErosionField::ErosionField() { config_.sanitize(); }

ErosionField::ErosionField(std::shared_ptr<const HeightFunction> terrain,
                           const EnvironmentalField* environmentField,
                           const HydrologyField* hydrologyField,
                           const BoundingBox& bounds, float waterLevelMeters,
                           const ErosionConfig& config,
                           const ErosionResistanceProvider* resistanceProvider)
    : config_(config), bounds_(bounds) {
    config_.sanitize();
    waterLevel_ =
        std::isfinite(waterLevelMeters) ? waterLevelMeters : 0.0f;
    build(std::move(terrain), environmentField, hydrologyField,
          resistanceProvider);
}

void ErosionField::build(std::shared_ptr<const HeightFunction> terrain,
                         const EnvironmentalField* environmentField,
                         const HydrologyField* hydrologyField,
                         const ErosionResistanceProvider* resistanceProvider) {
    valid_ = false;
    if (!terrain || !hydrologyField || !hydrologyField->valid()) return;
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
    const float cellArea = step_ * step_;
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

    originalHeights_.assign(n, waterLevel_);
    finalHeights_.assign(n, waterLevel_);
    initialSlope_.assign(n, 0.0f);
    finalSlope_.assign(n, 0.0f);
    erosionDepth_.assign(n, 0.0f);
    depositionHeight_.assign(n, 0.0f);
    hydraulicErosion_.assign(n, 0.0f);
    thermalErosion_.assign(n, 0.0f);
    thermalDeposition_.assign(n, 0.0f);
    weathering_.assign(n, 0.0f);
    riverIncision_.assign(n, 0.0f);
    alluvialDeposit_.assign(n, 0.0f);
    sedimentTransport_.assign(n, 0.0f);
    sedimentDeposited_.assign(n, 0.0f);
    geologicalResistance_.assign(n, 0.5f);
    rockExposure_.assign(n, 0.0f);
    soilDepth_.assign(n, 0.0f);
    soilErodibility_.assign(n, 0.5f);
    channelInfluence_.assign(n, 0.0f);
    hydrologicalInfluence_.assign(n, 0.0f);
    accumulation_.assign(n, 0.0f);
    relativeFlow_.assign(n, 0.0f);
    channelPotential_.assign(n, 0.0f);
    runoff_.assign(n, 0.0f);
    erosionPotential_.assign(n, 0.0f);
    flowDirection_.assign(n, 8u);
    layerId_.assign(n, 0u);
    channelMember_.assign(n, 0u);
    lake_.assign(n, 0u);
    ocean_.assign(n, 0u);
    wetland_.assign(n, 0u);
    exposedBedrock_.assign(n, 0u);
    depositionZone_.assign(n, 0u);
    activeRegion_.assign(n, 1u);

    const EnvironmentProperty envMask =
        EnvironmentProperty::Slope | EnvironmentProperty::Curvature |
        EnvironmentProperty::RidgeValley |
        EnvironmentProperty::GeologicalClass |
        EnvironmentProperty::RockExposure |
        EnvironmentProperty::RockHardness | EnvironmentProperty::SoilClass |
        EnvironmentProperty::SoilDepth | EnvironmentProperty::Moisture |
        EnvironmentProperty::FormationClass |
        EnvironmentProperty::FormationStructure |
        EnvironmentProperty::GeologicalLayer |
        EnvironmentProperty::GeologicalOrientation;
    const bool envUsable = environmentField && environmentField->valid();
    const float maxSoilDepth = envUsable
        ? std::max(environmentField->config().maxSoilDepthMeters, 0.1f)
        : 2.5f;

    float maxAccum = 0.0f;
    for (int row = 0; row < rows_; ++row) {
        const float z = cellZ(row);
        for (int col = 0; col < cols_; ++col) {
            const float x = cellX(col);
            const std::size_t i = indexOf(col, row);
            float h = terrain->getHeightAt(x, z);
            if (!std::isfinite(h)) h = waterLevel_;
            originalHeights_[i] = h;
            finalHeights_[i] = h;
            EnvironmentFieldSample es;
            const bool haveEnv = envUsable &&
                environmentField->sample(x, z, envMask, es);
            float hardness = 0.5f;
            float formationRes = 0.5f;
            float rockExposure = 0.0f;
            float soilDepth = 0.0f;
            float erodibility = 0.5f;
            std::uint8_t layer = 0u;
            if (haveEnv) {
                hardness = std::isfinite(es.rockHardness)
                               ? clamp01(es.rockHardness)
                               : 0.5f;
                formationRes = formationResistance(
                    es.geologicalFormation.formation);
                rockExposure = std::isfinite(es.rockExposure)
                                   ? clamp01(es.rockExposure)
                                   : 0.0f;
                soilDepth = std::isfinite(es.soilDepthMeters)
                                ? std::max(0.0f, es.soilDepthMeters)
                                : 0.0f;
                erodibility = soilErodibility(es.soilClass);
                layer = es.geologicalFormation.geologicalLayerId;
            }
            rockExposure_[i] = rockExposure;
            soilDepth_[i] = soilDepth;
            soilErodibility_[i] = erodibility;
            const float soilCoverage = clamp01(soilDepth / maxSoilDepth);
            float resistance = std::clamp(
                0.22f + 0.52f * hardness + 0.26f * formationRes +
                    0.10f * rockExposure - 0.12f * soilCoverage,
                0.05f, 1.0f);
            if (resistanceProvider != nullptr) {
                resistance = clamp01(
                    resistance * std::clamp(
                        resistanceProvider->geologicalResistanceMultiplier(
                            x, z),
                        0.20f, 2.5f));
            }
            geologicalResistance_[i] = resistance;
            layerId_[i] = layer;
            exposedBedrock_[i] =
                (rockExposure > 0.5f || soilDepth < 0.15f) ? 1u : 0u;

            HydrologySample hs;
            if (hydrologyField->sample(x, z, hs) && hs.valid) {
                accumulation_[i] = std::max(0.0f, hs.flowAccumulation);
                maxAccum = std::max(maxAccum, accumulation_[i]);
                relativeFlow_[i] = clamp01(hs.relativeFlowStrength);
                channelPotential_[i] =
                    clamp01(hs.channelInitiationPotential);
                runoff_[i] = clamp01(hs.runoffPotential);
                erosionPotential_[i] = clamp01(hs.erosionPotential);
                flowDirection_[i] =
                    static_cast<std::uint8_t>(hs.flowDirection);
                channelMember_[i] = hs.channelMember ? 1u : 0u;
                lake_[i] = hs.lake ? 1u : 0u;
                ocean_[i] = hs.ocean ? 1u : 0u;
                wetland_[i] = hs.wetland ? 1u : 0u;
                channelInfluence_[i] = clamp01(
                    (hs.channelMember ? 1.0f : 0.0f) * 0.65f +
                    0.35f * clamp01(hs.channelInitiationPotential));
                hydrologicalInfluence_[i] = clamp01(
                    0.45f * clamp01(hs.relativeFlowStrength) +
                    0.25f * clamp01(hs.flowAccumulation /
                                    std::max(maxAccum, 1.0f)) +
                    0.30f * clamp01(hs.erosionPotential));
            }
            if (config_.regionBoundsEnabled) {
                activeRegion_[i] =
                    (x >= config_.regionMinX && x <= config_.regionMaxX &&
                     z >= config_.regionMinZ && z <= config_.regionMaxZ)
                        ? 1u : 0u;
            }
        }
    }
    const float logMaxAccum = std::log1p(std::max(maxAccum, 1.0f));
    for (std::size_t i = 0; i < n; ++i) {
        float slope = 0.0f;
        const int col = static_cast<int>(i % static_cast<std::size_t>(cols_));
        const int row = static_cast<int>(i / static_cast<std::size_t>(cols_));
        const int cl = std::max(0, col - 1);
        const int cr = std::min(cols_ - 1, col + 1);
        const int ru = std::max(0, row - 1);
        const int rd = std::min(rows_ - 1, row + 1);
        const float dxDist = static_cast<float>(cr - cl) * step_;
        const float dzDist = static_cast<float>(rd - ru) * step_;
        const float dhdx =
            (originalHeights_[indexOf(cr, row)] -
             originalHeights_[indexOf(cl, row)]) / std::max(dxDist, 1.0e-4f);
        const float dhdz =
            (originalHeights_[indexOf(col, rd)] -
             originalHeights_[indexOf(col, ru)]) / std::max(dzDist, 1.0e-4f);
        slope = std::sqrt(dhdx * dhdx + dhdz * dhdz);
        initialSlope_[i] = slope;
    }

    // Deterministic upstream->downstream processing order for sediment routing.
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(),
                     [&](std::size_t a, std::size_t b) {
                         if (accumulation_[a] != accumulation_[b])
                             return accumulation_[a] < accumulation_[b];
                         return a < b;
                     });

    std::vector<float> hydraulicIter(n, 0.0f);
    std::vector<float> weatherIter(n, 0.0f);
    std::vector<float> supply(n, 0.0f);
    std::vector<float> thermalDelta(n, 0.0f);
    std::vector<float> currentSlope(n, 0.0f);
    std::vector<float> resistanceSusceptibility(n, 1.0f);
    for (std::size_t i = 0; i < n; ++i) {
        const float resistanceInfluence = clamp01(config_.geologicalResistance);
        const float resistant = clamp01(geologicalResistance_[i]);
        const float base = std::clamp(
            1.0f - resistanceInfluence * (resistant - 0.15f) * 0.95f,
            0.08f, 1.0f);
        float susceptibility = clamp01(
            base * (0.55f + 0.45f * soilErodibility_[i]));
        if (resistanceProvider != nullptr) {
            const int col = static_cast<int>(
                i % static_cast<std::size_t>(cols_));
            const int row = static_cast<int>(
                i / static_cast<std::size_t>(cols_));
            const float x = cellX(col);
            const float z = cellZ(row);
            susceptibility = clamp01(
                susceptibility * std::clamp(
                    resistanceProvider->erosionRateScale(x, z), 0.20f, 2.5f));
        }
        resistanceSusceptibility[i] = susceptibility;
    }

    auto directionStep = [&](std::uint8_t dir, int col, int row,
                             int& outCol, int& outRow) -> bool {
        const glm::ivec2 offset = hydrologyFlowDirectionOffset(
            static_cast<HydrologyFlowDirection>(dir));
        if (offset.x == 0 && offset.y == 0) return false;
        outCol = col + offset.x;
        outRow = row + offset.y;
        return outCol >= 0 && outRow >= 0 && outCol < cols_ &&
               outRow < rows_;
    };

    auto computeSlope = [&](const std::vector<float>& heights,
                            std::vector<float>& outSlope) {
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const int cl = std::max(0, col - 1);
                const int cr = std::min(cols_ - 1, col + 1);
                const int ru = std::max(0, row - 1);
                const int rd = std::min(rows_ - 1, row + 1);
                const float dxDist = static_cast<float>(cr - cl) * step_;
                const float dzDist = static_cast<float>(rd - ru) * step_;
                const float dhdx =
                    (heights[indexOf(cr, row)] -
                     heights[indexOf(cl, row)]) /
                    std::max(dxDist, 1.0e-4f);
                const float dhdz =
                    (heights[indexOf(col, rd)] -
                     heights[indexOf(col, ru)]) /
                    std::max(dzDist, 1.0e-4f);
                outSlope[indexOf(col, row)] =
                    std::sqrt(dhdx * dhdx + dhdz * dhdz);
            }
        }
    };
    computeSlope(finalHeights_, currentSlope);

    const float minHeight = mn.y + std::min(1.0f, 0.25f * (mx.y - mn.y));
    const float maxHeight = mx.y - std::min(1.0f, 0.25f * (mx.y - mn.y));
    const float resistanceInfluence = clamp01(config_.geologicalResistance);

    auto applyThermalPass = [&](int stride, float weightScale) {
        if (stride < 1 || !(weightScale > 0.0f)) return;
        std::fill(thermalDelta.begin(), thermalDelta.end(), 0.0f);
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                if (!activeRegion_[i] || ocean_[i]) continue;
                float h = finalHeights_[i];
                float lowerSlopes[8];
                int lowerCols[8];
                int lowerRows[8];
                int count = 0;
                const int dx[8] = {1, 1, 0, -1, -1, -1, 0, 1};
                const int dz[8] = {0, 1, 1, 1, 0, -1, -1, -1};
                float threshold = config_.slopeStabilityThreshold *
                    (1.0f + 0.35f * resistanceInfluence *
                                    geologicalResistance_[i]);
                float maxSlope = 0.0f;
                float minLower = h;
                for (int k = 0; k < 8; ++k) {
                    const int nc = col + dx[k] * stride;
                    const int nr = row + dz[k] * stride;
                    if (nc < 0 || nr < 0 || nc >= cols_ || nr >= rows_)
                        continue;
                    const std::size_t ni = indexOf(nc, nr);
                    if (!activeRegion_[ni] || ocean_[ni]) continue;
                    const float drop = h - finalHeights_[ni];
                    if (!(drop > 0.0f)) continue;
                    const float dist =
                        (dx[k] != 0 && dz[k] != 0)
                            ? step_ * static_cast<float>(stride) *
                                  1.41421356237f
                            : step_ * static_cast<float>(stride);
                    const float slopeValue = drop / dist;
                    if (!(slopeValue > threshold)) continue;
                    lowerSlopes[count] = slopeValue;
                    lowerCols[count] = nc;
                    lowerRows[count] = nr;
                    maxSlope = std::max(maxSlope, slopeValue);
                    minLower = std::min(minLower, finalHeights_[ni]);
                    ++count;
                }
                if (count == 0) continue;
                const float excess =
                    (maxSlope - threshold) / std::max(threshold, 0.05f);
                const float remaining = std::max(
                    0.0f, config_.maxErosionDepthMeters - erosionDepth_[i]);
                float transfer = std::min(
                    remaining,
                    0.18f * static_cast<float>(stride) * excess *
                        config_.thermalStrength * config_.simulationScale *
                        config_.erosionIntensity * weightScale *
                        (1.0f - 0.35f * resistanceInfluence *
                                      geologicalResistance_[i]));
                transfer = std::min(
                    transfer, 0.25f * std::max(0.0f, h - minLower));
                if (!(transfer > 1.0e-5f)) continue;
                float slopeSum = 0.0f;
                for (int k = 0; k < count; ++k) slopeSum += lowerSlopes[k];
                if (!(slopeSum > 0.0f)) continue;
                thermalDelta[i] -= transfer;
                thermalErosion_[i] += transfer;
                erosionDepth_[i] += transfer;
                for (int k = 0; k < count; ++k) {
                    const std::size_t ni = indexOf(lowerCols[k], lowerRows[k]);
                    const float share = transfer *
                        (lowerSlopes[k] / slopeSum);
                    thermalDelta[ni] += share;
                    thermalDeposition_[ni] += share;
                    depositionHeight_[ni] += share;
                    depositionZone_[ni] = 1u;
                }
            }
        }
        for (std::size_t i = 0; i < n; ++i) {
            if (!activeRegion_[i] || ocean_[i]) continue;
            if (thermalDelta[i] == 0.0f) continue;
            finalHeights_[i] = std::clamp(finalHeights_[i] + thermalDelta[i],
                                          minHeight, maxHeight);
        }
    };

    const auto simStart = std::chrono::steady_clock::now();
    for (int iteration = 0; iteration < config_.iterations; ++iteration) {
        // 1. Thermal weathering / talus redistribution (fine + optional coarse).
        if (config_.thermalErosion && config_.thermalStrength > 0.0f) {
            if (config_.multiScale) {
                applyThermalPass(2, 0.35f);
            }
            applyThermalPass(1, 1.0f);
        }
        computeSlope(finalHeights_, currentSlope);

        // 2. Hydraulic detachment + geological weathering.
        for (int row = 0; row < rows_; ++row) {
            for (int col = 0; col < cols_; ++col) {
                const std::size_t i = indexOf(col, row);
                hydraulicIter[i] = 0.0f;
                weatherIter[i] = 0.0f;
                if (!activeRegion_[i] || ocean_[i]) continue;
                const float remaining = std::max(
                    0.0f, config_.maxErosionDepthMeters - erosionDepth_[i]);
                if (remaining <= 0.0f) continue;
                const float susceptibility = resistanceSusceptibility[i];
                float hydraulicAmount = 0.0f;
                if (config_.hydraulicErosion &&
                    config_.hydraulicStrength > 0.0f) {
                    const float slope = currentSlope[i];
                    const float slopeTerm =
                        std::clamp(slope / 0.35f, 0.15f, 1.6f);
                    const float streamPower = clamp01(
                        0.60f * relativeFlow_[i] +
                        0.40f * (logMaxAccum > 0.0f
                                     ? std::log1p(accumulation_[i]) /
                                           logMaxAccum
                                     : 0.0f));
                    const float channelTerm = channelMember_[i]
                        ? 1.0f
                        : (0.12f + 0.35f * channelPotential_[i]);
                    hydraulicAmount =
                        0.18f * config_.simulationScale *
                        config_.erosionIntensity * config_.hydraulicStrength *
                        susceptibility * streamPower * channelTerm *
                        slopeTerm * (0.40f + 0.60f * runoff_[i]) *
                        (0.50f + 0.50f * erosionPotential_[i]) *
                        (lake_[i] ? 0.15f : 1.0f);
                    if (channelMember_[i]) {
                        int dc = 0, dr = 0;
                        if (directionStep(flowDirection_[i], col, row, dc,
                                          dr)) {
                            const std::size_t di = indexOf(dc, dr);
                            if (!ocean_[di]) {
                                const float maxAllowed = std::max(
                                    0.0f, finalHeights_[i] -
                                              finalHeights_[di] - 0.01f);
                                hydraulicAmount =
                                    std::min(hydraulicAmount, maxAllowed);
                            }
                        }
                    }
                    hydraulicAmount = std::min(hydraulicAmount, remaining);
                }
                float weatherAmount = 0.0f;
                if (config_.geologicalWeathering &&
                    config_.weatheringStrength > 0.0f) {
                    const float slopeTerm = std::clamp(
                        currentSlope[i] / 0.5f, 0.25f, 1.5f);
                    weatherAmount =
                        0.018f * config_.simulationScale *
                        config_.erosionIntensity *
                        config_.weatheringStrength *
                        (0.35f + 0.65f * rockExposure_[i]) *
                        (1.0f - 0.55f * resistanceInfluence *
                                       geologicalResistance_[i]) *
                        (0.60f + 0.40f * slopeTerm) *
                        (1.0f - 0.30f * clamp01(soilDepth_[i] /
                                                maxSoilDepth)) *
                        (lake_[i] ? 0.35f : 1.0f);
                    weatherAmount = std::min(
                        weatherAmount, std::max(0.0f, remaining -
                                                       hydraulicAmount));
                }
                hydraulicIter[i] = hydraulicAmount;
                weatherIter[i] = weatherAmount;
                hydraulicErosion_[i] += hydraulicAmount;
                weathering_[i] += weatherAmount;
                erosionDepth_[i] += hydraulicAmount + weatherAmount;
                if (channelMember_[i]) riverIncision_[i] += hydraulicAmount;
                supply[i] = hydraulicAmount + weatherAmount;
            }
        }
        for (std::size_t i = 0; i < n; ++i) {
            const float removed = hydraulicIter[i] + weatherIter[i];
            if (!(removed > 0.0f)) continue;
            finalHeights_[i] =
                std::max(minHeight, finalHeights_[i] - removed);
        }

        // 3. Sediment transport, deposition and export routing.
        computeSlope(finalHeights_, currentSlope);
        for (std::size_t index : order) {
            if (!activeRegion_[index]) {
                supply[index] = 0.0f;
                continue;
            }
            float available = supply[index];
            supply[index] = 0.0f;
            if (ocean_[index]) {
                exportedVolume_ +=
                    static_cast<double>(available) * cellArea;
                continue;
            }
            if (!(available > 1.0e-6f) && !channelMember_[index]) continue;
            const float slope = currentSlope[index];
            const float capacity =
                config_.sedimentTransportCapacity * 0.42f *
                (0.15f + 0.85f * relativeFlow_[index]) *
                (0.20f + 0.80f * std::clamp(slope / 0.5f, 0.0f, 1.5f)) *
                resistanceSusceptibility[index];
            float deposit = 0.0f;
            if (available > capacity) {
                const float excess = available - capacity;
                const float flatness =
                    1.0f - clamp01(slope / 0.60f);
                const float depositBoost =
                    0.45f + 0.90f * flatness +
                    (lake_[index] ? 0.50f : 0.0f) +
                    (wetland_[index] ? 0.30f : 0.0f);
                const float depositFraction =
                    clamp01(config_.depositionStrength * depositBoost);
                deposit = excess * depositFraction;
                const float depRemaining = std::max(
                    0.0f, config_.maxDepositionHeightMeters -
                              depositionHeight_[index]);
                deposit = std::min(deposit, depRemaining);
                deposit = std::min(deposit, available);
                if (deposit > 0.0f) {
                    available -= deposit;
                    alluvialDeposit_[index] += deposit;
                    sedimentDeposited_[index] += deposit;
                    depositionHeight_[index] += deposit;
                    depositionZone_[index] = 1u;
                    finalHeights_[index] = std::clamp(
                        finalHeights_[index] + deposit, minHeight,
                        maxHeight);
                }
            }
            const float transported = available;
            if (transported > 0.0f) {
                sedimentTransport_[index] =
                    std::max(sedimentTransport_[index], transported);
                int dc = 0, dr = 0;
                const int col = static_cast<int>(
                    index % static_cast<std::size_t>(cols_));
                const int row = static_cast<int>(
                    index / static_cast<std::size_t>(cols_));
                if (directionStep(flowDirection_[index], col, row, dc, dr)) {
                    const std::size_t di = indexOf(dc, dr);
                    if (activeRegion_[di] && !ocean_[di]) {
                        supply[di] += transported;
                    } else {
                        exportedVolume_ +=
                            static_cast<double>(transported) * cellArea;
                    }
                } else {
                    exportedVolume_ +=
                        static_cast<double>(transported) * cellArea;
                }
            }
        }
        iterationsCompleted_ = iteration + 1;
    }
    simulationMs_ =
        std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - simStart)
            .count();

    // Final slope, mass accounting and change bounds.
    std::vector<float> slopeTmp(n, 0.0f);
    computeSlope(finalHeights_, slopeTmp);
    double sumOriginal = 0.0;
    double sumFinal = 0.0;
    double sumErosion = 0.0;
    double sumDeposition = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        sumOriginal += originalHeights_[i];
        sumFinal += finalHeights_[i];
        finalSlope_[i] = slopeTmp[i];
        sumErosion += erosionDepth_[i];
        sumDeposition += depositionHeight_[i];
        const float delta = finalHeights_[i] - originalHeights_[i];
        if (std::fabs(delta) > 1.0e-5f) {
            ++changedCells_;
            const int col =
                static_cast<int>(i % static_cast<std::size_t>(cols_));
            const int row =
                static_cast<int>(i / static_cast<std::size_t>(cols_));
            const glm::vec2 p(cellX(col), cellZ(row));
            if (!hasChangedBounds_) {
                changedMin_ = p;
                changedMax_ = p;
                hasChangedBounds_ = true;
            } else {
                changedMin_ = glm::min(changedMin_, p);
                changedMax_ = glm::max(changedMax_, p);
            }
        }
    }
    totalErodedVolume_ = sumErosion * static_cast<double>(cellArea);
    totalDepositedVolume_ = sumDeposition * static_cast<double>(cellArea);
    heightMassError_ =
        std::fabs((sumFinal - sumOriginal) -
                  (-sumErosion + sumDeposition));
    sedimentError_ =
        totalErodedVolume_ > 1.0e-9
            ? std::fabs(totalErodedVolume_ - totalDepositedVolume_ -
                        exportedVolume_) /
                   totalErodedVolume_
            : 0.0;
    valid_ = true;
}

bool ErosionField::sample(float x, float z, ErosionSample& out) const {
    out = ErosionSample{};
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
    auto bilinear = [&](const std::vector<float>& f) -> float {
        const float f00 = f[idx(c0, r0)];
        const float f10 = f[idx(c0 + 1, r0)];
        const float f01 = f[idx(c0, r0 + 1)];
        const float f11 = f[idx(c0 + 1, r0 + 1)];
        return mixValue(mixValue(f00, f10, tx), mixValue(f01, f11, tx), tz);
    };
    const int nearestCol = std::clamp(static_cast<int>(std::lround(gx)), 0,
                                      cols_ - 1);
    const int nearestRow = std::clamp(static_cast<int>(std::lround(gz)), 0,
                                      rows_ - 1);
    const std::size_t ni = idx(nearestCol, nearestRow);
    out.valid = true;
    out.initialHeightMeters = bilinear(originalHeights_);
    out.finalHeightMeters = bilinear(finalHeights_);
    out.deltaHeightMeters = bilinear(finalHeights_) - out.initialHeightMeters;
    out.erosionDepthMeters = bilinear(erosionDepth_);
    out.depositionHeightMeters = bilinear(depositionHeight_);
    out.netHeightChangeMeters =
        out.finalHeightMeters - out.initialHeightMeters;
    out.hydraulicErosionMeters = bilinear(hydraulicErosion_);
    out.thermalErosionMeters = bilinear(thermalErosion_);
    out.thermalDepositionMeters = bilinear(thermalDeposition_);
    out.weatheringMeters = bilinear(weathering_);
    out.riverIncisionMeters = bilinear(riverIncision_);
    out.alluvialDepositMeters = bilinear(alluvialDeposit_);
    out.sedimentTransportPotential = bilinear(sedimentTransport_);
    out.sedimentDeposited = bilinear(sedimentDeposited_);
    out.geologicalResistance = bilinear(geologicalResistance_);
    out.rockExposure = bilinear(rockExposure_);
    out.soilDepthMeters = bilinear(soilDepth_);
    out.slope = bilinear(finalSlope_);
    out.initialSlope = bilinear(initialSlope_);
    out.channelInfluence = bilinear(channelInfluence_);
    out.hydrologicalInfluence = bilinear(hydrologicalInfluence_);
    out.geologicalLayerId = layerId_[ni];
    out.exposedBedrock = exposedBedrock_[ni];
    out.channelMember = channelMember_[ni] != 0u;
    out.depositionZone = depositionZone_[ni] != 0u;
    return true;
}

bool ErosionField::sampleCell(std::size_t cellIndex,
                              ErosionSample& out) const {
    out = ErosionSample{};
    if (!valid_ || cols_ < 2 || rows_ < 2 ||
        cellIndex >= cellCount()) {
        return false;
    }
    out.valid = true;
    out.initialHeightMeters = originalHeights_[cellIndex];
    out.finalHeightMeters = finalHeights_[cellIndex];
    out.deltaHeightMeters =
        finalHeights_[cellIndex] - originalHeights_[cellIndex];
    out.erosionDepthMeters = erosionDepth_[cellIndex];
    out.depositionHeightMeters = depositionHeight_[cellIndex];
    out.netHeightChangeMeters = out.deltaHeightMeters;
    out.hydraulicErosionMeters = hydraulicErosion_[cellIndex];
    out.thermalErosionMeters = thermalErosion_[cellIndex];
    out.thermalDepositionMeters = thermalDeposition_[cellIndex];
    out.weatheringMeters = weathering_[cellIndex];
    out.riverIncisionMeters = riverIncision_[cellIndex];
    out.alluvialDepositMeters = alluvialDeposit_[cellIndex];
    out.sedimentTransportPotential = sedimentTransport_[cellIndex];
    out.sedimentDeposited = sedimentDeposited_[cellIndex];
    out.geologicalResistance = geologicalResistance_[cellIndex];
    out.rockExposure = rockExposure_[cellIndex];
    out.soilDepthMeters = soilDepth_[cellIndex];
    out.slope = finalSlope_[cellIndex];
    out.initialSlope = initialSlope_[cellIndex];
    out.channelInfluence = channelInfluence_[cellIndex];
    out.hydrologicalInfluence = hydrologicalInfluence_[cellIndex];
    out.geologicalLayerId = layerId_[cellIndex];
    out.exposedBedrock = exposedBedrock_[cellIndex];
    out.channelMember = channelMember_[cellIndex] != 0u;
    out.depositionZone = depositionZone_[cellIndex] != 0u;
    return true;
}

float ErosionField::originalHeightAt(float x, float z) const {
    ErosionSample s;
    return sample(x, z, s) ? s.initialHeightMeters : 0.0f;
}

float ErosionField::erodedHeightAt(float x, float z) const {
    ErosionSample s;
    return sample(x, z, s) ? s.finalHeightMeters : 0.0f;
}

float ErosionField::heightDeltaAt(float x, float z) const {
    ErosionSample s;
    return sample(x, z, s) ? s.deltaHeightMeters : 0.0f;
}

bool ErosionField::changedBounds(glm::vec2& minXZ, glm::vec2& maxXZ) const {
    if (!valid_ || !hasChangedBounds_) return false;
    minXZ = changedMin_;
    maxXZ = changedMax_;
    return true;
}

std::size_t ErosionField::memoryBytes() const {
    auto bytes = [](const std::vector<float>& v) {
        return v.capacity() * sizeof(float);
    };
    auto bytes8 = [](const std::vector<std::uint8_t>& v) {
        return v.capacity() * sizeof(std::uint8_t);
    };
    std::size_t total = sizeof(*this);
    total += bytes(originalHeights_) + bytes(finalHeights_) +
             bytes(initialSlope_) + bytes(finalSlope_) +
             bytes(erosionDepth_) + bytes(depositionHeight_) +
             bytes(hydraulicErosion_) + bytes(thermalErosion_) +
             bytes(thermalDeposition_) + bytes(weathering_) +
             bytes(riverIncision_) + bytes(alluvialDeposit_) +
             bytes(sedimentTransport_) + bytes(sedimentDeposited_) +
             bytes(geologicalResistance_) + bytes(rockExposure_) +
             bytes(soilDepth_) + bytes(soilErodibility_) +
             bytes(channelInfluence_) + bytes(hydrologicalInfluence_) +
             bytes(accumulation_) + bytes(relativeFlow_) +
             bytes(channelPotential_) + bytes(runoff_) +
             bytes(erosionPotential_);
    total += bytes8(flowDirection_) + bytes8(layerId_) +
             bytes8(channelMember_) + bytes8(lake_) + bytes8(ocean_) +
             bytes8(wetland_) + bytes8(exposedBedrock_) +
             bytes8(depositionZone_) + bytes8(activeRegion_);
    return total;
}
