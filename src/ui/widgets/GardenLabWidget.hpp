#pragma once

#include <functional>

#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/ui/widgets/Widget.hpp"

// Interactive controller for the Historical Gardens Lab: period/region/
// typology/architectural influence/layout/dimensions/slope/water/planting
// density/tree-shrub-flower selection/season/detail/seed, live regeneration
// and side-by-side comparison.
class GardenLabWidget : public Widget {
public:
    using RegenerateCallback = std::function<void()>;
    using CameraCallback = std::function<void(int)>;

    GardenLabWidget(CivilizationLabController* controller = nullptr,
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
