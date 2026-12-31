#pragma once

#include <functional>

#include "src/app/controllers/CivilizationLabController.hpp"
#include "src/ui/widgets/Widget.hpp"

// Interactive controller for the Architecture Lab scene. Edits the active
// architectureLab recipe (period/region/style/typology/dimensions/floors/roof/
// material flags/detail/seed) and requests a live tab rebuild without restart.
class ArchitectureLabWidget : public Widget {
public:
    using RegenerateCallback = std::function<void()>;
    using CameraCallback = std::function<void(int)>;

    ArchitectureLabWidget(CivilizationLabController* controller = nullptr,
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
