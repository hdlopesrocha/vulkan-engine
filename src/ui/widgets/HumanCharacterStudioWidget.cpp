#include "src/ui/widgets/HumanCharacterStudioWidget.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include <imgui.h>

#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/JointType.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

namespace {

const char* kSections[] = {
    "Character Overview",
    "Body Editor",
    "Skeleton Editor",
    "Joint Editor",
    "Muscle Editor",
    "Soft Tissue Editor",
    "Fat Distribution",
    "Face Editor",
    "Facial Muscle Editor",
    "Eye Editor",
    "Mouth and Jaw Editor",
    "Ear and Nose Editor",
    "Hand Editor",
    "Foot Editor",
    "Skin Editor",
    "Hair Editor",
    "Anatomy Explorer",
    "Pose Editor",
    "Character Diagnostics",
};

constexpr int kSectionCount =
    static_cast<int>(sizeof(kSections) / sizeof(kSections[0]));

}  // namespace

HumanCharacterStudioWidget::HumanCharacterStudioWidget(
    HumanCharacterStudioController* controller)
    : Widget("Human Character Studio", WidgetCategory::World, u8"\uf2dc"),
      controller_(controller) {
    open_ = false;
}

void HumanCharacterStudioWidget::render() {
    if (!controller_) return;
    ImGui::SetNextWindowSize(ImVec2(540.0f, 720.0f), ImGuiCond_FirstUseEver);
    WindowGuard guard(displayTitle().c_str(), &open_);
    if (!guard.visible()) return;

    if (!controller_->configured()) {
        ImGui::TextWrapped(
            "Open the Human Character scene (Panels > Scenes > Human Character) "
            "to configure the articulated SDF character instance.");
        return;
    }

    if (ImGui::BeginCombo("Section", kSections[section_])) {
        for (int i = 0; i < kSectionCount; ++i) {
            const bool selected = (i == section_);
            if (ImGui::Selectable(kSections[i], selected)) section_ = i;
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();

    switch (section_) {
        case 0: renderOverview(); break;
        case 1: renderBodyEditor(); break;
        case 2: renderSkeletonEditor(); break;
        case 3:
            renderPlannedSection(
                "Joint Editor",
                "Joint frames, limits, stiffness and damping are active in the "
                "skeleton (shown in Skeleton Editor). Interactive limit editing "
                "is planned for the joint milestone.");
            break;
        case 4:
            renderPlannedSection(
                "Muscle Editor",
                "Stable muscle property channels are reserved in the Animation "
                "Studio catalogue; full muscular geometry and activation "
                "deformation are future milestones.");
            break;
        case 5:
        case 6:
            renderPlannedSection(
                section_ == 5 ? "Soft Tissue Editor" : "Fat Distribution",
                "Regional fat and soft-tissue volumes are represented by the "
                "character template architecture and documented in the "
                "Human Character Studio report; interactive distribution is a "
                "future milestone.");
            break;
        case 7:
        case 8:
        case 9:
        case 10:
            renderPlannedSection(
                kSections[section_],
                "Facial anatomy, expression muscles, eyes/blinking and oral "
                "anatomy are specified in the architecture report. The initial "
                "vertical slice uses a neutral stylized head and reserves the "
                "Jaw.Open / eye blink property channels.");
            break;
        case 11:
        case 12:
        case 13:
        case 14:
        case 15:
            renderPlannedSection(
                kSections[section_],
                "Detailed hands, feet, skin microdetail and hair are future "
                "milestones. The current character uses shared organic capsule "
                "and ellipsoid templates with skin/cloth/shoe/hair shading.");
            break;
        case 16:
            renderPlannedSection(
                "Anatomy Explorer",
                "All 17 anatomical regions and 18 bones are live in the scene. "
                "The hierarchy is shown in the Skeleton Editor and the region "
                "bindings in the Body Editor.");
            break;
        case 17: renderPoseEditor(); break;
        default: renderDiagnostics(); break;
    }
}

void HumanCharacterStudioWidget::renderOverview() {
    const CharacterDefinition& def = controller_->definition();
    const CharacterDiagnostics& diag = controller_->diagnostics();
    ImGui::Text("Character: %s", def.name.c_str());
    ImGui::TextDisabled("Stable id: %s", def.id.c_str());
    ImGui::Text("Age profile: %s   Height scale: %.2f", def.ageProfile.c_str(),
                def.heightScale);
    ImGui::Separator();
    ImGui::Text("Regions: %u / %u visible", diag.visibleRegionCount,
                diag.regionCount);
    ImGui::Text("Bones: %u", diag.boneCount);
    ImGui::Text("Unique templates: %u   Reuse ratio: %.2fx",
                diag.uniqueTemplateCount, diag.templateReuseRatio);
    ImGui::Text("Dynamic SDF bodies: %u (%u capsules, %u ellipsoids)",
                diag.dynamicBodyCount, diag.dynamicCapsuleCount,
                diag.dynamicEllipsoidCount);
    ImGui::Text("Dynamic GPU upload snapshot: %u bytes", diag.gpuUploadBytes);
    ImGui::Separator();
    ImGui::TextWrapped(
        "The character is rendered by the existing octree SDF raymarcher's "
        "dynamic analytic SDF body path (primary, shadow and GI/reflection "
        "queries). Animation Studio tracks drive stable Character.* properties "
        "without rebuilding the octree.");
}

void HumanCharacterStudioWidget::renderBodyEditor() {
    selectedRegion_ = std::clamp(selectedRegion_, 0,
                                 static_cast<int>(kCharacterRegionCount) - 1);
    bool changed = false;
    if (ImGui::BeginChild("CharacterRegions", ImVec2(0.0f, 300.0f), true)) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i) {
            const auto region = static_cast<CharacterRegion>(i);
            bool visible = controller_->isRegionVisible(region);
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Checkbox(characterRegionDisplayName(region), &visible)) {
                controller_->setRegionVisible(region, visible);
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::Selectable("select",
                                  static_cast<int>(i) == selectedRegion_)) {
                selectedRegion_ = static_cast<int>(i);
            }
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    (void)changed;
    if (ImGui::Button("Show All Regions")) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i)
            controller_->setRegionVisible(static_cast<CharacterRegion>(i), true);
    }
    ImGui::Separator();
    const auto region = static_cast<CharacterRegion>(selectedRegion_);
    const GeometryTemplateKey& key =
        controller_->character().regionTemplate(region);
    ImGui::Text("Selected region: %s", characterRegionDisplayName(region));
    ImGui::TextDisabled("Stable id: %s", characterRegionId(region));
    ImGui::Text("Bone: %s", characterBoneDisplayName(characterRegionBone(region)));
    ImGui::Text("Template: %s/%s v%u", key.nameSpace.c_str(), key.name.c_str(),
                key.schemaVersion);
    if (const CharacterGeometryTemplate* geometry =
            controller_->geometryLibrary().find(key)) {
        ImGui::Text("Primitives: %zu   Conservative local bounds: (%.3f, %.3f, %.3f) .. (%.3f, %.3f, %.3f)",
                    geometry->primitives.size(),
                    geometry->localBoundsMin.x, geometry->localBoundsMin.y,
                    geometry->localBoundsMin.z, geometry->localBoundsMax.x,
                    geometry->localBoundsMax.y, geometry->localBoundsMax.z);
    }
}

void HumanCharacterStudioWidget::renderSkeletonEditor() {
    const CharacterSkeleton& skeleton = controller_->character().skeleton();
    const SkeletonPose& pose = controller_->character().pose();
    if (ImGui::BeginChild("CharacterSkeleton", ImVec2(0.0f, 440.0f), true)) {
        for (size_t i = 0; i < skeleton.boneCount(); ++i) {
            const SkeletonBone& bone = skeleton.boneAt(i);
            const char* parent = bone.parent >= 0
                ? characterBoneDisplayName(skeleton.boneAt(
                      static_cast<size_t>(bone.parent)).id)
                : "root";
            ImGui::Text("%s  [%s]", characterBoneDisplayName(bone.id),
                        jointTypeName(bone.joint.type));
            ImGui::TextDisabled(
                "  key=%s parent=%s rest=(%.3f, %.3f, %.3f) limits=(%.0f..%.0f, %.0f..%.0f, %.0f..%.0f)",
                characterBoneKey(bone.id), parent,
                bone.restLocalTranslation.x, bone.restLocalTranslation.y,
                bone.restLocalTranslation.z, bone.joint.limitMinDeg.x,
                bone.joint.limitMaxDeg.x, bone.joint.limitMinDeg.y,
                bone.joint.limitMaxDeg.y, bone.joint.limitMinDeg.z,
                bone.joint.limitMaxDeg.z);
            (void)pose;
        }
    }
    ImGui::EndChild();
}

void HumanCharacterStudioWidget::renderPoseEditor() {
    SkeletonPose& pose = controller_->character().pose();
    ImGui::Text("Root position: (%.3f, %.3f, %.3f)", pose.rootPosition.x,
                pose.rootPosition.y, pose.rootPosition.z);
    ImGui::Text("Breathing: %.2f   Jaw: %.2f", controller_->breathing(),
                controller_->jawOpen());
    ImGui::TextWrapped(
        "Pose editing is driven by Animation Studio tracks. Open the Human "
        "Walk Forward (4 s) project to scrub, edit or re-render the walking "
        "cycle. The controls below provide a quick neutral standing pose.");
    if (ImGui::Button("Reset Skeleton Pose")) {
        pose = SkeletonPose{};
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
            glm::angleAxis(0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
            glm::angleAxis(-0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
            glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
        pose.localRotations[static_cast<size_t>(CharacterBoneId::RightElbow)] =
            glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    }
    ImGui::Separator();
    const auto dumpJoint = [&](CharacterBoneId bone) {
        const glm::quat q = pose.localRotations[static_cast<size_t>(bone)];
        const glm::vec3 e = glm::degrees(glm::eulerAngles(q));
        ImGui::Text("%s: pitch %.1f  yaw %.1f  roll %.1f deg",
                    characterBoneDisplayName(bone), e.x, e.y, e.z);
    };
    dumpJoint(CharacterBoneId::Pelvis);
    dumpJoint(CharacterBoneId::LeftHip);
    dumpJoint(CharacterBoneId::LeftKnee);
    dumpJoint(CharacterBoneId::LeftAnkle);
    dumpJoint(CharacterBoneId::LeftShoulder);
    dumpJoint(CharacterBoneId::LeftElbow);
}

void HumanCharacterStudioWidget::renderDiagnostics() {
    const CharacterDiagnostics& d = controller_->diagnostics();
    ImGui::Text("Configured: %s", d.configured ? "yes" : "no");
    ImGui::Text("Characters: %u   Regions: %u (visible %u)", d.characterCount,
                d.regionCount, d.visibleRegionCount);
    ImGui::Text("Bones: %u   Unique templates: %u", d.boneCount,
                d.uniqueTemplateCount);
    ImGui::Text("Region instances: %u   Template reuse: %.2fx",
                d.regionInstanceCount, d.templateReuseRatio);
    ImGui::Text("Dynamic bodies: %u / %u", d.dynamicBodyCount,
                d.dynamicBodyCapacity);
    ImGui::Text("  Capsules: %u   Ellipsoids: %u", d.dynamicCapsuleCount,
                d.dynamicEllipsoidCount);
    ImGui::Text("GPU snapshot bytes: %u", d.gpuUploadBytes);
    ImGui::Text("Pose updates: %llu   Last: %.3f ms   Avg: %.3f ms",
                static_cast<unsigned long long>(d.poseUpdateCount),
                d.lastPoseUpdateMs,
                d.poseUpdateCount > 0
                    ? d.accumulatedPoseUpdateMs /
                          static_cast<float>(d.poseUpdateCount)
                    : 0.0f);
    ImGui::Text("Scene time: %.3f s", d.sceneTimeSeconds);
    ImGui::Text("Ignored Character.* properties: %u", d.ignoredPropertyCount);
}

void HumanCharacterStudioWidget::renderPlannedSection(const char* title,
                                                       const char* note) {
    ImGui::Text("%s", title);
    ImGui::Separator();
    ImGui::TextWrapped("%s", note);
}
