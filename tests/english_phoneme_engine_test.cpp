// CPU-only contract test for the original English phoneme frontend.
// No audio synthesis, playback, network, model or external data is used.
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishExceptionLexicon.hpp"
#include "src/core/voice/phoneme/EnglishG2p.hpp"
#include "src/core/voice/phoneme/EnglishNormalizer.hpp"
#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/phoneme/EnglishSyllabifier.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"
#include "src/core/voice/phoneme/SpeechDialect.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::cout << "FAIL: " << message << "\n";
    }
}

std::string wordKeys(const EnglishWordPronunciation& word) {
    std::string out;
    for (std::size_t i = 0; i < word.phonemes.size(); ++i) {
        if (i) out.push_back(' ');
        out += englishPhonemeKey(word.phonemes[i]);
        out += static_cast<char>('0' + phonemeStressToDigit(word.stress[i]));
    }
    return out;
}

std::string wordKeys(const EnglishPronunciationPlan& plan, const std::string& word) {
    for (const EnglishWordPronunciation& w : plan.words)
        if (w.word == word) return wordKeys(w);
    return {};
}

const EnglishWordPronunciation* findWord(const EnglishPronunciationPlan& plan,
                                         const std::string& word) {
    for (const EnglishWordPronunciation& w : plan.words)
        if (w.word == word) return &w;
    return nullptr;
}

bool analyze(const std::string& text, EnglishPronunciationPlan& plan) {
    std::string error;
    const bool ok = EnglishPhonemeEngine::analyze(text, plan, &error);
    if (!ok) std::cout << "analyze failed: " << text << " error=" << error << "\n";
    return ok;
}

void expectWord(const std::string& text, const std::string& word,
                const std::string& expected, const std::string& label) {
    EnglishPronunciationPlan plan;
    check(analyze(text, plan), label + ": analysis succeeds");
    check(wordKeys(plan, word) == expected,
          label + ": " + word + " expected [" + expected + "] got [" +
              wordKeys(plan, word) + "]");
}

}  // namespace

int main() {
    // Inventory, stable IDs, features and parsing.
    {
        check(kEnglishPhonemeCount == 39u, "39 GA phoneme IDs");
        check(static_cast<uint16_t>(EnglishPhoneme::AA) == 0u, "AA stable id 0");
        check(static_cast<uint16_t>(EnglishPhoneme::UW) == 14u, "UW stable id 14");
        check(static_cast<uint16_t>(EnglishPhoneme::P) == 15u, "P stable id 15");
        check(static_cast<uint16_t>(EnglishPhoneme::Y) == 38u, "Y stable id 38");
        check(kEnglishVowelCount == 15u, "15 GA vowels");
        check(englishPhonemeIsVowel(EnglishPhoneme::AA) &&
                  !englishPhonemeIsVowel(EnglishPhoneme::P),
              "vowel predicate");
        check(englishPhonemeIsConsonant(EnglishPhoneme::P) &&
                  !englishPhonemeIsConsonant(EnglishPhoneme::AA),
              "consonant predicate");
        check(englishPhonemeIsVoiced(EnglishPhoneme::B) &&
                  !englishPhonemeIsVoiced(EnglishPhoneme::P),
              "voiced predicate");
        check(std::string(englishPhonemeKey(EnglishPhoneme::SH)) == "SH",
              "phoneme key SH");
        EnglishPhoneme parsed = EnglishPhoneme::AA;
        check(englishPhonemeFromKey("IY", parsed) && parsed == EnglishPhoneme::IY,
              "phoneme from key");
        check(!englishPhonemeFromKey("XX", parsed), "unknown phoneme rejected");
        const EnglishPhonemeFeatures f =
            EnglishPhonemeTraits::features(EnglishPhoneme::R);
        check(f.consonant && f.sonorant && f.rhotic &&
                  f.manner == PhonemeManner::Liquid,
              "R features");
        const EnglishPhonemeFeatures v =
            EnglishPhonemeTraits::features(EnglishPhoneme::AY);
        check(v.vowel && v.diphthong && v.low, "AY features");
        check(EnglishExceptionLexicon::size() >= 150u,
              "exception lexicon is populated");
        check(EnglishExceptionLexicon::contains("the") &&
                  EnglishExceptionLexicon::contains("THE"),
              "exception lexicon case-insensitive");
        std::vector<EnglishPhoneme> ph;
        std::vector<PhonemeStress> st;
        check(EnglishExceptionLexicon::parseKeys("S T R IY1 T", ph, st) &&
                  ph.size() == 5u && st[3] == PhonemeStress::Primary,
              "lexicon key parser");
        check(!EnglishExceptionLexicon::parseKeys("S T IY", ph, st),
              "vowel without stress digit rejected by parser");
        check(!EnglishExceptionLexicon::parseKeys("P1", ph, st),
              "consonant with stress digit rejected by parser");
        check(std::string(speechDialectKey(SpeechDialect::GeneralAmericanEnglish)) ==
                  "en-GA",
              "dialect key");
        SpeechDialect dialect = SpeechDialect::GeneralAmericanEnglish;
        check(speechDialectFromKey("en-US", dialect), "dialect key alias");
    }

    // Individual vowel/consonant words and one-syllable pronunciations.
    {
        expectWord("cat", "cat", "K0 AE1 T0", "cat");
        expectWord("see", "see", "S0 IY1", "see");
        expectWord("book", "book", "B0 UH1 K0", "book");
        expectWord("boot", "boot", "B0 UW1 T0", "boot");
        expectWord("make", "make", "M0 EY1 K0", "silent e make");
        expectWord("time", "time", "T0 AY1 M0", "silent e time");
        expectWord("phone", "phone", "F0 OW1 N0", "ph + silent e phone");
        expectWord("knife", "knife", "N0 AY1 F0", "silent k knife");
        expectWord("write", "write", "R0 AY1 T0", "silent w write");
        expectWord("lamb", "lamb", "L0 AE1 M0", "silent b lamb");
        expectWord("ship", "ship", "SH0 IH1 P0", "digraph sh");
        expectWord("chat", "chat", "CH0 AE1 T0", "digraph ch");
        expectWord("thin", "thin", "TH0 IH1 N0", "digraph th");
        expectWord("boat", "boat", "B0 OW1 T0", "digraph oa");
        expectWord("rain", "rain", "R0 EY1 N0", "digraph ai");
        expectWord("cloud", "cloud", "K0 L0 AW1 D0", "digraph ou");
        expectWord("coin", "coin", "K0 OY1 N0", "digraph oi");
        expectWord("street", "street", "S0 T0 R0 IY1 T0", "cluster str");
        expectWord("spring", "spring", "S0 P0 R0 IH1 NG0", "cluster spr + ng");
        expectWord("desk", "desk", "D0 EH1 S0 K0", "cluster sk");
        expectWord("quick", "quick", "K0 W0 IH1 K0", "qu cluster");
    }

    // Common multisyllabic words, bitter stress patterns and syllables.
    {
        expectWord("banana", "banana", "B0 AH0 N0 AE1 N0 AH0",
                   "banana stress");
        expectWord("computer", "computer", "K0 AH0 M0 P0 Y0 UW1 T0 ER0",
                   "computer stress");
        expectWord("education", "education",
                   "EH2 JH0 AH0 K0 EY1 SH0 AH0 N0", "education secondary stress");
        expectWord("information", "information",
                   "IH2 N0 F0 ER0 M0 EY1 SH0 AH0 N0", "information secondary stress");
        expectWord("animal", "animal", "AE1 N0 AH0 M0 AH0 L0", "animal stress");
        expectWord("table", "table", "T0 EY1 B0 AH0 L0", "syllabic l table");
        expectWord("little", "little", "L0 IH1 T0 AH0 L0", "syllabic l little");
        expectWord("running", "running", "R0 AH1 N0 IH0 NG0", "inflection ing");
        expectWord("cats", "cats", "K0 AE1 T0 S0", "plural s after voiceless");
        expectWord("dogs", "dogs", "D0 AO1 G0 Z0", "plural s after voiced");
        expectWord("books", "books", "B0 UH1 K0 S0", "plural s after k");
        expectWord("boxes", "boxes", "B0 AA1 K0 S0 IH0 Z0", "plural es after sibilant");
        expectWord("played", "played", "P0 L0 EY1 D0", "past ed after voiced");
        expectWord("walked", "walked", "W0 AO1 K0 T0", "past ed after voiceless");
        expectWord("wanted", "wanted", "W0 AA1 N0 T0 IH0 D0", "past ed after t");
        EnglishPronunciationPlan plan;
        check(analyze("banana", plan), "banana analyzed");
        if (!plan.words.empty()) {
            const EnglishWordPronunciation& w = plan.words[0];
            check(w.syllables.size() == 3u, "banana has three syllables");
            check(w.syllables.size() == 3u &&
                      w.syllables[0].startPhoneme == 0u &&
                      w.syllables[0].phonemeCount == 2u &&
                      w.syllables[1].startPhoneme == 2u &&
                      w.syllables[1].phonemeCount == 2u &&
                      w.syllables[2].startPhoneme == 4u &&
                      w.syllables[2].phonemeCount == 2u,
                  "banana syllable partition");
            check(w.syllables.size() == 3u &&
                      w.syllables[1].stress == PhonemeStress::Primary,
                  "banana primary stress on second syllable");
        }
        check(analyze("table", plan) && !plan.words.empty() &&
                  plan.words[0].syllables.size() == 2u,
              "table has two syllables");
        check(analyze("street", plan) && !plan.words.empty() &&
                  plan.words[0].syllables.size() == 1u,
              "street has one syllable");
        check(analyze("boxes", plan) && !plan.words.empty() &&
                  plan.words[0].syllables.size() == 2u,
              "boxes has two syllables");
        check(analyze("education", plan) && !plan.words.empty() &&
                  plan.words[0].stressPattern() != 0u &&
                  plan.words[0].syllables.size() == 4u,
              "education four syllables with stress");
    }

    // Exception lexicon and rule uncertainty reporting.
    {
        expectWord("the", "the", "DH0 AH0", "exception the");
        expectWord("with", "with", "W0 IH1 TH0", "exception with");
        expectWord("one", "one", "W0 AH1 N0", "exception one");
        expectWord("women", "women", "W0 IH1 M0 AH0 N0", "exception women");
        expectWord("of", "of", "AH1 V0", "exception of");
        EnglishPronunciationPlan plan;
        check(analyze("time", plan), "rule word analyzed");
        check(plan.hasDiagnostic("rule_g2p_fallback"),
              "rule word reports fallback diagnostic");
        if (!plan.words.empty()) {
            check(plan.words[0].source == EnglishPronunciationSource::RuleG2p &&
                      plan.words[0].uncertain,
                  "rule word marked uncertain");
        }
        check(analyze("the", plan) &&
                  !plan.hasDiagnostic("rule_g2p_fallback") &&
                  !plan.words.empty() && !plan.words[0].uncertain &&
                  plan.words[0].source ==
                      EnglishPronunciationSource::ExceptionLexicon,
              "exception word is certain lexicon entry");
    }

    // Contractions, possessives, hyphenated words, uppercase/mixed case.
    {
        EnglishPronunciationPlan plan;
        check(analyze("I don't think they've seen John's dogs' bowls.",
                      plan),
              "contraction sentence analyzed");
        check(plan.words.size() == 11u, "contraction sentence word count");
        check(plan.words.size() > 0u && plan.words[0].word == "i", "i word");
        check(plan.words.size() > 1u && plan.words[1].word == "do" &&
                  plan.words[2].word == "not", "don't expands to do not");
        check(findWord(plan, "they") != nullptr &&
                  findWord(plan, "have") != nullptr,
              "they've expands to they have");
        check(findWord(plan, "'s") != nullptr &&
                  wordKeys(plan, "'s") == "Z0",
              "John's clitic Z after voiced nasal");
        bool foundDogsPossessive = false;
        for (const EnglishToken& token : plan.tokens)
            if (token.normalized == "dogs" &&
                token.kind == SpeechTokenKind::Possessive)
                foundDogsPossessive = true;
        check(foundDogsPossessive, "dogs' possessive base token kind");
        check(analyze("we're here and it's fine", plan) &&
                  findWord(plan, "are") != nullptr &&
                  findWord(plan, "is") != nullptr,
              "we're/it's expansions");
        check(analyze("DON'T STOP", plan) &&
                  findWord(plan, "do") != nullptr &&
                  findWord(plan, "not") != nullptr &&
                  findWord(plan, "stop") != nullptr,
              "uppercase contraction and word");
        EnglishPronunciationPlan lower;
        check(analyze("don't stop", lower), "lowercase analyzed");
        check(lower.phonemes.size() == plan.phonemes.size(),
              "case does not change phoneme count");
        bool samePhonemes = lower.phonemes.size() == plan.phonemes.size();
        for (std::size_t i = 0; i < lower.phonemes.size() && samePhonemes; ++i)
            samePhonemes = lower.phonemes[i] == plan.phonemes[i];
        check(samePhonemes, "case does not change phoneme IDs");
        check(analyze("well-known", plan), "hyphenated input");
        check(findWord(plan, "well") != nullptr &&
                  findWord(plan, "known") != nullptr,
              "hyphen splits words");
        bool hyphenToken = false;
        for (const EnglishToken& token : plan.tokens)
            if (token.normalized == "-" &&
                token.kind == SpeechTokenKind::Punctuation)
                hyphenToken = true;
        check(hyphenToken, "hyphen punctuation preserved");
        check(analyze("don\xE2\x80\x99t", plan) &&
                  findWord(plan, "do") != nullptr &&
                  findWord(plan, "not") != nullptr,
              "curly apostrophe contraction");
        check(analyze("cat's", plan) &&
                  findWord(plan, "'s") != nullptr &&
                  wordKeys(plan, "'s") == "S0",
              "cat's clitic S after voiceless stop");
    }

    // Punctuation and sentence boundaries.
    {
        EnglishPronunciationPlan plan;
        check(analyze("Hello, world! How are you? Fine; thanks: yes.", plan),
              "punctuation sentence analyzed");
        int punctuationTokens = 0;
        for (const EnglishToken& token : plan.tokens)
            if (token.kind == SpeechTokenKind::Punctuation)
                ++punctuationTokens;
        check(punctuationTokens == 6, "punctuation tokens preserved");
        int sentenceEnds = 0, question = 0, exclamation = 0, comma = 0,
            clause = 0;
        for (const EnglishBoundaryMarker& b : plan.boundaries) {
            if (b.sentenceEnd) ++sentenceEnds;
            if (b.kind == EnglishBoundaryKind::Question) ++question;
            if (b.kind == EnglishBoundaryKind::Exclamation) ++exclamation;
            if (b.kind == EnglishBoundaryKind::Comma) ++comma;
            if (b.kind == EnglishBoundaryKind::Clause) ++clause;
        }
        check(sentenceEnds == 3, "three sentence end markers");
        check(question == 1 && exclamation == 1 && comma == 1 && clause == 2,
              "boundary kinds detected");
        check(plan.boundaries.back().phonemeIndex == plan.phonemes.size(),
              "final boundary maps to end of phoneme stream");
        bool monotonic = true;
        uint32_t lastWord = 0, lastPhoneme = 0;
        for (const EnglishBoundaryMarker& b : plan.boundaries) {
            if (b.wordIndex < lastWord || b.phonemeIndex < lastPhoneme)
                monotonic = false;
            lastWord = b.wordIndex;
            lastPhoneme = b.phonemeIndex;
        }
        check(monotonic, "boundary indices monotonic");
        if (plan.tokens.size() > 2u) {
            check(plan.tokens[0].sentenceIndex == 0u &&
                      plan.tokens.back().sentenceIndex >= 2u,
                  "sentence indices advance");
        }
        check(analyze("First sentence. Second sentence.", plan) &&
                  plan.boundaries.size() >= 2u,
              "multi-sentence input");
    }

    // Numbers, dates/ambiguous forms, currency/percent, abbreviations.
    {
        EnglishPronunciationPlan plan;
        check(analyze("21 3.14 1st 120% 1,000", plan), "numeric sentence");
        check(findWord(plan, "twenty") != nullptr &&
                  findWord(plan, "one") != nullptr,
              "21 expands twenty one");
        check(findWord(plan, "point") != nullptr &&
                  findWord(plan, "four") != nullptr,
              "3.14 expands point four");
        check(findWord(plan, "first") != nullptr, "1st expands first");
        check(findWord(plan, "percent") != nullptr, "percent expansion");
        check(findWord(plan, "thousand") != nullptr, "1,000 grouping");
        check(analyze("007 2026", plan), "ambiguous numeric input");
        check(plan.hasDiagnostic("numeric_leading_zero"),
              "leading zero diagnostic");
        check(plan.hasDiagnostic("numeric_year_default_cardinal"),
              "year cardinal diagnostic");
        check(findWord(plan, "zero") != nullptr &&
                  findWord(plan, "seven") != nullptr,
              "007 digit-by-digit");
        check(analyze("$5.50 is 120%", plan), "currency and percent");
        check(findWord(plan, "dollars") != nullptr &&
                  findWord(plan, "cents") != nullptr &&
                  findWord(plan, "percent") != nullptr,
              "currency/percent words");
        check(analyze("Dr. Smith wrote e.g. two things.", plan),
              "abbreviation sentence");
        check(findWord(plan, "doctor") != nullptr &&
                  findWord(plan, "for") != nullptr &&
                  findWord(plan, "example") != nullptr,
              "unambiguous abbreviations expanded");
        check(analyze("St. No. 5", plan), "ambiguous abbreviations");
        check(plan.diagnosticCount("ambiguous_abbreviation") == 2u,
              "ambiguous abbreviations flagged");
        check(analyze("1st 2nd 3rd 4th 21st", plan), "ordinal forms");
        check(findWord(plan, "first") && findWord(plan, "second") &&
                  findWord(plan, "third") && findWord(plan, "fourth") &&
                  findWord(plan, "twenty"),
              "ordinal words");
        check(analyze("11st", plan) &&
                  plan.hasDiagnostic("malformed_ordinal"),
              "malformed ordinal flagged");
    }

    // Unknown words, unsupported tokens, malformed UTF-8, empty input.
    {
        EnglishPronunciationPlan plan;
        check(analyze("blorptastic", plan), "unknown word rule fallback");
        check(plan.hasDiagnostic("rule_g2p_fallback") &&
                  plan.words.size() == 1u && plan.words[0].uncertain,
              "unknown word diagnostic and uncertainty");
        check(analyze("caf\xC3\xA9 @test", plan),
              "unsupported characters around words");
        check(plan.hasDiagnostic("unsupported_character") &&
                  plan.hasDiagnostic("unsupported_symbol"),
              "unsupported diagnostics emitted");
        check(findWord(plan, "test") != nullptr,
              "word after unsupported tokens preserved");
        std::string badUtf8 = "hello ";
        badUtf8.push_back(static_cast<char>(0xFF));
        badUtf8 += " world";
        check(analyze(badUtf8, plan), "malformed UTF-8 handled");
        check(plan.hasDiagnostic("invalid_utf8") &&
                  findWord(plan, "hello") != nullptr &&
                  findWord(plan, "world") != nullptr,
              "invalid UTF-8 diagnostic and surrounding words");
        std::string error;
        EnglishPronunciationPlan bad;
        check(!EnglishPhonemeEngine::analyze("@@@", bad, &error) &&
                  !error.empty() && bad.hasDiagnostic("unsupported_symbol"),
              "unsupported-only input fails with diagnostics");
        check(!EnglishPhonemeEngine::analyze("", bad, &error) &&
                  !error.empty(),
              "empty input fails");
        check(!EnglishPhonemeEngine::analyze("hello", static_cast<SpeechDialect>(99),
                                             bad, &error) &&
                  !error.empty(),
              "unsupported dialect fails");
    }

    // Repeatability and dialect default/explicit equivalence.
    {
        EnglishPronunciationPlan a, b, c;
        const std::string sentence =
            "The quick brown fox jumps over 2 lazy dogs, doesn't it?";
        check(analyze(sentence, a) && analyze(sentence, b),
              "repeatability analyzed");
        check(a.phonemes.size() == b.phonemes.size() &&
                  a.words.size() == b.words.size() &&
                  a.boundaries.size() == b.boundaries.size() &&
                  a.diagnostics.size() == b.diagnostics.size(),
              "repeatability structure sizes");
        bool equal = a.phonemes.size() == b.phonemes.size() &&
                     a.stress.size() == b.stress.size();
        for (std::size_t i = 0; i < a.phonemes.size() && equal; ++i) {
            equal = a.phonemes[i] == b.phonemes[i] &&
                    a.stress[i] == b.stress[i];
        }
        check(equal, "repeatability phonemes and stress");
        bool wordEqual = a.words.size() == b.words.size();
        for (std::size_t i = 0; i < a.words.size() && wordEqual; ++i) {
            wordEqual = a.words[i].word == b.words[i].word &&
                        a.words[i].phonemes == b.words[i].phonemes &&
                        a.words[i].stress == b.words[i].stress &&
                        a.words[i].syllables.size() == b.words[i].syllables.size();
        }
        check(wordEqual, "repeatability words");
        check(EnglishPhonemeEngine::analyze(
                  sentence, SpeechDialect::GeneralAmericanEnglish, c) &&
                  c.phonemes == a.phonemes && c.words.size() == a.words.size(),
              "explicit GA dialect matches default");
        check(a.dialect == SpeechDialect::GeneralAmericanEnglish,
              "default dialect is General American");
    }

    // Direct normalization API and token preservation.
    {
        EnglishNormalizedText normalized;
        std::string error;
        check(EnglishNormalizer::normalize("Hello, WORLD!", normalized, &error),
              "normalizer direct API");
        check(normalized.tokens.size() == 4u, "normalizer token count");
        check(normalized.tokens[0].kind == SpeechTokenKind::Word &&
                  normalized.tokens[0].normalized == "hello" &&
                  normalized.tokens[0].original == "Hello",
              "normalizer preserves original span");
        check(normalized.tokens[1].kind == SpeechTokenKind::Punctuation &&
                  normalized.tokens[1].normalized == "," &&
                  normalized.tokens[2].kind == SpeechTokenKind::Word &&
                  normalized.tokens[2].normalized == "world",
              "normalizer punctuation token and lowercasing");
        check(normalized.tokens.size() > 3u &&
                  normalized.tokens[3].kind == SpeechTokenKind::Punctuation &&
                  normalized.tokens[3].normalized == "!",
              "normalizer exclamation token");
        check(normalized.boundaries.size() >= 3u &&
                  normalized.boundaries.back().sentenceEnd,
              "normalizer sentence boundary");
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
