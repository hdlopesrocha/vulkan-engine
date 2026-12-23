#pragma once

#include "src/ui/widgets/Widget.hpp"

class HumanCharacterStudioController;

// Anatomically structured Human Character Studio editor panel. Organized into
// non-tabbed sections selected from a Section combo: Overview, Visualization
// Modes, Body, Skeleton, Joint, Muscle, Tendon/Fascia, Fat, Skin, Face,
// Ear/Nose, Hand, Foot, Pose/Expression Presets, Anatomy Explorer, Validation
// Cameras and Diagnostics. Controls edit the controller's actual anatomy
// profile/pose and trigger incremental per-region rebuilds.
class HumanCharacterStudioWidget : public Widget {
public:
    explicit HumanCharacterStudioWidget(
        HumanCharacterStudioController* controller = nullptr);

    void render() override;

private:
    void renderOverview();
    void renderVisualizationModes();
    void renderBodyEditor();
    void renderSkeletonEditor();
    void renderJointEditor();
    void renderMuscleEditor();
    void renderTendonFasciaEditor();
    void renderFatEditor();
    void renderSkinEditor();
    void renderFaceEditor();
    void renderEarNoseEditor();
    void renderHandEditor();
    void renderFootEditor();
    void renderPresetsEditor();
    void renderAnatomyExplorer();
    void renderValidationCameras();
    void renderDiagnostics();

    HumanCharacterStudioController* controller_ = nullptr;
    int section_ = 0;
    int selectedRegion_ = 0;
    int selectedBone_ = 0;
    int selectedMuscle_ = 0;
    int selectedTendon_ = 0;
    int selectedFascia_ = 0;
    int selectedHandSide_ = 0;
    int selectedFootSide_ = 0;
    int selectedCamera_ = 0;
};
