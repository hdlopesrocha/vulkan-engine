// CPU integration test for Human Character Studio ownership of the voice,
// speech, lip-sync, vocal-expression, breathing, conversation and speech-input
// runtime, scene parsing, animation channels, diagnostics and authoring APIs.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/app/controllers/HumanCharacterStudioController.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "src/core/character/FacialAction.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/MockSpeechAudioBackend.hpp"
#include "src/core/voice/MockSpeechMicrophoneCapture.hpp"
#include "src/core/voice/SpeechRecognitionResult.hpp"
#include "src/core/voice/VocalizationType.hpp"
#include "src/core/voice/VoiceExpression.hpp"
#include "src/world/characters/CharacterSpeechRuntime.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"

static int gChecks = 0;
static int gFailures = 0;

static void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
    }
}

int main() {
    const std::string scenePath =
        "assets/scenes/human-voice-speech-validation.vkscene";
    SceneDocument document;
    std::string loadError;
    check(document.loadFromFile(scenePath, &loadError),
          "studio test loads voice validation scene: " + loadError);
    check(document.validate(&loadError),
          "voice validation scene validates: " + loadError);

    SceneDocumentLibrary library;
    std::string libraryError;
    check(library.loadBuiltins(&libraryError),
          "built-in scene library loads: " + libraryError);
    check(library.documents().size() >= 45u,
          "built-in scene library includes at least 45 scenes (" +
              std::to_string(library.documents().size()) + ")");
    check(library.findByType("human-voice-speech-validation") != nullptr,
          "built-in scene library exposes voice validation scene");

    HumanCharacterStudioController controller;
    check(controller.configure(&document),
          "studio controller configures from voice scene document");
    check(controller.configured() &&
              controller.configuredDocument() == &document,
          "studio controller tracks configured scene document");
    check(controller.speechConfigured() && controller.speechEnabled(),
          "studio configures and enables speech runtime for voice scene");
    check(controller.speechParticipantCount() == 4u,
          "studio creates four speech participants");
    check(controller.speechRuntime().participantCount() == 4u,
          "speech runtime owns four participants");
    check(controller.bodies().size() == 4u,
          "studio publishes four combined character field bodies");
    check(controller.diagnostics().speechEnabled &&
              controller.diagnostics().speechParticipantCount == 4u,
          "studio diagnostics report speech runtime");
    check(controller.speechProvider() == "builtin",
          "studio uses builtin provider from scene");
    check(controller.speechRuntime().conversationEnabled(),
          "scene conversation enabled in speech runtime");

    // Distinct explicit voice profiles.
    bool distinct = true;
    for (size_t i = 0; i < 4u; ++i) {
        const CharacterVoiceProfile& p = controller.speechVoiceProfile(i);
        check(p.valid(), "voice profile valid");
        check(!p.id.empty() && !p.name.empty(),
              "voice profile has identity/name");
        for (size_t j = i + 1; j < 4u; ++j) {
            if (p.id == controller.speechVoiceProfile(j).id ||
                std::abs(p.basePitchHz -
                         controller.speechVoiceProfile(j).basePitchHz) < 1.0f)
                distinct = false;
        }
    }
    check(distinct, "four participants have distinct voice profiles");
    check(controller.speechVoiceProfile(2u).language == "pt-PT",
          "scene assigns Portuguese voice profile");

    // Voice profile editing.
    CharacterVoiceProfile edited = controller.speechVoiceProfile(0u);
    edited.basePitchHz = 155.0f;
    edited.breathiness = 0.30f;
    edited.pronunciation["hello"] = "HH AH L OW";
    check(controller.setSpeechVoiceProfile(0u, edited),
          "studio edits voice profile");
    check(std::abs(controller.speechVoiceProfile(0u).basePitchHz - 155.0f) <
              0.01f,
          "edited voice profile applied");

    // Mock audio backend + speech submission.
    MockSpeechAudioBackend backend;
    controller.setSpeechAudioBackend(&backend);
    controller.setSpeechCacheDirectory(
        "logs/human-voice-and-speech-upgrade/tests/tmp/studio_cache");
    const uint64_t uid = controller.submitSpeech(
        0u, "Hello, I am speaking clearly.", VoiceExpression::Happy, 1.0f,
        1.0f, 1.0f, 0.0, false,
        {{0.1, SpeechClipEventType::Gesture, "open-hand-explain", 0.8f, 0u}});
    check(uid != 0u, "studio submits speech utterance");
    std::string synthError;
    check(controller.waitForSpeechSynthesis(uid, &synthError),
          "studio waits for speech synthesis: " + synthError);
    const CharacterSpeechUtterance* utterance = controller.speechUtterance(uid);
    check(utterance && utterance->prepared && utterance->timing.valid(),
          "studio utterance prepared with timing");
    check(!utterance->audioPath.empty() &&
              std::filesystem::exists(utterance->audioPath),
          "studio utterance has audio asset");

    // Advance controller update and verify lip sync + diagnostics.
    float time = 0.0f;
    bool sawSpeaking = false, sawLipContact = false, sawTongue = false;
    for (int i = 0; i < 90; ++i) {
        time += 1.0f / 60.0f;
        controller.update(time);
        const CharacterSpeechSample& s = controller.speechSample(0u);
        if (s.speaking) sawSpeaking = true;
        if (s.articulation.lipContact > 0.4f) sawLipContact = true;
        if (s.articulation.tongueTip > 0.3f) sawTongue = true;
    }
    check(sawSpeaking, "studio update advances speech runtime");
    check(sawLipContact, "studio lip sync drives bilabial closure");
    check(sawTongue, "studio lip sync drives tongue articulation");
    check(controller.diagnostics().speechSpeakingCount >= 1u ||
              controller.diagnostics().speechActiveUtteranceId == uid,
          "studio diagnostics report speech activity");
    check(controller.diagnostics().speechAlignmentSource ==
              static_cast<uint32_t>(SpeechAlignmentSource::PhonemeTiming),
          "studio diagnostics report phoneme alignment");
    check(controller.diagnostics().speechCacheHits +
              controller.diagnostics().speechCacheMisses >= 1u,
          "studio diagnostics report cache counters");
    check(controller.speechSample(0u).breath >= 0.0f &&
              controller.speechSample(0u).breath <= 1.0f,
          "studio speech breath in range");

    // Pause / resume / interrupt / vocalization / expression.
    check(controller.pauseSpeech(0u), "studio pauses speech");
    controller.update(time + 0.05f);
    check(controller.speechSample(0u).paused, "studio reports paused speech");
    check(controller.resumeSpeech(0u), "studio resumes speech");
    controller.update(time + 0.10f);
    check(controller.interruptSpeech(0u, false), "studio interrupts speech");
    check(controller.speechRuntime().interruptionCount() >= 1u,
          "studio interruption counted");
    check(controller.setSpeechExpression(0u, VoiceExpression::Sad),
          "studio sets vocal expression");
    check(controller.triggerVocalization(0u, VocalizationType::Laugh),
          "studio triggers vocalization");
    controller.update(time + 0.15f);
    check(controller.speechSample(0u).vocalization == VocalizationType::Laugh ||
              controller.speechSample(0u).vocalizationCount >= 1u,
          "studio vocalization active/counted");

    // Conversation controls.
    controller.setSpeechConversationEnabled(true);
    controller.setSpeechAllowOverlap(true);
    controller.setSpeechBackchannelEnabled(true);
    controller.setSpeechTurnDuration(3.0);
    const uint64_t c1 = controller.submitSpeech(
        0u, "How are you today?", VoiceExpression::Curious, 1.0f, 1.0f, 1.0f,
        0.0, false, {});
    const uint64_t c2 = controller.submitSpeech(
        1u, "I am well, thank you.", VoiceExpression::Happy, 1.0f, 1.0f, 1.0f,
        0.0, false, {});
    check(c1 && c2, "studio submits conversation utterances");
    check(controller.synthesizePendingSpeech(&synthError),
          "studio synthesizes conversation utterances");
    check(controller.startSpeechConversation(
              controller.speechRuntime().participantId(0u)),
          "studio starts speech conversation");
    for (int i = 0; i < 30; ++i) {
        time += 1.0f / 60.0f;
        controller.update(time);
    }
    check(controller.speechRuntime().speakingCount() >= 1u,
          "studio conversation has speaking participant");
    check(controller.stopSpeechConversation(),
          "studio stops speech conversation");

    // Speech recognition / microphone controls.
    check(!controller.microphoneEnabled(),
          "studio microphone disabled by default");
    std::string recError;
    check(!controller.startSpeechListening("en", &recError),
          "studio rejects listening without microphone opt-in");
    controller.setMicrophoneEnabled(true);
    check(controller.microphoneEnabled(), "studio enables microphone explicitly");
    controller.setSpeechRecognitionProvider("mock-stt");
    check(controller.startSpeechListening("en", &recError),
          "studio starts speech recognition");
    std::vector<float> audio(4800, 0.1f);
    check(controller.feedSpeechRecognitionAudio(audio.data(), audio.size(),
                                                48000, &recError),
          "studio feeds recognition audio");
    check(controller.feedSpeechRecognitionAudio(audio.data(), audio.size(),
                                                48000, &recError),
          "studio feeds second recognition chunk");
    SpeechRecognitionResult rec;
    bool gotPartial = false, gotFinal = false;
    while (controller.pollSpeechRecognition(rec)) {
        if (!rec.isFinal) gotPartial = true;
        if (rec.isFinal) {
            gotFinal = true;
            check(controller.submitRecognitionResult(rec),
                  "studio submits final recognition result");
        }
    }
    check(gotPartial, "studio receives partial recognition");
    check(gotFinal, "studio receives final recognition");
    controller.stopSpeechListening();

    // Optional microphone capture backend (explicit opt-in still required).
    MockSpeechMicrophoneCapture capture;
    capture.setChunkCountLimit(2);
    controller.setSpeechMicrophoneCapture(&capture);
    check(capture.available(), "mock microphone capture available");
    check(controller.startSpeechListening("en", &recError),
          "studio starts microphone capture");
    check(controller.speechMicrophoneCapturing(),
          "studio reports microphone capturing");
    for (int i = 0; i < 2; ++i) controller.update(time + 0.1f * (i + 1));
    bool captureFinal = false;
    while (controller.pollSpeechRecognition(rec)) {
        if (rec.isFinal) captureFinal = true;
    }
    check(captureFinal, "microphone capture feeds recognition to final result");
    controller.stopSpeechListening();
    check(!controller.speechMicrophoneCapturing(),
          "studio stops microphone capture");
    controller.setSpeechMicrophoneCapture(nullptr);

    // Animation channels: baked playback disables live speech and applies
    // speech articulation fields.
    std::unordered_map<std::string, AnimationValue> values;
    values["Character.Speech.Enabled"] = AnimationValue::fromBool(false);
    values["Character.Face.Speech.LipContact"] = AnimationValue::fromFloat(0.9f);
    values["Character.Face.Speech.Tongue.Tip"] = AnimationValue::fromFloat(0.7f);
    values["Character.Face.Action.JawOpen"] = AnimationValue::fromFloat(0.2f);
    controller.applyAnimationValues(values);
    check(!controller.speechEnabled(),
          "baked playback disables live speech runtime");
    check(std::abs(controller.anatomyProfile().face.speechLipContact - 0.9f) <
              0.01f,
          "baked lip-contact channel applied");
    check(std::abs(controller.anatomyProfile().face.speechTongueTip - 0.7f) <
              0.01f,
          "baked tongue-tip channel applied");
    AnimationValue out;
    check(controller.currentPropertyValue("Character.Face.Speech.LipContact",
                                          out) &&
              std::abs(out.component(0) - 0.9f) < 0.01f,
          "speech property readback");
    check(controller.currentPropertyValue("Character.Speech.Enabled", out) &&
              !out.boolValue(),
          "speech enabled property readback");

    // Reset / seek / provider controls.
    check(controller.resetSpeech(), "studio resets speech runtime");
    check(controller.seekSpeech(0.5) &&
              std::abs(controller.speechRuntime().simulationTime() - 0.5) <
                  0.02,
          "studio seeks speech runtime deterministically");
    controller.setSpeechProvider("mock");
    check(controller.speechProvider() == "mock",
          "studio switches synthesis provider");
    const auto providers = controller.speechProviderNames();
    check(std::find(providers.begin(), providers.end(), "builtin") !=
              providers.end(),
          "studio exposes provider list");

    // Animation project speech track serialization.
    AnimationProject project;
    project.ensureDefaultSequence();
    SpeechTrack track;
    track.name = "Speech";
    SpeechClip clip;
    clip.id = "clip_1";
    clip.participantIndex = 0u;
    clip.text = "Serialized speech clip.";
    clip.voiceProfileId = "voice.1";
    clip.language = "en";
    clip.provider = "builtin";
    clip.audioPath = "voice_cache/test.wav";
    clip.startTime = 0.5;
    clip.duration = 1.2;
    clip.expression = VoiceExpression::Happy;
    clip.timing.durationSeconds = 1.2;
    clip.timing.sampleRate = 48000;
    clip.timing.language = "en";
    clip.timing.alignmentSource = SpeechAlignmentSource::PhonemeTiming;
    clip.timing.confidence = 1.0f;
    PhonemeEvent pe;
    pe.phoneme = Phoneme::AA;
    pe.startTime = 0.0;
    pe.duration = 0.2;
    pe.language = "en";
    clip.timing.phonemes.push_back(pe);
    VisemeEvent ve;
    ve.viseme = Viseme::Open;
    ve.startTime = 0.0;
    ve.duration = 0.2;
    clip.timing.visemes.push_back(ve);
    WordTiming wt;
    wt.word = "Serialized";
    wt.startTime = 0.0;
    wt.duration = 0.2;
    clip.timing.words.push_back(wt);
    clip.events.push_back({0.1, SpeechClipEventType::Gesture,
                           "open-hand-explain", 0.8f, 0u});
    clip.visemeIntensity = 0.85f;
    track.clips.push_back(clip);
    project.speechTracks.push_back(track);
    const std::string serialized = project.serialize();
    AnimationProject loaded;
    std::string parseError;
    check(loaded.deserialize(serialized, &parseError),
          "animation project speech track deserializes: " + parseError);
    check(loaded.speechTracks.size() == 1u &&
              loaded.speechTracks[0].clips.size() == 1u,
          "speech track/clip roundtrip");
    const SpeechClip& loadedClip = loaded.speechTracks[0].clips[0];
    check(loadedClip.text == clip.text &&
              loadedClip.voiceProfileId == clip.voiceProfileId &&
              loadedClip.audioPath == clip.audioPath &&
              std::abs(loadedClip.startTime - clip.startTime) < 1.0e-6 &&
              std::abs(loadedClip.visemeIntensity - 0.85f) < 1.0e-4f,
          "speech clip metadata roundtrip");
    check(loadedClip.timing.phonemes.size() == 1u &&
              loadedClip.timing.visemes.size() == 1u &&
              loadedClip.timing.words.size() == 1u &&
              loadedClip.timing.alignmentSource ==
                  SpeechAlignmentSource::PhonemeTiming,
          "speech clip timing roundtrip");
    check(loadedClip.events.size() == 1u &&
              loadedClip.events[0].key == "open-hand-explain",
          "speech clip event roundtrip");
    check(loaded.contentHash() == project.contentHash(),
          "animation project speech content hash stable");

    std::cout << "human_voice_studio_test: " << gChecks << " checks, "
              << gFailures << " failures\n";
    return gFailures == 0 ? 0 : 1;
}
