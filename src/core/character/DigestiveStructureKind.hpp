#pragma once

#include <cstddef>
#include <cstdint>

// Functional classification of a digestive-tract / accessory-organ structure
// in the Task 15 anatomical catalogue.
enum class DigestiveStructureKind : uint32_t {
    MouthStructure = 0,
    PalateStructure,
    TongueRegion,
    ToothGroup,
    Gingiva,
    SalivaryGland,
    SalivaryDuct,
    PharynxRegion,
    PharyngealConstrictor,
    EsophagusSegment,
    Sphincter,
    GastroesophagealJunction,
    StomachRegion,
    StomachCurvature,
    StomachFold,
    StomachOutlet,
    SmallIntestineSegment,
    SmallIntestineFlexure,
    IntestinalFold,
    IntestinalVillus,
    IntestinalMicrovillus,
    IleocecalJunction,
    LargeIntestineSegment,
    ColonFlexure,
    Appendix,
    RectumAnalCanal,
    AnalSphincter,
    Haustrum,
    TaeniaColi,
    EpiploicAppendage,
    LiverLobe,
    LiverSurface,
    LiverLandmark,
    HepaticLobule,
    HepaticDuct,
    BileDuct,
    GallbladderRegion,
    PancreasRegion,
    PancreaticDuct,
    PeritoneumMembrane,
    Mesentery,
    Omentum,
    PeritonealSpace,
    DigestiveFlowStage,
    Count
};

inline constexpr size_t kDigestiveStructureKindCount =
    static_cast<size_t>(DigestiveStructureKind::Count);

const char* digestiveStructureKindName(DigestiveStructureKind kind);
