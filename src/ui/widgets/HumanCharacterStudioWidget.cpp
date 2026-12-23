#include "src/ui/widgets/HumanCharacterStudioWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include <imgui.h>

#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/character/AnatomicalLandmarkCatalogue.hpp"
#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterAnatomyValidation.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/FacialExpression.hpp"
#include "src/core/character/HandGesture.hpp"
#include "src/core/character/JointType.hpp"
#include "src/core/character/PosePreset.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

const char* kSections[] = {
    "Character Overview",
    "Visualization Modes",
    "Body Editor",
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
    "Anatomy Explorer",
    "Validation Cameras",
    "Character Diagnostics",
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
        case 3: renderSkeletonEditor(); break;
        case 4: renderJointEditor(); break;
        case 5: renderMuscleEditor(); break;
        case 6: renderTendonFasciaEditor(); break;
        case 7: renderFatEditor(); break;
        case 8: renderSkinEditor(); break;
        case 9: renderFaceEditor(); break;
        case 10: renderEarNoseEditor(); break;
        case 11: renderHandEditor(); break;
        case 12: renderFootEditor(); break;
        case 13: renderPresetsEditor(); break;
        case 14: renderAnatomyExplorer(); break;
        case 15: renderValidationCameras(); break;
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
    ImGui::Text("Dynamic SDF bodies: %u / %u (%u capsules, %u ellipsoids, "
                "%u rounded boxes)",
                diag.dynamicBodyCount, diag.dynamicBodyCapacity,
                diag.dynamicCapsuleCount, diag.dynamicEllipsoidCount,
                diag.dynamicRoundedBoxCount);
    ImGui::Text("GPU snapshot: %u bytes", diag.gpuUploadBytes);
    ImGui::Text("Visualization: %s (mask 0x%X)",
                characterVisualizationModeDisplayName(
                    profile.visualizationMode),
                diag.activeLayerMask);
    ImGui::Text("Deformer version %llu   Updates %llu   Region rebuilds %llu",
                static_cast<unsigned long long>(diag.deformerVersion),
                static_cast<unsigned long long>(diag.deformerUpdateCount),
                static_cast<unsigned long long>(diag.deformerTotalRegionRebuilds));
    ImGui::Separator();
    ImGui::TextWrapped(
        "The character is a multilayer anatomical SDF rendered through the "
        "existing octree raymarch dynamic-body path. Smooth unions run inside "
        "tissue layers only; boundaries between bone/muscle/tendon/fascia/fat/"
        "skin stay hard. Use Visualization Modes and the anatomy sections to "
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
    ImGui::TextDisabled("Layer mask 0x%X",
                        characterVisualizationLayerMask(
                            profile.visualizationMode));
    if (changedMask) controller_->commitAnatomyEdit(0);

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
    if (ImGui::BeginCombo("Selected Muscle", muscle.displayName.c_str())) {
        for (size_t i = 0; i < muscles.size(); ++i) {
            if (ImGui::Selectable(muscles[i].displayName.c_str(),
                                  static_cast<int>(i) == selectedMuscle_))
                selectedMuscle_ = static_cast<int>(i);
        }
        ImGui::EndCombo();
    }
    ImGui::TextDisabled("Stable id: %s", muscle.id.c_str());
    ImGui::Text("Region: %s   Depth layer: %u",
                characterRegionDisplayName(muscle.region), muscle.depthLayer);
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
    }
    ImGui::Separator();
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
    uint64_t dirty = 0;
    auto global = [&](const char* label, float* value, float lo, float hi) {
        if (ImGui::SliderFloat(label, value, lo, hi)) {
            changed = true;
            dirty |= kAllCharacterRegionsMask;
        }
    };
    global("Epidermis Thickness (mm)", &skin.epidermisThicknessMm, 0.02f, 0.30f);
    global("Dermis Thickness (mm)", &skin.dermisThicknessMm, 0.4f, 4.0f);
    global("Elasticity", &skin.elasticity, 0.0f, 1.0f);
    global("Tension", &skin.tension, 0.0f, 1.0f);
    global("Roughness", &skin.roughness, 0.0f, 1.0f);
    global("Pore Size", &skin.poreSize, 0.0f, 1.0f);
    global("Wrinkle Depth", &skin.wrinkleDepth, 0.0f, 1.0f);
    global("Subsurface Scattering", &skin.sssStrength, 0.0f, 1.0f);
    global("Oiliness", &skin.oiliness, 0.0f, 1.0f);
    global("Melanin", &skin.melanin, 0.0f, 1.0f);
    ImGui::Separator();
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
    regionChanged |= ImGui::SliderFloat("Region Elasticity", &m.elasticity, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Tension", &m.tension, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Roughness", &m.roughness, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Pore", &m.pore, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Wrinkle", &m.wrinkle, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region SSS", &m.sss, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Oiliness", &m.oiliness, 0.2f, 2.5f);
    regionChanged |= ImGui::SliderFloat("Region Melanin", &m.melanin, 0.2f, 2.5f);
    if (regionChanged) {
        changed = true;
        dirty |= characterRegionBit(static_cast<CharacterRegion>(selectedRegion_));
    }
    if (changed) controller_->commitAnatomyEdit(dirty);
    const auto region = static_cast<CharacterRegion>(selectedRegion_);
    const float sampleWrinkle = skin.wrinkleField(region, {0.05f, 0.2f, 0.02f},
                                                  1.0f, 0.0f, 0.02f, 0.2f);
    ImGui::TextDisabled("Sample deformation wrinkle mask: %.3f  depth %.4f mm",
                        sampleWrinkle,
                        skin.wrinkleDepthAt(region, {0.05f, 0.2f, 0.02f},
                                            1.0f, 0.0f, 0.02f, 0.2f) * 1000.0f);
}

void HumanCharacterStudioWidget::renderFaceEditor() {
    CharacterAnatomyProfile& profile = controller_->editProfile();
    FacialParameters& face = profile.face;
    bool changed = false;
    auto slider = [&](const char* label, float* value, float lo, float hi) {
        changed |= ImGui::SliderFloat(label, value, lo, hi);
    };
    slider("Eye Size", &face.eyeSize, 0.65f, 1.5f);
    slider("Eye Spacing", &face.eyeSpacing, 0.75f, 1.35f);
    slider("Eye Socket Depth", &face.eyeSocketDepth, 0.0f, 1.0f);
    slider("Iris Size", &face.irisSize, 0.25f, 0.85f);
    slider("Pupil Size", &face.pupilSize, 0.12f, 0.85f);
    slider("Gaze Yaw (deg)", &face.gazeYawDeg, -45.0f, 45.0f);
    slider("Gaze Pitch (deg)", &face.gazePitchDeg, -35.0f, 35.0f);
    slider("Eyelid Open Left", &face.eyelidOpenLeft, 0.0f, 1.0f);
    slider("Eyelid Open Right", &face.eyelidOpenRight, 0.0f, 1.0f);
    slider("Brow Height", &face.browHeight, 0.0f, 1.0f);
    slider("Brow Arch", &face.browArch, 0.0f, 1.0f);
    slider("Brow Thickness", &face.browThickness, 0.0f, 1.0f);
    ImGui::Separator();
    slider("Nose Bridge Height", &face.noseBridgeHeight, 0.0f, 1.0f);
    slider("Nose Bridge Width", &face.noseBridgeWidth, 0.0f, 1.0f);
    slider("Nose Tip Projection", &face.noseTipProjection, 0.0f, 1.0f);
    slider("Nose Tip Width", &face.noseTipWidth, 0.0f, 1.0f);
    slider("Nose Tip Rotation", &face.noseTipRotationDeg, -35.0f, 35.0f);
    slider("Nostril Width", &face.nostrilWidth, 0.0f, 1.0f);
    slider("Nostril Flare", &face.nostrilFlare, 0.0f, 1.0f);
    slider("Cartilage Thickness", &face.cartilageThickness, 0.0f, 1.0f);
    ImGui::Separator();
    slider("Upper Lip Thickness", &face.upperLipThickness, 0.0f, 1.0f);
    slider("Lower Lip Thickness", &face.lowerLipThickness, 0.0f, 1.0f);
    slider("Philtrum Depth", &face.philtrumDepth, 0.0f, 1.0f);
    slider("Mouth Width", &face.mouthWidth, 0.0f, 1.0f);
    slider("Mouth Open", &face.mouthOpen, 0.0f, 1.0f);
    slider("Jaw Width", &face.jawWidth, 0.0f, 1.0f);
    slider("Chin Projection", &face.chinProjection, 0.0f, 1.0f);
    slider("Chin Height", &face.chinHeight, 0.0f, 1.0f);
    slider("Cheekbone Prominence", &face.cheekboneProminence, 0.0f, 1.0f);
    slider("Cheek Fullness", &face.cheekFullness, 0.0f, 1.0f);
    slider("Ear Size", &face.earSize, 0.0f, 1.0f);
    slider("Ear Rotation", &face.earRotationDeg, -40.0f, 40.0f);
    slider("Ear Position", &face.earPosition, 0.0f, 1.0f);
    slider("Buccal Fat", &face.buccalFat, 0.0f, 1.0f);
    slider("Malar Fat", &face.malarFat, 0.0f, 1.0f);
    slider("Facial Asymmetry", &face.asymmetry, -1.0f, 1.0f);
    ImGui::Separator();
    ImGui::TextDisabled("Expression muscle-group weights");
    slider("Frontalis", &face.frontalis, 0.0f, 1.0f);
    slider("Orbicularis Oculi", &face.orbicularisOculi, 0.0f, 1.0f);
    slider("Zygomaticus Major", &face.zygomaticusMajor, 0.0f, 1.0f);
    slider("Risorius", &face.risorius, 0.0f, 1.0f);
    slider("Orbicularis Oris", &face.orbicularisOris, 0.0f, 1.0f);
    slider("Mentalis", &face.mentalis, 0.0f, 1.0f);
    slider("Depressor Anguli Oris", &face.depressorAnguliOris, 0.0f, 1.0f);
    slider("Masseter", &face.masseter, 0.0f, 1.0f);
    ImGui::Text("Blink L %.2f  R %.2f   Jaw %.2f", face.blinkLeft,
                face.blinkRight, face.jawOpen);
    if (ImGui::Button("Blink Left")) controller_->setExpression(FacialExpression::BlinkLeft, 1.0f);
    ImGui::SameLine();
    if (ImGui::Button("Blink Right")) controller_->setExpression(FacialExpression::BlinkRight, 1.0f);
    ImGui::SameLine();
    if (ImGui::Button("Reset Expressions")) controller_->setExpression(FacialExpression::Neutral, 0.0f);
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
    changed |= ImGui::SliderFloat("Ear Size", &face.earSize, 0.0f, 1.0f);
    changed |= ImGui::SliderFloat("Ear Rotation", &face.earRotationDeg, -40.0f, 40.0f);
    changed |= ImGui::SliderFloat("Ear Position", &face.earPosition, 0.0f, 1.0f);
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
    ImGui::TextDisabled("Visualization mode %u  active layer mask 0x%X",
                        d.currentVisualizationMode, d.activeLayerMask);
    ImGui::Separator();
    ImGui::Text("Primitives by tissue layer");
    for (size_t i = 0; i < kAnatomicalLayerCount; ++i) {
        if (d.anatomyLayerCounts[i] == 0) continue;
        ImGui::Text("  %s: %u", anatomicalLayerDisplayName(
                                    static_cast<AnatomicalLayer>(i)),
                    d.anatomyLayerCounts[i]);
    }
    ImGui::Separator();
    ImGui::Text("Scene time: %.3f s", d.sceneTimeSeconds);
    ImGui::Text("Ignored Character.* properties: %u", d.ignoredPropertyCount);
    if (ImGui::Button("Reset Incremental Edit Profile")) {
        controller_->resetEditProfile();
    }
}
