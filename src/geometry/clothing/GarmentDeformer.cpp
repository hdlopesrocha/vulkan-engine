#include "src/geometry/clothing/GarmentDeformer.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/clothing/GarmentBoneBinding.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float len = glm::length(v);
    if (!(len > 1.0e-8f) || !std::isfinite(len)) return fallback;
    return v / len;
}

float matrixDifference(const glm::mat4& a, const glm::mat4& b) {
    float diff = 0.0f;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            diff = std::max(diff, std::abs(a[c][r] - b[c][r]));
    return diff;
}

glm::vec3 transformPoint(const glm::mat4& m, const glm::vec3& p) {
    const glm::vec4 r = m * glm::vec4(p, 1.0f);
    return glm::vec3(r) / (std::abs(r.w) > 1.0e-8f ? r.w : 1.0f);
}

float volumeCompensation(const glm::mat3& linear) {
    const float det = std::abs(glm::determinant(linear));
    if (!std::isfinite(det)) return 1.0f;
    // Rotation blends around a bent joint shrink the blended linear matrix
    // (determinant < 1); compensate with a bounded isotropic section scale so
    // elbows/knees/shoulders do not collapse.
    const float boost = std::pow(std::max(det, 0.05f), -1.0f / 3.0f);
    return std::clamp(boost, 0.85f, 1.40f);
}

glm::quat blendedRotation(const glm::mat3& linear, const glm::quat& rest) {
    glm::vec3 x = linear * (rest * glm::vec3(1.0f, 0.0f, 0.0f));
    glm::vec3 y = linear * (rest * glm::vec3(0.0f, 1.0f, 0.0f));
    glm::vec3 z = linear * (rest * glm::vec3(0.0f, 0.0f, 1.0f));
    if (glm::length(x) < 1.0e-6f || glm::length(y) < 1.0e-6f ||
        glm::length(z) < 1.0e-6f)
        return rest;
    x = glm::normalize(x);
    y = y - x * glm::dot(x, y);
    if (glm::length(y) < 1.0e-6f) return rest;
    y = glm::normalize(y);
    z = glm::normalize(glm::cross(x, y));
    const glm::mat3 rotated(x, y, z);
    const glm::quat q = glm::quat_cast(rotated);
    const float len = glm::length(q);
    return len > 1.0e-8f ? q / len : rest;
}

glm::vec3 bodyGradient(const CharacterSdfModel& body,
                       const glm::vec3& point) {
    const float eps = 0.0015f;
    const glm::vec3 k1(1.0f, -1.0f, -1.0f);
    const glm::vec3 k2(-1.0f, -1.0f, 1.0f);
    const glm::vec3 k3(-1.0f, 1.0f, -1.0f);
    const glm::vec3 k4(1.0f, 1.0f, 1.0f);
    const glm::vec3 g = k1 * body.evaluate(point + k1 * eps) +
                        k2 * body.evaluate(point + k2 * eps) +
                        k3 * body.evaluate(point + k3 * eps) +
                        k4 * body.evaluate(point + k4 * eps);
    return safeNormalize(g, glm::vec3(0.0f, 1.0f, 0.0f));
}

void recomputeSweepAggregate(CharacterPrimitive& p) {
    if (p.sweep.empty()) return;
    glm::vec3 centroid(0.0f);
    for (const CharacterSweepSample& s : p.sweep) centroid += s.position;
    centroid /= static_cast<float>(p.sweep.size());
    for (CharacterSweepSample& s : p.sweep) s.position -= centroid;
    p.center += p.rotation * centroid;
    float meanW = 0.0f, meanH = 0.0f, path = 0.0f;
    for (size_t i = 0; i < p.sweep.size(); ++i) {
        meanW += p.sweep[i].radii.x;
        meanH += p.sweep[i].radii.y;
        if (i > 0) path += glm::length(p.sweep[i].position -
                                       p.sweep[i - 1].position);
    }
    meanW /= static_cast<float>(p.sweep.size());
    meanH /= static_cast<float>(p.sweep.size());
    p.radii = glm::vec3(meanW, meanH, std::max(path * 0.5f, 0.01f));
}

}  // namespace

bool GarmentDeformer::validateAttachments(
    const GarmentGeometryTemplate& restTemplate,
    const CharacterSkeleton& skeleton, std::string* error) {
    if (!restTemplate.valid()) {
        if (error) *error = "deformer requires a valid garment template";
        return false;
    }
    if (!skeleton.bones().empty() && skeleton.boneCount() == 0u) {
        if (error) *error = "skeleton has no bones";
        return false;
    }
    const uint32_t groups = restTemplate.componentCount();
    if (groups == 0u || restTemplate.componentIds.size() < groups ||
        restTemplate.componentBindings.size() < groups) {
        if (error) *error = "garment component binding metadata is incomplete";
        return false;
    }
    for (uint32_t group = 1u; group <= groups; ++group) {
        const auto* bindings = restTemplate.bindingsForGroup(group);
        if (!bindings || bindings->empty()) {
            if (error)
                *error = "garment component '" +
                         restTemplate.componentIdForGroup(group) +
                         "' has no skeleton attachment binding";
            return false;
        }
        float total = 0.0f;
        for (const GarmentBoneBinding& binding : *bindings) {
            CharacterBoneId bone;
            if (!binding.resolve(bone)) {
                if (error)
                    *error = "component '" +
                             restTemplate.componentIdForGroup(group) +
                             "' references unknown bone '" + binding.boneKey +
                             "'";
                return false;
            }
            if (skeleton.bone(bone) == nullptr ||
                static_cast<size_t>(bone) >= kCharacterBoneCount) {
                if (error)
                    *error = "component '" +
                             restTemplate.componentIdForGroup(group) +
                             "' bone '" + binding.boneKey +
                             "' is missing from the skeleton";
                return false;
            }
            if (!(binding.weight > 0.0f) || !std::isfinite(binding.weight)) {
                if (error)
                    *error = "component '" +
                             restTemplate.componentIdForGroup(group) +
                             "' has non-positive bone weight";
                return false;
            }
            total += binding.weight;
        }
        if (!(total > 1.0e-6f)) {
            if (error)
                *error = "component '" +
                         restTemplate.componentIdForGroup(group) +
                         "' has zero total bone weight";
            return false;
        }
    }
    for (const CharacterPrimitive& p : restTemplate.primitives) {
        if (p.surfaceGroup == 0u || p.surfaceGroup > groups) {
            if (error) *error = "garment primitive has invalid component group";
            return false;
        }
    }
    return true;
}

bool GarmentDeformer::configure(const GarmentGeometryTemplate& restTemplate,
                                const CharacterSkeleton& skeleton,
                                std::string* error) {
    configured_ = false;
    if (!validateAttachments(restTemplate, skeleton, error)) return false;
    restTemplate_ = restTemplate;
    skeleton_ = skeleton;
    restWorld_ = skeleton_.evaluateWorld(SkeletonPose{});
    for (size_t i = 0; i < kCharacterBoneCount; ++i) {
        inverseRestWorld_[i] = glm::inverse(restWorld_[i]);
        restBonePositions_[i] = glm::vec3(restWorld_[i][3]);
        previousPosedWorld_[i] = glm::mat4(1.0f);
    }
    const uint32_t groups = restTemplate_.componentCount();
    componentBindings_.assign(groups, {});
    primitiveIndicesByGroup_.assign(groups, {});
    boneToGroups_.clear();
    for (uint32_t group = 1u; group <= groups; ++group) {
        const auto* bindings = restTemplate_.bindingsForGroup(group);
        if (!bindings) continue;
        float total = 0.0f;
        for (const GarmentBoneBinding& binding : *bindings) total += binding.weight;
        for (const GarmentBoneBinding& binding : *bindings) {
            CharacterBoneId bone;
            if (!binding.resolve(bone)) continue;
            BindingEntry entry;
            entry.boneIndex = static_cast<int>(bone);
            entry.weight = total > 1.0e-8f ? binding.weight / total : 0.0f;
            componentBindings_[group - 1u].push_back(entry);
            boneToGroups_[entry.boneIndex].insert(static_cast<int>(group - 1u));
        }
    }
    for (size_t i = 0; i < restTemplate_.primitives.size(); ++i) {
        const uint32_t group = restTemplate_.primitives[i].surfaceGroup;
        if (group == 0u || group > groups) {
            if (error) *error = "primitive group out of range";
            return false;
        }
        primitiveIndicesByGroup_[group - 1u].push_back(i);
    }
    cachedPrimitives_ = restTemplate_.primitives;
    dirtyGroups_.clear();
    havePoseCache_ = false;
    stats_ = GarmentDeformationStats{};
    stats_.valid = true;
    configured_ = true;
    return true;
}

void GarmentDeformer::resetPoseCache() {
    havePoseCache_ = false;
    if (!configured_) return;
    cachedPrimitives_ = restTemplate_.primitives;
    dirtyGroups_.clear();
    for (uint32_t g = 0; g < componentBindings_.size(); ++g)
        dirtyGroups_.insert(static_cast<int>(g));
    deformed_ = restTemplate_;
}

bool GarmentDeformer::update(
    const SkeletonPose& pose, GarmentGeometryTemplate& outTemplate,
    const CharacterSdfModel* posedBody, float clearanceMargin,
    std::string* error) {
    if (!configured_) {
        if (error) *error = "garment deformer is not configured";
        return false;
    }
    const auto posedWorld = skeleton_.evaluateWorld(pose);
    return applyPose(posedWorld, posedBody, clearanceMargin, outTemplate,
                     error);
}

bool GarmentDeformer::updateFromBoneTransforms(
    const std::array<glm::mat4, kCharacterBoneCount>& posedBoneWorld,
    GarmentGeometryTemplate& outTemplate, const CharacterSdfModel* posedBody,
    float clearanceMargin, std::string* error) {
    if (!configured_) {
        if (error) *error = "garment deformer is not configured";
        return false;
    }
    return applyPose(posedBoneWorld, posedBody, clearanceMargin, outTemplate,
                     error);
}

bool GarmentDeformer::applyPose(
    const std::array<glm::mat4, kCharacterBoneCount>& posedWorld,
    const CharacterSdfModel* posedBody, float clearanceMargin,
    GarmentGeometryTemplate& outTemplate, std::string* error) {
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    std::set<int> changedGroups;
    if (!havePoseCache_) {
        for (uint32_t g = 0; g < componentBindings_.size(); ++g)
            changedGroups.insert(static_cast<int>(g));
    } else {
        for (size_t b = 0; b < kCharacterBoneCount; ++b) {
            if (matrixDifference(posedWorld[b], previousPosedWorld_[b]) >
                1.0e-5f) {
                const auto it = boneToGroups_.find(static_cast<int>(b));
                if (it != boneToGroups_.end())
                    changedGroups.insert(it->second.begin(), it->second.end());
            }
        }
    }
    for (int g : dirtyGroups_) changedGroups.insert(g);
    if (changedGroups.empty() && deformed_.valid() && posedBody == nullptr) {
        ++stats_.updateCount;
        ++stats_.skippedUnchangedUpdates;
        stats_.changedComponentCount = 0;
        stats_.deformedPrimitiveCount = 0;
        stats_.correctedSampleCount = 0;
        stats_.lastUpdateMs = 0.0f;
        outTemplate = deformed_;
        return true;
    }
    if (changedGroups.empty() && deformed_.valid() && posedBody != nullptr) {
        // Pose unchanged but caller requested body clearance validation;
        // avoid re-deforming all primitives, only run local corrections on a
        // copy of the cached deformed geometry.
        GarmentGeometryTemplate corrected = deformed_;
        uint32_t correctedSamples = 0;
        if (!applyLocalClearanceCorrections(corrected, *posedBody,
                                            clearanceMargin,
                                            &correctedSamples, error))
            return false;
        deformed_ = std::move(corrected);
        outTemplate = deformed_;
        ++stats_.updateCount;
        ++stats_.skippedUnchangedUpdates;
        stats_.changedComponentCount = 0;
        stats_.deformedPrimitiveCount = 0;
        stats_.correctedSampleCount = correctedSamples;
        stats_.lastUpdateMs = 0.0f;
        return true;
    }

    std::array<glm::mat4, kCharacterBoneCount> delta{};
    for (size_t b = 0; b < kCharacterBoneCount; ++b)
        delta[b] = posedWorld[b] * inverseRestWorld_[b];

    uint32_t deformedPrimitives = 0;
    auto skinPoint = [&](const glm::vec3& point, int groupIndex,
                         glm::mat3* outLinear, glm::vec3* outPoint,
                         glm::vec3* outTranslation) {
        const auto& bindings = componentBindings_[groupIndex];
        float totalWeight = 0.0f;
        glm::vec3 result(0.0f);
        glm::mat3 linear(0.0f);
        glm::vec3 translationSum(0.0f);
        float bestWeight = -1.0f;
        int bestBone = -1;
        for (const BindingEntry& entry : bindings) {
            if (entry.boneIndex < 0 ||
                entry.boneIndex >= static_cast<int>(kCharacterBoneCount))
                continue;
            const glm::vec3 restPos =
                restBonePositions_[static_cast<size_t>(entry.boneIndex)];
            const float d = glm::length(point - restPos);
            const float sigma = 0.16f;
            float w = entry.weight * std::exp(-(d * d) / (2.0f * sigma * sigma));
            if (w > bestWeight) {
                bestWeight = w;
                bestBone = entry.boneIndex;
            }
            if (w < 1.0e-7f) continue;
            const glm::mat4& m = delta[static_cast<size_t>(entry.boneIndex)];
            result += w * transformPoint(m, point);
            linear += w * glm::mat3(m);
            translationSum += w * glm::vec3(m[3]);
            totalWeight += w;
        }
        if (totalWeight <= 1.0e-8f && bestBone >= 0) {
            const glm::mat4& m = delta[static_cast<size_t>(bestBone)];
            if (outPoint) *outPoint = transformPoint(m, point);
            if (outLinear) *outLinear = glm::mat3(m);
            if (outTranslation) *outTranslation = glm::vec3(m[3]);
            return;
        }
        if (outPoint)
            *outPoint = totalWeight > 1.0e-8f ? result / totalWeight : point;
        if (outLinear)
            *outLinear = totalWeight > 1.0e-8f ? linear / totalWeight
                                               : glm::mat3(1.0f);
        if (outTranslation)
            *outTranslation = totalWeight > 1.0e-8f
                                  ? translationSum / totalWeight
                                  : glm::vec3(0.0f);
    };

    for (int groupIndex : changedGroups) {
        if (groupIndex < 0 ||
            static_cast<size_t>(groupIndex) >=
                primitiveIndicesByGroup_.size())
            continue;
        for (size_t primitiveIndex : primitiveIndicesByGroup_[groupIndex]) {
            const CharacterPrimitive& rest = restTemplate_.primitives[primitiveIndex];
            CharacterPrimitive posed = rest;
            if (rest.kind == CharacterPrimitiveKind::SweptTube &&
                !rest.sweep.empty()) {
                std::vector<glm::vec3> posedPoints(rest.sweep.size());
                for (size_t s = 0; s < rest.sweep.size(); ++s) {
                    const glm::vec3 restWorldPoint =
                        rest.center +
                        rest.rotation * rest.sweep[s].position;
                    glm::vec3 newPoint;
                    glm::mat3 linear;
                    skinPoint(restWorldPoint, groupIndex, &linear, &newPoint,
                              nullptr);
                    posedPoints[s] = newPoint;
                    const float boost = volumeCompensation(linear);
                    const glm::vec3 posedNormal =
                        safeNormalize(linear * (rest.rotation * rest.sweep[s].normal),
                                      rest.sweep[s].normal);
                    posed.sweep[s].radii =
                        glm::max(rest.sweep[s].radii * boost, glm::vec2(0.0015f));
                    posed.sweep[s].normal = posedNormal;
                }
                glm::vec3 centroid(0.0f);
                for (const glm::vec3& p : posedPoints) centroid += p;
                centroid /= static_cast<float>(posedPoints.size());
                posed.center = centroid;
                posed.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                for (size_t s = 0; s < posedPoints.size(); ++s) {
                    posed.sweep[s].position = posedPoints[s] - centroid;
                }
                recomputeSweepAggregate(posed);
                // recomputeSweepAggregate shifts center by residual centroid;
                // sweep points are already relative to centroid with zero mean.
            } else {
                glm::vec3 newCenter;
                glm::mat3 linear;
                skinPoint(rest.center, groupIndex, &linear, &newCenter,
                          nullptr);
                posed.center = newCenter;
                const float boost = volumeCompensation(linear);
                posed.rotation =
                    blendedRotation(linear, rest.rotation);
                const glm::vec3 scaled = rest.radii * boost;
                posed.radii = glm::max(scaled, glm::vec3(0.0015f));
                if (rest.kind == CharacterPrimitiveKind::Sphere) {
                    posed.radii.y = posed.radii.x;
                    posed.radii.z = posed.radii.x;
                }
            }
            cachedPrimitives_[primitiveIndex] = std::move(posed);
            ++deformedPrimitives;
        }
    }

    GarmentGeometryTemplate next = restTemplate_;
    next.primitives = cachedPrimitives_;
    next.buildModel();
    if (!next.valid()) {
        if (error) *error = "deformed garment template is invalid";
        return false;
    }
    uint32_t correctedSamples = 0;
    if (posedBody) {
        if (!applyLocalClearanceCorrections(next, *posedBody,
                                            clearanceMargin,
                                            &correctedSamples, error))
            return false;
        // Cache corrected results back into primitive cache so subsequent
        // partial pose updates start from the corrected baseline for those
        // groups; the immutable rest template remains untouched.
        for (size_t i = 0; i < cachedPrimitives_.size(); ++i)
            cachedPrimitives_[i] = next.primitives[i];
    }
    deformed_ = std::move(next);
    for (size_t b = 0; b < kCharacterBoneCount; ++b)
        previousPosedWorld_[b] = posedWorld[b];
    havePoseCache_ = true;
    dirtyGroups_.clear();
    ++stats_.updateCount;
    stats_.valid = true;
    stats_.changedComponentCount =
        static_cast<uint32_t>(changedGroups.size());
    stats_.deformedPrimitiveCount = deformedPrimitives;
    stats_.correctedSampleCount = correctedSamples;
    const float ms = std::chrono::duration<float, std::milli>(
                         Clock::now() - start).count();
    stats_.lastUpdateMs = ms;
    stats_.accumulatedUpdateMs += ms;
    outTemplate = deformed_;
    return true;
}

bool GarmentDeformer::applyLocalClearanceCorrections(
    GarmentGeometryTemplate& garment, const CharacterSdfModel& posedBody,
    float margin, uint32_t* correctedSamples, std::string* error) {
    if (!garment.valid() || !posedBody.valid()) {
        if (error) *error = "clearance correction needs valid garment and body";
        return false;
    }
    const float safeMargin = std::max(0.0f, std::isfinite(margin) ? margin : 0.0f);
    uint32_t corrected = 0u;
    // Accumulate per-group average displacement to shift companion cut
    // primitives coherently while outer sweeps receive local station motion.
    std::map<uint32_t, glm::vec3> groupDisplacementSum;
    std::map<uint32_t, uint32_t> groupDisplacementCount;
    const size_t primitiveCount = garment.primitives.size();
    if (primitiveCount == 0u) return true;
    for (size_t pi = 0; pi < primitiveCount; ++pi) {
        CharacterPrimitive& p = garment.primitives[pi];
        if (p.subtractive ||
            p.kind != CharacterPrimitiveKind::SweptTube || p.sweep.empty())
            continue;
        std::vector<glm::vec3> worldPoints(p.sweep.size());
        for (size_t s = 0; s < p.sweep.size(); ++s)
            worldPoints[s] = p.center + p.rotation * p.sweep[s].position;
        for (size_t s = 0; s < p.sweep.size(); ++s) {
            const glm::vec3 p0 = worldPoints[s];
            const glm::vec3 prev =
                s == 0 ? p0 : worldPoints[s - 1];
            const glm::vec3 next =
                s + 1 < worldPoints.size() ? worldPoints[s + 1] : p0;
            const glm::vec3 tangent =
                safeNormalize(next - prev, glm::vec3(0.0f, 1.0f, 0.0f));
            glm::vec3 up = p.rotation * p.sweep[s].normal;
            up = up - tangent * glm::dot(up, tangent);
            up = safeNormalize(up, glm::vec3(0.0f, 0.0f, 1.0f));
            const glm::vec3 side = safeNormalize(glm::cross(tangent, up),
                                                 glm::vec3(1.0f, 0.0f, 0.0f));
            glm::vec3 totalPush(0.0f);
            int penetrationDirections = 0;
            for (int dir = 0; dir < 6; ++dir) {
                const float angle = 2.0f * kPi *
                                    static_cast<float>(dir) / 6.0f;
                const glm::vec3 radial =
                    side * (std::cos(angle) * p.sweep[s].radii.x) +
                    up * (std::sin(angle) * p.sweep[s].radii.y);
                const glm::vec3 shellPoint = p0 + radial;
                const float bodyDistance = posedBody.evaluate(shellPoint);
                if (bodyDistance >= safeMargin) continue;
                const float penetration = safeMargin - bodyDistance;
                const glm::vec3 normal = bodyGradient(posedBody, shellPoint);
                totalPush += normal * penetration;
                ++penetrationDirections;
            }
            if (penetrationDirections == 0) continue;
            glm::vec3 push = totalPush / static_cast<float>(penetrationDirections);
            const float pushLen = glm::length(push);
            const float maxPush = 0.05f;
            if (pushLen > maxPush) push *= maxPush / std::max(pushLen, 1.0e-6f);
            if (pushLen > 1.0e-5f) {
                worldPoints[s] += push;
                ++corrected;
                groupDisplacementSum[p.surfaceGroup] += push;
                ++groupDisplacementCount[p.surfaceGroup];
            }
        }
        // Rebuild primitive samples around the displaced world stations.
        glm::vec3 centroid(0.0f);
        for (const glm::vec3& q : worldPoints) centroid += q;
        centroid /= static_cast<float>(worldPoints.size());
        p.center = centroid;
        p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        for (size_t s = 0; s < p.sweep.size(); ++s)
            p.sweep[s].position = worldPoints[s] - centroid;
        recomputeSweepAggregate(p);
    }
    // Shift companion subtractive primitives by the group's average local
    // correction so hollow-shell cavities stay aligned with displaced shells.
    for (CharacterPrimitive& p : garment.primitives) {
        if (!p.subtractive) continue;
        const auto it = groupDisplacementSum.find(p.surfaceGroup);
        const auto countIt = groupDisplacementCount.find(p.surfaceGroup);
        if (it == groupDisplacementSum.end() || countIt == groupDisplacementCount.end() ||
            countIt->second == 0u)
            continue;
        p.center += it->second / static_cast<float>(countIt->second);
    }
    if (corrected > 0u) {
        garment.buildModel();
        if (!garment.valid()) {
            if (error) *error = "corrected garment template became invalid";
            return false;
        }
    }
    if (correctedSamples) *correctedSamples = corrected;
    return true;
}
