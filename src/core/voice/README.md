# Core Voice and Speech

Provider-independent voice, speech synthesis, timing, phoneme/viseme mapping,
audio playback contracts, dialogue, speech recognition, microphone capture,
vocalization synthesis and audio-driven facial fallback. Tier 0: no Vulkan,
window, UI, network or external speech dependency. See [API.md](API.md).

| File | Purpose |
|---|---|
| `CharacterVoiceProfile.hpp/.cpp` | Persistent per-character voice profile (identity, language, accent, pitch/range/variation, rate, resonance, breathiness, roughness, intensity, expressiveness, pause, provider, pronunciation map), JSON/codec/save/load and `VoiceProfileLibrary`. |
| `VoiceExpression.hpp/.cpp` | 13 vocal delivery states and parameter-based approximations (pitch, range, rate, intensity, breathiness, roughness, resonance, jitter, tremor, whisper/shout/laugh/cry, articulation). |
| `VocalizationType.hpp/.cpp` | Nonverbal vocalization enum (inhale, exhale, sigh, laugh, chuckle, cough, throat clear, surprised, effort, backchannel) and timing/intensity parameters. |
| `Phoneme.hpp/.cpp` | 43 ARPAbet-like + Portuguese NH/LH phoneme symbols, keys/display/from-key and vowel/consonant/voiced/plosive/fricative/nasal/liquid/glide/rounded/wide/open predicates. |
| `PhonemeEvent.hpp`, `VisemeEvent.hpp`, `WordTiming.hpp` | Timed phoneme, viseme and word records. |
| `SpeechAlignmentSource.hpp/.cpp` | Explicit alignment provenance (`PhonemeTiming`, `WordTiming`, `EstimatedAudio`, `Manual`). |
| `SpeechTiming.hpp/.cpp`, `SpeechTimingJson.hpp/.cpp` | Utterance timing/alignment payload, lookup helpers and deterministic JSON codec. |
| `NormalizedText.hpp`, `TextNormalizer.hpp/.cpp` | Language-aware text normalization, abbreviations/numbers, sentence/word segmentation and punctuation pauses. |
| `PronunciationDictionary.hpp/.cpp` | Word-to-phoneme dictionary parsing, lookup, profile round-trip. |
| `PhonemeMapper.hpp/.cpp` | English/Portuguese grapheme-to-phoneme lexicons/rules and timed phoneme/word/viseme assignment. |
| `Viseme.hpp/.cpp`, `VisemeMapper.hpp/.cpp`, `VisemeTimeline.hpp/.cpp` | Reusable viseme classes/targets, language-aware phoneme mapping and smooth coarticulation sampler. |
| `SpeechSynthesisRequest.hpp`, `SpeechSynthesisResult.hpp`, `SpeechSynthesisProvider.hpp` | Provider-independent synthesis contract. |
| `BuiltinFormantSpeechProvider.hpp/.cpp` | Deterministic offline 48 kHz formant speech synthesizer (real audio from phoneme timing). |
| `MockSpeechSynthesisProvider.hpp/.cpp` | Deterministic test provider. |
| `ExternalCommandSpeechProvider.hpp/.cpp` | Optional command-template adapter (`VULKAN_TTS_COMMAND`); proportional alignment marked `EstimatedAudio` when no timing. |
| `SpeechSynthesisService.hpp/.cpp` | Provider registry, WAV+metadata cache with timing/schema/raw-WAV hash validation and corrupted-entry regeneration, async jobs, cancellation, hit/miss counters. |
| `WavCodec.hpp/.cpp` | 16-bit PCM WAV read/write helpers. |
| `SpeechPlaybackState.hpp/.cpp`, `SpeechAudioBackend.hpp` | Playback state enum and backend interface. |
| `MockSpeechAudioBackend.hpp/.cpp` | Deterministic in-memory playback backend with failure/device-loss injection. |
| `SpeechClipEventType.hpp/.cpp`, `SpeechClipEvent.hpp` | Utterance-relative gesture/expression/attention/breath/vocalization/transport events. |
| `DialogueLine.hpp`, `DialogueController.hpp`, `ScriptedDialogueController.hpp/.cpp` | Dialogue contract and scripted/test dialogue queue accepting text/lines/recognition. |
| `SpeechRecognitionResult.hpp`, `SpeechRecognitionProvider.hpp`, `MockSpeechRecognitionProvider.hpp/.cpp`, `FileSpeechRecognitionProvider.hpp/.cpp`, `SpeechRecognitionService.hpp/.cpp` | Provider-independent recognition, partial/final mock and transcript-file providers, opt-in service and history. |
| `SpeechMicrophoneCapture.hpp`, `MockSpeechMicrophoneCapture.hpp/.cpp` | Optional microphone capture interface and deterministic mock capture. |
| `AudioFacialAnalysis.hpp`, `AudioFacialAnalyzer.hpp/.cpp` | Coarse energy/speech-activity/spectral fallback (explicitly `EstimatedAudio`) and manual alignment. |
| `VocalizationSynthesizer.hpp/.cpp` | Deterministic procedural non-speech vocalization synthesis. |

Related: [character profiles](../character/README.md),
[character speech runtime](../../world/characters/README.md),
[miniaudio backends](../../app/controllers/README.md).
| `ExternalCommandSpeechRecognitionProvider.hpp/.cpp` | Optional command-template STT adapter (`VULKAN_STT_COMMAND`, `{audio}`/`{output}`/`{language}`); buffers audio, runs local external recognizer and parses `confidence|speaker|text` or plain transcript; no partial claims. |

New original speech frontend: [phoneme/README.md](phoneme/README.md) (reviewed in [docs/english_phoneme_engine.tex](../../../docs/english_phoneme_engine.tex)).


Real-time formant synthesizer: [formant/README.md](formant/README.md) (report: [docs/real_time_formant_synthesizer.tex](../../../docs/real_time_formant_synthesizer.tex)).

Real-time prosody engine: [prosody/README.md](prosody/README.md) (report: [docs/real_time_speech_engine_prosody.tex](../../../docs/real_time_speech_engine_prosody.tex)).

Voice identity engine: [identity/README.md](identity/README.md) (report: [docs/real_time_speech_voice_identity.tex](../../../docs/real_time_speech_voice_identity.tex)).

Real-time streaming speech engine: [streaming/README.md](streaming/README.md) (report: [docs/real_time_speech_streaming_audio_engine.tex](../../../docs/real_time_speech_streaming_audio_engine.tex)).

Coarticulation and phonetic transitions: [coarticulation/README.md](coarticulation/README.md) (report: [docs/real_time_speech_coarticulation.tex](../../../docs/real_time_speech_coarticulation.tex)).

Glottal source and excitation model: [glottal/README.md](glottal/README.md) (report: [docs/real_time_speech_glottal_source.tex](../../../docs/real_time_speech_glottal_source.tex)).

Vocal-tract and articulatory model: [tract/README.md](tract/README.md) (report: [docs/real_time_speech_vocal_tract_articulation.tex](../../../docs/real_time_speech_vocal_tract_articulation.tex)).

Objective speech diagnostics: [diagnostics/README.md](diagnostics/README.md) (report: [docs/real_time_speech_intelligibility_refinement.tex](../../../docs/real_time_speech_intelligibility_refinement.tex)).

Expressive delivery and emotional style: [expressive/README.md](expressive/README.md) (report: [docs/real_time_speech_expressive_delivery.tex](../../../docs/real_time_speech_expressive_delivery.tex)).

Runtime audio/cache/corpus validation: [scripts/test_speech_runtime_audio.sh](../../../scripts/test_speech_runtime_audio.sh)
(`tests/speech_runtime_audio_test.cpp`), [scripts/generate_speech_validation_corpus.sh](../../../scripts/generate_speech_validation_corpus.sh)
(`tests/speech_validation_corpus_generator.cpp`, `scripts/speech_validation_metrics.py`),
closure report [docs/speech_engine_runtime_validation_closure.tex](../../../docs/speech_engine_runtime_validation_closure.tex)
and evidence under `logs/speech-engine-validation/`. No human listening or
naturalness evaluation is performed or claimed.
