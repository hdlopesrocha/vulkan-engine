#include "src/world/characters/CharacterInstance.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/core/character/CharacterBoneId.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"

CharacterInstance::~CharacterInstance() {
    shutdown();
}

CharacterInstance::CharacterInstance(const CharacterInstance& other)
    : definition_(other.definition_),
      pose_(other.pose_),
      library_(other.library_),
      boundKeys_(other.boundKeys_),
      acquired_{},
      regionVisible_(other.regionVisible_),
      anatomyDeformer_(other.anatomyDeformer_) {
    retainTemplates();
}

CharacterInstance& CharacterInstance::operator=(
    const CharacterInstance& other) {
    if (this == &other) return *this;
    shutdown();
    definition_ = other.definition_;
    pose_ = other.pose_;
    library_ = other.library_;
    boundKeys_ = other.boundKeys_;
    regionVisible_ = other.regionVisible_;
    anatomyDeformer_ = other.anatomyDeformer_;
    acquired_.fill(false);
    retainTemplates();
    return *this;
}

CharacterInstance::CharacterInstance(CharacterInstance&& other) noexcept
    : definition_(std::move(other.definition_)),
      pose_(other.pose_),
      library_(other.library_),
      boundKeys_(other.boundKeys_),
      acquired_(other.acquired_),
      regionVisible_(other.regionVisible_),
      anatomyDeformer_(std::move(other.anatomyDeformer_)) {
    other.library_ = nullptr;
    other.acquired_.fill(false);
}

CharacterInstance& CharacterInstance::operator=(
    CharacterInstance&& other) noexcept {
    if (this == &other) return *this;
    shutdown();
    definition_ = std::move(other.definition_);
    pose_ = other.pose_;
    library_ = other.library_;
    boundKeys_ = other.boundKeys_;
    acquired_ = other.acquired_;
    regionVisible_ = other.regionVisible_;
    anatomyDeformer_ = std::move(other.anatomyDeformer_);
    other.library_ = nullptr;
    other.acquired_.fill(false);
    return *this;
}

bool CharacterInstance::initialize(const CharacterDefinition& definition,
                                   CharacterGeometryLibrary& library,
                                   std::string* error) {
    shutdown();
    if (!definition.validate(error)) return false;
    definition_ = definition;
    // The viewer's authoritative rest hierarchy follows the persisted
    // skeletal morphology/stature profile (identity for neutral defaults),
    // preserving any joint constraints authored on the incoming definition.
    {
        CharacterSkeleton built(definition_.anatomy.skeletal,
                                definition_.anatomy.proportions.height);
        for (const SkeletonBone& oldBone : definition_.skeleton.bones())
            built.setJointConstraint(oldBone.id, oldBone.joint);
        definition_.skeleton = built;
    }
    library_ = &library;
    regionVisible_.fill(true);
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        if (i < definition_.regionVisible.size())
            regionVisible_[i] = definition_.regionVisible[i];
        GeometryTemplateKey resolved;
        if (!resolveAndAcquire(i, definition_.regionTemplates[i], resolved)) {
            if (error)
                *error = std::string("missing geometry template for region ") +
                         characterRegionId(region);
            shutdown();
            return false;
        }
        boundKeys_[i] = resolved;
        definition_.regionTemplates[i] = resolved;
    }
    pose_ = SkeletonPose{};
    anatomyDeformer_.configure(definition_.skeleton, definition_.anatomy);
    anatomyDeformer_.update(pose_, nullptr, 0.0f, 0.0f, true);
    return true;
}

void CharacterInstance::shutdown() {
    releaseTemplates();
    anatomyDeformer_ = CharacterAnatomyDeformer{};
    library_ = nullptr;
}

void CharacterInstance::retainTemplates() {
    if (!library_) return;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (!boundKeys_[i].valid()) continue;
        GeometryTemplateKey resolved;
        if (library_->resolveKey(boundKeys_[i], resolved) &&
            library_->acquire(resolved)) {
            boundKeys_[i] = resolved;
            acquired_[i] = true;
        }
    }
}

void CharacterInstance::releaseTemplates() {
    if (!library_) return;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (acquired_[i]) {
            library_->release(boundKeys_[i]);
            acquired_[i] = false;
        }
    }
}

bool CharacterInstance::resolveAndAcquire(
    size_t regionIndex, const GeometryTemplateKey& key,
    GeometryTemplateKey& resolved) {
    if (!library_) return false;
    if (!library_->resolveKey(key, resolved)) return false;
    if (!library_->acquire(resolved)) return false;
    acquired_[regionIndex] = true;
    return true;
}

void CharacterInstance::resetPose() {
    pose_ = SkeletonPose{};
}

const GeometryTemplateKey& CharacterInstance::regionTemplate(
    CharacterRegion region) const {
    const size_t index = static_cast<size_t>(region);
    return index < boundKeys_.size() ? boundKeys_[index]
                                     : definition_.regionTemplates[index];
}

bool CharacterInstance::setRegionTemplate(CharacterRegion region,
                                          const GeometryTemplateKey& key) {
    if (!library_) return false;
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return false;
    GeometryTemplateKey resolved;
    if (!library_->resolveKey(key, resolved)) return false;
    if (!library_->acquire(resolved)) return false;
    if (acquired_[index]) library_->release(boundKeys_[index]);
    boundKeys_[index] = resolved;
    definition_.regionTemplates[index] = resolved;
    acquired_[index] = true;
    return true;
}

bool CharacterInstance::setRegionVisible(CharacterRegion region, bool visible) {
    const size_t index = static_cast<size_t>(region);
    if (index >= kCharacterRegionCount) return false;
    regionVisible_[index] = visible;
    definition_.regionVisible[index] = visible;
    return true;
}

bool CharacterInstance::isRegionVisible(CharacterRegion region) const {
    const size_t index = static_cast<size_t>(region);
    return index < regionVisible_.size() ? regionVisible_[index] : false;
}

float CharacterInstance::evaluateSdf(const glm::vec3& worldPoint) const {
    if (!library_) return 1.0e30f;
    const float scale = std::max(definition_.heightScale, 0.5f);
    const glm::vec3 scaledPoint = worldPoint / scale;
    const auto world = definition_.skeleton.evaluateWorld(pose_);
    float best = 1.0e30f;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (!regionVisible_[i]) continue;
        const CharacterGeometryTemplate* geometry =
            library_->find(boundKeys_[i]);
        if (!geometry) continue;
        const CharacterBoneId bone = characterRegionBone(
            static_cast<CharacterRegion>(i));
        const glm::mat4& boneWorld = world[static_cast<size_t>(bone)];
        const glm::mat4 inv = glm::inverse(boneWorld);
        const glm::vec3 local = glm::vec3(inv * glm::vec4(scaledPoint, 1.0f));
        const float d = geometry->evaluateLocal(local) * scale;
        best = std::min(best, d);
    }
    return best;
}

bool CharacterInstance::evaluateNormal(const glm::vec3& worldPoint,
                                       glm::vec3& outNormal) const {
    if (!initialized()) return false;
    const float scale = std::max(definition_.heightScale, 0.5f);
    const float eps = std::max(0.0005f, 0.001f * scale);
    const float f0 = evaluateSdf(worldPoint);
    const float fx = evaluateSdf(worldPoint + glm::vec3(eps, 0.0f, 0.0f));
    const float fy = evaluateSdf(worldPoint + glm::vec3(0.0f, eps, 0.0f));
    const float fz = evaluateSdf(worldPoint + glm::vec3(0.0f, 0.0f, eps));
    glm::vec3 gradient(fx - f0, fy - f0, fz - f0);
    const float len = glm::length(gradient);
    if (!(len > 1.0e-10f)) return false;
    outNormal = gradient / len;
    return true;
}

float CharacterInstance::conservativeStep(float approximateDistance,
                                          float errorBound,
                                          float lipschitzBound) const {
    return CharacterGeometryLibrary::conservativeStep(
        approximateDistance, errorBound, lipschitzBound);
}

bool CharacterInstance::setAnatomyProfile(const CharacterAnatomyProfile& profile,
                                          std::string* error,
                                          uint64_t dirtyRegionMask) {
    if (!profile.validate(error)) return false;
    const bool skeletonChanged =
        !definition_.anatomy.skeletal.sameAs(profile.skeletal) ||
        std::abs(definition_.anatomy.proportions.height -
                 profile.proportions.height) > 1.0e-6f;
    if (skeletonChanged) {
        CharacterSkeleton next(profile.skeletal, profile.proportions.height);
        for (const SkeletonBone& oldBone : definition_.skeleton.bones())
            next.setJointConstraint(oldBone.id, oldBone.joint);
        definition_.skeleton = next;
        anatomyDeformer_.setSkeleton(definition_.skeleton);
        dirtyRegionMask = kAllCharacterRegionsMask;
    }
    definition_.anatomy = profile;
    anatomyDeformer_.setProfile(profile, dirtyRegionMask);
    return true;
}

bool CharacterInstance::setJointConstraint(CharacterBoneId bone,
                                           const JointConstraint& joint) {
    if (!definition_.skeleton.setJointConstraint(bone, joint)) return false;
    anatomyDeformer_.setSkeleton(definition_.skeleton);
    return true;
}

bool CharacterInstance::updateAnatomy(const MuscleActivationState* activation,
                                      float timeSeconds, float breathing,
                                      bool forceAll) {
    if (!initialized()) return false;
    return anatomyDeformer_.update(pose_, activation, timeSeconds, breathing,
                                   forceAll);
}

float CharacterInstance::evaluateAnatomySdf(const glm::vec3& worldPoint,
                                            uint32_t layerMask) const {
    if (!initialized()) return 1.0e30f;
    return anatomyDeformer_.evaluateSdf(worldPoint, layerMask);
}

float CharacterInstance::evaluateAnatomyLayerSdf(
    const glm::vec3& worldPoint, AnatomicalLayer layer) const {
    if (!initialized()) return 1.0e30f;
    return anatomyDeformer_.evaluateLayerSdf(worldPoint, layer);
}

bool CharacterInstance::evaluateAnatomyNormal(const glm::vec3& worldPoint,
                                              glm::vec3& outNormal,
                                              uint32_t layerMask) const {
    if (!initialized()) return false;
    return anatomyDeformer_.evaluateNormal(worldPoint, outNormal, layerMask);
}

float CharacterInstance::conservativeAnatomyStep(float approximateDistance,
                                                 float errorBound,
                                                 float lipschitzBound) const {
    return CharacterAnatomyDeformer::conservativeStep(
        approximateDistance, errorBound, lipschitzBound);
}
