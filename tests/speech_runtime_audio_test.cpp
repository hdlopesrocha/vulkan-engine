// Runtime validation for offline speech synthesis/cache, WAV integrity,
// real-device MiniaudioSpeechAudioBackend playback and streaming attachment.
// No microphone, network, external provider or prerecorded audio is used.
// When VULKAN_NO_AUDIO is set the test validates explicit audio fallback.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include <glm/glm.hpp>

#include "src/app/controllers/MiniaudioSpeechAudioBackend.hpp"
#include "src/core/voice/AudioFacialAnalysis.hpp"
#include "src/core/voice/AudioFacialAnalyzer.hpp"
#include "src/core/voice/BuiltinFormantSpeechProvider.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/SpeechSynthesisRequest.hpp"
#include "src/core/voice/SpeechSynthesisResult.hpp"
#include "src/core/voice/SpeechSynthesisService.hpp"
#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
    }
}

std::string readBytes(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

uint16_t u16(const std::string& bytes, size_t offset) {
    return static_cast<uint16_t>(
        static_cast<unsigned char>(bytes[offset]) |
        (static_cast<unsigned char>(bytes[offset + 1]) << 8));
}

uint32_t u32(const std::string& bytes, size_t offset) {
    return static_cast<uint32_t>(
        static_cast<unsigned char>(bytes[offset]) |
        (static_cast<unsigned char>(bytes[offset + 1]) << 8) |
        (static_cast<unsigned char>(bytes[offset + 2]) << 16) |
        (static_cast<unsigned char>(bytes[offset + 3]) << 24));
}

struct WavInfo {
    bool valid = false;
    std::string error;
    uint16_t audioFormat = 0;
    uint16_t channels = 0;
    uint32_t sampleRate = 0;
    uint16_t bitsPerSample = 0;
    uint32_t dataBytes = 0;
    std::string sha256Like;
    std::string rawHash;
    size_t fileBytes = 0;
    std::vector<float> pcm;
    double rms = 0.0;
    double peak = 0.0;
    double dcOffset = 0.0;
    double maxStep = 0.0;
    uint64_t clipped = 0;
    uint64_t nonFinite = 0;
};

uint64_t fnv1a(const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < size; ++i) {
        h ^= bytes[i];
        h *= 1099511628211ull;
    }
    return h;
}

std::string hex64(uint64_t value) {
    std::ostringstream ss;
    ss << std::hex << std::setfill('0') << std::setw(16) << value;
    return ss.str();
}

WavInfo inspectWav(const std::string& path) {
    WavInfo info;
    const std::string bytes = readBytes(path);
    info.fileBytes = bytes.size();
    info.rawHash = hex64(fnv1a(bytes.data(), bytes.size()));
    if (bytes.size() < 44 || bytes.compare(0, 4, "RIFF") != 0 ||
        bytes.compare(8, 4, "WAVE") != 0) {
        info.error = "not a RIFF/WAVE file";
        return info;
    }
    size_t offset = 12;
    bool sawFmt = false;
    bool sawData = false;
    while (offset + 8 <= bytes.size()) {
        const std::string id = bytes.substr(offset, 4);
        const uint32_t chunkSize = u32(bytes, offset + 4);
        const size_t body = offset + 8;
        if (body + chunkSize > bytes.size()) {
            info.error = "truncated WAV chunk: " + id;
            return info;
        }
        if (id == "fmt ") {
            if (chunkSize < 16) {
                info.error = "fmt chunk too small";
                return info;
            }
            info.audioFormat = u16(bytes, body);
            info.channels = u16(bytes, body + 2);
            info.sampleRate = u32(bytes, body + 4);
            info.bitsPerSample = u16(bytes, body + 14);
            sawFmt = true;
        } else if (id == "data") {
            info.dataBytes = chunkSize;
            sawData = true;
        }
        offset = body + chunkSize + (chunkSize & 1u);
    }
    if (!sawFmt || !sawData) {
        info.error = "missing fmt or data chunk";
        return info;
    }
    if (info.audioFormat != 1 || info.channels != 1 ||
        info.sampleRate != 48000 || info.bitsPerSample != 16) {
        info.error = "expected PCM16 mono 48 kHz";
        return info;
    }
    if (info.dataBytes == 0 || info.dataBytes % 2u != 0) {
        info.error = "invalid data byte count";
        return info;
    }
    std::string readError;
    int rate = 0;
    if (!WavCodec::readMono(path, info.pcm, rate, &readError) ||
        rate != 48000 || info.pcm.empty()) {
        info.error = "WavCodec read failed: " + readError;
        return info;
    }
    for (size_t i = 0; i < info.pcm.size(); ++i) {
        const float v = info.pcm[i];
        if (!std::isfinite(v)) {
            ++info.nonFinite;
            continue;
        }
        const double a = std::abs(static_cast<double>(v));
        info.peak = std::max(info.peak, a);
        info.rms += static_cast<double>(v) * v;
        info.dcOffset += v;
        if (a >= 0.999) ++info.clipped;
        if (i > 0 && std::isfinite(info.pcm[i - 1])) {
            info.maxStep = std::max(
                info.maxStep,
                std::abs(static_cast<double>(v) - info.pcm[i - 1]));
        }
    }
    info.rms = std::sqrt(info.rms / static_cast<double>(info.pcm.size()));
    info.dcOffset /= static_cast<double>(info.pcm.size());
    info.valid = info.nonFinite == 0;
    if (!info.valid) info.error = "non-finite samples";
    return info;
}

CharacterVoiceProfile validationVoice() {
    CharacterVoiceProfile voice;
    voice.id = "voice.validation.mid";
    voice.name = "Validation Voice";
    voice.voiceIdentity = "validation-mid";
    voice.language = "en";
    voice.accent = "neutral";
    voice.basePitchHz = 132.0f;
    voice.pitchRangeSemitones = 9.0f;
    voice.pitchVariation = 0.45f;
    voice.speakingRate = 1.0f;
    voice.resonance = 0.5f;
    voice.breathiness = 0.12f;
    voice.roughness = 0.05f;
    voice.intensity = 0.85f;
    voice.expressiveness = 0.5f;
    voice.pauseDuration = 0.18f;
    voice.provider = "builtin";
    voice.sanitize();
    return voice;
}

void writeSummary(const std::filesystem::path& path, bool audioFallback,
                  bool deviceUsed, bool playbackOk, bool streamingOk,
                  const std::string& wavHash, double wavRms, double wavPeak,
                  double wavDcOffset, double wavMaxStep, uint64_t rendered,
                  uint64_t consumed, uint64_t produced) {
    std::ofstream out(path);
    out << "{\n"
        << "  \"test\": \"speech_runtime_audio_test\",\n"
        << "  \"audioFallbackRequested\": "
        << (audioFallback ? "true" : "false") << ",\n"
        << "  \"audioDeviceUsed\": " << (deviceUsed ? "true" : "false")
        << ",\n"
        << "  \"playbackValidated\": " << (playbackOk ? "true" : "false")
        << ",\n"
        << "  \"streamingBridgeValidated\": "
        << (streamingOk ? "true" : "false") << ",\n"
        << "  \"checks\": " << gChecks << ",\n"
        << "  \"failures\": " << gFailures << ",\n"
        << "  \"wavRawHash\": \"" << wavHash << "\",\n"
        << "  \"wavRms\": " << std::setprecision(8) << wavRms << ",\n"
        << "  \"wavPeak\": " << wavPeak << ",\n"
        << "  \"wavDcOffset\": " << wavDcOffset << ",\n"
        << "  \"wavMaxStep\": " << wavMaxStep << ",\n"
        << "  \"streamingRenderedFrames\": " << rendered << ",\n"
        << "  \"streamingProducedBlocks\": " << produced << ",\n"
        << "  \"streamingConsumedBlocks\": " << consumed << "\n"
        << "}\n";
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path outDir = "logs/speech-engine-validation/runtime";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--out-dir") {
            outDir = argv[i + 1];
        }
    }
    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    const bool audioFallback =
        std::getenv("VULKAN_NO_AUDIO") != nullptr;

    // Offline deterministic synthesis + WAV/cache validation.
    const std::filesystem::path cacheDir = outDir / "cache";
    std::filesystem::remove_all(cacheDir, ec);
    std::filesystem::create_directories(cacheDir, ec);

    SpeechSynthesisService service;
    service.setCacheDirectory(cacheDir.string());
    service.setDefaultProvider("builtin");
    check(service.providerNames().size() >= 2u,
          "default providers include builtin/mock");

    SpeechSynthesisRequest request;
    request.text = "Speech runtime validation checks cached audio.";
    request.voice = validationVoice();
    request.expression = VoiceExpression::Neutral;
    request.rateScale = 1.0f;
    request.pitchScale = 1.0f;
    request.volume = 1.0f;

    SpeechSynthesisResult first;
    std::string error;
    const bool firstOk = service.synthesizeSync(request, first, &error);
    check(firstOk, "builtin synthesis succeeds: " + error);
    check(first.success && !first.cached && first.provider == "builtin",
          "fresh synthesis reports provider and cache miss");
    check(first.timing.valid() && first.timing.hasPhonemeTiming() &&
              first.timing.alignmentSource ==
                  SpeechAlignmentSource::PhonemeTiming,
          "fresh synthesis preserves phoneme timing");
    check(first.sampleRate == 48000 && first.durationSeconds > 0.5 &&
              std::abs(static_cast<double>(first.pcm.size()) -
                       first.durationSeconds * 48000.0) < 4.0,
          "fresh synthesis PCM length matches duration");
    check(!first.audioPath.empty() && std::filesystem::exists(first.audioPath),
          "fresh synthesis writes cached WAV");
    check(first.cacheKey.size() == 16u && first.audioHash != 0u,
          "fresh synthesis reports cache key and audio hash");

    const WavInfo firstWav = inspectWav(first.audioPath);
    check(firstWav.valid, "cached WAV format integrity: " + firstWav.error);
    check(firstWav.rms > 0.002, "cached WAV non-silent RMS");
    check(firstWav.peak > 0.05 && firstWav.peak <= 0.999,
          "cached WAV audible bounded peak");
    check(firstWav.clipped == 0u, "cached WAV no clipping");
    check(std::abs(firstWav.dcOffset) < 0.02, "cached WAV low DC offset");
    check(firstWav.maxStep < 0.75, "cached WAV no severe click step");
    check(service.cacheMisses() == 1u && service.synthesisCount() == 1u,
          "cache miss and synthesis counters increment once");
    check(service.cacheEntryCount() == 1u, "cache entry count is one");

    SpeechSynthesisResult second;
    check(service.synthesizeSync(request, second, &error),
          "repeat synthesis succeeds");
    check(second.cached && second.audioHash == first.audioHash &&
              second.cacheKey == first.cacheKey,
          "repeat synthesis hits deterministic cache");
    check(second.pcm == firstWav.pcm &&
              second.timing.phonemes.size() == first.timing.phonemes.size() &&
              second.timing.visemes.size() == first.timing.visemes.size(),
          "cached synthesis reproduces quantized PCM and timing");
    check(service.cacheHits() == 1u && service.synthesisCount() == 1u,
          "cache hit does not resynthesize");
    check(inspectWav(second.audioPath).rawHash == firstWav.rawHash,
          "cached WAV bytes identical");

    SpeechSynthesisResult newServiceResult;
    {
        SpeechSynthesisService reloaded;
        reloaded.setCacheDirectory(cacheDir.string());
        reloaded.setDefaultProvider("builtin");
        check(reloaded.synthesizeSync(request, newServiceResult, &error),
              "new service reloads disk cache");
        check(newServiceResult.cached &&
                  newServiceResult.audioHash == first.audioHash &&
                  newServiceResult.pcm == second.pcm,
              "disk cache is deterministic across service instances");
        check(reloaded.cacheHits() == 1u && reloaded.synthesisCount() == 0u,
              "disk cache hit avoids synthesis");
    }

    SpeechSynthesisRequest different = request;
    different.expression = VoiceExpression::Happy;
    different.rateScale = 1.15f;
    SpeechSynthesisResult differentResult;
    check(service.synthesizeSync(different, differentResult, &error),
          "different request synthesis succeeds");
    check(!differentResult.cached &&
              differentResult.cacheKey != first.cacheKey &&
              differentResult.audioHash != first.audioHash,
          "cache key separates expression and rate");
    check(service.cacheEntryCount() == 2u, "second cache entry written");

    // Corrupt timing metadata in one entry: must be treated as a cache miss
    // and regenerated with valid timing rather than served as a silent
    // degraded hit.
    SpeechSynthesisRequest integrityRequest = request;
    integrityRequest.text = "Cache integrity metadata validation sentence.";
    SpeechSynthesisResult integrityFresh;
    check(service.synthesizeSync(integrityRequest, integrityFresh, &error),
          "integrity request initial synthesis");
    const std::filesystem::path integrityMeta =
        cacheDir / (integrityFresh.cacheKey + ".json");
    {
        std::ofstream metaOut(integrityMeta, std::ios::binary | std::ios::trunc);
        metaOut << "{\"provider\":\"builtin\",\"durationSeconds\":1.0,"
                   "\"sampleRate\":48000,\"timing\":{\"phonemes\":\"bad\"}}\n";
    }
    SpeechSynthesisResult integrityRepair;
    check(service.synthesizeSync(integrityRequest, integrityRepair, &error),
          "corrupted metadata request recovers");
    check(!integrityRepair.cached && integrityRepair.success &&
              integrityRepair.timing.valid() &&
              integrityRepair.timing.hasPhonemeTiming() &&
              integrityRepair.timing.phonemes.size() ==
                  integrityFresh.timing.phonemes.size() &&
              integrityRepair.audioHash == integrityFresh.audioHash,
          "corrupted metadata regenerates valid timed result");

    // Corrupt PCM bytes while preserving header: stored hash mismatch must be
    // detected and regenerated.
    SpeechSynthesisRequest wavRequest = request;
    wavRequest.text = "Cache integrity audio payload validation sentence.";
    SpeechSynthesisResult wavFresh;
    check(service.synthesizeSync(wavRequest, wavFresh, &error),
          "audio integrity request initial synthesis");
    const std::filesystem::path wavPath = cacheDir / (wavFresh.cacheKey + ".wav");
    const std::string wavFreshHash = inspectWav(wavPath.string()).rawHash;
    {
        std::fstream wav(wavPath, std::ios::binary | std::ios::in |
                                       std::ios::out);
        wav.seekp(2000);
        const char zeros[64] = {0};
        wav.write(zeros, sizeof(zeros));
    }
    SpeechSynthesisResult wavRepair;
    check(service.synthesizeSync(wavRequest, wavRepair, &error),
          "corrupted WAV request recovers");
    check(!wavRepair.cached && wavRepair.success &&
              wavRepair.audioHash == wavFresh.audioHash &&
              wavRepair.pcm == wavFresh.pcm &&
              inspectWav(wavPath.string()).rawHash == wavFreshHash,
          "corrupted WAV payload detected and regenerated");

    // Empty text and missing provider fail cleanly.
    SpeechSynthesisRequest empty = request;
    empty.text.clear();
    SpeechSynthesisResult failed;
    check(!service.synthesizeSync(empty, failed, &error) &&
              !failed.success && !error.empty(),
          "empty text rejected cleanly");
    SpeechSynthesisRequest missingProvider = request;
    missingProvider.provider = "missing-provider";
    error.clear();
    check(!service.synthesizeSync(missingProvider, failed, &error) &&
              !failed.success && !error.empty(),
          "missing provider rejected cleanly");

    // Async submit/wait path.
    SpeechSynthesisRequest asyncRequest = request;
    asyncRequest.text = "Async synthesis poll and wait validation.";
    asyncRequest.cacheTag = "async";
    const uint64_t job = service.submit(asyncRequest);
    SpeechSynthesisResult asyncResult;
    std::string asyncError;
    check(job != 0u && service.wait(job, asyncResult, asyncError),
          "async synthesis wait succeeds: " + asyncError);
    check(asyncResult.success && !asyncResult.audioPath.empty(),
          "async synthesis result valid");

    // Audio fallback analyzer remains explicitly coarse.
    AudioFacialAnalysis facial;
    check(AudioFacialAnalyzer::analyze(first.pcm, first.sampleRate, facial,
                                       &error),
          "audio fallback analyzer succeeds");
    check(facial.valid() &&
              facial.timing.alignmentSource ==
                  SpeechAlignmentSource::EstimatedAudio &&
              facial.confidence <= 0.30f && !facial.timing.visemes.empty(),
          "audio fallback marks EstimatedAudio with low confidence");

    // Real device playback / streaming / explicit no-audio fallback.
    bool deviceUsed = false;
    bool playbackOk = false;
    bool streamingOk = false;
    bool backendAvailable = false;
    uint64_t renderedFrames = 0;
    uint64_t producedBlocks = 0;
    uint64_t consumedBlocks = 0;
    double playbackCursorStart = 0.0;
    double playbackCursorPaused = 0.0;
    double playbackCursorResumed = 0.0;
    double playbackDuration = 0.0;
    const std::string fallbackValue =
        audioFallback ? "1" : "not-set";
    std::cout << "AUDIO_ENV VULKAN_NO_AUDIO=" << fallbackValue
              << " devicePath=\"PipeWire/PulseAudio default\"\n";

    SpeechStreamingEngine engine;
    SpeechStreamConfig cfg;
    cfg.maxVoices = 2;
    cfg.blocksPerVoice = 8;
    cfg.workerCount = 1;
    std::string streamError;
    check(engine.configure(cfg, &streamError),
          "streaming engine configure: " + streamError);
    EnglishPronunciationPlan pronunciation;
    FormantSynthesisPlan plan;
    const FormantVoice streamingVoice =
        VoiceIdentityPresets::midRange().toFormantVoice();
    check(EnglishPhonemeEngine::analyze(
              "Hello streaming runtime validation.", pronunciation,
              &streamError) &&
              ProsodyEngine::buildSynthesisPlan(
                  pronunciation, streamingVoice, FormantSynthConfig{},
                  ProsodyConfig{}, plan, &streamError),
          "streaming plan builds: " + streamError);
    check(engine.submitPlan(0, plan, streamingVoice, 1.0f, 0.0f,
                            &streamError),
          "streaming plan submits: " + streamError);

    {
        MiniaudioSpeechAudioBackend backend;
        backendAvailable = backend.available();
        check(!audioFallback || !backendAvailable,
              "VULKAN_NO_AUDIO makes backend unavailable");

        if (!audioFallback) {
            const bool started = backend.play(0, first.audioPath, 0.8f, 1.0f);
            if (!started) {
                std::cout << "AUDIO_UNAVAILABLE miniaudio could not initialize "
                             "playback on host\n";
            } else {
                deviceUsed = true;
                std::this_thread::sleep_for(std::chrono::milliseconds(180));
                backend.update(0.18f);
                check(backend.state(0) == SpeechPlaybackState::Playing ||
                          backend.state(0) == SpeechPlaybackState::Stopped,
                      "backend playback state valid after start");
                check(backend.state(0) == SpeechPlaybackState::Playing,
                      "backend reports playing");
                check(backend.durationSeconds(0) > 0.5,
                      "backend reports WAV duration");
                playbackDuration = backend.durationSeconds(0);
                playbackCursorStart = backend.cursorSeconds(0);
                check(playbackCursorStart > 0.005,
                      "backend cursor advances while playing");
                backend.pause(0);
                check(backend.state(0) == SpeechPlaybackState::Paused,
                      "backend pause transitions state");
                const double pausedAt = backend.cursorSeconds(0);
                std::this_thread::sleep_for(std::chrono::milliseconds(160));
                backend.update(0.16f);
                playbackCursorPaused = backend.cursorSeconds(0);
                check(backend.state(0) == SpeechPlaybackState::Paused &&
                          std::abs(playbackCursorPaused - pausedAt) < 0.04,
                      "paused playback cursor stays put");
                backend.resume(0);
                check(backend.state(0) == SpeechPlaybackState::Playing,
                      "backend resume transitions state");
                std::this_thread::sleep_for(std::chrono::milliseconds(160));
                backend.update(0.16f);
                playbackCursorResumed = backend.cursorSeconds(0);
                check(playbackCursorResumed >
                          playbackCursorPaused + 0.005,
                      "resumed playback advances cursor");
                backend.setVolume(0, 0.5f);
                backend.setPitch(0, 1.1f);
                backend.setVoicePosition(0, glm::vec3(0.5f, 0.0f, -1.0f));
                backend.setListener(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f),
                                    glm::vec3(0.0f, 1.0f, 0.0f));
                backend.update(0.016f);
                check(backend.state(0) != SpeechPlaybackState::Error,
                      "backend controls keep sound valid");
                backend.stop(0);
                check(backend.state(0) == SpeechPlaybackState::Stopped,
                      "backend stop transitions state");
                check(!backend.play(1, "/nonexistent/speech.wav", 1.0f, 1.0f),
                      "backend rejects missing file");
                check(backend.state(1) == SpeechPlaybackState::Error,
                      "backend marks missing file error");
                backend.stop(1);
                check(backend.play(0, first.audioPath, 0.5f, 1.0f) &&
                          backend.play(1, first.audioPath, 0.5f, 1.0f),
                      "backend supports simultaneous voices");
                backend.stopAll();
                check(backend.state(0) == SpeechPlaybackState::Stopped &&
                          backend.state(1) == SpeechPlaybackState::Stopped,
                      "backend stopAll stops all voices");
                playbackOk = true;
            }
            backend.attachStreamingEngine(&engine);
            if (backend.streamingSourceReady()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(220));
                const SpeechStreamDiagnostics d = engine.diagnostics();
                renderedFrames = d.renderedFrames;
                producedBlocks = d.producedBlocks;
                consumedBlocks = d.consumedBlocks;
                streamingOk = renderedFrames > 0u && producedBlocks > 0u &&
                              d.failedJobs == 0u;
                check(streamingOk,
                      "miniaudio stream source pulls streaming engine");
            } else {
                std::cout << "AUDIO_UNAVAILABLE miniaudio streaming source "
                             "not initialized on host\n";
            }
            backend.detachStreamingEngine();
        } else {
            check(!backend.play(0, first.audioPath, 1.0f, 1.0f),
                  "no-audio fallback rejects playback gracefully");
            check(backend.state(0) == SpeechPlaybackState::Stopped ||
                      backend.state(0) == SpeechPlaybackState::Error,
                  "no-audio fallback leaves safe stopped state");
            backend.attachStreamingEngine(&engine);
            check(!backend.streamingSourceReady(),
                  "no-audio fallback reports streaming source unavailable");
            backend.detachStreamingEngine();
            playbackOk = true;
            streamingOk = true;
        }
    }
    engine.shutdown();

    // Exercise the streaming engine without a device in both modes as well,
    // ensuring CPU rendering remains functional when audio is disabled.
    {
        SpeechStreamingEngine offline;
        check(offline.configure(cfg, &streamError) &&
                  offline.submitPlan(0, plan, streamingVoice, 1.0f, 0.0f,
                                     &streamError),
              "offline streaming engine configures and submits");
        std::vector<float> block(960, 0.0f);
        for (int i = 0; i < 40; ++i) {
            offline.render(block.data(), 480);
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        const SpeechStreamDiagnostics d = offline.diagnostics();
        check(d.renderedFrames >= 19200u && d.failedJobs == 0u,
              "offline streaming renders bounded frames");
        offline.shutdown();
        if (renderedFrames == 0u) {
            renderedFrames = d.renderedFrames;
            producedBlocks = d.producedBlocks;
            consumedBlocks = d.consumedBlocks;
        }
    }

    check(playbackOk && streamingOk,
          "playback or explicit fallback and streaming paths validated");

    writeSummary(outDir / (audioFallback
                               ? "runtime_audio_validation_no_audio.json"
                               : "runtime_audio_validation.json"),
                 audioFallback, deviceUsed, playbackOk, streamingOk,
                 firstWav.rawHash, firstWav.rms, firstWav.peak,
                 firstWav.dcOffset, firstWav.maxStep, renderedFrames,
                 consumedBlocks, producedBlocks);

    std::cout << "AUDIO_SUMMARY fallback=" << (audioFallback ? "yes" : "no")
              << " deviceUsed=" << (deviceUsed ? "yes" : "no")
              << " playbackOk=" << (playbackOk ? "yes" : "no")
              << " streamingOk=" << (streamingOk ? "yes" : "no")
              << " duration=" << std::setprecision(4) << playbackDuration
              << " cursorStart=" << playbackCursorStart
              << " cursorPaused=" << playbackCursorPaused
              << " cursorResumed=" << playbackCursorResumed
              << " renderedFrames=" << renderedFrames
              << " producedBlocks=" << producedBlocks
              << " consumedBlocks=" << consumedBlocks << "\n";
    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
