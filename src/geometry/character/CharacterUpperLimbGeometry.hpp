#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Semantic sub-part tags stored in CharacterPrimitive::surfaceSubId for the
// Task 08 upper-limb/hand inspection filters and landmark validation.
enum class UpperLimbPart : uint32_t {
    None = 0,
    HumerusHead = 1,
    HumerusAnatomicalNeck,
    HumerusGreaterTubercle,
    HumerusLesserTubercle,
    HumerusIntertubercularGroove,
    HumerusShaft,
    HumerusDeltoidTuberosity,
    HumerusRadialGroove,
    HumerusSupracondylar,
    HumerusEpicondyle,
    HumerusCapitulum,
    HumerusTrochlea,
    HumerusOlecranonFossa,
    HumerusCoronoidFossa,
    HumerusRadialFossa,
    RadiusHead,
    RadiusNeck,
    RadiusTuberosity,
    RadiusShaft,
    RadiusInterosseousBorder,
    RadiusDistalExpansion,
    RadiusUlnarNotch,
    RadiusStyloid,
    RadiusRadiocarpalSurface,
    UlnaOlecranon,
    UlnaTrochlearNotch,
    UlnaCoronoid,
    UlnaRadialNotch,
    UlnaTuberosity,
    UlnaShaft,
    UlnaInterosseousBorder,
    UlnaDistalHead,
    UlnaStyloid,
    ElbowJointSoft,
    RadioulnarJointSoft,
    CarpalScaphoid,
    CarpalLunate,
    CarpalTriquetrum,
    CarpalPisiform,
    CarpalTrapezium,
    CarpalTrapezoid,
    CarpalCapitate,
    CarpalHamate,
    CarpalHook,
    CarpalTubercle,
    CarpalSaddle,
    WristJointSoft,
    Tfcc,
    MetacarpalBase,
    MetacarpalShaft,
    MetacarpalHead,
    PhalanxBase,
    PhalanxShaft,
    PhalanxHead,
    DistalPhalanx,
    HandJointSoft
};

// Task 08 complete analytical-SDF upper limb and hand builder: bilateral
// differentiated humeri (preserving the Task 04 humeral head centre/radius),
// radii, ulnae, elbow/radioulnar articular cartilage, eight individually
// shaped carpals, five metacarpals, fourteen phalanges per hand (thumb two,
// digits 2-5 three each), hand joints and articular cartilage. All geometry is
// generated deterministically from CharacterUpperLimbLandmarks in rest space.
class CharacterUpperLimbGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    static bool isUpperLimbPrimitive(const CharacterPrimitive& primitive);
    static bool isHumerusPrimitive(const CharacterPrimitive& primitive);
    static bool isRadiusPrimitive(const CharacterPrimitive& primitive);
    static bool isUlnaPrimitive(const CharacterPrimitive& primitive);
    static bool isCarpalPrimitive(const CharacterPrimitive& primitive);
    static bool isMetacarpalPrimitive(const CharacterPrimitive& primitive);
    static bool isPhalanxPrimitive(const CharacterPrimitive& primitive);
    static bool isThumbPrimitive(const CharacterPrimitive& primitive);
    static bool isElbowJointPart(const CharacterPrimitive& primitive);
    static bool isWristJointPart(const CharacterPrimitive& primitive);
    static bool isHandJointSoftTissuePart(const CharacterPrimitive& primitive);
    static bool isUpperLimbJointSoftTissuePart(const CharacterPrimitive& primitive);
};
