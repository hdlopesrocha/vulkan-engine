# Core Voice --- English Phoneme Frontend

Deterministic, original, CPU-only General American English text-to-phoneme
frontend. Tier 0: no audio synthesis, playback, Vulkan, UI, network, model or
external pronunciation dataset. See [API.md](API.md).

| File | Purpose |
|---|---|
| `SpeechDialect.hpp/.cpp` | Stable dialect selector (`GeneralAmericanEnglish` / `en-GA`), future language values reserved. |
| `EnglishPhoneme.hpp/.cpp` | Stable 39-symbol GA phoneme ID enum (15 vowels, 24 consonants), ARPAbet keys and class predicates. |
| `PhonemeManner.hpp/.cpp`, `EnglishPhonemeFeatures.hpp`, `EnglishPhonemeTraits.hpp/.cpp` | Language-neutral manner enum and per-phoneme articulatory feature lookup. |
| `PhonemeStress.hpp/.cpp` | `None`/`Secondary`/`Primary` lexical stress representation. |
| `SpeechTokenKind.hpp/.cpp` | Token classes (word, contraction, possessive, number, abbreviation, clitic, punctuation, symbol, unsupported). |
| `EnglishBoundaryKind.hpp/.cpp`, `EnglishBoundaryMarker.hpp` | Prosodic/sentence boundary kinds and markers with nominal pause hints and token/word/phoneme indices. |
| `EnglishToken.hpp`, `EnglishNormalizedText.hpp/.cpp` | Token record preserving source byte span/original slice/sentence index and normalized output. |
| `EnglishDiagnostic.hpp` | Stable diagnostic code + token/offset/message record. |
| `EnglishNormalizer.hpp/.cpp` | UTF-8-safe normalization, number/currency/percent/ordinal expansion, contractions/possessives, abbreviations, punctuation preservation and boundary creation. |
| `EnglishExceptionLexicon.hpp/.cpp` | Small project-authored exception lexicon with ARPAbet+stress parser and case-insensitive lookup. |
| `EnglishSyllable.hpp`, `EnglishWordPronunciation.hpp/.cpp` | Per-word phoneme/stress/syllable representation and stress pattern helper. |
| `EnglishSyllabifier.hpp/.cpp` | Maximal-onset syllabifier over phoneme sequences. |
| `EnglishPronunciationSource.hpp/.cpp` | Pronunciation provenance (exception lexicon, rule G2P, number expansion, clitic rule). |
| `EnglishG2p.hpp/.cpp` | Ordered rule G2P with inflection/allomorph handling, rule stress heuristics, unstressed reduction, clitic resolution and uncertainty diagnostics. |
| `EnglishPronunciationPlan.hpp/.cpp` | Complete plan: tokens, words, flat phoneme/stress stream, boundaries and diagnostics. |
| `EnglishPhonemeEngine.hpp/.cpp` | Public facade `analyze(text, dialect, plan, error)`. |

Related: [core voice](../README.md), [English phoneme engine report](../../../../docs/english_phoneme_engine.tex).
