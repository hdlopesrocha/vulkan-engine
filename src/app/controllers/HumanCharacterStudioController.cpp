#include "src/app/controllers/HumanCharacterStudioController.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>
#include <string>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {

bool boneForPropertySuffix(const std::string& suffix, CharacterBoneId& out) {
    if (suffix == "Pelvis.Rotation") { out = CharacterBoneId::Pelvis; return true; }
    if (suffix == "Spine.Rotation") { out = CharacterBoneId::Spine; return true; }
    if (suffix == "Chest.Rotation") { out = CharacterBoneId::Chest; return true; }
    if (suffix == "Neck.Rotation") { out = CharacterBoneId::Neck; return true; }
    if (suffix == "Head.Rotation") { out = CharacterBoneId::Head; return true; }
    if (suffix == "LeftHip.Rotation") { out = CharacterBoneId::LeftHip; return true; }
    if (suffix == "LeftKnee.Rotation") { out = CharacterBoneId::LeftKnee; return true; }
    if (suffix == "LeftAnkle.Rotation") { out = CharacterBoneId::LeftAnkle; return true; }
    if (suffix == "RightHip.Rotation") { out = CharacterBoneId::RightHip; return true; }
    if (suffix == "RightKnee.Rotation") { out = CharacterBoneId::RightKnee; return true; }
    if (suffix == "RightAnkle.Rotation") { out = CharacterBoneId::RightAnkle; return true; }
    if (suffix == "LeftShoulder.Rotation") {
        out = CharacterBoneId::LeftShoulder;
        return true;
    }
    if (suffix == "LeftElbow.Rotation") { out = CharacterBoneId::LeftElbow; return true; }
    if (suffix == "LeftWrist.Rotation") { out = CharacterBoneId::LeftWrist; return true; }
    if (suffix == "RightShoulder.Rotation") {
        out = CharacterBoneId::RightShoulder;
        return true;
    }
    if (suffix == "RightElbow.Rotation") { out = CharacterBoneId::RightElbow; return true; }
    if (suffix == "RightWrist.Rotation") { out = CharacterBoneId::RightWrist; return true; }
    return false;
}

void setBodyBounds(DynamicSdfBodyGpu& body, const glm::vec3& minPoint,
                   const glm::vec3& maxPoint) {
    body.boundsMin = glm::vec4(minPoint, 0.0f);
    body.boundsMax = glm::vec4(maxPoint, 0.0f);
}

}  // namespace

HumanCharacterStudioController::HumanCharacterStudioController() = default;
HumanCharacterStudioController::~HumanCharacterStudioController() = default;

void HumanCharacterStudioController::clear() {
    character_ = CharacterInstance{};
    library_.clear();
    bodies_.clear();
    document_ = nullptr;
    configured_ = false;
    poseDirty_ = true;
    breathing_ = 0.0f;
    jawOpen_ = 0.0f;
    leftEyeBlink_ = 0.0f;
    rightEyeBlink_ = 0.0f;
    diagnostics_ = CharacterDiagnostics{};
}

bool HumanCharacterStudioController::configure(const SceneDocument* document) {
    if (configured_ && document_ == document) return true;
    clear();
    document_ = document;
    library_.createDefaultHumanTemplates();

    CharacterDefinition definition = CharacterDefinition::defaultHuman();
    if (document) {
        if (const geojson::Value* node = document->configObject("character");
            node && node->isObject()) {
            std::string parseError;
            if (!definition.fromJson(*node, &parseError)) {
                std::cerr << "[HumanCharacter] scene character configuration "
                             "fallback: " << parseError << std::endl;
                definition = CharacterDefinition::defaultHuman();
            }
        }
    }
    std::string initError;
    if (!character_.initialize(definition, library_, &initError)) {
        std::cerr << "[HumanCharacter] initialization failed: "
                  << initError << std::endl;
        clear();
        return false;
    }
    // Relaxed standing rest pose for the interactive scene (the walking
    // animation supplies full joint tracks when active).
    SkeletonPose& pose = character_.pose();
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftShoulder)] =
        glm::angleAxis(0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightShoulder)] =
        glm::angleAxis(-0.075f, glm::vec3(0.0f, 0.0f, 1.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    pose.localRotations[static_cast<size_t>(CharacterBoneId::RightElbow)] =
        glm::angleAxis(-0.18f, glm::vec3(1.0f, 0.0f, 0.0f));
    configured_ = true;
    poseDirty_ = true;
    rebuildBodies();
    std::cout << "[HumanCharacter] configured id=\"" << definition.id
              << "\" name=\"" << definition.name
              << "\" templates=" << library_.uniqueTemplateCount()
              << " regions=" << kCharacterRegionCount
              << " bodies=" << bodies_.size()
              << " dynamicCapacity=" << kDynamicSdfMaxBodies << std::endl;
    return true;
}

void HumanCharacterStudioController::applyAnimationValues(
    const std::unordered_map<std::string, AnimationValue>& values) {
    if (!configured_) return;
    bool changed = false;
    for (const auto& [id, value] : values) {
        if (id.rfind("Character.", 0) != 0) continue;
        const std::string suffix = id.substr(10);
        SkeletonPose& pose = character_.pose();
        if (suffix == "Root.Position") {
            pose.rootPosition = value.vec3();
            changed = true;
        } else if (suffix == "Root.Rotation") {
            pose.rootRotation = glm::normalize(value.quat());
            changed = true;
        } else if (suffix == "Pelvis.VerticalOffset") {
            pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)].y =
                value.component(0);
            changed = true;
        } else if (suffix == "Body.Breathing") {
            breathing_ = std::clamp(value.component(0), 0.0f, 1.0f);
            changed = true;
        } else if (suffix == "Face.Jaw.Open") {
            jawOpen_ = std::clamp(value.component(0), 0.0f, 1.0f);
            changed = true;
        } else if (suffix == "Face.LeftEye.Blink") {
            leftEyeBlink_ = std::clamp(value.component(0), 0.0f, 1.0f);
            changed = true;
        } else if (suffix == "Face.RightEye.Blink") {
            rightEyeBlink_ = std::clamp(value.component(0), 0.0f, 1.0f);
            changed = true;
        } else if (suffix == "LeftShoulder.Abduction" ||
                   suffix == "RightShoulder.Abduction") {
            // Compatibility channel; the authored rotation track already owns
            // shoulder abduction. Recognized without counting as ignored.
        } else {
            CharacterBoneId bone = CharacterBoneId::Root;
            if (boneForPropertySuffix(suffix, bone)) {
                pose.localRotations[static_cast<size_t>(bone)] =
                    glm::normalize(value.quat());
                changed = true;
            } else {
                ++diagnostics_.ignoredPropertyCount;
            }
        }
    }
    if (changed) {
        character_.skeleton().clampPose(character_.pose());
        poseDirty_ = true;
    }
}

void HumanCharacterStudioController::update(float sceneTimeSeconds) {
    diagnostics_.sceneTimeSeconds = sceneTimeSeconds;
    if (!configured_) {
        diagnostics_.configured = false;
        return;
    }
    diagnostics_.configured = true;
    if (poseDirty_) rebuildBodies();
}

bool HumanCharacterStudioController::currentPropertyValue(
    const std::string& id, AnimationValue& out) const {
    if (!configured_ || id.rfind("Character.", 0) != 0) return false;
    const std::string suffix = id.substr(10);
    const SkeletonPose& pose = character_.pose();
    if (suffix == "Root.Position") {
        out = AnimationValue::fromVec3(pose.rootPosition);
        return true;
    }
    if (suffix == "Root.Rotation") {
        out = AnimationValue::fromQuat(pose.rootRotation);
        return true;
    }
    if (suffix == "Pelvis.VerticalOffset") {
        out = AnimationValue::fromFloat(
            pose.localOffsets[static_cast<size_t>(CharacterBoneId::Pelvis)].y);
        return true;
    }
    if (suffix == "Body.Breathing") {
        out = AnimationValue::fromFloat(breathing_);
        return true;
    }
    if (suffix == "Face.Jaw.Open") {
        out = AnimationValue::fromFloat(jawOpen_);
        return true;
    }
    if (suffix == "Face.LeftEye.Blink") {
        out = AnimationValue::fromFloat(leftEyeBlink_);
        return true;
    }
    if (suffix == "Face.RightEye.Blink") {
        out = AnimationValue::fromFloat(rightEyeBlink_);
        return true;
    }
    if (suffix == "LeftShoulder.Abduction") {
        out = AnimationValue::fromFloat(0.075f);
        return true;
    }
    if (suffix == "RightShoulder.Abduction") {
        out = AnimationValue::fromFloat(0.075f);
        return true;
    }
    CharacterBoneId bone = CharacterBoneId::Root;
    if (boneForPropertySuffix(suffix, bone)) {
        out = AnimationValue::fromQuat(pose.localRotations[static_cast<size_t>(bone)]);
        return true;
    }
    return false;
}

bool HumanCharacterStudioController::setRegionVisible(CharacterRegion region,
                                                       bool visible) {
    if (!configured_) return false;
    const bool changed = character_.setRegionVisible(region, visible);
    if (changed) poseDirty_ = true;
    return changed;
}

bool HumanCharacterStudioController::isRegionVisible(
    CharacterRegion region) const {
    return character_.isRegionVisible(region);
}

void HumanCharacterStudioController::rebuildBodies() {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    bodies_.clear();
    if (!configured_) {
        poseDirty_ = false;
        updateDiagnostics();
        return;
    }
    const CharacterSkeleton& skeleton = character_.skeleton();
    const SkeletonPose pose = character_.pose();
    const float scale = std::max(character_.worldScale(), 0.5f);
    const auto world = skeleton.evaluateWorld(pose);
    const auto rotations = skeleton.evaluateWorldRotations(pose);
    uint32_t capsuleCount = 0u;
    uint32_t ellipsoidCount = 0u;

    for (size_t ri = 0; ri < kCharacterRegionCount; ++ri) {
        const auto region = static_cast<CharacterRegion>(ri);
        if (!character_.isRegionVisible(region)) continue;
        const CharacterGeometryTemplate* geometry =
            library_.find(character_.regionTemplate(region));
        if (!geometry) continue;
        const CharacterBoneId bone = characterRegionBone(region);
        const glm::vec3 bonePos =
            skeleton.boneWorldPosition(world, bone);
        const glm::quat boneRot =
            rotations[static_cast<size_t>(bone)];
        for (size_t pi = 0; pi < geometry->primitives.size(); ++pi) {
            if (bodies_.size() >= kDynamicSdfMaxBodies) break;
            const CharacterPrimitive& prim = geometry->primitives[pi];
            const glm::vec3 center =
                bonePos + boneRot * (prim.center * scale);
            const glm::quat rotation =
                glm::normalize(boneRot * prim.rotation);
            DynamicSdfBodyGpu body{};
            body.posType = glm::vec4(center, 0.0f);
            body.rot = glm::vec4(rotation.x, rotation.y, rotation.z,
                                 rotation.w);
            const bool isTorso = region == CharacterRegion::Thorax ||
                                 region == CharacterRegion::Abdomen;
            const float breathFactor =
                isTorso ? 1.0f + 0.012f * breathing_ : 1.0f;
            if (prim.kind == CharacterPrimitiveKind::TaperedCapsule) {
                const float halfLength =
                    std::max(prim.radii.z * scale, 0.005f);
                const float rBottom =
                    std::max(prim.radii.x * scale * breathFactor, 0.003f);
                const float rTop =
                    std::max(prim.radii.y * scale * breathFactor, 0.003f);
                const glm::vec3 axis =
                    rotation * glm::vec3(0.0f, 1.0f, 0.0f);
                const glm::vec3 a = center - axis * halfLength;
                const glm::vec3 b = center + axis * halfLength;
                const float r = std::max(rBottom, rTop);
                setBodyBounds(body, glm::min(a, b) - glm::vec3(r),
                              glm::max(a, b) + glm::vec3(r));
                body.shape = glm::vec4(rBottom, rTop, halfLength, 0.0f);
                body.meta = glm::uvec4(
                    0x9e3779b9u ^ (static_cast<uint32_t>(ri) * 131u) ^
                        (static_cast<uint32_t>(pi) * 17u),
                    static_cast<uint32_t>(ri),
                    static_cast<uint32_t>(prim.style),
                    DynamicSdfBodyGpu::kCapsule);
                ++capsuleCount;
            } else {
                glm::vec3 radii = prim.radii;
                if (prim.kind == CharacterPrimitiveKind::Sphere)
                    radii = glm::vec3(prim.radii.x);
                radii *= scale;
                if (isTorso) {
                    radii.x *= breathFactor;
                    radii.z *= breathFactor;
                }
                radii = glm::max(radii, glm::vec3(0.002f));
                const glm::mat3 r = glm::mat3_cast(rotation);
                const glm::mat3 absR(glm::abs(r[0]), glm::abs(r[1]),
                                     glm::abs(r[2]));
                const glm::vec3 halfExtent = absR * radii + glm::vec3(0.002f);
                setBodyBounds(body, center - halfExtent, center + halfExtent);
                body.shape = glm::vec4(radii, 0.0f);
                body.meta = glm::uvec4(
                    0x85ebca6bu ^ (static_cast<uint32_t>(ri) * 131u) ^
                        (static_cast<uint32_t>(pi) * 17u),
                    static_cast<uint32_t>(ri),
                    static_cast<uint32_t>(prim.style),
                    DynamicSdfBodyGpu::kEllipsoid);
                ++ellipsoidCount;
            }
            bodies_.push_back(body);
        }
    }
    poseDirty_ = false;
    const Clock::time_point end = Clock::now();
    const float elapsedMs = std::chrono::duration<float, std::milli>(
        end - start).count();
    ++diagnostics_.poseUpdateCount;
    diagnostics_.lastPoseUpdateMs = elapsedMs;
    diagnostics_.accumulatedPoseUpdateMs += elapsedMs;
    diagnostics_.dynamicCapsuleCount = capsuleCount;
    diagnostics_.dynamicEllipsoidCount = ellipsoidCount;
    updateDiagnostics();
}

void HumanCharacterStudioController::updateDiagnostics() {
    diagnostics_.configured = configured_;
    diagnostics_.characterCount = configured_ ? 1u : 0u;
    diagnostics_.regionCount = static_cast<uint32_t>(kCharacterRegionCount);
    uint32_t visibleRegions = 0u;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (character_.isRegionVisible(static_cast<CharacterRegion>(i)))
            ++visibleRegions;
    }
    diagnostics_.visibleRegionCount = visibleRegions;
    diagnostics_.boneCount = static_cast<uint32_t>(kCharacterBoneCount);
    diagnostics_.uniqueTemplateCount =
        static_cast<uint32_t>(library_.uniqueTemplateCount());
    diagnostics_.regionInstanceCount =
        static_cast<uint32_t>(kCharacterRegionCount);
    diagnostics_.templateReuseRatio =
        library_.reuseRatio(kCharacterRegionCount);
    diagnostics_.dynamicBodyCount = static_cast<uint32_t>(bodies_.size());
    diagnostics_.dynamicBodyCapacity = kDynamicSdfMaxBodies;
    diagnostics_.gpuUploadBytes = static_cast<uint32_t>(
        bodies_.size() * sizeof(DynamicSdfBodyGpu) +
        sizeof(DynamicSdfParamsGpu));
}
