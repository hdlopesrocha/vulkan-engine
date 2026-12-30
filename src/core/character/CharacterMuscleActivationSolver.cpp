#include "src/core/character/CharacterMuscleActivationSolver.hpp"

#include <algorithm>
#include <cmath>
#include <map>

#include <glm/gtc/quaternion.hpp>

#include "src/core/character/MuscleCatalogue.hpp"

namespace {

float clamp01(float v) {
    if (!std::isfinite(v)) return 0.0f;
    return std::clamp(v, 0.0f, 1.0f);
}

bool contains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

std::string baseMuscleId(const std::string& id) {
    std::string base = id;
    if (base.rfind("muscle.", 0) == 0) base = base.substr(7);
    const size_t dot = base.rfind('.');
    if (dot != std::string::npos) base = base.substr(0, dot);
    return base;
}

bool isLeftSide(const std::string& id) {
    return id.size() >= 5 && id.compare(id.size() - 5, 5, ".left") == 0;
}

bool isFacialId(const std::string& base) {
    static const char* kFacialNames[] = {
        "frontalis", "temporalis", "orbicularis_oculi",
        "corrugator_supercilii", "procerus", "nasalis",
        "levator_labii_superioris", "levator_labii_superioris_alaeque_nasi",
        "levator_anguli_oris", "zygomaticus_major", "zygomaticus_minor",
        "risorius", "buccinator", "orbicularis_oris",
        "depressor_anguli_oris", "depressor_labii_inferioris", "mentalis",
        "platysma", "masseter", "occipitalis", "pterygoideus_medialis",
        "pterygoideus_lateralis"};
    for (const char* name : kFacialNames) {
        if (base == name) return true;
    }
    return false;
}

const char* opposingGroup(const char* group) {
    if (!group) return nullptr;
    const std::string g(group);
    if (g == "elbow_flexor") return "elbow_extensor";
    if (g == "elbow_extensor") return "elbow_flexor";
    if (g == "knee_extensor") return "knee_flexor";
    if (g == "knee_flexor") return "knee_extensor";
    if (g == "ankle_plantarflexor") return "ankle_dorsiflexor";
    if (g == "ankle_dorsiflexor") return "ankle_plantarflexor";
    if (g == "wrist_flexor") return "wrist_extensor";
    if (g == "wrist_extensor") return "wrist_flexor";
    if (g == "hip_flexor") return "hip_extensor";
    if (g == "hip_extensor") return "hip_flexor";
    if (g == "shoulder_flexor") return "shoulder_extensor";
    if (g == "shoulder_extensor") return "shoulder_flexor";
    return nullptr;
}

}  // namespace

bool CharacterMuscleActivationSolver::isSpecialActivationMuscle(
    const MuscleDefinition& muscle) {
    if (muscle.id == "muscle.diaphragm") return true;
    if (characterRegionIsFacial(muscle.region) ||
        muscle.region == CharacterRegion::Head) {
        return true;
    }
    return isFacialId(baseMuscleId(muscle.id));
}

const char* CharacterMuscleActivationSolver::antagonistGroupKey(
    const std::string& muscleId) {
    const std::string b = baseMuscleId(muscleId);
    if (contains(b, "biceps_brachii") || contains(b, "brachialis") ||
        contains(b, "brachioradialis")) {
        return "elbow_flexor";
    }
    if (contains(b, "triceps_") || b == "triceps") {
        return "elbow_extensor";
    }
    if (contains(b, "rectus_femoris") || contains(b, "vastus_")) {
        return "knee_extensor";
    }
    if (contains(b, "biceps_femoris") || contains(b, "semitendinosus") ||
        contains(b, "semimembranosus")) {
        return "knee_flexor";
    }
    if (contains(b, "gastrocnemius") || contains(b, "soleus") ||
        contains(b, "plantaris")) {
        return "ankle_plantarflexor";
    }
    if (contains(b, "tibialis_anterior") ||
        contains(b, "extensor_digitorum_longus") ||
        contains(b, "extensor_hallucis_longus")) {
        return "ankle_dorsiflexor";
    }
    if (contains(b, "flexor_carpi") || contains(b, "flexor_digitorum") ||
        contains(b, "flexor_pollicis_longus")) {
        return "wrist_flexor";
    }
    if (contains(b, "extensor_carpi") || contains(b, "extensor_digitorum") ||
        contains(b, "extensor_pollicis_")) {
        return "wrist_extensor";
    }
    if (contains(b, "iliopsoas") || contains(b, "iliacus") ||
        contains(b, "psoas")) {
        return "hip_flexor";
    }
    if (contains(b, "gluteus_maximus")) return "hip_extensor";
    if (contains(b, "deltoid_anterior") || contains(b, "pectoralis_major")) {
        return "shoulder_flexor";
    }
    if (contains(b, "deltoid_posterior") || contains(b, "latissimus_dorsi") ||
        contains(b, "teres_major")) {
        return "shoulder_extensor";
    }
    return "";
}

std::vector<std::string> CharacterMuscleActivationSolver::antagonistsFor(
    const std::string& muscleId,
    const std::vector<MuscleDefinition>& catalogue) {
    std::vector<std::string> out;
    const char* group = antagonistGroupKey(muscleId);
    const char* opposite = opposingGroup(group);
    if (!opposite || !*opposite) return out;
    const bool left = isLeftSide(muscleId);
    const std::string suffix = left ? ".left" : ".right";
    for (const MuscleDefinition& m : catalogue) {
        if (m.id == muscleId) continue;
        if (m.id.find(suffix) == std::string::npos) continue;
        const char* mg = antagonistGroupKey(m.id);
        if (mg && std::string(mg) == opposite) out.push_back(m.id);
    }
    std::sort(out.begin(), out.end());
    return out;
}

float CharacterMuscleActivationSolver::relativeLengthChange(
    const MuscleDefinition& muscle,
    const std::array<glm::mat4, kCharacterBoneCount>& restWorld,
    const std::array<glm::mat4, kCharacterBoneCount>& posedWorld) {
    if (muscle.restPath.size() < 2u) return 0.0f;
    const size_t count = muscle.restPath.size();
    std::vector<glm::vec3> rest(count);
    for (size_t i = 0; i < count; ++i) rest[i] = muscle.restPath[i];
    rest.front() = glm::vec3(
        restWorld[static_cast<size_t>(muscle.originBone)] *
        glm::vec4(muscle.originLocal, 1.0f));
    rest.back() = glm::vec3(
        restWorld[static_cast<size_t>(muscle.insertionBone)] *
        glm::vec4(muscle.insertionLocal, 1.0f));
    float restTotal = 0.0f;
    for (size_t i = 0; i + 1u < count; ++i) {
        restTotal += glm::length(rest[i + 1u] - rest[i]);
    }
    if (restTotal < 1.0e-5f) return 0.0f;
    const glm::mat4 deltaO =
        posedWorld[static_cast<size_t>(muscle.originBone)] *
        glm::inverse(restWorld[static_cast<size_t>(muscle.originBone)]);
    const glm::mat4 deltaI =
        posedWorld[static_cast<size_t>(muscle.insertionBone)] *
        glm::inverse(restWorld[static_cast<size_t>(muscle.insertionBone)]);
    const auto blend = [&](const glm::vec3& p, float t) {
        const glm::vec3 a =
            glm::vec3(deltaO * glm::vec4(p, 1.0f));
        const glm::vec3 b =
            glm::vec3(deltaI * glm::vec4(p, 1.0f));
        return glm::mix(a, b, std::clamp(t, 0.0f, 1.0f));
    };
    float acc = 0.0f;
    std::vector<glm::vec3> posed(count);
    for (size_t i = 0; i < count; ++i) {
        const float t = static_cast<float>(i) /
                        static_cast<float>(count - 1u);
        posed[i] = blend(muscle.restPath[i], t);
    }
    posed.front() = glm::vec3(
        posedWorld[static_cast<size_t>(muscle.originBone)] *
        glm::vec4(muscle.originLocal, 1.0f));
    posed.back() = glm::vec3(
        posedWorld[static_cast<size_t>(muscle.insertionBone)] *
        glm::vec4(muscle.insertionLocal, 1.0f));
    for (size_t i = 0; i + 1u < count; ++i) {
        acc += glm::length(posed[i + 1u] - posed[i]);
    }
    return (acc - restTotal) / std::max(restTotal, 1.0e-5f);
}

CharacterMuscleActivationSolver::Resolution
CharacterMuscleActivationSolver::resolve(
    const CharacterSkeleton& skeleton,
    const CharacterAnatomyProfile& profile,
    const SkeletonPose& pose,
    const MuscleActivationState* explicitOverrides,
    const std::vector<MuscleDefinition>* catalogueOverride) {
    Resolution resolution;
    std::vector<MuscleDefinition> ownedCatalogue;
    if (!catalogueOverride)
        ownedCatalogue = MuscleCatalogue::createDefaultHuman();
    const std::vector<MuscleDefinition>& catalogue =
        catalogueOverride ? *catalogueOverride : ownedCatalogue;
    const auto restWorld = skeleton.restWorld();
    const SkeletonPose clampedPose = [&]() {
        SkeletonPose p = pose;
        skeleton.clampPose(p);
        return p;
    }();
    const auto posedWorld = skeleton.evaluateWorld(clampedPose);
    const float gain = std::clamp(profile.biomechanics.poseActivationGain,
                                  0.0f, 2.0f);
    const float restFloor = clamp01(profile.restingMuscleActivation);

    std::map<std::string, float> base;
    std::map<std::string, bool> explicitFlag;
    for (const MuscleDefinition& muscle : catalogue) {
        if (isSpecialActivationMuscle(muscle)) continue;
        if (explicitOverrides &&
            explicitOverrides->hasActivation(muscle.id)) {
            base[muscle.id] =
                clamp01(explicitOverrides->activation(muscle.id));
            explicitFlag[muscle.id] = true;
            ++resolution.explicitCount;
            continue;
        }
        float change = 0.0f;
        if (!profile.skeletal.isNeutral(profile.proportions.height) &&
            !muscle.restPath.empty()) {
            // Warp the neutral catalogue route into the morphed skeleton rest
            // frame so automatic activation lengths match the geometry.
            MuscleDefinition warped = muscle;
            const float stature = profile.proportions.height;
            for (glm::vec3& rp : warped.restPath)
                rp = profile.skeletal.warpPoint(rp, muscle.region,
                                                muscle.originBone, stature);
            const glm::vec3 restOrigin = profile.skeletal.warpPoint(
                muscle.restPath.front(), muscle.region, muscle.originBone,
                stature);
            const glm::vec3 restInsertion = profile.skeletal.warpPoint(
                muscle.restPath.back(), muscle.region, muscle.insertionBone,
                stature);
            warped.originLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(
                                 muscle.originBone)]) *
                glm::vec4(restOrigin, 1.0f));
            warped.insertionLocal = glm::vec3(
                glm::inverse(restWorld[static_cast<size_t>(
                                 muscle.insertionBone)]) *
                glm::vec4(restInsertion, 1.0f));
            change = relativeLengthChange(warped, restWorld, posedWorld);
        } else {
            change = relativeLengthChange(muscle, restWorld, posedWorld);
        }
        if (std::abs(change) < 5.0e-4f) change = 0.0f;
        const float shortening = clamp01(-change * 2.2f);
        const float stretch = clamp01(change * 1.8f);
        const float resting =
            clamp01(std::max(muscle.restingActivation, restFloor));
        float value = resting +
            (profile.biomechanics.automaticActivationEnabled
                 ? gain * 0.65f * shortening
                 : 0.0f);
        // Passive stretch contributes a small protective co-activation so a
        // stretched muscle is not silent at the end of range.
        if (profile.biomechanics.automaticActivationEnabled) {
            value += gain * 0.06f * stretch;
        }
        base[muscle.id] = clamp01(value);
        explicitFlag[muscle.id] = false;
        ++resolution.automaticCount;
    }

    // Antagonist coupling: each side is evaluated against the pre-coupling
    // base activation snapshot, avoiding order-dependent amplification.
    const float coContraction =
        std::clamp(profile.biomechanics.antagonistCoContraction, 0.0f, 0.75f);
    std::map<std::string, float> coupled = base;
    if (coContraction > 1.0e-5f) {
        for (const auto& [id, value] : base) {
            const float resting = clamp01([&]() {
                for (const MuscleDefinition& m : catalogue)
                    if (m.id == id) return m.restingActivation;
                return restFloor;
            }());
            const float effort = std::max(0.0f, value - resting);
            if (effort <= 1.0e-4f) continue;
            for (const std::string& antagonist :
                 antagonistsFor(id, catalogue)) {
                if (explicitFlag[antagonist]) continue;
                const auto it = base.find(antagonist);
                if (it == base.end()) continue;
                const float target = clamp01(
                    it->second + coContraction * (effort + resting * 0.25f));
                if (target > coupled[antagonist] + 1.0e-7f) {
                    coupled[antagonist] = target;
                    ++resolution.antagonistContributions;
                }
            }
        }
    }
    for (const auto& [id, value] : coupled) {
        resolution.effective.setActivation(id, clamp01(value));
    }
    return resolution;
}
