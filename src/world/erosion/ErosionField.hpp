#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/erosion/ErosionConfig.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/erosion/ErosionSampleProvider.hpp"

class EnvironmentalField;
class HydrologyField;
class ErosionResistanceProvider;

// Deterministic, scene-local CPU landscape evolution model. It samples the
// selected terrain height surface and the existing EnvironmentalField /
// HydrologyField once into a world-space grid, then runs configured
// deterministic hydraulic, thermal, weathering, sediment-transport and
// deposition iterations while preserving the original heights separately.
// It does not replace the terrain renderer, mutate the source terrain or run
// per frame; an ErodedTerrainSurface consumes the resulting height grid
// through the existing conservative TerrainColumnGrid/SDF contract.
class ErosionField : public ErosionSampleProvider {
public:
    ErosionField();
    ErosionField(std::shared_ptr<const HeightFunction> terrain,
                 const EnvironmentalField* environmentField,
                 const HydrologyField* hydrologyField,
                 const BoundingBox& bounds, float waterLevelMeters,
                 const ErosionConfig& config,
                 const ErosionResistanceProvider* resistanceProvider = nullptr);

    bool valid() const { return valid_; }
    const ErosionConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return originalHeights_.size(); }

    bool sample(float x, float z, ErosionSample& out) const;
    bool sampleErosion(float x, float z, ErosionSample& out) const override { return sample(x, z, out); }
    bool sampleCell(std::size_t cellIndex, ErosionSample& out) const;

    float originalHeightAt(float x, float z) const;
    float erodedHeightAt(float x, float z) const;
    float heightDeltaAt(float x, float z) const;
    const std::vector<float>& originalHeights() const {
        return originalHeights_;
    }
    const std::vector<float>& erodedHeights() const { return finalHeights_; }

    int iterationsCompleted() const { return iterationsCompleted_; }
    double simulationMs() const { return simulationMs_; }
    double totalErodedVolumeMeters3() const { return totalErodedVolume_; }
    double totalDepositedVolumeMeters3() const { return totalDepositedVolume_; }
    double exportedSedimentVolumeMeters3() const { return exportedVolume_; }
    double heightMassBalanceError() const { return heightMassError_; }
    double sedimentAccountingError() const { return sedimentError_; }
    bool changedBounds(glm::vec2& minXZ, glm::vec2& maxXZ) const;
    std::size_t changedCellCount() const { return changedCells_; }
    std::size_t memoryBytes() const;

private:
    void build(std::shared_ptr<const HeightFunction> terrain,
               const EnvironmentalField* environmentField,
               const HydrologyField* hydrologyField,
               const ErosionResistanceProvider* resistanceProvider);

    ErosionConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 64.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;

    std::vector<float> originalHeights_;
    std::vector<float> finalHeights_;
    std::vector<float> initialSlope_;
    std::vector<float> finalSlope_;
    std::vector<float> erosionDepth_;
    std::vector<float> depositionHeight_;
    std::vector<float> hydraulicErosion_;
    std::vector<float> thermalErosion_;
    std::vector<float> thermalDeposition_;
    std::vector<float> weathering_;
    std::vector<float> riverIncision_;
    std::vector<float> alluvialDeposit_;
    std::vector<float> sedimentTransport_;
    std::vector<float> sedimentDeposited_;
    std::vector<float> geologicalResistance_;
    std::vector<float> rockExposure_;
    std::vector<float> soilDepth_;
    std::vector<float> soilErodibility_;
    std::vector<float> channelInfluence_;
    std::vector<float> hydrologicalInfluence_;
    std::vector<float> accumulation_;
    std::vector<float> relativeFlow_;
    std::vector<float> channelPotential_;
    std::vector<float> runoff_;
    std::vector<float> erosionPotential_;
    std::vector<std::uint8_t> flowDirection_;
    std::vector<std::uint8_t> layerId_;
    std::vector<std::uint8_t> channelMember_;
    std::vector<std::uint8_t> lake_;
    std::vector<std::uint8_t> ocean_;
    std::vector<std::uint8_t> wetland_;
    std::vector<std::uint8_t> exposedBedrock_;
    std::vector<std::uint8_t> depositionZone_;
    std::vector<std::uint8_t> activeRegion_;

    int iterationsCompleted_ = 0;
    double simulationMs_ = 0.0;
    double totalErodedVolume_ = 0.0;
    double totalDepositedVolume_ = 0.0;
    double exportedVolume_ = 0.0;
    double heightMassError_ = 0.0;
    double sedimentError_ = 0.0;
    std::size_t changedCells_ = 0;
    glm::vec2 changedMin_{0.0f};
    glm::vec2 changedMax_{0.0f};
    bool hasChangedBounds_ = false;
};
