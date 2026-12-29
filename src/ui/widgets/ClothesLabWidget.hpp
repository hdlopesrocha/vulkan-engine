#pragma once

#include <string>
#include <vector>

#include "src/core/clothing/OutfitValidationReport.hpp"
#include "src/ui/widgets/Widget.hpp"

class ClothesLabController;

// Dedicated Clothes Lab workspace panel. Renders three visual areas over the
// live 3D character viewport: left clothing catalogue + search/filter controls,
// right context-sensitive garment/outfit inspector, and compact top/bottom
// center bars for camera, layer, animation and status controls. All controls
// mutate the real ClothesLabController/OutfitRuntime/OutfitLibrary state; no
// mock or decorative widgets are present.
class ClothesLabWidget : public Widget {
public:
    explicit ClothesLabWidget(ClothesLabController* controller = nullptr);

    void render() override;

private:
    enum class PendingConfirm {
        None,
        DeleteOutfit,
        OverwriteOutfit,
        ClearOutfit,
        ResetOutfitLibrary
    };

    void renderCataloguePanel();
    void renderInspectorPanel();
    void renderViewportBars();
    void renderGarmentInfo();
    void renderGarmentActions();
    void renderFitSection();
    void renderGeometrySection();
    void renderMaterialSection();
    void renderOutfitSection();
    void renderLibrarySection();
    void renderInspectionSection();
    void renderAnimationSection();
    void renderShowcaseSection();
    void renderValidationSection();
    void renderConfirmModals();
    void rememberValidation();
    void invalidateValidation();

    ClothesLabController* controller_ = nullptr;
    char searchBuffer_[160] = {};
    char saveIdBuffer_[96] = "outfit.user.custom";
    char saveNameBuffer_[128] = "My Outfit";
    char saveDescriptionBuffer_[256] = "Custom outfit saved from Clothes Lab.";
    char renameBuffer_[128] = {};
    char duplicateIdBuffer_[96] = "outfit.user.copy";
    char duplicateNameBuffer_[128] = "My Outfit Copy";
    bool overwriteExisting_ = false;
    int materialSlotIndex_ = 0;
    int selectedSavedOutfit_ = 0;
    std::string lastSelectedGarment_;
    OutfitValidationReport validationReport_;
    bool hasValidationReport_ = false;
    bool showValidation_ = false;
    PendingConfirm pendingConfirm_ = PendingConfirm::None;
    std::string pendingOutfitId_;
    std::string pendingOutfitName_;
    std::string widgetMessage_;
    char showcaseOutfitId_[96] = "outfit.casual";
};
