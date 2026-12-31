# Core Voice API

## CharacterVoiceProfile / VoiceProfileLibrary
- `struct CharacterVoiceProfile`: `id`, `name`, `voiceIdentity`, `language`, `accent`, `basePitchHz` (70..320), `pitchRangeSemitones` (0..24), `pitchVariation` (0..1), `speakingRate` (0.5..2.0), `resonance`, `breathiness`, `roughness`, `intensity`, `expressiveness` (0..1), `pauseDuration` (0..1.5 s), `provider`, `std::map<std::string,std::string> pronunciation`; `sanitize()`, `valid()`, `toJson()`, `fromJson(node,error)`, `contentHash()`, `saveToFile(path,error)`, `loadFromFile(path,error)`.
- `class VoiceProfileLibrary`: `static save(profile,directory,pathOut,error)`, `load(path,out,error)`, `loadDirectory(directory,out,error)`.

## Expressions / vocalizations / phonemes / visemes
- `enum class VoiceExpression : uint32_t { Neutral, Happy, Excited, Sad, Angry, Concerned, Curious, Calm, Whispering, Shouting, Tired, Laughing, Crying, Count }`; `voiceExpressionKey/DisplayName/FromKey`; `struct VoiceExpressionParameters`; `voiceExpressionParameters(expression)`.
- `enum class VocalizationType : uint32_t { None, Inhale, Exhale, Sigh, Laugh, Chuckle, Cough, ThroatClear, Surprised, Effort, Backchannel, Count }`; key/display/from-key; `struct VocalizationParameters vocalizationParameters(type)`.
- `enum class Phoneme : uint32_t { Silence, AA, AE, AH, AO, AW, AY, EH, ER, EY, IH, IY, OW, OY, UH, UW, P, B, T, D, K, G, F, V, TH, DH, S, Z, SH, ZH, CH, JH, M, N, NG, L, R, W, Y, HH, NH, LH, Count }`; key/display/from-key and predicates.
- `enum class Viseme : uint32_t { Silence, Closed, Bilabial, Labiodental, Dental, Alveolar, Postalveolar, Velar, Open, Rounded, Wide, Neutral, TongueVisible, Count }`; key/display/from-key; `struct VisemeTarget`; `visemeTarget(viseme)`.
- `struct PhonemeEvent { phoneme,startTime,duration,stress,language; endTime(),valid() }`; `struct VisemeEvent { viseme,startTime,duration,weight,coarticulation; endTime(),valid() }`; `struct WordTiming { word,startTime,duration,phonemeStart,phonemeCount; endTime(),valid() }`.
- `enum class SpeechAlignmentSource : uint32_t { None, PhonemeTiming, WordTiming, EstimatedAudio, Manual, Count }`; key/display/from-key.
- `struct SpeechTiming { durationSeconds,sampleRate,language,alignmentSource,confidence,phonemes,visemes,words; valid(),hasPhonemeTiming(),phonemeAt(t),visemeAt(t),wordAt(t) }`; `speechTimingToJson/FromJson`; `speechClipEventToJson/FromJson`.
- `struct SpeechClipEventType` enum (`Gesture,Expression,Attention,Breath,Vocalization,Pause,Resume,Interrupt`), key/display/from-key; `struct SpeechClipEvent { time,type,key,value,targetId; valid() }`.

## Text / pronunciation / mapping
- `struct NormalizedText { original,normalized,language,sentences,words,wordPauses,sentencePauses; empty() }`.
- `class TextNormalizer`: `static normalize(text,language,pauseDuration,out,error)`, `numberToWords(value,language)`, `expandAbbreviations(text,language)`.
- `class PronunciationDictionary`: `entries`, `clear()`, `size()`, `add(word,phonemeKeys,error)`, `add(word,vector<Phoneme>)`, `lookup(word,out)`, `loadFromProfile(profile,error)`, `applyToProfile(profile)`.
- `class PhonemeMapper`: `textToPhonemes(normalized,profile,dictionary,outPhonemes,outWords,outDuration,error)`, `buildTiming(normalized,profile,dictionary,out,error)`, `wordToPhonemes(word,language,dictionary)`, `phonemeDuration(phoneme,stress,speakingRate)`.
- `class VisemeMapper`: `visemeFor(phoneme,language)`, `targetFor(phoneme,language)`, `buildVisemes(phonemes,language,out)`.
- `class VisemeTimeline`: `setEvents(events)`, `clear()`, `empty()`, `events()`, `sample(time,dominant)`, `eventAt(time)`.

## Synthesis / cache / WAV
- `struct SpeechSynthesisRequest { text,voice,expression,rateScale,pitchScale,volume,provider,useCache,cacheTag; sanitize() }`; `struct SpeechSynthesisResult { success,error,provider,audioPath,pcm,sampleRate,durationSeconds,timing,cached,synthesisMs,audioHash,cacheKey }`.
- `class SpeechSynthesisProvider`: `name()`, `available()`, `supportsPhonemeTiming()`, `synthesize(request,result,error)`.
- `BuiltinFormantSpeechProvider`, `MockSpeechSynthesisProvider`, `ExternalCommandSpeechProvider` (`commandTemplate`, env `VULKAN_TTS_COMMAND`).
- `class SpeechSynthesisService`: `registerProvider`, `setDefaultProvider/defaultProvider/providerNames/provider`, `setCacheDirectory/cacheDirectory`, `cacheKey`, `cacheEntryCount`, `clearCache`, `synthesizeSync`, `submit`, `poll`, `wait`, `cancel`, `cancelAll`, `pendingJobCount`, `cacheHits/cacheMisses/synthesisCount`. Cache metadata stores `provider`, `durationSeconds`, `sampleRate`, `audioHash` (source float PCM FNV-1a) and `wavHash` (raw WAV bytes FNV-1a); a cache read requires matching provider, valid `SpeechTiming` JSON, readable WAV and matching `wavHash`, otherwise it is a miss and regenerates/overwrites the entry.
- `class WavCodec`: `writeMono16`, `writeMono16ToMemory`, `readMono`, `readMonoFromMemory`.

## Playback / dialogue / recognition / capture / fallback
- `enum class SpeechPlaybackState : uint32_t { Stopped, Playing, Paused, Interrupted, Error, Count }`; key/display/from-key.
- `class SpeechAudioBackend`: `name`, `available`, `play`, `stop`, `pause`, `resume`, `setVolume`, `setPitch`, `setVoicePosition`, `setListener`, `update`, `state`, `cursorSeconds`, `durationSeconds`, `stopAll`.
- `class MockSpeechAudioBackend`: same + `setAvailable`, `setFailNextPlay`, `playCount/stopCount/failureCount`, `listenerPosition`, `voicePosition/Volume/Pitch/Path`.
- `struct DialogueLine { speakerId,listenerId,text,voiceProfileId,language,expression,startTime,duration,interrupt,events; valid() }`.
- `class DialogueController`: `submitLine`, `submitText`, `submitRecognition`, `update`, `clear`, `pending`.
- `class ScriptedDialogueController`: same + `loadScript`, `setSequentialDelay`, `currentTime`, `setCurrentTime`.
- `struct SpeechRecognitionResult { text,isFinal,confidence,language,speakerId,startTime,endTime,provider; valid() }`.
- `class SpeechRecognitionProvider`; `MockSpeechRecognitionProvider` (`setAvailable`, `setScript`, `setChunksUntilFinal`); `FileSpeechRecognitionProvider` (`setTranscriptPath`, `transcriptPath`).
- `class SpeechRecognitionService`: `registerProvider`, `setProvider/providerName/providerNames`, `setMicrophoneEnabled/microphoneEnabled`, `listening`, `language`, `startListening`, `stopListening`, `feedAudio`, `poll`, `clearHistory`, `history`, `partialCount/finalCount`.
- `class SpeechMicrophoneCapture`; `MockSpeechMicrophoneCapture` (`setAvailable`, `setChunkCountLimit`).
- `class AudioFacialAnalyzer`: `static analyze(mono,sampleRate,out,error)`, `manualAlignment(phonemes,duration,language,out,error)`; `struct AudioFacialAnalysis`.
- `class VocalizationSynthesizer`: `static synthesize(type,voice,expression,pcm,sampleRate,error)`.
- `ExternalCommandSpeechRecognitionProvider` (`name="external-stt"`, env `VULKAN_STT_COMMAND`, no partials, optional speaker assignment).
