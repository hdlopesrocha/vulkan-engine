#include "src/geometry/character/CharacterDigestiveMucosaFilter.hpp"

#include <cstddef>
#include <vector>

#include "src/core/character/DigestiveCatalogue.hpp"
#include "src/geometry/character/CharacterSurfaceGroup.hpp"

bool characterVisualizationDigestiveMucosaAllowed(
    CharacterVisualizationMode mode, uint32_t surfaceGroup) {
    if (surfaceGroup < CharacterSurfaceGroupId::kDigestiveBase) return true;
    static const std::vector<DigestiveStructure> structures =
        DigestiveCatalogue::createDefaultHuman();
    const size_t idx =
        static_cast<size_t>(surfaceGroup - CharacterSurfaceGroupId::kDigestiveBase);
    if (idx >= structures.size()) return true;
    const DigestiveStructure& s = structures[idx];
    using K = DigestiveStructureKind;
    const auto isIntestinalDetail = [&]() {
        return s.kind == K::IntestinalFold || s.kind == K::IntestinalVillus ||
               s.kind == K::IntestinalMicrovillus;
    };
    switch (mode) {
        case CharacterVisualizationMode::DigestiveStomach:
            return s.layer == AnatomicalLayer::Stomach ||
                   s.kind == K::StomachFold || s.kind == K::StomachCurvature;
        case CharacterVisualizationMode::DigestiveSmallIntestine:
        case CharacterVisualizationMode::DigestivePancreas:
            return s.layer == AnatomicalLayer::SmallIntestine ||
                   isIntestinalDetail() ||
                   (mode == CharacterVisualizationMode::DigestivePancreas &&
                    s.layer == AnatomicalLayer::Pancreas);
        case CharacterVisualizationMode::DigestiveLargeIntestine:
            return s.layer == AnatomicalLayer::LargeIntestine;
        case CharacterVisualizationMode::DigestiveBiliary:
            return s.layer == AnatomicalLayer::BiliaryTree;
        case CharacterVisualizationMode::DigestiveTractOnly:
            return s.layer == AnatomicalLayer::OralDigestive ||
                   s.layer == AnatomicalLayer::PharynxEsophagus ||
                   s.layer == AnatomicalLayer::Stomach ||
                   s.layer == AnatomicalLayer::SmallIntestine ||
                   s.layer == AnatomicalLayer::LargeIntestine ||
                   s.kind == K::StomachFold || isIntestinalDetail();
        default:
            return true;
    }
}
