#include "src/core/voice/phoneme/EnglishExceptionLexicon.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <utility>

namespace {

struct LexiconRow {
    const char* word;
    const char* keys;
};

constexpr LexiconRow kRows[] = {
    {"a", "AH0"},
    {"about", "AH0 B AW1 T"},
    {"again", "AH0 G EH1 N"},
    {"also", "AO1 L S OW0"},
    {"am", "AE1 M"},
    {"an", "AE1 N"},
    {"and", "AE1 N D"},
    {"animal", "AE1 N AH0 M AH0 L"},
    {"any", "EH1 N IY0"},
    {"are", "AA1 R"},
    {"as", "AE1 Z"},
    {"at", "AE1 T"},
    {"banana", "B AH0 N AE1 N AH0"},
    {"be", "B IY1"},
    {"beautiful", "B Y UW1 T AH0 F AH0 L"},
    {"because", "B IH0 K AO1 Z"},
    {"been", "B IH1 N"},
    {"before", "B IH0 F AO1 R"},
    {"blood", "B L AH1 D"},
    {"book", "B UH1 K"},
    {"break", "B R EY1 K"},
    {"brother", "B R AH1 DH ER0"},
    {"bus", "B AH1 S"},
    {"but", "B AH1 T"},
    {"buy", "B AY1"},
    {"by", "B AY1"},
    {"can", "K AE1 N"},
    {"come", "K AH1 M"},
    {"computer", "K AH0 M P Y UW1 T ER0"},
    {"cook", "K UH1 K"},
    {"could", "K UH1 D"},
    {"cough", "K AO1 F"},
    {"different", "D IH1 F ER0 AH0 N T"},
    {"do", "D UW1"},
    {"does", "D AH1 Z"},
    {"done", "D AH1 N"},
    {"door", "D AO1 R"},
    {"education", "EH2 JH AH0 K EY1 SH AH0 N"},
    {"eight", "EY1 T"},
    {"enough", "IH0 N AH1 F"},
    {"eye", "AY1"},
    {"family", "F AE1 M AH0 L IY0"},
    {"father", "F AA1 DH ER0"},
    {"five", "F AY1 V"},
    {"flood", "F L AH1 D"},
    {"floor", "F L AO1 R"},
    {"food", "F UW1 D"},
    {"for", "F AO1 R"},
    {"four", "F AO1 R"},
    {"friend", "F R EH1 N D"},
    {"from", "F R AH1 M"},
    {"gas", "G AE1 S"},
    {"get", "G EH1 T"},
    {"give", "G IH1 V"},
    {"go", "G OW1"},
    {"goes", "G OW1 Z"},
    {"good", "G UH1 D"},
    {"great", "G R EY1 T"},
    {"had", "HH AE1 D"},
    {"has", "HH AE1 Z"},
    {"have", "HH AE1 V"},
    {"he", "HH IY1"},
    {"hello", "HH AH0 L OW1"},
    {"her", "HH ER1"},
    {"here", "HH IH1 R"},
    {"him", "HH IH1 M"},
    {"his", "HH IH1 Z"},
    {"how", "HH AW1"},
    {"hour", "AW1 ER0"},
    {"i", "AY1"},
    {"important", "IH0 M P AO1 R T AH0 N T"},
    {"in", "IH1 N"},
    {"information", "IH2 N F ER0 M EY1 SH AH0 N"},
    {"is", "IH1 Z"},
    {"it", "IH1 T"},
    {"its", "IH1 T S"},
    {"laugh", "L AE1 F"},
    {"like", "L AY1 K"},
    {"liked", "L AY1 K T"},
    {"live", "L IH1 V"},
    {"lived", "L IH1 V D"},
    {"look", "L UH1 K"},
    {"love", "L AH1 V"},
    {"loved", "L AH1 V D"},
    {"made", "M EY1 D"},
    {"make", "M EY1 K"},
    {"making", "M EY1 K IH0 NG"},
    {"many", "M EH1 N IY0"},
    {"me", "M IY1"},
    {"measure", "M EH1 ZH ER0"},
    {"more", "M AO1 R"},
    {"most", "M OW1 S T"},
    {"mother", "M AH1 DH ER0"},
    {"move", "M UW1 V"},
    {"moved", "M UW1 V D"},
    {"much", "M AH1 CH"},
    {"my", "M AY1"},
    {"name", "N EY1 M"},
    {"named", "N EY1 M D"},
    {"nation", "N EY1 SH AH0 N"},
    {"nature", "N EY1 CH ER0"},
    {"no", "N OW1"},
    {"none", "N AH1 N"},
    {"not", "N AA1 T"},
    {"now", "N AW1"},
    {"of", "AH1 V"},
    {"on", "AA1 N"},
    {"one", "W AH1 N"},
    {"only", "OW1 N L IY0"},
    {"or", "AO1 R"},
    {"other", "AH1 DH ER0"},
    {"our", "AW1 ER0"},
    {"out", "AW1 T"},
    {"people", "P IY1 P AH0 L"},
    {"picture", "P IH1 K CH ER0"},
    {"played", "P L EY1 D"},
    {"please", "P L IY1 Z"},
    {"poor", "P UH1 R"},
    {"put", "P UH1 T"},
    {"question", "K W EH1 S CH AH0 N"},
    {"read", "R IY1 D"},
    {"rough", "R AH1 F"},
    {"said", "S EH1 D"},
    {"says", "S EH1 Z"},
    {"school", "S K UW1 L"},
    {"see", "S IY1"},
    {"seven", "S EH1 V AH0 N"},
    {"she", "SH IY1"},
    {"should", "SH UH1 D"},
    {"sister", "S IH1 S T ER0"},
    {"six", "S IH1 K S"},
    {"some", "S AH1 M"},
    {"sorry", "S AA1 R IY0"},
    {"speak", "S P IY1 K"},
    {"steak", "S T EY1 K"},
    {"sure", "SH UH1 R"},
    {"telephone", "T EH1 L AH0 F OW2 N"},
    {"ten", "T EH1 N"},
    {"than", "DH AE1 N"},
    {"thank", "TH AE1 NG K"},
    {"thanks", "TH AE1 NG K S"},
    {"that", "DH AE1 T"},
    {"the", "DH AH0"},
    {"their", "DH EH1 R"},
    {"them", "DH EH1 M"},
    {"then", "DH EH1 N"},
    {"there", "DH EH1 R"},
    {"these", "DH IY1 Z"},
    {"they", "DH EY1"},
    {"this", "DH IH1 S"},
    {"those", "DH OW1 Z"},
    {"though", "DH OW1"},
    {"thought", "TH AO1 T"},
    {"three", "TH R IY1"},
    {"through", "TH R UW1"},
    {"to", "T UW1"},
    {"took", "T UH1 K"},
    {"tough", "T AH1 F"},
    {"two", "T UW1"},
    {"use", "Y UW1 Z"},
    {"used", "Y UW1 Z D"},
    {"very", "V EH1 R IY0"},
    {"vision", "V IH1 ZH AH0 N"},
    {"walked", "W AO1 K T"},
    {"walking", "W AO1 K IH0 NG"},
    {"wanted", "W AA1 N T IH0 D"},
    {"war", "W AO1 R"},
    {"was", "W AA1 Z"},
    {"water", "W AO1 T ER0"},
    {"we", "W IY1"},
    {"well", "W EH1 L"},
    {"were", "W ER1"},
    {"what", "W AH1 T"},
    {"when", "W EH1 N"},
    {"where", "W EH1 R"},
    {"which", "W IH1 CH"},
    {"who", "HH UW1"},
    {"why", "W AY1"},
    {"will", "W IH1 L"},
    {"wind", "W IH1 N D"},
    {"with", "W IH1 TH"},
    {"without", "W IH0 TH AW1 T"},
    {"woman", "W UH1 M AH0 N"},
    {"women", "W IH1 M AH0 N"},
    {"word", "W ER1 D"},
    {"work", "W ER1 K"},
    {"world", "W ER1 L D"},
    {"would", "W UH1 D"},
    {"yes", "Y EH1 S"},
    {"you", "Y UW1"},
    {"your", "Y AO1 R"},
    {"zero", "Z IH1 R OW0"},
    {"bought", "B AO1 T"},
    {"dog", "D AO1 G"},
    {"dogs", "D AO1 G Z"},
    {"dollars", "D AA1 L ER0 Z"},
    {"example", "IH0 G Z AE1 M P AH0 L"},
    {"fifty", "F IH1 F T IY0"},
    {"first", "F ER1 S T"},
    {"hundred", "HH AH1 N D R AH0 D"},
    {"peter", "P IY1 T ER0"},
    {"john", "JH AA1 N"},
    {"table", "T EY1 B AH0 L"},
    {"talking", "T AO1 K IH0 NG"},
    {"testing", "T EH1 S T IH0 NG"},
    {"listening", "L IH1 S AH0 N IH0 NG"},
    {"working", "W ER1 K IH0 NG"},
    {"reading", "R IY1 D IH0 NG"},
    {"playing", "P L EY1 IH0 NG"},
    {"running", "R AH1 N IH0 NG"},
    {"speaking", "S P IY1 K IH0 NG"},
    {"sentence", "S EH1 N T AH0 N S"},
    {"synchronized", "S IH1 NG K R AH0 N AY2 Z D"},
    {"voice", "V OY1 S"},
    {"speech", "S P IY1 CH"},
    {"engine", "EH1 N JH AH0 N"},
    {"phoneme", "F OW1 N IY2 M"},
    {"english", "IH1 NG G L IH SH"},
    {"language", "L AE1 NG G W IH JH"},
    {"natural", "N AE1 CH ER0 AH0 L"},
    {"doctor", "D AA1 K T ER0"},
    {"percent", "P ER0 S EH1 N T"},
    {"place", "P L EY1 S"},
    {"twelve", "T W EH1 L V"},
    {"thirty", "TH ER1 D IY0"},
    {"forty", "F AO1 R T IY0"},
    {"thousand", "TH AW1 Z AH0 N D"},
    {"million", "M IH1 L Y AH0 N"},
    {"point", "P OY1 N T"},
    {"minus", "M AY1 N AH0 S"},
    {"happening", "HH AE1 P AH0 N IH0 NG"},
    {"ready", "R EH1 D IY0"},
    {"doing", "D UW1 IH0 NG"},
    {"going", "G OW1 IH0 NG"},
    {"being", "B IY1 IH0 NG"},
    {"seeing", "S IY1 IH0 NG"},
    {"over", "OW1 V ER0"},
    {"lazy", "L EY1 Z IY0"},
    {"want", "W AA1 N T"},
    {"another", "AH0 N AH1 DH ER0"},
    {"listen", "L IH1 S AH0 N"},
    {"answer", "AE1 N S ER0"},
    {"often", "AO1 F AH0 N"},
    {"every", "EH1 V R IY0"},
    {"remember", "R IH0 M EH1 M B ER0"},
    {"together", "T AH0 G EH1 DH ER0"},
    {"tomorrow", "T AH0 M AA1 R OW0"},
    {"into", "IH1 N T UW0"},
    {"onto", "AA1 N T UW0"},
    {"under", "AH1 N D ER0"},
    {"after", "AE1 F T ER0"},
    {"never", "N EH1 V ER0"},
    {"always", "AO1 L W EY0 Z"},
    {"maybe", "M EY1 B IY0"},
    {"real", "R IY1 L"},
    {"really", "R IY1 L IY0"},
    {"quiet", "K W AY1 AH0 T"},
    {"quite", "K W AY1 T"},
};

}  // namespace

bool EnglishExceptionLexicon::parseKeys(const std::string& keys,
                                        std::vector<EnglishPhoneme>& phonemes,
                                        std::vector<PhonemeStress>& stress) {
    phonemes.clear();
    stress.clear();
    std::size_t i = 0;
    while (i < keys.size()) {
        while (i < keys.size() &&
               std::isspace(static_cast<unsigned char>(keys[i]))) ++i;
        if (i >= keys.size()) break;
        const std::size_t start = i;
        while (i < keys.size() &&
               !std::isspace(static_cast<unsigned char>(keys[i]))) ++i;
        std::string token = keys.substr(start, i - start);
        int digit = -1;
        if (!token.empty() &&
            std::isdigit(static_cast<unsigned char>(token.back()))) {
            digit = token.back() - '0';
            token.pop_back();
            if (token.empty()) return false;
        }
        EnglishPhoneme phoneme = EnglishPhoneme::AA;
        if (!englishPhonemeFromKey(token.c_str(), phoneme)) return false;
        const bool vowel = englishPhonemeIsVowel(phoneme);
        if (vowel) {
            if (digit < 0) return false;
            PhonemeStress s = PhonemeStress::None;
            if (!phonemeStressFromDigit(digit, s)) return false;
            phonemes.push_back(phoneme);
            stress.push_back(s);
        } else {
            if (digit >= 0) return false;
            phonemes.push_back(phoneme);
            stress.push_back(PhonemeStress::None);
        }
    }
    return !phonemes.empty();
}

bool EnglishExceptionLexicon::lookup(const std::string& word,
                                     std::vector<EnglishPhoneme>& phonemes,
                                     std::vector<PhonemeStress>& stress) {
    std::string lowered;
    lowered.reserve(word.size());
    for (char c : word)
        lowered.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    for (const LexiconRow& row : kRows) {
        if (lowered == row.word)
            return parseKeys(row.keys, phonemes, stress);
    }
    return false;
}

bool EnglishExceptionLexicon::contains(const std::string& word) {
    std::vector<EnglishPhoneme> phonemes;
    std::vector<PhonemeStress> stress;
    return lookup(word, phonemes, stress);
}

std::size_t EnglishExceptionLexicon::size() {
    return sizeof(kRows) / sizeof(kRows[0]);
}
