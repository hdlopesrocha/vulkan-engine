# English Phoneme Frontend API

## Facade
- `class EnglishPhonemeEngine`
  - `static bool analyze(const std::string& text, EnglishPronunciationPlan& out, std::string* error = nullptr)`
  - `static bool analyze(const std::string& text, SpeechDialect dialect, EnglishPronunciationPlan& out, std::string* error = nullptr)`

## Dialect / inventory
- `enum class SpeechDialect : uint16_t { GeneralAmericanEnglish = 0 }`;
  `speechDialectKey`, `speechDialectFromKey`.
- `enum class EnglishPhoneme : uint16_t { AA=0, AE, AH, AO, AW, AY, EH, ER, EY, IH, IY, OW, OY, UH, UW, P, B, T, D, K, G, CH, JH, F, V, TH, DH, S, Z, SH, ZH, HH, M, N, NG, L, R, W, Y, Count }` (39 symbols);
  `kEnglishPhonemeCount`, `kEnglishVowelCount`, `englishPhonemeKey`, `englishPhonemeFromKey`, `englishPhonemeIsValid/IsVowel/IsConsonant/IsVoiced`.
- `enum class PhonemeManner : uint8_t { Vowel, Plosive, Affricate, Fricative, Nasal, Liquid, Glide, Count }`; `phonemeMannerKey`.
- `struct EnglishPhonemeFeatures`; `class EnglishPhonemeTraits { static EnglishPhonemeFeatures features(EnglishPhoneme); }`.
- `enum class PhonemeStress : uint8_t { None=0, Secondary=1, Primary=2 }`; `phonemeStressKey`, `phonemeStressFromDigit`, `phonemeStressToDigit`.

## Tokens / normalization
- `enum class SpeechTokenKind : uint8_t { Word, Contraction, Possessive, Number, Abbreviation, Clitic, Punctuation, Symbol, Unsupported, Count }`; `speechTokenKindKey`.
- `enum class EnglishBoundaryKind : uint8_t { Word, Comma, Clause, Sentence, Question, Exclamation, Count }`; `englishBoundaryKindKey`, `englishBoundaryIsSentence`.
- `struct EnglishToken { original, normalized, kind, beginByte, endByte, sentenceIndex, pronunciationHint; bool isWordLike() const; }`.
- `struct EnglishBoundaryMarker { kind, tokenIndex, wordIndex, phonemeIndex, pauseSeconds, sentenceEnd; bool isSentenceEnd() const; }`.
- `struct EnglishDiagnostic { code, token, message, offset; }`.
- `struct EnglishNormalizedText { dialect, originalText, spokenText, tokens, boundaries, diagnostics; bool hasWords() const; std::size_t wordTokenCount() const; }`.
- `class EnglishNormalizer`: `static bool normalize(text, out, error=nullptr)`, `static bool normalize(text, dialect, out, error=nullptr)`.

## Pronunciation / syllables
- `struct EnglishSyllable { startPhoneme, phonemeCount, stress; endPhoneme() const; }`.
- `enum class EnglishPronunciationSource : uint8_t { ExceptionLexicon, RuleG2p, NumberExpansion, CliticRule, Count }`; `englishPronunciationSourceKey`.
- `struct EnglishWordPronunciation { word, tokenIndex, startPhoneme, source, uncertain, possessiveClitic, phonemes, stress, syllables; uint32_t stressPattern() const; }`.
- `class EnglishExceptionLexicon`: `static bool lookup(word, phonemes, stress)`, `static bool contains(word)`, `static std::size_t size()`, `static bool parseKeys(keys, phonemes, stress)`.
- `class EnglishSyllabifier`: `static void syllabify(phonemes, stress, out)`.
- `class EnglishG2p`: `bool phonemizeToken(token, previousPhonemes, out, diagnostics) const`, `bool phonemizeWord(word, out, diagnostics) const`.
- `struct EnglishPronunciationPlan { dialect, originalText, spokenText, tokens, words, phonemes, stress, boundaries, diagnostics; bool hasWords() const; bool hasDiagnostic(code) const; std::size_t diagnosticCount(code) const; std::string phonemeKey(int index) const; }`.

## Diagnostics codes
`rule_g2p_fallback`, `unsupported_token`, `unsupported_symbol`, `unsupported_character`, `invalid_utf8`, `numeric_leading_zero`, `numeric_overflow`, `numeric_year_default_cardinal`, `malformed_ordinal`, `ambiguous_abbreviation`, `apostrophe_stripped`.
