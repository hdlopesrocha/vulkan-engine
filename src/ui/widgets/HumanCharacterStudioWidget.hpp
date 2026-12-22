#pragma once

#include "src/ui/widgets/Widget.hpp"

class HumanCharacterStudioController;

// Initial Human Character Studio editor panel. The complete anatomical editor
// is organized into sections (overview, body, skeleton, pose, face, eyes,
// mouth, hands, feet, skin, hair, diagnostics); this vertical slice implements
// live region visibility, skeleton/pose inspection and diagnostics while
// reserving the remaining sections for later milestones.
class HumanCharacterStudioWidget : public Widget {
public:
    explicit HumanCharacterStudioWidget(
        HumanCharacterStudioController* controller = nullptr);

    void render() override;

private:
    void renderOverview();
    void renderBodyEditor();
    void renderSkeletonEditor();
    void renderPoseEditor();
    void renderDiagnostics();
    void renderPlannedSection(const char* title, const char* note);

    HumanCharacterStudioController* controller_ = nullptr;
    int section_ = 0;
    int selectedRegion_ = 0;
};
