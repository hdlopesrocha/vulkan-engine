#pragma once

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/tract/ArticulatoryTarget.hpp"

// Project-authored General American English articulatory targets for all 39
// phonemes, plus diphthong end targets. Units are defined in
// ArticulatoryTarget.hpp; these are engineering/linguistic starting targets,
// not measured subject data.
class ArticulatoryTable {
public:
    static ArticulatoryTarget target(EnglishPhoneme phoneme);
    static ArticulatoryTarget diphthongEnd(EnglishPhoneme phoneme);
    static bool isDiphthong(EnglishPhoneme phoneme);
    static bool validate();
};
