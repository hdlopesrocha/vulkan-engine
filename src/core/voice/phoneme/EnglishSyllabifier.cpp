#include "src/core/voice/phoneme/EnglishSyllabifier.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace {

bool isVowel(EnglishPhoneme p) { return englishPhonemeIsVowel(p); }

bool isLegalOnset(const std::vector<EnglishPhoneme>& phonemes,
                  std::size_t start, std::size_t count) {
    if (count == 0u) return true;
    if (start + count > phonemes.size()) return false;
    auto at = [&](std::size_t i) { return phonemes[start + i]; };
    if (count == 1u) return at(0) != EnglishPhoneme::NG;
    if (count == 2u) {
        const EnglishPhoneme a = at(0);
        const EnglishPhoneme b = at(1);
        const bool stop = a == EnglishPhoneme::P || a == EnglishPhoneme::B ||
                          a == EnglishPhoneme::T || a == EnglishPhoneme::D ||
                          a == EnglishPhoneme::K || a == EnglishPhoneme::G;
        const bool liquid = b == EnglishPhoneme::L || b == EnglishPhoneme::R;
        if (stop && liquid) return true;
        if (a == EnglishPhoneme::F && liquid) return true;
        if (a == EnglishPhoneme::TH && b == EnglishPhoneme::R) return true;
        if (a == EnglishPhoneme::SH && b == EnglishPhoneme::R) return true;
        if (a == EnglishPhoneme::K && b == EnglishPhoneme::W) return true;
        if (a == EnglishPhoneme::T && b == EnglishPhoneme::W) return true;
        if (a == EnglishPhoneme::D && b == EnglishPhoneme::W) return true;
        if (a == EnglishPhoneme::G && b == EnglishPhoneme::W) return true;
        if (a == EnglishPhoneme::TH && b == EnglishPhoneme::W) return true;
        if (a == EnglishPhoneme::S) {
            return b == EnglishPhoneme::P || b == EnglishPhoneme::T ||
                   b == EnglishPhoneme::K || b == EnglishPhoneme::F ||
                   b == EnglishPhoneme::M || b == EnglishPhoneme::N ||
                   b == EnglishPhoneme::L || b == EnglishPhoneme::R ||
                   b == EnglishPhoneme::W || b == EnglishPhoneme::Y;
        }
        return false;
    }
    if (count == 3u) {
        if (at(0) != EnglishPhoneme::S) return false;
        const bool stop = at(1) == EnglishPhoneme::P ||
                          at(1) == EnglishPhoneme::T ||
                          at(1) == EnglishPhoneme::K;
        const bool liquid = at(2) == EnglishPhoneme::L ||
                            at(2) == EnglishPhoneme::R ||
                            at(2) == EnglishPhoneme::W ||
                            at(2) == EnglishPhoneme::Y;
        return stop && liquid;
    }
    return false;
}

}  // namespace

void EnglishSyllabifier::syllabify(const std::vector<EnglishPhoneme>& phonemes,
                                   const std::vector<PhonemeStress>& stress,
                                   std::vector<EnglishSyllable>& out) {
    out.clear();
    if (phonemes.empty()) return;
    std::vector<std::size_t> nuclei;
    for (std::size_t i = 0; i < phonemes.size(); ++i)
        if (isVowel(phonemes[i])) nuclei.push_back(i);
    if (nuclei.empty()) {
        EnglishSyllable syllable;
        syllable.startPhoneme = 0u;
        syllable.phonemeCount = static_cast<uint32_t>(phonemes.size());
        syllable.stress = PhonemeStress::None;
        out.push_back(syllable);
        return;
    }
    std::vector<std::size_t> starts(nuclei.size(), 0u);
    for (std::size_t k = 1; k < nuclei.size(); ++k) {
        const std::size_t clusterStart = nuclei[k - 1] + 1u;
        const std::size_t clusterEnd = nuclei[k];
        std::size_t onsetStart = clusterEnd;
        if (clusterStart < clusterEnd) {
            const std::size_t maxOnset = std::min<std::size_t>(
                3u, clusterEnd - clusterStart);
            for (std::size_t length = maxOnset; length >= 1u; --length) {
                const std::size_t candidate = clusterEnd - length;
                if (candidate < clusterStart) continue;
                if (isLegalOnset(phonemes, candidate, length)) {
                    onsetStart = candidate;
                    break;
                }
            }
        }
        starts[k] = onsetStart;
    }
    for (std::size_t k = 0; k < nuclei.size(); ++k) {
        const std::size_t start = k == 0u ? 0u : starts[k];
        const std::size_t end =
            k + 1u < nuclei.size() ? starts[k + 1u] : phonemes.size();
        EnglishSyllable syllable;
        syllable.startPhoneme = static_cast<uint32_t>(start);
        syllable.phonemeCount = static_cast<uint32_t>(end - start);
        syllable.stress = nuclei[k] < stress.size()
            ? stress[nuclei[k]] : PhonemeStress::None;
        out.push_back(syllable);
    }
}
