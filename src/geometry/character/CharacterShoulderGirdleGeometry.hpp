#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Semantic sub-part tags stored in CharacterPrimitive::surfaceSubId for the
// Task 04 shoulder-girdle inspection filters and validation contracts.
enum class ShoulderPart : uint32_t {
    None = 0,
    ClavicleShaft = 1,
    ClavicleSternalEnd = 2,
    ClavicleAcromialEnd = 3,
    ClavicleConoid = 4,
    ClavicleTrapezoid = 5,
    ClavicleGrooveCut = 6,
    ClavicleCostoclavicularCut = 7,
    SternoclavicularDisc = 8,
    SternoclavicularCartilage = 9,
    SternoclavicularCostal = 10,
    AcromioclavicularDisc = 11,
    AcromioclavicularCartilage = 12,
    ScapularBody = 20,
    ScapularBorder = 21,
    ScapularSpine = 22,
    SupraspinousFossaCut = 23,
    InfraspinousFossaCut = 24,
    SubscapularFossaCut = 25,
    SuprascapularNotchCut = 26,
    Acromion = 27,
    Coracoid = 28,
    CoracoidBase = 29,
    CoracoidTip = 30,
    GlenoidOuter = 31,
    GlenoidCut = 32,
    GlenoidRim = 33,
    GlenoidTubercle = 34,
    GlenoidNeck = 35,
    GlenoidCartilage = 36,
    GlenoidLabrum = 37,
    JointCapsuleRegion = 38
};

// Task 04 complete analytical-SDF shoulder girdle builder: bilateral S-curved
// clavicles with sternal/acromial extremities and surface landmarks, 3D
// scapulae with triangular body/borders/spine/fossae, acromion, curved
// coracoid, concave glenoid and fibrocartilaginous SC/AC/GH joint structures.
// The humeral head and Task 05/06/07 geometry remain authoritative and
// unchanged.
class CharacterShoulderGirdleGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    static bool isShoulderGirdlePrimitive(const CharacterPrimitive& primitive);
    static bool isClaviclePrimitive(const CharacterPrimitive& primitive);
    static bool isScapulaPrimitive(const CharacterPrimitive& primitive);
    static bool isAcromionPart(const CharacterPrimitive& primitive);
    static bool isCoracoidPart(const CharacterPrimitive& primitive);
    static bool isGlenoidPart(const CharacterPrimitive& primitive);
    static bool isGlenoidSoftTissuePart(const CharacterPrimitive& primitive);
    static bool isJointSoftTissuePart(const CharacterPrimitive& primitive);
};
