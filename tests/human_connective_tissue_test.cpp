// Task 12 CPU contract and benchmark test for the complete human tendon,
// ligament, aponeurosis and fascial system: inventory, unique IDs, bilateral
// consistency, attachment validity, metadata/references, geometry
// representation, layer hierarchies, joint deformation, passage clearance,
// SDF/Lipschitz/CPU-GPU packed parity, memory and measured CPU performance.
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/AnatomicalPassageCatalogue.hpp"
#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/CharacterVisualizationMode.hpp"
#include "src/core/character/ConnectiveTissueClass.hpp"
#include "src/core/character/FasciaCatalogue.hpp"
#include "src/core/character/MuscleActivationState.hpp"
#include "src/core/character/MuscleCatalogue.hpp"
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
        !std::isfinite(p.blendRadius))
        return false;
    for (const CharacterSweepSample& s : p.sweep) {
        if (!finiteVec3(s.position) || !finiteVec3(s.normal) ||
            !std::isfinite(s.radii.x) || s.radii.x <= 0.0f ||
            !std::isfinite(s.radii.y) || s.radii.y <= 0.0f)
            return false;
    }
    return true;
}

static std::string idBase(const std::string& id, const char* prefix) {
    std::string base = id;
    const std::string pfx(prefix);
    if (base.rfind(pfx, 0) == 0) base = base.substr(pfx.size());
    const size_t dot = base.rfind('.');
    if (dot != std::string::npos &&
        (base.substr(dot) == ".left" || base.substr(dot) == ".right"))
        base = base.substr(0, dot);
    return base;
}

static bool isLeftId(const std::string& id) {
    return id.size() >= 5 && id.compare(id.size() - 5, 5, ".left") == 0;
}

static void testInventories() {
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    std::set<std::string> muscleBases;
    for (const MuscleDefinition& m : muscles)
        muscleBases.insert(idBase(m.id, "muscle."));

    CharacterSkeleton skeleton;
    const auto rest = skeleton.restWorld();
    const auto tendons = TendonCatalogue::createDefaultHuman();
    const auto fascia = FasciaCatalogue::createDefaultHuman();
    const auto passages = AnatomicalPassageCatalogue::createDefaultHuman();
    std::string error;
    check(TendonCatalogue::validate(tendons, &error),
          "tendon catalogue validates: " + error);
    check(FasciaCatalogue::validate(fascia, &error),
          "fascia/ligament catalogue validates: " + error);
    check(AnatomicalPassageCatalogue::validate(passages, &error),
          "passage catalogue validates: " + error);
    check(tendons.size() == 150u,
          "150 individually identified tendons (including finger flexor/extensor bundles)");
    check(fascia.size() == 292u,
          "292 individually identified fascia, aponeurosis, retinaculum, capsule and ligament structures");
    check(passages.size() == 11u,
          "11 major anatomical passages catalogued");

    const char* requiredTendons[] = {
        "temporalis_tendon", "masseteric_tendon",
        "sternocleidomastoid_sternal_tendon", "supraspinatus",
        "infraspinatus", "teres_minor", "subscapularis",
        "biceps_long_head", "biceps_short_head", "biceps", "triceps",
        "common_flexor_tendon", "common_extensor_tendon", "brachioradialis_tendon",
        "flexor_carpi_radialis_tendon", "flexor_carpi_ulnaris_tendon",
        "flexor_digitorum_superficialis_tendon",
        "flexor_digitorum_profundus_tendon", "forearm_extensor_digitorum",
        "extensor_indicis_tendon", "abductor_pollicis_longus_tendon",
        "rectus_tendinous_intersection_superior", "iliopsoas_tendon",
        "gluteus_medius_tendon", "quadriceps", "patellar",
        "biceps_femoris_tendon", "semitendinosus_tendon",
        "semimembranosus_tendon", "pes_anserinus_tendon", "achilles",
        "tibialis_anterior_tendon", "tibialis_posterior_tendon",
        "fibularis_longus_tendon", "fibularis_brevis_tendon",
        "flexor_hallucis_longus_tendon", "flexor_digitorum_longus_tendon",
        "extensor_hallucis_longus_tendon", "extensor_digitorum_longus_tendon",
        "plantar_fascia_tendon"};
    bool requiredTendonPresent = true;
    for (const char* base : requiredTendons) {
        if (!TendonCatalogue::find(
                tendons, (std::string("tendon.") + base + ".left").c_str()) ||
            !TendonCatalogue::find(
                tendons, (std::string("tendon.") + base + ".right").c_str())) {
            requiredTendonPresent = false;
            std::cout << "MISSING tendon test id: " << base << "\n";
        }
    }
    check(requiredTendonPresent,
          "complete tendon inventory covers head/neck, shoulder/rotator cuff, arm/forearm/hand, trunk/pelvis and lower limb");

    const char* requiredFascia[] = {
        "fascia.epicranial_aponeurosis", "fascia.temporal_fascia.left",
        "fascia.deep_cervical_fascia_investing.left",
        "fascia.pretracheal_fascia", "fascia.prevertebral_fascia",
        "fascia.axillary_fascia.left", "fascia.pectoral_fascia.left",
        "fascia.clavipectoral_fascia.left",
        "fascia.thoracolumbar_fascia", "fascia.endothoracic_fascia.left",
        "fascia.rectus_sheath.left", "fascia.linea_alba",
        "fascia.external_oblique_aponeurosis.left",
        "fascia.internal_oblique_aponeurosis.left",
        "fascia.transversus_abdominis_aponeurosis.left",
        "fascia.transversalis_fascia.left", "fascia.fascia_lata.left",
        "fascia.iliotibial_tract.left", "fascia.crural_fascia.left",
        "fascia.lateral_thigh_septum.left", "fascia.antebrachial_fascia.left",
        "fascia.palmar_aponeurosis.left", "fascia.dorsal_hand_fascia.left",
        "fascia.plantar_aponeurosis.left", "fascia.dorsal_foot_fascia.left",
        "fascia.all_spine", "fascia.pll_spine", "fascia.ligamentum_flavum",
        "fascia.supraspinous_ligament", "fascia.interspinous_ligament",
        "fascia.nuchal_ligament", "fascia.transverse_atlas_ligament",
        "fascia.alar_ligament.left", "fascia.apical_dens_ligament",
        "fascia.tectorial_membrane",
        "fascia.costovertebral_ligament.left",
        "fascia.costotransverse_ligament.left",
        "fascia.radiate_rib_ligament.left",
        "fascia.acromioclavicular_ligament.left",
        "fascia.coracoclavicular_conoid.left",
        "fascia.coracoclavicular_trapezoid.left",
        "fascia.coracoacromial_ligament.left",
        "fascia.coracohumeral_ligament.left",
        "fascia.glenohumeral_superior_ligament.left",
        "fascia.glenohumeral_middle_ligament.left",
        "fascia.glenohumeral_inferior_ligament.left",
        "fascia.transverse_humeral_ligament.left",
        "fascia.sternoclavicular_anterior_ligament.left",
        "fascia.costoclavicular_ligament.left",
        "fascia.ulnar_collateral_anterior_ligament.left",
        "fascia.radial_collateral_ligament.left",
        "fascia.annular_radius_ligament.left",
        "fascia.quadrate_ligament.left",
        "fascia.interosseous_membrane_forearm.left",
        "fascia.radiocarpal_palmar_ligament.left",
        "fascia.intercarpal_dorsal_ligament.left",
        "fascia.sacroiliac_anterior_ligament.left",
        "fascia.sacroiliac_posterior_ligament.left",
        "fascia.sacroiliac_interosseous_ligament.left",
        "fascia.sacrotuberous_ligament.left",
        "fascia.sacrospinous_ligament.left",
        "fascia.iliolumbar_ligament.left",
        "fascia.inguinal_ligament.left",
        "fascia.iliofemoral_ligament.left",
        "fascia.pubofemoral_ligament.left",
        "fascia.ischiofemoral_ligament.left",
        "fascia.ligamentum_teres_femur.left",
        "fascia.transverse_acetabular_ligament.left",
        "fascia.acl.left", "fascia.pcl.left", "fascia.mcl.left",
        "fascia.lcl.left", "fascia.patellar_ligament.left",
        "fascia.oblique_popliteal_ligament.left",
        "fascia.arcuate_popliteal_ligament.left",
        "fascia.transverse_knee_ligament.left",
        "fascia.medial_meniscus_anterior_attachment.left",
        "fascia.lateral_meniscus_anterior_attachment.left",
        "fascia.meniscofemoral_ligament.left",
        "fascia.tibionavicular_ligament.left",
        "fascia.tibiocalcaneal_ligament.left",
        "fascia.anterior_tibiotalar_ligament.left",
        "fascia.posterior_tibiotalar_ligament.left",
        "fascia.anterior_talofibular_ligament.left",
        "fascia.posterior_talofibular_ligament.left",
        "fascia.calcaneofibular_ligament.left",
        "fascia.anterior_tibiofibular_syndesmosis.left",
        "fascia.posterior_tibiofibular_syndesmosis.left",
        "fascia.interosseous_membrane_leg.left",
        "fascia.spring_ligament.left", "fascia.long_plantar_ligament.left",
        "fascia.short_plantar_ligament.left",
        "fascia.talocalcaneal_interosseous_ligament.left",
        "fascia.dorsal_talonavicular_ligament.left",
        "fascia.dorsal_calcaneocuboid_ligament.left",
        "fascia.lisfranc_ligament.left",
        "fascia.plantar_tarsometatarsal_ligament.left",
        "fascia.deep_transverse_metatarsal_ligament.left"};
    bool requiredFasciaPresent = true;
    for (const char* id : requiredFascia) {
        if (!FasciaCatalogue::find(fascia, id)) {
            requiredFasciaPresent = false;
            std::cout << "MISSING fascia test id: " << id << "\n";
        }
    }
    check(requiredFasciaPresent,
          "complete ligament/aponeurosis/fascia inventory covers skull-cervical, thoracic/lumbar, shoulder, elbow/wrist, pelvis/hip, knee, ankle/foot and body fascia");

    // Unique IDs and all nine classifications represented.
    std::set<std::string> ids;
    bool unique = true;
    int tendonClasses[static_cast<size_t>(ConnectiveTissueClass::Count)] = {};
    for (const TendonDefinition& t : tendons) {
        if (!ids.insert(t.id).second) unique = false;
        if (static_cast<uint32_t>(t.classification) >=
            static_cast<uint32_t>(ConnectiveTissueClass::Count))
            unique = false;
        else
            ++tendonClasses[static_cast<size_t>(t.classification)];
    }
    for (const FasciaDefinition& f : fascia) {
        if (!ids.insert(f.id).second) unique = false;
        if (static_cast<uint32_t>(f.classification) >=
            static_cast<uint32_t>(ConnectiveTissueClass::Count))
            unique = false;
        else
            ++tendonClasses[static_cast<size_t>(f.classification)];
    }
    check(unique, "connective tissue IDs are globally unique");
    bool classesAll = true;
    for (int count : tendonClasses)
        if (count <= 0) classesAll = false;
    check(classesAll,
          "tendon, ligament, aponeurosis, superficial/deep fascia, septum, retinaculum, joint capsule and sheath classes all represented");

    // Attachment validity and metadata cross references.
    int tendonMeta = 0, fasciaMeta = 0, tendonAttach = 0, fasciaAttach = 0;
    bool muscleRefsValid = true;
    for (const TendonDefinition& t : tendons) {
        const bool meta =
            !t.side.empty() && !t.attachmentDescription.empty() &&
            !t.associatedBones.empty() && !t.associatedMuscles.empty() &&
            !t.fiberOrientation.empty() && !t.geometryKind.empty() &&
            !t.passage.empty() && !t.deformationBehavior.empty() &&
            t.flattening > 0.0f && t.proximalScale > 0.0f &&
            t.distalScale > 0.0f;
        if (meta) ++tendonMeta;
        for (const std::string& m : t.associatedMuscles)
            if (muscleBases.count(idBase(m, "muscle.")) == 0) {
                muscleRefsValid = false;
                std::cout << "DBG bad tendon muscle " << t.id << " -> " << m << "\n";
            }
        const glm::vec3 o = glm::vec3(
            rest[static_cast<size_t>(t.originBone)] *
            glm::vec4(t.originLocal, 1.0f));
        const glm::vec3 i = glm::vec3(
            rest[static_cast<size_t>(t.insertionBone)] *
            glm::vec4(t.insertionLocal, 1.0f));
        if (glm::length(o - t.restPath.front()) < 1.0e-4f &&
            glm::length(i - t.restPath.back()) < 1.0e-4f)
            ++tendonAttach;
    }
    for (const FasciaDefinition& f : fascia) {
        const bool meta =
            !f.side.empty() && !f.attachmentDescription.empty() &&
            !f.associatedBones.empty() && !f.associatedMuscles.empty() &&
            !f.fiberOrientation.empty() && !f.geometryKind.empty() &&
            !f.passage.empty() && !f.deformationBehavior.empty() &&
            std::isfinite(f.curvature) && f.curvature >= 0.0f &&
            f.curvature <= 1.0f;
        if (meta) ++fasciaMeta;
        for (const std::string& m : f.associatedMuscles)
            if (muscleBases.count(idBase(m, "muscle.")) == 0) {
                muscleRefsValid = false;
                std::cout << "DBG bad fascia muscle " << f.id << " -> " << m << "\n";
            }
        const glm::vec3 a = glm::vec3(
            rest[static_cast<size_t>(f.boneA)] *
            glm::vec4(f.pointALocal, 1.0f));
        const glm::vec3 b = glm::vec3(
            rest[static_cast<size_t>(f.boneB)] *
            glm::vec4(f.pointBLocal, 1.0f));
        if (glm::length(a - f.restPath.front()) < 1.0e-4f &&
            glm::length(b - f.restPath.back()) < 1.0e-4f)
            ++fasciaAttach;
    }
    check(tendonMeta == static_cast<int>(tendons.size()) &&
              fasciaMeta == static_cast<int>(fascia.size()),
          "all tendon/ligament/fascia definitions carry complete anatomical metadata");
    check(muscleRefsValid,
          "all connective-tissue associated muscle references resolve to catalogue muscles");
    check(tendonAttach == static_cast<int>(tendons.size()) &&
              fasciaAttach == static_cast<int>(fascia.size()),
          "all tendon and fascia/ligament path endpoints match their skeletal attachment locals");

    // Bilateral symmetry.
    std::map<std::string, const TendonDefinition*> tendonById;
    for (const TendonDefinition& t : tendons) tendonById[t.id] = &t;
    std::map<std::string, const FasciaDefinition*> fasciaById;
    for (const FasciaDefinition& f : fascia) fasciaById[f.id] = &f;
    bool tendonMirror = true, fasciaMirror = true, tendonPair = true, fasciaPair = true;
    int tendonPairs = 0, fasciaPairs = 0;
    for (const TendonDefinition& t : tendons) {
        if (!isLeftId(t.id)) continue;
        ++tendonPairs;
        const std::string rightId = t.id.substr(0, t.id.size() - 5) + ".right";
        auto it = tendonById.find(rightId);
        if (it == tendonById.end()) { tendonPair = false; continue; }
        const TendonDefinition& r = *it->second;
        if (t.restPath.size() != r.restPath.size()) tendonMirror = false;
        else for (size_t i = 0; i < t.restPath.size(); ++i) {
            const glm::vec3 expected(-t.restPath[i].x, t.restPath[i].y,
                                     t.restPath[i].z);
            if (glm::length(expected - r.restPath[i]) > 1.0e-4f) {
                tendonMirror = false;
                std::cout << "DBG tendon mirror path " << t.id << " i=" << i
                          << " diff=" << glm::length(expected - r.restPath[i]) << "\n";
                break;
            }
        }
        if (t.side != "left" || r.side != "right" ||
            t.classification != r.classification ||
            std::abs(t.radius - r.radius) > 1.0e-5f) {
            tendonMirror = false;
            std::cout << "DBG tendon mirror meta " << t.id << "\n";
        }
    }
    for (const FasciaDefinition& f : fascia) {
        if (!isLeftId(f.id)) continue;
        ++fasciaPairs;
        const std::string rightId = f.id.substr(0, f.id.size() - 5) + ".right";
        auto it = fasciaById.find(rightId);
        if (it == fasciaById.end()) { fasciaPair = false; continue; }
        const FasciaDefinition& r = *it->second;
        if (f.restPath.size() != r.restPath.size()) fasciaMirror = false;
        else for (size_t i = 0; i < f.restPath.size(); ++i) {
            const glm::vec3 expected(-f.restPath[i].x, f.restPath[i].y,
                                     f.restPath[i].z);
            if (glm::length(expected - r.restPath[i]) > 1.0e-4f)
                fasciaMirror = false;
        }
        if (f.side != "left" || r.side != "right" ||
            f.classification != r.classification ||
            std::abs(f.thickness - r.thickness) > 1.0e-6f ||
            std::abs(f.width - r.width) > 1.0e-6f) {
            fasciaMirror = false;
            std::cout << "DBG fascia meta mismatch " << f.id << "\n";
        }
    }
    check(tendonPair && fasciaPair && tendonMirror && fasciaMirror &&
              tendonPairs == 75 && fasciaPairs == 138,
          "all left/right tendon and fascia/ligament pairs mirror paths, attachments and metadata (" +
              std::to_string(tendonPairs) + "/" + std::to_string(fasciaPairs) + " pair=" +
              std::to_string(tendonPair) + "/" + std::to_string(fasciaPair) + " mirror=" +
              std::to_string(tendonMirror) + "/" + std::to_string(fasciaMirror) + ")");

    // Visualization mode masks.
    check(characterVisualizationLayerMask(
              CharacterVisualizationMode::Ligaments) ==
              anatomicalLayerBit(AnatomicalLayer::LigamentCapsule) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::SuperficialFascia) ==
                  anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::Aponeuroses) ==
                  anatomicalLayerBit(AnatomicalLayer::FasciaDeep) &&
              characterVisualizationLayerMask(
                  CharacterVisualizationMode::ConnectiveTissue) ==
                  (anatomicalLayerBit(AnatomicalLayer::Tendon) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
                   anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
                   anatomicalLayerBit(AnatomicalLayer::LigamentCapsule)),
          "connective visualization modes map to tendon/ligament/fascia layer masks");
}

static glm::vec3 endpointOf(const CharacterPrimitive& p, bool back) {
    return p.center + glm::normalize(p.rotation) *
        (back ? p.sweep.back().position : p.sweep.front().position);
}

static void testGeometryDeformationPassagesAndPerformance() {
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile profile = CharacterAnatomyProfile::defaultHuman();
    profile.microMotionEnabled = false;
    const auto muscles = MuscleCatalogue::createDefaultHuman();
    const auto tendons = TendonCatalogue::createDefaultHuman();
    const auto fascia = FasciaCatalogue::createDefaultHuman();

    using Clock = std::chrono::steady_clock;
    const auto ms = [](auto start) {
        return std::chrono::duration<double, std::milli>(
                   Clock::now() - start).count();
    };
    const auto tCat0 = Clock::now();
    for (int i = 0; i < 5; ++i) {
        (void)TendonCatalogue::createDefaultHuman();
        (void)FasciaCatalogue::createDefaultHuman();
    }
    const double catalogueMs = ms(tCat0) / 5.0;

    const auto tBuild0 = Clock::now();
    std::vector<CharacterPrimitive> restAll;
    for (int i = 0; i < 3; ++i)
        restAll = CharacterAnatomyBuilder::buildAll(
            skeleton, profile, SkeletonPose{}, nullptr, 0.0f, 0.0f, false,
            &muscles);
    const double buildMs = ms(tBuild0) / 3.0;

    int tendonPrims = 0, fasciaPrims = 0, ligamentPrims = 0;
    bool finite = true;
    for (const CharacterPrimitive& p : restAll) {
        if (!primitiveFinite(p)) finite = false;
        if (p.layer == AnatomicalLayer::Tendon) ++tendonPrims;
        if (p.layer == AnatomicalLayer::FasciaSuperficial ||
            p.layer == AnatomicalLayer::FasciaDeep) ++fasciaPrims;
        if (p.layer == AnatomicalLayer::LigamentCapsule) ++ligamentPrims;
    }
    check(finite, "complete connective tissue build is finite with positive radii");
    check(tendonPrims >= 150 && fasciaPrims >= 120 && ligamentPrims >= 100,
          "builder emits individual tendon, fascia/aponeurosis and ligament primitives (" +
              std::to_string(tendonPrims) + "/" +
              std::to_string(fasciaPrims) + "/" +
              std::to_string(ligamentPrims) + ")");

    // Thin sheet geometry check: fascia/aponeurosis sheets use curved plates or
    // thin boxes with width >= 4 x thickness, ligaments use flat bundles/sheets.
    int thinSheets = 0, curvedSheets = 0, cordTubes = 0;
    for (const CharacterPrimitive& p : restAll) {
        if (p.layer != AnatomicalLayer::FasciaSuperficial &&
            p.layer != AnatomicalLayer::FasciaDeep &&
            p.layer != AnatomicalLayer::LigamentCapsule)
            continue;
        if (p.kind == CharacterPrimitiveKind::CurvedPlate) {
            ++curvedSheets;
            if (p.radii.x >= p.radii.z * 4.0f) ++thinSheets;
        } else if (p.kind == CharacterPrimitiveKind::RoundedBox) {
            if (p.radii.x >= p.radii.z * 4.0f) ++thinSheets;
        } else if (p.kind == CharacterPrimitiveKind::SweptTube) {
            ++cordTubes;
        }
    }
    check(thinSheets > 0 && curvedSheets > 0 && cordTubes > 0,
          "connective geometry combines curved thin sheets, thin sheets and swept cord bundles (" +
              std::to_string(curvedSheets) + " curved, " +
              std::to_string(cordTubes) + " cords)");

    // Articulated deformation.
    SkeletonPose pose;
    auto setRot = [&](CharacterBoneId bone, float deg, const glm::vec3& axis) {
        pose.localRotations[static_cast<size_t>(bone)] =
            glm::angleAxis(glm::radians(deg), glm::normalize(axis));
    };
    setRot(CharacterBoneId::LeftShoulder, 55.0f, {0.0f, 0.0f, 1.0f});
    setRot(CharacterBoneId::LeftElbow, 85.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::LeftKnee, 80.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::LeftAnkle, 24.0f, {1.0f, 0.0f, 0.0f});
    setRot(CharacterBoneId::Spine, 16.0f, {0.0f, 0.0f, 1.0f});
    const auto posedAll = CharacterAnatomyBuilder::buildAll(
        skeleton, profile, pose, nullptr, 0.0f, 0.0f, false, &muscles);
    bool posedFinite = true;
    int posedTendon = 0, posedFascia = 0, posedLigament = 0;
    for (const CharacterPrimitive& p : posedAll) {
        if (!primitiveFinite(p)) posedFinite = false;
        if (p.layer == AnatomicalLayer::Tendon) ++posedTendon;
        if (p.layer == AnatomicalLayer::FasciaSuperficial ||
            p.layer == AnatomicalLayer::FasciaDeep) ++posedFascia;
        if (p.layer == AnatomicalLayer::LigamentCapsule) ++posedLigament;
    }
    check(posedFinite && posedTendon == tendonPrims &&
              posedFascia == fasciaPrims && posedLigament == ligamentPrims,
          "articulated pose keeps connective primitive counts and finite geometry");

    const SkeletonPose effective =
        CharacterAnatomyBuilder::effectivePose(skeleton, profile, pose, 0.0f);
    const auto posedWorld = skeleton.evaluateWorld(effective);
    const auto restWorld = skeleton.restWorld();
    const auto findTendonPrim = [&](const std::vector<CharacterPrimitive>& list,
                                    const std::string& id) {
        for (size_t i = 0; i < tendons.size(); ++i)
            if (tendons[i].id == id) {
                const uint32_t g = CharacterSurfaceGroupId::tendon(
                    static_cast<uint32_t>(i));
                for (const CharacterPrimitive& p : list)
                    if (p.layer == AnatomicalLayer::Tendon &&
                        p.surfaceGroup == g)
                        return &p;
                return static_cast<const CharacterPrimitive*>(nullptr);
            }
        return static_cast<const CharacterPrimitive*>(nullptr);
    };
    bool tendonFollows = true;
    const char* followIds[] = {
        "tendon.biceps.left", "tendon.triceps.left",
        "tendon.achilles.left", "tendon.patellar.left",
        "tendon.tibialis_anterior_tendon.left"};
    for (const char* id : followIds) {
        const TendonDefinition* def = TendonCatalogue::find(tendons, id);
        const CharacterPrimitive* rp = findTendonPrim(restAll, id);
        const CharacterPrimitive* pp = findTendonPrim(posedAll, id);
        if (!def || !rp || !pp) {
            tendonFollows = false;
            std::cout << "DBG follow missing " << id << "\n";
            continue;
        }
        const glm::vec3 restO = glm::vec3(
            restWorld[static_cast<size_t>(def->originBone)] *
            glm::vec4(def->originLocal, 1.0f));
        const glm::vec3 posedO = glm::vec3(
            posedWorld[static_cast<size_t>(def->originBone)] *
            glm::vec4(def->originLocal, 1.0f));
        const glm::vec3 posedI = glm::vec3(
            posedWorld[static_cast<size_t>(def->insertionBone)] *
            glm::vec4(def->insertionLocal, 1.0f));
        if (glm::length(endpointOf(*rp, false) - restO) > 3.0e-3f ||
            glm::length(endpointOf(*pp, false) - posedO) > 4.0e-3f ||
            glm::length(endpointOf(*pp, true) - posedI) > 4.0e-3f) {
            tendonFollows = false;
            std::cout << "DBG follow fail " << id
                      << " rest=" << glm::length(endpointOf(*rp, false) - restO)
                      << " posedO=" << glm::length(endpointOf(*pp, false) - posedO)
                      << " posedI=" << glm::length(endpointOf(*pp, true) - posedI)
                      << " rpfront=" << endpointOf(*rp,false).x << "," << endpointOf(*rp,false).y << "," << endpointOf(*rp,false).z
                      << " restO=" << restO.x << "," << restO.y << "," << restO.z
                      << " restPathFront=" << def->restPath.front().x << "," << def->restPath.front().y << "," << def->restPath.front().z
                      << "\n";
        }
    }
    check(tendonFollows,
          "tendon endpoints remain attached to articulated bones through shoulder/elbow/spine/knee/ankle poses");

    // Connective-only SDF model Lipschitz, packed parity, normals, memory.
    std::vector<CharacterPrimitive> connective;
    for (const CharacterPrimitive& p : restAll)
        if (p.layer == AnatomicalLayer::Tendon ||
            p.layer == AnatomicalLayer::FasciaSuperficial ||
            p.layer == AnatomicalLayer::FasciaDeep ||
            p.layer == AnatomicalLayer::LigamentCapsule)
            connective.push_back(p);
    CharacterSdfModel model;
    const auto tModel0 = Clock::now();
    model.build(connective);
    const double modelMs = ms(tModel0);
    std::vector<glm::vec4> words;
    CharacterSdfPackedField field;
    const auto tPack0 = Clock::now();
    model.packGpuWords(words, field);
    const double packMs = ms(tPack0);
    const uint32_t mask =
        anatomicalLayerBit(AnatomicalLayer::Tendon) |
        anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
        anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
        anatomicalLayerBit(AnatomicalLayer::LigamentCapsule);
    bool parity = true, lip = true, sdfFinite = true, normalsOk = true;
    for (size_t i = 0; i < connective.size(); i += 17u) {
        const CharacterPrimitive& p = connective[i];
        const glm::vec3 q = p.center + glm::vec3(
            p.radii.x * 0.3f, 0.0f, p.radii.z * 0.2f);
        const float direct = model.evaluate(q, mask);
        const float packed = CharacterSdfModel::evaluatePackedWords(
            words, field, q, mask);
        if (!std::isfinite(direct) || !std::isfinite(packed) ||
            std::abs(direct - packed) > 3.0e-4f)
            parity = false;
        if (!std::isfinite(direct)) sdfFinite = false;
        glm::vec3 n(0.0f);
        if (!model.evaluateNormal(q, n, mask) || !finiteVec3(n) ||
            std::abs(glm::length(n) - 1.0f) > 0.25f)
            normalsOk = false;
        const float step = 0.0008f;
        const glm::vec3 d = glm::normalize(glm::vec3(0.3f, 0.7f, 0.5f));
        const float f0 = model.evaluate(p.center, mask);
        const float f1 = model.evaluate(p.center + d * step, mask);
        if (!std::isfinite(f0) || !std::isfinite(f1) ||
            std::abs(f1 - f0) > step * 1.25f + 3.0e-5f)
            lip = false;
    }
    check(field.valid && model.valid() && parity && sdfFinite && normalsOk,
          "connective SDF model packs GPU words with CPU/GPU parity, finite distances and reliable normals");
    check(lip, "connective tendon/ligament/fascia SDF respects conservative Lipschitz bounds");
    check(words.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "connective tissue field fits the expanded combined-field word budget");

    // Passage clearance: no generic fascia/ligament sheet fills the core of a
    // named anatomical passage (thin retinacula boundaries may border it).
    const auto passages = AnatomicalPassageCatalogue::createDefaultHuman();
    std::vector<CharacterPrimitive> nonTendonConnective;
    for (const CharacterPrimitive& p : restAll)
        if (p.layer == AnatomicalLayer::FasciaSuperficial ||
            p.layer == AnatomicalLayer::FasciaDeep ||
            p.layer == AnatomicalLayer::LigamentCapsule)
            nonTendonConnective.push_back(p);
    CharacterSdfModel passageModel;
    passageModel.build(nonTendonConnective);
    bool passagesClear = true;
    for (const AnatomicalPassage& passage : passages) {
        const float d = passageModel.evaluate(passage.center,
            anatomicalLayerBit(AnatomicalLayer::FasciaSuperficial) |
            anatomicalLayerBit(AnatomicalLayer::FasciaDeep) |
            anatomicalLayerBit(AnatomicalLayer::LigamentCapsule));
        if (!std::isfinite(d) || d < -0.004f) {
            passagesClear = false;
            std::cout << "PASSAGE BLOCKED " << passage.id << " d=" << d << "\n";
        }
    }
    check(passagesClear,
          "carpal/cubital/retinacular/axillary/inguinal/femoral/adductor/popliteal/tarsal/plantar passages remain clear of generic connective fill");

    // Deformer timing and memory of complete posed field.
    CharacterAnatomyDeformer deformer;
    deformer.configure(skeleton, profile);
    const auto tDef0 = Clock::now();
    deformer.update(pose, nullptr, 0.0f, 0.0f, true);
    const double deformerMs = ms(tDef0);
    CharacterSdfModel fullModel;
    fullModel.build(deformer.primitives());
    std::vector<glm::vec4> fullWords;
    CharacterSdfPackedField fullField;
    fullModel.packGpuWords(fullWords, fullField);
    check(fullField.valid &&
              fullWords.size() * sizeof(glm::vec4) < 4u * 1024u * 1024u,
          "complete padded anatomy field fits expanded 4 MiB / 262,144-vec4 capacity (" +
              std::to_string(fullWords.size()) + " words)");

    const auto tEval0 = Clock::now();
    double acc = 0.0;
    const int iters = 8;
    for (int r = 0; r < iters; ++r)
        for (size_t i = 0; i < connective.size(); i += 13u)
            acc += model.evaluate(connective[i].center, mask);
    const double evalUs = ms(tEval0) * 1000.0 /
        (static_cast<double>(iters) *
         static_cast<double>((connective.size() + 12u) / 13u));
    check(std::isfinite(acc) && evalUs > 0.0,
          "connective SDF query timing measured");

    std::cout << "[ConnectiveTissueBenchmark] tendons=" << tendons.size()
              << " fasciaLigaments=" << fascia.size()
              << " connectivePrimitives=" << connective.size()
              << " tendonPrims=" << tendonPrims
              << " fasciaPrims=" << fasciaPrims
              << " ligamentPrims=" << ligamentPrims
              << " packedWords=" << words.size()
              << " packedBytes=" << words.size() * sizeof(glm::vec4)
              << " fullWords=" << fullWords.size()
              << " fullBytes=" << fullWords.size() * sizeof(glm::vec4)
              << " catalogueAvgMs=" << catalogueMs
              << " buildAllAvgMs=" << buildMs
              << " connectiveModelMs=" << modelMs
              << " packMs=" << packMs
              << " deformerUpdateMs=" << deformerMs
              << " sdfQueryUs=" << evalUs << "\n";
}

int main() {
    testInventories();
    testGeometryDeformationPassagesAndPerformance();
    std::cout << "human_connective_tissue_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
