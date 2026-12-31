#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Semantic sub-part tags stored in CharacterPrimitive::surfaceSubId for the
// Task 07 pelvic-girdle inspection filters and validation contracts. Values
// are intentionally small so the packed GPU word preserves them exactly.
enum class PelvicPart : uint32_t {
    None = 0,
    IliumWing = 1,
    IliumCrest = 2,
    IliumSpine = 3,
    IliumAuricular = 4,
    IliumBody = 5,
    IliumAcetabulum = 6,
    IliumAcetabulumCut = 7,
    IliumBrim = 8,
    IschiumBody = 20,
    IschiumTuberosity = 21,
    IschiumSpine = 22,
    IschiumRamus = 23,
    IschiumAcetabulum = 24,
    PubisBody = 40,
    PubisSuperiorRamus = 41,
    PubisInferiorRamus = 42,
    PubisCrest = 43,
    PubisTubercle = 44,
    PubisPecten = 45,
    PubisSymphysisSurface = 46,
    PubisAcetabulum = 47,
    SymphysisDisc = 60,
    SacroiliacDisc = 61
};

// Task 07 complete analytical-SDF pelvic girdle builder: bilateral os coxae
// with coherent ilium/ischium/pubis regions, curved flared iliac wings,
// crests/spines/auricular/tuberosity/brim landmarks, ischial spines and
// tuberosities, pubic bodies/crests/tubercles/pecten/symphyseal surfaces,
// two concave acetabula (subtractive cup + notch, rim contributions), two
// open obturator foramina enclosed by pubic/ischial rami, fibrocartilaginous
// pubic symphysis and bilateral sacroiliac joint discs. Existing Task 05
// sacrum/coccyx are authoritative and not duplicated by this builder.
class CharacterPelvicGirdleGeometry {
public:
    static std::vector<CharacterPrimitive> build(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile);

    static bool isPelvicGirdlePrimitive(const CharacterPrimitive& primitive);
    static bool isAcetabularPart(const CharacterPrimitive& primitive);
    static bool isSymphysisPart(const CharacterPrimitive& primitive);
};
