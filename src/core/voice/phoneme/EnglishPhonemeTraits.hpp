#pragma once

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeFeatures.hpp"

// Static feature lookup for the stable English phoneme inventory.
class EnglishPhonemeTraits {
public:
    static EnglishPhonemeFeatures features(EnglishPhoneme phoneme);
};
