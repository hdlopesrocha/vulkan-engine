#include "src/world/environment/SurfaceFormationField.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateSample.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/environment/HydrologicalLandscapeProvider.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/erosion/ErosionField.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologyField.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

namespace {

float clamp01(float value) {
    if (!std::isfinite(value)) return 0.0f;
    return std::clamp(value, 0.0f, 1.0f);
}

float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}

float soilFertilityPrior(std::uint8_t soilClass) {
    switch (soilClass) {
        case 0: return 0.12f; // Bedrock
        case 1: return 0.35f; // ThinSoil
        case 2: return 0.38f; // Sandy
        case 3: return 0.32f; // Gravelly
        case 4: return 0.80f; // Alluvial
        case 5: return 0.92f; // Loam
        default: return 0.45f;
    }
}

} // namespace

SurfaceFormationField::SurfaceFormationField() { config_.sanitize(); }

SurfaceFormationField::SurfaceFormationField(
    std::shared_ptr<const EnvironmentalField> environment,
    std::shared_ptr<const HydrologyField> hydrology,
    std::shared_ptr<const ErosionField> erosion,
    std::shared_ptr<const ClimateField> climate, const BoundingBox& bounds,
    float waterLevelMeters, const SurfaceFormationConfig& config,
    const ErosionSampleProvider* erosionProvider,
    const HydrologicalLandscapeProvider* hydrologicalProvider)
    : config_(config), bounds_(bounds), waterLevel_(waterLevelMeters),
      environment_(std::move(environment)), hydrology_(std::move(hydrology)),
      erosion_(std::move(erosion)), erosionProvider_(erosionProvider),
      hydrologicalProvider_(hydrologicalProvider),
      climate_(std::move(climate)) {
    config_.sanitize();
    build();
}

void SurfaceFormationField::build() {
    valid_ = false;
    cells_.clear();
    exposedRock_.clear();
    soilDepth_.clear();
    soilFertility_.clear();
    moisture_.clear();
    wetness_.clear();
    organicMatter_.clear();
    alluvium_.clear();
    sand_.clear();
    gravel_.clear();
    clay_.clear();
    loam_.clear();
    forestSoilPotential_.clear();
    erosionDepth_.clear();
    depositionHeight_.clear();
    materialWeights_.clear();
    cols_ = 0;
    rows_ = 0;
    if (!environment_ || !environment_->valid()) return;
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
    const std::size_t n = static_cast<std::size_t>(cols_) *
                          static_cast<std::size_t>(rows_);
    cells_.assign(n, Cell{});
    exposedRock_.assign(n, 0.0f);
    soilDepth_.assign(n, 0.0f);
    soilFertility_.assign(n, 0.0f);
    moisture_.assign(n, 0.0f);
    wetness_.assign(n, 0.0f);
    organicMatter_.assign(n, 0.0f);
    alluvium_.assign(n, 0.0f);
    sand_.assign(n, 0.0f);
    gravel_.assign(n, 0.0f);
    clay_.assign(n, 0.0f);
    loam_.assign(n, 0.0f);
    forestSoilPotential_.assign(n, 0.0f);
    erosionDepth_.assign(n, 0.0f);
    depositionHeight_.assign(n, 0.0f);
    materialWeights_.assign(n * kSurfaceSubstrateCount, 0.0f);
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            computeCell(cellIndex(col, row), col, row);
        }
    }
    recomputeSummaries();
    valid_ = true;
}

void SurfaceFormationField::computeCell(std::size_t index, int col, int row) {
    const glm::vec3 mn = bounds_.getMin();
    const float x = mn.x + static_cast<float>(col) * step_;
    const float z = mn.z + static_cast<float>(row) * step_;
    EnvironmentFieldSample env;
    EnvironmentFieldSample sampleMask;
    (void)sampleMask;
    if (!environment_->sample(x, z, EnvironmentProperty::All, env)) {
        cells_[index] = Cell{};
        return;
    }
    HydrologySample hydro;
    const bool hasHydro = hydrology_ && hydrology_->valid() &&
                          hydrology_->sample(x, z, hydro);
    ErosionSample erosion;
    const bool hasErosion = erosionProvider_ != nullptr
                                ? erosionProvider_->sampleErosion(x, z, erosion)
                                : (erosion_ && erosion_->valid() &&
                                   erosion_->sample(x, z, erosion));
    ClimateSample climate;
    const bool hasClimate = climate_ && climate_->valid() &&
                            climate_->sample(x, z, climate);

    const float elevation = finiteOr(env.elevationMeters, waterLevel_);
    const float slope = clamp01(finiteOr(env.slope, 0.0f));
    const float envRock = clamp01(env.rockExposure);
    const float erosionRock = hasErosion ? clamp01(erosion.rockExposure) : 0.0f;
    const float erosionDepth =
        hasErosion ? std::max(0.0f, finiteOr(erosion.erosionDepthMeters, 0.0f))
                   : 0.0f;
    const float deposition =
        hasErosion ? std::max(0.0f, finiteOr(erosion.depositionHeightMeters,
                                             0.0f))
                   : 0.0f;
    float exposedRock = clamp01(
        (envRock * 0.72f + erosionRock * 0.28f) * config_.rockExposureStrength *
            config_.geologyInfluence +
        slope * 0.20f * config_.geologyInfluence +
        (hasErosion ? clamp01(erosion.exposedBedrock > 0 ? 0.35f : 0.0f) *
                          config_.erosionInfluence
                    : 0.0f) +
        clamp01(erosionDepth * 0.08f) * config_.erosionInfluence);

    float soilDepth = hasErosion
        ? 0.55f * std::max(0.0f, env.soilDepthMeters) +
              0.45f * std::max(0.0f, erosion.soilDepthMeters)
        : std::max(0.0f, env.soilDepthMeters);
    soilDepth = std::max(
        0.0f, soilDepth * config_.soilDepthScale *
                  (1.0f - 0.55f * clamp01(exposedRock)));
    const float fertilityClass = soilFertilityPrior(
        static_cast<std::uint8_t>(env.soilClass));
    float moisture = 0.55f * clamp01(env.moisture);
    if (hasHydro) {
        moisture += 0.20f * clamp01(hydro.hydrologyMoisture);
        moisture += 0.10f * clamp01(hydro.waterProximity);
        moisture += 0.10f * clamp01(hydro.wetlandSuitability);
    }
    if (hasClimate) {
        moisture += 0.15f * clamp01(climate.soilMoisture);
        moisture += 0.10f * clamp01(climate.moistureAvailability);
    }
    moisture = clamp01(moisture * (0.75f + 0.25f * config_.climateInfluence));
    float wetness = 0.35f * moisture;
    if (hasHydro) {
        wetness += 0.35f * clamp01(hydro.wetlandSuitability);
        wetness += 0.20f * clamp01(hydro.floodSusceptibility);
        wetness += 0.10f * clamp01(hydro.hydrologyMoisture);
    }
    wetness = clamp01(wetness * (0.6f + 0.4f * config_.hydrologyInfluence));

    float organic = clamp01(
        config_.organicMatterRate *
        (0.38f * wetness + 0.22f * moisture +
         0.20f * clamp01(soilDepth / 2.0f) +
         0.15f * (1.0f - slope) + 0.12f * clamp01(0.35f - exposedRock)));
    float alluvium = 0.0f;
    if (hasHydro) {
        alluvium += 0.30f * clamp01(hydro.floodSusceptibility);
        alluvium += 0.25f * clamp01(hydro.wetlandSuitability);
        alluvium += 0.30f * (hydro.channelMember || hydro.riverId != 0u
                                 ? 1.0f
                                 : 0.0f);
        alluvium += 0.20f * clamp01(hydro.waterProximity - 0.35f);
    }
    alluvium += hasErosion ? clamp01(erosion.alluvialDepositMeters * 0.06f) +
                                 (erosion.depositionZone ? 0.18f : 0.0f)
                           : 0.0f;
    alluvium = clamp01(alluvium * config_.alluvialDepositionStrength *
                       config_.hydrologyInfluence);
    float sand = 0.0f;
    if (static_cast<int>(env.geologicalClass) == 4) sand += 0.65f;
    if (static_cast<int>(env.soilClass) == 2) sand += 0.65f;
    sand += 0.25f * clamp01(1.0f - slope) *
            clamp01(1.0f - (elevation - waterLevel_) / 240.0f);
    sand = clamp01(sand * (0.65f + 0.35f * config_.geologyInfluence));
    float gravel = 0.0f;
    if (static_cast<int>(env.geologicalClass) == 5) gravel += 0.70f;
    if (static_cast<int>(env.soilClass) == 3) gravel += 0.70f;
    gravel += 0.30f * slope + 0.25f * erosionRock;
    gravel = clamp01(gravel * (0.65f + 0.35f * config_.geologyInfluence));

    float sandWeight = sand;
    float gravelWeight = gravel;
    float clayWeight = 0.0f;
    float loamWeight = 0.0f;
    float fertilityBoost = 0.0f;
    HydrologicalLandscapeSample landscape;
    const bool hasLandscape =
        hydrologicalProvider_ != nullptr &&
        hydrologicalProvider_->sampleHydrologicalLandscape(
            x, z, elevation, landscape) &&
        landscape.valid;
    if (hasLandscape) {
        const float alluvialCover = clamp01(
            (landscape.alluvialThicknessMeters +
             1.5f * landscape.sedimentDepositionMeters +
             2.0f * landscape.deltaThicknessMeters) /
            2.0f);
        alluvium = clamp01(std::max(
            alluvium,
            0.38f * landscape.floodExtent +
                0.28f * landscape.floodplainSoil +
                0.30f * alluvialCover +
                0.24f * landscape.pointBarDepositionMeters));
        sandWeight = clamp01(std::max(
            sand, 0.45f * landscape.sandFraction +
                      0.22f * alluvialCover +
                      0.15f * landscape.floodExtent));
        gravelWeight = clamp01(std::max(
            gravel, 0.40f * landscape.gravelFraction +
                        0.20f * landscape.pointBarDepositionMeters +
                        0.15f * landscape.channelProximity));
        clayWeight = clamp01(std::max(
            0.35f * loamWeight * (0.5f + 0.5f * moisture),
            0.42f * landscape.clayFraction +
                0.28f * landscape.wetlandSuitability));
        loamWeight = clamp01(
            0.42f * landscape.siltFraction +
            0.32f * landscape.floodplainSoil +
            0.22f * landscape.surfaceMoisture);
        organic = clamp01(std::max(
            organic,
            config_.organicMatterRate *
                (0.42f * landscape.wetlandSuitability +
                 0.28f * landscape.floodplainSoil +
                 0.18f * landscape.surfaceMoisture)));
        moisture = clamp01(std::max(
            moisture,
            0.55f * landscape.surfaceMoisture +
                0.25f * landscape.floodExtent +
                0.20f * landscape.saturatedSoil));
        wetness = clamp01(std::max(
            wetness,
            0.50f * landscape.wetlandSuitability +
                0.30f * landscape.floodExtent +
                0.20f * landscape.surfaceMoisture));
        soilDepth = std::max(
            soilDepth,
            std::min(2.5f, 0.20f +
                               0.60f * landscape.alluvialThicknessMeters +
                               0.40f * landscape.floodplainSoil));
        exposedRock = clamp01(exposedRock *
                              (1.0f - 0.55f * alluvialCover));
        fertilityBoost = landscape.soilFertilityBoost;
    }
    const float bedrock = clamp01(exposedRock * 0.75f +
                                  (soilDepth < 0.20f ? 0.25f : 0.0f));
    loamWeight = clamp01(std::max(
        loamWeight,
        0.52f * fertilityClass + 0.30f * clamp01(soilDepth / 2.0f) +
            0.18f * (1.0f - slope) - 0.45f * bedrock +
            0.22f * fertilityBoost));
    clayWeight = clamp01(std::max(
        clayWeight,
        0.35f * loamWeight * (0.5f + 0.5f * moisture) +
            0.18f * fertilityBoost));
    sand = sandWeight;
    gravel = gravelWeight;
    const float loam = loamWeight;
    const float clay = clayWeight;
    std::array<float, kSurfaceSubstrateCount> weights{
        bedrock, gravel, sand, alluvium, loam, organic};
    float sum = 0.0f;
    for (float w : weights) sum += std::max(0.0f, w);
    if (sum < 1.0e-5f) {
        weights.fill(0.0f);
        weights[0] = 1.0f;
        sum = 1.0f;
    }
    float maxWeight = -1.0f;
    std::size_t dominant = 0;
    for (std::size_t i = 0; i < kSurfaceSubstrateCount; ++i) {
        weights[i] = std::max(0.0f, weights[i]) / sum;
        if (weights[i] > maxWeight) {
            maxWeight = weights[i];
            dominant = i;
        }
    }
    const float forestPotential = clamp01(0.34f * loam + 0.24f * organic +
                                          0.20f * clamp01(soilDepth / 2.0f) +
                                          0.17f * moisture +
                                          0.13f * fertilityClass +
                                          0.14f * fertilityBoost -
                                          0.42f * bedrock -
                                          0.18f * slope);

    SurfaceFormationSample out;
    out.valid = true;
    out.elevationMeters = elevation;
    out.slope = slope;
    out.exposedRock = exposedRock;
    out.soilDepthMeters = soilDepth;
    out.soilFertility = clamp01(0.45f * fertilityClass +
                                0.35f * clamp01(soilDepth / 2.0f) +
                                0.20f * organic +
                                0.15f * fertilityBoost);
    out.moisture = moisture;
    out.wetness = wetness;
    out.organicMatter = organic;
    out.alluvium = alluvium;
    out.sand = sand;
    out.gravel = gravel;
    out.clay = clay;
    out.loam = loam;
    out.forestSoilPotential = forestPotential;
    out.erosionDepthMeters = erosionDepth;
    out.depositionHeightMeters = deposition;
    out.substrate = static_cast<SurfaceSubstrate>(dominant);
    out.materialWeights = weights;

    cells_[index].sample = out;
    exposedRock_[index] = out.exposedRock;
    soilDepth_[index] = out.soilDepthMeters;
    soilFertility_[index] = out.soilFertility;
    moisture_[index] = out.moisture;
    wetness_[index] = out.wetness;
    organicMatter_[index] = out.organicMatter;
    alluvium_[index] = out.alluvium;
    sand_[index] = out.sand;
    gravel_[index] = out.gravel;
    clay_[index] = out.clay;
    loam_[index] = out.loam;
    forestSoilPotential_[index] = out.forestSoilPotential;
    erosionDepth_[index] = out.erosionDepthMeters;
    depositionHeight_[index] = out.depositionHeightMeters;
    for (std::size_t i = 0; i < kSurfaceSubstrateCount; ++i)
        materialWeights_[index * kSurfaceSubstrateCount + i] = weights[i];
}

void SurfaceFormationField::recomputeSummaries() {
    substrateCoverage_.fill(0.0f);
    const std::size_t n = cells_.size();
    if (n == 0) {
        meanExposedRock_ = 0.0f;
        meanOrganicMatter_ = 0.0f;
        meanAlluvium_ = 0.0f;
        return;
    }
    double rock = 0.0, organic = 0.0, alluvium = 0.0;
    std::array<double, kSurfaceSubstrateCount> counts{};
    for (std::size_t i = 0; i < n; ++i) {
        rock += exposedRock_[i];
        organic += organicMatter_[i];
        alluvium += alluvium_[i];
        const auto substrate = static_cast<std::size_t>(cells_[i].sample.substrate);
        if (substrate < kSurfaceSubstrateCount) ++counts[substrate];
    }
    const double inv = 1.0 / static_cast<double>(n);
    meanExposedRock_ = static_cast<float>(rock * inv);
    meanOrganicMatter_ = static_cast<float>(organic * inv);
    meanAlluvium_ = static_cast<float>(alluvium * inv);
    for (std::size_t i = 0; i < kSurfaceSubstrateCount; ++i)
        substrateCoverage_[i] = static_cast<float>(counts[i] * inv);
}

bool SurfaceFormationField::cellCoords(float x, float z, int& col, int& row,
                                       float& tx, float& tz) const {
    if (!valid_ || cols_ < 2 || rows_ < 2 || !std::isfinite(x) ||
        !std::isfinite(z)) {
        return false;
    }
    // Clamp to the field bounds like EnvironmentalField/ClimateField sampling.
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float cx = std::clamp(x, mn.x, mx.x);
    const float cz = std::clamp(z, mn.z, mx.z);
    const float fx = (cx - mn.x) / step_;
    const float fz = (cz - mn.z) / step_;
    col = std::clamp(static_cast<int>(std::floor(fx)), 0, cols_ - 1);
    row = std::clamp(static_cast<int>(std::floor(fz)), 0, rows_ - 1);
    col = std::min(col, cols_ - 2);
    row = std::min(row, rows_ - 2);
    tx = std::clamp(fx - static_cast<float>(col), 0.0f, 1.0f);
    tz = std::clamp(fz - static_cast<float>(row), 0.0f, 1.0f);
    return true;
}

float SurfaceFormationField::bilinear(const std::vector<float>& values,
                                      int col, int row, float tx,
                                      float tz) const {
    const std::size_t i00 = arrayOffset(col, row);
    const std::size_t i10 = arrayOffset(col + 1, row);
    const std::size_t i01 = arrayOffset(col, row + 1);
    const std::size_t i11 = arrayOffset(col + 1, row + 1);
    const float a = values[i00] * (1.0f - tx) + values[i10] * tx;
    const float b = values[i01] * (1.0f - tx) + values[i11] * tx;
    return a * (1.0f - tz) + b * tz;
}

bool SurfaceFormationField::sample(float x, float z,
                                   SurfaceFormationSample& out) const {
    out = SurfaceFormationSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const std::size_t c00 = arrayOffset(col, row);
    const std::size_t c10 = arrayOffset(col + 1, row);
    const std::size_t c01 = arrayOffset(col, row + 1);
    const std::size_t c11 = arrayOffset(col + 1, row + 1);
    const auto& s00 = cells_[c00].sample;
    const auto& s10 = cells_[c10].sample;
    const auto& s01 = cells_[c01].sample;
    const auto& s11 = cells_[c11].sample;
    if (!s00.valid || !s10.valid || !s01.valid || !s11.valid) return false;
    out.valid = true;
    const auto sampleScalar = [&](float SurfaceFormationSample::*member) {
        const float a = (s00.*member) * (1.0f - tx) + (s10.*member) * tx;
        const float b = (s01.*member) * (1.0f - tx) + (s11.*member) * tx;
        return a * (1.0f - tz) + b * tz;
    };
    out.elevationMeters =
        sampleScalar(&SurfaceFormationSample::elevationMeters);
    out.slope = sampleScalar(&SurfaceFormationSample::slope);
    out.exposedRock = bilinear(exposedRock_, col, row, tx, tz);
    out.soilDepthMeters = bilinear(soilDepth_, col, row, tx, tz);
    out.soilFertility = bilinear(soilFertility_, col, row, tx, tz);
    out.moisture = bilinear(moisture_, col, row, tx, tz);
    out.wetness = bilinear(wetness_, col, row, tx, tz);
    out.organicMatter = bilinear(organicMatter_, col, row, tx, tz);
    out.alluvium = bilinear(alluvium_, col, row, tx, tz);
    out.sand = bilinear(sand_, col, row, tx, tz);
    out.gravel = bilinear(gravel_, col, row, tx, tz);
    out.clay = bilinear(clay_, col, row, tx, tz);
    out.loam = bilinear(loam_, col, row, tx, tz);
    out.forestSoilPotential =
        bilinear(forestSoilPotential_, col, row, tx, tz);
    out.erosionDepthMeters = bilinear(erosionDepth_, col, row, tx, tz);
    out.depositionHeightMeters =
        bilinear(depositionHeight_, col, row, tx, tz);
    out.substrate = s00.substrate;
    float weightSum = 0.0f;
    for (std::size_t i = 0; i < kSurfaceSubstrateCount; ++i) {
        const auto interpolate = [&](std::size_t cell) {
            return materialWeights_[cell * kSurfaceSubstrateCount + i];
        };
        const float w00 = interpolate(c00);
        const float w10 = interpolate(c10);
        const float w01 = interpolate(c01);
        const float w11 = interpolate(c11);
        const float a = w00 * (1.0f - tx) + w10 * tx;
        const float b = w01 * (1.0f - tx) + w11 * tx;
        out.materialWeights[i] = std::max(0.0f, a * (1.0f - tz) + b * tz);
        weightSum += out.materialWeights[i];
    }
    if (weightSum > 1.0e-6f) {
        for (float& w : out.materialWeights) w /= weightSum;
    } else {
        out.materialWeights.fill(0.0f);
        out.materialWeights[static_cast<std::size_t>(out.substrate)] = 1.0f;
    }
    return true;
}

bool SurfaceFormationField::sampleCell(std::size_t cellIndex,
                                       SurfaceFormationSample& out) const {
    if (!valid_ || cellIndex >= cells_.size()) {
        out = SurfaceFormationSample{};
        return false;
    }
    out = cells_[cellIndex].sample;
    return out.valid;
}

bool SurfaceFormationField::rebuildRegion(float minX, float minZ, float maxX,
                                          float maxZ) {
    if (!valid_ || !environment_ || !std::isfinite(minX) ||
        !std::isfinite(minZ) || !std::isfinite(maxX) ||
        !std::isfinite(maxZ)) {
        return false;
    }
    if (maxX < minX) std::swap(minX, maxX);
    if (maxZ < minZ) std::swap(minZ, maxZ);
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    if (maxX < mn.x || minX > mx.x || maxZ < mn.z || minZ > mx.z) return false;
    const int c0 = std::clamp(
        static_cast<int>(std::floor((minX - mn.x) / step_)), 0, cols_ - 1);
    const int c1 = std::clamp(
        static_cast<int>(std::ceil((maxX - mn.x) / step_)), 0, cols_ - 1);
    const int r0 = std::clamp(
        static_cast<int>(std::floor((minZ - mn.z) / step_)), 0, rows_ - 1);
    const int r1 = std::clamp(
        static_cast<int>(std::ceil((maxZ - mn.z) / step_)), 0, rows_ - 1);
    std::vector<std::pair<int, int>> rebuildCells;
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const float x = mn.x + static_cast<float>(col) * step_;
            const float z = mn.z + static_cast<float>(row) * step_;
            if (x >= minX - 1.0e-4f && x <= maxX + 1.0e-4f &&
                z >= minZ - 1.0e-4f && z <= maxZ + 1.0e-4f) {
                rebuildCells.emplace_back(col, row);
            }
        }
    }
    for (const auto& [col, row] : rebuildCells)
        computeCell(cellIndex(col, row), col, row);
    recomputeSummaries();
    return true;
}

std::array<float, kSurfaceSubstrateCount>
SurfaceFormationField::substrateCoverage() const {
    return substrateCoverage_;
}

std::size_t SurfaceFormationField::memoryBytes() const {
    return sizeof(*this) +
           cells_.capacity() * sizeof(Cell) +
           (exposedRock_.capacity() + soilDepth_.capacity() +
            soilFertility_.capacity() + moisture_.capacity() +
            wetness_.capacity() + organicMatter_.capacity() +
            alluvium_.capacity() + sand_.capacity() + gravel_.capacity() +
            clay_.capacity() + loam_.capacity() +
            forestSoilPotential_.capacity() + erosionDepth_.capacity() +
            depositionHeight_.capacity()) *
               sizeof(float) +
           materialWeights_.capacity() * sizeof(float);
}
