#pragma once

#include <functional>
#include <string>

#include <glm/glm.hpp>

#include "src/app/controllers/VehicleLabController.hpp"
#include "src/ui/widgets/Widget.hpp"

// Vehicle Lab inspection, interaction, library, creator and component-browser
// panel. Organized into non-tabbed sections selected by a combo, matching the
// existing laboratory widgets. All edits go through VehicleLabController.
class VehicleLabWidget : public Widget {
public:
    using FocusCallback = std::function<void(const glm::vec3& target, float radius)>;
    using ViewCallback =
        std::function<void(const glm::vec3& position, const glm::vec3& target)>;

    VehicleLabWidget(VehicleLabController* controller = nullptr,
                     FocusCallback focusCallback = {},
                     ViewCallback viewCallback = {});

    void render() override;
    void setStatus(const std::string& status) { status_ = status; }
    void setSection(int section);

private:
    void renderOverview();
    void renderHierarchy();
    void renderComponent();
    void renderMaterials();
    void renderInspection();
    void renderInteraction();
    void renderLibrary();
    void renderCreator();
    void renderParts();
    void renderTree(int parentIndex, int depth);

    VehicleLabController* controller_ = nullptr;
    FocusCallback focusCallback_;
    ViewCallback viewCallback_;
    int section_ = 0;
    int selectedLibrary_ = 0;
    int selectedInstance_ = 0;
    int selectedPart_ = 0;
    int partCategory_ = 0;
    int variant_ = 0;
    int socket_ = 0;
    int templateVehicle_ = 0;
    int viewPreset_ = 0;
    int inspectionMode_ = 0;
    bool compatibleOnly_ = true;
    char search_[96] = "";
    char renameBuffer_[128] = "Custom Vehicle";
    char newVehicleName_[128] = "Custom Vehicle";
    char partNameBuffer_[128] = "";
    char partDescriptionBuffer_[256] = "";
    std::string lastPartId_;
    std::string status_;
};
