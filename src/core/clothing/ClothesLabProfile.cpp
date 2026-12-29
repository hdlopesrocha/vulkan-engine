#include "src/core/clothing/ClothesLabProfile.hpp"

#include <cmath>

const char* clothesLabProfileStageKey(ClothesLabProfileStage stage) {
    switch (stage) {
        case ClothesLabProfileStage::MeasurementExtraction:
            return "measurement_extraction";
        case ClothesLabProfileStage::Fitting: return "fitting";
        case ClothesLabProfileStage::Deformation: return "deformation";
        case ClothesLabProfileStage::OutfitDependencyUpdate:
            return "outfit_dependency_update";
        case ClothesLabProfileStage::InterGarmentClearance:
            return "inter_garment_clearance";
        case ClothesLabProfileStage::MaterialResolution:
            return "material_resolution";
        case ClothesLabProfileStage::OutfitSerialization:
            return "outfit_serialization";
        case ClothesLabProfileStage::CatalogueFilter: return "catalogue_filter";
        case ClothesLabProfileStage::PreviewGeneration:
            return "preview_generation";
        case ClothesLabProfileStage::RenderPacking: return "render_packing";
        case ClothesLabProfileStage::SdfEvaluation: return "sdf_evaluation";
        case ClothesLabProfileStage::Count: break;
    }
    return "unknown";
}

const char* clothesLabProfileStageDisplayName(ClothesLabProfileStage stage) {
    switch (stage) {
        case ClothesLabProfileStage::MeasurementExtraction:
            return "Measurement Extraction";
        case ClothesLabProfileStage::Fitting: return "Garment Fitting";
        case ClothesLabProfileStage::Deformation: return "Garment Deformation";
        case ClothesLabProfileStage::OutfitDependencyUpdate:
            return "Outfit Dependency Update";
        case ClothesLabProfileStage::InterGarmentClearance:
            return "Inter-Garment Clearance";
        case ClothesLabProfileStage::MaterialResolution:
            return "Material Resolution";
        case ClothesLabProfileStage::OutfitSerialization:
            return "Outfit Serialization";
        case ClothesLabProfileStage::CatalogueFilter:
            return "Catalogue Filtering";
        case ClothesLabProfileStage::PreviewGeneration:
            return "Preview Generation";
        case ClothesLabProfileStage::RenderPacking: return "Render Packing";
        case ClothesLabProfileStage::SdfEvaluation: return "SDF Evaluation";
        case ClothesLabProfileStage::Count: break;
    }
    return "Unknown";
}

void ClothesLabProfiler::reset() {
    for (ClothesLabStageTiming& timing : stages_) timing = ClothesLabStageTiming{};
}

void ClothesLabProfiler::record(ClothesLabProfileStage stage,
                                double milliseconds) {
    if (!enabled_) return;
    const size_t index = static_cast<size_t>(stage);
    if (index >= stages_.size()) return;
    if (!std::isfinite(milliseconds) || milliseconds < 0.0) milliseconds = 0.0;
    ClothesLabStageTiming& timing = stages_[index];
    ++timing.calls;
    timing.lastMs = milliseconds;
    timing.totalMs += milliseconds;
    if (milliseconds > timing.maxMs) timing.maxMs = milliseconds;
}

const ClothesLabStageTiming& ClothesLabProfiler::stage(
    ClothesLabProfileStage stage) const {
    static const ClothesLabStageTiming kZero;
    const size_t index = static_cast<size_t>(stage);
    return index < stages_.size() ? stages_[index] : kZero;
}

double ClothesLabProfiler::totalMs() const {
    double total = 0.0;
    for (const ClothesLabStageTiming& timing : stages_)
        total += timing.totalMs;
    return total;
}

uint64_t ClothesLabProfiler::totalCalls() const {
    uint64_t calls = 0;
    for (const ClothesLabStageTiming& timing : stages_)
        calls += timing.calls;
    return calls;
}
