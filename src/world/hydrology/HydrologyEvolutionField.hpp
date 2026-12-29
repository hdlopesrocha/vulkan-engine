#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/HydrologicalLandscapeProvider.hpp"
#include "src/world/erosion/ErosionSampleProvider.hpp"
#include "src/world/hydrology/HydrologyDeltaLobe.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionHistoryEntry.hpp"
#include "src/world/hydrology/HydrologyEvolutionSample.hpp"
#include "src/world/hydrology/HydrologyLakeState.hpp"
#include "src/world/hydrology/HydrologyRiverSegment.hpp"
#include "src/world/hydrology/HydrologySedimentBudget.hpp"
#include "src/world/hydrology/HydrologySedimentSample.hpp"
#include "src/world/hydrology/HydrologyWaterfall.hpp"

class HydrologyEvolutionSimulator;
struct HydrologyEvolutionSimulatorImpl;

// Immutable result field of deterministic dynamic hydrological landscape
// evolution: evolved terrain grid, dynamic river network/meander geometry,
// lakes/oxbows, waterfalls/knickpoints, delta lobes, flood/floodplain/soil/
// groundwater/wetland/sediment fields, history and conservation accounting.
// Implements existing provider interfaces for environment/surface formation
// and erosion sampling; no GPU resources.
class HydrologyEvolutionField : public HydrologicalLandscapeProvider,
                                public ErosionSampleProvider {
public:
    HydrologyEvolutionField();
    bool valid() const { return valid_; }
    const HydrologyEvolutionConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return heights_.size(); }
    float waterLevelMeters() const { return waterLevel_; }
    double simulationYears() const { return currentTimeYears_; }
    int stepsCompleted() const { return stepsCompleted_; }
    int totalSteps() const { return totalSteps_; }
    double effectiveTimeStepYears() const { return effectiveStepYears_; }

    const std::vector<float>& initialHeights() const { return initialHeights_; }
    const std::vector<float>& heights() const { return heights_; }
    const std::vector<HydrologyRiverSegment>& channels() const {
        return channels_;
    }
    const std::vector<HydrologyLakeState>& lakes() const { return lakes_; }
    const std::vector<HydrologyWaterfall>& waterfalls() const {
        return waterfalls_;
    }
    const std::vector<HydrologyDeltaLobe>& deltas() const { return deltas_; }
    const std::vector<HydrologyEvolutionHistoryEntry>& history() const {
        return history_;
    }
    const HydrologySedimentBudget& sedimentBudget() const { return budget_; }

    float heightAt(float x, float z) const;
    bool sample(float x, float z, HydrologyEvolutionSample& out) const;
    bool sampleSediment(float x, float z, HydrologySedimentSample& out) const;
    bool sampleHydrologicalLandscape(
        float x, float z, float elevationMeters,
        HydrologicalLandscapeSample& out) const override;
    bool sampleErosion(float x, float z, ErosionSample& out) const override;
    std::size_t memoryBytes() const;

private:
    friend class HydrologyEvolutionSimulator;
    friend struct HydrologyEvolutionSimulatorImpl;
    bool cellCoords(float x, float z, int& col, int& row, float& tx,
                    float& tz) const;
    std::size_t indexOf(int col, int row) const {
        return static_cast<std::size_t>(row) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    float bilinear(const std::vector<float>& values, int col, int row,
                   float tx, float tz) const;

    bool valid_ = false;
    HydrologyEvolutionConfig config_;
    BoundingBox bounds_;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    float waterLevel_ = 0.0f;
    double currentTimeYears_ = 0.0;
    double effectiveStepYears_ = 0.0;
    int stepsCompleted_ = 0;
    int totalSteps_ = 0;

    std::vector<float> initialHeights_;
    std::vector<float> heights_;
    std::vector<std::uint8_t> channelMask_;
    std::vector<float> channelWidth_;
    std::vector<float> channelDepth_;
    std::vector<float> channelDischarge_;
    std::vector<float> flowAccumulation_;
    std::vector<std::uint8_t> flowDirection_;
    std::vector<float> slope_;
    std::vector<float> streamPower_;
    std::vector<float> sedimentConcentration_;
    std::vector<float> sedimentLoad_;
    std::vector<float> channelMigration_;
    std::vector<float> erosionDepth_;
    std::vector<float> depositionHeight_;
    std::vector<float> pointBarThickness_;
    std::vector<float> floodDepositThickness_;
    std::vector<float> deltaDepositThickness_;
    std::vector<float> lakeDepositThickness_;
    std::vector<float> alluvialThickness_;
    std::vector<float> floodExtent_;
    std::vector<float> floodDepth_;
    std::vector<float> floodFrequency_;
    std::vector<float> floodplainExtent_;
    std::vector<float> floodplainSoil_;
    std::vector<float> leveeHeight_;
    std::vector<float> groundwaterDepth_;
    std::vector<float> waterTableElevation_;
    std::vector<float> saturatedSoil_;
    std::vector<float> seasonalWaterTableOffset_;
    std::vector<float> wetlandSuitability_;
    std::vector<float> soilMoisture_;
    std::vector<float> waterRetention_;
    std::vector<float> drainage_;
    std::vector<std::uint8_t> wetlandMask_;
    std::vector<std::uint8_t> lakeMask_;
    std::vector<float> lakeDepth_;
    std::vector<float> lakeWaterLevel_;
    std::vector<std::uint32_t> lakeIdGrid_;
    std::vector<float> deltaMask_;
    std::vector<float> deltaThickness_;
    std::vector<float> deltaProgradation_;
    std::vector<std::uint32_t> deltaLobeGrid_;
    std::vector<std::array<float, 4>> grainFractions_;
    std::vector<std::uint8_t> provenanceClass_;
    std::vector<std::uint8_t> provenanceLayer_;
    std::vector<float> provenanceResistance_;
    std::vector<std::uint32_t> channelIdGrid_;
    std::vector<std::uint8_t> waterfallMask_;

    std::vector<HydrologyRiverSegment> channels_;
    std::vector<HydrologyLakeState> lakes_;
    std::vector<HydrologyWaterfall> waterfalls_;
    std::vector<HydrologyDeltaLobe> deltas_;
    std::vector<HydrologyEvolutionHistoryEntry> history_;
    HydrologySedimentBudget budget_;
};
