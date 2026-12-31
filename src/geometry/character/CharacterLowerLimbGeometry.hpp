#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Semantic sub-part tags stored in CharacterPrimitive::surfaceSubId for the
// Task 09 lower-limb/foot builders, inspection filters and landmark validation.
enum class LowerLimbPart : uint32_t {
    None = 0,
    FemurHead = 1,
    FemurFovea,
    FemurNeck,
    FemurGreaterTrochanter,
    FemurLesserTrochanter,
    FemurIntertrochantericLine,
    FemurIntertrochantericCrest,
    FemurTrochantericFossa,
    FemurPectinealLine,
    FemurGlutealTuberosity,
    FemurLineaAspera,
    FemurShaft,
    FemurShaftSurface,
    FemurDistalMetaphysis,
    FemurMedialCondyle,
    FemurLateralCondyle,
    FemurEpicondyle,
    FemurPatellarSurface,
    FemurIntercondylarFossa,
    HipJointSoft,
    PatellaBody,
    PatellaBase,
    PatellaApex,
    PatellaAnterior,
    PatellaFacet,
    PatellaCartilage,
    KneeJointSoft,
    MeniscusMedial,
    MeniscusLateral,
    TibiaCondyle,
    TibiaPlateau,
    TibiaEminence,
    TibiaTuberosity,
    TibiaAnteriorCrest,
    TibiaShaft,
    TibiaSolealLine,
    TibiaDistalMetaphysis,
    TibiaMedialMalleolus,
    TibiaPlafond,
    FibulaHead,
    FibulaApex,
    FibulaShaft,
    FibulaInterosseousBorder,
    FibulaLateralMalleolus,
    AnkleJointSoft,
    TalusBody,
    TalusHead,
    TalusNeck,
    TalusTrochlea,
    TalusFacet,
    CalcaneusBody,
    CalcaneusTuberosity,
    SustentaculumTali,
    CalcaneusFacet,
    NavicularBody,
    NavicularTuberosity,
    CuboidBody,
    CuboidTuberosity,
    CuneiformBody,
    CuneiformFacet,
    TarsalJointSoft,
    MetatarsalBase,
    MetatarsalShaft,
    MetatarsalHead,
    FifthMetatarsalTuberosity,
    Sesamoid,
    PhalanxBase,
    PhalanxShaft,
    PhalanxHead,
    DistalPhalanx,
    Hallux,
    FootJointSoft
};

// Task 09 complete analytical-SDF lower limb and foot builder: bilateral
// differentiated femora preserving the Task 07 femoral-head centre/radius,
// patellae, tibiae, fibulae, seven individual tarsals, five metatarsals,
// fourteen phalanges (hallux two) per foot, articular cartilage/menisci and
// foot arches. Geometry is deterministic from CharacterLowerLimbLandmarks.
class CharacterLowerLimbGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    static bool isLowerLimbPrimitive(const CharacterPrimitive& primitive);
    static bool isFemurPrimitive(const CharacterPrimitive& primitive);
    static bool isPatellaPrimitive(const CharacterPrimitive& primitive);
    static bool isTibiaPrimitive(const CharacterPrimitive& primitive);
    static bool isFibulaPrimitive(const CharacterPrimitive& primitive);
    static bool isTarsalPrimitive(const CharacterPrimitive& primitive);
    static bool isMetatarsalPrimitive(const CharacterPrimitive& primitive);
    static bool isFootPhalanxPrimitive(const CharacterPrimitive& primitive);
    static bool isHalluxPrimitive(const CharacterPrimitive& primitive);
    static bool isHipJointPart(const CharacterPrimitive& primitive);
    static bool isKneeJointPart(const CharacterPrimitive& primitive);
    static bool isAnkleJointPart(const CharacterPrimitive& primitive);
    static bool isFootJointSoftTissuePart(const CharacterPrimitive& primitive);
    static bool isLowerLimbJointSoftTissuePart(const CharacterPrimitive& primitive);
};
