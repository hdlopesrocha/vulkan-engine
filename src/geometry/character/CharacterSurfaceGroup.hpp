#pragma once

#include <cstdint>

// Stable semantic geometric surface/connectivity groups. A surface group is
// independent of CharacterRegion (which is used for editor visibility and
// independent bone-driven deformation) and independent of tissue layer /
// material style (which are separate composition-domain keys). Primitives in
// the same group may smooth-blend; distinct groups remain hard-separated.
struct CharacterSurfaceGroupId {
    static constexpr uint32_t kLegacyLayer = 0u;  // legacy templates: group by layer

    // Continuous soft-tissue layers.
    static constexpr uint32_t kSkinBody = 1u;
    static constexpr uint32_t kSkinDermis = 2u;
    static constexpr uint32_t kSubcutaneousFat = 3u;
    static constexpr uint32_t kVisceralFat = 4u;
    static constexpr uint32_t kDeepSubcutaneousFat = 36u;
    static constexpr uint32_t kAdiposeSeptum = 37u;
    static constexpr uint32_t kDermisPapillary = 38u;
    static constexpr uint32_t kDermisReticular = 39u;
    static constexpr uint32_t kEpidermisStrata = 40u;
    static constexpr uint32_t kSkinAppendage = 41u;

    // Facial / cranium connected structures.
    static constexpr uint32_t kMucosaLip = 5u;
    static constexpr uint32_t kFacialCartilage = 6u;
    static constexpr uint32_t kFacialFat = 7u;
    static constexpr uint32_t kEarLeft = 8u;
    static constexpr uint32_t kEarRight = 9u;

    // Eye components per side (sclera/iris/pupil/cornea are also
    // style-separated by the composition domain key).
    static constexpr uint32_t kEyeLeft = 10u;
    static constexpr uint32_t kEyeRight = 11u;

    // Teeth/gums arch domains and tongue.
    static constexpr uint32_t kUpperDentalArch = 12u;
    static constexpr uint32_t kLowerDentalArch = 13u;
    static constexpr uint32_t kTongue = 14u;
    static constexpr uint32_t kGumsUpper = 15u;
    static constexpr uint32_t kGumsLower = 16u;

    // Hair/clothing.
    static constexpr uint32_t kHairScalp = 17u;
    static constexpr uint32_t kHairBrowLeft = 18u;
    static constexpr uint32_t kHairBrowRight = 19u;
    static constexpr uint32_t kLipUpper = 20u;
    static constexpr uint32_t kLipLower = 21u;
    static constexpr uint32_t kMucosaEye = 22u;
    static constexpr uint32_t kHairLashLeft = 23u;
    static constexpr uint32_t kHairLashRight = 24u;

    // Facial cavity linings (visible through CSG-carved nostril, oral and
    // external auditory openings).
    static constexpr uint32_t kNasalVestibule = 25u;
    static constexpr uint32_t kOralCavity = 26u;
    static constexpr uint32_t kEarCanalLeft = 27u;
    static constexpr uint32_t kEarCanalRight = 28u;

    // Range bases for per-structure / per-digit domains.
    // Ranges are spaced for the expanded anatomical catalogues (237 bones,
    // 358 muscles, 150 tendons, 282 fascia/ligament structures) so no two
    // tissue catalogues collide.
    static constexpr uint32_t kBoneBase = 100u;       // + bone index (237)
    static constexpr uint32_t kMuscleBase = 400u;     // + catalogue index (358)
    static constexpr uint32_t kTendonBase = 800u;     // + catalogue index (150)
    static constexpr uint32_t kFasciaBase = 1000u;    // + catalogue index (282)
    static constexpr uint32_t kLigamentBase = 1400u;  // + structure index (282)
    static constexpr uint32_t kNailBase = 1800u;      // fingers: + side*5 + digit
    static constexpr uint32_t kNailFootBase = 1810u;  // toes: + side*5 + digit
    static constexpr uint32_t kHandFasciaBase = 1900u;  // + side
    static constexpr uint32_t kFootFasciaBase = 1910u;  // + side
    static constexpr uint32_t kFacialFatBase = 1950u;   // + region

    // Task 14 cardiopulmonary / vascular structure groups.
    static constexpr uint32_t kCardiopulmonaryBase = 4000u;
    static constexpr uint32_t kCirculationFlow = 3900u;

    // Task 15 digestive / accessory-organ / mesenteric structure groups.
    static constexpr uint32_t kDigestiveBase = 5000u;

    // Static body-detail tendon/muscle/fascia/ligament primitives created
    // before the dynamic catalogue keep their own domain so they never merge
    // with dynamic catalogue index 0.
    static constexpr uint32_t kStaticTendon = 2000u;
    static constexpr uint32_t kStaticMuscle = 2001u;
    static constexpr uint32_t kStaticFascia = 2002u;
    static constexpr uint32_t kStaticLigament = 2003u;

    // Internal cranial/brain structure domains.
    static constexpr uint32_t kBrainCerebrum = 3000u;
    static constexpr uint32_t kBrainCerebellum = 3010u;
    static constexpr uint32_t kBrainBrainstem = 3020u;
    // Continuous adult craniofacial shell: cranial vault and facial bones
    // share one smooth-union domain so plate-like frontal/parietal/temporal/
    // occipital/zygomatic/maxillary primitives form one skull surface. The
    // mandible and ossicles remain in their own groups for articulation and
    // bone-identity filtering.
    static constexpr uint32_t kSkullBone = 3021u;
    // Task 02: internal craniofacial detail (nasal conchae, ethmoid
    // cribriform, medial orbital wall plates and concave posterior orbital
    // walls) evaluated in a separate hard-min domain so the kSkullBone
    // cranial-cavity and nasal-passage subtractions do not erase them.
    static constexpr uint32_t kSkullInternal = 3022u;

    static constexpr uint32_t bone(uint32_t boneIndex) {
        return kBoneBase + boneIndex;
    }
    static constexpr uint32_t muscle(uint32_t muscleIndex) {
        return kMuscleBase + muscleIndex;
    }
    static constexpr uint32_t tendon(uint32_t tendonIndex) {
        return kTendonBase + tendonIndex;
    }
    static constexpr uint32_t fascia(uint32_t fasciaIndex) {
        return kFasciaBase + fasciaIndex;
    }
    static constexpr uint32_t ligament(uint32_t index) {
        return kLigamentBase + index;
    }
    static constexpr uint32_t nail(bool left, int digit) {
        return kNailBase + (left ? 0u : 5u) + static_cast<uint32_t>(digit);
    }
    static constexpr uint32_t nailToe(bool left, int digit) {
        return kNailFootBase + (left ? 0u : 5u) + static_cast<uint32_t>(digit);
    }
};
