#pragma once

#include <cstdint>

// Language/dialect selector for phonetic frontends. Values are stable and
// extensible; only General American English is implemented in this phase.
enum class SpeechDialect : uint16_t {
    GeneralAmericanEnglish = 0,
    // Reserved for future language modules: BritishEnglish, EuropeanPortuguese,
    // French. Do not renumber existing values.
};

const char* speechDialectKey(SpeechDialect dialect);
bool speechDialectFromKey(const char* key, SpeechDialect& out);
