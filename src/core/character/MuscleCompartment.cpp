#include "src/core/character/MuscleCompartment.hpp"

const char* muscleCompartmentName(MuscleCompartment compartment) {
    switch (compartment) {
        case MuscleCompartment::Scalp: return "scalp";
        case MuscleCompartment::FacialExpression: return "facial-expression";
        case MuscleCompartment::Mastication: return "mastication";
        case MuscleCompartment::Suboccipital: return "suboccipital";
        case MuscleCompartment::AnteriorNeck: return "anterior-neck";
        case MuscleCompartment::LateralNeck: return "lateral-neck";
        case MuscleCompartment::PosteriorNeck: return "posterior-neck";
        case MuscleCompartment::Suprahyoid: return "suprahyoid";
        case MuscleCompartment::Infrahyoid: return "infrahyoid";
        case MuscleCompartment::Pectoral: return "pectoral";
        case MuscleCompartment::ThoracicWall: return "thoracic-wall";
        case MuscleCompartment::Respiration: return "respiration";
        case MuscleCompartment::SuperficialBack: return "superficial-back";
        case MuscleCompartment::IntermediateBack: return "intermediate-back";
        case MuscleCompartment::DeepBack: return "deep-back";
        case MuscleCompartment::AnteriorAbdominal: return "anterior-abdominal";
        case MuscleCompartment::LateralAbdominal: return "lateral-abdominal";
        case MuscleCompartment::PosteriorAbdominal: return "posterior-abdominal";
        case MuscleCompartment::Shoulder: return "shoulder";
        case MuscleCompartment::RotatorCuff: return "rotator-cuff";
        case MuscleCompartment::AnteriorArm: return "anterior-arm";
        case MuscleCompartment::PosteriorArm: return "posterior-arm";
        case MuscleCompartment::AnteriorForearmSuperficial:
            return "anterior-forearm-superficial";
        case MuscleCompartment::AnteriorForearmDeep:
            return "anterior-forearm-deep";
        case MuscleCompartment::LateralForearm: return "lateral-forearm";
        case MuscleCompartment::PosteriorForearmSuperficial:
            return "posterior-forearm-superficial";
        case MuscleCompartment::PosteriorForearmDeep:
            return "posterior-forearm-deep";
        case MuscleCompartment::Thenar: return "thenar";
        case MuscleCompartment::Hypothenar: return "hypothenar";
        case MuscleCompartment::IntrinsicHand: return "intrinsic-hand";
        case MuscleCompartment::Gluteal: return "gluteal";
        case MuscleCompartment::DeepGluteal: return "deep-gluteal";
        case MuscleCompartment::AnteriorThigh: return "anterior-thigh";
        case MuscleCompartment::MedialThigh: return "medial-thigh";
        case MuscleCompartment::PosteriorThigh: return "posterior-thigh";
        case MuscleCompartment::Popliteal: return "popliteal";
        case MuscleCompartment::AnteriorLeg: return "anterior-leg";
        case MuscleCompartment::LateralLeg: return "lateral-leg";
        case MuscleCompartment::SuperficialPosteriorLeg:
            return "superficial-posterior-leg";
        case MuscleCompartment::DeepPosteriorLeg: return "deep-posterior-leg";
        case MuscleCompartment::DorsalFoot: return "dorsal-foot";
        case MuscleCompartment::PlantarFoot: return "plantar-foot";
        case MuscleCompartment::PelvicFloor: return "pelvic-floor";
        case MuscleCompartment::Count: break;
    }
    return "unknown";
}
