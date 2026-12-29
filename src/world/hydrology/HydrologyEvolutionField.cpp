#include "src/world/hydrology/HydrologyEvolutionField.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/erosion/ErosionSample.hpp"

namespace {
float clamp01(float value) {
    return std::isfinite(value) ? std::clamp(value, 0.0f, 1.0f) : 0.0f;
}
} // namespace

HydrologyEvolutionField::HydrologyEvolutionField() { config_.sanitize(); }

bool HydrologyEvolutionField::cellCoords(float x, float z, int& col, int& row,
                                         float& tx, float& tz) const {
    if (!valid_ || cols_ < 2 || rows_ < 2 || !std::isfinite(x) ||
        !std::isfinite(z)) {
        return false;
    }
    const glm::vec3 mn = bounds_.getMin();
    const glm::vec3 mx = bounds_.getMax();
    const float cx = std::clamp(x, mn.x, mx.x);
    const float cz = std::clamp(z, mn.z, mx.z);
    const float gx = (cx - mn.x) / std::max(step_, 1.0e-4f);
    const float gz = (cz - mn.z) / std::max(step_, 1.0e-4f);
    col = std::clamp(static_cast<int>(std::floor(gx)), 0, cols_ - 2);
    row = std::clamp(static_cast<int>(std::floor(gz)), 0, rows_ - 2);
    tx = std::clamp(gx - static_cast<float>(col), 0.0f, 1.0f);
    tz = std::clamp(gz - static_cast<float>(row), 0.0f, 1.0f);
    return true;
}

float HydrologyEvolutionField::bilinear(const std::vector<float>& values,
                                        int col, int row, float tx,
                                        float tz) const {
    if (values.size() != heights_.size()) return 0.0f;
    auto at = [&](int c, int r) {
        return values[indexOf(c, r)];
    };
    const float a = at(col, row) * (1.0f - tx) + at(col + 1, row) * tx;
    const float b =
        at(col, row + 1) * (1.0f - tx) + at(col + 1, row + 1) * tx;
    return a * (1.0f - tz) + b * tz;
}

float HydrologyEvolutionField::heightAt(float x, float z) const {
    if (!valid_) return 0.0f;
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return waterLevel_;
    return bilinear(heights_, col, row, tx, tz);
}

bool HydrologyEvolutionField::sample(float x, float z,
                                     HydrologyEvolutionSample& out) const {
    out = HydrologyEvolutionSample{};
    int col = 0, row = 0;
    float tx = 0.0f, tz = 0.0f;
    if (!cellCoords(x, z, col, row, tx, tz)) return false;
    const int nearestCol = std::clamp(
        static_cast<int>(std::lround((std::clamp(x, bounds_.getMin().x,
                                                 bounds_.getMax().x) -
                                      bounds_.getMin().x) /
                                     std::max(step_, 1.0e-4f))),
        0, cols_ - 1);
    const int nearestRow = std::clamp(
        static_cast<int>(std::lround((std::clamp(z, bounds_.getMin().z,
                                                 bounds_.getMax().z) -
                                      bounds_.getMin().z) /
                                     std::max(step_, 1.0e-4f))),
        0, rows_ - 1);
    const std::size_t ni = indexOf(nearestCol, nearestRow);
    out.valid = true;
    out.elevationMeters = bilinear(heights_, col, row, tx, tz);
    out.initialElevationMeters = bilinear(initialHeights_, col, row, tx, tz);
    out.channel = channelMask_[ni] != 0u;
    out.channelWidthMeters = bilinear(channelWidth_, col, row, tx, tz);
    out.channelDepthMeters = bilinear(channelDepth_, col, row, tx, tz);
    out.channelMigrationMeters =
        bilinear(channelMigration_, col, row, tx, tz);
    out.flowAccumulationMeters2 =
        bilinear(flowAccumulation_, col, row, tx, tz);
    out.flowDirection = flowDirection_[ni];
    out.dischargeProxy = bilinear(channelDischarge_, col, row, tx, tz);
    out.slope = bilinear(slope_, col, row, tx, tz);
    out.streamPower = bilinear(streamPower_, col, row, tx, tz);
    out.sedimentConcentration =
        bilinear(sedimentConcentration_, col, row, tx, tz);
    out.sedimentLoad = bilinear(sedimentLoad_, col, row, tx, tz);
    out.erosionDepthMeters = bilinear(erosionDepth_, col, row, tx, tz);
    out.depositionHeightMeters =
        bilinear(depositionHeight_, col, row, tx, tz);
    out.pointBarThicknessMeters =
        bilinear(pointBarThickness_, col, row, tx, tz);
    out.floodDepositThicknessMeters =
        bilinear(floodDepositThickness_, col, row, tx, tz);
    out.deltaDepositThicknessMeters =
        bilinear(deltaDepositThickness_, col, row, tx, tz);
    out.lakeDepositThicknessMeters =
        bilinear(lakeDepositThickness_, col, row, tx, tz);
    out.alluvialThicknessMeters =
        bilinear(alluvialThickness_, col, row, tx, tz);
    out.floodExtent = bilinear(floodExtent_, col, row, tx, tz);
    out.floodDepthMeters = bilinear(floodDepth_, col, row, tx, tz);
    out.floodFrequency = bilinear(floodFrequency_, col, row, tx, tz);
    out.floodplainExtent = bilinear(floodplainExtent_, col, row, tx, tz);
    out.floodplainSoil = bilinear(floodplainSoil_, col, row, tx, tz);
    out.leveeHeightMeters = bilinear(leveeHeight_, col, row, tx, tz);
    out.groundwaterDepthMeters =
        bilinear(groundwaterDepth_, col, row, tx, tz);
    out.waterTableElevationMeters =
        bilinear(waterTableElevation_, col, row, tx, tz);
    out.saturatedSoil = bilinear(saturatedSoil_, col, row, tx, tz);
    out.seasonalWaterTableOffsetMeters =
        bilinear(seasonalWaterTableOffset_, col, row, tx, tz);
    out.wetlandSuitability = bilinear(wetlandSuitability_, col, row, tx, tz);
    out.soilMoisture = bilinear(soilMoisture_, col, row, tx, tz);
    out.waterRetention = bilinear(waterRetention_, col, row, tx, tz);
    out.drainage = bilinear(drainage_, col, row, tx, tz);
    out.lakeDepthMeters = bilinear(lakeDepth_, col, row, tx, tz);
    out.lakeWaterLevelMeters = bilinear(lakeWaterLevel_, col, row, tx, tz);
    out.deltaThicknessMeters = bilinear(deltaThickness_, col, row, tx, tz);
    out.deltaProgradationMeters =
        bilinear(deltaProgradation_, col, row, tx, tz);
    out.lake = lakeMask_[ni] != 0u;
    out.wetland = wetlandMask_[ni] != 0u;
    out.delta = deltaMask_[ni] > 0.05f;
    out.floodplain = out.floodplainExtent > 0.15f;
    out.waterfall = waterfallMask_[ni] != 0u;
    out.channelId = channelIdGrid_[ni];
    out.lakeId = lakeIdGrid_[ni];
    out.deltaLobeId = deltaLobeGrid_[ni];
    out.grainFractions = grainFractions_[ni];
    out.provenanceClass =
        static_cast<GeologicalClass>(provenanceClass_[ni]);
    out.provenanceLayerId = provenanceLayer_[ni];
    out.provenanceResistance = provenanceResistance_[ni];
    return true;
}

bool HydrologyEvolutionField::sampleSediment(
    float x, float z, HydrologySedimentSample& out) const {
    out = HydrologySedimentSample{};
    HydrologyEvolutionSample s;
    if (!sample(x, z, s)) return false;
    out.valid = true;
    out.concentration = s.sedimentConcentration;
    out.transportCapacity = s.streamPower * config_.sedimentTransport;
    out.suspendedLoad = s.sedimentLoad;
    out.depositionThicknessMeters = s.depositionHeightMeters;
    out.erosionDepthMeters = s.erosionDepthMeters;
    out.pointBarThicknessMeters = s.pointBarThicknessMeters;
    out.floodDepositThicknessMeters = s.floodDepositThicknessMeters;
    out.deltaDepositThicknessMeters = s.deltaDepositThicknessMeters;
    out.lakeDepositThicknessMeters = s.lakeDepositThicknessMeters;
    out.grainFractions = s.grainFractions;
    out.provenanceClass = s.provenanceClass;
    out.provenanceLayerId = s.provenanceLayerId;
    out.provenanceResistance = s.provenanceResistance;
    return true;
}

bool HydrologyEvolutionField::sampleHydrologicalLandscape(
    float x, float z, float elevationMeters,
    HydrologicalLandscapeSample& out) const {
    out = HydrologicalLandscapeSample{};
    HydrologyEvolutionSample s;
    if (!sample(x, z, s)) return false;
    out.valid = true;
    out.wetland = s.wetland;
    out.floodplain = s.floodplain;
    out.delta = s.delta;
    out.channel = s.channel;
    out.surfaceMoisture = clamp01(s.soilMoisture);
    out.groundwaterDepthMeters = std::max(0.0f, s.groundwaterDepthMeters);
    out.waterTableElevationMeters = s.waterTableElevationMeters;
    out.saturatedSoil = clamp01(s.saturatedSoil);
    out.seasonalWaterTableOffsetMeters =
        s.seasonalWaterTableOffsetMeters;
    out.wetlandSuitability = clamp01(s.wetlandSuitability);
    out.floodExtent = clamp01(s.floodExtent);
    out.floodDepthMeters = std::max(0.0f, s.floodDepthMeters);
    out.floodFrequency = clamp01(s.floodFrequency);
    out.floodplainSoil = clamp01(s.floodplainSoil);
    out.alluvialThicknessMeters =
        std::max(0.0f, s.alluvialThicknessMeters);
    out.sedimentDepositionMeters =
        std::max(0.0f, s.depositionHeightMeters);
    out.pointBarDepositionMeters =
        std::max(0.0f, s.pointBarThicknessMeters);
    out.deltaThicknessMeters = std::max(0.0f, s.deltaThicknessMeters);
    out.leveeHeightMeters = std::max(0.0f, s.leveeHeightMeters);
    out.soilFertilityBoost = clamp01(
        0.45f * s.floodplainSoil + 0.30f * s.wetlandSuitability +
        0.25f * clamp01(s.alluvialThicknessMeters / 2.0f));
    out.erosionSusceptibility = clamp01(
        0.35f * s.floodFrequency + 0.25f * s.saturatedSoil +
        0.20f * (1.0f - s.drainage) + 0.20f * s.erosionDepthMeters /
            std::max(1.0f, s.erosionDepthMeters + 2.0f));
    // Channel proximity is derived from channel/floodplain fields in sample;
    // use discharge/floodplain as deterministic proxy here.
    out.channelProximity = clamp01(
        std::max(0.75f * s.floodplainExtent,
                 s.channel ? 1.0f
                           : s.channelWidthMeters > 0.0f ? 0.65f : 0.0f));
    out.channelWidthMeters = s.channelWidthMeters;
    out.bankErosion = clamp01(
        s.channelMigrationMeters / std::max(step_, 1.0f));
    out.waterRetention = clamp01(s.waterRetention);
    out.drainage = clamp01(s.drainage);
    out.lakeDepthMeters = std::max(0.0f, s.lakeDepthMeters);
    out.deltaProgradationMeters =
        std::max(0.0f, s.deltaProgradationMeters);
    out.gravelFraction = s.grainFractions[0];
    out.sandFraction = s.grainFractions[1];
    out.siltFraction = s.grainFractions[2];
    out.clayFraction = s.grainFractions[3];
    out.provenanceClass = s.provenanceClass;
    out.provenanceLayerId = s.provenanceLayerId;
    out.provenanceResistance = s.provenanceResistance;
    (void)elevationMeters;
    return true;
}

bool HydrologyEvolutionField::sampleErosion(float x, float z,
                                            ErosionSample& out) const {
    out = ErosionSample{};
    HydrologyEvolutionSample s;
    if (!sample(x, z, s)) return false;
    out = ErosionSample{};
    out.valid = true;
    out.initialHeightMeters = s.initialElevationMeters;
    out.finalHeightMeters = s.elevationMeters;
    out.deltaHeightMeters = s.elevationMeters - s.initialElevationMeters;
    out.netHeightChangeMeters = out.deltaHeightMeters;
    out.erosionDepthMeters = s.erosionDepthMeters;
    out.depositionHeightMeters = s.depositionHeightMeters;
    out.hydraulicErosionMeters = s.erosionDepthMeters;
    out.thermalErosionMeters = 0.0f;
    out.thermalDepositionMeters = 0.0f;
    out.weatheringMeters = 0.0f;
    out.riverIncisionMeters = s.channel ? s.erosionDepthMeters : 0.0f;
    out.alluvialDepositMeters = s.alluvialThicknessMeters;
    out.sedimentTransportPotential = s.sedimentLoad;
    out.sedimentDeposited = s.depositionHeightMeters;
    out.geologicalResistance = s.provenanceResistance;
    out.rockExposure = clamp01(1.0f - s.alluvialThicknessMeters);
    out.soilDepthMeters = std::max(0.0f, s.alluvialThicknessMeters);
    out.slope = s.slope;
    out.initialSlope = s.slope;
    out.channelInfluence = s.channel ? 1.0f : s.floodplainExtent;
    out.hydrologicalInfluence = clamp01(s.floodExtent + s.wetlandSuitability);
    out.geologicalLayerId = s.provenanceLayerId;
    out.exposedBedrock = s.alluvialThicknessMeters < 0.15f ? 1u : 0u;
    out.channelMember = s.channel;
    out.depositionZone = s.depositionHeightMeters > 0.01f;
    return true;
}

std::size_t HydrologyEvolutionField::memoryBytes() const {
    auto bytes = [](const std::vector<float>& v) {
        return v.capacity() * sizeof(float);
    };
    auto bytes8 = [](const std::vector<std::uint8_t>& v) {
        return v.capacity() * sizeof(std::uint8_t);
    };
    auto bytes32 = [](const std::vector<std::uint32_t>& v) {
        return v.capacity() * sizeof(std::uint32_t);
    };
    std::size_t total = sizeof(*this);
    const std::vector<const std::vector<float>*> floatFields{
        &initialHeights_, &heights_, &channelWidth_, &channelDepth_,
        &channelDischarge_, &flowAccumulation_, &slope_, &streamPower_,
        &sedimentConcentration_, &sedimentLoad_, &channelMigration_,
        &erosionDepth_, &depositionHeight_, &pointBarThickness_,
        &floodDepositThickness_, &deltaDepositThickness_,
        &lakeDepositThickness_, &alluvialThickness_, &floodExtent_,
        &floodDepth_, &floodFrequency_, &floodplainExtent_,
        &floodplainSoil_, &leveeHeight_, &groundwaterDepth_,
        &waterTableElevation_, &saturatedSoil_, &seasonalWaterTableOffset_,
        &wetlandSuitability_, &soilMoisture_, &waterRetention_, &drainage_,
        &lakeDepth_, &lakeWaterLevel_, &deltaMask_, &deltaThickness_,
        &deltaProgradation_, &provenanceResistance_};
    for (const std::vector<float>* v : floatFields) total += bytes(*v);
    const std::vector<const std::vector<std::uint8_t>*> byteFields{
        &channelMask_, &flowDirection_, &wetlandMask_, &lakeMask_,
        &provenanceClass_, &provenanceLayer_, &waterfallMask_};
    for (const std::vector<std::uint8_t>* v : byteFields) total += bytes8(*v);
    total += bytes32(lakeIdGrid_) + bytes32(deltaLobeGrid_) +
             bytes32(channelIdGrid_);
    total += grainFractions_.capacity() *
             sizeof(std::array<float, 4>);
    for (const HydrologyRiverSegment& segment : channels_)
        total += sizeof(segment) + segment.points.capacity() *
                                        sizeof(HydrologyRiverPoint);
    for (const HydrologyLakeState& lake : lakes_)
        total += sizeof(lake) + lake.shoreline.capacity() *
                                     sizeof(glm::vec2) +
                 lake.cells.capacity() * sizeof(std::uint32_t);
    total += waterfalls_.capacity() * sizeof(HydrologyWaterfall);
    for (const HydrologyDeltaLobe& delta : deltas_)
        total += sizeof(delta) +
                 delta.distributaryIds.capacity() * sizeof(std::uint32_t);
    total += history_.capacity() * sizeof(HydrologyEvolutionHistoryEntry);
    return total;
}
