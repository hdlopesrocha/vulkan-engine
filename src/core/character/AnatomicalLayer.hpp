#pragma once

#include <cstddef>
#include <cstdint>

// Tissue layer of every anatomical primitive. Layers are evaluated as
// distinct SDF subfields: smooth blending happens inside one layer, hard
// minimum between layers, so tissue boundaries stay visually crisp.
enum class AnatomicalLayer : uint32_t {
    Bone = 0,
    Muscle,
    Tendon,
    FasciaSuperficial,
    FasciaDeep,
    LigamentCapsule,
    SubcutaneousFat,
    VisceralFat,
    SkinEpidermis,
    SkinDermis,
    FacialFatCartilage,
    Eye,
    TeethGums,
    Nails,
    HairClothing,
    Brain,
    DentalEnamel,
    DentalDentin,
    DentalPulp,
    DentalCementum,
    DentalLigament,
    // Task 13 integumentary / adipose strata (appended to preserve all
    // existing layer indices and masks).
    DeepSubcutaneousFat,
    AdiposeSeptum,
    SkinDermisPapillary,
    SkinDermisReticular,
    EpidermisBasale,
    EpidermisSpinosum,
    EpidermisGranulosum,
    EpidermisLucidum,
    EpidermisCorneum,
    SkinAppendage,
    // Task 14 cardiopulmonary / vascular layers (append to preserve indices).
    TracheaBronchi,
    Bronchioles,
    Alveoli,
    LungParenchyma,
    Pleura,
    HeartMyocardium,
    HeartEndocardium,
    HeartEpicardium,
    Pericardium,
    HeartValve,
    HeartConduction,
    CoronaryArtery,
    CoronaryVein,
    PulmonaryArtery,
    PulmonaryVein,
    SystemicArtery,
    SystemicVein,
    CirculationFlow,
    // Task 15 digestive system layers (append to preserve all indices/masks).
    OralDigestive,
    SalivaryGlands,
    PharynxEsophagus,
    Stomach,
    SmallIntestine,
    LargeIntestine,
    Liver,
    BiliaryTree,
    Pancreas,
    PeritoneumMesentery,
    DigestiveMucosa,
    DigestiveFlow,
    PeritoneumParietal,
    Count
};

inline constexpr size_t kAnatomicalLayerCount =
    static_cast<size_t>(AnatomicalLayer::Count);
inline constexpr uint64_t kAllAnatomicalLayersMask =
    (uint64_t{1} << kAnatomicalLayerCount) - uint64_t{1};

const char* anatomicalLayerKey(AnatomicalLayer layer);
const char* anatomicalLayerDisplayName(AnatomicalLayer layer);
bool anatomicalLayerFromKey(const char* key, AnatomicalLayer& out);
inline constexpr uint64_t anatomicalLayerBit(AnatomicalLayer layer) {
    return uint64_t{1} << static_cast<uint32_t>(layer);
}
