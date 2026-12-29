#include "src/core/voice/phoneme/EnglishG2p.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishExceptionLexicon.hpp"
#include "src/core/voice/phoneme/EnglishSyllabifier.hpp"
#include "src/core/voice/phoneme/PhonemeStress.hpp"

namespace {

bool isVowelLetter(char c) {
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}

bool isLetter(char c) { return c >= 'a' && c <= 'z'; }

bool endsWith(const std::string& word, const char* suffix) {
    const std::size_t length = std::char_traits<char>::length(suffix);
    return word.size() >= length &&
           word.compare(word.size() - length, length, suffix) == 0;
}

void addPhoneme(std::vector<EnglishPhoneme>& phonemes,
                std::vector<PhonemeStress>& stress, EnglishPhoneme p) {
    phonemes.push_back(p);
    stress.push_back(PhonemeStress::None);
}

struct VowelSpec {
    EnglishPhoneme phoneme = EnglishPhoneme::AH;
    PhonemeStress stress = PhonemeStress::None;
};

void scanStem(const std::string& word, std::vector<EnglishPhoneme>& phonemes,
              std::vector<PhonemeStress>& stress) {
    const std::size_t n = word.size();
    bool hasVowel = false;
    for (char c : word) hasVowel = hasVowel || isVowelLetter(c);
    const bool endsLe = n >= 3u && word[n - 2u] == 'l' && word[n - 1u] == 'e' &&
                        !isVowelLetter(word[n - 3u]);
    const bool silentFinalE = n >= 3u && word[n - 1u] == 'e' &&
                              !isVowelLetter(word[n - 2u]) && hasVowel &&
                              !endsLe;
    auto magicE = [&](std::size_t i) {
        return silentFinalE && i + 2u == n - 1u &&
               !isVowelLetter(word[i + 1u]);
    };

    std::size_t i = 0;
    while (i < n) {
        const char c = word[i];
        const char next = i + 1u < n ? word[i + 1u] : '\0';
        const char next2 = i + 2u < n ? word[i + 2u] : '\0';
        const char next3 = i + 3u < n ? word[i + 3u] : '\0';
        // Silent final e (except -le syllabic ending handled below).
        if (silentFinalE && i + 1u == n && c == 'e') {
            ++i;
            continue;
        }
        // Syllabic -le after a consonant: table -> ... AH L.
        if (c == 'l' && next == 'e' && i + 2u == n && i >= 1u &&
            !isVowelLetter(word[i - 1u])) {
            addPhoneme(phonemes, stress, EnglishPhoneme::AH);
            addPhoneme(phonemes, stress, EnglishPhoneme::L);
            i += 2u;
            continue;
        }
        // Multi-letter vowel patterns (longest first).
        if (c == 'e' && next == 'i' && next2 == 'g' && next3 == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::EY);
            i += 4u;
            continue;
        }
        if (c == 'i' && next == 'g' && next2 == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::AY);
            i += 3u;
            continue;
        }
        if (c == 'e' && next == 'a' && next2 == 'u') {
            addPhoneme(phonemes, stress, EnglishPhoneme::OW);
            i += 3u;
            continue;
        }
        if (c == 'o' && next == 'u' && next2 == 'g' && next3 == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::AW);
            i += 4u;
            continue;
        }
        if ((c == 'a' && next == 'i') || (c == 'a' && next == 'y')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::EY);
            i += 2u;
            continue;
        }
        if ((c == 'a' && next == 'u') || (c == 'a' && next == 'w')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::AO);
            i += 2u;
            continue;
        }
        if (c == 'e' && next == 'a') {
            addPhoneme(phonemes, stress, EnglishPhoneme::IY);
            i += 2u;
            continue;
        }
        if (c == 'e' && next == 'e') {
            addPhoneme(phonemes, stress, EnglishPhoneme::IY);
            i += 2u;
            continue;
        }
        if ((c == 'e' && next == 'i') || (c == 'e' && next == 'y')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::EY);
            i += 2u;
            continue;
        }
        if (c == 'i' && next == 'e') {
            addPhoneme(phonemes, stress, EnglishPhoneme::IY);
            i += 2u;
            continue;
        }
        if (c == 'o' && next == 'a') {
            addPhoneme(phonemes, stress, EnglishPhoneme::OW);
            i += 2u;
            continue;
        }
        if (c == 'o' && next == 'e') {
            addPhoneme(phonemes, stress, EnglishPhoneme::OW);
            i += 2u;
            continue;
        }
        if ((c == 'o' && next == 'i') || (c == 'o' && next == 'y')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::OY);
            i += 2u;
            continue;
        }
        if (c == 'o' && next == 'o') {
            addPhoneme(phonemes, stress, EnglishPhoneme::UW);
            i += 2u;
            continue;
        }
        if (c == 'o' && next == 'u') {
            addPhoneme(phonemes, stress, EnglishPhoneme::AW);
            i += 2u;
            continue;
        }
        if (c == 'o' && next == 'w') {
            const bool wordFinal = i + 2u == n;
            addPhoneme(phonemes, stress,
                       wordFinal ? EnglishPhoneme::OW : EnglishPhoneme::AW);
            i += 2u;
            continue;
        }
        if ((c == 'u' && next == 'e') || (c == 'u' && next == 'i')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::UW);
            i += 2u;
            continue;
        }
        // r-coloured vowels when not followed by another vowel.
        if ((c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u') &&
            next == 'r' && (i + 2u >= n || !isVowelLetter(next2)) &&
            !(next2 == 'r')) {
            if (c == 'a') {
                addPhoneme(phonemes, stress, EnglishPhoneme::AA);
                addPhoneme(phonemes, stress, EnglishPhoneme::R);
            } else if (c == 'o' && i > 0u && word[i - 1u] == 'w') {
                addPhoneme(phonemes, stress, EnglishPhoneme::ER);
            } else if (c == 'o') {
                addPhoneme(phonemes, stress, EnglishPhoneme::AO);
                addPhoneme(phonemes, stress, EnglishPhoneme::R);
            } else {
                addPhoneme(phonemes, stress, EnglishPhoneme::ER);
            }
            i += 2u;
            continue;
        }
        // Single vowel letters.
        if (isVowelLetter(c)) {
            EnglishPhoneme shortVowel = EnglishPhoneme::AH;
            EnglishPhoneme longVowel = EnglishPhoneme::AH;
            switch (c) {
                case 'a': shortVowel = EnglishPhoneme::AE; longVowel = EnglishPhoneme::EY; break;
                case 'e': shortVowel = EnglishPhoneme::EH; longVowel = EnglishPhoneme::IY; break;
                case 'i': shortVowel = EnglishPhoneme::IH; longVowel = EnglishPhoneme::AY; break;
                case 'o': shortVowel = EnglishPhoneme::AA; longVowel = EnglishPhoneme::OW; break;
                case 'u': shortVowel = EnglishPhoneme::AH; longVowel = EnglishPhoneme::UW; break;
                default: break;
            }
            addPhoneme(phonemes, stress, magicE(i) ? longVowel : shortVowel);
            ++i;
            continue;
        }
        if (c == 'y') {
            if (i + 1u < n && isVowelLetter(next)) {
                addPhoneme(phonemes, stress, EnglishPhoneme::Y);
            } else if (i + 1u == n) {
                bool otherVowel = false;
                for (std::size_t k = 0; k + 1u < n; ++k)
                    otherVowel = otherVowel || isVowelLetter(word[k]);
                addPhoneme(phonemes, stress,
                           otherVowel ? EnglishPhoneme::IY : EnglishPhoneme::AY);
            } else {
                addPhoneme(phonemes, stress, EnglishPhoneme::IH);
            }
            ++i;
            continue;
        }
        // Consonant patterns (longest first).
        if (c == 't' && next == 'c' && next2 == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::CH); i += 3u; continue;
        }
        if (c == 'd' && next == 'g' && next2 == 'e') {
            addPhoneme(phonemes, stress, EnglishPhoneme::JH); i += 3u; continue;
        }
        if (c == 's' && next == 'c' && next2 == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::S);
            addPhoneme(phonemes, stress, EnglishPhoneme::K);
            i += 3u; continue;
        }
        if ((c == 'p' && next == 'h')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::F); i += 2u; continue;
        }
        if ((c == 's' && next == 'h')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::SH); i += 2u; continue;
        }
        if ((c == 'c' && next == 'h')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::CH); i += 2u; continue;
        }
        if ((c == 't' && next == 'h')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::TH); i += 2u; continue;
        }
        if ((c == 'w' && next == 'h')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::W); i += 2u; continue;
        }
        if ((c == 'c' && next == 'k')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::K); i += 2u; continue;
        }
        if ((c == 'q' && next == 'u')) {
            addPhoneme(phonemes, stress, EnglishPhoneme::K);
            addPhoneme(phonemes, stress, EnglishPhoneme::W);
            i += 2u; continue;
        }
        if (c == 'n' && next == 'g' && i + 2u >= n) {
            addPhoneme(phonemes, stress, EnglishPhoneme::NG); i += 2u; continue;
        }
        if (c == 'n' && next == 'g' && !isVowelLetter(next2)) {
            addPhoneme(phonemes, stress, EnglishPhoneme::NG); i += 2u; continue;
        }
        if (c == 'n' && next == 'k') {
            addPhoneme(phonemes, stress, EnglishPhoneme::NG);
            addPhoneme(phonemes, stress, EnglishPhoneme::K);
            i += 2u; continue;
        }
        if (c == 'g' && next == 'h') {
            if (i == 0u) {
                addPhoneme(phonemes, stress, EnglishPhoneme::G);
            }
            i += 2u; continue;
        }
        if (i == 0u && c == 'k' && next == 'n') {
            addPhoneme(phonemes, stress, EnglishPhoneme::N); i += 2u; continue;
        }
        if (i == 0u && c == 'g' && next == 'n') {
            addPhoneme(phonemes, stress, EnglishPhoneme::N); i += 2u; continue;
        }
        if (i == 0u && c == 'w' && next == 'r') {
            addPhoneme(phonemes, stress, EnglishPhoneme::R); i += 2u; continue;
        }
        if (i == 0u && c == 'r' && next == 'h') {
            addPhoneme(phonemes, stress, EnglishPhoneme::R); i += 2u; continue;
        }
        if (i == 0u && c == 'p' && next == 's') {
            addPhoneme(phonemes, stress, EnglishPhoneme::S); i += 2u; continue;
        }
        if (i == 0u && c == 'p' && next == 'n') {
            addPhoneme(phonemes, stress, EnglishPhoneme::N); i += 2u; continue;
        }
        if (c == 'm' && next == 'b' && i + 2u == n) {
            addPhoneme(phonemes, stress, EnglishPhoneme::M); i += 2u; continue;
        }
        if (c == 'm' && next == 'n' && i + 2u == n) {
            addPhoneme(phonemes, stress, EnglishPhoneme::M); i += 2u; continue;
        }
        if (c == 'g' && next == 'n' && i + 2u == n) {
            addPhoneme(phonemes, stress, EnglishPhoneme::N); i += 2u; continue;
        }
        // Collapse doubled consonants (except vowel letters).
        if (c == next && c != 'h' && c != 'w' && c != 'y' && !isVowelLetter(c)) {
            ++i;
            continue;
        }
        // Single consonants.
        switch (c) {
            case 'b': addPhoneme(phonemes, stress, EnglishPhoneme::B); break;
            case 'c':
                if (next == 'e' || next == 'i' || next == 'y')
                    addPhoneme(phonemes, stress, EnglishPhoneme::S);
                else
                    addPhoneme(phonemes, stress, EnglishPhoneme::K);
                break;
            case 'd': addPhoneme(phonemes, stress, EnglishPhoneme::D); break;
            case 'f': addPhoneme(phonemes, stress, EnglishPhoneme::F); break;
            case 'g':
                if (next == 'e' || next == 'i' || next == 'y')
                    addPhoneme(phonemes, stress, EnglishPhoneme::JH);
                else
                    addPhoneme(phonemes, stress, EnglishPhoneme::G);
                break;
            case 'h': addPhoneme(phonemes, stress, EnglishPhoneme::HH); break;
            case 'j': addPhoneme(phonemes, stress, EnglishPhoneme::JH); break;
            case 'k': addPhoneme(phonemes, stress, EnglishPhoneme::K); break;
            case 'l': addPhoneme(phonemes, stress, EnglishPhoneme::L); break;
            case 'm': addPhoneme(phonemes, stress, EnglishPhoneme::M); break;
            case 'n': addPhoneme(phonemes, stress, EnglishPhoneme::N); break;
            case 'p': addPhoneme(phonemes, stress, EnglishPhoneme::P); break;
            case 'q': addPhoneme(phonemes, stress, EnglishPhoneme::K); break;
            case 'r': addPhoneme(phonemes, stress, EnglishPhoneme::R); break;
            case 's': {
                const bool betweenVowels = i > 0u && i + 1u < n &&
                    isVowelLetter(word[i - 1u]) &&
                    (isVowelLetter(next) ||
                     (next == 'e' && i + 2u == n));
                addPhoneme(phonemes, stress,
                           betweenVowels ? EnglishPhoneme::Z
                                         : EnglishPhoneme::S);
                break;
            }
            case 't': addPhoneme(phonemes, stress, EnglishPhoneme::T); break;
            case 'v': addPhoneme(phonemes, stress, EnglishPhoneme::V); break;
            case 'w': addPhoneme(phonemes, stress, EnglishPhoneme::W); break;
            case 'x':
                addPhoneme(phonemes, stress, EnglishPhoneme::K);
                addPhoneme(phonemes, stress, EnglishPhoneme::S);
                break;
            case 'z': addPhoneme(phonemes, stress, EnglishPhoneme::Z); break;
            default: break;
        }
        ++i;
    }
}

void assignStress(const std::string& word,
                  std::vector<EnglishPhoneme>& phonemes,
                  std::vector<PhonemeStress>& stress) {
    std::vector<std::size_t> vowelPositions;
    for (std::size_t i = 0; i < phonemes.size(); ++i)
        if (englishPhonemeIsVowel(phonemes[i])) vowelPositions.push_back(i);
    if (vowelPositions.empty()) {
        phonemes.push_back(EnglishPhoneme::AH);
        stress.push_back(PhonemeStress::None);
        vowelPositions.push_back(phonemes.size() - 1u);
    }
    const std::size_t vowelCount = vowelPositions.size();
    std::size_t primary = 0u;
    const std::size_t n = word.size();
    auto setVowel = [&](std::size_t index, PhonemeStress s) {
        stress[vowelPositions[index]] = s;
    };
    if (vowelCount == 1u) {
        primary = 0u;
    } else if (endsWith(word, "tion") || endsWith(word, "sion") ||
               endsWith(word, "ic")) {
        primary = vowelCount >= 2u ? vowelCount - 2u : 0u;
    } else if (endsWith(word, "ical") || endsWith(word, "ity") ||
               endsWith(word, "ify")) {
        primary = vowelCount >= 3u ? vowelCount - 3u : 0u;
    } else if (endsWith(word, "ee") || endsWith(word, "eer") ||
               endsWith(word, "ese") || endsWith(word, "ique") ||
               endsWith(word, "oon")) {
        primary = vowelCount - 1u;
    } else if (vowelCount >= 3u) {
        // Default rule-phase heuristic: initial stress for multisyllabic words
        // not covered by the suffix rules above. Documented as approximate.
        primary = 0u;
    } else {
        primary = 0u;
    }
    (void)n;
    (void)setVowel;
    std::fill(stress.begin(), stress.end(), PhonemeStress::None);
    setVowel(primary, PhonemeStress::Primary);
    if (vowelCount >= 4u) {
        if (primary >= 2u) {
            setVowel(primary - 2u, PhonemeStress::Secondary);
        } else if (primary == 0u && vowelCount >= 4u) {
            setVowel(2u, PhonemeStress::Secondary);
        }
    }
    // Reduce unstressed lax vowels to schwa (rule-generated words only).
    for (std::size_t i = 0; i < vowelPositions.size(); ++i) {
        const std::size_t p = vowelPositions[i];
        if (stress[p] != PhonemeStress::None) continue;
        const EnglishPhoneme v = phonemes[p];
        if (v == EnglishPhoneme::IH && p + 1u < phonemes.size() &&
            (phonemes[p + 1u] == EnglishPhoneme::NG ||
             phonemes[p + 1u] == EnglishPhoneme::Z)) {
            continue;
        }
        if (v == EnglishPhoneme::AE || v == EnglishPhoneme::EH ||
            v == EnglishPhoneme::IH || v == EnglishPhoneme::AA ||
            v == EnglishPhoneme::UH) {
            phonemes[p] = EnglishPhoneme::AH;
        }
    }
}

bool renderWords(const std::string& word, std::vector<EnglishPhoneme>& phonemes,
                 std::vector<PhonemeStress>& stress);

bool renderInflection(const std::string& word,
                      std::vector<EnglishPhoneme>& phonemes,
                      std::vector<PhonemeStress>& stress) {
    const std::size_t n = word.size();
    auto appendSuffix = [&](std::vector<EnglishPhoneme> base,
                            std::vector<PhonemeStress> baseStress,
                            EnglishPhoneme suffix) {
        phonemes = std::move(base);
        stress = std::move(baseStress);
        addPhoneme(phonemes, stress, suffix);
    };
    if (n > 4u && endsWith(word, "ing")) {
        std::vector<EnglishPhoneme> base;
        std::vector<PhonemeStress> baseStress;
        if (renderWords(word.substr(0, n - 3u), base, baseStress)) {
            phonemes = std::move(base);
            stress = std::move(baseStress);
            addPhoneme(phonemes, stress, EnglishPhoneme::IH);
            addPhoneme(phonemes, stress, EnglishPhoneme::NG);
            return true;
        }
    }
    if (n > 3u && endsWith(word, "ed")) {
        std::vector<EnglishPhoneme> base;
        std::vector<PhonemeStress> baseStress;
        if (renderWords(word.substr(0, n - 2u), base, baseStress) &&
            !base.empty()) {
            phonemes = std::move(base);
            stress = std::move(baseStress);
            const EnglishPhoneme last = phonemes.back();
            if (last == EnglishPhoneme::T || last == EnglishPhoneme::D) {
                addPhoneme(phonemes, stress, EnglishPhoneme::IH);
                addPhoneme(phonemes, stress, EnglishPhoneme::D);
            } else if (last == EnglishPhoneme::P || last == EnglishPhoneme::K ||
                       last == EnglishPhoneme::F || last == EnglishPhoneme::S ||
                       last == EnglishPhoneme::SH || last == EnglishPhoneme::CH ||
                       last == EnglishPhoneme::TH) {
                addPhoneme(phonemes, stress, EnglishPhoneme::T);
            } else {
                addPhoneme(phonemes, stress, EnglishPhoneme::D);
            }
            return true;
        }
    }
    if (n > 3u && endsWith(word, "es")) {
        const std::string stem = word.substr(0, n - 2u);
        if (!stem.empty() &&
            (stem.back() == 's' || stem.back() == 'x' || stem.back() == 'z' ||
             (stem.size() >= 2u &&
              ((stem[stem.size() - 2u] == 'c' && stem.back() == 'h') ||
               (stem[stem.size() - 2u] == 's' && stem.back() == 'h'))))) {
            std::vector<EnglishPhoneme> base;
            std::vector<PhonemeStress> baseStress;
            if (renderWords(stem, base, baseStress)) {
                appendSuffix(std::move(base), std::move(baseStress),
                             EnglishPhoneme::IH);
                addPhoneme(phonemes, stress, EnglishPhoneme::Z);
                return true;
            }
        }
    }
    if (n > 2u && endsWith(word, "s") && !endsWith(word, "ss")) {
        std::vector<EnglishPhoneme> base;
        std::vector<PhonemeStress> baseStress;
        if (renderWords(word.substr(0, n - 1u), base, baseStress) &&
            !base.empty()) {
            phonemes = std::move(base);
            stress = std::move(baseStress);
            const EnglishPhoneme last = phonemes.back();
            if (last == EnglishPhoneme::S || last == EnglishPhoneme::Z ||
                last == EnglishPhoneme::SH || last == EnglishPhoneme::ZH ||
                last == EnglishPhoneme::CH || last == EnglishPhoneme::JH) {
                addPhoneme(phonemes, stress, EnglishPhoneme::IH);
                addPhoneme(phonemes, stress, EnglishPhoneme::Z);
            } else if (last == EnglishPhoneme::P || last == EnglishPhoneme::T ||
                       last == EnglishPhoneme::K || last == EnglishPhoneme::F ||
                       last == EnglishPhoneme::TH) {
                addPhoneme(phonemes, stress, EnglishPhoneme::S);
            } else {
                addPhoneme(phonemes, stress, EnglishPhoneme::Z);
            }
            return true;
        }
    }
    return false;
}

bool renderWords(const std::string& word, std::vector<EnglishPhoneme>& phonemes,
                 std::vector<PhonemeStress>& stress) {
    phonemes.clear();
    stress.clear();
    if (word.empty()) return false;
    for (char c : word)
        if (!isLetter(c)) return false;
    if (EnglishExceptionLexicon::lookup(word, phonemes, stress)) return true;
    if (renderInflection(word, phonemes, stress)) return true;
    scanStem(word, phonemes, stress);
    return !phonemes.empty();
}

void appendDiagnostic(std::vector<EnglishDiagnostic>& diagnostics,
                      const char* code, const std::string& token,
                      const std::string& message) {
    EnglishDiagnostic d;
    d.code = code;
    d.token = token;
    d.message = message;
    diagnostics.push_back(std::move(d));
}

}  // namespace

bool EnglishG2p::phonemizeWord(const std::string& word,
                               EnglishWordPronunciation& out,
                               std::vector<EnglishDiagnostic>& diagnostics) const {
    out = EnglishWordPronunciation{};
    out.word = word;
    std::string lowered;
    lowered.reserve(word.size());
    for (char c : word)
        lowered.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    if (lowered.empty()) {
        appendDiagnostic(diagnostics, "unsupported_token", word,
                         "empty word token cannot be phonemized");
        return false;
    }
    if (EnglishExceptionLexicon::lookup(lowered, out.phonemes, out.stress)) {
        out.source = EnglishPronunciationSource::ExceptionLexicon;
        out.uncertain = false;
        EnglishSyllabifier::syllabify(out.phonemes, out.stress, out.syllables);
        return true;
    }
    std::vector<EnglishPhoneme> phonemes;
    std::vector<PhonemeStress> stress;
    if (!renderWords(lowered, phonemes, stress)) {
        out.phonemes.clear();
        out.stress.clear();
        out.source = EnglishPronunciationSource::RuleG2p;
        out.uncertain = true;
        appendDiagnostic(diagnostics, "unsupported_token", word,
                         "word contains characters unsupported by rule G2P");
        return false;
    }
    assignStress(lowered, phonemes, stress);
    out.phonemes = std::move(phonemes);
    out.stress = std::move(stress);
    out.source = EnglishPronunciationSource::RuleG2p;
    out.uncertain = true;
    appendDiagnostic(diagnostics, "rule_g2p_fallback", word,
                     "word not in exception lexicon; pronunciation inferred by documented rules");
    EnglishSyllabifier::syllabify(out.phonemes, out.stress, out.syllables);
    return true;
}

bool EnglishG2p::phonemizeToken(const EnglishToken& token,
                                const std::vector<EnglishPhoneme>* previousPhonemes,
                                EnglishWordPronunciation& out,
                                std::vector<EnglishDiagnostic>& diagnostics) const {
    if (token.kind == SpeechTokenKind::Clitic &&
        (token.normalized == "'s" || token.normalized == "'")) {
        out = EnglishWordPronunciation{};
        out.word = token.normalized;
        out.source = EnglishPronunciationSource::CliticRule;
        out.uncertain = false;
        out.possessiveClitic = true;
        EnglishPhoneme previous = EnglishPhoneme::AH;
        bool hasPrevious = false;
        if (previousPhonemes && !previousPhonemes->empty()) {
            previous = previousPhonemes->back();
            hasPrevious = true;
        }
        if (token.normalized == "'s") {
            if (hasPrevious &&
                (previous == EnglishPhoneme::S || previous == EnglishPhoneme::Z ||
                 previous == EnglishPhoneme::SH || previous == EnglishPhoneme::ZH ||
                 previous == EnglishPhoneme::CH || previous == EnglishPhoneme::JH)) {
                out.phonemes = {EnglishPhoneme::IH, EnglishPhoneme::Z};
            } else if (hasPrevious &&
                       (previous == EnglishPhoneme::P || previous == EnglishPhoneme::T ||
                        previous == EnglishPhoneme::K || previous == EnglishPhoneme::F ||
                        previous == EnglishPhoneme::TH)) {
                out.phonemes = {EnglishPhoneme::S};
            } else {
                out.phonemes = {EnglishPhoneme::Z};
            }
            out.stress.assign(out.phonemes.size(), PhonemeStress::None);
        } else {
            // Trailing plural possessive apostrophe is silent; normalizer
            // usually folds it into the base token.
        }
        EnglishSyllabifier::syllabify(out.phonemes, out.stress, out.syllables);
        return true;
    }
    if (!phonemizeWord(token.normalized, out, diagnostics)) return false;
    out.word = token.normalized;
    if (token.kind == SpeechTokenKind::Number &&
        out.source == EnglishPronunciationSource::ExceptionLexicon) {
        out.source = EnglishPronunciationSource::NumberExpansion;
    }
    return true;
}
