#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Lightweight CPU-stage profiling for the Clothes Lab. Stages measure real
// CPU work in the clothing pipeline (fitting, deformation, clearance,
// materials, catalogue filtering, preview/serialization/render packing/SDF
// evaluation). GPU timings are not estimated here; the benchmark script and
// renderer profiling infrastructure report GPU metrics separately.
enum class ClothesLabProfileStage : uint32_t {
    MeasurementExtraction = 0,
    Fitting,
    Deformation,
    OutfitDependencyUpdate,
    InterGarmentClearance,
    MaterialResolution,
    OutfitSerialization,
    CatalogueFilter,
    PreviewGeneration,
    RenderPacking,
    SdfEvaluation,
    Count
};

inline constexpr size_t kClothesLabProfileStageCount =
    static_cast<size_t>(ClothesLabProfileStage::Count);

struct ClothesLabStageTiming {
    uint64_t calls = 0;
    double totalMs = 0.0;
    double lastMs = 0.0;
    double maxMs = 0.0;
};

const char* clothesLabProfileStageKey(ClothesLabProfileStage stage);
const char* clothesLabProfileStageDisplayName(ClothesLabProfileStage stage);

class ClothesLabProfiler {
public:
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }
    void reset();
    void record(ClothesLabProfileStage stage, double milliseconds);
    const ClothesLabStageTiming& stage(ClothesLabProfileStage stage) const;
    std::array<ClothesLabStageTiming, kClothesLabProfileStageCount>
        snapshot() const {
        return stages_;
    }
    double totalMs() const;
    uint64_t totalCalls() const;

private:
    bool enabled_ = true;
    std::array<ClothesLabStageTiming, kClothesLabProfileStageCount> stages_{};
};
