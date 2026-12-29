#pragma once

#include <string>

#include "src/core/voice/formant/FormantPhonemeParams.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"

// Editable initial acoustic table for the 39 General American English
// phonemes emitted by the English phoneme frontend. Behaviour lives in the
// matching .cpp table; callers receive a const reference to static data.
class EnglishFormantTable {
public:
    static const FormantPhonemeParams& params(EnglishPhoneme phoneme);
    static bool validate(std::string* error = nullptr);
};
