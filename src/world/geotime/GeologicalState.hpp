#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/environment/GeologicalExposureProvider.hpp"
#include "src/world/erosion/ErosionResistanceProvider.hpp"
#include "src/world/erosion/ErosionSampleProvider.hpp"
#include "src/world/geotime/GeologicalColumnSample.hpp"
#include "src/world/geotime/GeologicalEventRecord.hpp"
#include "src/world/geotime/GeologicalFault.hpp"
#include "src/world/geotime/GeologicalFold.hpp"
#include "src/world/geotime/GeologicalLayer.hpp"
#include "src/world/geotime/GeologicalSample.hpp"
#include "src/world/geotime/GeologicalSeaLevelRecord.hpp"
#include "src/world/geotime/GeologicalRockPropertiesProvider.hpp"
#include "src/world/geotime/GeologicalRegionProfile.hpp"
#include "src/world/geotime/GeologicalSedimentBudget.hpp"

class GeologicalTimeMachine;

// Deterministic simulated geological state: terrain elevation grid, erosion/
// deposition/tectonic/glacial/coastal/volcanic fields, chronological strata,
// folds/faults, sea-level history and compact event records. It implements
// the existing erosion resistance/sample and environment exposure interfaces
// so the existing ErosionField, EnvironmentalField and SurfaceFormation stage
// consume actual simulated geology without a parallel dependency cycle.
class GeologicalState : public ErosionResistanceProvider,
                         public ErosionSampleProvider,
                         public GeologicalExposureProvider,
                         public GeologicalRockPropertiesProvider {
public:
    GeologicalState();

    bool valid() const { return valid_; }
    const BoundingBox& bounds() const { return bounds_; }
    float cellStepMeters() const { return cellStepMeters_; }
    int gridWidth() const { return cols_; }
    int gridHeight() const { return rows_; }
    std::size_t cellCount() const { return heights_.size(); }
    float waterLevelMeters() const { return waterLevelMeters_; }
    float initialSeaLevelMeters() const { return initialSeaLevelMeters_; }
    float seaLevelMeters() const { return seaLevelMeters_; }
    double elapsedTimeYears() const { return elapsedTimeYears_; }
    double currentAgeMa() const { return currentAgeMa_; }

    const std::vector<float>& initialHeights() const { return initialHeights_; }
    const std::vector<float>& heights() const { return heights_; }
    const std::vector<float>& upliftField() const { return uplift_; }
    const std::vector<float>& subsidenceField() const { return subsidence_; }
    const std::vector<float>& foldingField() const { return folding_; }
    const std::vector<float>& faultDisplacementField() const {
        return faultDisplacement_;
    }
    const std::vector<float>& erosionDepthField() const {
        return erosionDepth_;
    }
    const std::vector<float>& depositionHeightField() const {
        return depositionHeight_;
    }
    const std::vector<float>& hydraulicErosionField() const {
        return hydraulicErosion_;
    }
    const std::vector<float>& thermalErosionField() const {
        return thermalErosion_;
    }
    const std::vector<float>& weatheringField() const { return weathering_; }
    const std::vector<float>& riverIncisionField() const {
        return riverIncision_;
    }
    const std::vector<float>& glacialErosionField() const {
        return glacialErosion_;
    }
    const std::vector<float>& glacialDepositionField() const {
        return glacialDeposition_;
    }
    const std::vector<float>& moraineField() const { return moraine_; }
    const std::vector<float>& glacierThicknessField() const {
        return glacierThickness_;
    }
    const std::vector<float>& glacierExtentField() const {
        return glacierExtent_;
    }
    const std::vector<float>& coastalErosionField() const {
        return coastalErosion_;
    }
    const std::vector<float>& coastalDepositionField() const {
        return coastalDeposition_;
    }
    const std::vector<float>& volcanicDepositField() const {
        return volcanicDeposit_;
    }
    const std::vector<float>& resistanceField() const { return resistance_; }
    const std::vector<float>& erosionRateScaleField() const {
        return erosionRateScale_;
    }
    const std::vector<float>& exposedRockField() const {
        return exposedRock_;
    }
    const std::vector<float>& soilDepthField() const { return soilDepth_; }
    const std::vector<float>& sedimentThicknessField() const {
        return sedimentThickness_;
    }

    const std::vector<GeologicalLayer>& layers() const { return layers_; }
    const std::vector<GeologicalFold>& folds() const { return folds_; }
    const std::vector<GeologicalFault>& faults() const { return faults_; }
    const std::vector<GeologicalEventRecord>& eventRecords() const {
        return eventRecords_;
    }
    const std::vector<GeologicalSeaLevelRecord>& seaLevelHistory() const {
        return seaLevelHistory_;
    }

    float heightAt(float x, float z) const;
    bool sample(float x, float z, GeologicalSample& out) const;
    bool sampleColumn(float x, float z, GeologicalColumnSample& out,
                      float bottomOffsetMeters = 256.0f) const;
    bool sampleAtElevation(float x, float z, float elevationMeters,
                           GeologicalLayerSample& out) const;
    float resistanceAt(float x, float z) const;
    float fractureIntensityAt(float x, float z) const;
    std::size_t memoryBytes() const;

    // Existing erosion resistance provider: higher resistance -> less erosion,
    // higher erosionRateScale -> more erosion/deposition susceptibility.
    float geologicalResistanceMultiplier(float x, float z) const override;
    float erosionRateScale(float x, float z) const override;

    // Existing erosion metadata provider used by SurfaceFormationField.
    bool sampleErosion(float x, float z, ErosionSample& out) const override;

    // Existing environment geological/soil exposure provider.
    bool sampleGeologicalExposure(
        float x, float z, float elevationMeters,
        GeologicalExposureSample& out) const override;

    // Geological rock/lithology properties at a world point/elevation.
    bool sampleRockProperties(float x, float z, float elevationMeters,
                              GeologicalRockSample& out) const override;
    // Approximate sediment removed/transported/deposited/retained/exported.
    GeologicalSedimentBudget sedimentBudget() const;
    // Compact regional geological descriptor (no grid copy).
    GeologicalRegionProfile regionProfile(const BoundingBox& region) const;

    // Returns max |height difference| (metres) and identicalStratigraphy flag
    // between two states with compatible grids (useful for age comparison).
    double maxHeightDifference(const GeologicalState& other) const;
    bool sameLayers(const GeologicalState& other) const;

    // Applies a world-space height-delta grid from external hydrological
    // evolution (dynamic river/flood/delta/lake processes): negative deltas
    // erode youngest layers/substrate, positive deltas add a chronological
    // deposit layer, updating height/erosion/deposition/strata and derived
    // exposure/provenance fields. Returns false for invalid inputs/grids.
    bool applySurfaceDeltaField(const BoundingBox& deltaBounds, int deltaCols,
                                int deltaRows,
                                const std::vector<float>& deltaMeters,
                                const std::string& sourceId,
                                GeologicalDepositType depositType);

private:
    friend class GeologicalTimeMachine;

    void allocate(const BoundingBox& bounds, float step, int cols, int rows);
    void refreshDerived();
    bool cellCoords(float x, float z, int& col, int& row, float& tx,
                    float& tz) const;
    std::size_t indexOf(int col, int row) const {
        return static_cast<std::size_t>(row) *
                   static_cast<std::size_t>(cols_) +
               static_cast<std::size_t>(col);
    }
    float bilinear(const std::vector<float>& values, int col, int row,
                   float tx, float tz) const;
    float cellX(int col) const;
    float cellZ(int row) const;
    float layerThicknessAt(const GeologicalLayer& layer, int col, int row,
                           float tx, float tz) const;

    bool valid_ = false;
    BoundingBox bounds_;
    float cellStepMeters_ = 256.0f;
    int cols_ = 0;
    int rows_ = 0;
    float waterLevelMeters_ = 0.0f;
    float initialSeaLevelMeters_ = 0.0f;
    float seaLevelMeters_ = 0.0f;
    double elapsedTimeYears_ = 0.0;
    double currentAgeMa_ = 0.0;

    std::vector<float> initialHeights_;
    std::vector<float> heights_;
    std::vector<float> uplift_;
    std::vector<float> subsidence_;
    std::vector<float> folding_;
    std::vector<float> faultDisplacement_;
    std::vector<float> erosionDepth_;
    std::vector<float> depositionHeight_;
    std::vector<float> hydraulicErosion_;
    std::vector<float> thermalErosion_;
    std::vector<float> weathering_;
    std::vector<float> riverIncision_;
    std::vector<float> glacialErosion_;
    std::vector<float> glacialDeposition_;
    std::vector<float> moraine_;
    std::vector<float> glacierThickness_;
    std::vector<float> glacierExtent_;
    std::vector<float> coastalErosion_;
    std::vector<float> coastalDeposition_;
    std::vector<float> volcanicDeposit_;
    std::vector<float> resistance_;
    std::vector<float> erosionRateScale_;
    std::vector<float> exposedRock_;
    std::vector<float> soilDepth_;
    std::vector<float> sedimentThickness_;
    std::vector<float> fracture_;
    std::vector<float> precipitationFactor_;
    std::vector<float> temperatureFactor_;
    std::vector<float> vegetationFactor_;
    std::vector<std::uint32_t> surfaceLayerIndex_;
    float eventResistanceScale_ = 1.0f;
    float eventErosionRateScale_ = 1.0f;

    std::vector<GeologicalLayer> layers_;
    std::vector<GeologicalFold> folds_;
    std::vector<GeologicalFault> faults_;
    std::vector<GeologicalEventRecord> eventRecords_;
    std::vector<GeologicalSeaLevelRecord> seaLevelHistory_;
};
