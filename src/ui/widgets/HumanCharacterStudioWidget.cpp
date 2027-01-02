#include "src/ui/widgets/HumanCharacterStudioWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include <imgui.h>

#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/CardiopulmonaryCatalogue.hpp"
#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/SkinOpticalModel.hpp"
#include "src/core/character/HairBiologyProfile.hpp"
#include "src/core/character/HairDomain.hpp"
#include "src/core/character/HairPigmentation.hpp"
#include "src/core/character/HairSystemMetrics.hpp"
#include "src/geometry/character/CharacterHairSystem.hpp"
#include "src/geometry/character/CharacterHairGpuBuffer.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/character/FacialExpression.hpp"
#include "src/core/character/HandGesture.hpp"
#include "src/core/character/CharacterMovementProfile.hpp"
#include "src/core/character/JointType.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/characters/CharacterFootContactState.hpp"
#include "src/world/characters/CharacterGaitPhase.hpp"
#include "src/world/characters/CharacterGroundSurface.hpp"
#include "src/world/characters/CharacterLocomotionIntent.hpp"
#include "src/world/characters/CharacterLocomotionMode.hpp"
#include "src/world/characters/CharacterLocomotionRuntime.hpp"
#include "src/world/characters/CharacterLocomotionSample.hpp"
#include "src/world/characters/CharacterUpperBodyGesture.hpp"
#include "src/world/characters/CharacterSocialAction.hpp"
#include "src/world/characters/CharacterSocialAttentionTarget.hpp"
#include "src/world/characters/CharacterSocialDebugOverlay.hpp"
#include "src/world/characters/CharacterSocialExpression.hpp"
#include "src/world/characters/CharacterSocialGesture.hpp"
#include "src/core/character/CharacterSocialGreetingStyle.hpp"
#include "src/world/characters/CharacterSocialIntent.hpp"
#include "src/world/characters/CharacterSocialPhase.hpp"
#include "src/world/characters/CharacterSocialRole.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/SpeechRecognitionResult.hpp"
#include "src/core/voice/VocalizationType.hpp"
#include "src/core/voice/VoiceExpression.hpp"
#include "src/core/voice/VisemeMapper.hpp"
#include "src/world/characters/CharacterSpeechSample.hpp"
#include "src/world/characters/CharacterSpeechUtterance.hpp"

namespace {

const char* kSections[] = {
    "Character Overview",
    "Visualization Modes",
    "Body Editor",
    "Surface & Morphology",
    "Skeleton Editor",
    "Joint Editor",
    "Muscle Editor",
    "Tendon and Fascia Editor",
    "Fat Distribution",
    "Skin Editor",
    "Face Editor",
    "Ear and Nose Editor",
    "Hand Editor",
    "Foot Editor",
    "Pose and Expression Presets",
    "Biomechanics & Movement",
    "Locomotion",
    "Human Interaction",
    "Social Interaction",
    "Voice & Speech",
    "Anatomy Explorer",
    "Validation Cameras",
    "Skeletal Profile, Dentition & Brain",
    "Cardiopulmonary",
    "Digestive",
    "Character Diagnostics",
    "Hair Editor",
};

constexpr int kSectionCount =
    static_cast<int>(sizeof(kSections) / sizeof(kSections[0]));

uint64_t facialMask() {
    uint64_t mask = 0;
    for (CharacterRegion r : {CharacterRegion::Head, CharacterRegion::Face,
                              CharacterRegion::LeftEye,
                              CharacterRegion::RightEye,
                              CharacterRegion::LeftEar,
                              CharacterRegion::RightEar,
                              CharacterRegion::Mouth,
                              CharacterRegion::Nose}) {
        mask |= characterRegionBit(r);
    }
    return mask;
}

uint64_t handMask(bool left) {
    uint64_t mask = characterRegionBit(left ? CharacterRegion::LeftHand
                                            : CharacterRegion::RightHand);
    const uint32_t first = static_cast<uint32_t>(
        left ? CharacterRegion::LeftThumb : CharacterRegion::RightThumb);
    const uint32_t last = static_cast<uint32_t>(
        left ? CharacterRegion::LeftLittleFinger
             : CharacterRegion::RightLittleFinger);
    for (uint32_t r = first; r <= last; ++r) mask |= uint64_t{1} << r;
    return mask;
}

uint64_t footMask(bool left) {
    return characterRegionBit(left ? CharacterRegion::LeftFoot
                                    : CharacterRegion::RightFoot) |
           characterRegionBit(left ? CharacterRegion::LeftFootToes
                                    : CharacterRegion::RightFootToes) |
           characterRegionBit(left ? CharacterRegion::LeftLowerLeg
                                    : CharacterRegion::RightLowerLeg);
}

uint64_t armMask() {
    uint64_t mask = 0;
    for (CharacterRegion r : {CharacterRegion::LeftUpperArm,
                              CharacterRegion::RightUpperArm,
                              CharacterRegion::LeftForearm,
                              CharacterRegion::RightForearm}) {
        mask |= characterRegionBit(r);
    }
    mask |= handMask(true) | handMask(false);
    return mask;
}

uint64_t legMask() {
    uint64_t mask = 0;
    for (CharacterRegion r : {CharacterRegion::LeftThigh,
                              CharacterRegion::RightThigh,
                              CharacterRegion::LeftLowerLeg,
                              CharacterRegion::RightLowerLeg,
                              CharacterRegion::LeftFoot,
                              CharacterRegion::RightFoot,
                              CharacterRegion::LeftFootToes,
                              CharacterRegion::RightFootToes}) {
        mask |= characterRegionBit(r);
    }
    return mask;
}

uint64_t limbMask() { return armMask() | legMask(); }

glm::quat quatFromEulerDeg(float pitchDeg, float yawDeg, float rollDeg) {
    const glm::quat qYaw =
        glm::angleAxis(glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat qPitch =
        glm::angleAxis(glm::radians(pitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat qRoll =
        glm::angleAxis(glm::radians(rollDeg), glm::vec3(0.0f, 0.0f, 1.0f));
    return glm::normalize(qYaw * qPitch * qRoll);
}

}  // namespace

HumanCharacterStudioWidget::HumanCharacterStudioWidget(
    HumanCharacterStudioController* controller)
    : Widget("Human Character Studio", WidgetCategory::World, u8"\uf2dc"),
      controller_(controller) {
    open_ = false;
}

void HumanCharacterStudioWidget::render() {
    if (!controller_) return;
    ImGui::SetNextWindowSize(ImVec2(580.0f, 760.0f), ImGuiCond_FirstUseEver);
    WindowGuard guard(displayTitle().c_str(), &open_);
    if (!guard.visible()) return;

    if (!controller_->configured()) {
        ImGui::TextWrapped(
            "Open the Human Character scene (Panels > Scenes > Human Character) "
            "to configure the multilayer SDF character instance.");
        return;
    }
    if (ImGui::BeginCombo("Section", kSections[section_])) {
        for (int i = 0; i < kSectionCount; ++i) {
            if (ImGui::Selectable(kSections[i], i == section_)) section_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
    switch (section_) {
        case 0: renderOverview(); break;
        case 1: renderVisualizationModes(); break;
        case 2: renderBodyEditor(); break;
        case 3: renderMorphologyEditor(); break;
        case 4: renderSkeletonEditor(); break;
        case 5: renderJointEditor(); break;
        case 6: renderMuscleEditor(); break;
        case 7: renderTendonFasciaEditor(); break;
        case 8: renderFatEditor(); break;
        case 9: renderSkinEditor(); break;
        case 10: renderFaceEditor(); break;
        case 11: renderEarNoseEditor(); break;
        case 12: renderHandEditor(); break;
        case 13: renderFootEditor(); break;
        case 14: renderPresetsEditor(); break;
        case 15: renderBiomechanicsEditor(); break;
        case 16: renderLocomotionEditor(); break;
        case 17: renderInteractionEditor(); break;
        case 18: renderSocialEditor(); break;
        case 19: renderVoiceEditor(); break;
        case 20: renderAnatomyExplorer(); break;
        case 21: renderValidationCameras(); break;
        case 22: renderSkeletalAnatomyEditor(); break;
        case 23: renderCardiopulmonaryEditor(); break;
        case 24: renderDigestiveEditor(); break;
        case 25: renderDiagnostics(); break;
        case 26: renderHairEditor(); break;
        default: renderDiagnostics(); break;
    }
}

void HumanCharacterStudioWidget::renderOverview() {
    const CharacterDefinition& def = controller_->definition();
    const CharacterDiagnostics& diag = controller_->diagnostics();
    const CharacterAnatomyProfile& profile = controller_->anatomyProfile();
    ImGui::Text("Character: %s", def.name.c_str());
    ImGui::TextDisabled("Stable id: %s", def.id.c_str());
    ImGui::Text("Body type: %s   Height: %.2f m",
                bodyTypePresetDisplayName(profile.bodyType),
                profile.proportions.height);
    ImGui::Text("Skeletal profile: %s",
                skeletalProfilePresetDisplayName(profile.skeletal.preset));
    ImGui::Separator();
    ImGui::Text("Regions: %u / %u visible", diag.visibleRegionCount,
                diag.regionCount);
    ImGui::Text("Bones: %u   Muscles: %u   Tendons: %u   Fascia: %u",
                diag.boneCount, diag.muscleCount, diag.tendonCount,
                diag.fasciaCount);
    ImGui::Text("Landmarks: %u   Unique templates: %u",
                diag.landmarkCount, diag.uniqueTemplateCount);
    ImGui::Text("Anatomy primitives: %u   Visible/uploaded: %u",
                diag.anatomyPrimitiveCount, diag.visibleAnatomyPrimitiveCount);
    ImGui::Text("Dynamic SDF records: %u / %u (combined field; %u capsules, "
                "%u ellipsoids, %u rounded boxes, %u curved plates, "
                "%u swept tubes)",
                diag.dynamicBodyCount, diag.dynamicBodyCapacity,
                diag.dynamicCapsuleCount, diag.dynamicEllipsoidCount,
                diag.dynamicRoundedBoxCount, diag.dynamicCurvedPlateCount,
                diag.dynamicSweptTubeCount);
    ImGui::Text("Surface groups: %u   Active domains: %u",
                diag.surfaceGroupCount, diag.activeSdfDomainCount);
    ImGui::Text("GPU snapshot: %u bytes", diag.gpuUploadBytes);
    ImGui::Text("Visualization: %s (mask 0x%llX)",
                characterVisualizationModeDisplayName(
                    profile.visualizationMode),
                static_cast<unsigned long long>(diag.activeLayerMask));
    ImGui::Text("Deformer version %llu   Updates %llu   Region rebuilds %llu",
                static_cast<unsigned long long>(diag.deformerVersion),
                static_cast<unsigned long long>(diag.deformerUpdateCount),
                static_cast<unsigned long long>(diag.deformerTotalRegionRebuilds));
    ImGui::Separator();
    ImGui::TextWrapped(
        "The character is a multilayer anatomical SDF rendered through the "
        "existing octree raymarch dynamic-body path as one combined field: "
        "ordered smooth unions run inside explicit surface/material domains, "
        "with hard minima across domains/layers and conservative BVH "
        "acceleration. Use Visualization Modes and the anatomy sections to "
        "inspect and edit the actual structure.");
}

void HumanCharacterStudioWidget::renderVisualizationModes() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    bool changedMask = false;
    ImGui::Text("Visualization mode");
    if (ImGui::BeginCombo(
            "##visMode",
            characterVisualizationModeDisplayName(profile.visualizationMode))) {
        for (size_t i = 0; i < kCharacterVisualizationModeCount; ++i) {
            const auto mode = static_cast<CharacterVisualizationMode>(i);
            if (ImGui::Selectable(characterVisualizationModeDisplayName(mode),
                                  profile.visualizationMode == mode)) {
                profile.visualizationMode = mode;
                changedMask = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Layer mask 0x%llX",
                        static_cast<unsigned long long>(
                            characterVisualizationLayerMask(
                                profile.visualizationMode)));
    if (changedMask) controller_->commitAnatomyEdit(0);
    if (ImGui::SliderFloat("Anatomical Detail Level", &profile.anatomyDetail,
                           0.25f, 1.0f)) {
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    }
    ImGui::TextDisabled("Detail level scales swept construction density and "
                        "fine surface creases without changing anatomical "
                        "identity; the GPU path stays analytic SDF.");

    ImGui::Separator();
    ImGui::Text("Layers");
    bool layerChanged = false;
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        const auto layer = static_cast<AnatomicalLayer>(i);
        bool visible = controller_->anatomyProfile().layerVisible(layer);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::Checkbox(anatomicalLayerDisplayName(layer), &visible)) {
            controller_->editProfile().setLayerVisible(layer, visible);
            layerChanged = true;
        }
        ImGui::PopID();
    }
    if (layerChanged) controller_->commitAnatomyEdit(0);
    if (ImGui::Button("Restore All Layers")) {
        controller_->editProfile().visibleLayerMask = kAllAnatomicalLayersMask;
        controller_->commitAnatomyEdit(0);
    }
    ImGui::Separator();
    ImGui::Text("Region Visibility");
    if (ImGui::BeginChild("CharacterRegions", ImVec2(0.0f, 280.0f), true)) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i) {
            const auto region = static_cast<CharacterRegion>(i);
            bool visible = controller_->isRegionVisible(region);
            ImGui::PushID(static_cast<int>(i) + 1000);
            if (ImGui::Checkbox(characterRegionDisplayName(region), &visible))
                controller_->setRegionVisible(region, visible);
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    if (ImGui::Button("Show All Regions")) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i)
            controller_->setRegionVisible(static_cast<CharacterRegion>(i), true);
    }
}

void HumanCharacterStudioWidget::renderBodyEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    bool changed = false;
    uint64_t dirty = 0;
    ImGui::Text("Body Proportions & Proportions Morphology");
    int presetIndex = static_cast<int>(profile.bodyType);
    if (ImGui::BeginCombo("Body Type", bodyTypePresetDisplayName(profile.bodyType))) {
        for (size_t i = 0; i < kBodyTypePresetCount; ++i) {
            const auto preset = static_cast<BodyTypePreset>(i);
            if (ImGui::Selectable(bodyTypePresetDisplayName(preset),
                                  presetIndex == static_cast<int>(i))) {
                profile.applyBodyType(preset);
                changed = true;
                dirty |= kAllCharacterRegionsMask;
            }
        }
        ImGui::EndCombo();
    }
    BodyProportions& p = profile.proportions;
    changed |= ImGui::SliderFloat("Height (m)", &p.height, 1.35f, 2.15f);
    changed |= ImGui::SliderFloat("Shoulder Width", &p.shoulderWidth, 0.28f, 0.58f);
    changed |= ImGui::SliderFloat("Chest Width", &p.chestWidth, 0.20f, 0.48f);
    changed |= ImGui::SliderFloat("Chest Depth", &p.chestDepth, 0.14f, 0.36f);
    changed |= ImGui::SliderFloat("Waist Width", &p.waistWidth, 0.18f, 0.52f);
    changed |= ImGui::SliderFloat("Waist Depth", &p.waistDepth, 0.13f, 0.42f);
    changed |= ImGui::SliderFloat("Hip Width", &p.hipWidth, 0.22f, 0.52f);
    changed |= ImGui::SliderFloat("Hip Depth", &p.hipDepth, 0.15f, 0.36f);
    changed |= ImGui::SliderFloat("Arm Length Scale", &p.armLengthScale, 0.72f, 1.32f);
    changed |= ImGui::SliderFloat("Leg Length Scale", &p.legLengthScale, 0.75f, 1.28f);
    changed |= ImGui::SliderFloat("Upper Arm Scale", &p.upperArmScale, 0.75f, 1.30f);
    changed |= ImGui::SliderFloat("Forearm Scale", &p.forearmScale, 0.75f, 1.30f);
    changed |= ImGui::SliderFloat("Thigh Scale", &p.thighScale, 0.75f, 1.28f);
    changed |= ImGui::SliderFloat("Calf Scale", &p.calfScale, 0.75f, 1.28f);
    changed |= ImGui::SliderFloat("Muscle Volume Scale", &p.muscleVolumeScale, 0.45f, 1.85f);
    ImGui::Separator();
    ImGui::TextDisabled("Asymmetry (negative/positive = left/right)");
    changed |= ImGui::SliderFloat("Shoulder Height Asymmetry",
                                  &p.shoulderHeightAsymmetry, -1.0f, 1.0f);
    changed |= ImGui::SliderFloat("Arm Length Asymmetry",
                                  &p.armLengthAsymmetry, -1.0f, 1.0f);
    changed |= ImGui::SliderFloat("Leg Length Asymmetry",
                                  &p.legLengthAsymmetry, -1.0f, 1.0f);
    changed |= ImGui::SliderFloat("Muscle Volume Asymmetry",
                                  &p.muscleVolumeAsymmetry, -1.0f, 1.0f);
    changed |= ImGui::SliderFloat("Facial Asymmetry", &p.facialAsymmetry,
                                  -1.0f, 1.0f);
    if (ImGui::Checkbox("Symmetry Editing Mode", &p.symmetryEditing))
        changed = true;
    ImGui::Separator();
    ImGui::TextDisabled("Posture");
    PostureParameters& po = profile.posture;
    changed |= ImGui::SliderFloat("Forward Head (deg)", &po.forwardHeadDeg, -25.0f, 45.0f);
    changed |= ImGui::SliderFloat("Rounded Shoulders (deg)", &po.roundedShouldersDeg, -20.0f, 45.0f);
    changed |= ImGui::SliderFloat("Thoracic Kyphosis (deg)", &po.thoracicKyphosisDeg, -20.0f, 50.0f);
    changed |= ImGui::SliderFloat("Lumbar Lordosis (deg)", &po.lumbarLordosisDeg, -30.0f, 45.0f);
    changed |= ImGui::SliderFloat("Pelvic Tilt (deg)", &po.pelvicTiltDeg, -30.0f, 30.0f);
    changed |= ImGui::SliderFloat("Knee Valgus (deg)", &po.kneeValgusDeg, 0.0f, 25.0f);
    changed |= ImGui::SliderFloat("Foot Rotation (deg)", &po.footRotationDeg, -25.0f, 25.0f);
    changed |= ImGui::SliderFloat("Shoulder Drop Asymmetry (deg)",
                                  &po.shoulderDropAsymmetryDeg, -20.0f, 20.0f);
    if (changed) {
        if (dirty == 0) dirty = kAllCharacterRegionsMask;
        controller_->commitAnatomyEdit(dirty);
    }
}

void HumanCharacterStudioWidget::renderMorphologyEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    CharacterMorphologyProfile& morphology = profile.morphology;
    bool changed = false;
    ImGui::Text("Anatomical Surface & Morphology");
    ImGui::TextDisabled(
        "Geometry controls evaluated by the combined SDF field (not a "
        "material overlay). Presets apply coherent anatomical profiles.");
    struct MorphPreset {
        const char* name;
        float blend;
        float continuity;
        float torso;
        float shoulder;
        float limb;
        float joint;
        float face;
        float hand;
        float foot;
    };
    static const MorphPreset presets[] = {
        {"Balanced", 1.0f, 0.50f, 1.00f, 0.50f, 1.00f, 0.50f, 0.50f, 1.00f, 1.00f},
        {"Athletic Definition", 0.95f, 0.45f, 1.04f, 0.72f, 1.06f, 0.68f, 0.45f, 1.02f, 1.02f},
        {"Soft / Rounded", 1.18f, 0.68f, 1.12f, 0.42f, 1.12f, 0.35f, 0.74f, 1.08f, 1.08f},
        {"Slender", 1.05f, 0.50f, 0.90f, 0.38f, 0.82f, 0.50f, 0.42f, 0.88f, 0.90f},
        {"Powerful", 0.90f, 0.45f, 1.08f, 0.85f, 1.18f, 0.78f, 0.38f, 1.10f, 1.06f},
    };
    if (ImGui::BeginCombo("Anatomical Preset", "Apply Preset")) {
        for (const MorphPreset& preset : presets) {
            if (ImGui::Selectable(preset.name)) {
                morphology.surfaceBlendScale = preset.blend;
                morphology.surfaceContinuity = preset.continuity;
                morphology.torsoVolume = preset.torso;
                morphology.shoulderMorphology = preset.shoulder;
                morphology.limbVolume = preset.limb;
                morphology.jointDefinition = preset.joint;
                morphology.facialSoftness = preset.face;
                morphology.handVolume = preset.hand;
                morphology.footVolume = preset.foot;
                changed = true;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Surface Blending & Continuity");
    changed |= ImGui::SliderFloat("Surface Blend Scale",
                                  &morphology.surfaceBlendScale, 0.25f, 2.0f);
    changed |= ImGui::SliderFloat("Surface Continuity",
                                  &morphology.surfaceContinuity, 0.0f, 1.0f);
    ImGui::Separator();
    ImGui::TextDisabled("Regional Volume Profiles");
    changed |= ImGui::SliderFloat("Torso Morphology",
                                  &morphology.torsoVolume, 0.75f, 1.30f);
    changed |= ImGui::SliderFloat("Shoulder Morphology",
                                  &morphology.shoulderMorphology, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Limb Morphology",
                                  &morphology.limbVolume, 0.70f, 1.35f);
    changed |= ImGui::SliderFloat("Hand Morphology",
                                  &morphology.handVolume, 0.75f, 1.30f);
    changed |= ImGui::SliderFloat("Foot Morphology",
                                  &morphology.footVolume, 0.75f, 1.30f);
    ImGui::Separator();
    ImGui::TextDisabled("Anatomical Definition");
    changed |= ImGui::SliderFloat("Joint Definition",
                                  &morphology.jointDefinition, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Facial Softness",
                                  &morphology.facialSoftness, 0.0f, 1.0f);
    if (ImGui::Button("Reset Morphology")) {
        morphology = CharacterMorphologyProfile{};
        changed = true;
    }
    if (changed) {
        profile.sanitize();
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    }
}

void HumanCharacterStudioWidget::renderSkeletonEditor() {
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    SkeletonPose& pose = controller_->character().pose();
    selectedBone_ = std::clamp(selectedBone_, 0,
                               static_cast<int>(skeleton.boneCount()) - 1);
    const SkeletonBone& selected = skeleton.boneAt(static_cast<size_t>(selectedBone_));
    if (ImGui::BeginCombo("Selected Bone",
                          characterBoneDisplayName(selected.id))) {
        for (size_t i = 0; i < skeleton.boneCount(); ++i) {
            const SkeletonBone& b = skeleton.boneAt(i);
            if (ImGui::Selectable(characterBoneDisplayName(b.id),
                                  static_cast<int>(i) == selectedBone_))
                selectedBone_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Stable key: %s", characterBoneKey(selected.id));
    const char* parentName = selected.parent >= 0
        ? characterBoneDisplayName(skeleton.boneAt(
              static_cast<size_t>(selected.parent)).id)
        : "root";
    ImGui::Text("Parent: %s   Joint: %s", parentName,
                jointTypeName(selected.joint.type));
    ImGui::Text("Rest local translation: (%.4f, %.4f, %.4f) m",
                selected.restLocalTranslation.x,
                selected.restLocalTranslation.y,
                selected.restLocalTranslation.z);
    const glm::vec3 worldPos = controller_->boneWorldPosition(selected.id);
    const auto axes = controller_->boneWorldAxes(selected.id);
    ImGui::Text("World joint position: (%.3f, %.3f, %.3f)", worldPos.x,
                worldPos.y, worldPos.z);
    ImGui::Text("World axes  X(%.2f,%.2f,%.2f) Y(%.2f,%.2f,%.2f) Z(%.2f,%.2f,%.2f)",
                axes[0].x, axes[0].y, axes[0].z, axes[1].x, axes[1].y,
                axes[1].z, axes[2].x, axes[2].y, axes[2].z);

    ImGui::Separator();
    ImGui::Text("Joint limits (degrees) & orientation");
    JointConstraint joint = selected.joint;
    bool jointChanged = false;
    jointChanged |= ImGui::DragFloat3("Limits Min", &joint.limitMinDeg.x,
                                      0.5f, -360.0f, 360.0f);
    jointChanged |= ImGui::DragFloat3("Limits Max", &joint.limitMaxDeg.x,
                                      0.5f, -360.0f, 360.0f);
    jointChanged |= ImGui::DragFloat("Stiffness", &joint.stiffness, 0.02f,
                                     0.0f, 10.0f);
    jointChanged |= ImGui::DragFloat("Damping", &joint.damping, 0.01f, 0.0f,
                                     5.0f);
    jointChanged |= ImGui::Checkbox("Constrained", &joint.constrained);
    if (jointChanged) controller_->setJointConstraint(selected.id, joint);

    glm::vec3 euler = glm::degrees(glm::eulerAngles(
        pose.localRotations[static_cast<size_t>(selected.id)]));
    if (ImGui::DragFloat3("Pose Euler (deg)", &euler.x, 0.5f, -180.0f,
                          180.0f)) {
        pose.localRotations[static_cast<size_t>(selected.id)] =
            quatFromEulerDeg(euler.x, euler.y, euler.z);
        controller_->commitPoseEdit();
    }
    if (ImGui::Button("Reset This Bone Rotation")) {
        pose.localRotations[static_cast<size_t>(selected.id)] =
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        controller_->commitPoseEdit();
    }
    ImGui::SameLine();
    if (ImGui::Button("Neutral Pose")) controller_->applyPosePreset(PosePreset::Neutral);
    ImGui::Separator();
    ImGui::TextDisabled(
        "Dimensions: rest translation to parent (metres). Pose orientation "
        "is clamped by the joint limits above on commit.");
}

void HumanCharacterStudioWidget::renderJointEditor() {
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    selectedBone_ = std::clamp(selectedBone_, 0,
                               static_cast<int>(skeleton.boneCount()) - 1);
    if (ImGui::BeginCombo("Joint Bone",
                          characterBoneDisplayName(
                              skeleton.boneAt(static_cast<size_t>(selectedBone_)).id))) {
        for (size_t i = 0; i < skeleton.boneCount(); ++i) {
            const SkeletonBone& b = skeleton.boneAt(i);
            if (ImGui::Selectable(characterBoneDisplayName(b.id),
                                  static_cast<int>(i) == selectedBone_))
                selectedBone_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    const SkeletonBone& selected =
        skeleton.boneAt(static_cast<size_t>(selectedBone_));
    ImGui::Text("Type: %s   Constrained: %s",
                jointTypeName(selected.joint.type),
                selected.joint.constrained ? "yes" : "no");
    ImGui::TextDisabled("Local primary axis: (%.2f, %.2f, %.2f)",
                        selected.joint.rotationAxis.x,
                        selected.joint.rotationAxis.y,
                        selected.joint.rotationAxis.z);
    JointConstraint joint = selected.joint;
    bool changed = false;
    changed |= ImGui::DragFloat3("Min Deg", &joint.limitMinDeg.x, 0.5f,
                                 -360.0f, 360.0f);
    changed |= ImGui::DragFloat3("Max Deg", &joint.limitMaxDeg.x, 0.5f,
                                 -360.0f, 360.0f);
    changed |= ImGui::DragFloat("Stiffness", &joint.stiffness, 0.02f, 0.0f,
                                10.0f);
    changed |= ImGui::DragFloat("Damping", &joint.damping, 0.01f, 0.0f, 5.0f);
    changed |= ImGui::Checkbox("Constrained", &joint.constrained);
    if (changed) controller_->setJointConstraint(selected.id, joint);
    ImGui::Separator();
    const auto worldAxes = controller_->boneWorldAxes(selected.id);
    const auto localAxes = PostureParameters::anatomicalAxes();
    for (int i = 0; i < 3; ++i) {
        ImGui::Text("Axis %d local (%.2f, %.2f, %.2f) world (%.2f, %.2f, %.2f)",
                    i, localAxes[i].x, localAxes[i].y, localAxes[i].z,
                    worldAxes[i].x, worldAxes[i].y, worldAxes[i].z);
    }
}

void HumanCharacterStudioWidget::renderMuscleEditor() {
    const auto& muscles = controller_->muscleCatalogue();
    if (muscles.empty()) return;
    CharacterAnatomyProfile& profile = controller_->editProfile();
    selectedMuscle_ = std::clamp(selectedMuscle_, 0,
                                 static_cast<int>(muscles.size()) - 1);
    const MuscleDefinition& muscle = muscles[static_cast<size_t>(selectedMuscle_)];
    bool globalChanged = false;
    ImGui::TextDisabled("Global musculature architecture");
    globalChanged |= ImGui::SliderFloat("Belly Length Scale",
        &profile.muscleBellyLengthScale, 0.75f, 1.30f, "%.2f");
    globalChanged |= ImGui::SliderFloat("Pennation Scale",
        &profile.musclePennationScale, 0.50f, 1.50f, "%.2f");
    globalChanged |= ImGui::SliderFloat("Skin Contour Influence",
        &profile.muscleSkinInfluence, 0.0f, 1.50f, "%.2f");
    globalChanged |= ImGui::SliderFloat("Muscle Tone",
        &profile.muscleTone, 0.0f, 1.0f, "%.2f");
    globalChanged |= ImGui::SliderFloat("Resting Activation",
        &profile.restingMuscleActivation, 0.0f, 1.0f, "%.2f");
    if (globalChanged)
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    ImGui::Separator();
    if (ImGui::BeginCombo("Selected Muscle", muscle.displayName.c_str())) {
        for (size_t i = 0; i < muscles.size(); ++i) {
            if (ImGui::Selectable(muscles[i].displayName.c_str(),
                                  static_cast<int>(i) == selectedMuscle_))
                selectedMuscle_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Stable id: %s", muscle.id.c_str());
    ImGui::Text("Region: %s   Compartment: %s   Depth layer: %u   "
                "Architecture: %s",
                characterRegionDisplayName(muscle.region),
                muscleCompartmentName(muscle.compartment),
                muscle.depthLayer,
                muscleArchitectureName(muscle.architecture));
    ImGui::Text("Attachments: origin %s, insertion %s",
                muscleAttachmentTypeName(muscle.originAttachment),
                muscleAttachmentTypeName(muscle.insertionAttachment));
    ImGui::TextWrapped("Function: %s", muscle.functionalRole.c_str());
    ImGui::TextWrapped("Joints: %s",
                       [&]() {
                           std::string text;
                           for (size_t i = 0; i < muscle.associatedJoints.size(); ++i) {
                               if (i) text += ", ";
                               text += muscle.associatedJoints[i];
                           }
                           return text;
                       }().c_str());
    ImGui::Text("Origin footprint: (%.3f, %.3f, %.3f) m   Insertion: "
                "(%.3f, %.3f, %.3f) m",
                muscle.originAttachmentExtent.x,
                muscle.originAttachmentExtent.y,
                muscle.originAttachmentExtent.z,
                muscle.insertionAttachmentExtent.x,
                muscle.insertionAttachmentExtent.y,
                muscle.insertionAttachmentExtent.z);
    ImGui::Text("Tendon fractions: proximal %.2f  distal %.2f  "
                "aponeurosis %.2f",
                muscle.proximalTendonFraction, muscle.distalTendonFraction,
                muscle.aponeurosisFraction);
    ImGui::Text("Origin bone: %s  local (%.3f, %.3f, %.3f)",
                characterBoneDisplayName(muscle.originBone),
                muscle.originLocal.x, muscle.originLocal.y,
                muscle.originLocal.z);
    ImGui::Text("Insertion bone: %s  local (%.3f, %.3f, %.3f)",
                characterBoneDisplayName(muscle.insertionBone),
                muscle.insertionLocal.x, muscle.insertionLocal.y,
                muscle.insertionLocal.z);
    ImGui::Text("Fiber direction: (%.2f, %.2f, %.2f)  Pennation: %.1f deg",
                muscle.fiberDirection.x, muscle.fiberDirection.y,
                muscle.fiberDirection.z, muscle.fiberAngleDeg);
    ImGui::Text("Volume: %.2f ml   Base radius: %.4f m   Path samples: %zu",
                muscle.volumeM3 * 1.0e6f, muscle.baseRadius,
                muscle.restPath.size());
    ImGui::TextWrapped("Deformation: %s",
                       muscle.deformationBehavior.c_str());
    ImGui::TextDisabled("Belly profile:");
    std::string profileText;
    for (float v : muscle.bellyProfile) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%.2f ", v);
        profileText += buf;
    }
    ImGui::TextWrapped("%s", profileText.c_str());

    ImGui::Separator();
    auto ensure = [&](std::map<std::string, float>& map,
                      float fallback) -> float& {
        auto it = map.find(muscle.id);
        if (it == map.end())
            it = map.emplace(muscle.id, fallback).first;
        return it->second;
    };
    bool changed = false;
    float& volumeScale = ensure(profile.muscleVolumeOverrides,
        profile.proportions.muscleVolumeForSide(muscle.id.find(".left") !=
                                                std::string::npos));
    float& radiusScale = ensure(profile.muscleRadiusOverrides, 1.0f);
    float& contraction = ensure(profile.muscleContractionOverrides,
                                muscle.contractionRange);
    changed |= ImGui::SliderFloat("Volume Scale", &volumeScale, 0.2f, 3.0f);
    changed |= ImGui::SliderFloat("Radius/Shape Scale", &radiusScale, 0.2f, 3.0f);
    changed |= ImGui::SliderFloat("Contraction Range", &contraction, 0.0f, 0.8f);
    float activation = controller_->muscleActivation(muscle.id);
    if (ImGui::SliderFloat("Activation (runtime)", &activation, 0.0f, 1.0f)) {
        controller_->setMuscleActivation(muscle.id, activation);
    }
    if (changed)
        controller_->commitAnatomyEdit(characterRegionBit(muscle.region));
    ImGui::Separator();
    ImGui::TextDisabled(
        "Volume/shape overrides and activation mutate the actual muscle "
        "deformation; attachments and fiber data come from the anatomical "
        "catalogue.");
}

void HumanCharacterStudioWidget::renderTendonFasciaEditor() {
    const auto& tendons = controller_->tendonCatalogue();
    const auto& fascia = controller_->fasciaCatalogue();
    if (!tendons.empty()) {
        selectedTendon_ = std::clamp(selectedTendon_, 0,
                                     static_cast<int>(tendons.size()) - 1);
        const auto& t = tendons[static_cast<size_t>(selectedTendon_)];
        if (ImGui::BeginCombo("Selected Tendon", t.displayName.c_str())) {
            for (size_t i = 0; i < tendons.size(); ++i) {
                if (ImGui::Selectable(tendons[i].displayName.c_str(),
                                      static_cast<int>(i) == selectedTendon_))
                    selectedTendon_ = static_cast<int>(i);
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("id: %s  related: %s", t.id.c_str(),
                            t.relatedMuscle.c_str());
        ImGui::Text("Region: %s  origin: %s  insertion: %s",
                    characterRegionDisplayName(t.region),
                    characterBoneDisplayName(t.originBone),
                    characterBoneDisplayName(t.insertionBone));
        ImGui::Text("Radius: %.4f m  Rest tension: %.2f  Stiffness: %.2f  "
                    "Wraps joint: %s", t.radius, t.restTension,
                    t.stretchStiffness, t.wrapsJoint ? "yes" : "no");
        ImGui::TextDisabled("Trajectory samples: %zu", t.restPath.size());
        ImGui::Text("Class: %s  Geometry: %s  Passage: %s",
                    connectiveTissueClassName(t.classification),
                    t.geometryKind.c_str(), t.passage.c_str());
    }
    ImGui::Separator();
    if (!fascia.empty()) {
        selectedFascia_ = std::clamp(selectedFascia_, 0,
                                     static_cast<int>(fascia.size()) - 1);
        const auto& f = fascia[static_cast<size_t>(selectedFascia_)];
        if (ImGui::BeginCombo("Selected Fascia/Ligament", f.displayName.c_str())) {
            for (size_t i = 0; i < fascia.size(); ++i) {
                if (ImGui::Selectable(fascia[i].displayName.c_str(),
                                      static_cast<int>(i) == selectedFascia_))
                    selectedFascia_ = static_cast<int>(i);
            }
            ImGui::EndCombo();
        }
        ImGui::TextDisabled("id: %s  layer: %s", f.id.c_str(),
                            anatomicalLayerDisplayName(f.layer));
        ImGui::Text("Region: %s  anchors: %s -> %s",
                    characterRegionDisplayName(f.region),
                    characterBoneDisplayName(f.boneA),
                    characterBoneDisplayName(f.boneB));
        ImGui::Text("Thickness: %.4f m  Width: %.3f m  Stiffness: %.2f  "
                    "Wraps joint: %s", f.thickness, f.width, f.stiffness,
                    f.wrapsJoint ? "yes" : "no");
        ImGui::Text("Class: %s  Geometry: %s  Passage: %s",
                    connectiveTissueClassName(f.classification),
                    f.geometryKind.c_str(), f.passage.c_str());
    }
    ImGui::Separator();
    if (ImGui::Button("Isolate Selected Connective Structure")) {
        CharacterAnatomyProfile& editable = controller_->editProfile();
        if (!tendons.empty())
            editable.isolatedConnectiveStructure =
                tendons[static_cast<size_t>(std::clamp(
                    selectedTendon_, 0, static_cast<int>(tendons.size()) - 1))].id;
        editable.visualizationMode =
            CharacterVisualizationMode::ConnectiveIsolation;
        controller_->commitAnatomyEdit(0);
    }
    ImGui::SameLine();
    if (ImGui::Button("Show All Connective Tissue")) {
        controller_->editProfile().visualizationMode =
            CharacterVisualizationMode::ConnectiveTissue;
        controller_->commitAnatomyEdit(0);
    }
    if (ImGui::Button("Toggle Tendon Layer")) {
        controller_->setLayerVisible(AnatomicalLayer::Tendon,
            !controller_->isLayerVisible(AnatomicalLayer::Tendon));
    }
    ImGui::SameLine();
    if (ImGui::Button("Toggle Fascia Layers")) {
        const bool vis = controller_->isLayerVisible(AnatomicalLayer::FasciaDeep);
        controller_->editProfile().setLayerVisible(AnatomicalLayer::FasciaSuperficial, !vis);
        controller_->editProfile().setLayerVisible(AnatomicalLayer::FasciaDeep, !vis);
        controller_->commitAnatomyEdit(0);
    }
}

void HumanCharacterStudioWidget::renderFatEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    FatDistribution& fat = profile.fat;
    bool changed = false;
    uint64_t dirty = 0;
    auto slider = [&](const char* label, float* value, float lo, float hi,
                      uint64_t mask) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            changed = true;
            dirty |= mask;
        }
    };
    const uint64_t all = kAllCharacterRegionsMask;
    const uint64_t face = facialMask();
    slider("Overall Body Fat", &fat.overallBodyFat, 0.0f, 1.0f, all);
    slider("Subcutaneous", &fat.subcutaneous, 0.0f, 1.0f, all);
    slider("Deep Subcutaneous", &fat.deepSubcutaneous, 0.0f, 1.0f, all);
    slider("Superficial Fraction", &fat.superficialFraction, 0.0f, 1.0f, all);
    slider("Fibrous Septa Density", &fat.septaDensity, 0.0f, 1.0f, all);
    slider("Visceral", &fat.visceral, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::Abdomen));
    slider("Facial Buccal", &fat.facialBuccal, 0.0f, 1.0f, face);
    slider("Facial Malar", &fat.facialMalar, 0.0f, 1.0f, face);
    slider("Neck", &fat.neck, 0.0f, 1.0f, characterRegionBit(CharacterRegion::Neck));
    slider("Chest", &fat.chest, 0.0f, 1.0f, characterRegionBit(CharacterRegion::Thorax));
    slider("Back", &fat.back, 0.0f, 1.0f, characterRegionBit(CharacterRegion::Thorax));
    slider("Abdominal", &fat.abdominal, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::Abdomen));
    slider("Flank", &fat.flank, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::Abdomen));
    slider("Hip", &fat.hip, 0.0f, 1.0f, characterRegionBit(CharacterRegion::Pelvis));
    slider("Gluteal", &fat.gluteal, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::Pelvis));
    slider("Thigh", &fat.thigh, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::LeftThigh) |
           characterRegionBit(CharacterRegion::RightThigh));
    slider("Arm", &fat.arm, 0.0f, 1.0f, armMask());
    slider("Calf", &fat.calf, 0.0f, 1.0f,
           characterRegionBit(CharacterRegion::LeftLowerLeg) |
           characterRegionBit(CharacterRegion::RightLowerLeg));
    slider("Around Joints", &fat.aroundJoints, 0.0f, 1.0f, limbMask());
    slider("Fat Asymmetry", &fat.asymmetry, -1.0f, 1.0f, all);
    if (changed) controller_->commitAnatomyEdit(dirty);
    ImGui::Separator();
    if (ImGui::BeginCombo("Preset", bodyTypePresetDisplayName(profile.bodyType))) {
        for (size_t i = 0; i < kBodyTypePresetCount; ++i) {
            const auto preset = static_cast<BodyTypePreset>(i);
            if (ImGui::Selectable(bodyTypePresetDisplayName(preset))) {
                controller_->editProfile().applyBodyType(preset);
                controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Fat layers pad the skin silhouette independently of "
                        "bones/muscles; visceral fat only expands the abdomen.");
}

void HumanCharacterStudioWidget::renderSkinEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    SkinParameters& skin = profile.skin;
    bool changed = false;
    bool geometryChanged = false;
    bool inspectionChanged = false;
    uint64_t dirty = 0;
    auto globalMat = [&](const char* label, float* value, float lo, float hi) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            changed = true;
            dirty |= kAllCharacterRegionsMask;
        }
    };
    auto globalGeo = [&](const char* label, float* value, float lo, float hi) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            changed = true;
            geometryChanged = true;
            dirty |= kAllCharacterRegionsMask;
        }
    };
    ImGui::TextDisabled("Skin inspection");
    const uint32_t activeInspection =
        characterVisualizationSkinInspectionMode(profile.visualizationMode);
    const char* inspectionLabels[] = {
        "Shaded Skin", "Skin Albedo", "Skin Pores", "Skin Normals",
        "Skin Roughness", "Skin Pigmentation", "Skin SSS",
        "Skin Regional Parameters", "Skin Eumelanin", "Skin Pheomelanin",
        "Skin Blood (Oxy/Deoxy)", "Skin Carotenoid"};
    const CharacterVisualizationMode inspectionModes[] = {
        CharacterVisualizationMode::Skin,
        CharacterVisualizationMode::SkinAlbedo,
        CharacterVisualizationMode::SkinPores,
        CharacterVisualizationMode::SkinNormals,
        CharacterVisualizationMode::SkinRoughness,
        CharacterVisualizationMode::SkinPigmentation,
        CharacterVisualizationMode::SkinSss,
        CharacterVisualizationMode::SkinRegions,
        CharacterVisualizationMode::SkinEumelanin,
        CharacterVisualizationMode::SkinPheomelanin,
        CharacterVisualizationMode::SkinBlood,
        CharacterVisualizationMode::SkinCarotenoid};
    if (ImGui::BeginCombo(
            "Inspection Mode",
            inspectionLabels[std::min(activeInspection, 11u)])) {
        for (uint32_t i = 0u; i <= 11u; ++i) {
            if (ImGui::Selectable(inspectionLabels[i], activeInspection == i)) {
                profile.visualizationMode = inspectionModes[i];
                inspectionChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (activeInspection != 0u) {
        ImGui::TextDisabled(
            "Albedo: unlit skin colour. Pores: R pores / G follicles / B "
            "ridges. Normals: perturbed micro-normal. Roughness: grayscale "
            "effective roughness. Pigmentation: model R eumelanin / G "
            "pheomelanin / B blood, legacy R melanin / G freckles / B blush. "
            "SSS: R strength / G thickness / B transmittance. Regional: "
            "region hue x texture strength. Eumelanin/Pheomelanin/Blood/"
            "Carotenoid: grayscale or R oxy / G deoxy / B total; legacy "
            "mode mirrors legacy melanin as eumelanin placeholder.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Dermatological pigmentation");
    SkinPigmentation& pig = skin.pigmentation;
    if (ImGui::Checkbox("Chromophore Model (v4 authoritative)",
                        &pig.useChromophoreModel)) {
        changed = true;
        dirty |= kAllCharacterRegionsMask;
    }
    if (pig.useChromophoreModel) {
        ImGui::TextDisabled(
            "Authoring controls in [0,1], relative optical loads (not molar "
            "concentrations). Blood/carotenoid affect linear-light optical "
            "response; no cosmetic undertone RGB exists.");
        globalMat("Eumelanin", &pig.eumelanin, 0.0f, 1.0f);
        globalMat("Pheomelanin", &pig.pheomelanin, 0.0f, 1.0f);
        globalMat("Oxyhaemoglobin", &pig.oxyHaemoglobin, 0.0f, 1.0f);
        globalMat("Deoxyhaemoglobin", &pig.deoxyHaemoglobin, 0.0f, 1.0f);
        globalMat("Carotenoid", &pig.carotenoid, 0.0f, 1.0f);
        ImGui::TextDisabled(
            "Legacy scalar melanin stored: %.2f (inactive; model edits never "
            "overwrite it).", skin.melanin);
        if (ImGui::Button("Use Legacy Scalar Path (keep chromophores)")) {
            pig.useChromophoreModel = false;
            changed = true;
            dirty |= kAllCharacterRegionsMask;
        }
    } else {
        ImGui::TextDisabled(
            "Legacy scalar melanin path active (schema-3 appearance).");
        globalMat("Legacy Melanin (compat)", &skin.melanin, 0.0f, 1.0f);
        if (ImGui::Button("Convert Legacy Melanin to Chromophore Model")) {
            pig.deriveFromLegacyMelanin(skin.melanin);
            changed = true;
            dirty |= kAllCharacterRegionsMask;
        }
        ImGui::TextDisabled(
            "Stored chromophore controls: eum %.2f, pheo %.2f, oxy %.2f, "
            "deoxy %.2f, carot %.2f (preserved until explicit conversion).",
            pig.eumelanin, pig.pheomelanin, pig.oxyHaemoglobin,
            pig.deoxyHaemoglobin, pig.carotenoid);
    }
    ImGui::Separator();
    ImGui::TextDisabled("Global skin material");
    globalGeo("Epidermis Thickness (mm)", &skin.epidermisThicknessMm, 0.02f, 0.30f);
    globalGeo("Dermis Thickness (mm)", &skin.dermisThicknessMm, 0.4f, 4.0f);
    globalGeo("Elasticity", &skin.elasticity, 0.0f, 1.0f);
    globalGeo("Tension", &skin.tension, 0.0f, 1.0f);
    globalMat("Roughness", &skin.roughness, 0.0f, 1.0f);
    globalMat("Pore Size", &skin.poreSize, 0.0f, 1.0f);
    globalMat("Pore Frequency", &skin.poreFrequency, 0.0f, 1.0f);
    globalMat("Pore Intensity", &skin.poreIntensity, 0.0f, 1.0f);
    globalMat("Micro-Normal Strength", &skin.microNormalStrength, 0.0f, 1.0f);
    globalMat("Fine Detail Scale", &skin.fineDetailScale, 0.0f, 1.0f);
    globalMat("Macro Colour Variation", &skin.macroColourVariation, 0.0f, 1.0f);
    globalMat("Follicle Intensity", &skin.follicleIntensity, 0.0f, 1.0f);
    globalMat("Freckle Intensity", &skin.freckleIntensity, 0.0f, 1.0f);
    globalMat("Wrinkle Depth", &skin.wrinkleDepth, 0.0f, 1.0f);
    globalMat("Subsurface Scattering", &skin.sssStrength, 0.0f, 1.0f);
    globalMat("Oiliness", &skin.oiliness, 0.0f, 1.0f);
    globalGeo("Stratum Corneum Fraction", &skin.stratumCorneumFraction, 0.05f, 0.80f);
    globalGeo("Papillary Dermis Fraction", &skin.papillaryDermisFraction, 0.05f, 0.80f);
    globalGeo("Hair Follicle Density", &skin.hairFollicleDensity, 0.0f, 1.0f);
    globalGeo("Sebaceous Gland Density", &skin.sebaceousGlandDensity, 0.0f, 1.0f);
    globalGeo("Eccrine Gland Density", &skin.eccrineGlandDensity, 0.0f, 1.0f);
    globalGeo("Apocrine Gland Density", &skin.apocrineGlandDensity, 0.0f, 1.0f);
    ImGui::Separator();
    ImGui::TextDisabled("Regional controls");
    selectedRegion_ = std::clamp(selectedRegion_, 0,
                                 static_cast<int>(kCharacterRegionCount) - 1);
    if (ImGui::BeginCombo("Region Modifiers",
                          characterRegionDisplayName(
                              static_cast<CharacterRegion>(selectedRegion_)))) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i) {
            if (ImGui::Selectable(characterRegionDisplayName(
                                      static_cast<CharacterRegion>(i)),
                                  static_cast<int>(i) == selectedRegion_))
                selectedRegion_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    SkinRegionModifiers& m = skin.region[static_cast<size_t>(selectedRegion_)];
    bool regionChanged = false;
    bool regionGeometryChanged = false;
    auto regionMat = [&](const char* label, float* value) {
        if (ImGui::SliderFloat(label, value, 0.2f, 2.5f))
            regionChanged = true;
    };
    auto regionGeo = [&](const char* label, float* value) {
        if (ImGui::SliderFloat(label, value, 0.2f, 2.5f)) {
            regionChanged = true;
            regionGeometryChanged = true;
        }
    };
    regionGeo("Region Thickness", &m.thickness);
    regionGeo("Region Elasticity", &m.elasticity);
    regionGeo("Region Tension", &m.tension);
    regionMat("Region Roughness", &m.roughness);
    regionMat("Region Pore Size", &m.pore);
    regionMat("Region Pore Frequency", &m.poreFrequency);
    regionMat("Region Pore Intensity", &m.poreIntensity);
    regionMat("Region Micro-Normal", &m.microNormal);
    regionMat("Region Fine Detail", &m.fineDetail);
    regionMat("Region Macro Colour", &m.macroColour);
    regionMat("Region Follicle", &m.follicle);
    regionMat("Region Freckle", &m.freckle);
    regionMat("Region Wrinkle", &m.wrinkle);
    regionMat("Region SSS", &m.sss);
    regionMat("Region Oiliness", &m.oiliness);
    regionMat("Region Legacy Melanin", &m.melanin);
    if (pig.useChromophoreModel) {
        regionMat("Region Eumelanin", &m.eumelanin);
        regionMat("Region Pheomelanin", &m.pheomelanin);
        regionMat("Region Oxyhaemoglobin", &m.oxyHaemoglobin);
        regionMat("Region Deoxyhaemoglobin", &m.deoxyHaemoglobin);
        regionMat("Region Carotenoid", &m.carotenoid);
    }
    if (regionChanged) {
        changed = true;
        geometryChanged = geometryChanged || regionGeometryChanged;
        dirty |= characterRegionBit(static_cast<CharacterRegion>(selectedRegion_));
    }
    if (inspectionChanged || (changed && geometryChanged)) {
        controller_->commitAnatomyEdit(changed ? dirty : 0u);
    } else if (changed) {
        controller_->commitSkinMaterialEdit(dirty);
    }
    const auto region = static_cast<CharacterRegion>(selectedRegion_);
    ImGui::TextDisabled(
        "Effective chromophores (model): eum %.2f / pheo %.2f / oxy %.2f / "
        "deoxy %.2f / carot %.2f", skin.regionEumelanin(region),
        skin.regionPheomelanin(region), skin.regionOxyHaemoglobin(region),
        skin.regionDeoxyHaemoglobin(region), skin.regionCarotenoid(region));
    const SkinDerivedAppearance preview =
        SkinOpticalModel::evaluate(skin, region);
    const auto toSrgb = [](float value) {
        const float v = std::clamp(value, 0.0f, 1.0f);
        return v <= 0.0031308f
            ? 12.92f * v
            : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
    };
    const ImVec4 swatch(toSrgb(preview.linearRgb.r),
                        toSrgb(preview.linearRgb.g),
                        toSrgb(preview.linearRgb.b), 1.0f);
    ImGui::ColorButton("Derived Appearance", swatch,
                       ImGuiColorEditFlags_NoAlpha |
                           ImGuiColorEditFlags_NoPicker |
                           ImGuiColorEditFlags_NoTooltip,
                       ImVec2(22.0f, 22.0f));
    ImGui::SameLine();
    ImGui::TextDisabled(
        "Derived %s (warmth %.2f, sat %.2f, linear %.3f %.3f %.3f) - colour "
        "model only, not identity",
        skinUndertoneClassName(preview.undertone), preview.warmth,
        preview.saturation, preview.linearRgb.r, preview.linearRgb.g,
        preview.linearRgb.b);
    ImGui::TextDisabled(
        "Effective: %.2f mm thick, pore freq %.2f / int %.2f, micro-normal "
        "%.2f, fine %.2f, macro %.2f, follicle %.2f, freckle %.2f",
        skin.totalThicknessMm(region), skin.regionPoreFrequency(region),
        skin.regionPoreIntensity(region), skin.regionMicroNormal(region),
        skin.regionFineDetail(region), skin.regionMacroColour(region),
        skin.regionFollicle(region), skin.regionFreckle(region));
    const float sampleWrinkle = skin.wrinkleField(region, {0.05f, 0.2f, 0.02f},
                                                  1.0f, 0.0f, 0.02f, 0.2f);
    ImGui::TextDisabled("Sample deformation wrinkle mask: %.3f  depth %.4f mm",
                        sampleWrinkle,
                        skin.wrinkleDepthAt(region, {0.05f, 0.2f, 0.02f},
                                            1.0f, 0.0f, 0.02f, 0.2f) * 1000.0f);
}

void HumanCharacterStudioWidget::renderHairEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    HairBiologyProfile& hair = profile.hair;
    bool hairChanged = false;
    bool geometryChanged = false;
    bool inspectionChanged = false;
    auto slider = [&](const char* label, float* value, float lo, float hi,
                      bool geometry = false) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            hairChanged = true;
            if (geometry) geometryChanged = true;
        }
    };
    ImGui::TextDisabled("Hair inspection (appended modes; ids unchanged)");
    const uint32_t activeHair =
        characterVisualizationHairInspectionMode(profile.visualizationMode);
    const char* hairDiagLabels[] = {
        "Shaded Hair", "Hair Density", "Hair Fibre Direction",
        "Hair Root Placement", "Hair Pigment", "Hairline Coverage",
        "Hair LOD"};
    const CharacterVisualizationMode hairDiagModes[] = {
        CharacterVisualizationMode::Complete,
        CharacterVisualizationMode::HairDensity,
        CharacterVisualizationMode::HairDirection,
        CharacterVisualizationMode::HairRoots,
        CharacterVisualizationMode::HairPigment,
        CharacterVisualizationMode::HairlineCoverage,
        CharacterVisualizationMode::HairLod};
    if (ImGui::BeginCombo("Hair Diagnostic Mode",
                          hairDiagLabels[std::min(activeHair, 6u)])) {
        for (uint32_t i = 0u; i <= 6u; ++i) {
            if (ImGui::Selectable(hairDiagLabels[i], activeHair == i)) {
                profile.visualizationMode = hairDiagModes[i];
                inspectionChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (activeHair != 0u) {
        ImGui::TextDisabled(
            "Density: coverage/region colour. Direction: fibre tangent RGB. "
            "Roots: root proximity glow. Pigment: R eumelanin / G pheomelanin "
            "/ B grey-white. Hairline: scalp coverage map. LOD: near green / "
            "medium yellow / far cap.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Scalp grooming and hairline");
    slider("Scalp Density", &hair.scalpDensity, 0.0f, 1.0f);
    slider("Scalp Fibre Length (mm)", &hair.scalpLengthMm, 0.5f, 400.0f);
    slider("Hairline Height", &hair.hairlineHeight, 0.0f, 1.0f, true);
    slider("Temporal Recession", &hair.temporalRecession, 0.0f, 1.0f, true);
    slider("Crown Coverage", &hair.crownCoverage, 0.0f, 1.0f, true);
    slider("Sideburn Length", &hair.sideburnLength, 0.0f, 1.0f, true);
    slider("Hairline Shape", &hair.hairlineShape, 0.0f, 1.0f);
    slider("Hairline Asymmetry", &hair.asymmetry, 0.0f, 1.0f, true);
    ImGui::Separator();
    ImGui::TextDisabled("Fibre shaft, curl and growth");
    slider("Fibre Diameter (um)", &hair.fibreDiameterMicrometres, 15.0f,
           140.0f);
    slider("Curl Radius (mm)", &hair.curlRadiusMm, 3.0f, 500.0f);
    slider("Curl Amount", &hair.curlAmount, 0.0f, 1.0f);
    slider("Waviness (independent)", &hair.waviness, 0.0f, 1.0f);
    slider("Root-to-Tip Taper", &hair.taper, 0.05f, 0.95f);
    slider("Inclination From Normal (deg)", &hair.inclinationDegrees, 0.0f,
           88.0f);
    slider("Local Growth Direction Bias", &hair.growthDirectionBias, -1.0f,
           1.0f);
    slider("Fibre Roughness", &hair.roughness, 0.0f, 1.0f);
    slider("Directional Specular", &hair.specularStrength, 0.0f, 1.0f);
    slider("Clumping", &hair.clumping, 0.0f, 1.0f);
    slider("Per-Strand Variation", &hair.perStrandVariation, 0.0f, 1.0f);
    slider("Vellus Fraction (continuous)", &hair.vellusFraction, 0.0f, 1.0f);
    slider("Variation Intensity", &hair.variationIntensity, 0.0f, 1.0f);
    ImGui::TextDisabled("Stable hair seed: %llu (algorithm v%u)",
                        static_cast<unsigned long long>(hair.seed),
                        HairBiologyProfile::kAlgorithmVersion);
    ImGui::Separator();
    ImGui::TextDisabled("Hair pigmentation (independent from skin)");
    HairPigmentation& pig = hair.pigmentation;
    slider("Eumelanin", &pig.eumelanin, 0.0f,
           HairPigmentation::kMaxMelanin);
    slider("Pheomelanin", &pig.pheomelanin, 0.0f,
           HairPigmentation::kMaxMelanin);
    slider("Grey / White Fraction", &pig.greyWhiteFraction, 0.0f, 1.0f);
    slider("Fibre Colour Variation", &pig.fibreVariation, 0.0f, 1.0f);
    slider("Regional Colour Variation", &pig.regionalVariation, 0.0f, 1.0f);
    ImGui::Separator();
    ImGui::TextDisabled("Facial hair grooming");
    slider("Beard Length (mm)", &hair.beardLengthMm, 0.3f, 80.0f);
    slider("Moustache Length (mm)", &hair.moustacheLengthMm, 0.3f, 80.0f);
    slider("Beard Grooming / Trim", &hair.beardGrooming, 0.0f, 1.0f);
    slider("Body Hair Length (mm)", &hair.bodyHairLengthMm, 0.3f, 80.0f);
    ImGui::TextDisabled("Regional coverage (density 0..1)");
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        if (hairDomainUsesExistingGeometry(d)) continue;
        float& density = hair.regionalDensity[i];
        if (ImGui::SliderFloat(hairDomainDisplayName(d), &density, 0.0f,
                               1.0f)) {
            hairChanged = true;
            if (hairDomainIsFacial(d)) geometryChanged = true; // facial roots
        }
    }
    // Existing eyebrow/eyelash controls remain authoritative and are not
    // duplicated; they are surfaced here for convenience and use the existing
    // facial generators through a facial-region geometry rebuild.
    ImGui::Separator();
    ImGui::TextDisabled("Eyebrows and eyelashes (existing generators)");
    FacialParameters& face = profile.face;
    auto faceSlider = [&](const char* label, float* value, float lo,
                          float hi) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            hairChanged = true;
            geometryChanged = true;
        }
    };
    faceSlider("Upper Eyelash Density", &face.upperEyelashDensity, 0.0f, 1.0f);
    faceSlider("Lower Eyelash Density", &face.lowerEyelashDensity, 0.0f, 1.0f);
    faceSlider("Eyelash Length", &face.eyelashLength, 0.0f, 1.0f);
    faceSlider("Eyelash Thickness", &face.eyelashThickness, 0.0f, 1.0f);
    faceSlider("Eyelash Curvature", &face.eyelashCurvature, 0.0f, 1.0f);
    faceSlider("Eyelash Variation", &face.eyelashVariation, 0.0f, 1.0f);
    faceSlider("Brow Height", &face.browHeight, 0.0f, 1.0f);
    faceSlider("Brow Arch", &face.browArch, 0.0f, 1.0f);
    faceSlider("Brow Thickness", &face.browThickness, 0.0f, 1.0f);
    faceSlider("Brow Prominence", &face.browProminence, 0.0f, 1.0f);
    // Per-domain regional adjustment selector (length/diameter/curl/pigment).
    selectedHairDomain_ = std::clamp(selectedHairDomain_, 0,
                                     static_cast<int>(kHairDomainCount) - 1);
    const HairDomain selected =
        static_cast<HairDomain>(selectedHairDomain_);
    if (ImGui::BeginCombo("Regional Domain",
                          hairDomainDisplayName(selected))) {
        for (size_t i = 0; i < kHairDomainCount; ++i) {
            const HairDomain d = static_cast<HairDomain>(i);
            if (ImGui::Selectable(hairDomainDisplayName(d),
                                  static_cast<int>(i) ==
                                      selectedHairDomain_))
                selectedHairDomain_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    const size_t di = static_cast<size_t>(selected);
    slider("Region Length Scale", &hair.regionalLengthScale[di], 0.15f, 4.0f);
    slider("Region Diameter Scale", &hair.regionalDiameterScale[di], 0.35f,
           2.5f);
    slider("Region Curl Scale", &hair.regionalCurlScale[di], 0.0f, 2.5f);
    slider("Region Eumelanin Scale", &hair.regionalEumelaninScale[di], 0.2f,
           2.5f);
    slider("Region Pheomelanin Scale", &hair.regionalPheomelaninScale[di],
           0.2f, 2.5f);
    slider("Region Grey Scale", &hair.regionalGreyScale[di], 0.0f, 3.0f);
    ImGui::Separator();
    // Derived readouts and GPU memory estimate.
    HairSystemMetrics metrics = CharacterHairSystem::estimateMetrics(profile);
    const CharacterDiagnostics& diag = controller_->diagnostics();
    if (diag.hairStrandCount > 0u && !geometryChanged) {
        metrics.emittedStrandCount = diag.hairStrandCount;
        metrics.gpuStrandRecords = diag.hairStrandCount;
        metrics.gpuBvhNodeCount = diag.hairBvhNodeCount;
        metrics.gpuWordCount = diag.hairWordCount;
        metrics.gpuBytes = diag.hairBytes;
    }
    const ImVec4 hairSwatch(
        std::clamp(metrics.srgb.r, 0.0f, 1.0f),
        std::clamp(metrics.srgb.g, 0.0f, 1.0f),
        std::clamp(metrics.srgb.b, 0.0f, 1.0f), 1.0f);
    ImGui::ColorButton("Hair Pigment Swatch", hairSwatch,
                       ImGuiColorEditFlags_NoAlpha |
                           ImGuiColorEditFlags_NoPicker |
                           ImGuiColorEditFlags_NoTooltip,
                       ImVec2(22.0f, 22.0f));
    ImGui::SameLine();
    ImGui::TextDisabled(
        "Effective eum %.2f / pheo %.2f / grey %.2f - linear %.3f %.3f %.3f "
        "(independent from skin chromophores)",
        metrics.effectiveEumelanin, metrics.effectivePheomelanin,
        metrics.effectiveGreyFraction, metrics.linearRgb.r,
        metrics.linearRgb.g, metrics.linearRgb.b);
    ImGui::TextDisabled(
        "Estimated fibres: scalp %u / facial %u / body %u / existing "
        "brow+lash SDF %u (total emitted %u)",
        metrics.estimatedScalpStrands, metrics.estimatedFacialStrands,
        metrics.estimatedBodyStrands,
        metrics.estimatedExistingGeometryStrands,
        metrics.emittedStrandCount);
    ImGui::TextDisabled(
        "Average fibre: %.1f um diameter, %.1f mm length; GPU block: %u "
        "strands, %u BVH nodes, %u vec4 words, %.1f KiB (peak cap %u strands "
        "= %.1f KiB)",
        metrics.averageDiameterMicrometres, metrics.averageLengthMm,
        metrics.gpuStrandRecords, metrics.gpuBvhNodeCount,
        metrics.gpuWordCount,
        static_cast<double>(metrics.gpuBytes) / 1024.0,
        metrics.gpuPeakCapacityStrands,
        static_cast<double>(metrics.gpuPeakCapacityBytes) / 1024.0);
    ImGui::TextDisabled(
        "LOD thresholds: near < %.2f m detailed fibres, medium < %.2f m "
        "clumped/reduced detail, far >= %.2f m compact scalp cap. Current "
        "editor LOD: %s. Measured build %.2f ms, incremental edits %u.",
        CharacterHairGpuBuffer::kNearLodDistanceM,
        CharacterHairGpuBuffer::kMediumLodDistanceM,
        CharacterHairGpuBuffer::kFarLodDistanceM,
        CharacterHairSystem::lodLabel(metrics.currentLodLevel),
        diag.lastHairBuildMs, diag.hairIncrementalUpdateCount);
    if (inspectionChanged || geometryChanged) {
        uint64_t dirty = geometryChanged ? facialMask() : 0u;
        if (geometryChanged) dirty |= kAllCharacterRegionsMask;
        controller_->commitAnatomyEdit(dirty);
    } else if (hairChanged) {
        controller_->commitHairMaterialEdit();
    }
}

void HumanCharacterStudioWidget::renderFaceEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    FacialParameters& face = profile.face;
    bool changed = false;
    auto slider = [&](const char* label, float* value, float lo, float hi) {
        if (ImGui::SliderFloat(label, value, lo, hi)) changed = true;
    };
    static const char* groups[] = {
        "Proportions & Symmetry",
        "Eyes & Brows",
        "Eyelids & Eyelashes",
        "Nose",
        "Lips & Mouth",
        "Cheeks, Jaw & Chin",
        "Ears",
        "Action Units",
        "Presets & Reset",
    };
    constexpr int kFaceGroupCount =
        static_cast<int>(sizeof(groups) / sizeof(groups[0]));
    faceSubPage_ = std::clamp(faceSubPage_, 0, kFaceGroupCount - 1);
    if (ImGui::BeginCombo("Facial group", groups[faceSubPage_])) {
        for (int i = 0; i < kFaceGroupCount; ++i) {
            if (ImGui::Selectable(groups[i], i == faceSubPage_))
                faceSubPage_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();

    if (faceSubPage_ == 0) {
        ImGui::TextDisabled("Craniofacial proportions and symmetry");
        slider("Face Width", &face.faceWidth, 0.80f, 1.25f);
        slider("Face Height", &face.faceHeight, 0.88f, 1.15f);
        slider("Forehead Height", &face.foreheadHeight, 0.0f, 1.0f);
        slider("Facial Asymmetry", &face.asymmetry, -1.0f, 1.0f);
        ImGui::TextDisabled("All facial structure is anchored to landmarks "
                            "(brows, orbits, nasal bridge/tip/alae, lips, "
                            "chin, mandible, ears) derived from these controls.");
    } else if (faceSubPage_ == 1) {
        ImGui::TextDisabled("Eyes, orbits and brows");
        slider("Eye Size", &face.eyeSize, 0.65f, 1.5f);
        slider("Eye Spacing", &face.eyeSpacing, 0.75f, 1.35f);
        slider("Eye Socket Depth", &face.eyeSocketDepth, 0.0f, 1.0f);
        slider("Eye Depth", &face.eyeDepth, 0.0f, 1.0f);
        slider("Iris Size", &face.irisSize, 0.25f, 0.85f);
        slider("Pupil Size", &face.pupilSize, 0.12f, 0.85f);
        slider("Gaze Yaw (deg)", &face.gazeYawDeg, -45.0f, 45.0f);
        slider("Gaze Pitch (deg)", &face.gazePitchDeg, -35.0f, 35.0f);
        slider("Eyelid Open Left", &face.eyelidOpenLeft, 0.0f, 1.0f);
        slider("Eyelid Open Right", &face.eyelidOpenRight, 0.0f, 1.0f);
        slider("Brow Height", &face.browHeight, 0.0f, 1.0f);
        slider("Brow Arch", &face.browArch, 0.0f, 1.0f);
        slider("Brow Thickness", &face.browThickness, 0.0f, 1.0f);
        slider("Brow Prominence", &face.browProminence, 0.0f, 1.0f);
    } else if (faceSubPage_ == 2) {
        ImGui::TextDisabled("Eyelid folds, margins, tearline and lash fibres");
        slider("Eyelid Fold Prominence", &face.eyelidFoldProminence, 0.0f, 1.0f);
        slider("Eyelid Margin Definition", &face.eyelidMarginDefinition, 0.0f, 1.0f);
        slider("Tearline Appearance", &face.tearlineAppearance, 0.0f, 1.0f);
        slider("Upper Eyelash Density", &face.upperEyelashDensity, 0.0f, 1.0f);
        slider("Lower Eyelash Density", &face.lowerEyelashDensity, 0.0f, 1.0f);
        slider("Eyelash Length", &face.eyelashLength, 0.0f, 1.0f);
        slider("Eyelash Thickness", &face.eyelashThickness, 0.0f, 1.0f);
        slider("Eyelash Curvature", &face.eyelashCurvature, 0.0f, 1.0f);
        slider("Eyelash Variation", &face.eyelashVariation, 0.0f, 1.0f);
    } else if (faceSubPage_ == 3) {
        ImGui::TextDisabled("Continuous external nose and recessed nostrils");
        slider("Nose Bridge Height", &face.noseBridgeHeight, 0.0f, 1.0f);
        slider("Nose Bridge Width", &face.noseBridgeWidth, 0.0f, 1.0f);
        slider("Nose Tip Projection", &face.noseTipProjection, 0.0f, 1.0f);
        slider("Nose Tip Width", &face.noseTipWidth, 0.0f, 1.0f);
        slider("Nose Tip Rotation (deg)", &face.noseTipRotationDeg, -35.0f, 35.0f);
        slider("Nose Tip Shape", &face.noseTipShape, 0.0f, 1.0f);
        slider("Nostril Width", &face.nostrilWidth, 0.0f, 1.0f);
        slider("Nostril Flare", &face.nostrilFlare, 0.0f, 1.0f);
        slider("Cartilage Thickness", &face.cartilageThickness, 0.0f, 1.0f);
    } else if (faceSubPage_ == 4) {
        ImGui::TextDisabled("Vermilion lips, philtrum and oral cavity");
        slider("Upper Lip Thickness", &face.upperLipThickness, 0.0f, 1.0f);
        slider("Lower Lip Thickness", &face.lowerLipThickness, 0.0f, 1.0f);
        slider("Philtrum Depth", &face.philtrumDepth, 0.0f, 1.0f);
        slider("Mouth Width", &face.mouthWidth, 0.0f, 1.0f);
        slider("Mouth Open", &face.mouthOpen, 0.0f, 1.0f);
        {
            float jaw = face.facialAction(FacialAction::JawOpen);
            if (ImGui::SliderFloat("Jaw Open", &jaw, 0.0f, 1.0f)) {
                face.setFacialAction(FacialAction::JawOpen, jaw);
                changed = true;
            }
        }
        ImGui::TextDisabled("Mouth opening reveals gingiva, 28 teeth and "
                            "tongue inside the carved oral cavity.");
    } else if (faceSubPage_ == 5) {
        ImGui::TextDisabled("Cheek, jaw and chin structure");
        slider("Jaw Width", &face.jawWidth, 0.0f, 1.0f);
        slider("Chin Projection", &face.chinProjection, 0.0f, 1.0f);
        slider("Chin Height", &face.chinHeight, 0.0f, 1.0f);
        slider("Chin Width", &face.chinWidth, 0.0f, 1.0f);
        slider("Cheekbone Prominence", &face.cheekboneProminence, 0.0f, 1.0f);
        slider("Cheek Fullness", &face.cheekFullness, 0.0f, 1.0f);
        slider("Buccal Fat", &face.buccalFat, 0.0f, 1.0f);
        slider("Malar Fat", &face.malarFat, 0.0f, 1.0f);
    } else if (faceSubPage_ == 6) {
        ImGui::TextDisabled("External ear, concha, canal and lobule");
        slider("Ear Size", &face.earSize, 0.0f, 1.0f);
        slider("Ear Rotation (deg)", &face.earRotationDeg, -40.0f, 40.0f);
        slider("Ear Position", &face.earPosition, 0.0f, 1.0f);
        slider("Ear Projection", &face.earProjection, 0.0f, 1.0f);
    } else if (faceSubPage_ == 7) {
        ImGui::TextDisabled("Continuous facial action units (left/right "
                            "independent, combinable)");
        for (size_t i = 0; i < kFacialActionCount; ++i) {
            const auto action = static_cast<FacialAction>(i);
            ImGui::PushID(static_cast<int>(i));
            float value = face.facialAction(action);
            if (ImGui::SliderFloat(facialActionDisplayName(action),
                                   &value, 0.0f, 1.0f)) {
                face.setFacialAction(action, value);
                changed = true;
            }
            ImGui::PopID();
        }
    } else {
        ImGui::TextDisabled("Expression presets (composed from action units)");
        for (size_t i = 0; i < kFacialExpressionCount; ++i) {
            const auto expr = static_cast<FacialExpression>(i);
            if (ImGui::Button(facialExpressionDisplayName(expr)))
                controller_->setExpression(
                    expr, expr == FacialExpression::Neutral ? 0.0f : 1.0f);
            if (i + 1 < kFacialExpressionCount && (i % 3) != 2)
                ImGui::SameLine();
        }
        ImGui::Separator();
        if (ImGui::Button("Reset Expressions & Actions"))
            controller_->resetFacialExpressions();
        ImGui::SameLine();
        if (ImGui::Button("Reset Facial Proportions")) {
            face = FacialParameters{};
            changed = true;
        }
        ImGui::Text("Active intensity: %.2f   Jaw %.2f   Blink L %.2f R %.2f",
                    face.expressionIntensity(), face.jawOpen, face.blinkLeft,
                    face.blinkRight);
    }
    if (changed) controller_->commitAnatomyEdit(facialMask());
}

void HumanCharacterStudioWidget::renderEarNoseEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    FacialParameters& face = profile.face;
    bool changed = false;
    changed |= ImGui::SliderFloat("Nose Bridge Height", &face.noseBridgeHeight, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nose Bridge Width", &face.noseBridgeWidth, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nose Tip Projection", &face.noseTipProjection, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nose Tip Width", &face.noseTipWidth, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nose Tip Rotation", &face.noseTipRotationDeg, -35.0f, 35.0f);
    changed |= ImGui::SliderFloat("Nostril Width", &face.nostrilWidth, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nostril Flare", &face.nostrilFlare, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Cartilage Thickness", &face.cartilageThickness, 0.0f, 1.0f);
    ImGui::Separator();
    changed |= ImGui::SliderFloat("Nose Tip Shape", &face.noseTipShape, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Ear Size", &face.earSize, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Ear Rotation", &face.earRotationDeg, -40.0f, 40.0f);
    changed |= ImGui::SliderFloat("Ear Position", &face.earPosition, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Ear Projection", &face.earProjection, 0.0f, 1.0f);
    if (changed)
        controller_->commitAnatomyEdit(
            characterRegionBit(CharacterRegion::Nose) |
            characterRegionBit(CharacterRegion::LeftEar) |
            characterRegionBit(CharacterRegion::RightEar) |
            characterRegionBit(CharacterRegion::Face));
}

void HumanCharacterStudioWidget::renderHandEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    if (ImGui::BeginCombo("Hand", selectedHandSide_ == 0 ? "Left" : "Right")) {
        if (ImGui::Selectable("Left", selectedHandSide_ == 0)) selectedHandSide_ = 0;
        if (ImGui::Selectable("Right", selectedHandSide_ == 1)) selectedHandSide_ = 1;
        ImGui::EndCombo();
    }
    const bool left = selectedHandSide_ == 0;
    HandParameters& hand = left ? profile.leftHand : profile.rightHand;
    bool changed = false;
    changed |= ImGui::SliderFloat("Palm Width", &hand.palmWidth, 0.65f, 1.45f);
    changed |= ImGui::SliderFloat("Palm Length", &hand.palmLength, 0.65f, 1.45f);
    changed |= ImGui::SliderFloat("Palm Thickness", &hand.palmThickness, 0.55f, 1.65f);
    changed |= ImGui::SliderFloat("Thenar Volume", &hand.thenarVolume, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Hypothenar Volume", &hand.hypothenarVolume, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Thumb Opposition", &hand.thumbOpposition, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Thumb Rotation (deg)", &hand.thumbRotationDeg, -75.0f, 75.0f);
    changed |= ImGui::SliderFloat("Tendon Visibility", &hand.tendonVisibility, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Length", &hand.nailLength, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Width", &hand.nailWidth, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Transverse Curvature",
                                  &hand.nailTransverseCurvature, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Longitudinal Curvature",
                                  &hand.nailLongitudinalCurvature, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Plate Thickness",
                                  &hand.nailThickness, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Free Edge",
                                  &hand.nailFreeEdge, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Surface Roughness",
                                  &hand.nailRoughness, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Lunula Visibility",
                                  &hand.nailLunulaVisibility, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Crease Depth", &hand.creaseDepth, 0.0f, 1.0f);
    ImGui::Separator();
    const char* fingerNames[5] = {"Thumb", "Index", "Middle", "Ring", "Little"};
    for (int i = 0; i < 5; ++i) {
        FingerParameters& f = hand.fingers[static_cast<size_t>(i)];
        ImGui::PushID(i);
        ImGui::TextDisabled("%s", fingerNames[i]);
        changed |= ImGui::SliderFloat("Length", &f.lengthScale, 0.65f, 1.45f);
        changed |= ImGui::SliderFloat("Thickness", &f.thickness, 0.55f, 1.6f);
        changed |= ImGui::SliderFloat("Proximal Curl", &f.proximalCurl, -0.15f, 1.60f);
        changed |= ImGui::SliderFloat("Middle Curl", &f.middleCurl, -0.10f, 1.70f);
        changed |= ImGui::SliderFloat("Distal Curl", &f.distalCurl, -0.10f, 1.40f);
        changed |= ImGui::SliderFloat("Spread (deg)", &f.spreadDeg, -22.0f, 22.0f);
        ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Gesture presets");
    for (size_t g = 0; g < kHandGestureCount; ++g) {
        const auto gesture = static_cast<HandGesture>(g);
        if (ImGui::Button(handGestureDisplayName(gesture))) {
            controller_->setHandGesture(left, gesture);
            break;
        }
        if (g + 1 < kHandGestureCount && (g % 3) != 2) ImGui::SameLine();
    }
    if (changed) controller_->commitAnatomyEdit(handMask(left));
}

void HumanCharacterStudioWidget::renderFootEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    if (ImGui::BeginCombo("Foot", selectedFootSide_ == 0 ? "Left" : "Right")) {
        if (ImGui::Selectable("Left", selectedFootSide_ == 0)) selectedFootSide_ = 0;
        if (ImGui::Selectable("Right", selectedFootSide_ == 1)) selectedFootSide_ = 1;
        ImGui::EndCombo();
    }
    const bool left = selectedFootSide_ == 0;
    FootParameters& foot = left ? profile.leftFoot : profile.rightFoot;
    bool changed = false;
    changed |= ImGui::SliderFloat("Length", &foot.lengthScale, 0.65f, 1.45f);
    changed |= ImGui::SliderFloat("Width", &foot.widthScale, 0.65f, 1.45f);
    changed |= ImGui::SliderFloat("Arch Height", &foot.archHeight, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Heel Width", &foot.heelWidth, 0.6f, 1.5f);
    changed |= ImGui::SliderFloat("Heel Projection", &foot.heelProjection, 0.6f, 1.5f);
    changed |= ImGui::SliderFloat("Ankle Alignment (deg)", &foot.ankleAlignmentDeg, -25.0f, 25.0f);
    changed |= ImGui::SliderFloat("Nail Length", &foot.nailLength, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Width", &foot.nailWidth, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Transverse Curvature",
                                  &foot.nailTransverseCurvature, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Longitudinal Curvature",
                                  &foot.nailLongitudinalCurvature, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Plate Thickness",
                                  &foot.nailThickness, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Free Edge",
                                  &foot.nailFreeEdge, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Surface Roughness",
                                  &foot.nailRoughness, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Nail Lunula Visibility",
                                  &foot.nailLunulaVisibility, 0.0f, 1.0f);
    const char* toeNames[5] = {"Hallux", "Toe 2", "Toe 3", "Toe 4", "Toe 5"};
    for (int i = 0; i < 5; ++i) {
        ImGui::PushID(i);
        ImGui::TextDisabled("%s", toeNames[i]);
        changed |= ImGui::SliderFloat("Length", &foot.toeLengthScale[i], 0.45f, 1.6f);
        changed |= ImGui::SliderFloat("Curl", &foot.toeCurl[i], -0.15f, 1.15f);
        changed |= ImGui::SliderFloat("Spread (deg)", &foot.toeSpreadDeg[i], -15.0f, 15.0f);
        ImGui::PopID();
    }
    if (changed) controller_->commitAnatomyEdit(footMask(left));
}

void HumanCharacterStudioWidget::renderPresetsEditor() {
    ImGui::TextDisabled("Pose / demo presets");
    for (size_t i = 0; i < kPosePresetCount; ++i) {
        const auto preset = static_cast<PosePreset>(i);
        if (ImGui::Button(posePresetDisplayName(preset)))
            controller_->applyPosePreset(preset);
        if (i + 1 < kPosePresetCount && (i % 3) != 2) ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Facial expressions");
    for (size_t i = 0; i < kFacialExpressionCount; ++i) {
        const auto expr = static_cast<FacialExpression>(i);
        if (ImGui::Button(facialExpressionDisplayName(expr)))
            controller_->setExpression(expr, expr == FacialExpression::Neutral ? 0.0f : 1.0f);
        if (i + 1 < kFacialExpressionCount && (i % 3) != 2) ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::TextDisabled("Hand gestures");
    for (size_t g = 0; g < kHandGestureCount; ++g) {
        const auto gesture = static_cast<HandGesture>(g);
        ImGui::PushID(static_cast<int>(g));
        if (ImGui::Button((std::string("L ") + handGestureDisplayName(gesture)).c_str()))
            controller_->setHandGesture(true, gesture);
        ImGui::SameLine();
        if (ImGui::Button((std::string("R ") + handGestureDisplayName(gesture)).c_str()))
            controller_->setHandGesture(false, gesture);
        ImGui::PopID();
    }
    ImGui::Separator();
    ImGui::Text("Breathing: %.2f   Jaw: %.2f   Blink L %.2f R %.2f",
                controller_->breathing(), controller_->jawOpen(),
                controller_->leftEyeBlink(), controller_->rightEyeBlink());
}

void HumanCharacterStudioWidget::renderBiomechanicsEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    CharacterBiomechanicsProfile& bio = profile.biomechanics;
    ImGui::TextDisabled("Deterministic musculoskeletal approximation "
                        "(analytic activation, coupling, soft tissue, folds)");
    bool bioChanged = false;
    bioChanged |= ImGui::SliderFloat("Pose Activation Gain",
                                     &bio.poseActivationGain, 0.0f, 2.0f);
    bioChanged |= ImGui::SliderFloat("Antagonist Co-contraction",
                                     &bio.antagonistCoContraction, 0.0f, 0.75f);
    bioChanged |= ImGui::SliderFloat("Soft Tissue Compliance",
                                     &bio.softTissueCompliance, 0.0f, 1.0f);
    bioChanged |= ImGui::SliderFloat("Joint Fold Strength",
                                     &bio.jointFoldStrength, 0.0f, 1.0f);
    bioChanged |= ImGui::SliderFloat("Skin Tension Coupling",
                                     &bio.skinTensionCoupling, 0.0f, 1.0f);
    bioChanged |= ImGui::SliderFloat("Corrective Constraint Strength",
                                     &bio.correctiveConstraintStrength,
                                     0.0f, 1.0f);
    bioChanged |= ImGui::Checkbox("Automatic Pose Activation",
                                  &bio.automaticActivationEnabled);
    bioChanged |= ImGui::Checkbox("Corrective Constraints",
                                  &bio.correctiveConstraintsEnabled);
    if (bioChanged)
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    if (ImGui::Button("Reset Biomechanics & Activation"))
        controller_->resetBiomechanicsControls();
    ImGui::SameLine();
    if (ImGui::Button("Clear Explicit Activation"))
        controller_->clearMuscleActivationOverrides();

    ImGui::Separator();
    ImGui::TextDisabled("Anatomy / deformation layer presets");
    if (ImGui::Button("Full Anatomy"))
        controller_->setVisualizationLayers(
            CharacterVisualizationMode::Complete, 0u);
    ImGui::SameLine();
    if (ImGui::Button("Skeleton"))
        controller_->setVisualizationLayers(CharacterVisualizationMode::Skeleton, 0u);
    ImGui::SameLine();
    if (ImGui::Button("Muscles"))
        controller_->setVisualizationLayers(CharacterVisualizationMode::Muscles, 0u);
    if (ImGui::Button("Skin Only"))
        controller_->setVisualizationLayers(CharacterVisualizationMode::Skin, 0u);
    ImGui::SameLine();
    if (ImGui::Button("Skin + Muscle"))
        controller_->setVisualizationLayers(
            CharacterVisualizationMode::JointDeformation,
            characterVisualizationLayerMask(CharacterVisualizationMode::Skin) |
                anatomicalLayerBit(AnatomicalLayer::Muscle) |
                anatomicalLayerBit(AnatomicalLayer::Tendon));
    ImGui::SameLine();
    if (ImGui::Button("Joint Deformation"))
        controller_->setVisualizationLayers(
            CharacterVisualizationMode::JointDeformation, 0u);
    if (ImGui::Button("Facial"))
        controller_->setVisualizationLayers(CharacterVisualizationMode::Facial, 0u);
    ImGui::SameLine();
    if (ImGui::Button("Restore All Layers")) {
        controller_->editProfile().visibleLayerMask =
            kAllAnatomicalLayersMask;
        controller_->commitAnatomyEdit(0);
    }

    ImGui::Separator();
    ImGui::TextDisabled("Full-body validation poses");
    static const PosePreset kPoses[] = {
        PosePreset::Neutral, PosePreset::RelaxedStanding,
        PosePreset::ArmsRaised, PosePreset::ArmsExtended,
        PosePreset::Squatting, PosePreset::DeepSquat, PosePreset::Lunge,
        PosePreset::Kneeling, PosePreset::Sitting, PosePreset::ForwardBending,
        PosePreset::BackwardExtension, PosePreset::LateralBending,
        PosePreset::TorsoRotation, PosePreset::CombinedBendRotation,
        PosePreset::OneLegBalance, PosePreset::HeadRotation};
    const int poseCount = static_cast<int>(sizeof(kPoses) / sizeof(kPoses[0]));
    for (int i = 0; i < poseCount; ++i) {
        if (ImGui::Button(posePresetDisplayName(kPoses[i])))
            controller_->applyPosePreset(kPoses[i]);
        if (i + 1 < poseCount && (i % 3) != 2) ImGui::SameLine();
    }

    ImGui::Separator();
    ImGui::TextDisabled("Joint articulation");
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    selectedBone_ = std::clamp(selectedBone_, 0,
                               static_cast<int>(skeleton.boneCount()) - 1);
    if (ImGui::BeginCombo("Joint",
                          characterBoneDisplayName(
                              skeleton.boneAt(static_cast<size_t>(selectedBone_)).id))) {
        for (size_t i = 0; i < skeleton.boneCount(); ++i) {
            const SkeletonBone& b = skeleton.boneAt(i);
            if (ImGui::Selectable(characterBoneDisplayName(b.id),
                                  static_cast<int>(i) == selectedBone_))
                selectedBone_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    SkeletonPose& pose = controller_->character().pose();
    const CharacterBoneId joint = skeleton.boneAt(
        static_cast<size_t>(selectedBone_)).id;
    glm::vec3 euler = glm::degrees(glm::eulerAngles(
        pose.localRotations[static_cast<size_t>(joint)]));
    if (ImGui::DragFloat3("Joint Euler (deg)", &euler.x, 0.5f, -180.0f,
                          180.0f)) {
        pose.localRotations[static_cast<size_t>(joint)] =
            quatFromEulerDeg(euler.x, euler.y, euler.z);
        controller_->commitPoseEdit();
    }
    const auto& jointDef = skeleton.boneAt(static_cast<size_t>(selectedBone_)).joint;
    ImGui::TextDisabled("Limits X [%.0f, %.0f]  Y [%.0f, %.0f]  Z [%.0f, %.0f]",
                        jointDef.limitMinDeg.x, jointDef.limitMaxDeg.x,
                        jointDef.limitMinDeg.y, jointDef.limitMaxDeg.y,
                        jointDef.limitMinDeg.z, jointDef.limitMaxDeg.z);
    if (ImGui::Button("Reset Joint"))
        controller_->applyPosePreset(PosePreset::RelaxedStanding);
    ImGui::SameLine();
    if (ImGui::Button("Neutral Pose"))
        controller_->applyPosePreset(PosePreset::Neutral);

    ImGui::Separator();
    ImGui::TextDisabled("Hand & foot poses");
    for (size_t g = 0; g < kHandGestureCount; ++g) {
        const auto gesture = static_cast<HandGesture>(g);
        ImGui::PushID(static_cast<int>(g) + 500);
        if (ImGui::Button(handGestureDisplayName(gesture))) {
            controller_->setHandGesture(true, gesture);
            controller_->setHandGesture(false, gesture);
        }
        ImGui::PopID();
        if (g + 1 < kHandGestureCount && (g % 3) != 2) ImGui::SameLine();
    }
    ImGui::PushID(900);
    if (ImGui::Button("Foot Dorsiflexion")) {
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftAnkle)] =
            quatFromEulerDeg(22.0f, 0.0f, 0.0f);
        pose.localRotations[static_cast<size_t>(CharacterBoneId::RightAnkle)] =
            quatFromEulerDeg(22.0f, 0.0f, 0.0f);
        controller_->commitPoseEdit();
    }
    ImGui::SameLine();
    if (ImGui::Button("Foot Plantarflexion")) {
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftAnkle)] =
            quatFromEulerDeg(-24.0f, 0.0f, 0.0f);
        pose.localRotations[static_cast<size_t>(CharacterBoneId::RightAnkle)] =
            quatFromEulerDeg(-24.0f, 0.0f, 0.0f);
        controller_->commitPoseEdit();
    }
    ImGui::SameLine();
    if (ImGui::Button("Toes Flat")) {
        controller_->editProfile().leftFoot.toeCurl.fill(0.0f);
        controller_->editProfile().rightFoot.toeCurl.fill(0.0f);
        uint64_t mask = characterRegionBit(CharacterRegion::LeftFoot) |
                        characterRegionBit(CharacterRegion::RightFoot) |
                        characterRegionBit(CharacterRegion::LeftFootToes) |
                        characterRegionBit(CharacterRegion::RightFootToes);
        controller_->commitAnatomyEdit(mask);
    }
    ImGui::SameLine();
    if (ImGui::Button("Toes Curled")) {
        controller_->editProfile().leftFoot.toeCurl.fill(0.55f);
        controller_->editProfile().rightFoot.toeCurl.fill(0.55f);
        uint64_t mask = characterRegionBit(CharacterRegion::LeftFoot) |
                        characterRegionBit(CharacterRegion::RightFoot) |
                        characterRegionBit(CharacterRegion::LeftFootToes) |
                        characterRegionBit(CharacterRegion::RightFootToes);
        controller_->commitAnatomyEdit(mask);
    }
    ImGui::PopID();

    ImGui::Separator();
    ImGui::TextDisabled("Antagonistic activation (explicit overrides)");
    struct Pair { const char* label; const char* a; const char* b; };
    static const Pair kPairs[] = {
        {"Left elbow", "BicepsLeft", "TricepsLeft"},
        {"Right elbow", "BicepsRight", "TricepsRight"},
        {"Left knee", "QuadricepsLeft", "HamstringsLeft"},
        {"Right knee", "QuadricepsRight", "HamstringsRight"},
    };
    for (const Pair& pair : kPairs) {
        float a = controller_->muscleActivationByAlias(pair.a);
        float b = controller_->muscleActivationByAlias(pair.b);
        ImGui::PushID(pair.label);
        ImGui::TextDisabled("%s (effective %.2f / %.2f)",
                            pair.label,
                            controller_->effectiveMuscleActivationByAlias(pair.a),
                            controller_->effectiveMuscleActivationByAlias(pair.b));
        if (ImGui::SliderFloat(pair.a, &a, 0.0f, 1.0f, "%.2f"))
            controller_->setMuscleActivationByAlias(pair.a, a);
        ImGui::SameLine();
        if (ImGui::SliderFloat(pair.b, &b, 0.0f, 1.0f, "%.2f"))
            controller_->setMuscleActivationByAlias(pair.b, b);
        ImGui::PopID();
    }

    ImGui::Separator();
    ImGui::TextDisabled("Self-intersection & corrective diagnostics");
    const CharacterIntersectionReport& report = controller_->intersectionReport();
    ImGui::Text("Issues: %zu   Max penetration: %.1f mm   Analysis: %.2f ms",
                report.issues.size(), report.maxPenetration * 1000.0f,
                controller_->diagnostics().lastIntersectionAnalysisMs);
    ImGui::Text("Last pose corrections: %u   Regions rebuilt: %u   "
                "Unitary/partial rebuilds: %llu/%llu",
                controller_->lastPoseCorrectionCount(),
                controller_->diagnostics().lastRebuiltRegionCount,
                static_cast<unsigned long long>(
                    controller_->diagnostics().fullUnitaryRebuilds),
                static_cast<unsigned long long>(
                    controller_->diagnostics().partialPoseRebuilds));
    if (ImGui::Button("Analyze Self-Intersections Now"))
        controller_->analyzeSelfIntersections();
    const size_t shown = std::min<size_t>(report.issues.size(), 6u);
    for (size_t i = 0; i < shown; ++i) {
        const CharacterIntersection& issue = report.issues[i];
        ImGui::Text("  %s: %s / %s  %.1f mm", issue.pairKey.c_str(),
                    characterRegionDisplayName(issue.regionA),
                    characterRegionDisplayName(issue.regionB),
                    issue.penetration * 1000.0f);
    }
    if (report.issues.empty())
        ImGui::TextDisabled("No severe surface intersections in the current pose.");
}

void HumanCharacterStudioWidget::renderLocomotionEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    CharacterMovementProfile& mv = profile.movement;
    ImGui::TextDisabled("Deterministic procedural locomotion, gait, balance, "
                        "IK, contact and gesture controls");
    bool mvChanged = false;
    if (ImGui::CollapsingHeader("Movement profile", ImGuiTreeNodeFlags_DefaultOpen)) {
        mvChanged |= ImGui::SliderFloat("Walk speed (m/s)", &mv.walkSpeed,
                                        0.20f, 2.20f, "%.2f");
        mvChanged |= ImGui::SliderFloat("Run speed (m/s)", &mv.runSpeed,
                                        1.00f, 6.50f, "%.2f");
        if (mv.runSpeed < mv.walkSpeed * 1.05f) mv.runSpeed = mv.walkSpeed * 1.05f;
        mvChanged |= ImGui::SliderFloat("Cadence scale", &mv.cadenceScale,
                                        0.60f, 1.80f, "%.2f");
        mvChanged |= ImGui::SliderFloat("Step length scale",
                                        &mv.stepLengthScale, 0.60f, 1.45f,
                                        "%.2f");
        mvChanged |= ImGui::SliderFloat("Stance half-width (m)",
                                        &mv.stepWidth, 0.06f, 0.20f, "%.3f");
        mvChanged |= ImGui::SliderFloat("Arm swing", &mv.armSwingAmplitude,
                                        0.0f, 2.0f, "%.2f");
        mvChanged |= ImGui::SliderFloat("Pelvic motion", &mv.pelvicMotion,
                                        0.0f, 1.8f, "%.2f");
        mvChanged |= ImGui::SliderFloat("Trunk inclination (deg)",
                                        &mv.trunkInclinationDeg, -10.0f,
                                        25.0f, "%.1f");
        mvChanged |= ImGui::SliderFloat("Head stabilization",
                                        &mv.headStabilization, 0.0f, 1.0f,
                                        "%.2f");
        mvChanged |= ImGui::SliderFloat("Postural correction",
                                        &mv.posturalCorrection, 0.0f, 1.5f,
                                        "%.2f");
        mvChanged |= ImGui::SliderFloat("Movement variation",
                                        &mv.movementVariation, 0.0f, 1.0f,
                                        "%.2f");
        mvChanged |= ImGui::InputScalar("Variation seed",
                                        ImGuiDataType_U32,
                                        &mv.variationSeed);
        mvChanged |= ImGui::SliderFloat("Foot clearance (m)",
                                        &mv.footClearance, 0.02f, 0.25f,
                                        "%.3f");
        mvChanged |= ImGui::SliderFloat("Contact margin (m)",
                                        &mv.footContactMargin, 0.0f, 0.02f,
                                        "%.4f");
        mvChanged |= ImGui::SliderFloat("Ground alignment",
                                        &mv.groundAlignment, 0.0f, 1.0f,
                                        "%.2f");
        if (ImGui::Button("Reset Movement Profile")) {
            mv = CharacterMovementProfile{};
            mvChanged = true;
        }
    }
    if (mvChanged) controller_->commitMovementEdit();

    ImGui::Separator();
    bool enabled = controller_->locomotionEnabled();
    if (ImGui::Checkbox("Enable Locomotion Runtime", &enabled))
        controller_->setLocomotionEnabled(enabled);
    ImGui::SameLine();
    bool paused = controller_->locomotionPaused();
    if (ImGui::Checkbox("Pause", &paused)) controller_->setLocomotionPaused(paused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button("Reset Locomotion")) {
        locomotionSeekTime_ = 0.0f;
        controller_->resetLocomotion();
    }
    ImGui::SameLine();
    if (ImGui::Button("Seek")) controller_->seekLocomotion(locomotionSeekTime_);
    ImGui::DragFloat("Seek time (s)", &locomotionSeekTime_, 0.01f, 0.0f,
                     30.0f, "%.2f");
    ImGui::EndDisabled();

    ImGui::Separator();
    CharacterGroundSurface ground = controller_->locomotionGround();
    bool groundChanged = false;
    int groundPreset = static_cast<int>(ground.preset);
    if (ImGui::BeginCombo("Ground Surface",
                          characterGroundPresetDisplayName(ground.preset))) {
        for (int i = 0; i < static_cast<int>(CharacterGroundSurface::Preset::Count);
             ++i) {
            const auto p = static_cast<CharacterGroundSurface::Preset>(i);
            if (ImGui::Selectable(characterGroundPresetDisplayName(p),
                                  i == groundPreset)) {
                groundPreset = i;
                groundChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (groundChanged)
        ground.preset = static_cast<CharacterGroundSurface::Preset>(groundPreset);
    groundChanged |= ImGui::SliderFloat("Ground base height",
                                        &ground.baseHeight, -1.0f, 1.0f,
                                        "%.2f");
    groundChanged |= ImGui::SliderFloat("Slope (deg)", &ground.slopeDegrees,
                                        -25.0f, 25.0f, "%.1f");
    groundChanged |= ImGui::SliderFloat("Uneven amplitude",
                                        &ground.unevenAmplitude, 0.0f, 0.10f,
                                        "%.3f");
    groundChanged |= ImGui::SliderFloat("Step height", &ground.stepHeight,
                                        0.01f, 0.30f, "%.2f");
    groundChanged |= ImGui::SliderFloat("Step Z", &ground.stepZ, 0.2f, 5.0f,
                                        "%.2f");
    groundChanged |= ImGui::SliderFloat("Uneven wavelength",
                                        &ground.unevenWavelength, 0.4f, 8.0f,
                                        "%.2f");
    if (groundChanged) controller_->setLocomotionGround(ground);

    ImGui::Separator();
    ImGui::TextDisabled("Movement intent");
    CharacterLocomotionIntent intent = controller_->locomotionIntent();
    bool intentChanged = false;
    intentChanged |= ImGui::SliderFloat("Forward speed (m/s)",
                                        &intent.forwardSpeed, -2.0f, 6.5f,
                                        "%.2f");
    intentChanged |= ImGui::SliderFloat("Strafe speed (m/s)",
                                        &intent.strafeSpeed, -2.0f, 2.0f,
                                        "%.2f");
    intentChanged |= ImGui::SliderFloat("Turn rate (deg/s)",
                                        &intent.turnRateDeg, -180.0f, 180.0f,
                                        "%.0f");
    intentChanged |= ImGui::Checkbox("Run requested", &intent.runRequested);
    intentChanged |= ImGui::SliderFloat("Sit", &intent.sitAmount, 0.0f, 1.0f,
                                        "%.2f");
    ImGui::SameLine();
    intentChanged |= ImGui::SliderFloat("Squat", &intent.squatAmount, 0.0f,
                                        1.0f, "%.2f");
    ImGui::SameLine();
    intentChanged |= ImGui::SliderFloat("Kneel", &intent.kneelAmount, 0.0f,
                                        1.0f, "%.2f");
    intentChanged |= ImGui::SliderFloat("Weight shift",
                                        &intent.weightShift, -1.0f, 1.0f,
                                        "%.2f");
    intentChanged |= ImGui::SliderFloat("Single-leg balance",
                                        &intent.singleLegAmount, 0.0f, 1.0f,
                                        "%.2f");
    ImGui::SameLine();
    intentChanged |= ImGui::Checkbox("Support left",
                                     &intent.singleLegSupportLeft);
    int gesture = static_cast<int>(intent.gesture);
    if (ImGui::BeginCombo("Gesture",
                          characterUpperBodyGestureDisplayName(intent.gesture))) {
        for (int i = 0; i < static_cast<int>(CharacterUpperBodyGesture::Count);
             ++i) {
            const auto g = static_cast<CharacterUpperBodyGesture>(i);
            if (ImGui::Selectable(characterUpperBodyGestureDisplayName(g),
                                  i == gesture)) {
                gesture = i;
                intentChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (intentChanged) intent.gesture = static_cast<CharacterUpperBodyGesture>(gesture);
    intentChanged |= ImGui::SliderFloat("Gesture weight",
                                        &intent.gestureWeight, 0.0f, 1.0f,
                                        "%.2f");
    intentChanged |= ImGui::Checkbox("Object reach target",
                                     &intent.hasReachTarget);
    if (intent.hasReachTarget)
        intentChanged |= ImGui::DragFloat3("Reach target (world)",
                                           &intent.reachTargetWorld.x, 0.01f,
                                           -3.0f, 3.0f);
    if (intentChanged) controller_->setLocomotionIntent(intent);

    ImGui::Separator();
    ImGui::TextDisabled("Balance perturbation");
    float impulse[2] = {locomotionImpulseX_, locomotionImpulseY_};
    if (ImGui::DragFloat2("Impulse (m/s)", impulse, 0.05f, -2.0f, 2.0f)) {
        locomotionImpulseX_ = impulse[0];
        locomotionImpulseY_ = impulse[1];
    }
    if (ImGui::Button("Apply Balance Impulse")) {
        controller_->applyLocomotionBalanceImpulse(
            glm::vec2(locomotionImpulseX_, locomotionImpulseY_));
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear Perturbation"))
        controller_->clearLocomotionBalancePerturbation();

    ImGui::Separator();
    ImGui::TextDisabled("Runtime and contact diagnostics");
    const CharacterInteractionRuntime& rt = controller_->interactionRuntime();
    const CharacterLocomotionSample& s = controller_->locomotionSample();
    const CharacterLocomotionState& st = controller_->locomotionState();
    ImGui::Text("Enabled: %s  Paused: %s  Mode: %s",
                controller_->locomotionEnabled() ? "yes" : "no",
                rt.paused() ? "yes" : "no",
                characterLocomotionModeDisplayName(s.mode));
    ImGui::Text("Sim %.3f s  Render %.3f s  Steps %llu  Alpha %.2f",
                rt.simulationTime(), rt.renderTime(),
                static_cast<unsigned long long>(rt.stepCount()),
                rt.interpolationAlpha());
    ImGui::Text("Gait phase %.3f  Cycle %.2f s  Walk/Run blend %.2f  Moving %.2f",
                s.gaitPhase, s.cycleSeconds, s.walkRunBlend,
                s.movingBlend);
    ImGui::Text("Speed %.2f / target %.2f m/s  Stride %.2f  Step %.2f  Cadence %.0f/min",
                s.currentSpeed, s.targetSpeed, s.strideLength, s.stepLength,
                s.cadenceStepsPerMinute);
    ImGui::Text("Phases L %s / R %s",
                characterGaitPhaseDisplayName(s.leftGaitPhase),
                characterGaitPhaseDisplayName(s.rightGaitPhase));
    ImGui::Text("Contact L %s (%s) / R %s (%s)",
                characterFootContactStateDisplayName(s.leftContactState),
                s.leftFootContact ? "planted" : "swing",
                characterFootContactStateDisplayName(s.rightContactState),
                s.rightFootContact ? "planted" : "swing");
    ImGui::Text("COM (%.3f, %.3f)  Support (%.3f, %.3f)  Margin %.3f m",
                s.centerOfMass.x, s.centerOfMass.z, s.supportCenter.x,
                s.supportCenter.y, s.balanceMargin);
    ImGui::Text("Weights L %.2f / R %.2f  Support area %.3f m2",
                s.leftWeight, s.rightWeight, s.supportArea);
    ImGui::Text("Sole penetration L %.4f / R %.4f m",
                s.leftSolePenetration, s.rightSolePenetration);
    ImGui::Text("IK residual L %.4f / R %.4f m  Ankle pitch L %.1f / R %.1f deg",
                s.leftIkResidual, s.rightIkResidual, s.leftAnklePitchDeg,
                s.rightAnklePitchDeg);
    ImGui::Text("Posture sit %.2f squat %.2f kneel %.2f leg %.2f",
                s.sitAmount, s.squatAmount, s.kneelAmount, s.singleLegAmount);
    ImGui::Text("Gesture %s blend %.2f  Arm IK L %s R %s  Reach err %.3f / %.3f",
                characterUpperBodyGestureDisplayName(s.gesture),
                s.gestureBlend, s.leftArmIkActive ? "on" : "off",
                s.rightArmIkActive ? "on" : "off", s.leftHandReachError,
                s.rightHandReachError);
    ImGui::Text("Activation Q %.2f/%.2f  Ham %.2f/%.2f  Calf %.2f/%.2f  Glute %.2f/%.2f",
                s.leftQuadriceps, s.rightQuadriceps, s.leftHamstring,
                s.rightHamstring, s.leftCalf, s.rightCalf, s.leftGlute,
                s.rightGlute);
    ImGui::Text("Root (%.2f, %.2f, %.2f)  Yaw %.1f deg  Turn rate %.1f deg/s  Trunk %.1f deg",
                s.rootPosition.x, s.rootPosition.y, s.rootPosition.z,
                s.rootYawDeg, s.yawRateDeg, s.trunkInclineDeg);
    ImGui::Text("Knees L %.1f / R %.1f deg  Hips L %.1f / R %.1f deg",
                s.leftKneeAngleDeg, s.rightKneeAngleDeg, s.leftHipAngleDeg,
                s.rightHipAngleDeg);
    ImGui::TextDisabled("State velocity (%.2f, %.2f) m/s  yaw %.2f rad/s  "
                        "balance offset (%.3f, %.3f)",
                        st.velocity.x, st.velocity.y, st.yawVelocity,
                        st.balanceOffset.x, st.balanceOffset.y);
}

void HumanCharacterStudioWidget::renderInteractionEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    CharacterInteractionProfile& ip = profile.interaction;
    ImGui::TextDisabled("Deterministic contacts, procedural reach, grasp "
                        "families, manipulation and whole-body coordination");
    bool profileChanged = false;
    if (ImGui::CollapsingHeader("Interaction profile",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        profileChanged |= ImGui::SliderFloat(
            "Reach scale", &ip.reachScale, 0.60f, 1.25f, "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Torso assist", &ip.torsoAssist, 0.0f, 1.50f, "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Grip strength", &ip.gripStrength, 0.30f, 2.00f, "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Interaction strength", &ip.interactionStrength, 0.20f, 2.00f,
            "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Object mass scale", &ip.objectMassScale, 0.10f, 5.00f, "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Contact margin (m)", &ip.contactMargin, 0.0f, 0.025f, "%.4f");
        profileChanged |= ImGui::SliderFloat(
            "Surface friction", &ip.surfaceFriction, 0.0f, 1.0f, "%.2f");
        profileChanged |= ImGui::SliderFloat(
            "Release smoothing", &ip.releaseSmoothing, 0.50f, 2.00f, "%.2f");
        if (ImGui::Button("Reset Interaction Profile")) {
            ip = CharacterInteractionProfile{};
            profileChanged = true;
        }
    }
    if (profileChanged) {
        ip.sanitize();
        controller_->commitMovementEdit();
    }

    ImGui::Separator();
    bool enabled = controller_->locomotionEnabled();
    if (ImGui::Checkbox("Enable Interaction Runtime", &enabled))
        controller_->setLocomotionEnabled(enabled);
    ImGui::SameLine();
    bool paused = controller_->locomotionPaused();
    if (ImGui::Checkbox("Pause##interaction", &paused))
        controller_->setLocomotionPaused(paused);
    ImGui::SameLine();
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button("Reset Interaction")) {
        interactionSeekTime_ = 0.0f;
        controller_->resetLocomotion();
    }
    ImGui::SameLine();
    if (ImGui::Button("Seek##interaction"))
        controller_->seekLocomotion(interactionSeekTime_);
    ImGui::DragFloat("Seek time (s)##interaction", &interactionSeekTime_,
                     0.01f, 0.0f, 60.0f, "%.2f");
    ImGui::EndDisabled();

    ImGui::Separator();
    CharacterInteractionIntent intent = controller_->interactionIntent();
    bool intentChanged = false;
    const auto& env = controller_->interactionEnvironment();
    if (env.objectCount() > 0) {
        selectedInteractionObject_ = std::clamp(
            selectedInteractionObject_, 0,
            static_cast<int>(env.objectCount()) - 1);
        const auto& selObj =
            env.objects()[static_cast<size_t>(selectedInteractionObject_)];
        if (ImGui::BeginCombo(
                "Target object",
                selObj.name.empty() ? "(unnamed)"
                                    : selObj.name.c_str())) {
            for (size_t i = 0; i < env.objects().size(); ++i) {
                const auto& o = env.objects()[i];
                const std::string label =
                    (o.name.empty() ? std::string("(unnamed)") : o.name) +
                    " (" + characterInteractionObjectRoleDisplayName(o.role) +
                    ", id " + std::to_string(o.id) + ")";
                if (ImGui::Selectable(label.c_str(),
                                      static_cast<int>(i) ==
                                          selectedInteractionObject_)) {
                    selectedInteractionObject_ = static_cast<int>(i);
                    intent.targetObjectId = o.id;
                    intentChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Use Selected As Target")) {
            intent.targetObjectId = selObj.id;
            intentChanged = true;
        }
        if (env.objectCount() > 0) {
            if (ImGui::Button("Use Selected As Environment")) {
                intent.environmentalObjectId = selObj.id;
                intent.environmentalContact = true;
                intentChanged = true;
            }
        }
        ImGui::SameLine();
        ImGui::Text("id %u  %s", intent.targetObjectId,
                    characterInteractionObjectRoleDisplayName(selObj.role));
    } else {
        intentChanged |= ImGui::InputScalar(
            "Target object id", ImGuiDataType_U32, &intent.targetObjectId);
    }

    int action = static_cast<int>(intent.action);
    if (ImGui::BeginCombo(
            "Action",
            characterInteractionActionDisplayName(intent.action))) {
        for (int i = 0; i < static_cast<int>(CharacterInteractionAction::Count);
             ++i) {
            const auto a = static_cast<CharacterInteractionAction>(i);
            if (ImGui::Selectable(characterInteractionActionDisplayName(a),
                                  i == action)) {
                action = i;
                intentChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (intentChanged) intent.action = static_cast<CharacterInteractionAction>(action);
    int grasp = static_cast<int>(intent.graspFamily);
    if (ImGui::BeginCombo(
            "Grasp family",
            characterGraspFamilyDisplayName(intent.graspFamily))) {
        for (int i = 0; i < static_cast<int>(CharacterGraspFamily::Count); ++i) {
            const auto g = static_cast<CharacterGraspFamily>(i);
            if (ImGui::Selectable(characterGraspFamilyDisplayName(g),
                                  i == grasp)) {
                grasp = i;
                intentChanged = true;
            }
        }
        ImGui::EndCombo();
    }
    if (intentChanged) intent.graspFamily = static_cast<CharacterGraspFamily>(grasp);
    intentChanged |= ImGui::Checkbox("Use left hand", &intent.useLeftHand);
    ImGui::SameLine();
    intentChanged |= ImGui::Checkbox("Use right hand", &intent.useRightHand);
    intentChanged |= ImGui::Checkbox("Two-handed", &intent.twoHanded);
    intentChanged |= ImGui::Checkbox("Contact active", &intent.contactActive);
    ImGui::SameLine();
    intentChanged |= ImGui::Checkbox("Grasp active", &intent.graspActive);
    intentChanged |= ImGui::Checkbox("Release requested",
                                     &intent.releaseRequested);
    intentChanged |= ImGui::Checkbox("Environmental contact",
                                     &intent.environmentalContact);
    intentChanged |= ImGui::SliderFloat("Strength multiplier",
                                        &intent.interactionStrength, 0.2f,
                                        2.0f, "%.2f");
    intentChanged |= ImGui::SliderFloat("Mass scale override",
                                        &intent.objectMassScale, 0.1f, 5.0f,
                                        "%.2f");
    intentChanged |= ImGui::Checkbox("Direct reach target",
                                     &intent.hasReachTarget);
    if (intent.hasReachTarget)
        intentChanged |= ImGui::DragFloat3("Reach target (world)##interaction",
                                           &intent.reachTargetWorld.x, 0.01f,
                                           -5.0f, 5.0f);
    if (ImGui::Button("Reach")) {
        intent.action = CharacterInteractionAction::Reach;
        intent.useRightHand = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Grasp")) {
        intent.action = CharacterInteractionAction::Grasp;
        intent.contactActive = true;
        intent.graspActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Lift")) {
        intent.action = CharacterInteractionAction::Lift;
        intent.graspActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Carry")) {
        intent.action = CharacterInteractionAction::Carry;
        intent.graspActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Release")) {
        intent.action = CharacterInteractionAction::Release;
        intent.releaseRequested = true;
        intentChanged = true;
    }
    if (ImGui::Button("Transfer")) {
        intent.action = CharacterInteractionAction::Transfer;
        intent.useLeftHand = true;
        intent.useRightHand = true;
        intent.graspActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Push")) {
        intent.action = CharacterInteractionAction::Push;
        intent.contactActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Pull")) {
        intent.action = CharacterInteractionAction::Pull;
        intent.contactActive = true;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Lean")) {
        intent.action = CharacterInteractionAction::Lean;
        intent.environmentalContact = true;
        intent.contactActive = true;
        intentChanged = true;
    }
    if (ImGui::Button("Sit")) {
        intent.action = CharacterInteractionAction::Sit;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Stand")) {
        intent.action = CharacterInteractionAction::Stand;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Kneel")) {
        intent.action = CharacterInteractionAction::Kneel;
        intentChanged = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Inspect")) {
        intent.action = CharacterInteractionAction::Inspect;
        intent.graspActive = true;
        intentChanged = true;
    }
    if (intentChanged) {
        intent.sanitize();
        controller_->setInteractionIntent(intent);
    }

    ImGui::Separator();
    ImGui::TextDisabled("Runtime, contacts and balance diagnostics");
    const CharacterInteractionRuntime& rt = controller_->interactionRuntime();
    const CharacterInteractionSample& s = controller_->interactionSample();
    ImGui::Text("Enabled: %s  Paused: %s  Sim %.3f s  Steps %llu  Alpha %.2f",
                controller_->locomotionEnabled() ? "yes" : "no",
                rt.paused() ? "yes" : "no", rt.simulationTime(),
                static_cast<unsigned long long>(rt.stepCount()),
                rt.interpolationAlpha());
    ImGui::Text("Action %s  Target %u  Held %u (hands mask %u)  Attached %s",
                characterInteractionActionDisplayName(s.action),
                s.targetObjectId, s.heldObjectId,
                static_cast<unsigned>(s.heldByHands),
                s.attached ? "yes" : "no");
    ImGui::Text("Contacts %u (intentional %u, finger %u, env %u, ground %u)",
                s.contactCount, s.intentionalContactCount,
                s.fingerContactCount, s.environmentalContactCount,
                s.groundContactCount);
    ImGui::Text("Grasp stable %s  family R %s  L %s  grip %.1f N  stability %.2f",
                s.graspStable ? "yes" : "no",
                characterGraspFamilyDisplayName(s.handGrasp[1]),
                characterGraspFamilyDisplayName(s.handGrasp[0]),
                s.gripForceN, s.gripStability);
    ImGui::Text("Hand R phase %s reach %.2f contact %.2f grasp %.2f err %.4f m",
                characterContactPhaseDisplayName(s.handPhase[1]),
                s.handReachBlend[1], s.handContactBlend[1],
                s.handGraspBlend[1], s.handReachError[1]);
    ImGui::Text("Hand L phase %s reach %.2f contact %.2f grasp %.2f err %.4f m",
                characterContactPhaseDisplayName(s.handPhase[0]),
                s.handReachBlend[0], s.handContactBlend[0],
                s.handGraspBlend[0], s.handReachError[0]);
    ImGui::Text("Finger closure R %.2f %.2f %.2f %.2f %.2f  thumb %.2f",
                s.fingerClosure[1][0], s.fingerClosure[1][1],
                s.fingerClosure[1][2], s.fingerClosure[1][3],
                s.fingerClosure[1][4], s.thumbOpposition[1]);
    ImGui::Text("Load %.2f kg  target %.2f kg  effort %.2f  effective strength %.2f",
                s.loadKg, s.targetMassKg, s.interactionEffort,
                s.effectiveInteractionStrength);
    ImGui::Text("Penetration finger %.4f hand %.4f object %.4f m  invalid %.4f m",
                s.maxFingerPenetration, s.maxHandPenetration,
                s.maxObjectEnvironmentPenetration,
                s.maxInvalidPenetration);
    ImGui::Text("Lift %.2f carry %.2f place %.2f transfer %.2f push %.2f pull %.2f drag %.2f",
                s.liftBlend, s.carryBlend, s.placeBlend, s.transferBlend,
                s.pushBlend, s.pullBlend, s.dragBlend);
    ImGui::Text("Lean %.2f sit %.2f kneel %.2f brace %.2f  Seat contact %s  Wall contact %s",
                s.leanBlend, s.sitBlend, s.kneelBlend, s.braceBlend,
                s.hasSeatContact ? "yes" : "no",
                s.hasWallContact ? "yes" : "no");
    ImGui::Text("Balance margin %.3f m  support area %.3f m2  trunk comp %.1f/%.1f deg  pelvis drop %.3f m",
                s.balanceMargin, s.supportArea, s.trunkCompensationDeg,
                s.trunkRollCompensationDeg, s.pelvisDrop);
    ImGui::Text("Fallback %s  conflict %s  blocked %s  on support %s  env active %s",
                s.fallbackUsed ? "yes" : "no",
                s.targetConflict ? "yes" : "no",
                s.objectBlocked ? "yes" : "no",
                s.objectOnSupport ? "yes" : "no",
                s.environmentContactActive ? "yes" : "no");
    ImGui::Text("Objects in sample: %u  environment objects: %u",
                s.objectCount, env.objectCount());
}

void HumanCharacterStudioWidget::renderSocialEditor() {
    ImGui::TextDisabled("Multi-character gaze, posture, gestures, facial "
                        "expressions, conversation, groups and physical "
                        "greetings");
    if (!controller_->socialConfigured()) {
        ImGui::TextWrapped("Social runtime is not configured for this scene.");
        return;
    }
    bool enabled = controller_->socialEnabled();
    if (ImGui::Checkbox("Enable Social Runtime", &enabled))
        controller_->setSocialEnabled(enabled);
    ImGui::SameLine();
    bool paused = controller_->socialPaused();
    if (ImGui::Checkbox("Pause##social", &paused))
        controller_->setSocialPaused(paused);
    ImGui::SameLine();
    if (ImGui::Button("Reset / Replay##social")) {
        socialSeekTime_ = 0.0f;
        controller_->resetSocial();
    }
    ImGui::SameLine();
    if (ImGui::Button("Seek##social"))
        controller_->seekSocial(socialSeekTime_);
    ImGui::DragFloat("Seek time (s)##social", &socialSeekTime_, 0.01f, 0.0f,
                     60.0f, "%.2f");

    ImGui::Separator();
    const uint32_t participantCount = controller_->socialParticipantCount();
    if (participantCount == 0u) return;
    selectedSocialParticipant_ = std::clamp(
        selectedSocialParticipant_, 0,
        static_cast<int>(participantCount) - 1);
    const CharacterSocialParticipantConfig& selectedConfig =
        controller_->socialRuntime().participantConfig(
            static_cast<uint32_t>(selectedSocialParticipant_));
    const CharacterSocialSample& selectedSample =
        controller_->socialSample(
            static_cast<size_t>(selectedSocialParticipant_));
    const std::string selectedLabel =
        (selectedConfig.name.empty() ? std::string("Participant") :
         selectedConfig.name) +
        " (id " + std::to_string(selectedConfig.id) + ", " +
        characterSocialRoleDisplayName(selectedConfig.role) + ")";
    if (ImGui::BeginCombo("Participant", selectedLabel.c_str())) {
        for (uint32_t i = 0; i < participantCount; ++i) {
            const auto& cfg = controller_->socialRuntime().participantConfig(i);
            const auto& smp = controller_->socialSample(i);
            const std::string label =
                (cfg.name.empty() ? std::string("Participant") : cfg.name) +
                " (id " + std::to_string(cfg.id) + ", " +
                characterSocialPhaseDisplayName(smp.phase) + ")";
            if (ImGui::Selectable(label.c_str(),
                                  static_cast<int>(i) ==
                                      selectedSocialParticipant_)) {
                selectedSocialParticipant_ = static_cast<int>(i);
            }
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Add Participant")) {
        CharacterSocialParticipantConfig cfg;
        cfg.id = 0u;
        cfg.name = "Participant " + std::to_string(participantCount + 1u);
        cfg.role = CharacterSocialRole::GroupMember;
        const float angle = 2.0f * 3.14159265f *
            static_cast<float>(participantCount) /
            static_cast<float>(std::max<uint32_t>(participantCount, 3u));
        cfg.initialPosition = glm::vec3(std::sin(angle) * 1.1f, 0.0f,
                                        std::cos(angle) * 1.1f);
        cfg.initialYawDeg = glm::degrees(angle) + 180.0f;
        cfg.profile = selectedConfig.profile;
        cfg.profile.variationSeed = 100u + participantCount;
        cfg.initialPhase = CharacterSocialPhase::Engaging;
        cfg.initialIntent = CharacterSocialIntent::Converse;
        cfg.autoEngage = true;
        controller_->addSocialParticipant(cfg);
    }
    ImGui::SameLine();
    if (participantCount > 1u && ImGui::Button("Remove Last Participant"))
        controller_->removeLastSocialParticipant();

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Interaction configuration",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        CharacterSocialInteractionConfig cfg = controller_->socialConfig();
        bool changed = false;
        char typeBuf[64];
        std::snprintf(typeBuf, sizeof(typeBuf), "%s", cfg.type.c_str());
        if (ImGui::InputText("Interaction type", typeBuf, sizeof(typeBuf))) {
            cfg.type = typeBuf;
            changed = true;
        }
        int arrangement = static_cast<int>(cfg.arrangement);
        if (ImGui::BeginCombo(
                "Arrangement",
                characterSocialArrangementDisplayName(cfg.arrangement))) {
            for (int i = 0;
                 i < static_cast<int>(CharacterSocialArrangement::Count); ++i) {
                const auto a = static_cast<CharacterSocialArrangement>(i);
                if (ImGui::Selectable(
                        characterSocialArrangementDisplayName(a),
                        i == arrangement)) {
                    arrangement = i;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        if (changed) cfg.arrangement =
            static_cast<CharacterSocialArrangement>(arrangement);
        changed |= ImGui::Checkbox("Conversation enabled",
                                   &cfg.conversationEnabled);
        changed |= ImGui::Checkbox("Auto turn-taking", &cfg.autoTurnTaking);
        changed |= ImGui::Checkbox("Allow interruptions",
                                   &cfg.allowInterruptions);
        changed |= ImGui::SliderFloat("Conversational distance (m)",
                                      &cfg.conversationalDistance, 0.0f,
                                      1.80f, "%.2f (0 = profile)");
        changed |= ImGui::SliderFloat("Personal space (m)",
                                      &cfg.personalSpace, 0.0f, 1.20f,
                                      "%.2f (0 = profile)");
        changed |= ImGui::SliderFloat("Turn duration (s)",
                                      &cfg.turnDuration, 1.0f, 12.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Greeting duration (s)",
                                      &cfg.greetingDuration, 0.6f, 4.0f,
                                      "%.2f");
        if (changed) controller_->setSocialConfig(cfg);
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Attention, actions and greetings",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        int attention = static_cast<int>(selectedSample.attention);
        if (ImGui::BeginCombo(
                "Attention target",
                characterSocialAttentionTargetDisplayName(
                    selectedSample.attention))) {
            for (int i = 0;
                 i < static_cast<int>(
                         CharacterSocialAttentionTarget::Count); ++i) {
                const auto a = static_cast<CharacterSocialAttentionTarget>(i);
                if (ImGui::Selectable(
                        characterSocialAttentionTargetDisplayName(a),
                        i == attention))
                    attention = i;
            }
            ImGui::EndCombo();
        }
        selectedSocialTarget_ = std::clamp(
            selectedSocialTarget_, 0,
            static_cast<int>(participantCount) - 1);
        const uint32_t targetId = controller_->socialRuntime().participantId(
            static_cast<uint32_t>(selectedSocialTarget_));
        if (ImGui::Button("Set Attention")) {
            controller_->setSocialParticipantAttention(
                static_cast<size_t>(selectedSocialParticipant_),
                static_cast<CharacterSocialAttentionTarget>(attention),
                targetId);
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear Attention Override")) {
            controller_->socialRuntime().clearParticipantAttentionOverride(
                controller_->socialRuntime().participantId(
                    static_cast<uint32_t>(selectedSocialParticipant_)));
            controller_->resetSocial();
        }

        int gesture = static_cast<int>(selectedSample.gesture);
        if (ImGui::BeginCombo(
                "Gesture",
                characterSocialGestureDisplayName(
                    static_cast<CharacterSocialGesture>(gesture)))) {
            for (int i = 0;
                 i < static_cast<int>(CharacterSocialGesture::Count); ++i) {
                const auto g = static_cast<CharacterSocialGesture>(i);
                if (ImGui::Selectable(characterSocialGestureDisplayName(g),
                                      i == gesture))
                    gesture = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Trigger Gesture")) {
            controller_->triggerSocialGesture(
                static_cast<size_t>(selectedSocialParticipant_),
                static_cast<CharacterSocialGesture>(gesture));
        }
        ImGui::SameLine();
        int greeting = static_cast<int>(
            selectedConfig.profile.greetingStyle);
        if (ImGui::BeginCombo(
                "Greeting style",
                characterSocialGreetingStyleDisplayName(
                    static_cast<CharacterSocialGreetingStyle>(greeting)))) {
            for (int i = 0;
                 i < static_cast<int>(
                         CharacterSocialGreetingStyle::Count); ++i) {
                const auto g = static_cast<CharacterSocialGreetingStyle>(i);
                if (ImGui::Selectable(
                        characterSocialGreetingStyleDisplayName(g),
                        i == greeting))
                    greeting = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Trigger Greeting")) {
            controller_->triggerSocialGreeting(
                static_cast<size_t>(selectedSocialParticipant_), targetId,
                static_cast<CharacterSocialGreetingStyle>(greeting));
        }
        int expression = static_cast<int>(selectedSample.expression);
        if (ImGui::BeginCombo(
                "Expression",
                characterSocialExpressionDisplayName(
                    static_cast<CharacterSocialExpression>(expression)))) {
            for (int i = 0;
                 i < static_cast<int>(CharacterSocialExpression::Count); ++i) {
                const auto e = static_cast<CharacterSocialExpression>(i);
                if (ImGui::Selectable(
                        characterSocialExpressionDisplayName(e),
                        i == expression))
                    expression = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Set Expression")) {
            controller_->setSocialParticipantExpression(
                static_cast<size_t>(selectedSocialParticipant_),
                static_cast<CharacterSocialExpression>(expression));
        }
        ImGui::SameLine();
        int action = static_cast<int>(CharacterSocialAction::ApproachPerson);
        if (ImGui::BeginCombo(
                "Action",
                characterSocialActionDisplayName(
                    static_cast<CharacterSocialAction>(action)))) {
            for (int i = 0;
                 i < static_cast<int>(CharacterSocialAction::Count); ++i) {
                const auto a = static_cast<CharacterSocialAction>(i);
                if (ImGui::Selectable(characterSocialActionDisplayName(a),
                                      i == action))
                    action = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Run Action")) {
            controller_->triggerSocialAction(
                static_cast<size_t>(selectedSocialParticipant_),
                static_cast<CharacterSocialAction>(action), targetId, 0u);
        }
        if (ImGui::Button("Start Conversation")) {
            controller_->startSocialConversation(
                controller_->socialRuntime().participantId(
                    static_cast<uint32_t>(selectedSocialParticipant_)));
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop Conversation"))
            controller_->stopSocialConversation();
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Behavioural variation",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        CharacterSocialProfile profile = selectedConfig.profile;
        bool changed = false;
        changed |= ImGui::SliderFloat("Gaze frequency",
                                      &profile.gazeFrequency, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Gesture frequency",
                                      &profile.gestureFrequency, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Conversational distance (profile)",
                                      &profile.conversationalDistance, 0.45f,
                                      1.80f, "%.2f m");
        changed |= ImGui::SliderFloat("Personal space (profile)",
                                      &profile.personalSpace, 0.35f, 1.20f,
                                      "%.2f m");
        changed |= ImGui::SliderFloat("Head movement",
                                      &profile.headMovement, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Postural variation",
                                      &profile.posturalVariation, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Expression intensity",
                                      &profile.expressionIntensity, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Response time",
                                      &profile.responseTime, 0.10f, 1.20f,
                                      "%.2f s");
        changed |= ImGui::SliderFloat("Greeting enthusiasm",
                                      &profile.greetingEnthusiasm, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Eye-contact preference",
                                      &profile.eyeContactPreference, 0.0f,
                                      1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Blink rate (Hz)",
                                      &profile.blinkRate, 0.12f, 0.70f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Approach speed scale",
                                      &profile.approachSpeedScale, 0.50f,
                                      1.40f, "%.2f");
        changed |= ImGui::SliderFloat("Interruption sensitivity",
                                      &profile.interruptionSensitivity, 0.0f,
                                      1.0f, "%.2f");
        int seed = static_cast<int>(profile.variationSeed);
        if (ImGui::InputInt("Variation seed", &seed)) {
            profile.variationSeed = static_cast<uint32_t>(
                std::max(0, seed));
            changed = true;
        }
        int style = static_cast<int>(profile.greetingStyle);
        if (ImGui::BeginCombo(
                "Greeting style (profile)",
                characterSocialGreetingStyleDisplayName(
                    static_cast<CharacterSocialGreetingStyle>(style)))) {
            for (int i = 0;
                 i < static_cast<int>(
                         CharacterSocialGreetingStyle::Count); ++i) {
                const auto g = static_cast<CharacterSocialGreetingStyle>(i);
                if (ImGui::Selectable(
                        characterSocialGreetingStyleDisplayName(g),
                        i == style)) {
                    style = i;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        if (changed) {
            profile.greetingStyle =
                static_cast<CharacterSocialGreetingStyle>(style);
            profile.sanitize();
            controller_->setSocialParticipantProfile(
                static_cast<size_t>(selectedSocialParticipant_), profile);
        }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Debug visualization",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        CharacterSocialInteractionConfig cfg = controller_->socialConfig();
        bool changed = false;
        changed |= ImGui::Checkbox("Gaze targets", &socialShowGaze_);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Relationships",
                                   &socialShowRelationships_);
        changed |= ImGui::Checkbox("Personal-space regions",
                                   &socialShowPersonalSpace_);
        ImGui::SameLine();
        changed |= ImGui::Checkbox("Active constraints",
                                   &socialShowConstraints_);
        if (changed) {
            cfg.debugGaze = socialShowGaze_;
            cfg.debugRelationships = socialShowRelationships_;
            cfg.debugPersonalSpace = socialShowPersonalSpace_;
            cfg.debugConstraints = socialShowConstraints_;
            controller_->setSocialConfig(cfg);
        }
        CharacterSocialDebugOverlay overlay;
        controller_->buildSocialDebugOverlay(overlay);
        const ImVec2 canvasSize(520.0f, 260.0f);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin,
                            ImVec2(origin.x + canvasSize.x,
                                   origin.y + canvasSize.y),
                            IM_COL32(18, 22, 28, 255));
        draw->AddRect(origin,
                      ImVec2(origin.x + canvasSize.x,
                             origin.y + canvasSize.y),
                      IM_COL32(80, 90, 105, 255));
        float minX = 1.0e9f, maxX = -1.0e9f, minZ = 1.0e9f, maxZ = -1.0e9f;
        auto include = [&](const glm::vec3& p) {
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
            minZ = std::min(minZ, p.z);
            maxZ = std::max(maxZ, p.z);
        };
        for (uint32_t i = 0; i < participantCount; ++i) {
            const auto& s = controller_->socialSample(i);
            include(s.rootPosition);
            include(s.attentionPoint);
        }
        if (maxX - minX < 0.5f) { minX -= 1.5f; maxX += 1.5f; }
        if (maxZ - minZ < 0.5f) { minZ -= 1.5f; maxZ += 1.5f; }
        const float span = std::max(maxX - minX, maxZ - minZ) + 0.8f;
        const float cx = (minX + maxX) * 0.5f;
        const float cz = (minZ + maxZ) * 0.5f;
        const float scale = std::min(canvasSize.x, canvasSize.y) / span;
        auto toScreen = [&](const glm::vec3& p) {
            return ImVec2(origin.x + canvasSize.x * 0.5f +
                              (p.x - cx) * scale,
                          origin.y + canvasSize.y * 0.5f +
                              (p.z - cz) * scale);
        };
        for (const CharacterSocialDebugPrimitive& prim :
             overlay.primitives) {
            const ImU32 col = prim.color;
            if (prim.kind == CharacterSocialDebugPrimitive::Kind::Line) {
                draw->AddLine(toScreen(prim.a), toScreen(prim.b), col,
                              prim.width);
            } else if (prim.kind ==
                       CharacterSocialDebugPrimitive::Kind::Circle) {
                const ImVec2 c = toScreen(prim.a);
                draw->AddCircle(c, prim.radius * scale, col, 32,
                                prim.width);
            } else {
                draw->AddCircleFilled(toScreen(prim.a),
                                      std::max(2.0f, prim.radius * scale),
                                      col);
            }
        }
        for (uint32_t i = 0; i < participantCount; ++i) {
            const auto& s = controller_->socialSample(i);
            const ImVec2 p = toScreen(s.rootPosition);
            const ImU32 col = i == static_cast<uint32_t>(
                                      selectedSocialParticipant_)
                ? IM_COL32(255, 235, 120, 255)
                : IM_COL32(120, 200, 255, 255);
            draw->AddCircleFilled(p, 6.0f, col);
            draw->AddText(ImVec2(p.x + 8.0f, p.y - 8.0f), col,
                          controller_->socialRuntime()
                              .participantConfig(i).name.c_str());
        }
        ImGui::Dummy(canvasSize);
    }

    ImGui::Separator();
    ImGui::TextDisabled("Social runtime diagnostics");
    const CharacterSocialRuntime& rt = controller_->socialRuntime();
    ImGui::Text("Enabled: %s  Paused: %s  Sim %.3f s  Steps %llu  "
                "Participants %u",
                controller_->socialEnabled() ? "yes" : "no",
                rt.paused() ? "yes" : "no", rt.simulationTime(),
                static_cast<unsigned long long>(rt.stepCount()),
                rt.participantCount());
    ImGui::Text("Conversation %s  Speaker %u  Contacts %u  Gaze %u  "
                "Events %u",
                rt.conversationActive() ? "active" : "idle",
                rt.activeSpeakerId(), rt.activeContactCount(),
                rt.activeGazeCount(), rt.eventCount());
    ImGui::Text("Max hand penetration %.4f m  Max body overlap %.3f m  "
                "Min personal space %.3f m",
                rt.maxHandPenetration(), rt.maxBodyOverlap(),
                rt.minPersonalSpace());
    ImGui::Text("Selected: %s  Phase %s  Intent %s  Expression %s  "
                "Gesture %s",
                selectedLabel.c_str(),
                characterSocialPhaseDisplayName(selectedSample.phase),
                characterSocialIntentDisplayName(selectedSample.intent),
                characterSocialExpressionDisplayName(
                    selectedSample.expression),
                characterSocialGestureDisplayName(selectedSample.gesture));
    ImGui::Text("Gaze (%.1f, %.1f) deg  Head (%.1f, %.1f) deg  "
                "Eye contact %s (%.2f)  Contact %s",
                selectedSample.gazeYawDeg, selectedSample.gazePitchDeg,
                selectedSample.headYawDeg, selectedSample.headPitchDeg,
                selectedSample.eyeContact ? "yes" : "no",
                selectedSample.eyeContactBlend,
                selectedSample.contactActive ? "yes" : "no");
    ImGui::Text("Personal space %.2f m (desired %.2f m)  Violation %.3f m  "
                "Blink L/R %.2f/%.2f  Gesture blend %.2f",
                selectedSample.personalSpaceDistance,
                selectedSample.desiredDistance,
                selectedSample.personalSpaceViolation,
                selectedSample.blinkLeft, selectedSample.blinkRight,
                selectedSample.gestureBlend);
}

void HumanCharacterStudioWidget::renderVoiceEditor() {
    ImGui::TextDisabled("Per-character voice profiles, offline/external speech "
                        "synthesis, phoneme-driven lip sync, vocal expression, "
                        "breathing, conversation and speech input");
    if (!controller_->speechConfigured()) {
        ImGui::TextWrapped("Speech runtime is not configured for this scene.");
        return;
    }
    bool enabled = controller_->speechEnabled();
    if (ImGui::Checkbox("Enable Speech Runtime", &enabled))
        controller_->setSpeechEnabled(enabled);
    ImGui::SameLine();
    bool paused = controller_->speechPaused();
    if (ImGui::Checkbox("Pause##speech", &paused))
        controller_->setSpeechPaused(paused);
    ImGui::SameLine();
    if (ImGui::Button("Reset##speech")) {
        speechSeekTime_ = 0.0f;
        controller_->resetSpeech();
    }
    ImGui::SameLine();
    if (ImGui::Button("Seek##speech"))
        controller_->seekSpeech(speechSeekTime_);
    ImGui::DragFloat("Seek time (s)##speech", &speechSeekTime_, 0.01f, 0.0f,
                     60.0f, "%.2f");

    const uint32_t participantCount = controller_->speechParticipantCount();
    if (participantCount == 0u) return;
    selectedVoiceParticipant_ = std::clamp(
        selectedVoiceParticipant_, 0,
        static_cast<int>(participantCount) - 1);
    selectedSpeechListener_ = std::clamp(
        selectedSpeechListener_, 0,
        static_cast<int>(participantCount) - 1);

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Voice profile",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        const CharacterVoiceProfile& current =
            controller_->speechVoiceProfile(
                static_cast<size_t>(selectedVoiceParticipant_));
        const std::string participantLabel =
            current.name + " (" + current.id + ")";
        if (ImGui::BeginCombo("Voice participant",
                              participantLabel.c_str())) {
            for (uint32_t i = 0; i < participantCount; ++i) {
                const CharacterVoiceProfile& p =
                    controller_->speechVoiceProfile(i);
                const std::string label = p.name + " (" + p.id + ")";
                if (ImGui::Selectable(label.c_str(),
                                      static_cast<int>(i) ==
                                          selectedVoiceParticipant_))
                    selectedVoiceParticipant_ = static_cast<int>(i);
            }
            ImGui::EndCombo();
        }
        CharacterVoiceProfile profile = current;
        bool changed = false;
        char idBuf[64], nameBuf[64], identityBuf[64], langBuf[32],
            accentBuf[32], providerBuf[32];
        std::snprintf(idBuf, sizeof(idBuf), "%s", profile.id.c_str());
        std::snprintf(nameBuf, sizeof(nameBuf), "%s", profile.name.c_str());
        std::snprintf(identityBuf, sizeof(identityBuf), "%s",
                      profile.voiceIdentity.c_str());
        std::snprintf(langBuf, sizeof(langBuf), "%s",
                      profile.language.c_str());
        std::snprintf(accentBuf, sizeof(accentBuf), "%s",
                      profile.accent.c_str());
        std::snprintf(providerBuf, sizeof(providerBuf), "%s",
                      profile.provider.c_str());
        if (ImGui::InputText("Voice id", idBuf, sizeof(idBuf))) {
            profile.id = idBuf;
            changed = true;
        }
        if (ImGui::InputText("Voice name", nameBuf, sizeof(nameBuf))) {
            profile.name = nameBuf;
            changed = true;
        }
        if (ImGui::InputText("Voice identity", identityBuf,
                             sizeof(identityBuf))) {
            profile.voiceIdentity = identityBuf;
            changed = true;
        }
        if (ImGui::InputText("Language", langBuf, sizeof(langBuf))) {
            profile.language = langBuf;
            changed = true;
        }
        if (ImGui::InputText("Accent / regional pronunciation", accentBuf,
                             sizeof(accentBuf))) {
            profile.accent = accentBuf;
            changed = true;
        }
        if (ImGui::InputText("Provider", providerBuf, sizeof(providerBuf))) {
            profile.provider = providerBuf;
            changed = true;
        }
        changed |= ImGui::SliderFloat("Base pitch (Hz)",
                                      &profile.basePitchHz, 70.0f, 320.0f,
                                      "%.0f Hz");
        changed |= ImGui::SliderFloat("Pitch range (semitones)",
                                      &profile.pitchRangeSemitones, 0.0f,
                                      24.0f, "%.1f st");
        changed |= ImGui::SliderFloat("Pitch variation",
                                      &profile.pitchVariation, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Speaking rate",
                                      &profile.speakingRate, 0.50f, 2.00f,
                                      "%.2fx");
        changed |= ImGui::SliderFloat("Resonance", &profile.resonance, 0.0f,
                                      1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Breathiness", &profile.breathiness,
                                      0.0f, 1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Roughness", &profile.roughness, 0.0f,
                                      1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Intensity", &profile.intensity, 0.0f,
                                      1.0f, "%.2f");
        changed |= ImGui::SliderFloat("Expressiveness",
                                      &profile.expressiveness, 0.0f, 1.0f,
                                      "%.2f");
        changed |= ImGui::SliderFloat("Pause duration (s)",
                                      &profile.pauseDuration, 0.0f, 1.50f,
                                      "%.2f s");
        ImGui::Text("Pronunciation dictionary entries: %zu",
                    profile.pronunciation.size());
        ImGui::InputText("Word##pron", pronunciationWord_,
                         sizeof(pronunciationWord_));
        ImGui::InputText("Phonemes (e.g. HH AH L OW)##pron",
                         pronunciationPhonemes_,
                         sizeof(pronunciationPhonemes_));
        if (ImGui::Button("Add pronunciation") &&
            pronunciationWord_[0] != '\0' &&
            pronunciationPhonemes_[0] != '\0') {
            profile.pronunciation[pronunciationWord_] =
                pronunciationPhonemes_;
            pronunciationWord_[0] = '\0';
            pronunciationPhonemes_[0] = '\0';
            changed = true;
        }
        if (changed) {
            profile.sanitize();
            if (controller_->setSpeechVoiceProfile(
                    static_cast<size_t>(selectedVoiceParticipant_),
                    profile))
                speechStatus_ = "Voice profile updated";
            else
                speechStatus_ = "Voice profile rejected";
        }
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Speech synthesis and playback",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        const std::vector<std::string> providers =
            controller_->speechProviderNames();
        if (!providers.empty()) {
            selectedSpeechProvider_ = std::clamp(
                selectedSpeechProvider_, 0,
                static_cast<int>(providers.size()) - 1);
            if (ImGui::BeginCombo("Synthesis provider",
                                  providers[static_cast<size_t>(
                                      selectedSpeechProvider_)].c_str())) {
                for (int i = 0; i < static_cast<int>(providers.size()); ++i) {
                    if (ImGui::Selectable(providers[static_cast<size_t>(i)].c_str(),
                                          i == selectedSpeechProvider_)) {
                        selectedSpeechProvider_ = i;
                        controller_->setSpeechProvider(
                            providers[static_cast<size_t>(i)]);
                    }
                }
                ImGui::EndCombo();
            }
        }
        ImGui::InputText("Dialogue text", speechText_, sizeof(speechText_));
        selectedVoiceExpression_ = std::clamp(
            selectedVoiceExpression_, 0,
            static_cast<int>(VoiceExpression::Count) - 1);
        if (ImGui::BeginCombo(
                "Vocal expression",
                voiceExpressionDisplayName(
                    static_cast<VoiceExpression>(selectedVoiceExpression_)))) {
            for (int i = 0; i < static_cast<int>(VoiceExpression::Count); ++i) {
                const auto e = static_cast<VoiceExpression>(i);
                if (ImGui::Selectable(voiceExpressionDisplayName(e),
                                      i == selectedVoiceExpression_))
                    selectedVoiceExpression_ = i;
            }
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("Rate scale", &speechRate_, 0.25f, 2.0f, "%.2fx");
        ImGui::SliderFloat("Pitch scale", &speechPitch_, 0.5f, 2.0f, "%.2fx");
        ImGui::SliderFloat("Volume", &speechVolume_, 0.0f, 1.5f, "%.2f");
        if (ImGui::Button("Generate & Play")) {
            const uint64_t id = controller_->submitSpeech(
                static_cast<size_t>(selectedVoiceParticipant_), speechText_,
                static_cast<VoiceExpression>(selectedVoiceExpression_),
                speechRate_, speechPitch_, speechVolume_);
            speechStatus_ = id != 0u
                ? "Speech submitted (utterance " + std::to_string(id) + ")"
                : "Speech submission failed";
        }
        ImGui::SameLine();
        if (ImGui::Button("Synthesize Now")) {
            std::string error;
            if (controller_->synthesizePendingSpeech(&error))
                speechStatus_ = "Synthesis complete";
            else
                speechStatus_ = "Synthesis failed: " + error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Interrupt")) {
            controller_->interruptSpeech(
                static_cast<size_t>(selectedVoiceParticipant_), false);
            speechStatus_ = "Speech interrupted";
        }
        ImGui::SameLine();
        if (ImGui::Button("Pause")) {
            controller_->pauseSpeech(
                static_cast<size_t>(selectedVoiceParticipant_));
        }
        ImGui::SameLine();
        if (ImGui::Button("Resume")) {
            controller_->resumeSpeech(
                static_cast<size_t>(selectedVoiceParticipant_));
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            controller_->stopSpeech(
                static_cast<size_t>(selectedVoiceParticipant_));
        }
        if (!speechStatus_.empty()) ImGui::TextDisabled("%s", speechStatus_.c_str());
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Lip synchronization and timeline",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        const CharacterSpeechSample& sample = controller_->speechSample(
            static_cast<size_t>(selectedVoiceParticipant_));
        ImGui::Text("Speaking %s  Listening %s  State %s  Utterance %llu",
                    sample.speaking ? "yes" : "no",
                    sample.listening ? "yes" : "no",
                    speechPlaybackStateDisplayName(sample.playbackState),
                    static_cast<unsigned long long>(sample.utteranceId));
        ImGui::Text("Phoneme %s  Viseme %s  Word \"%s\"  Time %.2f / %.2f s",
                    phonemeKey(sample.phoneme),
                    visemeDisplayName(sample.viseme),
                    sample.word.c_str(), sample.audioTime,
                    sample.audioDuration);
        ImGui::Text("Alignment %s (confidence %.2f)  Provider %s  Cache %s",
                    speechAlignmentSourceDisplayName(sample.alignmentSource),
                    sample.alignmentConfidence, sample.provider.c_str(),
                    sample.cacheHit ? "hit" : "miss");
        ImGui::Text("Jaw %.2f  Lip round %.2f  Spread %.2f  Contact %.2f  "
                    "Labiodental %.2f",
                    sample.articulation.jawOpen,
                    sample.articulation.lipRound,
                    sample.articulation.lipSpread,
                    sample.articulation.lipContact,
                    sample.articulation.labiodental);
        ImGui::Text("Tongue height %.2f  tip %.2f  retract %.2f  "
                    "extension %.2f  teeth %.2f",
                    sample.articulation.tongueHeight,
                    sample.articulation.tongueTip,
                    sample.articulation.tongueRetract,
                    sample.articulation.tongueExtension,
                    sample.articulation.teethVisible);
        ImGui::Text("Breath %.2f  Vocalization %s (%.2f)  Expression %s",
                    sample.breath,
                    vocalizationTypeDisplayName(sample.vocalization),
                    sample.vocalizationBlend,
                    voiceExpressionDisplayName(sample.expression));
        const CharacterSpeechUtterance* active =
            controller_->speechRuntime().activeUtterance(
                static_cast<uint32_t>(selectedVoiceParticipant_));
        const ImVec2 timelineSize(520.0f, 90.0f);
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin,
                            ImVec2(origin.x + timelineSize.x,
                                   origin.y + timelineSize.y),
                            IM_COL32(18, 22, 28, 255));
        draw->AddRect(origin,
                      ImVec2(origin.x + timelineSize.x,
                             origin.y + timelineSize.y),
                      IM_COL32(80, 90, 105, 255));
        if (active && active->durationSeconds > 0.0) {
            const float duration = static_cast<float>(active->durationSeconds);
            for (const PhonemeEvent& pe : active->timing.phonemes) {
                const float x0 = origin.x + static_cast<float>(pe.startTime) /
                    duration * timelineSize.x;
                const float x1 = origin.x + static_cast<float>(pe.startTime +
                    pe.duration) / duration * timelineSize.x;
                const Viseme v = VisemeMapper::visemeFor(pe.phoneme,
                                                         active->language);
                const ImU32 col = IM_COL32(80 + (static_cast<uint32_t>(v) * 37u) % 150u,
                                           110 + (static_cast<uint32_t>(v) * 53u) % 120u,
                                           150 + (static_cast<uint32_t>(v) * 29u) % 100u,
                                           220);
                draw->AddRectFilled(ImVec2(x0, origin.y + 8.0f),
                                    ImVec2(std::max(x0 + 1.0f, x1),
                                           origin.y + timelineSize.y - 8.0f),
                                    col);
            }
            const float cursorX = origin.x +
                static_cast<float>(sample.audioTime / duration) *
                    timelineSize.x;
            draw->AddLine(ImVec2(cursorX, origin.y + 2.0f),
                          ImVec2(cursorX, origin.y + timelineSize.y - 2.0f),
                          IM_COL32(255, 235, 120, 255), 2.0f);
            draw->AddText(ImVec2(origin.x + 6.0f, origin.y + 4.0f),
                          IM_COL32(230, 235, 240, 255),
                          active->text.c_str());
        } else {
            draw->AddText(ImVec2(origin.x + 8.0f, origin.y + 34.0f),
                          IM_COL32(150, 160, 175, 255),
                          "No active utterance");
        }
        ImGui::Dummy(timelineSize);
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Breathing, vocalizations and conversation",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        selectedVocalization_ = std::clamp(
            selectedVocalization_, 0,
            static_cast<int>(VocalizationType::Count) - 1);
        if (ImGui::BeginCombo(
                "Vocalization",
                vocalizationTypeDisplayName(
                    static_cast<VocalizationType>(selectedVocalization_)))) {
            for (int i = 0; i < static_cast<int>(VocalizationType::Count); ++i) {
                const auto v = static_cast<VocalizationType>(i);
                if (ImGui::Selectable(vocalizationTypeDisplayName(v),
                                      i == selectedVocalization_))
                    selectedVocalization_ = i;
            }
            ImGui::EndCombo();
        }
        if (ImGui::Button("Trigger Vocalization")) {
            controller_->triggerVocalization(
                static_cast<size_t>(selectedVoiceParticipant_),
                static_cast<VocalizationType>(selectedVocalization_));
        }
        ImGui::SameLine();
        if (ImGui::Button("Trigger Surprised Reaction")) {
            controller_->triggerVocalization(
                static_cast<size_t>(selectedVoiceParticipant_),
                VocalizationType::Surprised);
        }
        bool conversation = controller_->speechConversationEnabled();
        if (ImGui::Checkbox("Conversation enabled", &conversation))
            controller_->setSpeechConversationEnabled(conversation);
        ImGui::SameLine();
        bool overlap = controller_->speechRuntime().allowOverlap();
        if (ImGui::Checkbox("Allow overlapping speech", &overlap))
            controller_->setSpeechAllowOverlap(overlap);
        ImGui::SameLine();
        bool backchannel = controller_->speechRuntime().backchannelEnabled();
        if (ImGui::Checkbox("Listener backchannels", &backchannel))
            controller_->setSpeechBackchannelEnabled(backchannel);
        ImGui::SliderFloat("Turn duration (s)", &speechTurnDuration_, 0.5f,
                           15.0f, "%.2f");
        controller_->setSpeechTurnDuration(speechTurnDuration_);
        if (ImGui::Button("Start Conversation")) {
            controller_->startSpeechConversation(
                controller_->speechRuntime().participantId(
                    static_cast<uint32_t>(selectedVoiceParticipant_)));
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop Conversation"))
            controller_->stopSpeechConversation();
        ImGui::SameLine();
        if (ImGui::Button("Submit Dialogue Line")) {
            DialogueLine line;
            line.speakerId = controller_->speechRuntime().participantId(
                static_cast<uint32_t>(selectedVoiceParticipant_));
            line.listenerId = controller_->speechRuntime().participantId(
                static_cast<uint32_t>(selectedSpeechListener_));
            line.text = speechText_;
            line.expression =
                static_cast<VoiceExpression>(selectedVoiceExpression_);
            controller_->submitDialogueLine(line);
        }
        ImGui::Text("Speaking %u  Listening %u  Active speaker %u  "
                    "Interruptions %u  Backchannels %u  Vocalizations %u",
                    controller_->speechRuntime().speakingCount(),
                    controller_->speechRuntime().listeningCount(),
                    controller_->speechRuntime().activeSpeakerId(),
                    controller_->speechRuntime().interruptionCount(),
                    controller_->speechRuntime().backchannelCount(),
                    controller_->speechRuntime().vocalizationCount());
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Speech input / recognition",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        bool mic = controller_->microphoneEnabled();
        if (ImGui::Checkbox("Enable microphone input (explicit opt-in)",
                            &mic))
            controller_->setMicrophoneEnabled(mic);
        const std::vector<std::string> providers =
            controller_->speechRecognitionProviderNames();
        if (!providers.empty()) {
            selectedRecognitionProvider_ = std::clamp(
                selectedRecognitionProvider_, 0,
                static_cast<int>(providers.size()) - 1);
            if (ImGui::BeginCombo(
                    "Recognition provider",
                    providers[static_cast<size_t>(
                        selectedRecognitionProvider_)].c_str())) {
                for (int i = 0; i < static_cast<int>(providers.size()); ++i) {
                    if (ImGui::Selectable(
                            providers[static_cast<size_t>(i)].c_str(),
                            i == selectedRecognitionProvider_)) {
                        selectedRecognitionProvider_ = i;
                        controller_->setSpeechRecognitionProvider(
                            providers[static_cast<size_t>(i)]);
                    }
                }
                ImGui::EndCombo();
            }
        }
        if (ImGui::Button("Start Listening")) {
            std::string error;
            if (!controller_->startSpeechListening("en", &error))
                speechStatus_ = "Listening failed: " + error;
            else
                speechStatus_ = "Listening started";
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop Listening"))
            controller_->stopSpeechListening();
        ImGui::SameLine();
        if (ImGui::Button("Feed Test Audio")) {
            std::vector<float> pcm(4800, 0.0f);
            for (size_t i = 0; i < pcm.size(); ++i)
                pcm[i] = 0.2f * std::sin(2.0f * 3.14159265f * 220.0f *
                                         static_cast<float>(i) / 48000.0f);
            std::string error;
            if (!controller_->feedSpeechRecognitionAudio(
                    pcm.data(), pcm.size(), 48000, &error))
                speechStatus_ = "Recognition feed failed: " + error;
        }
        ImGui::SameLine();
        if (ImGui::Button("Poll Recognition")) {
            SpeechRecognitionResult result;
            if (controller_->pollSpeechRecognition(result)) {
                speechTranscript_ = result.text;
                if (result.isFinal)
                    controller_->submitRecognitionResult(result);
                speechStatus_ = result.isFinal
                    ? "Final transcript submitted to dialogue"
                    : "Partial transcript received";
            }
        }
        ImGui::Text("Microphone %s  Capture backend %s  Capturing %s  "
                    "Listening %s  Partials %u  Finals %u",
                    controller_->microphoneEnabled() ? "enabled" : "disabled",
                    controller_->speechMicrophoneCaptureAvailable()
                        ? "available" : "unavailable",
                    controller_->speechMicrophoneCapturing() ? "yes" : "no",
                    controller_->speechRecognition().listening() ? "yes" : "no",
                    controller_->speechRecognition().partialCount(),
                    controller_->speechRecognition().finalCount());
        if (!speechTranscript_.empty())
            ImGui::Text("Transcript: %s", speechTranscript_.c_str());
    }
}


void HumanCharacterStudioWidget::renderSkeletalAnatomyEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    ImGui::TextWrapped(
        "Shared adult skeletal morphology: Male, Female and Custom profiles "
        "drive the authoritative skeleton, landmarks, bone geometry, dentition, "
        "brain envelope and soft-tissue warp with centralized anthropometric "
        "reference measurements.");
    SkeletalMorphology& sk = profile.skeletal;
    if (ImGui::BeginCombo("Skeletal Profile",
                          skeletalProfilePresetDisplayName(sk.preset))) {
        for (size_t i = 0; i < kSkeletalProfilePresetCount; ++i) {
            const auto preset = static_cast<SkeletalProfilePreset>(i);
            if (ImGui::Selectable(skeletalProfilePresetDisplayName(preset),
                                  sk.preset == preset)) {
                controller_->applySkeletalProfilePreset(preset);
                break;
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled(
        "Reference stature: %.2f m (preset); current profile stature %.2f m",
        skeletalProfileReferenceStatureMeters(sk.preset),
        profile.proportions.height);
    bool changed = false;
    if (ImGui::CollapsingHeader("Girdle, Limb & Robusticity")) {
        changed |= ImGui::SliderFloat("Robusticity", &sk.robusticity, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Shoulder Breadth Scale",
                                      &sk.shoulderBreadthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Clavicle Length Scale",
                                      &sk.clavicleLengthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Thoracic Width Scale",
                                      &sk.thoracicWidthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Thoracic Depth Scale",
                                      &sk.thoracicDepthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Rib Cage Length Scale",
                                      &sk.ribcageLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Humerus Length Scale",
                                      &sk.humerusLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Forearm Length Scale",
                                      &sk.forearmLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Femur Length Scale",
                                      &sk.femurLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Tibia Length Scale",
                                      &sk.tibiaLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Hand Length Scale",
                                      &sk.handLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Foot Length Scale",
                                      &sk.footLengthScale, 0.88f, 1.12f);
    }
    if (ImGui::CollapsingHeader("Pelvic Morphology")) {
        changed |= ImGui::SliderFloat("Pelvic Width Scale",
                                      &sk.pelvicWidthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Pelvic Depth Scale",
                                      &sk.pelvicDepthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Inlet AP Scale",
                                      &sk.pelvicInletApScale, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Inlet Transverse Scale",
                                      &sk.pelvicInletTransverseScale, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Subpubic Angle (deg)",
                                      &sk.subpubicAngleDeg, 55.0f, 110.0f);
        changed |= ImGui::SliderFloat("Iliac Flare (deg)",
                                      &sk.iliacFlareDeg, 4.0f, 28.0f);
        changed |= ImGui::SliderFloat("Sacrum Width Scale",
                                      &sk.sacrumWidthScale, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Sacrum Length Scale",
                                      &sk.sacrumLengthScale, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Sacrum Tilt (deg)",
                                      &sk.sacrumTiltDeg, 20.0f, 55.0f);
        changed |= ImGui::SliderFloat("Ischial Spacing Scale",
                                      &sk.ischialTuberositySpacingScale, 0.80f, 1.20f);
        changed |= ImGui::SliderFloat("Acetabular Spacing Scale",
                                      &sk.acetabularSpacingScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Acetabular Anteversion (deg)",
                                      &sk.acetabularAnteversionDeg, 5.0f, 35.0f);
        changed |= ImGui::SliderFloat("Femoral Neck Angle (deg)",
                                      &sk.femoralNeckAngleDeg, 110.0f, 140.0f);
        changed |= ImGui::SliderFloat("Femoral Head Scale",
                                      &sk.femoralHeadScale, 0.85f, 1.15f);
        ImGui::TextDisabled(
            "Measured inlet %.0f x %.0f mm, outlet %.0f x %.0f mm, "
            "ischial spacing %.0f mm, acetabular spacing %.0f mm",
            sk.pelvicInletApM(profile.proportions.height) * 1000.0f,
            sk.pelvicInletTransverseM(profile.proportions.height) * 1000.0f,
            sk.pelvicOutletApM(profile.proportions.height) * 1000.0f,
            sk.pelvicOutletTransverseM(profile.proportions.height) * 1000.0f,
            sk.ischialTuberositySpacingM(profile.proportions.height) * 1000.0f,
            sk.acetabularSpacingM(profile.proportions.height) * 1000.0f);
    }
    if (ImGui::CollapsingHeader("Craniofacial & Brain")) {
        changed |= ImGui::SliderFloat("Cranial Length Scale",
                                      &sk.cranialLengthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Cranial Width Scale",
                                      &sk.cranialWidthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Cranial Height Scale",
                                      &sk.cranialHeightScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Facial Width Scale",
                                      &sk.facialWidthScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Facial Height Scale",
                                      &sk.facialHeightScale, 0.88f, 1.12f);
        changed |= ImGui::SliderFloat("Forehead Slope (deg)",
                                      &sk.foreheadSlopeDeg, 4.0f, 26.0f);
        changed |= ImGui::SliderFloat("Brow Ridge Scale",
                                      &sk.browRidgeScale, 0.65f, 1.35f);
        changed |= ImGui::SliderFloat("Chin Projection Scale",
                                      &sk.chinProjectionScale, 0.75f, 1.25f);
        changed |= ImGui::SliderFloat("Brain Length Scale",
                                      &sk.brainLengthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Brain Width Scale",
                                      &sk.brainWidthScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Brain Height Scale",
                                      &sk.brainHeightScale, 0.85f, 1.15f);
        changed |= ImGui::SliderFloat("Brain Volume Scale",
                                      &sk.brainVolumeScale, 0.85f, 1.15f);
        const glm::vec3 br = sk.brainDimensionsM(profile.proportions.height);
        ImGui::TextDisabled(
            "Brain %.0f W x %.0f L x %.0f H mm, %.2f L; "
            "cranial vault %.0f W x %.0f L x %.0f H mm",
            br.x * 1000.0f, br.z * 1000.0f, br.y * 1000.0f,
            sk.brainVolumeLitres(profile.proportions.height),
            sk.neurocraniumDimensionsM(profile.proportions.height).x * 1000.0f,
            sk.neurocraniumDimensionsM(profile.proportions.height).z * 1000.0f,
            sk.neurocraniumDimensionsM(profile.proportions.height).y * 1000.0f);
    }
    if (ImGui::CollapsingHeader("Individual Variation & Age")) {
        changed |= ImGui::SliderFloat("Asymmetry", &sk.asymmetry, -1.0f, 1.0f);
        changed |= ImGui::SliderFloat("Age (years)", &sk.ageYears, 18.0f, 85.0f);
    }
    if (changed) {
        profile.sanitize();
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    }
    ImGui::Separator();
    ImGui::Text("Dentition");
    CharacterDentalProfile& dental = profile.dental;
    bool dentalChanged = false;
    dentalChanged |= ImGui::Checkbox("Permanent Dentition",
                                     &dental.permanentDentition);
    dentalChanged |= ImGui::Checkbox("Primary Dentition",
                                     &dental.primaryDentition);
    dentalChanged |= ImGui::Checkbox("Third Molars Present",
                                     &dental.thirdMolarsPresent);
    dentalChanged |= ImGui::SliderFloat("Arch Width Scale",
                                        &dental.archWidthScale, 0.85f, 1.15f);
    dentalChanged |= ImGui::SliderFloat("Tooth Size Scale",
                                        &dental.toothSizeScale, 0.85f, 1.15f);
    dentalChanged |= ImGui::SliderFloat("Spacing Scale",
                                        &dental.spacingScale, 0.90f, 1.10f);
    dentalChanged |= ImGui::SliderFloat("Rotation Variation (deg)",
                                        &dental.rotationVariationDeg, 0.0f, 12.0f);
    dentalChanged |= ImGui::SliderFloat("Overjet (mm)",
                                        &dental.overjetMm, 0.0f, 6.0f);
    dentalChanged |= ImGui::SliderFloat("Overbite (mm)",
                                        &dental.overbiteMm, 0.0f, 5.0f);
    if (ImGui::CollapsingHeader("Individual Tooth Visibility")) {
        selectedTooth_ = std::clamp(selectedTooth_, 0,
                                    static_cast<int>(kDentalToothCount) - 1);
        const auto tooth = static_cast<DentalToothId>(selectedTooth_);
        ImGui::Text("Selected tooth: %s (FDI %d)",
                    dentalToothDisplayName(tooth),
                    dentalToothFdiNumber(tooth));
        for (size_t i = 0; i < kDentalToothCount; ++i) {
            const auto id = static_cast<DentalToothId>(i);
            bool visible = (dental.visibleTeethMask &
                            (1u << static_cast<uint32_t>(id))) != 0u;
            ImGui::PushID(static_cast<int>(i) + 3000);
            if (ImGui::Checkbox(dentalToothDisplayName(id), &visible)) {
                if (visible)
                    dental.visibleTeethMask |= (1u << static_cast<uint32_t>(id));
                else
                    dental.visibleTeethMask &= ~(1u << static_cast<uint32_t>(id));
                dentalChanged = true;
            }
            ImGui::PopID();
        }
    }
    if (dentalChanged) {
        profile.sanitize();
        controller_->commitAnatomyEdit(
            characterRegionBit(CharacterRegion::Mouth));
    }
    ImGui::Separator();
    ImGui::Text("Anatomical Inspection");
    struct ModeButton { const char* label; CharacterVisualizationMode mode; };
    const ModeButton buttons[] = {
        {"Complete Character", CharacterVisualizationMode::Complete},
        {"Complete Skeleton", CharacterVisualizationMode::Skeleton},
        {"Skull", CharacterVisualizationMode::Skull},
        {"Spine", CharacterVisualizationMode::Spine},
        {"Rib Cage", CharacterVisualizationMode::RibCage},
        {"Shoulder Girdle", CharacterVisualizationMode::ShoulderGirdle},
        {"Pelvis", CharacterVisualizationMode::Pelvis},
        {"Dentition", CharacterVisualizationMode::Dentition},
        {"Dental Enamel", CharacterVisualizationMode::DentalEnamel},
        {"Dental Dentin", CharacterVisualizationMode::DentalDentin},
        {"Dental Pulp", CharacterVisualizationMode::DentalPulp},
        {"Dental Cementum", CharacterVisualizationMode::DentalCementum},
        {"Periodontal Ligament", CharacterVisualizationMode::DentalLigament},
        {"Brain / Cranial", CharacterVisualizationMode::Brain},
    };
    for (const ModeButton& button : buttons) {
        if (ImGui::Button(button.label))
            controller_->setVisualizationLayers(button.mode, 0u);
        if (&button != &buttons[sizeof(buttons) / sizeof(buttons[0]) - 1] &&
            ((&button - buttons) % 4) != 3)
            ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::Text("Individual Bone Inspection");
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    const int inspected = controller_->inspectedBone();
    ImGui::TextDisabled("Active filter: %s",
                        inspected >= 0 && inspected < static_cast<int>(
                            skeleton.boneCount())
                            ? characterBoneDisplayName(
                                  skeleton.boneAt(static_cast<size_t>(inspected)).id)
                            : "All bones");
    if (ImGui::Button("Show All Bones")) controller_->setInspectedBone(-1);
    if (ImGui::BeginCombo("Inspect Single Bone", "Select bone")) {
        for (size_t i = 0; i < skeleton.boneCount(); ++i) {
            const CharacterBoneId id = skeleton.boneAt(i).id;
            if (ImGui::Selectable(characterBoneDisplayName(id),
                                  inspected == static_cast<int>(i))) {
                controller_->setInspectedBone(static_cast<int>(i));
            }
        }
        ImGui::EndCombo();
    }
}

void HumanCharacterStudioWidget::renderAnatomyExplorer() {
    const auto& landmarks = controller_->landmarks();
    const auto& muscles = controller_->muscleCatalogue();
    ImGui::Text("Anatomical catalogue");
    ImGui::Text("Muscles: %zu   Tendons: %zu   Fascia/Ligaments: %zu",
                muscles.size(), controller_->tendonCatalogue().size(),
                controller_->fasciaCatalogue().size());
    ImGui::Separator();
    selectedRegion_ = std::clamp(selectedRegion_, 0,
                                 static_cast<int>(kCharacterRegionCount) - 1);
    if (ImGui::BeginCombo("Region",
                          characterRegionDisplayName(
                              static_cast<CharacterRegion>(selectedRegion_)))) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i) {
            if (ImGui::Selectable(characterRegionDisplayName(
                                      static_cast<CharacterRegion>(i)),
                                  static_cast<int>(i) == selectedRegion_))
                selectedRegion_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    const auto region = static_cast<CharacterRegion>(selectedRegion_);
    ImGui::Text("Stable id: %s   Bone: %s", characterRegionId(region),
                characterBoneDisplayName(characterRegionBone(region)));
    const int boneIndex = controller_->character().skeleton().indexOf(
        characterRegionBone(region));
    if (boneIndex >= 0) {
        const SkeletonBone& b = controller_->character().skeleton().boneAt(
            static_cast<size_t>(boneIndex));
        ImGui::TextDisabled("Bone key: %s   joint: %s",
                            characterBoneKey(b.id), jointTypeName(b.joint.type));
    }
    const GeometryTemplateKey& key =
        controller_->character().regionTemplate(region);
    ImGui::Text("Legacy fallback template: %s/%s v%u", key.nameSpace.c_str(),
                key.name.c_str(), key.schemaVersion);
    if (const CharacterGeometryTemplate* geometry =
            controller_->geometryLibrary().find(key)) {
        ImGui::TextDisabled("Fallback primitives: %zu", geometry->primitives.size());
    }
    ImGui::Separator();
    ImGui::Text("Landmarks (%zu)", landmarks.size());
    if (ImGui::BeginChild("LandmarkList", ImVec2(0.0f, 260.0f), true)) {
        for (const AnatomicalLandmark& l : landmarks) {
            const glm::vec3 p = controller_->landmarkWorldPosition(l.key.c_str());
            ImGui::Text("%s  (%.3f, %.3f, %.3f)", l.displayName.c_str(), p.x,
                        p.y, p.z);
        }
    }
    ImGui::EndChild();
}

void HumanCharacterStudioWidget::renderValidationCameras() {
    const auto& cameras = controller_->validationCameras();
    if (cameras.empty()) return;
    selectedCamera_ = std::clamp(selectedCamera_, 0,
                                 static_cast<int>(cameras.size()) - 1);
    if (ImGui::BeginCombo("Validation Camera",
                          cameras[static_cast<size_t>(selectedCamera_)].displayName.c_str())) {
        for (size_t i = 0; i < cameras.size(); ++i) {
            if (ImGui::Selectable(cameras[i].displayName.c_str(),
                                  static_cast<int>(i) == selectedCamera_))
                selectedCamera_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    const auto& cam = cameras[static_cast<size_t>(selectedCamera_)];
    if (ImGui::Button("Set Active Validation View")) {
        controller_->setValidationCamera(cam.key);
        selectedCamera_ = controller_->validationCameraIndex();
    }
    ImGui::Text("Key: %s   Close-up: %s   Focus: %s", cam.key.c_str(),
                cam.closeUp ? "yes" : "no",
                characterRegionDisplayName(cam.focusRegion));
    ImGui::Text("Position (%.2f, %.2f, %.2f)  Target (%.2f, %.2f, %.2f)  FOV %.1f",
                cam.position.x, cam.position.y, cam.position.z, cam.target.x,
                cam.target.y, cam.target.z, cam.fovDeg);
    ImGui::Separator();
    const auto& landmarks = controller_->landmarks();
    if (ImGui::BeginChild("ValidationLandmarks", ImVec2(0.0f, 240.0f), true)) {
        for (const AnatomicalLandmark& l : landmarks) {
            const glm::vec3 p = controller_->landmarkWorldPosition(l.key.c_str());
            ImGui::Text("%s: (%.3f, %.3f, %.3f)", l.key.c_str(), p.x, p.y, p.z);
        }
    }
    ImGui::EndChild();
    ImGui::Separator();
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    selectedBone_ = std::clamp(selectedBone_, 0,
                               static_cast<int>(skeleton.boneCount()) - 1);
    const auto axes = controller_->boneWorldAxes(
        skeleton.boneAt(static_cast<size_t>(selectedBone_)).id);
    ImGui::Text("Selected bone: %s",
                characterBoneDisplayName(
                    skeleton.boneAt(static_cast<size_t>(selectedBone_)).id));
    for (int i = 0; i < 3; ++i) {
        ImGui::Text("World axis %d: (%.3f, %.3f, %.3f)", i, axes[i].x,
                    axes[i].y, axes[i].z);
    }
}

void HumanCharacterStudioWidget::renderCardiopulmonaryEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    CardiopulmonaryProfile& cp = profile.cardiopulmonary;
    bool changed = false;
    bool phaseChanged = false;
    ImGui::TextDisabled("Task 14 cardiopulmonary system: heart/chambers, "
                        "valves/conduction/coronaries, lungs/airways/alveoli, "
                        "pulmonary and systemic circulation");
    struct CpModeButton { const char* label; CharacterVisualizationMode mode; };
    const CpModeButton buttons[] = {
        {"Complete Cardiopulmonary", CharacterVisualizationMode::Cardiopulmonary},
        {"Heart Only", CharacterVisualizationMode::HeartOnly},
        {"Heart External", CharacterVisualizationMode::HeartExternal},
        {"Heart Chambers", CharacterVisualizationMode::HeartChambers},
        {"Heart Valves", CharacterVisualizationMode::HeartValves},
        {"Heart Wall Layers", CharacterVisualizationMode::HeartLayers},
        {"Conduction", CharacterVisualizationMode::HeartConduction},
        {"Coronary Arteries", CharacterVisualizationMode::CoronaryArteries},
        {"Coronary Veins", CharacterVisualizationMode::CoronaryVeins},
        {"Coronary Circuit", CharacterVisualizationMode::CoronaryCirculation},
        {"Pulmonary Circuit", CharacterVisualizationMode::PulmonaryCirculation},
        {"Systemic Arteries", CharacterVisualizationMode::SystemicArteries},
        {"Systemic Veins", CharacterVisualizationMode::SystemicVeins},
        {"Lungs Only", CharacterVisualizationMode::LungsOnly},
        {"Lung Lobes", CharacterVisualizationMode::LungLobes},
        {"Bronchial Tree", CharacterVisualizationMode::BronchialTree},
        {"Alveoli", CharacterVisualizationMode::AlveoliInspection},
        {"Pleura / Pericardium", CharacterVisualizationMode::PleuraPericardium},
        {"Cross-Section",
         CharacterVisualizationMode::CardiopulmonaryCrossSection},
        {"Circulation Flow", CharacterVisualizationMode::Circulation}};
    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        if (ImGui::Button(buttons[i].label))
            controller_->setVisualizationLayers(buttons[i].mode, 0u);
        if (i + 1u < sizeof(buttons) / sizeof(buttons[0]) && (i % 4u) != 3u)
            ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::Text("Cardiac and respiratory mechanics");
    changed |= ImGui::Checkbox("Cardiac Animation",
                               &cp.cardiacAnimationEnabled);
    changed |= ImGui::Checkbox("Respiratory Animation",
                               &cp.respiratoryAnimationEnabled);
    changed |= ImGui::Checkbox("Circulation Flow Markers",
                               &cp.circulationFlowEnabled);
    changed |= ImGui::SliderFloat("Heart Rate (Hz)",
                                  &profile.heartbeatRateHz, 0.4f, 3.0f);
    changed |= ImGui::SliderFloat("Breathing Rate (Hz)",
                                  &profile.breathingRateHz, 0.05f, 1.0f);
    phaseChanged |= ImGui::SliderFloat("Cardiac Phase",
                                       &cp.cardiacPhaseOffset, 0.0f, 1.0f);
    phaseChanged |= ImGui::SliderFloat("Respiratory Phase",
                                       &cp.respiratoryPhaseOffset, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Cardiac Contraction",
                                  &cp.cardiacContractionScale, 0.0f, 1.5f);
    changed |= ImGui::SliderFloat("Respiratory Expansion",
                                  &cp.respiratoryExpansionScale, 0.0f, 1.5f);
    changed |= ImGui::SliderFloat("Valve Excursion",
                                  &cp.valveExcursionScale, 0.0f, 1.5f);
    changed |= ImGui::SliderFloat("Circulation Flow Speed",
                                  &cp.flowSpeed, 0.05f, 4.0f);
    changed |= ImGui::SliderFloat("Flow Marker Density",
                                  &cp.flowPulseDensity, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Alveolar Detail LOD",
                                  &cp.alveolarLod, 0.25f, 1.0f);
    if (changed || phaseChanged) {
        profile.sanitize();
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    }
    ImGui::Separator();
    ImGui::Text("Individual structure selection");
    static const std::vector<CardiopulmonaryStructure> structures =
        CardiopulmonaryCatalogue::createDefaultHuman();
    const std::string current = profile.isolatedCardiopulmonaryStructure.empty()
        ? std::string("None") : profile.isolatedCardiopulmonaryStructure;
    if (ImGui::BeginCombo("Isolated Structure", current.c_str())) {
        if (ImGui::Selectable("None",
                              profile.isolatedCardiopulmonaryStructure.empty())) {
            profile.isolatedCardiopulmonaryStructure.clear();
            controller_->commitAnatomyEdit(0);
        }
        for (const CardiopulmonaryStructure& s : structures) {
            if (ImGui::Selectable(s.displayName.c_str(),
                                  profile.isolatedCardiopulmonaryStructure == s.id)) {
                profile.isolatedCardiopulmonaryStructure = s.id;
                controller_->commitAnatomyEdit(0);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("%zu cardiopulmonary structures catalogued; "
                        "layer checkboxes in Visualization Modes control each "
                        "tissue independently.",
                        structures.size());
}


void HumanCharacterStudioWidget::renderDigestiveEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    DigestiveProfile& dg = profile.digestive;
    bool changed = false;
    bool phaseChanged = false;
    ImGui::TextDisabled("Task 15 digestive system: oral cavity/palate/tongue/"
                        "salivary glands, pharynx/oesophagus, stomach, small/"
                        "large intestine, liver/biliary tree, pancreas and "
                        "peritoneum/mesenteries");
    struct DgModeButton { const char* label; CharacterVisualizationMode mode; };
    const DgModeButton buttons[] = {
        {"Complete Digestive", CharacterVisualizationMode::Digestive},
        {"Oral Cavity", CharacterVisualizationMode::DigestiveOralCavity},
        {"Tongue", CharacterVisualizationMode::DigestiveTongue},
        {"Teeth", CharacterVisualizationMode::DigestiveTeeth},
        {"Salivary Glands", CharacterVisualizationMode::DigestiveSalivaryGlands},
        {"Pharynx / Oesophagus",
         CharacterVisualizationMode::DigestivePharynxEsophagus},
        {"Stomach", CharacterVisualizationMode::DigestiveStomach},
        {"Small Intestine", CharacterVisualizationMode::DigestiveSmallIntestine},
        {"Large Intestine", CharacterVisualizationMode::DigestiveLargeIntestine},
        {"Liver", CharacterVisualizationMode::DigestiveLiver},
        {"Biliary Tree", CharacterVisualizationMode::DigestiveBiliary},
        {"Pancreas", CharacterVisualizationMode::DigestivePancreas},
        {"Peritoneum", CharacterVisualizationMode::DigestivePeritoneumMesentery},
        {"Tract Only", CharacterVisualizationMode::DigestiveTractOnly},
        {"Accessory Organs", CharacterVisualizationMode::DigestiveAccessoryOrgans},
        {"Internal Lumens", CharacterVisualizationMode::DigestiveInternalLumens},
        {"Process Stages", CharacterVisualizationMode::DigestiveProcess},
        {"Cross-Section", CharacterVisualizationMode::DigestiveCrossSection}};
    for (size_t i = 0; i < sizeof(buttons) / sizeof(buttons[0]); ++i) {
        if (ImGui::Button(buttons[i].label))
            controller_->setVisualizationLayers(buttons[i].mode, 0u);
        if (i + 1u < sizeof(buttons) / sizeof(buttons[0]) && (i % 4u) != 3u)
            ImGui::SameLine();
    }
    ImGui::Separator();
    ImGui::Text("Digestive process and internal detail");
    changed |= ImGui::Checkbox("Process Animation", &dg.processAnimationEnabled);
    changed |= ImGui::SliderFloat("Process Speed", &dg.processSpeed, 0.05f, 4.0f);
    phaseChanged |= ImGui::SliderFloat("Process Phase", &dg.processPhase, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Mucosal / Villous LOD", &dg.detailLod,
                                  0.25f, 1.0f);
    changed |= ImGui::SliderFloat("Gastric / Colonic Distension",
                                  &dg.distensionScale, 0.5f, 1.5f);
    changed |= ImGui::Checkbox("Oral Stage", &dg.oralStageEnabled);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Oesophageal", &dg.esophagealStageEnabled);
    changed |= ImGui::Checkbox("Gastric", &dg.gastricStageEnabled);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Intestinal", &dg.intestinalStageEnabled);
    changed |= ImGui::Checkbox("Colonic", &dg.colonicStageEnabled);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Biliary / Pancreatic", &dg.biliaryStageEnabled);
    if (changed || phaseChanged) {
        profile.sanitize();
        controller_->commitAnatomyEdit(kAllCharacterRegionsMask);
    }
    ImGui::Separator();
    ImGui::Text("Individual structure selection");
    static const std::vector<DigestiveStructure> structures =
        DigestiveCatalogue::createDefaultHuman();
    const std::string current = profile.isolatedDigestiveStructure.empty()
        ? std::string("None") : profile.isolatedDigestiveStructure;
    if (ImGui::BeginCombo("Isolated Digestive Structure", current.c_str())) {
        if (ImGui::Selectable("None",
                              profile.isolatedDigestiveStructure.empty())) {
            profile.isolatedDigestiveStructure.clear();
            controller_->commitAnatomyEdit(0);
        }
        for (const DigestiveStructure& s : structures) {
            if (ImGui::Selectable(s.displayName.c_str(),
                                  profile.isolatedDigestiveStructure == s.id)) {
                profile.isolatedDigestiveStructure = s.id;
                controller_->commitAnatomyEdit(0);
            }
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("%zu digestive structures catalogued; internal "
                        "cavities/lumens and villous detail follow the LOD "
                        "slider; flow markers are illustrative stages.",
                        structures.size());
}

void HumanCharacterStudioWidget::renderDiagnostics() {
    const CharacterDiagnostics& d = controller_->diagnostics();
    ImGui::Text("Configured: %s", d.configured ? "yes" : "no");
    ImGui::Text("Characters: %u   Regions: %u (visible %u)", d.characterCount,
                d.regionCount, d.visibleRegionCount);
    ImGui::Text("Bones: %u   Unique templates: %u", d.boneCount,
                d.uniqueTemplateCount);
    ImGui::Text("Muscles: %u  Tendons: %u  Fascia: %u  Landmarks: %u",
                d.muscleCount, d.tendonCount, d.fasciaCount, d.landmarkCount);
    ImGui::Text("Anatomy primitives: %u  visible: %u", d.anatomyPrimitiveCount,
                d.visibleAnatomyPrimitiveCount);
    ImGui::Text("Dynamic bodies: %u / %u", d.dynamicBodyCount,
                d.dynamicBodyCapacity);
    ImGui::Text("  Capsules: %u   Ellipsoids: %u   Rounded boxes: %u",
                d.dynamicCapsuleCount, d.dynamicEllipsoidCount,
                d.dynamicRoundedBoxCount);
    ImGui::Text("GPU snapshot bytes: %u", d.gpuUploadBytes);
    ImGui::Text("Pose updates: %llu   Last: %.3f ms   Avg: %.3f ms",
                static_cast<unsigned long long>(d.poseUpdateCount),
                d.lastPoseUpdateMs,
                d.poseUpdateCount > 0
                    ? d.accumulatedPoseUpdateMs /
                          static_cast<float>(d.poseUpdateCount)
                    : 0.0f);
    ImGui::Text("Deformer version %llu  updates %llu  region rebuilds %llu",
                static_cast<unsigned long long>(d.deformerVersion),
                static_cast<unsigned long long>(d.deformerUpdateCount),
                static_cast<unsigned long long>(d.deformerTotalRegionRebuilds));
    ImGui::Text("Last rebuilt regions: %u", d.lastRebuiltRegionCount);
    ImGui::Separator();
    ImGui::Text("Surface groups: %u   Active SDF domains: %u",
                d.surfaceGroupCount, d.activeSdfDomainCount);
    ImGui::Text("Combined field words: %u   BVH nodes: %u (+%u group)",
                d.characterSdfWordCount, d.characterSdfBvhNodeCount,
                d.characterSdfGroupNodeCount);
    ImGui::Text("Avg candidates/query: %.2f   Avg BVH nodes/query: %.2f",
                d.candidatePrimitiveAverage, d.bvhTraversalAverage);
    ImGui::Text("Avg SDF query: %.4f ms   Normal eval: %.4f ms",
                d.sdfQueryAverageMs, d.normalEvaluationMs);
    ImGui::TextDisabled("Visualization mode %u  active layer mask 0x%llX",
                        d.currentVisualizationMode,
                        static_cast<unsigned long long>(d.activeLayerMask));
    ImGui::Separator();
    ImGui::Text("Primitives by tissue layer");
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        if (d.anatomyLayerCounts[i] == 0) continue;
        ImGui::Text("  %s: %u", anatomicalLayerDisplayName(
                                    static_cast<AnatomicalLayer>(i)),
                    d.anatomyLayerCounts[i]);
    }
    ImGui::Separator();
    ImGui::Text("Biomechanics timing: deformer %.3f ms (regions %.3f, "
                "model %.3f)  intersections %.3f ms",
                d.lastDeformerUpdateMs, d.lastRegionBuildMs,
                d.lastModelBuildMs, d.lastIntersectionAnalysisMs);
    ImGui::Text("Rebuilds: %llu unitary, %llu partial pose  auto activations %u  "
                "pose corrections %u",
                static_cast<unsigned long long>(d.fullUnitaryRebuilds),
                static_cast<unsigned long long>(d.partialPoseRebuilds),
                d.automaticActivationCount, d.lastPoseCorrectionCount);
    ImGui::Text("Self intersections: %u (max %u mm)",
                d.intersectionIssueCount, d.intersectionMaxPenetrationMm);
    ImGui::Separator();
    const char* locomotionModeName = characterLocomotionModeDisplayName(
        static_cast<CharacterLocomotionMode>(d.locomotionMode));
    ImGui::Text("Locomotion: %s  mode %s  steps %u  speed %.2f m/s  phase %.2f",
                d.locomotionEnabled ? "enabled" : "disabled",
                locomotionModeName, d.locomotionStepCount, d.locomotionSpeed,
                d.locomotionGaitPhase);
    ImGui::Text("Balance margin %.3f m  sole penetration L %.4f / R %.4f m  "
                "IK residual L %.4f / R %.4f m",
                d.locomotionBalanceMargin, d.locomotionLeftPenetration,
                d.locomotionRightPenetration, d.locomotionLeftIkResidual,
                d.locomotionRightIkResidual);
    ImGui::Separator();
    ImGui::Text("Scene time: %.3f s", d.sceneTimeSeconds);
    ImGui::Text("Ignored Character.* properties: %u", d.ignoredPropertyCount);
    if (ImGui::Button("Reset Incremental Edit Profile")) {
        controller_->resetEditProfile();
    }
}
