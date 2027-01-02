#pragma once

#include <cstdint>

#include "src/core/character/AnatomicalLayer.hpp"

// Anatomy visualization mode. Each mode selects a layer mask; region
// visibility and per-layer toggles are applied on top by the controller.
enum class CharacterVisualizationMode : uint32_t {
    Complete = 0,
    Skeleton,
    Muscles,
    Tendons,
    Fascia,
    Fat,
    Skin,
    Facial,
    Hand,
    Foot,
    Sdf,
    SdfNormals,
    Octree,
    Lod,
    JointDeformation,
    DeepMuscles,
    SuperficialMuscles,
    Regions,
    SkinAlbedo,
    SkinPores,
    SkinNormals,
    SkinRoughness,
    SkinPigmentation,
    SkinSss,
    SkinRegions,
    Dentition,
    DentalEnamel,
    DentalDentin,
    DentalPulp,
    DentalCementum,
    DentalLigament,
    Brain,
    Skull,
    Spine,
    RibCage,
    ShoulderGirdle,
    Pelvis,
    SkullAndBrain,
    // Integrated external/internal inspection modes (appended to preserve the
    // stable indices of all existing modes). SkinSkeleton/SkinMuscles render
    // a visualization-only anterior cutaway in the controller so the internal
    // skeleton/musculature is visible through the otherwise continuous skin.
    SkinSkeleton,
    SkinMuscles,
    MusclesSkeleton,
    // Muscular system inspection modes appended after the integration modes.
    IntermediateMuscles,
    MuscleOriginsInsertions,
    MuscleFibers,
    MuscleLeftRight,
    MuscleContraction,
    // Connective tissue inspection modes (Task 12).
    Ligaments,
    Aponeuroses,
    DeepFascia,
    SuperficialFascia,
    ConnectiveTissue,
    ConnectiveAttachments,
    ConnectiveLeftRight,
    ConnectiveIsolation,
    // Task 13 integumentary / adipose inspection modes.
    SuperficialAdipose,
    DeepAdipose,
    DermisLayers,
    EpidermisLayers,
    SkinAppendages,
    AdiposeOnly,
    SkinOnly,
    SkinCrossSection,
    // Task 14 cardiopulmonary / vascular inspection modes.
    Cardiopulmonary,
    HeartOnly,
    HeartExternal,
    HeartChambers,
    HeartValves,
    HeartLayers,
    HeartConduction,
    CoronaryArteries,
    CoronaryVeins,
    CoronaryCirculation,
    PulmonaryCirculation,
    SystemicArteries,
    SystemicVeins,
    LungsOnly,
    LungLobes,
    BronchialTree,
    AlveoliInspection,
    PleuraPericardium,
    CardiopulmonaryCrossSection,
    Circulation,
    // Task 15 digestive system inspection modes.
    Digestive,
    DigestiveOralCavity,
    DigestiveTongue,
    DigestiveTeeth,
    DigestiveSalivaryGlands,
    DigestivePharynxEsophagus,
    DigestiveStomach,
    DigestiveSmallIntestine,
    DigestiveLargeIntestine,
    DigestiveLiver,
    DigestiveBiliary,
    DigestivePancreas,
    DigestivePeritoneumMesentery,
    DigestiveTractOnly,
    DigestiveAccessoryOrgans,
    DigestiveInternalLumens,
    DigestiveProcess,
    DigestiveCrossSection,
    // Task 05 vertebral column inspection modes.
    VertebralColumn,
    VertebralCervical,
    VertebralThoracic,
    VertebralLumbar,
    VertebralSacrumCoccyx,
    VertebralDiscs,
    VertebralForamina,
    VertebralCanal,
    FacetJoints,
    SpinalLigaments,
    VertebralCrossSection,
    VertebralContext,
    // Task 06 thoracic cage inspection modes.
    ThoracicCage,
    ThoracicRibs,
    ThoracicTrueRibs,
    ThoracicFalseRibs,
    ThoracicFloatingRibs,
    CostalCartilages,
    Sternum,
    ThoracicArticulations,
    ThoracicLigaments,
    ThoracicCrossSection,
    ThoracicContext,
    // Task 07 pelvic girdle inspection modes.
    PelvicGirdle,
    PelvicLeftHipBone,
    PelvicRightHipBone,
    PelvicIlium,
    PelvicIschium,
    PelvicPubis,
    PelvicAcetabula,
    PelvicObturatorForamina,
    SacroiliacJoints,
    PubicSymphysis,
    PelvicLigaments,
    PelvicFloor,
    PelvicInlet,
    PelvicOutlet,
    PelvicCrossSection,
    // Task 04 shoulder girdle inspection modes.
    ShoulderGirdleComplete,
    ShoulderLeft,
    ShoulderRight,
    Clavicles,
    Scapulae,
    ScapularAnterior,
    ScapularPosterior,
    ScapularSpine,
    Acromion,
    Coracoid,
    Glenoid,
    SternoclavicularJoints,
    AcromioclavicularJoints,
    GlenohumeralJoints,
    CoracoclavicularLigaments,
    GlenohumeralLigaments,
    ShoulderRotatorCuff,
    Scapulothoracic,
    ShoulderLandmarks,
    ShoulderLodComparison,
    // Task 08 upper limb and hand inspection modes.
    UpperLimbsComplete,
    UpperLimbLeft,
    UpperLimbRight,
    Humeri,
    RadiusUlna,
    ElbowJoints,
    RadioulnarJoints,
    Carpals,
    WristJoints,
    Metacarpals,
    Phalanges,
    Thumb,
    FingerJoints,
    ForearmFlexors,
    ForearmExtensors,
    IntrinsicHandMuscles,
    HandTendonsRetinacula,
    CarpalTunnel,
    UpperLimbLigamentsFascia,
    UpperLimbLandmarks,
    UpperLimbArticulation,
    UpperLimbLodComparison,
    // Task 09 lower limb and foot inspection modes.
    LowerLimbsComplete,
    LowerLimbLeft,
    LowerLimbRight,
    Femora,
    PatellaeKnees,
    TibiaeFibulae,
    AnkleJoints,
    TarsalBones,
    Metatarsals,
    PhalangesToes,
    HipJoints,
    KneeJoints,
    AnkleArticulation,
    FootArches,
    FootPlantar,
    FootDorsal,
    LowerLimbLigamentsFascia,
    LowerLimbMuscleAttachments,
    LowerLimbTendons,
    LowerLimbLodComparison,
    LowerLimbCrossSection,
    // Task 04 dermatological pigmentation diagnostic modes appended to keep
    // every existing mode id stable; shader inspection ids 8..11.
    SkinEumelanin,
    SkinPheomelanin,
    SkinBlood,
    SkinCarotenoid,
    // Task 05 hair diagnostics appended to preserve every existing id.
    HairDensity,
    HairDirection,
    HairRoots,
    HairPigment,
    HairlineCoverage,
    HairLod,
    Count
};

inline constexpr size_t kCharacterVisualizationModeCount =
    static_cast<size_t>(CharacterVisualizationMode::Count);

const char* characterVisualizationModeKey(CharacterVisualizationMode mode);
const char* characterVisualizationModeDisplayName(
    CharacterVisualizationMode mode);
bool characterVisualizationModeFromKey(const char* key,
                                       CharacterVisualizationMode& out);
uint64_t characterVisualizationLayerMask(CharacterVisualizationMode mode);
// Compact shader inspection id: 0 = normal shaded skin, 1..7 = the original
// SkinAlbedo..SkinRegions diagnostic modes, 8..11 = task-04 chromophore modes
// (eumelanin, pheomelanin, blood oxy/deoxy, carotenoid).
// Mode-specific bone subset filter for regional skeletal inspection modes
// (Skull/Spine/RibCage/ShoulderGirdle/Pelvis); other modes allow every bone.
bool characterVisualizationBoneAllowed(CharacterVisualizationMode mode,
                                       uint32_t boneId);
bool characterVisualizationIsVertebralMode(CharacterVisualizationMode mode);
bool characterVisualizationIsThoracicMode(CharacterVisualizationMode mode);
bool characterVisualizationIsPelvicMode(CharacterVisualizationMode mode);
bool characterVisualizationIsShoulderMode(CharacterVisualizationMode mode);
bool characterVisualizationIsUpperLimbMode(CharacterVisualizationMode mode);
bool characterVisualizationIsLowerLimbMode(CharacterVisualizationMode mode);
uint32_t characterVisualizationSkinInspectionMode(
    CharacterVisualizationMode mode);
// Compact hair diagnostic id: 1 density, 2 fibre direction, 3 root placement,
// 4 hair pigment, 5 hairline coverage, 6 LOD; 0 = normal shaded hair.
uint32_t characterVisualizationHairInspectionMode(
    CharacterVisualizationMode mode);
inline bool characterVisualizationShowsLayer(CharacterVisualizationMode mode,
                                             AnatomicalLayer layer) {
    return (characterVisualizationLayerMask(mode) & anatomicalLayerBit(layer)) != 0u;
}
