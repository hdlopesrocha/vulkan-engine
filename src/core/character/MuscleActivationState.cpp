#include "src/core/character/MuscleActivationState.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

void MuscleActivationState::setActivation(const std::string& muscleId,
                                          float activation) {
    if (muscleId.empty()) return;
    if (!std::isfinite(activation)) activation = 0.0f;
    values_[muscleId] = std::clamp(activation, 0.0f, 1.0f);
}

bool MuscleActivationState::hasActivation(const std::string& muscleId) const {
    return values_.find(muscleId) != values_.end();
}

float MuscleActivationState::activation(const std::string& muscleId) const {
    const auto it = values_.find(muscleId);
    return it != values_.end() ? it->second : 0.0f;
}

void MuscleActivationState::clear() { values_.clear(); }

void MuscleActivationState::sanitize() {
    for (auto& [key, value] : values_) {
        (void)key;
        if (!std::isfinite(value)) value = 0.0f;
        value = std::clamp(value, 0.0f, 1.0f);
    }
}

size_t MuscleActivationState::muscleIdsForChannelAlias(
    const std::string& alias, std::string* outIds, size_t maxIds) {
    struct AliasMap {
        const char* alias;
        const char* ids[5];
    };
    static const AliasMap kAliases[] = {
        {"BicepsLeft", {"muscle.biceps_brachii.left", nullptr}},
        {"BicepsRight", {"muscle.biceps_brachii.right", nullptr}},
        {"TricepsLeft", {"muscle.triceps_long_head.left",
                         "muscle.triceps_lateral_head.left",
                         "muscle.triceps_medial_head.left", nullptr}},
        {"TricepsRight", {"muscle.triceps_long_head.right",
                          "muscle.triceps_lateral_head.right",
                          "muscle.triceps_medial_head.right", nullptr}},
        {"DeltoidLeft", {"muscle.deltoid_anterior.left",
                         "muscle.deltoid_lateral.left",
                         "muscle.deltoid_posterior.left", nullptr}},
        {"DeltoidRight", {"muscle.deltoid_anterior.right",
                          "muscle.deltoid_lateral.right",
                          "muscle.deltoid_posterior.right", nullptr}},
        {"QuadricepsLeft", {"muscle.rectus_femoris.left",
                            "muscle.vastus_lateralis.left",
                            "muscle.vastus_medialis.left",
                            "muscle.vastus_intermedius.left", nullptr}},
        {"QuadricepsRight", {"muscle.rectus_femoris.right",
                             "muscle.vastus_lateralis.right",
                             "muscle.vastus_medialis.right",
                             "muscle.vastus_intermedius.right", nullptr}},
        {"HamstringsLeft", {"muscle.biceps_femoris.left",
                            "muscle.semitendinosus.left",
                            "muscle.semimembranosus.left", nullptr}},
        {"HamstringsRight", {"muscle.biceps_femoris.right",
                             "muscle.semitendinosus.right",
                             "muscle.semimembranosus.right", nullptr}},
        {"GastrocnemiusLeft", {"muscle.gastrocnemius_medialis.left",
                               "muscle.gastrocnemius_lateralis.left", nullptr}},
        {"GastrocnemiusRight", {"muscle.gastrocnemius_medialis.right",
                                "muscle.gastrocnemius_lateralis.right",
                                nullptr}},
        {"SoleusLeft", {"muscle.soleus.left", nullptr}},
        {"SoleusRight", {"muscle.soleus.right", nullptr}},
        {"GluteusLeft", {"muscle.gluteus_maximus.left",
                         "muscle.gluteus_medius.left", nullptr}},
        {"GluteusRight", {"muscle.gluteus_maximus.right",
                          "muscle.gluteus_medius.right", nullptr}},
        {"RectusAbdominis", {"muscle.rectus_abdominis.left",
                             "muscle.rectus_abdominis.right", nullptr}},
        {"ErectorSpinae", {"muscle.erector_spinae.left",
                           "muscle.erector_spinae.right", nullptr}},
        {"Trapezius", {"muscle.trapezius.left",
                       "muscle.trapezius.right", nullptr}},
        {"LatissimusDorsi", {"muscle.latissimus_dorsi.left",
                             "muscle.latissimus_dorsi.right", nullptr}},
        {"PectoralisMajor", {"muscle.pectoralis_major.left",
                             "muscle.pectoralis_major.right", nullptr}},
        {"Diaphragm", {"muscle.diaphragm", nullptr}},
        {"ThenarLeft", {"muscle.abductor_pollicis_brevis.left",
                        "muscle.flexor_pollicis_brevis.left",
                        "muscle.opponens_pollicis.left", nullptr}},
        {"ThenarRight", {"muscle.abductor_pollicis_brevis.right",
                         "muscle.flexor_pollicis_brevis.right",
                         "muscle.opponens_pollicis.right", nullptr}},
        {"FacialFrontalis", {"muscle.frontalis.left",
                             "muscle.frontalis.right", nullptr}},
        {"FacialOrbicularisOculi", {"muscle.orbicularis_oculi.left",
                                    "muscle.orbicularis_oculi.right", nullptr}},
        {"FacialZygomaticus", {"muscle.zygomaticus_major.left",
                               "muscle.zygomaticus_major.right", nullptr}},
        {"FacialMasseter", {"muscle.masseter.left",
                            "muscle.masseter.right", nullptr}},
        {"FacialOrbicularisOris", {"muscle.orbicularis_oris.left",
                                   "muscle.orbicularis_oris.right", nullptr}},
    };
    if (!outIds || maxIds == 0) return 0;
    for (const AliasMap& entry : kAliases) {
        if (alias == entry.alias) {
            size_t count = 0;
            for (const char* id : entry.ids) {
                if (!id || count >= maxIds) break;
                outIds[count++] = id;
            }
            return count;
        }
    }
    // Direct stable muscle id is also accepted.
    if (alias.rfind("muscle.", 0) == 0) {
        outIds[0] = alias;
        return 1;
    }
    return 0;
}
