#pragma once

#include <functional>

#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/ui/widgets/Widget.hpp"

// Interactive controller for the Historical Agriculture Lab: period/region/
// tradition/terrain/crops/field layout/parcel size/crop density/irrigation/
// orchard/vineyard/livestock-pasture/season/detail/seed, live regeneration
// and side-by-side comparison.
class AgricultureLabWidget : public Widget {
public:
    using RegenerateCallback = std::function<void()>;
    using CameraCallback = std::function<void(int)>;

    AgricultureLabWidget(CivilizationLabController* controller = nullptr,
                         RegenerateCallback regenerate = {},
                         CameraCallback camera = {});

    void render() override;

private:
    bool drawEntryEditor();

    CivilizationLabController* controller_ = nullptr;
    RegenerateCallback regenerateCallback_;
    CameraCallback cameraCallback_;
    bool autoApply_ = false;
    bool autoPending_ = false;
    std::string status_;
};
