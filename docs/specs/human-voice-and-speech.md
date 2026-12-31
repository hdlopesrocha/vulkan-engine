# Human Voice, Speech, Lip-Synchronization and Vocal Expression Specification

## 1. Scope and preserved contracts

This opt-in layer adds actual speech synthesis, provider-independent voice
profiles, asynchronous synthesis/caching, 3D audio playback, phoneme/viseme
lip sync, anatomical lip/jaw/tongue articulation, vocal expression, breathing
and nonverbal vocalizations, conversation coordination with the social
runtime, optional speech recognition/microphone capture, dialogue integration,
Animation Studio speech authoring and deterministic recording/playback.

Preserved contracts: 192-byte `DynamicSdfBodyGpu`, 112-byte character
primitives, 212-word skin sidecar, frozen water SPIR-V SHA-256
`41437efa2de121f5f05e36ffebe989d5b8742427fa33f77dbd812cf0b540eac1`, 150-track
`HumanWalkAnimation`, anatomy/locomotion/interaction/social validation suites
and existing scene/weather documents. No FEM, separate physics engine, mesh
reconstruction, unrelated skinning renderer, hardcoded LLM, cloud/API-key
dependency or validated emotion inference is introduced.

## 2. Voice profiles

`CharacterVoiceProfile` (`src/core/voice/CharacterVoiceProfile.*`) fields:
`id`, `name`, `voiceIdentity`, `language`, `accent`, `basePitchHz`
(70–320), `pitchRangeSemitones` (0–24), `pitchVariation` (0–1),
`speakingRate` (0.5–2.0), `resonance` (0–1), `breathiness` (0–1),
`roughness` (0–1), `intensity` (0–1), `expressiveness` (0–1),
`pauseDuration` (0–1.5 s), `provider`, and case-insensitive pronunciation
map (word → phoneme keys). Profiles serialize under `.vkvoice`,
round-trip through `saveToFile/loadFromFile`, load/save via
`VoiceProfileLibrary`, and embed in `CharacterDefinition::voice` (legacy
definitions default). Voice parameters are never derived from appearance or
identity.

## 3. Text normalization, pronunciation and timing

`TextNormalizer::normalize(text, language, pauseDuration, NormalizedText)`
expands English/Portuguese abbreviations and numbers, segments sentences and
words, and assigns comma/semicolon/colon/sentence pauses.
`PronunciationDictionary` parses space/hyphen-separated phoneme keys and
overrides built-in lexicons. `PhonemeMapper::wordToPhonemes` checks the
dictionary, English/Portuguese lexicons and rule-based fallbacks (digraphs,
vowel pairs, silent-e, Portuguese nasal endings and palatals). Timing assigns
vowel/consonant durations with stress and speaking rate; `SpeechTiming` stores
duration, sample rate, language, alignment source/confidence, phonemes, words
and visemes.

Phonemes (43): `SIL AA AE AH AO AW AY EH ER EY IH IY OW OY UH UW P B T D K G
F V TH DH S Z SH ZH CH JH M N NG L R W Y HH NH LH`.

## 4. Visemes and coarticulation

`Viseme` (13): silence, closed, bilabial, labiodental, dental, alveolar,
postalveolar, velar, open, rounded, wide, neutral, tongue-visible.
`VisemeMapper::visemeFor(phoneme, language)` is language-aware (e.g. `R` →
velar for `pt*`, postalveolar for English; `NH` → postalveolar; `LH` →
alveolar). `VisemeTarget` has jawOpen, lipRound, lipProtrude, lipSpread,
lipCompress, lipContact, labiodental, upperLipRaise, lowerLipDepress,
tongueHeight, tongueTip, tongueRetract, tongueExtension, teethVisible,
cheekRaise, nasolabial and intensity.

`VisemeTimeline` builds compact-support smooth kernels with anticipation
before the event and release after it, weighted by event weight and
coarticulation (plosives 0.20, fricatives 0.30, liquids/glides 0.40, vowels
0.55). Sampling blends neighbouring visemes for natural transitions.

## 5. Anatomical articulation

`FacialParameters` adds `speechLipContact`, `speechLabiodental`,
`speechTongueHeight`, `speechTongueTip`, `speechTongueRetract`,
`speechTongueExtension`, `speechTeethVisible` (all 0..1, default 0,
serialized under `anatomy.face`, hashed and used by incremental face
rebuilds). `CharacterAnatomyBuilder` modifies the existing mouth block:
lip gap scales by `1 - 0.94*lipContact`; labiodental raises the lower lip and
retracts lip depth; teeth visibility raises upper/retracts lower lip and
enlarges cavity; tongue sweep is raised/retracted/extended/tip-shifted and
clamped inside the oral cavity. No speech-specific primitive is added.
Perioral muscles (`orbicularis_oris`, `depressor_labii_inferioris`) couple to
contact/labiodental.

## 6. Providers and synthesis service

`SpeechSynthesisProvider`: `name`, `available`, `supportsPhonemeTiming`,
`synthesize(request, result, error)`.
- `BuiltinFormantSpeechProvider` (`builtin`): deterministic 48 kHz offline
  source-filter formant synthesis with plosive closure/burst, frication,
  nasal murmur, formant transitions, jitter/tremor/breath/roughness and
  expression modulation; preserves phoneme timing.
- `MockSpeechSynthesisProvider` (`mock`): deterministic tone/noise + timing.
- `ExternalCommandSpeechProvider` (`external`): optional command template from
  constructor or `VULKAN_TTS_COMMAND` with `{text}`, `{output}`, `{language}`,
  `{voice}`, `{rate}`, `{pitch}`; missing timing produces proportional
  alignment marked `EstimatedAudio` (confidence 0.35).

`SpeechSynthesisService` registers providers, selects default, computes
cache key (provider/text/voice hash/expression/rate/pitch/volume/cacheTag),
stores WAV + timing JSON metadata (including the source PCM `audioHash` and
raw-WAV `wavHash`), exposes `synthesizeSync`, async
`submit/poll/wait/cancel/cancelAll`, `pendingJobCount`, `cacheEntryCount`,
`clearCache`, hit/miss/synthesis counters. Missing providers return errors.
Cache reads validate provider identity, parseable timing metadata and the
stored raw-WAV hash before returning a hit; malformed metadata or corrupted
WAV payloads are treated as misses and regenerated rather than served as
degraded silent timing or mismatched audio.

## 7. Audio playback

`SpeechAudioBackend`: `available`, `play`, `stop`, `pause`, `resume`,
`setVolume`, `setPitch`, `setVoicePosition`, `setListener`, `update`,
`state`, `cursorSeconds`, `durationSeconds`, `stopAll`.
`MiniaudioSpeechAudioBackend` implements miniaudio 3D playback (16 voices,
inverse attenuation, listener pose, pause/resume/stop, lazy init,
`VULKAN_NO_AUDIO` disable, graceful error). `MockSpeechAudioBackend` provides
deterministic cursor/state/volume/pitch/position/listener and failure
injection. `SpeechPlaybackState`: Stopped, Playing, Paused, Interrupted,
Error.

## 8. Runtime and conversation

`CharacterSpeechRuntime` (max 16 participants, fixed step default 1/120 s):
`configure`, `reset`, `clear`, `advance`, `advanceTo`, `seekTo`, `stepOnce`,
`refreshCurrent`; profile/participant controls (`setVoiceProfile`,
`setParticipantActive/Position`); `submitSpeech`, `submitPreparedUtterance`,
`waitForUtterance`, `synthesizePendingNow`; `interruptSpeech(id, resumeAfter)`,
`pauseSpeech`, `resumeSpeech`, `stopSpeech`, `clearUtterances`;
`setExpression`, `triggerVocalization`, `triggerDialogueEvent`; dialogue
(`setDialogueController`, `submitDialogueLine/Text`, `submitRecognitionResult`);
conversation (`setConversationEnabled`, `setAllowOverlap`,
`setBackchannelEnabled`, `setTurnDuration`, `start/stopConversation`);
social (`setSocialRuntime`, `syncSocialCues`, `buildSocialCues`);
diagnostics (`sample`, `state`, `utterance(s)`, counts, cache/latency);
`applyToProfile`, `applyToPose`, `breath`; `parseSceneConfiguration`.
Fixed-step order: synthesis poll → dialogue update → conversation/turn-taking
→ participant breathing/vocalization/utterance update → samples/social cues.
Moving/stationary synchronization uses scene/controller time; no heap
allocation is required for per-step viseme sampling. Listeners receive
backchannel vocalizations and social events; dialogue events trigger
gestures/expressions/attention/breath/vocalizations at utterance-relative
times. `CharacterSpeechSample`, `State`, `Articulation`, `Utterance` are plain
copyable data.

## 9. Vocal expression, breathing and vocalizations

`VoiceExpression` (13): Neutral, Happy, Excited, Sad, Angry, Concerned,
Curious, Calm, Whispering, Shouting, Tired, Laughing, Crying;
`voiceExpressionParameters` adjusts pitch, range, rate, intensity,
breathiness, roughness, resonance, jitter, tremor, whisper, shout, laugh, cry
and articulation scale. Voice expression also blends facial action weights.
`VocalizationType` (11): None, Inhale, Exhale, Sigh, Laugh, Chuckle, Cough,
ThroatClear, Surprised, Effort, Backchannel. `VocalizationSynthesizer`
generates deterministic non-speech audio; runtime plays cached WAVs and drives
facial actions. Breathing combines resting phase, pre-speech inhale,
speech-phase modulation, post-speech exhale and occasional deterministic
sighs; controller feeds breath to torso/chest/shoulder geometry.

## 10. Speech input and dialogue

`SpeechRecognitionProvider` (`name`, `available`, `supportsPartials`,
`supportsSpeakerAssignment`, `start`, `stop`, `feedAudio`, `poll`, `reset`);
providers: `MockSpeechRecognitionProvider`, `FileSpeechRecognitionProvider`
(line `confidence|speaker|text` optional) and optional
`ExternalCommandSpeechRecognitionProvider` (`VULKAN_STT_COMMAND` with
`{audio}`/`{output}`/`{language}`, no partial claims). `SpeechRecognitionService` keeps
microphone disabled by default; `setMicrophoneEnabled(true)` required;
`startListening/stopListening`, `feedAudio`, `poll`, history and counts.
`SpeechMicrophoneCapture` + `MockSpeechMicrophoneCapture` /
`MiniaudioMicrophoneCapture` provide opt-in capture; controller polls capture
in `update`. `DialogueController` / `ScriptedDialogueController` accept
prewritten/scripted text, external text and final recognition results; no LLM
is hardcoded.

## 11. Audio fallback

`AudioFacialAnalyzer::analyze` computes energy, speech activity, spectral
centroid, openness/rounding envelopes and 20 ms coarse viseme events, marking
`EstimatedAudio` with confidence 0.25. `manualAlignment` creates
`Manual` timing from supplied phonemes. Never reported as phoneme timing.

## 12. Scene, Studio and Animation Studio

Scene block `sceneConfiguration.voice` (alias `speech`): `provider`,
`cacheDirectory`, `conversationEnabled`, `allowOverlap`,
`backchannelEnabled`, `turnDuration`, `participants` (`id`, `name`, `active`,
`position`, `yawDeg`, `voice`), `dialogue` (`speakerId`, `listenerId`,
`text`, `language`, `voiceProfileId`, `expression`, `startTime`, `duration`,
`interrupt`, `events`). Validation scene
`assets/scenes/human-voice-speech-validation.vkscene` has four participants
(English and pt-PT), pronunciation entries, dialogue and events.

`HumanCharacterStudioController` exposes speech runtime/recognition/capture,
profile/provider/cache/audio backend control, submission/synthesis wait,
pause/resume/interrupt, expression/vocalization/event triggers, conversation
controls, speech recognition/microphone controls, diagnostics and baked
channels `Character.Face.Speech.{LipContact,Labiodental,Tongue.Height,
Tongue.Tip,Tongue.Retract,Tongue.Extension,TeethVisible}`,
`Character.Speech.*` metadata and additional
`Character.Social.Participant.<n>.Face.Speech.*` channels.
`HumanCharacterStudioWidget` adds 23rd Voice & Speech section.

`AnimationProject` adds `speechTracks` (`SpeechTrack` name/muted/clips;
`SpeechClip` id, participantIndex, text, voiceProfileId, language, provider,
audioPath, startTime, duration, expression, timing, events, interrupt,
overlapAllowed, cacheHit, synthesisLatencyMs, visemeIntensity). Serialized
under `speechTracks`; projects can be previewed/baked by
`AnimationStudioController` (`generateSpeechClip`, `regenerateSpeechClip`,
`previewSpeechClip`, `stopSpeechPreview`, `bakeSpeechClipToActiveSequence`,
`speechClipCount`, `speechClip`) and edited in the Speech & Dialogue
Animation Studio section.

## 13. Validation, tests and benchmark

`HumanVoiceSpeechValidationProject`: 12 demos × 4 views = 48 sequences:
short_sentence, vowels, bilabial_labiodental, longer_pauses,
speaking_gesture, emotional_delivery, listener_reacting,
two_character_conversation, multiple_speakers, laughing_return,
speaking_while_moving, recorded_playback; views closeup_front,
closeup_three_quarter, medium_front, medium_three_quarter. Autotest mode
`VULKAN_ANIMATION_AUTOTEST=human_voice_speech_validation` (aliases
`human-voice-speech-validation`, `human_voice_speech`, `human-voice-speech`,
`human_voice`, `human-voice`), `VULKAN_HUMAN_VOICE_SEQUENCE`,
`VULKAN_HUMAN_VOICE_STILLS`, `VULKAN_HUMAN_VOICE_AUDIO`,
`VULKAN_HUMAN_VOICE_SCENE`/`VULKAN_HUMAN_SPEECH_SCENE`,
`VULKAN_GENERATE_SCENE=human-voice-speech-validation`.

CPU suites: `scripts/test_human_voice.sh` → `human_voice_test` (246 checks)
and `human_voice_studio_test` (79 checks); phase-specific CPU runners
`test_english_phoneme.sh` (181), `test_formant_synthesizer.sh` (132),
`test_prosody_engine.sh` (79), `test_coarticulation.sh` (42),
`test_glottal_source.sh` (60), `test_vocal_tract.sh` (88),
`test_voice_identity.sh` (69), `test_streaming_audio_engine.sh` (183),
`test_streaming_miniaudio_bridge.sh`, `test_intelligibility_refinement.sh`
(160) and `test_expressive_delivery.sh` (255). Benchmark
`scripts/bench_human_voice.sh` writes
`logs/human-voice-and-speech-upgrade/measurement/benchmark.{json,log}`.
Runtime audio validation: `scripts/test_speech_runtime_audio.sh` builds
`tests/speech_runtime_audio_test.cpp` (**60 checks** plus **48** fallback
checks with `VULKAN_NO_AUDIO=1**) covering offline synthesis/WAV integrity,
deterministic disk cache, corrupted metadata/WAV fallback regeneration,
coarse `EstimatedAudio` fallback, real miniaudio playback/pause/resume/stop
cursor state and streaming-source attachment; it writes summaries under
`logs/speech-engine-validation/runtime/`.
Listening corpus: `scripts/generate_speech_validation_corpus.sh` builds
`tests/speech_validation_corpus_generator.cpp` (**75 original procedural
WAVs**, 13 categories, 120.574 s) under
`logs/speech-engine-validation/audio/` with a JSON manifest and runs
`scripts/speech_validation_metrics.py` for SHA-256, PCM16/48 kHz/mono format
integrity, duration/RMS/peak/DC/clipping/sample-step/silence/pause/spectral/
F0 metrics, category coverage and deterministic-rerun hash equality (75/75),
plus objective rate-duration and pitch-F0 comparisons. Full report:
`docs/speech_engine_runtime_validation_closure.tex`. Validation
audio/captures/logs under `logs/human-voice-and-speech-upgrade/` and
`logs/speech-engine-validation/`.

## 14. Limitations

Built-in formant synthesis is robotic vs neural TTS; external providers are
optional. Cross-platform audio playback is not bit-exact (fixed-step
animation and recorded assets are deterministic). Audio fallback is coarse
and explicitly estimated. Articulation is analytic SDF deformation, not a
physical oral-cavity simulation. No human listening, intelligibility or
naturalness evaluation was executed or is claimed; the diagnostic corpus and
protocol are provided for an external listener study. The real-device
playback/streaming check depends on the host audio backend and reports its
availability explicitly; `VULKAN_NO_AUDIO=1` validates explicit offline
fallback only.
