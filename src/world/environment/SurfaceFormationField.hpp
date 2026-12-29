#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/SurfaceFormationConfig.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"

class EnvironmentalField;
class HydrologyField;
class ErosionField;
class ClimateField;
class ErosionSampleProvider;
class HydrologicalLandscapeProvider;

// Deterministic Phase 11 Stage F surface formation field. Combines existing
// geological/soil/exposure samples, hydrology, erosion/sediment and climate
// fields into bounded substrate/material/soil-property outputs. Pure CPU,
// read-only inputs, scene-local, O(1) bilinear sampling and regional rebuild.
class SurfaceFormationField {
public:
    SurfaceFormationField();
    SurfaceFormationField(
        std::shared_ptr<const EnvironmentalField> environment,
        std::shared_ptr<const HydrologyField> hydrology,
        std::shared_ptr<const ErosionField> erosion,
        std::shared_ptr<const ClimateField> climate,
        const BoundingBox& bounds, float waterLevelMeters,
        const SurfaceFormationConfig& config,
        const ErosionSampleProvider* erosionProvider = nullptr,
        const HydrologicalLandscapeProvider* hydrologicalProvider = nullptr);

    bool valid() const { return valid_; }
    const SurfaceFormationConfig& config() const { return config_; }
    const BoundingBox& bounds() const { return bounds_; }
    float waterLevelMeters() const { return waterLevel_; }
    float cellStepMeters() const { return step_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return cells_.size(); }

    bool sample(float x, float z, SurfaceFormationSample& out) const;
    bool sampleCell(std::size_t cellIndex,
                    SurfaceFormationSample& out) const;

    // Re-evaluates all cells inside an inclusive world XZ rectangle from the
    // existing source fields; deterministic and bit-identical to a full build
    // in that region. Rejects invalid/non-finite/out-of-bounds rectangles.
    bool rebuildRegion(float minX, float minZ, float maxX, float maxZ);

    float meanExposedRock() const { return meanExposedRock_; }
    float meanOrganicMatter() const { return meanOrganicMatter_; }
    float meanAlluvium() const { return meanAlluvium_; }
    std::array<float, kSurfaceSubstrateCount> substrateCoverage() const;
    std::size_t memoryBytes() const;

private:
    struct Cell {
        SurfaceFormationSample sample;
    };

    void build();
    void computeCell(std::size_t index, int col, int row);
    void recomputeSummaries();
    bool cellCoords(float x, float z, int& col, int& row, float& tx,
                    float& tz) const;
    std::size_t cellIndex(int col, int row) const {
        return static_cast<std::size_t>(row) * static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    float bilinear(const std::vector<float>& values, int col, int row,
                   float tx, float tz) const;
    std::size_t arrayOffset(int col, int row) const {
        return cellIndex(col, row);
    }

    SurfaceFormationConfig config_;
    BoundingBox bounds_;
    float waterLevel_ = 0.0f;
    float step_ = 128.0f;
    int cols_ = 0;
    int rows_ = 0;
    bool valid_ = false;

    std::shared_ptr<const EnvironmentalField> environment_;
    std::shared_ptr<const HydrologyField> hydrology_;
    std::shared_ptr<const ErosionField> erosion_;
    const ErosionSampleProvider* erosionProvider_ = nullptr;
    const HydrologicalLandscapeProvider* hydrologicalProvider_ = nullptr;
    std::shared_ptr<const ClimateField> climate_;

    std::vector<Cell> cells_;
    std::vector<float> exposedRock_;
    std::vector<float> soilDepth_;
    std::vector<float> soilFertility_;
    std::vector<float> moisture_;
    std::vector<float> wetness_;
    std::vector<float> organicMatter_;
    std::vector<float> alluvium_;
    std::vector<float> sand_;
    std::vector<float> gravel_;
    std::vector<float> clay_;
    std::vector<float> loam_;
    std::vector<float> forestSoilPotential_;
    std::vector<float> erosionDepth_;
    std::vector<float> depositionHeight_;
    std::vector<float> materialWeights_;

    float meanExposedRock_ = 0.0f;
    float meanOrganicMatter_ = 0.0f;
    float meanAlluvium_ = 0.0f;
    std::array<float, kSurfaceSubstrateCount> substrateCoverage_{};
};
