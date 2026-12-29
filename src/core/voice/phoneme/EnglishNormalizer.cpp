#include "src/core/voice/phoneme/EnglishNormalizer.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace {

bool decodeUtf8(const std::string& text, std::size_t offset, uint32_t& codepoint,
                std::size_t& length) {
    codepoint = 0;
    length = 0;
    if (offset >= text.size()) return false;
    const unsigned char c0 = static_cast<unsigned char>(text[offset]);
    if (c0 < 0x80u) {
        codepoint = c0;
        length = 1;
        return true;
    }
    std::size_t need = 0;
    uint32_t value = 0;
    if ((c0 & 0xE0u) == 0xC0u) {
        need = 2;
        value = c0 & 0x1Fu;
    } else if ((c0 & 0xF0u) == 0xE0u) {
        need = 3;
        value = c0 & 0x0Fu;
    } else if ((c0 & 0xF8u) == 0xF0u) {
        need = 4;
        value = c0 & 0x07u;
    } else {
        return false;
    }
    if (offset + need > text.size()) return false;
    for (std::size_t i = 1; i < need; ++i) {
        const unsigned char ci =
            static_cast<unsigned char>(text[offset + i]);
        if ((ci & 0xC0u) != 0x80u) return false;
        value = (value << 6u) | (ci & 0x3Fu);
    }
    if ((need == 2 && value < 0x80u) ||
        (need == 3 && value < 0x800u) ||
        (need == 4 && value < 0x10000u) ||
        (value >= 0xD800u && value <= 0xDFFFu) ||
        value > 0x10FFFFu) {
        return false;
    }
    codepoint = value;
    length = need;
    return true;
}

bool isAsciiLetter(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool isAsciiDigit(char c) { return c >= '0' && c <= '9'; }
bool isAsciiWordByte(char c) { return isAsciiLetter(c) || isAsciiDigit(c) || c == '\''; }

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::string lowerAsciiString(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) out.push_back(lowerAscii(c));
    return out;
}

bool startsWithIgnoreCase(const std::string& text, std::size_t pos,
                          const char* needle) {
    std::size_t i = 0;
    while (needle[i] != '\0') {
        if (pos + i >= text.size()) return false;
        if (lowerAscii(text[pos + i]) != lowerAscii(needle[i])) return false;
        ++i;
    }
    return true;
}

const char* const kOnes[] = {
    "zero", "one", "two", "three", "four", "five", "six", "seven", "eight",
    "nine", "ten", "eleven", "twelve", "thirteen", "fourteen", "fifteen",
    "sixteen", "seventeen", "eighteen", "nineteen"};
const char* const kTens[] = {
    "", "", "twenty", "thirty", "forty", "fifty", "sixty", "seventy",
    "eighty", "ninety"};

void appendBelowThousand(long long value, std::vector<std::string>& out) {
    if (value >= 100) {
        out.push_back(kOnes[value / 100]);
        out.push_back("hundred");
        value %= 100;
    }
    if (value >= 20) {
        out.push_back(kTens[value / 10]);
        if (value % 10 != 0) out.push_back(kOnes[value % 10]);
    } else if (value > 0) {
        out.push_back(kOnes[value]);
    }
}

std::vector<std::string> cardinalWords(uint64_t value) {
    std::vector<std::string> out;
    if (value == 0u) {
        out.emplace_back("zero");
        return out;
    }
    static const char* const kScales[] = {
        "", "thousand", "million", "billion", "trillion",
        "quadrillion", "quintillion"};
    std::vector<std::pair<uint64_t, int>> groups;
    int scale = 0;
    while (value > 0u && scale < 7) {
        groups.emplace_back(value % 1000u, scale);
        value /= 1000u;
        ++scale;
    }
    bool first = true;
    for (auto it = groups.rbegin(); it != groups.rend(); ++it) {
        if (it->first == 0u) continue;
        if (!first) out.emplace_back(" ");
        appendBelowThousand(static_cast<long long>(it->first), out);
        if (it->second > 0) out.emplace_back(kScales[it->second]);
        first = false;
    }
    return out;
}

std::string ordinalizeWord(const std::string& word) {
    if (word == "one") return "first";
    if (word == "two") return "second";
    if (word == "three") return "third";
    if (word == "four") return "fourth";
    if (word == "five") return "fifth";
    if (word == "six") return "sixth";
    if (word == "seven") return "seventh";
    if (word == "eight") return "eighth";
    if (word == "nine") return "ninth";
    if (word == "ten") return "tenth";
    if (word == "eleven") return "eleventh";
    if (word == "twelve") return "twelfth";
    if (word == "thirteen") return "thirteenth";
    if (word == "fourteen") return "fourteenth";
    if (word == "fifteen") return "fifteenth";
    if (word == "sixteen") return "sixteenth";
    if (word == "seventeen") return "seventeenth";
    if (word == "eighteen") return "eighteenth";
    if (word == "nineteen") return "nineteenth";
    if (word == "twenty") return "twentieth";
    if (word == "thirty") return "thirtieth";
    if (word == "forty") return "fortieth";
    if (word == "fifty") return "fiftieth";
    if (word == "sixty") return "sixtieth";
    if (word == "seventy") return "seventieth";
    if (word == "eighty") return "eightieth";
    if (word == "ninety") return "ninetieth";
    if (word == "hundred") return "hundredth";
    if (word == "thousand") return "thousandth";
    if (word == "million") return "millionth";
    if (word == "billion") return "billionth";
    if (word == "trillion") return "trillionth";
    if (word == "zero") return "zeroth";
    if (!word.empty() && word.back() == 'y') {
        return word.substr(0, word.size() - 1) + "ieth";
    }
    return word + "th";
}

std::vector<std::string> ordinalWords(uint64_t value) {
    std::vector<std::string> words = cardinalWords(value);
    if (!words.empty() && words.back() != " ") {
        words.back() = ordinalizeWord(words.back());
    }
    std::vector<std::string> filtered;
    for (const std::string& w : words)
        if (w != " ") filtered.push_back(w);
    return filtered;
}

std::vector<std::string> digitWords(const std::string& digits) {
    std::vector<std::string> out;
    for (char c : digits) {
        if (c >= '0' && c <= '9')
            out.emplace_back(kOnes[c - '0']);
    }
    return out;
}

std::vector<std::string> expandContraction(const std::string& word) {
    struct Row { const char* contraction; const char* first; const char* second; };
    static const Row kRows[] = {
        {"aren't", "are", "not"}, {"can't", "can", "not"},
        {"couldn't", "could", "not"}, {"didn't", "did", "not"},
        {"doesn't", "does", "not"}, {"don't", "do", "not"},
        {"hadn't", "had", "not"}, {"hasn't", "has", "not"},
        {"haven't", "have", "not"}, {"he'd", "he", "would"},
        {"he'll", "he", "will"}, {"he's", "he", "is"},
        {"how's", "how", "is"}, {"i'd", "i", "would"},
        {"i'll", "i", "will"}, {"i'm", "i", "am"},
        {"i've", "i", "have"}, {"isn't", "is", "not"},
        {"it's", "it", "is"}, {"let's", "let", "us"},
        {"mustn't", "must", "not"}, {"needn't", "need", "not"},
        {"she'd", "she", "would"}, {"she'll", "she", "will"},
        {"she's", "she", "is"}, {"shouldn't", "should", "not"},
        {"that's", "that", "is"}, {"there's", "there", "is"},
        {"they'd", "they", "would"}, {"they'll", "they", "will"},
        {"they're", "they", "are"}, {"they've", "they", "have"},
        {"wasn't", "was", "not"}, {"we'd", "we", "would"},
        {"we'll", "we", "will"}, {"we're", "we", "are"},
        {"we've", "we", "have"}, {"weren't", "were", "not"},
        {"what's", "what", "is"}, {"where's", "where", "is"},
        {"who's", "who", "is"}, {"won't", "will", "not"},
        {"wouldn't", "would", "not"}, {"you'd", "you", "would"},
        {"you'll", "you", "will"}, {"you're", "you", "are"},
        {"you've", "you", "have"}};
    for (const Row& row : kRows) {
        if (word == row.contraction)
            return {row.first, row.second};
    }
    return {};
}

bool parseUnsigned(const std::string& digits, uint64_t& out) {
    if (digits.empty()) return false;
    uint64_t value = 0;
    for (char c : digits) {
        if (!isAsciiDigit(c)) return false;
        const uint64_t d = static_cast<uint64_t>(c - '0');
        if (value > (std::numeric_limits<uint64_t>::max() - d) / 10u)
            return false;
        value = value * 10u + d;
    }
    out = value;
    return true;
}

void addDiagnostic(EnglishNormalizedText& out, const char* code,
                   const std::string& token, const std::string& message,
                   uint32_t offset) {
    EnglishDiagnostic d;
    d.code = code;
    d.token = token;
    d.message = message;
    d.offset = offset;
    out.diagnostics.push_back(std::move(d));
}

struct Builder {
    const std::string& text;
    EnglishNormalizedText& out;
    std::uint32_t sentenceIndex = 0;
    std::uint32_t wordCount = 0;
    bool sentenceHasContent = false;
    std::vector<std::string> spokenParts;

    Builder(const std::string& input, EnglishNormalizedText& target)
        : text(input), out(target) {}

    void emitWord(const std::string& original, const std::string& normalized,
                  SpeechTokenKind kind, uint32_t begin, uint32_t end) {
        EnglishToken token;
        token.original = original;
        token.normalized = normalized;
        token.kind = kind;
        token.beginByte = begin;
        token.endByte = end;
        token.sentenceIndex = sentenceIndex;
        out.tokens.push_back(std::move(token));
        const uint32_t tokenIndex =
            static_cast<uint32_t>(out.tokens.size() - 1u);
        ++wordCount;
        sentenceHasContent = true;
        spokenParts.push_back(normalized);
        EnglishBoundaryMarker marker;
        marker.kind = EnglishBoundaryKind::Word;
        marker.tokenIndex = tokenIndex;
        marker.wordIndex = wordCount;
        marker.pauseSeconds = 0.0;
        out.boundaries.push_back(marker);
    }

    void emitPunctuation(const std::string& original,
                         const std::string& normalized, uint32_t begin,
                         uint32_t end) {
        EnglishToken token;
        token.original = original;
        token.normalized = normalized;
        token.kind = SpeechTokenKind::Punctuation;
        token.beginByte = begin;
        token.endByte = end;
        token.sentenceIndex = sentenceIndex;
        out.tokens.push_back(std::move(token));
        const uint32_t tokenIndex =
            static_cast<uint32_t>(out.tokens.size() - 1u);
        EnglishBoundaryKind kind = EnglishBoundaryKind::Comma;
        double pause = 0.0;
        bool hasBoundary = true;
        bool sentenceEnd = false;
        if (normalized == ",") {
            kind = EnglishBoundaryKind::Comma;
            pause = 0.12;
        } else if (normalized == ";" || normalized == ":") {
            kind = EnglishBoundaryKind::Clause;
            pause = 0.20;
        } else if (normalized == ".") {
            kind = EnglishBoundaryKind::Sentence;
            pause = 0.30;
            sentenceEnd = true;
        } else if (normalized == "?") {
            kind = EnglishBoundaryKind::Question;
            pause = 0.30;
            sentenceEnd = true;
        } else if (normalized == "!") {
            kind = EnglishBoundaryKind::Exclamation;
            pause = 0.30;
            sentenceEnd = true;
        } else if (normalized == "-" || normalized == "--") {
            kind = EnglishBoundaryKind::Clause;
            pause = 0.15;
        } else if (normalized == "...") {
            kind = EnglishBoundaryKind::Sentence;
            pause = 0.35;
            sentenceEnd = true;
        } else {
            hasBoundary = false;
        }
        if (hasBoundary) {
            EnglishBoundaryMarker marker;
            marker.kind = kind;
            marker.tokenIndex = tokenIndex;
            marker.wordIndex = wordCount;
            marker.pauseSeconds = pause;
            marker.sentenceEnd = sentenceEnd;
            out.boundaries.push_back(marker);
        }
        if (sentenceEnd) {
            ++sentenceIndex;
            sentenceHasContent = false;
        }
    }

    void emitUnsupported(const std::string& original, uint32_t begin,
                         uint32_t end, const char* code,
                         const std::string& message) {
        EnglishToken token;
        token.original = original;
        token.normalized = original;
        token.kind = SpeechTokenKind::Unsupported;
        token.beginByte = begin;
        token.endByte = end;
        token.sentenceIndex = sentenceIndex;
        out.tokens.push_back(std::move(token));
        addDiagnostic(out, code, original, message, begin);
    }

    void emitPunctuationToken(const std::string& original,
                              const std::string& normalized, uint32_t begin,
                              uint32_t end) {
        emitPunctuation(original, normalized, begin, end);
    }
};

void appendNumberWords(Builder& b, const std::vector<std::string>& words,
                       const std::string& original, uint32_t begin,
                       uint32_t end, SpeechTokenKind kind) {
    for (const std::string& word : words) {
        if (word != " ")
            b.emitWord(original, word, kind, begin, end);
    }
}

bool parseNumberToken(const std::string& text, std::size_t start,
                      std::size_t& endOut, std::string& integerDigits,
                      std::string& fractionDigits, bool& hasDecimal,
                      bool& hasOrdinal, bool& hasPercent, bool& hasGrouping,
                      int& ordinalSuffix) {
    std::size_t i = start;
    std::string digits;
    bool grouping = false;
    while (i < text.size()) {
        if (isAsciiDigit(text[i])) {
            digits.push_back(text[i]);
            ++i;
        } else if (text[i] == ',' && i + 1 < text.size() &&
                   isAsciiDigit(text[i + 1])) {
            std::size_t j = i + 1;
            int count = 0;
            while (j < text.size() && isAsciiDigit(text[j])) {
                ++j;
                ++count;
            }
            if (count == 3 && !digits.empty()) {
                for (std::size_t k = i + 1; k < j; ++k)
                    digits.push_back(text[k]);
                grouping = true;
                i = j;
            } else {
                break;
            }
        } else {
            break;
        }
    }
    if (digits.empty()) return false;
    integerDigits = digits;
    fractionDigits.clear();
    hasDecimal = false;
    hasOrdinal = false;
    hasPercent = false;
    hasGrouping = grouping;
    ordinalSuffix = 0;
    if (i + 1 < text.size() && text[i] == '.' && isAsciiDigit(text[i + 1])) {
        hasDecimal = true;
        ++i;
        while (i < text.size() && isAsciiDigit(text[i])) {
            fractionDigits.push_back(text[i]);
            ++i;
        }
    }
    if (!hasDecimal && i + 1 < text.size()) {
        const std::string suffix = lowerAsciiString(text.substr(i, 2));
        if (suffix == "st" || suffix == "nd" || suffix == "rd" ||
            suffix == "th") {
            hasOrdinal = true;
            ordinalSuffix = (suffix == "st" ? 1 : suffix == "nd" ? 2 :
                             suffix == "rd" ? 3 : 4);
            i += 2;
        }
    }
    if (i < text.size() && text[i] == '%') {
        hasPercent = true;
        ++i;
    }
    endOut = i;
    return true;
}


}  // namespace

bool EnglishNormalizer::normalize(const std::string& text,
                                  EnglishNormalizedText& out,
                                  std::string* error) {
    return normalize(text, SpeechDialect::GeneralAmericanEnglish, out, error);
}

bool EnglishNormalizer::normalize(const std::string& text,
                                  SpeechDialect dialect,
                                  EnglishNormalizedText& out,
                                  std::string* error) {
    out = EnglishNormalizedText{};
    out.dialect = dialect;
    out.originalText = text;
    if (dialect != SpeechDialect::GeneralAmericanEnglish) {
        if (error) *error = "unsupported English dialect";
        return false;
    }
    if (text.empty()) {
        if (error) *error = "text is empty";
        return false;
    }
    Builder b(text, out);
    std::size_t i = 0;
    while (i < text.size()) {
        const unsigned char raw = static_cast<unsigned char>(text[i]);
        if (raw < 0x80u) {
            const char c = text[i];
            if (std::isspace(raw)) {
                ++i;
                continue;
            }
            // Dotted abbreviations are checked before ordinary word scanning.
            bool dottedHandled = false;
            {
                struct DottedAbbrev { const char* key; const char* expansion; };
                static const DottedAbbrev kDotted[] = {
                    {"e.g.", "for example"}, {"i.e.", "that is"}};
                for (const DottedAbbrev& row : kDotted) {
                    const std::size_t len =
                        std::char_traits<char>::length(row.key);
                    bool matches = false;
                    if (i + len <= text.size() &&
                        (i + len == text.size() ||
                         !isAsciiWordByte(text[i + len]))) {
                        matches = true;
                        for (std::size_t k = 0; k < len; ++k)
                            if (lowerAscii(text[i + k]) != row.key[k]) {
                                matches = false;
                                break;
                            }
                    }
                    if (!matches) continue;
                    const std::string orig = text.substr(i, len);
                    const std::string expansion = row.expansion;
                    std::size_t pos = 0;
                    while (pos < expansion.size()) {
                        std::size_t space = expansion.find(' ', pos);
                        if (space == std::string::npos)
                            space = expansion.size();
                        b.emitWord(orig, expansion.substr(pos, space - pos),
                                   SpeechTokenKind::Abbreviation,
                                   static_cast<uint32_t>(i),
                                   static_cast<uint32_t>(i + len));
                        pos = space + 1;
                    }
                    i += len;
                    dottedHandled = true;
                    break;
                }
            }
            if (dottedHandled) continue;
            // Safe dollar currency prefix.
            if (c == '$' && i + 1 < text.size() &&
                (isAsciiDigit(text[i + 1]) ||
                 (text[i + 1] == '-' && i + 2 < text.size() &&
                  isAsciiDigit(text[i + 2])))) {
                const std::size_t begin = i;
                std::size_t end = i + 1;
                bool neg = false;
                if (text[end] == '-') {
                    neg = true;
                    ++end;
                }
                std::string intDigits;
                std::string fracDigits;
                bool hasDecimal = false, hasOrdinal = false, hasPercent = false,
                     hasGrouping = false;
                int suffix = 0;
                std::size_t numberEnd = end;
                if (parseNumberToken(text, end, numberEnd, intDigits, fracDigits,
                                     hasDecimal, hasOrdinal, hasPercent,
                                     hasGrouping, suffix)) {
                    const std::string orig = text.substr(begin, numberEnd - begin);
                    if (neg) b.emitWord(orig, "minus", SpeechTokenKind::Number, static_cast<uint32_t>(begin), static_cast<uint32_t>(numberEnd));
                    uint64_t whole = 0;
                    if (parseUnsigned(intDigits, whole)) {
                        appendNumberWords(b, cardinalWords(whole), orig,
                                          static_cast<uint32_t>(begin),
                                          static_cast<uint32_t>(numberEnd),
                                          SpeechTokenKind::Number);
                        if (whole == 1u && !hasDecimal)
                            b.emitWord(orig, "dollar", SpeechTokenKind::Number,
                                       static_cast<uint32_t>(begin),
                                       static_cast<uint32_t>(numberEnd));
                        else if (!hasDecimal)
                            b.emitWord(orig, "dollars", SpeechTokenKind::Number,
                                       static_cast<uint32_t>(begin),
                                       static_cast<uint32_t>(numberEnd));
                    } else {
                        appendNumberWords(b, digitWords(intDigits), orig,
                                          static_cast<uint32_t>(begin),
                                          static_cast<uint32_t>(numberEnd),
                                          SpeechTokenKind::Number);
                    }
                    if (hasDecimal && fracDigits.size() >= 2) {
                        b.emitWord(orig, "dollars", SpeechTokenKind::Number,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(numberEnd));
                        b.emitWord(orig, "and", SpeechTokenKind::Number,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(numberEnd));
                        uint64_t cents = 0;
                        if (parseUnsigned(fracDigits.substr(0, 2), cents)) {
                            appendNumberWords(b, cardinalWords(cents), orig,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                            b.emitWord(orig, cents == 1u ? "cent" : "cents",
                                       SpeechTokenKind::Number,
                                       static_cast<uint32_t>(begin),
                                       static_cast<uint32_t>(numberEnd));
                        }
                    }
                    i = numberEnd;
                    continue;
                }
            }
            if (isAsciiLetter(c) || c == '\'') {
                const std::size_t begin = i;
                std::string rawWord;
                while (i < text.size()) {
                    const unsigned char cc = static_cast<unsigned char>(text[i]);
                    if (cc < 0x80u) {
                        if (isAsciiLetter(static_cast<char>(cc)) ||
                            cc == '\'') {
                            rawWord.push_back(static_cast<char>(cc));
                            ++i;
                        } else {
                            break;
                        }
                    } else if (startsWithIgnoreCase(text, i, "\xE2\x80\x99")) {
                        rawWord.push_back('\'');
                        i += 3;
                    } else {
                        break;
                    }
                }
                const std::size_t end = i;
                std::string lower = lowerAsciiString(rawWord);
                // Abbreviation check is performed on the token + following '.'
                // when it starts with a letter.
                if (i < text.size() && text[i] == '.') {
                    const std::string withDot = lower + ".";
                    struct Abbrev {
                        const char* key;
                        const char* expansion;
                        bool ambiguous;
                    };
                    static const Abbrev kAbbrev[] = {
                        {"mr.", "mister", false}, {"mrs.", "missus", false},
                        {"ms.", "miss", false}, {"dr.", "doctor", false},
                        {"prof.", "professor", false}, {"vs.", "versus", false},
                        {"etc.", "et cetera", false}, {"e.g.", "for example", false},
                        {"i.e.", "that is", false}, {"st.", "st", true},
                        {"no.", "no", true}};
                    const Abbrev* matched = nullptr;
                    for (const Abbrev& row : kAbbrev)
                        if (withDot == row.key) matched = &row;
                    if (matched) {
                        if (matched->ambiguous) {
                            const std::string orig =
                                text.substr(begin, end + 1 - begin);
                            addDiagnostic(out, "ambiguous_abbreviation", orig,
                                          "abbreviation has multiple expansions; preserved for pronunciation",
                                          static_cast<uint32_t>(begin));
                            b.emitWord(orig, matched->expansion,
                                       SpeechTokenKind::Abbreviation,
                                       static_cast<uint32_t>(begin),
                                       static_cast<uint32_t>(end + 1));
                        } else {
                            std::string expansion = matched->expansion;
                            std::size_t pos = 0;
                            const std::string orig =
                                text.substr(begin, end + 1 - begin);
                            while (pos < expansion.size()) {
                                std::size_t space = expansion.find(' ', pos);
                                if (space == std::string::npos)
                                    space = expansion.size();
                                b.emitWord(orig, expansion.substr(pos, space - pos),
                                           SpeechTokenKind::Abbreviation,
                                           static_cast<uint32_t>(begin),
                                           static_cast<uint32_t>(end + 1));
                                pos = space + 1;
                            }
                        }
                        ++i;  // consume '.'
                        ++i;
                        continue;
                    }
                }
                // Contractions and possessives.
                const std::size_t apostrophe = lower.find('\'');
                if (apostrophe != std::string::npos) {
                    const std::vector<std::string> expansion =
                        expandContraction(lower);
                    if (!expansion.empty()) {
                        const std::string orig = text.substr(begin, end - begin);
                        for (const std::string& word : expansion) {
                            b.emitWord(orig, word, SpeechTokenKind::Contraction,
                                       static_cast<uint32_t>(begin),
                                       static_cast<uint32_t>(end));
                        }
                        continue;
                    }
                    if (lower.size() > 2 && lower.compare(lower.size() - 2, 2, "'s") == 0) {
                        const std::string orig = text.substr(begin, end - begin);
                        const std::string base = lower.substr(0, lower.size() - 2);
                        b.emitWord(orig, base, SpeechTokenKind::Possessive,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(end));
                        b.emitWord(orig, "'s", SpeechTokenKind::Clitic,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(end));
                        continue;
                    }
                    if (lower.size() > 2 && lower.back() == '\'') {
                        const std::string orig = text.substr(begin, end - begin);
                        const std::string base = lower.substr(0, lower.size() - 1);
                        b.emitWord(orig, base, SpeechTokenKind::Possessive,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(end));
                        continue;
                    }
                    // Remove internal apostrophes deterministically and flag.
                    std::string cleaned;
                    for (char cc : lower)
                        if (cc != '\'') cleaned.push_back(cc);
                    if (!cleaned.empty()) {
                        const std::string orig = text.substr(begin, end - begin);
                        addDiagnostic(out, "apostrophe_stripped", orig,
                                      "internal apostrophe removed for rule G2P",
                                      static_cast<uint32_t>(begin));
                        b.emitWord(orig, cleaned, SpeechTokenKind::Word,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(end));
                        continue;
                    }
                }
                if (!lower.empty()) {
                    const std::string orig = text.substr(begin, end - begin);
                    b.emitWord(orig, lower, SpeechTokenKind::Word,
                               static_cast<uint32_t>(begin),
                               static_cast<uint32_t>(end));
                    continue;
                }
                continue;
            }
            if (isAsciiDigit(c) ||
                (c == '-' && i + 1 < text.size() && isAsciiDigit(text[i + 1]) &&
                 (i == 0 || !isAsciiWordByte(text[i - 1])))) {
                const std::size_t begin = i;
                std::size_t end = i;
                bool neg = false;
                if (c == '-') {
                    neg = true;
                    ++end;
                }
                std::string intDigits, fracDigits;
                bool hasDecimal = false, hasOrdinal = false, hasPercent = false,
                     hasGrouping = false;
                int suffix = 0;
                std::size_t numberEnd = end;
                if (parseNumberToken(text, end, numberEnd, intDigits,
                                     fracDigits, hasDecimal, hasOrdinal,
                                     hasPercent, hasGrouping, suffix)) {
                    const std::string orig =
                        text.substr(begin, numberEnd - begin);
                    const std::string span = orig;
                    if (neg)
                        b.emitWord(span, "minus", SpeechTokenKind::Number,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(numberEnd));
                    if (hasDecimal) {
                        if (intDigits.size() > 1u && intDigits.front() == '0') {
                            addDiagnostic(out, "numeric_leading_zero", span,
                                          "leading zero read digit-by-digit",
                                          static_cast<uint32_t>(begin));
                            appendNumberWords(b, digitWords(intDigits), span,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                        } else {
                            uint64_t value = 0;
                            if (parseUnsigned(intDigits, value)) {
                                appendNumberWords(b, cardinalWords(value), span,
                                                  static_cast<uint32_t>(begin),
                                                  static_cast<uint32_t>(numberEnd),
                                                  SpeechTokenKind::Number);
                            } else {
                                addDiagnostic(out, "numeric_overflow", span,
                                              "integer exceeds supported range; read digits",
                                              static_cast<uint32_t>(begin));
                                appendNumberWords(b, digitWords(intDigits), span,
                                                  static_cast<uint32_t>(begin),
                                                  static_cast<uint32_t>(numberEnd),
                                                  SpeechTokenKind::Number);
                            }
                        }
                        b.emitWord(span, "point", SpeechTokenKind::Number,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(numberEnd));
                        appendNumberWords(b, digitWords(fracDigits), span,
                                          static_cast<uint32_t>(begin),
                                          static_cast<uint32_t>(numberEnd),
                                          SpeechTokenKind::Number);
                    } else {
                        uint64_t value = 0;
                        const bool leadingZero =
                            intDigits.size() > 1u && intDigits.front() == '0';
                        if (leadingZero) {
                            addDiagnostic(out, "numeric_leading_zero", span,
                                          "leading zero read digit-by-digit",
                                          static_cast<uint32_t>(begin));
                            appendNumberWords(b, digitWords(intDigits), span,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                        } else if (!parseUnsigned(intDigits, value)) {
                            addDiagnostic(out, "numeric_overflow", span,
                                          "number exceeds supported range; read digits",
                                          static_cast<uint32_t>(begin));
                            appendNumberWords(b, digitWords(intDigits), span,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                        } else if (hasOrdinal) {
                            if ((suffix == 1 && intDigits.size() >= 2 &&
                                 intDigits[intDigits.size() - 2] == '1') ||
                                (suffix == 2 && intDigits.size() >= 2 &&
                                 intDigits[intDigits.size() - 2] == '1') ||
                                (suffix == 3 && intDigits.size() >= 2 &&
                                 intDigits[intDigits.size() - 2] == '1')) {
                                addDiagnostic(out, "malformed_ordinal", span,
                                              "ordinal suffix does not match number; using ordinal form",
                                              static_cast<uint32_t>(begin));
                            }
                            appendNumberWords(b, ordinalWords(value), span,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                        } else {
                            if (intDigits.size() == 4 && value >= 1100u &&
                                value <= 2099u) {
                                addDiagnostic(out, "numeric_year_default_cardinal",
                                              span,
                                              "four-digit number in year range uses cardinal reading",
                                              static_cast<uint32_t>(begin));
                            }
                            appendNumberWords(b, cardinalWords(value), span,
                                              static_cast<uint32_t>(begin),
                                              static_cast<uint32_t>(numberEnd),
                                              SpeechTokenKind::Number);
                        }
                    }
                    if (hasPercent)
                        b.emitWord(span, "percent", SpeechTokenKind::Number,
                                   static_cast<uint32_t>(begin),
                                   static_cast<uint32_t>(numberEnd));
                    i = numberEnd;
                    continue;
                }
            }
            if (c == '\u0000') {  // unreachable placeholder for clarity
                ++i;
                continue;
            }
            // ASCII punctuation / symbols.
            switch (c) {
                case '.':
                    if (i + 2 < text.size() && text[i + 1] == '.' &&
                        text[i + 2] == '.') {
                        b.emitPunctuation("...", "...",
                                          static_cast<uint32_t>(i),
                                          static_cast<uint32_t>(i + 3));
                        i += 3;
                    } else {
                        b.emitPunctuation(".", ".",
                                          static_cast<uint32_t>(i),
                                          static_cast<uint32_t>(i + 1));
                        ++i;
                    }
                    continue;
                case ',': case ';': case ':': case '?': case '!':
                case '(': case ')': case '[': case ']': case '{': case '}':
                case '"': case '\'': case '-':
                    b.emitPunctuation(std::string(1, c), std::string(1, c),
                                      static_cast<uint32_t>(i),
                                      static_cast<uint32_t>(i + 1));
                    ++i;
                    continue;
                default:
                    break;
            }
            if (c == '/' || c == '&' || c == '+' || c == '=' || c == '@' ||
                c == '#' || c == '*' || c == '%' || c == '_' || c == '\\' ||
                c == '|' || c == '~' || c == '^' || c == '<' || c == '>') {
                b.emitUnsupported(std::string(1, c), static_cast<uint32_t>(i),
                                  static_cast<uint32_t>(i + 1),
                                  "unsupported_symbol",
                                  "symbol is not pronounced by the English frontend");
                ++i;
                continue;
            }
            // Other ASCII control/printable fallback.
            if (raw < 0x20u || raw == 0x7Fu) {
                ++i;
                continue;
            }
            b.emitUnsupported(std::string(1, c), static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + 1),
                              "unsupported_character",
                              "character is not supported by the English frontend");
            ++i;
            continue;
        }
        // Non-ASCII UTF-8.
        uint32_t cp = 0;
        std::size_t length = 0;
        if (!decodeUtf8(text, i, cp, length)) {
            b.emitUnsupported(text.substr(i, 1), static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + 1), "invalid_utf8",
                              "malformed UTF-8 byte sequence skipped");
            ++i;
            continue;
        }
        if (cp == 0x00A0u || cp == 0x2000u || cp == 0x2001u ||
            cp == 0x2002u || cp == 0x2003u || cp == 0x2009u ||
            cp == 0x202Fu) {
            i += length;
            continue;
        }
        if (cp == 0x2019u || cp == 0x2018u) {
            // Handled inside word scanning when adjacent to letters; treat a
            // standalone curly apostrophe as punctuation quote.
            b.emitPunctuation("'", "'", static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + length));
            i += length;
            continue;
        }
        if (cp == 0x2013u || cp == 0x2014u || cp == 0x2212u) {
            b.emitPunctuation("-", "-", static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + length));
            i += length;
            continue;
        }
        if (cp == 0x2026u) {
            b.emitPunctuation("...", "...", static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + length));
            i += length;
            continue;
        }
        if (cp == 0x201Cu || cp == 0x201Du || cp == 0x201Eu ||
            cp == 0x00ABu || cp == 0x00BBu) {
            b.emitPunctuation("\"", "\"", static_cast<uint32_t>(i),
                              static_cast<uint32_t>(i + length));
            i += length;
            continue;
        }
        std::string original = text.substr(i, length);
        b.emitUnsupported(original, static_cast<uint32_t>(i),
                          static_cast<uint32_t>(i + length),
                          "unsupported_character",
                          "non-ASCII character is not supported by the English frontend");
        i += length;
    }

    // Build spoken text.
    for (std::size_t k = 0; k < b.spokenParts.size(); ++k) {
        if (k > 0) out.spokenText.push_back(' ');
        out.spokenText += b.spokenParts[k];
    }
    if (!out.hasWords()) {
        if (error) *error = "text contains no pronounceable English words";
        return false;
    }
    return true;
}
