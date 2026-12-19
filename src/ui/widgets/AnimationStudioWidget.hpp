#pragma once

#include <string>
#include <utility>
#include <vector>

#include <imgui.h>

#include "src/core/animation/AnimationProject.hpp"
#include "src/ui/widgets/Widget.hpp"
#include "src/ui/widgets/AnimationStudioUiHost.hpp"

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
    void renderPlaybackSection(bool locked);
    void renderTimelineSection(bool locked);
    void renderTrackInspectorSection(bool locked);
    void renderModifiersSection(bool locked);
    void renderCameraSection(bool locked);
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

    std::string projectPath_ = "animation_project.anim.json";
    std::string audioPath_;
    std::string propertyFilter_;
    std::string selectedPropertyId_;
    int categoryFilter_ = 0;
    int selectedTrack_ = 0;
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
};
