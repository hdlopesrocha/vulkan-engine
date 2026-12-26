#pragma once

#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "src/core/animation/AnimationProject.hpp"
#include "src/ui/widgets/Widget.hpp"
#include "src/ui/widgets/AnimationStudioUiHost.hpp"
#include "src/ui/widgets/components/FilePicker.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

// Editor panel for the Animation Studio: project/sequence management,
// timeline with zoom/scroll and multi-keyframe selection, keyframe/track/
// modifier editing, camera presets, audio clips/waveforms, export settings,
// render progress and diagnostics. Properties are listed from the registry,
// never hardcoded in the UI.
class AnimationStudioWidget : public Widget {
public:
    explicit AnimationStudioWidget(AnimationStudioUiHost* controller);

    void render() override;

private:
    struct ClipboardKey {
        double timeSeconds = 0.0;
        AnimationValue value;
        InterpolationMode interpolation = InterpolationMode::Inherit;
        bool useCustomTangents = false;
        AnimationValue inTangent;
        AnimationValue outTangent;
        glm::vec2 bezierIn = glm::vec2(1.0f / 3.0f);
        glm::vec2 bezierOut = glm::vec2(1.0f / 3.0f);
    };

    void renderProjectSection(bool locked);
    void renderSceneRecipeSection(bool locked);
    void renderActionLogSection(bool locked);
    void renderPlaybackSection(bool locked);
    void renderSimulationSection(bool locked);
    void renderDestructionSection(bool locked);
    void renderRealBrickDestructionSection(bool locked);
    void renderTimelineSection(bool locked);
    void renderTrackInspectorSection(bool locked);
    void renderModifiersSection(bool locked);
    void renderCameraSection(bool locked);
    void renderOverlaysSection(bool locked);
    void renderAudioSection(bool locked);
    void renderExportSection(bool locked);
    void renderRenderSection();
    void renderTimelineCanvas(AnimationSequence& seq, bool locked);
    void renderCameraPathOverlay();

    void deleteSelectedKeyframes();
    void copySelectedKeyframes(const AnimationSequence& seq);
    void pasteKeyframes(AnimationSequence& seq, int trackIndex);
    void duplicateSelectedKeyframes(AnimationSequence& seq, int trackIndex);
    void sortAndValidateSelection(AnimationSequence& seq);
    bool selectionHas(int track, int key) const;
    void toggleSelection(int track, int key, bool additive);
    void clearSelection();

    AnimationStudioUiHost* controller_ = nullptr;

    std::string projectPath_ = "animation_project.vkanim";
    std::string saveAsPath_ = "animation_project.vkanim";
    FilePicker projectPicker_{"Animation Project Picker",
                              settingsDocumentKindExtension(SettingsDocumentKind::Animation)};
    bool projectPickerSave_ = false;
    std::string portableDirectory_ = "portable_project";
    std::string actionSearch_;
    std::string actionTargetFilter_;
    std::string actionGroupFilter_;
    int actionTypeFilter_ = 0;
    int actionCategoryFilter_ = 0;
    std::vector<std::string> selectedActionIds_;
    std::string actionInspectId_;
    std::string actionEditBuffer_;
    std::string actionEditId_;
    bool actionEditLoaded_ = false;
    bool actionEditDirty_ = false;
    std::string actionGroupValue_ = "group";
    std::string newCommandType_ = "SetWeatherPreset";
    std::string newCommandTarget_;
    std::string newCommandParams_ = "{\"preset\": \"Rain\"}";
    double newCommandTime_ = 0.0;
    double newCommandFrame_ = 0.0;
    double scrubTime_ = 0.0;
    int recipeBlockIndex_ = 0;
    std::string recipeBlockBuffer_;
    bool recipeBufferLoaded_ = false;
    std::string featuresBuffer_;
    bool featuresLoaded_ = false;
    int simulationBlockIndex_ = 0;
    std::string simulationBlockBuffer_;
    bool simulationBufferLoaded_ = false;
    std::string audioPath_;
    std::string propertyFilter_;
    std::string selectedPropertyId_;
    int categoryFilter_ = 0;
    int selectedTrack_ = 0;
    int selectedOverlay_ = 0;
    int selectedPreset_ = 0;
    int selectedModifierType_ = 0;
    float pixelsPerFrame_ = 8.0f;
    float scrollFrames_ = 0.0f;
    std::vector<std::pair<int, int>> selectedKeys_; // (track index, key index)
    std::vector<ClipboardKey> clipboard_;

    // Timeline drag state.
    bool draggingKeys_ = false;
    bool boxSelecting_ = false;
    std::vector<double> dragOriginalTimes_;
    std::vector<std::pair<int, int>> dragKeys_;
    ImVec2 dragStartMouse_{0.0f, 0.0f};
    float dragStartScroll_ = 0.0f;

    std::string localStatus_;
    bool localStatusError_ = false;
    bool openRestartConfirm_ = false;
};
