#pragma once

#include <functional>

#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/ui/widgets/Widget.hpp"

// Interactive controller for the Religious Architecture Lab scene: period/
// region/tradition/typology/style, structural overrides (towers, nave bays/
// dimensions, aisles, transept, choir, dome, monastery, cloister, crypt),
// decoration/materials/detail/seed, live regeneration and exterior/interior
// camera views.
class ReligiousLabWidget : public Widget {
public:
    using RegenerateCallback = std::function<void()>;
    using CameraCallback = std::function<void(int)>;

    ReligiousLabWidget(CivilizationLabController* controller = nullptr,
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
