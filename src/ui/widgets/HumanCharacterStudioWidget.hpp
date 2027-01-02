#pragma once

#include "src/ui/widgets/Widget.hpp"

class HumanCharacterStudioController;

// Anatomically structured Human Character Studio editor panel. Organized into
// non-tabbed sections selected from a Section combo: Overview, Visualization
// Modes, Body, Skeleton, Joint, Muscle, Tendon/Fascia, Fat, Skin, Face,
// Ear/Nose, Hand, Foot, Pose/Expression Presets, Biomechanics & Movement,
// Locomotion, Human Interaction, Anatomy Explorer, Validation Cameras and
// Diagnostics. Controls edit the controller's actual anatomy profile/pose or
// drive the deterministic locomotion and human-environment interaction
// runtimes and trigger incremental per-region rebuilds.
class HumanCharacterStudioWidget : public Widget {
public:
    explicit HumanCharacterStudioWidget(
        HumanCharacterStudioController* controller = nullptr);

    void render() override;

private:
    void renderOverview();
    void renderVisualizationModes();
    void renderBodyEditor();
    void renderMorphologyEditor();
    void renderSkeletonEditor();
    void renderJointEditor();
    void renderMuscleEditor();
    void renderTendonFasciaEditor();
    void renderFatEditor();
    void renderSkinEditor();
    void renderHairEditor();
    void renderFaceEditor();
    void renderEarNoseEditor();
    void renderHandEditor();
    void renderFootEditor();
    void renderPresetsEditor();
    void renderBiomechanicsEditor();
    void renderLocomotionEditor();
    void renderInteractionEditor();
    void renderSocialEditor();
    void renderVoiceEditor();
    void renderAnatomyExplorer();
    void renderValidationCameras();
    void renderSkeletalAnatomyEditor();
    void renderCardiopulmonaryEditor();
    void renderDigestiveEditor();
    void renderDiagnostics();

    HumanCharacterStudioController* controller_ = nullptr;
    int section_ = 0;
    int faceSubPage_ = 0;
    int selectedRegion_ = 0;
    int selectedHairDomain_ = 0;
    int selectedBone_ = 0;
    int selectedTooth_ = 0;
    int selectedMuscle_ = 0;
    int selectedTendon_ = 0;
    int selectedFascia_ = 0;
    int selectedHandSide_ = 0;
    int selectedFootSide_ = 0;
    int selectedCamera_ = 0;
    float locomotionImpulseX_ = 1.0f;
    float locomotionImpulseY_ = 0.0f;
    float locomotionSeekTime_ = 0.0f;
    float interactionSeekTime_ = 0.0f;
    int selectedInteractionObject_ = 0;
    float socialSeekTime_ = 0.0f;
    int selectedSocialParticipant_ = 0;
    int selectedSocialTarget_ = 0;
    int selectedSocialGesture_ = 0;
    int selectedSocialGreeting_ = 0;
    int selectedSocialExpression_ = 0;
    int selectedSocialAttention_ = 0;
    int selectedSocialAction_ = 0;
    bool socialShowGaze_ = true;
    bool socialShowRelationships_ = true;
    bool socialShowPersonalSpace_ = true;
    bool socialShowConstraints_ = true;

    // Voice & speech editor state.
    int selectedVoiceParticipant_ = 0;
    int selectedVoiceExpression_ = 0;
    int selectedVocalization_ = 0;
    int selectedSpeechProvider_ = 0;
    int selectedRecognitionProvider_ = 0;
    int selectedSpeechListener_ = 0;
    char speechText_[512] = "Hello, I am speaking clearly.";
    char pronunciationWord_[64] = "";
    char pronunciationPhonemes_[128] = "";
    float speechRate_ = 1.0f;
    float speechPitch_ = 1.0f;
    float speechVolume_ = 1.0f;
    float speechSeekTime_ = 0.0f;
    float speechTurnDuration_ = 4.0f;
    bool speechConversation_ = false;
    bool speechAllowOverlap_ = false;
    bool speechBackchannel_ = true;
    std::string speechStatus_;
    std::string speechTranscript_;
};
