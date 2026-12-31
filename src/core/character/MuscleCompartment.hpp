#pragma once

#include <cstdint>

// Anatomical compartment / functional group of a skeletal muscle. Compartments
// are finer than CharacterRegion (for example the forearm flexor and extensor
// compartments share one CharacterRegion) and are used for validation, layer
// organization and visualization filtering.
enum class MuscleCompartment : uint32_t {
    Scalp = 0,
    FacialExpression,
    Mastication,
    Suboccipital,
    AnteriorNeck,
    LateralNeck,
    PosteriorNeck,
    Suprahyoid,
    Infrahyoid,
    Pectoral,
    ThoracicWall,
    Respiration,
    SuperficialBack,
    IntermediateBack,
    DeepBack,
    AnteriorAbdominal,
    LateralAbdominal,
    PosteriorAbdominal,
    Shoulder,
    RotatorCuff,
    AnteriorArm,
    PosteriorArm,
    AnteriorForearmSuperficial,
    AnteriorForearmDeep,
    LateralForearm,
    PosteriorForearmSuperficial,
    PosteriorForearmDeep,
    Thenar,
    Hypothenar,
    IntrinsicHand,
    Gluteal,
    DeepGluteal,
    AnteriorThigh,
    MedialThigh,
    PosteriorThigh,
    Popliteal,
    AnteriorLeg,
    LateralLeg,
    SuperficialPosteriorLeg,
    DeepPosteriorLeg,
    DorsalFoot,
    PlantarFoot,
    PelvicFloor,
    Count
};

const char* muscleCompartmentName(MuscleCompartment compartment);
