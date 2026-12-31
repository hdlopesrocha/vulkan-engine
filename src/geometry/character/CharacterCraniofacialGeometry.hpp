#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Semantic sub-part tags stored in CharacterPrimitive::surfaceSubId for the
// Task 02 craniofacial inspection, cavity probes and isolation tests.
enum class SkullPart : uint32_t {
    None = 0,
    VaultCore,
    VaultPlate,
    CranialCavityCut,
    FrontalSquama,
    BrowRidge,
    OrbitRim,
    OrbitCavityCut,
    OrbitApexCut,
    OpticCanalCut,
    NasalBone,
    NasalApertureCut,
    NasalPassageCut,
    NasalConcha,
    NasalSeptum,
    EthmoidCribriform,
    MaxillaBody,
    MaxillaProcess,
    AlveolarProcess,
    HardPalate,
    InfraorbitalForamenCut,
    ZygomaticBody,
    ZygomaticArch,
    TemporalSquama,
    MastoidProcess,
    StyloidProcess,
    ExternalAcousticMeatusCut,
    MandibularFossa,
    SphenoidBody,
    SphenoidWing,
    PterygoidProcess,
    OccipitalSquama,
    OccipitalCondyle,
    BasilarPart,
    ForamenMagnumCut,
    MandibleBody,
    MandibleRamus,
    MandibleChin,
    MandibleCondyle,
    MandibleCoronoid,
    MandibleNotch,
    MandibleAlveolar,
    MentalForamenCut,
    MandibularForamenCut,
    HyoidBody,
    HyoidHorn,
    OssicleMalleus,
    OssicleIncus,
    OssicleStapes
};

// Task 02 complete analytical-SDF craniofacial builder. Reconstructs the
// craniofacial shell, genuine orbital/nasal/basicranial cavities, temporal
// processes/zysmotic arches, mandible, hyoid and auditory ossicles in morphed
// skeleton rest space using the existing primitive kinds, subtractive CSG and
// controlled smooth unions. All craniofacial shell bones retain the shared
// kSkullBone smooth-union domain and their stable per-bone CharacterBoneId
// values. Internal craniofacial details (nasal conchae, ethmoid cribriform,
// medial orbital wall plates and concave posterior orbital/sphenoid wall
// plates) live in the separate hard-min kSkullInternal domain so the large
// cranial-cavity and nasal-passage subtractions do not erase them. Mandible,
// hyoid and ossicles remain in their own bone groups for independent
// articulation and identity.
class CharacterCraniofacialGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    static bool isSkullPart(const CharacterPrimitive& primitive);
    static bool isCranialFacialPrimitive(const CharacterPrimitive& primitive);
    static bool isOrbitPart(const CharacterPrimitive& primitive);
    static bool isNasalPart(const CharacterPrimitive& primitive);
    static bool isBasicranialPart(const CharacterPrimitive& primitive);
    static bool isMandiblePart(const CharacterPrimitive& primitive);
    static bool isHyoidOrOssiclePrimitive(const CharacterPrimitive& primitive);
};
