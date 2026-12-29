#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"

EnglishPhonemeFeatures EnglishPhonemeTraits::features(EnglishPhoneme p) {
    EnglishPhonemeFeatures f;
    f.vowel = englishPhonemeIsVowel(p);
    f.consonant = englishPhonemeIsConsonant(p);
    f.voiced = englishPhonemeIsVoiced(p);
    switch (p) {
        case EnglishPhoneme::IY:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.high = true; f.tense = true; f.continuant = true; break;
        case EnglishPhoneme::IH:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.high = true; f.continuant = true; break;
        case EnglishPhoneme::EY:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.tense = true; f.diphthong = true; f.continuant = true; break;
        case EnglishPhoneme::EH:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.continuant = true; break;
        case EnglishPhoneme::AE:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.low = true; f.continuant = true; break;
        case EnglishPhoneme::AA:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.low = true; f.tense = true; f.continuant = true; break;
        case EnglishPhoneme::AO:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.low = true; f.rounded = true; f.continuant = true; break;
        case EnglishPhoneme::OW:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.rounded = true; f.tense = true; f.diphthong = true; f.continuant = true; break;
        case EnglishPhoneme::UH:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.high = true; f.rounded = true; f.continuant = true; break;
        case EnglishPhoneme::UW:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.high = true; f.rounded = true; f.tense = true; f.continuant = true; break;
        case EnglishPhoneme::AH:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.continuant = true; break;
        case EnglishPhoneme::ER:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.rhotic = true;
            f.continuant = true; break;
        case EnglishPhoneme::AY:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.front = true;
            f.low = true; f.diphthong = true; f.continuant = true; break;
        case EnglishPhoneme::AW:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.low = true; f.rounded = true; f.diphthong = true; f.continuant = true; break;
        case EnglishPhoneme::OY:
            f.manner = PhonemeManner::Vowel; f.sonorant = true; f.back = true;
            f.low = true; f.rounded = true; f.diphthong = true; f.continuant = true; break;
        case EnglishPhoneme::P:
            f.manner = PhonemeManner::Plosive; f.labial = true; break;
        case EnglishPhoneme::B:
            f.manner = PhonemeManner::Plosive; f.labial = true; break;
        case EnglishPhoneme::T:
            f.manner = PhonemeManner::Plosive; f.coronal = true; break;
        case EnglishPhoneme::D:
            f.manner = PhonemeManner::Plosive; f.coronal = true; break;
        case EnglishPhoneme::K:
            f.manner = PhonemeManner::Plosive; f.dorsal = true; break;
        case EnglishPhoneme::G:
            f.manner = PhonemeManner::Plosive; f.dorsal = true; break;
        case EnglishPhoneme::CH:
            f.manner = PhonemeManner::Affricate; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::JH:
            f.manner = PhonemeManner::Affricate; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::F:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.labial = true; break;
        case EnglishPhoneme::V:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.labial = true; break;
        case EnglishPhoneme::TH:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; break;
        case EnglishPhoneme::DH:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; break;
        case EnglishPhoneme::S:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::Z:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::SH:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::ZH:
            f.manner = PhonemeManner::Fricative; f.continuant = true; f.coronal = true; f.strident = true; break;
        case EnglishPhoneme::HH:
            f.manner = PhonemeManner::Fricative; f.continuant = true;
            f.glottal = true; break;
        case EnglishPhoneme::M:
            f.manner = PhonemeManner::Nasal; f.nasal = true; f.sonorant = true; f.labial = true; break;
        case EnglishPhoneme::N:
            f.manner = PhonemeManner::Nasal; f.nasal = true; f.sonorant = true; f.coronal = true; break;
        case EnglishPhoneme::NG:
            f.manner = PhonemeManner::Nasal; f.nasal = true; f.sonorant = true; f.dorsal = true; break;
        case EnglishPhoneme::L:
            f.manner = PhonemeManner::Liquid; f.sonorant = true; f.lateral = true; f.coronal = true; break;
        case EnglishPhoneme::R:
            f.manner = PhonemeManner::Liquid; f.sonorant = true; f.rhotic = true; f.coronal = true; break;
        case EnglishPhoneme::W:
            f.manner = PhonemeManner::Glide; f.sonorant = true; f.labial = true; f.rounded = true; break;
        case EnglishPhoneme::Y:
            f.manner = PhonemeManner::Glide; f.sonorant = true; f.front = true;
            f.dorsal = true; break;
        case EnglishPhoneme::Count:
            break;
    }
    return f;
}
