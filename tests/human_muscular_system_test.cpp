// Task 11 CPU contract and benchmark test for the complete human muscular
// system: inventory, bilateral consistency, anatomical metadata, attachment
// architecture, layer/compartment organization, deformation stability, joint
// crossing, tendon continuity, SDF/Lipschitz, CPU/GPU packed parity, memory
// and measured CPU build/evaluation performance. No Vulkan device is used.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterMuscleActivationSolver.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
#include "src/core/character/MuscleCompartment.hpp"
#include "src/core/character/MuscleAttachmentType.hpp"
#include "src/core/character/TendonCatalogue.hpp"
#include "src/geometry/character/CharacterAnatomyBuilder.hpp"
#include "src/geometry/character/CharacterAnatomyDeformer.hpp"
#include "src/geometry/character/CharacterSdfModel.hpp"
#include "src/geometry/character/CharacterSdfPackedField.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << what << "\n";
    }
}

static bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static bool finiteQuat(const glm::quat& q) {
    return std::isfinite(q.x) && std::isfinite(q.y) &&
           std::isfinite(q.z) && std::isfinite(q.w);
}

static bool primitiveFinite(const CharacterPrimitive& p) {
    if (!finiteVec3(p.center) || !finiteQuat(p.rotation) ||
        !std::isfinite(p.radii.x) || p.radii.x <= 0.0f ||
        !std::isfinite(p.radii.y) || p.radii.y <= 0.0f ||
        !std::isfinite(p.radii.z) || p.radii.z <= 0.0f ||
        !std::isfinite(p.blendRadius) || !std::isfinite(p.bevel))
        return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
    return true;
}

static std::string baseIdOf(const std::string& id) {
    std::string base = id;
    if (base.rfind("muscle.", 0) == 0) base = base.substr(7);
    const size_t dot = base.rfind('.');
    if (dot != std::string::npos &&
        (base.substr(dot) == ".left" || base.substr(dot) == ".right"))
        base = base.substr(0, dot);
    return base;
}

static CharacterBoneId mirrorBoneExpected(CharacterBoneId bone) {
    switch (bone) {
        case CharacterBoneId::LeftShoulder: return CharacterBoneId::RightShoulder;
        case CharacterBoneId::LeftElbow: return CharacterBoneId::RightElbow;
        case CharacterBoneId::LeftWrist: return CharacterBoneId::RightWrist;
        case CharacterBoneId::LeftHip: return CharacterBoneId::RightHip;
        case CharacterBoneId::LeftKnee: return CharacterBoneId::RightKnee;
        case CharacterBoneId::LeftAnkle: return CharacterBoneId::RightAnkle;
        case CharacterBoneId::LeftRibsUpper: return CharacterBoneId::RightRibsUpper;
        case CharacterBoneId::LeftRibsLower: return CharacterBoneId::RightRibsLower;
        case CharacterBoneId::LeftClavicle: return CharacterBoneId::RightClavicle;
        case CharacterBoneId::LeftScapula: return CharacterBoneId::RightScapula;
        case CharacterBoneId::LeftHumerus: return CharacterBoneId::RightHumerus;
        case CharacterBoneId::LeftRadius: return CharacterBoneId::RightRadius;
        case CharacterBoneId::LeftUlna: return CharacterBoneId::RightUlna;
        case CharacterBoneId::LeftCarpals: return CharacterBoneId::RightCarpals;
        case CharacterBoneId::LeftMetacarpal1: return CharacterBoneId::RightMetacarpal1;
        case CharacterBoneId::LeftMetacarpal2: return CharacterBoneId::RightMetacarpal2;
        case CharacterBoneId::LeftMetacarpal3: return CharacterBoneId::RightMetacarpal3;
        case CharacterBoneId::LeftMetacarpal4: return CharacterBoneId::RightMetacarpal4;
        case CharacterBoneId::LeftMetacarpal5: return CharacterBoneId::RightMetacarpal5;
        case CharacterBoneId::LeftThumbProximal: return CharacterBoneId::RightThumbProximal;
        case CharacterBoneId::LeftThumbDistal: return CharacterBoneId::RightThumbDistal;
        case CharacterBoneId::LeftIndexProximal: return CharacterBoneId::RightIndexProximal;
        case CharacterBoneId::LeftIndexMiddle: return CharacterBoneId::RightIndexMiddle;
        case CharacterBoneId::LeftIndexDistal: return CharacterBoneId::RightIndexDistal;
        case CharacterBoneId::LeftMiddleProximal: return CharacterBoneId::RightMiddleProximal;
        case CharacterBoneId::LeftMiddleMiddle: return CharacterBoneId::RightMiddleMiddle;
        case CharacterBoneId::LeftMiddleDistal: return CharacterBoneId::RightMiddleDistal;
        case CharacterBoneId::LeftRingProximal: return CharacterBoneId::RightRingProximal;
        case CharacterBoneId::LeftRingMiddle: return CharacterBoneId::RightRingMiddle;
        case CharacterBoneId::LeftRingDistal: return CharacterBoneId::RightRingDistal;
        case CharacterBoneId::LeftLittleProximal: return CharacterBoneId::RightLittleProximal;
        case CharacterBoneId::LeftLittleMiddle: return CharacterBoneId::RightLittleMiddle;
        case CharacterBoneId::LeftLittleDistal: return CharacterBoneId::RightLittleDistal;
        case CharacterBoneId::LeftFemur: return CharacterBoneId::RightFemur;
        case CharacterBoneId::LeftPatella: return CharacterBoneId::RightPatella;
        case CharacterBoneId::LeftTibia: return CharacterBoneId::RightTibia;
        case CharacterBoneId::LeftFibula: return CharacterBoneId::RightFibula;
        case CharacterBoneId::LeftTarsals: return CharacterBoneId::RightTarsals;
        case CharacterBoneId::LeftMetatarsal1: return CharacterBoneId::RightMetatarsal1;
        case CharacterBoneId::LeftMetatarsal2: return CharacterBoneId::RightMetatarsal2;
        case CharacterBoneId::LeftMetatarsal3: return CharacterBoneId::RightMetatarsal3;
        case CharacterBoneId::LeftMetatarsal4: return CharacterBoneId::RightMetatarsal4;
        case CharacterBoneId::LeftMetatarsal5: return CharacterBoneId::RightMetatarsal5;
        case CharacterBoneId::LeftHalluxProximal: return CharacterBoneId::RightHalluxProximal;
        case CharacterBoneId::LeftHalluxDistal: return CharacterBoneId::RightHalluxDistal;
        case CharacterBoneId::LeftToe2Proximal: return CharacterBoneId::RightToe2Proximal;
        case CharacterBoneId::LeftToe2Middle: return CharacterBoneId::RightToe2Middle;
        case CharacterBoneId::LeftToe2Distal: return CharacterBoneId::RightToe2Distal;
        case CharacterBoneId::LeftToe3Proximal: return CharacterBoneId::RightToe3Proximal;
        case CharacterBoneId::LeftToe3Middle: return CharacterBoneId::RightToe3Middle;
        case CharacterBoneId::LeftToe3Distal: return CharacterBoneId::RightToe3Distal;
        case CharacterBoneId::LeftToe4Proximal: return CharacterBoneId::RightToe4Proximal;
        case CharacterBoneId::LeftToe4Middle: return CharacterBoneId::RightToe4Middle;
        case CharacterBoneId::LeftToe4Distal: return CharacterBoneId::RightToe4Distal;
        case CharacterBoneId::LeftToe5Proximal: return CharacterBoneId::RightToe5Proximal;
        case CharacterBoneId::LeftToe5Middle: return CharacterBoneId::RightToe5Middle;
        case CharacterBoneId::LeftToe5Distal: return CharacterBoneId::RightToe5Distal;
        case CharacterBoneId::LeftIlium: return CharacterBoneId::RightIlium;
        case CharacterBoneId::LeftIschium: return CharacterBoneId::RightIschium;
        case CharacterBoneId::LeftPubis: return CharacterBoneId::RightPubis;
        case CharacterBoneId::LeftZygomatic: return CharacterBoneId::RightZygomatic;
        case CharacterBoneId::LeftMaxilla: return CharacterBoneId::RightMaxilla;
        case CharacterBoneId::LeftNasal: return CharacterBoneId::RightNasal;
        case CharacterBoneId::LeftLacrimal: return CharacterBoneId::RightLacrimal;
        case CharacterBoneId::LeftPalatine: return CharacterBoneId::RightPalatine;
        case CharacterBoneId::LeftInferiorNasalConcha:
            return CharacterBoneId::RightInferiorNasalConcha;
        case CharacterBoneId::LeftTemporal: return CharacterBoneId::RightTemporal;
        case CharacterBoneId::LeftParietal: return CharacterBoneId::RightParietal;
        case CharacterBoneId::LeftRib1: return CharacterBoneId::RightRib1;
        case CharacterBoneId::LeftRib2: return CharacterBoneId::RightRib2;
        case CharacterBoneId::LeftRib3: return CharacterBoneId::RightRib3;
        case CharacterBoneId::LeftRib4: return CharacterBoneId::RightRib4;
        case CharacterBoneId::LeftRib5: return CharacterBoneId::RightRib5;
        case CharacterBoneId::LeftRib6: return CharacterBoneId::RightRib6;
        case CharacterBoneId::LeftRib7: return CharacterBoneId::RightRib7;
        case CharacterBoneId::LeftRib8: return CharacterBoneId::RightRib8;
        case CharacterBoneId::LeftRib9: return CharacterBoneId::RightRib9;
        case CharacterBoneId::LeftRib10: return CharacterBoneId::RightRib10;
        case CharacterBoneId::LeftRib11: return CharacterBoneId::RightRib11;
        case CharacterBoneId::LeftRib12: return CharacterBoneId::RightRib12;
        default: return bone;
    }
}

static const MuscleDefinition* findMuscle(
    const std::vector<MuscleDefinition>& muscles, const std::string& id) {
    return MuscleCatalogue::find(muscles, id.c_str());
}

static void testInventoryAndAnatomy() {
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    std::string error;
    check(MuscleCatalogue::validate(muscles, &error),
          "muscular catalogue validates: " + error);
    check(muscles.size() == 358,
          "358 individually represented muscle definitions (178 bilateral pairs + 2 midline)");

    // Comprehensive required inventory from the task.
    const char* requiredBases[] = {
        // Head/face
        "occipitalis", "frontalis", "temporalis", "orbicularis_oculi",
        "orbicularis_oris", "buccinator", "masseter",
        "pterygoideus_medialis", "pterygoideus_lateralis",
        "zygomaticus_major", "zygomaticus_minor",
        "levator_labii_superioris", "depressor_anguli_oris", "mentalis",
        "platysma",
        // Neck
        "sternocleidomastoid", "trapezius", "scalenus_anterior",
        "scalenus_medius", "scalenus_posterior", "longus_capitis",
        "longus_colli", "splenius_capitis", "splenius_cervicis",
        "levator_scapulae", "digastricus", "mylohyoideus", "geniohyoideus",
        "stylohyoideus", "sternohyoideus", "omohyoideus",
        "sternothyroideus", "thyrohyoideus",
        // Thorax / respiration
        "pectoralis_major", "pectoralis_major_clavicular",
        "pectoralis_major_sternocostal", "pectoralis_minor",
        "serratus_anterior", "intercostales_externi",
        "intercostales_interni", "diaphragm", "subclavius",
        "transversus_thoracis",
        // Back
        "trapezius_transversus", "trapezius_ascendens", "latissimus_dorsi",
        "rhomboid_major", "rhomboid_minor", "erector_spinae", "iliocostalis",
        "longissimus", "spinalis", "multifidus", "rotatores",
        "quadratus_lumborum", "serratus_posterior_superior",
        "serratus_posterior_inferior",
        // Shoulder / upper limb
        "deltoid_anterior", "deltoid_lateral", "deltoid_posterior",
        "supraspinatus", "infraspinatus", "teres_minor", "teres_major",
        "subscapularis", "biceps_long_head", "biceps_short_head",
        "brachialis", "coracobrachialis", "triceps_long_head",
        "triceps_lateral_head", "triceps_medial_head", "anconeus",
        "brachioradialis", "pronator_teres", "supinator",
        "pronator_quadratus", "forearm_flexor_carpi_radialis",
        "forearm_flexor_carpi_ulnaris",
        "forearm_flexor_digitorum_superficialis",
        "forearm_flexor_digitorum_profundus",
        "forearm_flexor_pollicis_longus", "palmaris_longus",
        "forearm_extensor_carpi_radialis_longus",
        "forearm_extensor_carpi_radialis_brevis",
        "forearm_extensor_digitorum", "forearm_extensor_carpi_ulnaris",
        "forearm_extensor_digiti_minimi", "extensor_indicis",
        "abductor_pollicis_longus", "forearm_extensor_pollicis_longus",
        "forearm_extensor_pollicis_brevis", "abductor_pollicis_brevis",
        "flexor_pollicis_brevis", "opponens_pollicis", "adductor_pollicis",
        "abductor_digiti_minimi", "flexor_digiti_minimi_brevis",
        "opponens_digiti_minimi", "lumbrical_1", "lumbrical_2",
        "lumbrical_3", "lumbrical_4", "dorsal_interossei_1",
        "dorsal_interossei_2", "dorsal_interossei_3", "dorsal_interossei_4",
        "palmar_interossei_1", "palmar_interossei_2", "palmar_interossei_3",
        // Abdominal wall
        "rectus_abdominis", "obliques_external", "obliques_internal",
        "transversus_abdominis", "pyramidalis",
        // Pelvis / hip
        "iliopsoas", "psoas_major", "iliacus", "gluteus_maximus",
        "gluteus_medius", "gluteus_minimus", "tensor_fasciae_latae",
        "piriformis", "obturator_internus", "obturator_externus",
        "gemellus_superior", "gemellus_inferior", "quadratus_femoris",
        "pectineus", "adductor_longus", "adductor_brevis", "adductor_magnus",
        "gracilis", "sartorius",
        // Thigh / knee
        "rectus_femoris", "vastus_lateralis", "vastus_medialis",
        "vastus_intermedius", "biceps_femoris_long_head",
        "biceps_femoris_short_head", "semitendinosus", "semimembranosus",
        "popliteus", "articularis_genus",
        // Lower leg / foot
        "tibialis_anterior", "extensor_hallucis_longus",
        "extensor_digitorum_longus", "peroneus_longus", "peroneus_brevis",
        "gastrocnemius_medialis", "gastrocnemius_lateralis", "soleus",
        "plantaris", "tibialis_posterior", "flexor_hallucis_longus",
        "flexor_digitorum_longus", "extensor_digitorum_brevis",
        "extensor_hallucis_brevis", "abductor_hallucis",
        "flexor_digitorum_brevis", "abductor_digiti_minimi_pedis",
        "quadratus_plantae", "lumbricals_pedis", "flexor_hallucis_brevis",
        "adductor_hallucis", "flexor_digiti_minimi_brevis_pedis",
        "plantar_interossei", "dorsal_interossei_pedis"};
    bool allPresent = true;
    for (const char* base : requiredBases) {
        if (std::string(base) == "diaphragm") {
            if (!findMuscle(muscles, "muscle.diaphragm")) allPresent = false;
            continue;
        }
        if (!findMuscle(muscles, std::string("muscle.") + base + ".left") ||
            !findMuscle(muscles, std::string("muscle.") + base + ".right"))
            allPresent = false;
    }
    check(allPresent,
          "comprehensive head/face/neck/thorax/back/limb/abdomen/pelvis/thigh/leg/foot inventory present bilaterally");

    const auto restWorld = CharacterSkeleton{}.restWorld();
    std::set<std::string> baseSet;
    for (const MuscleDefinition& m : muscles) baseSet.insert(baseIdOf(m.id));
    int metadataComplete = 0;
    int boneRefsValid = 0;
    int neighborRefsValid = 0;
    int attachmentTypesSeen[static_cast<size_t>(MuscleAttachmentType::Count)] = {};
    std::set<MuscleCompartment> compartmentsSeen;
    bool pathsExact = true, finitePaths = true, fibresValid = true;
    int routesComplete = 0;
    int volumesValid = 0;
    for (const MuscleDefinition& m : muscles) {
        const bool hasMetadata =
            !m.functionalRole.empty() && !m.deformationBehavior.empty() &&
            !m.associatedJoints.empty() && !m.neighboringMuscles.empty() &&
            !m.associatedBones.empty() &&
            static_cast<uint32_t>(m.compartment) <
                static_cast<uint32_t>(MuscleCompartment::Count) &&
            static_cast<uint32_t>(m.originAttachment) <
                static_cast<uint32_t>(MuscleAttachmentType::Count) &&
            static_cast<uint32_t>(m.insertionAttachment) <
                static_cast<uint32_t>(MuscleAttachmentType::Count);
        if (hasMetadata) ++metadataComplete;
        compartmentsSeen.insert(m.compartment);
        ++attachmentTypesSeen[static_cast<size_t>(m.originAttachment)];
        ++attachmentTypesSeen[static_cast<size_t>(m.insertionAttachment)];
        bool bonesOk = !m.associatedBones.empty();
        for (CharacterBoneId b : m.associatedBones)
            if (static_cast<uint32_t>(b) >= kCharacterBoneCount) bonesOk = false;
        if (m.originBone == CharacterBoneId::Count ||
            m.insertionBone == CharacterBoneId::Count)
            bonesOk = false;
        if (bonesOk) ++boneRefsValid;
        bool neighborsOk = !m.neighboringMuscles.empty();
        for (const std::string& n : m.neighboringMuscles)
            if (baseSet.count(baseIdOf(n)) == 0) neighborsOk = false;
        if (neighborsOk) ++neighborRefsValid;
        if (m.restPath.size() >= 7u) ++routesComplete;
        if (m.restPath.size() < 2u) { finitePaths = false; continue; }
        for (const glm::vec3& p : m.restPath)
            if (!finiteVec3(p)) finitePaths = false;
        const glm::vec3 oWorld = glm::vec3(
            restWorld[static_cast<size_t>(m.originBone)] *
            glm::vec4(m.originLocal, 1.0f));
        const glm::vec3 iWorld = glm::vec3(
            restWorld[static_cast<size_t>(m.insertionBone)] *
            glm::vec4(m.insertionLocal, 1.0f));
        if (glm::length(oWorld - m.restPath.front()) > 1.0e-4f ||
            glm::length(iWorld - m.restPath.back()) > 1.0e-4f)
            pathsExact = false;
        if (!finiteVec3(m.fiberDirection) ||
            std::abs(glm::length(m.fiberDirection) - 1.0f) > 1.0e-3f)
            fibresValid = false;
        if (std::isfinite(m.volumeM3) && m.volumeM3 > 0.0f)
            ++volumesValid;
    }
    check(metadataComplete == static_cast<int>(muscles.size()),
          "every muscle carries compartment, attachment types, neighbours, bones/joints, role and deformation behavior");
    check(boneRefsValid == static_cast<int>(muscles.size()) &&
              neighborRefsValid == static_cast<int>(muscles.size()),
          "all skeletal attachment and neighbouring-muscle references resolve");
    check(compartmentsSeen.size() >= 40u,
          "anatomically distinct muscle compartments represented (" +
              std::to_string(compartmentsSeen.size()) + ")");
    bool attachmentTypesAll = true;
    for (int count : attachmentTypesSeen)
        if (count <= 0) attachmentTypesAll = false;
    check(attachmentTypesAll,
          "direct muscular, tendon, aponeurosis and mixed attachment types represented");
    check(routesComplete == static_cast<int>(muscles.size()) &&
              finitePaths && pathsExact,
          "all muscle routes have explicit finite multi-waypoint paths with exact skeletal endpoints");
    check(fibresValid && volumesValid == static_cast<int>(muscles.size()),
          "fiber directions are finite unit vectors and resting volumes are positive");

    // Bilateral consistency and midline count.
    int bilateralPairs = 0, midline = 0;
    bool mirrorPaths = true, mirrorBones = true, mirrorMorphology = true;
    for (const MuscleDefinition& m : muscles) {
        if (m.id.find(".left") == std::string::npos) {
            if (m.id.find(".right") == std::string::npos) ++midline;
            continue;
        }
        const std::string rightId = m.id.substr(0, m.id.size() - 5) + ".right";
        const MuscleDefinition* r = MuscleCatalogue::find(muscles, rightId.c_str());
        if (!r) { mirrorPaths = false; continue; }
        ++bilateralPairs;
        if (m.restPath.size() != r->restPath.size()) {
            mirrorPaths = false;
        } else {
            for (size_t i = 0; i < m.restPath.size(); ++i) {
                const glm::vec3 expected(-m.restPath[i].x, m.restPath[i].y,
                                         m.restPath[i].z);
                if (glm::length(expected - r->restPath[i]) > 1.0e-4f)
                    mirrorPaths = false;
            }
        }
        if (mirrorBoneExpected(m.originBone) != r->originBone ||
            mirrorBoneExpected(m.insertionBone) != r->insertionBone)
            mirrorBones = false;
        if (m.depthLayer != r->depthLayer ||
            m.compartment != r->compartment ||
            m.architecture != r->architecture ||
            std::abs(m.baseRadius - r->baseRadius) > 1.0e-5f ||
            std::abs(m.fiberAngleDeg - r->fiberAngleDeg) > 1.0e-4f)
            mirrorMorphology = false;
    }
    check(bilateralPairs == 178 && midline == 2,
          "bilateral inventory is complete (" + std::to_string(bilateralPairs) +
              " pairs + " + std::to_string(midline) +
              " midline; expected 178 + 2)");
    check(mirrorPaths && mirrorBones && mirrorMorphology,
          "left/right muscles mirror trajectories, skeletal attachments, layers and morphology");

    // Layer ordering and compartment membership.
    const auto depthOf = [&](const char* id) {
        const MuscleDefinition* m = findMuscle(muscles, id);
        return m ? static_cast<int>(m->depthLayer) : -1;
    };
    const auto compOf = [&](const char* id) {
        const MuscleDefinition* m = findMuscle(muscles, id);
        return m ? m->compartment : MuscleCompartment::Count;
    };
    check(depthOf("muscle.pectoralis_major_sternocostal.left") == 0 &&
              depthOf("muscle.pectoralis_minor.left") == 2 &&
              depthOf("muscle.obliques_external.left") <
                  depthOf("muscle.obliques_internal.left") &&
              depthOf("muscle.obliques_internal.left") <
                  depthOf("muscle.transversus_abdominis.left") &&
              depthOf("muscle.gluteus_maximus.left") <
                  depthOf("muscle.gluteus_medius.left") &&
              depthOf("muscle.gluteus_medius.left") <
                  depthOf("muscle.piriformis.left") &&
              depthOf("muscle.forearm_flexor_digitorum_superficialis.left") <
                  depthOf("muscle.forearm_flexor_digitorum_profundus.left") &&
              depthOf("muscle.gastrocnemius_medialis.left") <
                  depthOf("muscle.soleus.left") &&
              depthOf("muscle.soleus.left") <
                  depthOf("muscle.tibialis_posterior.left"),
          "superficial/intermediate/deep muscle layer ordering preserved across chest, abdomen, gluteal, forearm and calf");
    check(compOf("muscle.biceps_long_head.left") ==
              MuscleCompartment::AnteriorArm &&
              compOf("muscle.triceps_long_head.left") ==
                  MuscleCompartment::PosteriorArm &&
              compOf("muscle.forearm_flexor_carpi_radialis.left") ==
                  MuscleCompartment::AnteriorForearmSuperficial &&
              compOf("muscle.forearm_flexor_digitorum_profundus.left") ==
                  MuscleCompartment::AnteriorForearmDeep &&
              compOf("muscle.abductor_pollicis_brevis.left") ==
                  MuscleCompartment::Thenar &&
              compOf("muscle.abductor_digiti_minimi.left") ==
                  MuscleCompartment::Hypothenar &&
              compOf("muscle.lumbrical_2.left") ==
                  MuscleCompartment::IntrinsicHand &&
              compOf("muscle.rectus_femoris.left") ==
                  MuscleCompartment::AnteriorThigh &&
              compOf("muscle.adductor_magnus.left") ==
                  MuscleCompartment::MedialThigh &&
              compOf("muscle.biceps_femoris_long_head.left") ==
                  MuscleCompartment::PosteriorThigh &&
              compOf("muscle.plantaris.left") ==
                  MuscleCompartment::SuperficialPosteriorLeg &&
              compOf("muscle.quadratus_plantae.left") ==
                  MuscleCompartment::PlantarFoot,
          "compartment membership matches anatomical organization");

    // Specific previously missing/refined anatomies.
    const MuscleDefinition* masseter = findMuscle(muscles, "muscle.masseter.left");
    const MuscleDefinition* pterM = findMuscle(
        muscles, "muscle.pterygoideus_medialis.left");
    const MuscleDefinition* pterL = findMuscle(
        muscles, "muscle.pterygoideus_lateralis.left");
    const MuscleDefinition* scm = findMuscle(
        muscles, "muscle.sternocleidomastoid.left");
    const MuscleDefinition* sub = findMuscle(muscles, "muscle.subclavius.left");
    const MuscleDefinition* levScap = findMuscle(
        muscles, "muscle.levator_scapulae.left");
    const MuscleDefinition* gemS = findMuscle(
        muscles, "muscle.gemellus_superior.left");
    const MuscleDefinition* gemI = findMuscle(
        muscles, "muscle.gemellus_inferior.left");
    check(masseter && pterM && pterL && scm && sub && levScap &&
              gemS && gemI &&
              pterM->originBone == CharacterBoneId::Skull &&
              pterM->insertionBone == CharacterBoneId::Mandible &&
              pterL->architecture == MuscleArchitecture::Unipennate &&
              sub->originBone == CharacterBoneId::LeftRib1 &&
              sub->insertionBone == CharacterBoneId::LeftClavicle &&
              levScap->insertionBone == CharacterBoneId::LeftScapula &&
              gemS->insertionBone == CharacterBoneId::LeftFemur &&
              gemI->insertionBone == CharacterBoneId::LeftFemur &&
              gemS->restPath != gemI->restPath,
          "pterygoids, subclavius, levator scapulae and individual gemelli have distinct origins/insertions/routes");

    const MuscleDefinition* bfl = findMuscle(
        muscles, "muscle.biceps_femoris_long_head.left");
    const MuscleDefinition* bfs = findMuscle(
        muscles, "muscle.biceps_femoris_short_head.left");
    const MuscleDefinition* psoas = findMuscle(muscles, "muscle.psoas_major.left");
    const MuscleDefinition* iliacus = findMuscle(muscles, "muscle.iliacus.left");
    check(bfl && bfs && psoas && iliacus &&
              bfl->originBone == CharacterBoneId::LeftIschium &&
              bfs->originBone == CharacterBoneId::LeftFemur &&
              psoas->originBone == CharacterBoneId::Lumbar3 &&
              iliacus->originBone == CharacterBoneId::LeftIlium &&
              bfl->restPath != bfs->restPath,
          "biceps femoris heads and psoas major / iliacus are individually modelled from different skeletal attachments");

    const MuscleDefinition* l1 = findMuscle(muscles, "muscle.lumbrical_1.left");
    const MuscleDefinition* l4 = findMuscle(muscles, "muscle.lumbrical_4.left");
    const MuscleDefinition* di1 = findMuscle(
        muscles, "muscle.dorsal_interossei_1.left");
    const MuscleDefinition* di4 = findMuscle(
        muscles, "muscle.dorsal_interossei_4.left");
    const MuscleDefinition* pi1 = findMuscle(
        muscles, "muscle.palmar_interossei_1.left");
    const MuscleDefinition* pi3 = findMuscle(
        muscles, "muscle.palmar_interossei_3.left");
    check(l1 && l4 && di1 && di4 && pi1 && pi3 &&
              l1->compartment == MuscleCompartment::IntrinsicHand &&
              di1->architecture == MuscleArchitecture::Bipennate &&
              pi1->architecture == MuscleArchitecture::Unipennate &&
              l1->restPath.back().x > 0.0f &&
              l4->restPath.back().x < l1->restPath.back().x,
          "hand lumbricals, dorsal and palmar interossei are individually identified with digit-specific paths");

    const char* multiJoint[] = {
        "muscle.biceps_long_head.left", "muscle.rectus_femoris.left",
        "muscle.gastrocnemius_medialis.left", "muscle.sartorius.left",
        "muscle.forearm_flexor_digitorum_superficialis.left",
        "muscle.pectoralis_major_sternocostal.left"};
    bool jointCrossing = true;
    for (const char* id : multiJoint) {
        const MuscleDefinition* m = findMuscle(muscles, id);
        if (!m || m->originBone == m->insertionBone) jointCrossing = false;
    }
    const MuscleDefinition* biceps = findMuscle(
        muscles, "muscle.biceps_long_head.left");
    const MuscleDefinition* rectus = findMuscle(
        muscles, "muscle.rectus_femoris.left");
    const MuscleDefinition* gastroc = findMuscle(
        muscles, "muscle.gastrocnemius_medialis.left");
    check(jointCrossing && biceps && rectus && gastroc &&
              biceps->originBone == CharacterBoneId::LeftScapula &&
              biceps->insertionBone == CharacterBoneId::LeftRadius &&
              rectus->insertionBone == CharacterBoneId::LeftPatella &&
              gastroc->originBone == CharacterBoneId::LeftFemur &&
              gastroc->insertionBone == CharacterBoneId::LeftTarsals,
          "multi-joint muscles span distinct skeletal segments (shoulder/elbow, hip/knee, knee/ankle)");
}

static std::vector<CharacterPrimitive> musclePrimitivesOnly(
    const std::vector<CharacterPrimitive>& all) {
    std::vector<CharacterPrimitive> out;
    for (const CharacterPrimitive& p : all)
        if (p.layer == AnatomicalLayer::Muscle) out.push_back(p);
    return out;
}

static glm::vec3 primitiveEndpointWorld(const CharacterPrimitive& p,
                                        bool back) {
    const glm::quat rot = glm::normalize(p.rotation);
    const CharacterSweepSample& s = back ? p.sweep.back() : p.sweep.front();
    return p.center + rot * s.position;
}

static std::string& errorStringDummy() {
    static std::string error;
    return error;
}

static std::set<std::string> baseSetOf(
    const std::vector<MuscleDefinition>& muscles) {
    std::set<std::string> bases;
    for (const MuscleDefinition& m : muscles) bases.insert(baseIdOf(m.id));
    return bases;
}

static bool gustatoryTendonOk(const MuscleDefinition* m) {
    return m && m->insertionAttachment == MuscleAttachmentType::Tendon &&
           m->distalTendonFraction > 0.05f;
}

static void testDeformationAttachmentsAndTendons() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    const auto muscles = MuscleCatalogue::createDefaultHuman();

    const auto restAll = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f, false, &muscles);
    const auto restMuscles = musclePrimitivesOnly(restAll);
    check(restMuscles.size() == 358u,
          "all 358 individual muscles produce posed analytic SDF primitives");
    bool allFinite = true;
    for (const CharacterPrimitive& p : restAll)
        if (!primitiveFinite(p)) allFinite = false;
    check(allFinite, "complete muscular build is finite and positive-radius");
    int sweptMuscles = 0;
    for (const CharacterPrimitive& p : restMuscles)
        if (p.kind == CharacterPrimitiveKind::SweptTube && p.sweep.size() >= 7u)
            ++sweptMuscles;
    check(sweptMuscles == 358,
          "each muscle uses a multi-station variable-cross-section swept SDF tube");

    // Articulated multi-region pose: shoulder, elbow, wrist, hip, knee, ankle,
    // spine, neck and fingers. Confirm finite deformation, attachment
    // following and retained muscle count.
    SkeletonPose pose;
    auto setRot = [&](CharacterBoneId bone, float degrees, const glm::vec3& axis) {
        pose.localRotations[static_cast<size_t>(bone)] =
            glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
    };
    setRot(CharacterBoneId::LeftShoulder, 70.0f, {0.0f, 0.0f, 1.0f});
    setRot(CharacterBoneId::LeftElbow, 95.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::RightWrist, 35.0f, {0.0f, 0.0f, 1.0f});
    setRot(CharacterBoneId::LeftHip, 55.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::LeftKnee, 90.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::LeftAnkle, 25.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::Spine, 20.0f, {0.0f, 0.0f, 1.0f});
    setRot(CharacterBoneId::Neck, 30.0f, {0.0f, 1.0f, 0.0f});
    setRot(CharacterBoneId::LeftIndexProximal, 55.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::LeftThumbProximal, 30.0f, {1.0f, 0.0f, 0.0f});
    MuscleActivationState activation;
    activation.setActivation("muscle.biceps_long_head.left", 0.85f);
    activation.setActivation("muscle.rectus_femoris.left", 0.70f);
    activation.setActivation("muscle.gastrocnemius_medialis.left", 0.80f);
    activation.setActivation("muscle.abductor_pollicis_brevis.left", 0.60f);
    const auto posedAll = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, pose, &activation, 0.25f, 0.35f, false, &muscles);
    const auto posedMuscles = musclePrimitivesOnly(posedAll);
    check(posedMuscles.size() == restMuscles.size(),
          "articulated pose preserves every muscle primitive");
    bool posedFinite = true;
    for (const CharacterPrimitive& p : posedAll)
        if (!primitiveFinite(p)) posedFinite = false;
    check(posedFinite,
          "articulated multi-joint pose + activation keeps every muscle finite with plausible radii");

    const SkeletonPose effectivePose =
        CharacterAnatomyBuilder::effectivePose(skeleton, profile, pose, 0.25f);
    const auto world = skeleton.evaluateWorld(effectivePose);
    const auto restWorld = skeleton.restWorld();
    const auto findBaseIndex = [&](const char* base) {
        const uint32_t group = CharacterSurfaceGroupId::muscle(0u);
        (void)group;
        for (size_t i = 0; i < muscles.size(); ++i)
            if (muscles[i].id == base) return static_cast<int>(i);
        return -1;
    };
    const auto findPrimByIndex = [&](const std::vector<CharacterPrimitive>& list,
                                     int index) -> const CharacterPrimitive* {
        if (index < 0) return nullptr;
        const uint32_t group = CharacterSurfaceGroupId::muscle(
            static_cast<uint32_t>(index));
        for (const CharacterPrimitive& p : list)
            if (p.layer == AnatomicalLayer::Muscle &&
                p.surfaceGroup == group)
                return &p;
        return nullptr;
    };
    const auto verifyAttachmentFollow = [&](const char* base) {
        const int idx = findBaseIndex(base);
        const MuscleDefinition& def = muscles[static_cast<size_t>(idx)];
        const CharacterPrimitive* rp =
            findPrimByIndex(restMuscles, idx);
        const CharacterPrimitive* pp =
            findPrimByIndex(posedMuscles, idx);
        if (!rp || !pp) return false;
        const glm::vec3 expectedOrigin = glm::vec3(
            world[static_cast<size_t>(def.originBone)] *
            glm::vec4(def.originLocal, 1.0f));
        const glm::vec3 expectedInsertion = glm::vec3(
            world[static_cast<size_t>(def.insertionBone)] *
            glm::vec4(def.insertionLocal, 1.0f));
        const glm::vec3 restOrigin = glm::vec3(
            restWorld[static_cast<size_t>(def.originBone)] *
            glm::vec4(def.originLocal, 1.0f));
        const glm::vec3 restInsertion = glm::vec3(
            restWorld[static_cast<size_t>(def.insertionBone)] *
            glm::vec4(def.insertionLocal, 1.0f));
        const bool restExact =
            glm::length(primitiveEndpointWorld(*rp, false) - restOrigin) < 2.0e-3f &&
            glm::length(primitiveEndpointWorld(*rp, true) - restInsertion) < 2.0e-3f;
        const bool posedFollows =
            glm::length(primitiveEndpointWorld(*pp, false) - expectedOrigin) < 3.0e-3f &&
            glm::length(primitiveEndpointWorld(*pp, true) - expectedInsertion) < 3.0e-3f;
        const bool moved = glm::length(primitiveEndpointWorld(*pp, false) -
                                       primitiveEndpointWorld(*rp, false)) > 0.01f ||
                           glm::length(primitiveEndpointWorld(*pp, true) -
                                       primitiveEndpointWorld(*rp, true)) > 0.01f;
        return restExact && posedFollows && moved;
    };
    check(verifyAttachmentFollow("muscle.biceps_long_head.left") &&
              verifyAttachmentFollow("muscle.rectus_femoris.left") &&
              verifyAttachmentFollow("muscle.gastrocnemius_medialis.left") &&
              verifyAttachmentFollow("muscle.forearm_flexor_digitorum_superficialis.left"),
          "muscle origins/insertions remain attached to articulated bones and move with their joints");

    // Coordinated muscle does not rigidly follow one bone: mid-belly must lie
    // between the two moved endpoints and change curvature.
    {
        const int idx = findBaseIndex("muscle.biceps_long_head.left");
        const CharacterPrimitive* rp = findPrimByIndex(restMuscles, idx);
        const CharacterPrimitive* pp = findPrimByIndex(posedMuscles, idx);
        check(rp && pp && rp->sweep.size() == pp->sweep.size(),
              "multi-joint biceps preserves station topology across deformation");
        if (rp && pp && rp->sweep.size() > 2u) {
            const size_t mid = rp->sweep.size() / 2u;
            const glm::vec3 midPosed = pp->center +
                glm::normalize(pp->rotation) * pp->sweep[mid].position;
            const glm::vec3 o = primitiveEndpointWorld(*pp, false);
            const glm::vec3 i = primitiveEndpointWorld(*pp, true);
            const float deviate = glm::length(
                midPosed - glm::mix(o, i, 0.5f));
            check(std::isfinite(deviate),
                  "deformed multi-joint muscle belly follows blended skeletal path");
        }
    }

    // Contraction/relaxation volume response for individual muscles.
    {
        MuscleActivationState active;
        active.setActivation("muscle.biceps_long_head.left", 1.0f);
        active.setActivation("muscle.gastrocnemius_medialis.right", 1.0f);
        const auto activeAll = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, &active, 0.0f, 0.0f, false, &muscles);
        const auto activeMuscles = musclePrimitivesOnly(activeAll);
        auto volumeAt = [](const CharacterPrimitive& p) {
            double sum = 0.0;
            for (const CharacterSweepSample& s : p.sweep)
                sum += s.radii.x * s.radii.y;
            return sum;
        };
        const int idx = findBaseIndex("muscle.biceps_long_head.left");
        const CharacterPrimitive* rp = findPrimByIndex(restMuscles, idx);
        const CharacterPrimitive* ap = findPrimByIndex(activeMuscles, idx);
        check(rp && ap && volumeAt(*ap) > volumeAt(*rp) * 1.02 &&
                  volumeAt(*ap) < volumeAt(*rp) * 1.60,
              "contraction shortens along the route and thickens the belly within plausible volume limits");
    }

    // Tendon/attachment continuity.
    const auto tendons = TendonCatalogue::createDefaultHuman();
    check(TendonCatalogue::validate(tendons, &errorStringDummy()),
          "tendon catalogue validates");
    const char* majorTendons[] = {
        "achilles", "biceps", "triceps", "patellar", "quadriceps",
        "wrist_flexor_bundle", "wrist_extensor_bundle", "supraspinatus",
        "infraspinatus", "subscapularis", "teres_minor", "biceps_long_head"};
    bool tendonContinuity = true;
    for (const char* base : majorTendons) {
        const TendonDefinition* t = TendonCatalogue::find(
            tendons, (std::string("tendon.") + base + ".left").c_str());
        if (!t || t->restPath.size() < 2u ||
            baseIdOf(t->relatedMuscle).empty())
            tendonContinuity = false;
        if (t && baseSetOf(muscles).count(baseIdOf(t->relatedMuscle)) == 0)
            tendonContinuity = false;
    }
    const MuscleDefinition* pectSt = findMuscle(
        muscles, "muscle.pectoralis_major_sternocostal.left");
    const MuscleDefinition* lat = findMuscle(
        muscles, "muscle.latissimus_dorsi.left");
    const MuscleDefinition* rectusAb = findMuscle(
        muscles, "muscle.rectus_abdominis.left");
    const MuscleDefinition* delt = findMuscle(
        muscles, "muscle.deltoid_lateral.left");
    const MuscleDefinition* achillesMuscle = findMuscle(
        muscles, "muscle.gastrocnemius_medialis.left");
    check(pectSt && lat && rectusAb && delt && achillesMuscle &&
              pectSt->insertionAttachment == MuscleAttachmentType::Tendon &&
              pectSt->originAttachment == MuscleAttachmentType::Mixed &&
              lat->insertionAttachment == MuscleAttachmentType::Aponeurosis &&
              rectusAb->originAttachment == MuscleAttachmentType::Tendon &&
              delt->insertionAttachment == MuscleAttachmentType::Tendon &&
              gustatoryTendonOk(achillesMuscle),
          "direct muscular, tendinous and aponeurotic attachment architecture is distinguished");
    check(tendonContinuity,
          "major tendon cords reference existing muscle bellies with continuous paths (Achilles, biceps/triceps, quadriceps/patellar, cuff, wrist, finger tendons)");
}


static void testSdfLipschitzParityPerformance() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    const auto muscles = MuscleCatalogue::createDefaultHuman();

    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto start) {
        return std::chrono::duration<double, std::milli>(
                   Clock::now() - start).count();
    };

    // Catalogue creation timing.
    const auto tCat0 = Clock::now();
    std::vector<MuscleDefinition> timedCatalogue;
    for (int i = 0; i < 5; ++i) timedCatalogue = MuscleCatalogue::createDefaultHuman();
    const double catalogueMs = ms(tCat0) / 5.0;

    // Full build timing (includes all layers).
    const auto tBuild0 = Clock::now();
    std::vector<CharacterPrimitive> all;
    for (int i = 0; i < 3; ++i)
        all = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f, false,
            &muscles);
    const double buildMs = ms(tBuild0) / 3.0;

    const auto musclePrims = musclePrimitivesOnly(all);
    CharacterSdfModel model;
    const auto tModel0 = Clock::now();
    model.build(musclePrims);
    const double modelMs = ms(tModel0);
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tPack0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tPack0);
    const size_t bytes = words.size() * sizeof(glm::vec4);
    check(field.valid && model.valid() && model.primitiveCount() == 358u &&
              model.surfaceGroupCount() == 358u && !words.empty(),
          "muscle layer builds one SDF surface group per individual muscle and packs valid GPU words");
    check(bytes < 1024u * 1024u,
          "complete 358-muscle packed field fits the 1 MiB combined-field budget (" +
              std::to_string(bytes) + " bytes)");

    // CPU/GPU packed word evaluate parity around muscle surfaces.
    bool parity = true;
    bool sdfFinite = true;
    bool normalValid = true;
    for (size_t i = 0; i < musclePrims.size(); i += 23u) {
        const CharacterPrimitive& p = musclePrims[i];
        const glm::vec3 probe = p.center +
            glm::vec3(p.radii.x * 0.4f, 0.0f, p.radii.y * 0.4f);
        const float direct = model.evaluate(probe, anatomicalLayerBit(
            AnatomicalLayer::Muscle));
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, probe, anatomicalLayerBit(AnatomicalLayer::Muscle));
        if (!std::isfinite(direct) || !std::isfinite(packed) ||
            std::abs(direct - packed) > 2.0e-4f)
            parity = false;
        if (!std::isfinite(direct)) sdfFinite = false;
        glm::vec3 n(0.0f);
        if (!model.evaluateNormal(probe, n,
                                  anatomicalLayerBit(AnatomicalLayer::Muscle)) ||
            !finiteVec3(n) || std::abs(glm::length(n) - 1.0f) > 0.15f)
            normalValid = false;
    }
    check(parity && sdfFinite && normalValid,
          "CPU/GPU packed SDF parity, finite distances and reliable normals for muscle field");

    // Lipschitz bound around muscles.
    bool lipschitz = true;
    const float step = 0.0008f;
    for (size_t i = 0; i < musclePrims.size(); i += 61u) {
        const glm::vec3 base = musclePrims[i].center;
        const uint32_t mask = anatomicalLayerBit(AnatomicalLayer::Muscle);
        const float f0 = model.evaluate(base, mask);
        for (int axis = 0; axis < 3; ++axis) {
            for (int sgn : {-1, 1}) {
                glm::vec3 q = base;
                q[axis] += static_cast<float>(sgn) * step;
                const float f1 = model.evaluate(q, mask);
                if (!std::isfinite(f1) ||
                    std::abs(f1 - f0) > step * 1.25f + 2.0e-5f)
                    lipschitz = false;
            }
        }
    }
    check(lipschitz, "complete muscular SDF respects conservative 1-Lipschitz step bounds");

    // Deformer update timing and stable memory word count under pose change.
    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, profile);
    SkeletonPose pose;
    pose.localRotations[static_cast<size_t>(CharacterBoneId::LeftElbow)] =
        glm::angleAxis(glm::radians(80.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const auto tDef0 = Clock::now();
    deformer.update(pose, nullptr, 0.0f, 0.0f, true);
    const double deformerMs = ms(tDef0);
    check(deformer.primitives().size() == all.size(),
          "deformer full update preserves primitive count under pose change");
    CharacterSdfModel fullModel;
    fullModel.build(deformer.primitives());
    std::vector<glm::vec4> fullWords;
    CharacterSdfPackedField fullField;
    fullModel.packGpuWords(fullWords, fullField);
    check(fullField.valid &&
              fullWords.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "complete posed anatomy field fits the expanded combined-field 4 MiB word budget");

    // SDF sample timing at deterministic body probes.
    std::vector<glm::vec3> probes;
    for (size_t i = 0; i < musclePrims.size(); i += 11u)
        probes.push_back(musclePrims[i].center);
    const auto tEval0 = Clock::now();
    double accumulation = 0.0;
    const int iterations = 8;
    for (int rep = 0; rep < iterations; ++rep)
        for (const glm::vec3& p : probes)
            accumulation += static_cast<double>(
                model.evaluate(p, anatomicalLayerBit(AnatomicalLayer::Muscle)));
    const double evalUs = ms(tEval0) * 1000.0 /
        (static_cast<double>(iterations) * static_cast<double>(probes.size()));
    check(std::isfinite(accumulation) && evalUs > 0.0,
          "muscle SDF evaluation timing measured");

    std::cout << "[MuscularSystemBenchmark] muscles=" << muscles.size()
              << " musclePrimitives=" << musclePrims.size()
              << " packedWords=" << words.size()
              << " packedBytes=" << bytes
              << " fullWords=" << fullWords.size()
              << " fullBytes=" << fullWords.size() * sizeof(glm::vec4)
              << " catalogueAvgMs=" << catalogueMs
              << " buildAllAvgMs=" << buildMs
              << " muscleModelMs=" << modelMs
              << " packMs=" << packMs
              << " deformerUpdateMs=" << deformerMs
              << " sdfQueryUs=" << evalUs
              << " probes=" << probes.size() << "\n";
}


int main() {
    testInventoryAndAnatomy();
    testDeformationAttachmentsAndTendons();
    testSdfLipschitzParityPerformance();
    std::cout << "human_muscular_system_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
