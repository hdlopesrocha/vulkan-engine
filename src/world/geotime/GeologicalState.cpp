#include "src/world/geotime/GeologicalState.hpp"

#include "src/world/geotime/GeologicalRockCatalog.hpp"
#include "src/world/geotime/GeologicalWeatheringModel.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstring>

namespace {
float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}

float bilinearExtrap(const std::vector<float>& values, int cols, int rows,
                     int c0, int r0, float tx, float tz) {
    auto at = [&](int c, int r) -> float {
        return values[static_cast<std::size_t>(r) *
                          static_cast<std::size_t>(cols) +
                      static_cast<std::size_t>(c)];
    };
    const float a = at(c0, r0) * (1.0f - tx) + at(c0 + 1, r0) * tx;
    const float b = at(c0, r0 + 1) * (1.0f - tx) + at(c0 + 1, r0 + 1) * tx;
    (void)rows;
    return a * (1.0f - tz) + b * tz;
}
} // namespace

GeologicalState::GeologicalState() = default;

void GeologicalState::allocate(const BoundingBox& bounds, float step, int cols,
                               int rows) {
    bounds_ = bounds;
    cellStepMeters_ = step;
    cols_ = std::max(2, cols);
    rows_ = std::max(2, rows);
    const std::size_t n =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    auto zero = [n]() { return std::vector<float>(n, 0.0f); };
    initialHeights_ = zero();
    heights_ = zero();
    uplift_ = zero();
    subsidence_ = zero();
    folding_ = zero();
    faultDisplacement_ = zero();
    erosionDepth_ = zero();
    depositionHeight_ = zero();
    hydraulicErosion_ = zero();
    thermalErosion_ = zero();
    weathering_ = zero();
    riverIncision_ = zero();
    glacialErosion_ = zero();
    glacialDeposition_ = zero();
    moraine_ = zero();
    glacierThickness_ = zero();
    glacierExtent_ = zero();
    coastalErosion_ = zero();
    coastalDeposition_ = zero();
    volcanicDeposit_ = zero();
    resistance_.assign(n, 0.65f);
    erosionRateScale_.assign(n, 1.0f);
    exposedRock_.assign(n, 0.0f);
    soilDepth_.assign(n, 0.0f);
    sedimentThickness_.assign(n, 0.0f);
    fracture_ = zero();
    precipitationFactor_.assign(n, 0.55f);
    temperatureFactor_.assign(n, 0.65f);
    vegetationFactor_.assign(n, 0.55f);
    surfaceLayerIndex_.assign(n, 0u);
    layers_.clear();
    folds_.clear();
    faults_.clear();
    eventRecords_.clear();
    seaLevelHistory_.clear();
}

void GeologicalState::refreshDerived() {
    if (!valid_ || cols_ < 2 || rows_ < 2) return;
    const std::size_t n =
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_);
    if (layers_.empty()) return;
    // Normalize layer vectors if a copy/resize happened.
    for (GeologicalLayer& layer : layers_) {
        if (layer.thickness.size() != n) layer.thickness.resize(n, 0.0f);
        if (layer.initialThickness.size() != n)
            layer.initialThickness.resize(n, 0.0f);
    }
    const float minMargin = std::min(
        1.0f, 0.25f * std::max(0.0f, bounds_.getMax().y - bounds_.getMin().y));
    const float lowerY = bounds_.getMin().y + minMargin;
    const float upperY = bounds_.getMax().y - minMargin;

    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const std::size_t i = indexOf(col, row);
            heights_[i] = std::clamp(
                std::isfinite(heights_[i]) ? heights_[i] : initialHeights_[i],
                lowerY, upperY);
            float fracture = 0.0f;
            const float x = cellX(col);
            const float z = cellZ(row);
            for (const GeologicalFault& fault : faults_)
                fracture = std::max(fracture,
                                    fault.fractureIntensityAt(x, z));
            fracture_[i] = clamp01(fracture);
            // Surface material = youngest layer with positive thickness.
            std::uint32_t surfaceLayer = 0u;
            float totalDeposit = 0.0f;
            float sediment = 0.0f;
            float depositTop = heights_[i];
            for (std::size_t li = layers_.size(); li-- > 0;) {
                const GeologicalLayer& layer = layers_[li];
                const float thickness =
                    std::max(0.0f, layer.thickness[i]);
                if (li > 0 && thickness <= 1.0e-4f) continue;
                if (li > 0) {
                    surfaceLayer = static_cast<std::uint32_t>(li);
                    totalDeposit += thickness;
                    if (layer.depositType != GeologicalDepositType::Volcanic &&
                        layer.depositType != GeologicalDepositType::GlacialTill) {
                        sediment += thickness;
                    }
                }
                if (li > 0) depositTop -= thickness;
            }
            (void)depositTop;
            sedimentThickness_[i] = sediment;
            surfaceLayerIndex_[i] = surfaceLayer;
            const GeologicalLayer& surface =
                layers_[std::min<std::size_t>(
                    surfaceLayer, layers_.size() - 1)];
            float baseResistance = surface.resistance;
            baseResistance *=
                0.85f + 0.15f * clamp01(surface.compactionFactor);
            const float weatheredLoss =
                clamp01(weathering_[i] / 2.5f) * 0.25f;
            float resistance = std::clamp(
                baseResistance * (1.0f - 0.42f * fracture_[i]) *
                    (1.0f - weatheredLoss),
                0.05f, 1.0f);
            resistance_[i] = resistance;

            float precip = clamp01(precipitationFactor_[i]);
            float temp = clamp01(temperatureFactor_[i]);
            float veg = clamp01(vegetationFactor_[i]);
            float rate = (0.45f + 0.85f * precip) *
                         (0.55f + 0.55f * temp) *
                         (0.70f + 0.55f * veg) *
                         (1.0f + 0.75f * fracture_[i]);
            erosionRateScale_[i] = std::clamp(rate, 0.15f, 3.5f);

            const GeologicalDepositType deposit = surface.depositType;
            // Slope from current heights.
            const int cl = std::max(0, col - 1);
            const int cr = std::min(cols_ - 1, col + 1);
            const int ru = std::max(0, row - 1);
            const int rd = std::min(rows_ - 1, row + 1);
            const float dx = static_cast<float>(cr - cl) * cellStepMeters_;
            const float dz = static_cast<float>(rd - ru) * cellStepMeters_;
            const float dhdx =
                (heights_[indexOf(cr, row)] - heights_[indexOf(cl, row)]) /
                std::max(dx, 1.0e-4f);
            const float dhdz =
                (heights_[indexOf(col, rd)] - heights_[indexOf(col, ru)]) /
                std::max(dz, 1.0e-4f);
            const float slope = std::sqrt(dhdx * dhdx + dhdz * dhdz);

            float exposure = 0.20f;
            switch (deposit) {
                case GeologicalDepositType::InitialSubstrate: exposure = 0.62f; break;
                case GeologicalDepositType::Volcanic: exposure = 0.78f; break;
                case GeologicalDepositType::GlacialTill: exposure = 0.38f; break;
                case GeologicalDepositType::Sedimentary: exposure = 0.26f; break;
                case GeologicalDepositType::Gravel: exposure = 0.34f; break;
                case GeologicalDepositType::Sand: exposure = 0.12f; break;
                case GeologicalDepositType::Alluvial: exposure = 0.10f; break;
                case GeologicalDepositType::CoastalSediment: exposure = 0.09f; break;
                case GeologicalDepositType::Weathered: exposure = 0.08f; break;
                default: break;
            }
            exposure = clamp01(exposure + 0.22f * slope * 0.35f +
                               0.12f * fracture - 0.15f * weatheredLoss);
            exposedRock_[i] = exposure;

            float softCover = 0.25f;
            switch (deposit) {
                case GeologicalDepositType::InitialSubstrate:
                case GeologicalDepositType::Volcanic:
                    softCover = 0.10f;
                    break;
                case GeologicalDepositType::Sedimentary:
                    softCover = 1.15f;
                    break;
                case GeologicalDepositType::Alluvial:
                    softCover = 1.60f;
                    break;
                case GeologicalDepositType::Sand:
                    softCover = 1.20f;
                    break;
                case GeologicalDepositType::Gravel:
                case GeologicalDepositType::GlacialTill:
                    softCover = 0.65f;
                    break;
                case GeologicalDepositType::CoastalSediment:
                    softCover = 0.85f;
                    break;
                case GeologicalDepositType::Weathered:
                    softCover = 1.35f;
                    break;
                default: break;
            }
            const float layerDepth =
                surfaceLayer > 0 ? surface.thickness[i] : 4.0f;
            soilDepth_[i] = std::clamp(
                softCover * (0.35f + 0.65f * clamp01(layerDepth / 4.0f)) *
                    (1.0f - 0.35f * clamp01(slope)) *
                    (0.55f + 0.45f * clamp01(weathering_[i] / 1.5f + 0.25f)) +
                    0.20f * clamp01(weathering_[i]),
                0.0f, 2.5f);
        }
    }
    // Keep event records' current applied info if arrays changed.
    (void)n;
}

bool GeologicalState::cellCoords(float x, float z, int& col, int& row,
                                 float& tx, float& tz) const {
    if (!valid_ || !std::isfinite(x) || !std::isfinite(z)) return false;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    if (x < mn.x || x > mx.x || z < mn.z || z > mx.z) return false;
    const float gx = (x - mn.x) / cellStepMeters_;
    const float gz = (z - mn.z) / cellStepMeters_;
    col = std::clamp(static_cast<int>(std::floor(gx)), 0, cols_ - 2);
    row = std::clamp(static_cast<int>(std::floor(gz)), 0, rows_ - 2);
    tx = std::clamp(gx - static_cast<float>(col), 0.0f, 1.0f);
    tz = std::clamp(gz - static_cast<float>(row), 0.0f, 1.0f);
    return true;
}

float GeologicalState::bilinear(const std::vector<float>& values, int col,
                                int row, float tx, float tz) const {
    if (values.size() !=
        static_cast<std::size_t>(cols_) * static_cast<std::size_t>(rows_)) {
        return 0.0f;
    }
    return bilinearExtrap(values, cols_, rows_, col, row, tx, tz);
}

float GeologicalState::cellX(int col) const {
    return bounds_.getMin().x + static_cast<float>(col) * cellStepMeters_;
}

float GeologicalState::cellZ(int row) const {
    return bounds_.getMin().z + static_cast<float>(row) * cellStepMeters_;
}

float GeologicalState::layerThicknessAt(const GeologicalLayer& layer, int col,
                                        int row, float tx, float tz) const {
    return std::max(0.0f, bilinear(layer.thickness, col, row, tx, tz));
}

float GeologicalState::heightAt(float x, float z) const {
    if (!valid_) return 0.0f;
    if (!std::isfinite(x) || !std::isfinite(z)) return waterLevelMeters_;
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float cx = std::clamp(x, mn.x, mx.x);
    const float cz = std::clamp(z, mn.z, mx.z);
    const float gx = (cx - mn.x) / cellStepMeters_;
    const float gz = (cz - mn.z) / cellStepMeters_;
    const int c0 = std::clamp(static_cast<int>(std::floor(gx)), 0, cols_ - 2);
    const int r0 = std::clamp(static_cast<int>(std::floor(gz)), 0, rows_ - 2);
    const float tx = std::clamp(gx - static_cast<float>(c0), 0.0f, 1.0f);
    const float tz = std::clamp(gz - static_cast<float>(r0), 0.0f, 1.0f);
    return bilinear(heights_, c0, r0, tx, tz);
}

bool GeologicalState::sampleColumn(float x, float z, GeologicalColumnSample& out,
                                   float bottomOffsetMeters) const {
    out = GeologicalColumnSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const float surface = bilinear(heights_, col, row, tx, tz);
    const float initialSurface =
        bilinear(initialHeights_, col, row, tx, tz);
    out.valid = true;
    out.x = x;
    out.z = z;
    out.surfaceElevationMeters = surface;
    out.initialSurfaceElevationMeters = initialSurface;
    out.waterLevelMeters = waterLevelMeters_;
    out.seaLevelMeters = seaLevelMeters_;
    out.waterDepthMeters = std::max(0.0f, seaLevelMeters_ - surface);
    out.weatheringDepthMeters =
        bilinear(weathering_, col, row, tx, tz);
    out.currentSurfaceResistance =
        bilinear(resistance_, col, row, tx, tz);
    const float bottomLimit =
        std::min(bounds_.getMin().y,
                 surface - std::max(bottomOffsetMeters, 1.0f));
    out.bottomElevationMeters = bottomLimit;

    float top = surface;
    bool first = true;
    float depositTotal = 0.0f;
    for (std::size_t li = layers_.size(); li-- > 0;) {
        const GeologicalLayer& layer = layers_[li];
        float thickness = layerThicknessAt(layer, col, row, tx, tz);
        if (li > 0 && thickness <= 1.0e-4f) continue;
        if (li == 0) {
            // Substrate extends down to the sample bottom or its preserved
            // thickness, whichever is larger.
            thickness = std::max(thickness, std::max(0.0f, top - bottomLimit));
        }
        if (!(thickness > 0.0f)) continue;
        GeologicalLayerSample sample;
        sample.layerId = layer.id;
        sample.name = layer.name;
        sample.sourceEventId = layer.sourceEventId;
        sample.depositType = layer.depositType;
        sample.material = layer.material;
        sample.rockProperties = GeologicalRockCatalog::propertiesForDeposit(
            layer.depositType, layer.rockType, true);
        sample.depositionAgeMa = layer.depositionAgeMa;
        sample.topElevationMeters = top;
        sample.bottomElevationMeters = top - thickness;
        sample.thicknessMeters = thickness;
        sample.initialThicknessMeters = std::max(
            0.0f, bilinear(layer.initialThickness, col, row, tx, tz));
        sample.compactionFactor = layer.compactionFactor;
        sample.dipDegrees = layer.dipDegrees;
        sample.strikeDegrees = layer.strikeDegrees;
        sample.resistance = layer.resistance *
                            (0.85f + 0.15f * clamp01(layer.compactionFactor));
        sample.unconformityBelow = layer.unconformityBelow;
        sample.eroded = li > 0 &&
                        sample.thicknessMeters <
                            sample.initialThicknessMeters - 1.0e-3f;
        sample.exposedAtSurface = first;
        if (first) {
            out.currentLayerId = static_cast<std::uint8_t>(
                std::min<std::uint32_t>(layer.id, 255u));
            out.currentSurfaceDeposit = layer.depositType;
            out.currentSurfaceMaterial = layer.material;
            out.currentSurfaceRockProperties = sample.rockProperties;
            first = false;
        }
        if (li > 0) {
            depositTotal += thickness;
            top -= thickness;
        } else {
            top = sample.bottomElevationMeters;
        }
        out.layers.push_back(std::move(sample));
        if (out.layers.back().bottomElevationMeters <= bottomLimit &&
            li > 0) {
            // Still include deeper substrate below if requested? Continue to
            // layer 0 for substrate boundary metadata.
        }
    }
    if (out.layers.empty()) {
        GeologicalLayerSample substrate;
        substrate.layerId = 0u;
        substrate.name = "Initial Substrate";
        substrate.depositType = GeologicalDepositType::InitialSubstrate;
        substrate.material = GeologicalClass::Sedimentary;
        substrate.rockProperties = GeologicalRockCatalog::propertiesForDeposit(
            GeologicalDepositType::InitialSubstrate,
            GeologicalRockType::Metamorphic, true);
        substrate.topElevationMeters = surface;
        substrate.bottomElevationMeters = bottomLimit;
        substrate.thicknessMeters = surface - bottomLimit;
        substrate.exposedAtSurface = true;
        substrate.resistance = resistanceAt(x, z);
        out.layers.push_back(std::move(substrate));
        out.currentSurfaceDeposit = GeologicalDepositType::InitialSubstrate;
        out.currentSurfaceMaterial = GeologicalClass::Sedimentary;
    }
    out.totalDepositThicknessMeters = depositTotal;
    out.substrateTopElevationMeters = surface - depositTotal;
    return true;
}

bool GeologicalState::sampleAtElevation(float x, float z, float elevationMeters,
                                        GeologicalLayerSample& out) const {
    out = GeologicalLayerSample{};
    GeologicalColumnSample column;
    if (!sampleColumn(x, z, column, 512.0f)) return false;
    const float depth = std::max(0.0f, column.surfaceElevationMeters -
                                          elevationMeters);
    for (const GeologicalLayerSample& layer : column.layers) {
        if (elevationMeters <= layer.topElevationMeters + 0.25f &&
            elevationMeters >= layer.bottomElevationMeters - 0.25f) {
            out = layer;
            return true;
        }
    }
    // Clamp to deepest layer when the requested elevation is below the sample.
    if (!column.layers.empty()) {
        const GeologicalLayerSample& deepest = column.layers.back();
        if (elevationMeters < deepest.topElevationMeters) {
            out = deepest;
            out.topElevationMeters = deepest.topElevationMeters;
            out.bottomElevationMeters =
                std::min(deepest.bottomElevationMeters, elevationMeters);
            out.thicknessMeters =
                std::max(0.0f, out.topElevationMeters - out.bottomElevationMeters);
            out.exposedAtSurface = false;
            return true;
        }
    }
    (void)depth;
    return false;
}

bool GeologicalState::sample(float x, float z, GeologicalSample& out) const {
    out = GeologicalSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const float surface = bilinear(heights_, col, row, tx, tz);
    out.valid = true;
    out.elevationMeters = surface;
    out.initialElevationMeters =
        bilinear(initialHeights_, col, row, tx, tz);
    out.tectonicUpliftMeters = bilinear(uplift_, col, row, tx, tz);
    out.tectonicSubsidenceMeters = bilinear(subsidence_, col, row, tx, tz);
    out.foldingMeters = bilinear(folding_, col, row, tx, tz);
    out.faultDisplacementMeters =
        bilinear(faultDisplacement_, col, row, tx, tz);
    out.erosionDepthMeters = bilinear(erosionDepth_, col, row, tx, tz);
    out.depositionHeightMeters =
        bilinear(depositionHeight_, col, row, tx, tz);
    out.hydraulicErosionMeters =
        bilinear(hydraulicErosion_, col, row, tx, tz);
    out.thermalErosionMeters =
        bilinear(thermalErosion_, col, row, tx, tz);
    out.weatheringDepthMeters = bilinear(weathering_, col, row, tx, tz);
    out.riverIncisionMeters = bilinear(riverIncision_, col, row, tx, tz);
    out.glacialErosionMeters =
        bilinear(glacialErosion_, col, row, tx, tz);
    out.glacialDepositionMeters =
        bilinear(glacialDeposition_, col, row, tx, tz);
    out.moraineMeters = bilinear(moraine_, col, row, tx, tz);
    out.glacierThicknessMeters =
        bilinear(glacierThickness_, col, row, tx, tz);
    out.glacierExtent = bilinear(glacierExtent_, col, row, tx, tz);
    out.coastalErosionMeters =
        bilinear(coastalErosion_, col, row, tx, tz);
    out.coastalDepositionMeters =
        bilinear(coastalDeposition_, col, row, tx, tz);
    out.volcanicThicknessMeters =
        bilinear(volcanicDeposit_, col, row, tx, tz);
    out.foldDisplacementMeters = bilinear(folding_, col, row, tx, tz);
    out.fractureIntensity = bilinear(fracture_, col, row, tx, tz);
    out.geologicalResistance = bilinear(resistance_, col, row, tx, tz);
    out.erosionRateScale =
        bilinear(erosionRateScale_, col, row, tx, tz);
    out.exposedRock = bilinear(exposedRock_, col, row, tx, tz);
    out.rockHardness = out.geologicalResistance;
    out.soilDepthMeters = bilinear(soilDepth_, col, row, tx, tz);
    out.sedimentThicknessMeters =
        bilinear(sedimentThickness_, col, row, tx, tz);
    out.seaLevelMeters = seaLevelMeters_;
    out.waterDepthMeters = std::max(0.0f, seaLevelMeters_ - surface);
    out.flooded = surface < seaLevelMeters_;
    out.layerCount = static_cast<std::uint32_t>(layers_.size());
    const int nearestCol = std::clamp(
        static_cast<int>(std::lround((x - bounds_.getMin().x) / cellStepMeters_)),
        0, cols_ - 1);
    const int nearestRow = std::clamp(
        static_cast<int>(std::lround((z - bounds_.getMin().z) / cellStepMeters_)),
        0, rows_ - 1);
    const std::size_t ni = indexOf(nearestCol, nearestRow);
    if (ni < surfaceLayerIndex_.size() && !layers_.empty()) {
        const std::size_t li =
            std::min<std::size_t>(surfaceLayerIndex_[ni], layers_.size() - 1);
        const GeologicalLayer& layer = layers_[li];
        out.surfaceLayerId = static_cast<std::uint8_t>(
            std::min<std::uint32_t>(layer.id, 255u));
        out.surfaceDeposit = layer.depositType;
        out.surfaceMaterial = layer.material;
        out.surfaceRockProperties = GeologicalRockCatalog::propertiesForDeposit(
            layer.depositType, layer.rockType, true);
    }
    float totalDeposit = 0.0f;
    for (std::size_t li = layers_.size(); li-- > 0;) {
        if (li == 0) continue;
        const float thickness =
            layerThicknessAt(layers_[li], col, row, tx, tz);
        if (thickness > 1.0e-4f) totalDeposit += thickness;
    }
    out.totalDepositThicknessMeters = totalDeposit;
    return true;
}

float GeologicalState::resistanceAt(float x, float z) const {
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return 0.65f;
    return bilinear(resistance_, col, row, tx, tz);
}

float GeologicalState::fractureIntensityAt(float x, float z) const {
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return 0.0f;
    return bilinear(fracture_, col, row, tx, tz);
}

float GeologicalState::geologicalResistanceMultiplier(float x, float z) const {
    return std::clamp(resistanceAt(x, z) * 1.85f * eventResistanceScale_,
                      0.20f, 2.5f);
}

float GeologicalState::erosionRateScale(float x, float z) const {
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return 1.0f;
    return std::clamp(bilinear(erosionRateScale_, col, row, tx, tz) *
                          eventErosionRateScale_,
                      0.15f, 3.5f);
}

bool GeologicalState::sampleErosion(float x, float z,
                                    ErosionSample& out) const {
    GeologicalSample s;
    if (!sample(x, z, s) || !s.valid) {
        out = ErosionSample{};
        return false;
    }
    out = ErosionSample{};
    out.valid = true;
    out.initialHeightMeters = s.initialElevationMeters;
    out.finalHeightMeters = s.elevationMeters;
    out.deltaHeightMeters = s.elevationMeters - s.initialElevationMeters;
    out.erosionDepthMeters = s.erosionDepthMeters;
    out.depositionHeightMeters = s.depositionHeightMeters;
    out.netHeightChangeMeters = out.deltaHeightMeters;
    out.hydraulicErosionMeters = s.hydraulicErosionMeters;
    out.thermalErosionMeters = s.thermalErosionMeters;
    out.thermalDepositionMeters = 0.0f;
    out.weatheringMeters = s.weatheringDepthMeters;
    out.riverIncisionMeters = s.riverIncisionMeters;
    out.alluvialDepositMeters = s.depositionHeightMeters;
    out.sedimentTransportPotential = 0.0f;
    out.sedimentDeposited = s.depositionHeightMeters;
    out.geologicalResistance = s.geologicalResistance;
    out.rockExposure = s.exposedRock;
    out.soilDepthMeters = s.soilDepthMeters;
    float slope = 0.0f;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (cellCoords(x, z, col, row, tx, tz)) {
        const int cl = std::max(0, col - 1);
        const int cr = std::min(cols_ - 1, col + 1);
        const int ru = std::max(0, row - 1);
        const int rd = std::min(rows_ - 1, row + 1);
        const float dx = static_cast<float>(cr - cl) * cellStepMeters_;
        const float dz = static_cast<float>(rd - ru) * cellStepMeters_;
        const float gx =
            (heights_[indexOf(cr, row)] - heights_[indexOf(cl, row)]) /
            std::max(dx, 1.0e-4f);
        const float gz =
            (heights_[indexOf(col, rd)] - heights_[indexOf(col, ru)]) /
            std::max(dz, 1.0e-4f);
        slope = std::sqrt(gx * gx + gz * gz);
    }
    out.slope = slope;
    out.initialSlope = slope;
    out.geologicalLayerId = s.surfaceLayerId;
    out.exposedBedrock = s.exposedRock > 0.5f ? 1u : 0u;
    out.channelMember = s.riverIncisionMeters > 1.0e-4f;
    out.depositionZone = s.depositionHeightMeters > 1.0e-4f;
    return true;
}

bool GeologicalState::sampleGeologicalExposure(
    float x, float z, float elevationMeters,
    GeologicalExposureSample& out) const {
    out = GeologicalExposureSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    GeologicalColumnSample column;
    if (!sampleColumn(x, z, column, 512.0f)) return false;
    const GeologicalLayerSample* chosen = nullptr;
    for (const GeologicalLayerSample& layer : column.layers) {
        if (elevationMeters <= layer.topElevationMeters + 1.0f &&
            elevationMeters >= layer.bottomElevationMeters - 1.0f) {
            chosen = &layer;
            break;
        }
    }
    if (!chosen && !column.layers.empty()) chosen = &column.layers.back();
    if (!chosen) return false;
    out.valid = true;
    out.geologicalClass = geologicalClassForDeposit(chosen->depositType);
    out.geologicalLayerId = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(chosen->layerId, 255u));
    out.rockHardness = clamp01(chosen->resistance);
    out.rockExposure = clamp01(bilinear(exposedRock_, col, row, tx, tz));
    const float soil = bilinear(soilDepth_, col, row, tx, tz);
    out.soilDepthMeters = soil;
    switch (chosen->depositType) {
        case GeologicalDepositType::Alluvial:
            out.soilClass = SoilClass::Alluvial;
            break;
        case GeologicalDepositType::Sand:
        case GeologicalDepositType::CoastalSediment:
            out.soilClass = SoilClass::Sandy;
            break;
        case GeologicalDepositType::Gravel:
        case GeologicalDepositType::GlacialTill:
            out.soilClass = SoilClass::Gravelly;
            break;
        case GeologicalDepositType::Sedimentary:
        case GeologicalDepositType::Weathered:
            out.soilClass = soil > 0.35f ? SoilClass::Loam : SoilClass::ThinSoil;
            break;
        case GeologicalDepositType::Volcanic:
            out.soilClass = soil > 0.45f ? SoilClass::ThinSoil : SoilClass::Bedrock;
            break;
        case GeologicalDepositType::InitialSubstrate:
        default:
            out.soilClass =
                out.geologicalClass == GeologicalClass::ExposedRock
                    ? SoilClass::Bedrock
                    : (soil > 0.4f ? SoilClass::Loam : SoilClass::Bedrock);
            break;
    }
    return true;
}

bool GeologicalState::sampleRockProperties(
    float x, float z, float elevationMeters, GeologicalRockSample& out) const {
    out = GeologicalRockSample{};
    GeologicalColumnSample column;
    if (!sampleColumn(x, z, column, 512.0f)) return false;
    const GeologicalLayerSample* chosen = nullptr;
    for (const GeologicalLayerSample& layer : column.layers) {
        if (elevationMeters <= layer.topElevationMeters + 1.0f &&
            elevationMeters >= layer.bottomElevationMeters - 1.0f) {
            chosen = &layer;
            break;
        }
    }
    if (!chosen && !column.layers.empty()) chosen = &column.layers.back();
    if (!chosen) return false;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    float fracture = 0.0f;
    float precip = 0.55f;
    float temp = 0.65f;
    float exposed = 0.0f;
    float soil = 0.0f;
    if (cellCoords(x, z, col, row, tx, tz)) {
        fracture = bilinear(fracture_, col, row, tx, tz);
        precip = bilinear(precipitationFactor_, col, row, tx, tz);
        temp = bilinear(temperatureFactor_, col, row, tx, tz);
        exposed = bilinear(exposedRock_, col, row, tx, tz);
        soil = bilinear(soilDepth_, col, row, tx, tz);
    }
    out.valid = true;
    out.properties = chosen->rockProperties;
    out.properties.rockType = chosen->rockProperties.rockType;
    out.geologicalLayerId = static_cast<std::uint8_t>(
        std::min<std::uint32_t>(chosen->layerId, 255u));
    out.elevationMeters = elevationMeters;
    out.thicknessMeters = chosen->thicknessMeters;
    out.soilDepthMeters = soil;
    out.waterRetention = clamp01(out.properties.waterRetention);
    out.drainage = clamp01(out.properties.drainage);
    const float temperatureVariation = clamp01(1.0f - temp);
    const float wetDry = clamp01(0.55f * precip + 0.45f * temperatureVariation);
    const float slopeProxy = clamp01(1.0f - soil * 0.25f);
    out.weatheringPotential = GeologicalWeatheringModel::weatheringPotential(
        out.properties, fracture, precip, temperatureVariation, wetDry,
        slopeProxy, exposed);
    return true;
}

GeologicalSedimentBudget GeologicalState::sedimentBudget() const {
    GeologicalSedimentBudget budget;
    if (!valid_ || cols_ < 2 || rows_ < 2) return budget;
    const std::size_t n = cellCount();
    const double area = static_cast<double>(cellStepMeters_) * cellStepMeters_;
    budget.valid = true;
    budget.cellAreaMeters2 = area;
    double eroded = 0.0;
    double weathered = 0.0;
    double deposited = 0.0;
    double retained = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        const float remove =
            std::max(0.0f, erosionDepth_[i]) +
            std::max(0.0f, hydraulicErosion_[i]) +
            std::max(0.0f, thermalErosion_[i]) +
            std::max(0.0f, riverIncision_[i]) +
            std::max(0.0f, glacialErosion_[i]) +
            std::max(0.0f, coastalErosion_[i]);
        eroded += static_cast<double>(remove) * area;
        weathered += static_cast<double>(std::max(0.0f, weathering_[i])) * area;
        deposited += static_cast<double>(
                         std::max(0.0f, depositionHeight_[i]) +
                         std::max(0.0f, glacialDeposition_[i]) +
                         std::max(0.0f, moraine_[i]) +
                         std::max(0.0f, coastalDeposition_[i]) +
                         std::max(0.0f, volcanicDeposit_[i])) *
                     area;
        retained += static_cast<double>(std::max(0.0f, sedimentThickness_[i])) *
                    area;
    }
    // Event records include the ErosionField solver's own volumes; use them
    // when available for a consistent removed/deposited history total.
    double eventEroded = 0.0;
    double eventDeposited = 0.0;
    for (const GeologicalEventRecord& record : eventRecords_) {
        eventEroded += std::max(0.0, record.erodedVolumeMeters3);
        eventDeposited += std::max(0.0, record.depositedVolumeMeters3);
    }
    budget.erodedVolumeMeters3 = std::max(eroded, eventEroded);
    budget.weatheredVolumeMeters3 = weathered;
    budget.eventErodedVolumeMeters3 = eventEroded;
    budget.eventDepositedVolumeMeters3 = eventDeposited;
    budget.depositedVolumeMeters3 = std::max(deposited, eventDeposited);
    budget.retainedTemporaryStorageMeters3 = retained;
    budget.transportedVolumeMeters3 = budget.erodedVolumeMeters3;
    budget.exportedVolumeMeters3 =
        std::max(0.0, budget.transportedVolumeMeters3 -
                          budget.depositedVolumeMeters3 -
                          budget.retainedTemporaryStorageMeters3);
    budget.approxMassBalanceErrorMeters3 =
        budget.transportedVolumeMeters3 -
        (budget.depositedVolumeMeters3 + budget.retainedTemporaryStorageMeters3 +
         budget.exportedVolumeMeters3);
    budget.eventCount = eventRecords_.size();
    return budget;
}

GeologicalRegionProfile GeologicalState::regionProfile(
    const BoundingBox& region) const {
    GeologicalRegionProfile profile;
    if (!valid_ || cols_ < 2 || rows_ < 2) return profile;
    const glm::vec3 gmin = region.getMin();
    const glm::vec3 gmax = region.getMax();
    if (!std::isfinite(gmin.x) || !std::isfinite(gmin.z) ||
        !std::isfinite(gmax.x) || !std::isfinite(gmax.z) ||
        !(gmax.x > gmin.x) || !(gmax.z > gmin.z)) return profile;
    const glm::vec3 bmin = bounds_.getMin();
    const glm::vec3 bmax = bounds_.getMax();
    const float minX = std::max(gmin.x, bmin.x);
    const float maxX = std::min(gmax.x, bmax.x);
    const float minZ = std::max(gmin.z, bmin.z);
    const float maxZ = std::min(gmax.z, bmax.z);
    if (!(maxX > minX) || !(maxZ > minZ)) return profile;
    profile.valid = true;
    profile.bounds = BoundingBox(glm::vec3(minX, gmin.y, minZ),
                                 glm::vec3(maxX, gmax.y, maxZ));
    const int c0 = std::clamp(
        static_cast<int>(std::floor((minX - bmin.x) / cellStepMeters_)), 0,
        cols_ - 1);
    const int c1 = std::clamp(
        static_cast<int>(std::ceil((maxX - bmin.x) / cellStepMeters_)), 0,
        cols_ - 1);
    const int r0 = std::clamp(
        static_cast<int>(std::floor((minZ - bmin.z) / cellStepMeters_)), 0,
        rows_ - 1);
    const int r1 = std::clamp(
        static_cast<int>(std::ceil((maxZ - bmin.z) / cellStepMeters_)), 0,
        rows_ - 1);
    const std::size_t layerCount = layers_.size();
    std::vector<double> thicknessSum(layerCount, 0.0);
    std::vector<float> thicknessMax(layerCount, 0.0f);
    std::vector<double> resistanceSum(layerCount, 0.0);
    double elevationSum = 0.0, upliftSum = 0.0, subsidenceSum = 0.0;
    double foldingSum = 0.0, faultSum = 0.0, resistanceSumAll = 0.0;
    double porositySum = 0.0, permeabilitySum = 0.0, weatheringSum = 0.0;
    float minHeight = std::numeric_limits<float>::max();
    float maxHeight = -std::numeric_limits<float>::max();
    std::vector<std::uint64_t> rockCounts(kGeologicalRockTypeCount, 0u);
    std::uint64_t count = 0;
    for (int row = r0; row <= r1; ++row) {
        for (int col = c0; col <= c1; ++col) {
            const std::size_t i = indexOf(col, row);
            const float h = heights_[i];
            minHeight = std::min(minHeight, h);
            maxHeight = std::max(maxHeight, h);
            elevationSum += h;
            upliftSum += uplift_[i];
            subsidenceSum += subsidence_[i];
            foldingSum += folding_[i];
            faultSum += faultDisplacement_[i];
            resistanceSumAll += resistance_[i];
            for (std::size_t li = 0; li < layerCount; ++li) {
                const float thickness =
                    li < layers_[li].thickness.size()
                        ? std::max(0.0f, layers_[li].thickness[i])
                        : 0.0f;
                thicknessSum[li] += thickness;
                thicknessMax[li] = std::max(thicknessMax[li], thickness);
                resistanceSum[li] += layers_[li].resistance;
            }
            const std::size_t surfaceIndex =
                (!surfaceLayerIndex_.empty() && i < surfaceLayerIndex_.size() &&
                 surfaceLayerIndex_[i] < layers_.size())
                    ? surfaceLayerIndex_[i]
                    : 0u;
            const GeologicalRockType rock = layerCount > 0
                ? layers_[surfaceIndex].rockType
                : GeologicalRockType::Metamorphic;
            const auto rockIndex = static_cast<std::size_t>(rock);
            if (rockIndex < rockCounts.size()) ++rockCounts[rockIndex];
            const GeologicalRockProperties props =
                GeologicalRockCatalog::properties(rock);
            porositySum += props.porosity;
            permeabilitySum += props.permeability;
            weatheringSum += props.weatheringSusceptibility;
            ++count;
        }
    }
    if (count == 0) {
        profile.valid = false;
        return profile;
    }
    profile.cells = count;
    profile.meanElevationMeters = static_cast<float>(elevationSum / count);
    profile.minElevationMeters = minHeight;
    profile.maxElevationMeters = maxHeight;
    profile.meanUpliftMeters = static_cast<float>(upliftSum / count);
    profile.meanSubsidenceMeters = static_cast<float>(subsidenceSum / count);
    profile.meanFoldingMeters = static_cast<float>(foldingSum / count);
    profile.meanFaultDisplacementMeters =
        static_cast<float>(faultSum / count);
    profile.meanResistance = static_cast<float>(resistanceSumAll / count);
    profile.meanPorosity = static_cast<float>(porositySum / count);
    profile.meanPermeability = static_cast<float>(permeabilitySum / count);
    profile.meanWeatheringSusceptibility =
        static_cast<float>(weatheringSum / count);
    std::uint64_t bestCount = 0;
    for (std::size_t i = 0; i < rockCounts.size(); ++i) {
        if (rockCounts[i] > bestCount) {
            bestCount = rockCounts[i];
            profile.dominantRockType = static_cast<GeologicalRockType>(i);
        }
    }
    profile.foldCount = static_cast<std::uint32_t>(folds_.size());
    profile.faultCount = static_cast<std::uint32_t>(faults_.size());
    profile.eventCount = eventRecords_.size();
    profile.layers.reserve(layerCount);
    for (std::size_t li = 0; li < layerCount; ++li) {
        GeologicalRegionProfile::LayerSummary summary;
        const GeologicalLayer& layer = layers_[li];
        summary.id = layer.id;
        summary.name = layer.name;
        summary.rockType = layer.rockType;
        summary.materialClass = layer.material;
        summary.depositionAgeMa = layer.depositionAgeMa;
        summary.meanThicknessMeters =
            static_cast<float>(thicknessSum[li] / count);
        summary.maxThicknessMeters = thicknessMax[li];
        summary.meanResistance = static_cast<float>(resistanceSum[li] /
                                                     static_cast<double>(count));
        summary.unconformityBelow = layer.unconformityBelow;
        profile.layers.push_back(std::move(summary));
    }
    return profile;
}

std::size_t GeologicalRegionProfile::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    for (const LayerSummary& layer : layers)
        bytes += sizeof(layer) + layer.name.capacity();
    return bytes;
}

double GeologicalState::maxHeightDifference(
    const GeologicalState& other) const {
    if (cols_ != other.cols_ || rows_ != other.rows_ ||
        heights_.size() != other.heights_.size()) {
        return std::numeric_limits<double>::infinity();
    }
    double maximum = 0.0;
    for (std::size_t i = 0; i < heights_.size(); ++i)
        maximum = std::max(maximum,
                           static_cast<double>(std::abs(heights_[i] -
                                                        other.heights_[i])));
    return maximum;
}

bool GeologicalState::sameLayers(const GeologicalState& other) const {
    if (layers_.size() != other.layers_.size()) return false;
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        const GeologicalLayer& a = layers_[i];
        const GeologicalLayer& b = other.layers_[i];
        if (a.id != b.id || a.depositType != b.depositType ||
            a.rockType != b.rockType || a.material != b.material ||
            a.thickness.size() != b.thickness.size()) {
            return false;
        }
        for (std::size_t c = 0; c < a.thickness.size(); ++c) {
            if (std::abs(a.thickness[c] - b.thickness[c]) > 1.0e-5f)
                return false;
        }
        for (std::size_t c = 0; c < a.initialThickness.size(); ++c) {
            if (std::abs(a.initialThickness[c] - b.initialThickness[c]) >
                1.0e-5f) {
                return false;
            }
        }
    }
    return true;
}

std::size_t GeologicalState::memoryBytes() const {
    auto bytes = [](const std::vector<float>& v) {
        return v.capacity() * sizeof(float);
    };
    std::size_t total = sizeof(*this);
    total += bytes(initialHeights_) + bytes(heights_) + bytes(uplift_) +
             bytes(subsidence_) + bytes(folding_) +
             bytes(faultDisplacement_) + bytes(erosionDepth_) +
             bytes(depositionHeight_) + bytes(hydraulicErosion_) +
             bytes(thermalErosion_) + bytes(weathering_) +
             bytes(riverIncision_) + bytes(glacialErosion_) +
             bytes(glacialDeposition_) + bytes(moraine_) +
             bytes(glacierThickness_) + bytes(glacierExtent_) +
             bytes(coastalErosion_) + bytes(coastalDeposition_) +
             bytes(volcanicDeposit_) + bytes(resistance_) +
             bytes(erosionRateScale_) + bytes(exposedRock_) +
             bytes(soilDepth_) + bytes(sedimentThickness_) + bytes(fracture_) +
             bytes(precipitationFactor_) + bytes(temperatureFactor_) +
             bytes(vegetationFactor_);
    total += surfaceLayerIndex_.capacity() *
             sizeof(std::uint32_t);
    for (const GeologicalLayer& layer : layers_) {
        total += sizeof(layer) + layer.name.capacity() +
                 layer.sourceEventId.capacity() +
                 bytes(layer.thickness) + bytes(layer.initialThickness);
    }
    for (const GeologicalFold& fold : folds_)
        total += sizeof(fold) + fold.id.capacity() +
                 fold.sourceEventId.capacity();
    for (const GeologicalFault& fault : faults_)
        total += sizeof(fault) + fault.id.capacity() +
                 fault.sourceEventId.capacity();
    for (const GeologicalEventRecord& record : eventRecords_)
        total += sizeof(record) + record.id.capacity() +
                 record.label.capacity() + record.message.capacity() +
                 record.createdStructureId.capacity();
    for (const GeologicalSeaLevelRecord& record : seaLevelHistory_)
        total += sizeof(record) + record.sourceEventId.capacity();
    return total;
}

bool GeologicalState::applySurfaceDeltaField(
    const BoundingBox& deltaBounds, int deltaCols, int deltaRows,
    const std::vector<float>& deltaMeters, const std::string& sourceId,
    GeologicalDepositType depositType) {
    if (!valid_ || cols_ < 2 || rows_ < 2 || deltaCols < 2 ||
        deltaRows < 2 ||
        deltaMeters.size() !=
            static_cast<std::size_t>(deltaCols) *
                static_cast<std::size_t>(deltaRows) ||
        layers_.empty()) {
        return false;
    }
    const glm::vec3 dmn = deltaBounds.getMin();
    const glm::vec3 dmx = deltaBounds.getMax();
    if (!(dmx.x > dmn.x) || !(dmx.z > dmn.z)) return false;
    const std::size_t n = cellCount();
    auto sampleDelta = [&](float x, float z) -> float {
        const float gx = std::clamp((x - dmn.x) / (dmx.x - dmn.x), 0.0f, 1.0f) *
                         static_cast<float>(deltaCols - 1);
        const float gz = std::clamp((z - dmn.z) / (dmx.z - dmn.z), 0.0f, 1.0f) *
                         static_cast<float>(deltaRows - 1);
        const int c0 = std::clamp(static_cast<int>(std::floor(gx)), 0,
                                  deltaCols - 2);
        const int r0 = std::clamp(static_cast<int>(std::floor(gz)), 0,
                                  deltaRows - 2);
        const float tx = std::clamp(gx - static_cast<float>(c0), 0.0f, 1.0f);
        const float tz = std::clamp(gz - static_cast<float>(r0), 0.0f, 1.0f);
        auto at = [&](int c, int r) {
            return deltaMeters[static_cast<std::size_t>(r) *
                                   static_cast<std::size_t>(deltaCols) +
                               static_cast<std::size_t>(c)];
        };
        const float a = at(c0, r0) * (1.0f - tx) + at(c0 + 1, r0) * tx;
        const float b = at(c0, r0 + 1) * (1.0f - tx) + at(c0 + 1, r0 + 1) * tx;
        return a * (1.0f - tz) + b * tz;
    };
    const std::vector<float> before = heights_;
    std::vector<float> sampledDelta(n, 0.0f);
    bool anyPositive = false;
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const std::size_t i = indexOf(col, row);
            const float d = sampleDelta(cellX(col), cellZ(row));
            if (!std::isfinite(d)) continue;
            sampledDelta[i] = d;
            if (d > 1.0e-5f) anyPositive = true;
        }
    }
    std::size_t layerIndex = std::numeric_limits<std::size_t>::max();
    if (anyPositive) {
        GeologicalLayer layer;
        layer.id = static_cast<std::uint32_t>(layers_.size());
        layer.name = sourceId.empty() ? "Hydrological Deposit" : sourceId;
        layer.sourceEventId = sourceId;
        layer.depositType = depositType;
        layer.material = geologicalClassForDeposit(depositType);
        layer.depositionTimeYears = elapsedTimeYears_;
        layer.depositionAgeMa = currentAgeMa_;
        layer.compactionFactor = 1.0f;
        layer.resistance = geologicalDepositResistance(depositType);
        layer.unconformityBelow = false;
        layer.thickness.assign(n, 0.0f);
        layer.initialThickness.assign(n, 0.0f);
        layers_.push_back(std::move(layer));
        layerIndex = layers_.size() - 1u;
    }
    for (int row = 0; row < rows_; ++row) {
        for (int col = 0; col < cols_; ++col) {
            const std::size_t i = indexOf(col, row);
            const float delta = sampledDelta[i];
            if (std::abs(delta) <= 1.0e-5f) continue;
            if (delta < 0.0f) {
                float remaining = -delta;
                for (std::size_t li = layers_.size(); li-- > 0;) {
                    if (remaining <= 1.0e-6f) break;
                    GeologicalLayer& layer = layers_[li];
                    if (layer.thickness.size() != n) continue;
                    const float take =
                        std::min(std::max(0.0f, layer.thickness[i]), remaining);
                    layer.thickness[i] -= take;
                    remaining -= take;
                }
                const float applied = -delta - remaining;
                heights_[i] += -applied;
                erosionDepth_[i] += applied;
            } else {
                if (layerIndex == std::numeric_limits<std::size_t>::max())
                    continue;
                GeologicalLayer& layer = layers_[layerIndex];
                layer.thickness[i] += delta;
                layer.initialThickness[i] += delta;
                heights_[i] += delta;
                depositionHeight_[i] += delta;
            }
        }
    }
    refreshDerived();
    GeologicalEventRecord record;
    record.id = sourceId.empty() ? "hydrological-evolution" : sourceId;
    record.label = "Hydrological landscape evolution";
    record.type = GeologicalEventType::HydraulicErosion;
    record.startTimeYears = elapsedTimeYears_;
    record.durationYears = 0.0;
    record.appliedFraction = 1.0;
    record.enabled = true;
    float minDelta = 0.0f;
    float maxDelta = 0.0f;
    std::size_t impacted = 0u;
    double pos = 0.0;
    double neg = 0.0;
    const double area =
        static_cast<double>(cellStepMeters_) * cellStepMeters_;
    for (std::size_t i = 0; i < n; ++i) {
        const float d = heights_[i] - before[i];
        if (std::abs(d) > 1.0e-4f) {
            ++impacted;
            minDelta = std::min(minDelta, d);
            maxDelta = std::max(maxDelta, d);
        }
        if (d > 0.0f) pos += static_cast<double>(d) * area;
        else neg += static_cast<double>(-d) * area;
    }
    record.impactedCells = impacted;
    record.minHeightDeltaMeters = minDelta;
    record.maxHeightDeltaMeters = maxDelta;
    record.erodedVolumeMeters3 = neg;
    record.depositedVolumeMeters3 = pos;
    record.createdLayerId =
        layerIndex == std::numeric_limits<std::size_t>::max()
            ? 0u
            : layers_[layerIndex].id;
    record.message = "Dynamic river/flood/delta hydrological deposits";
    eventRecords_.push_back(std::move(record));
    return true;
}
