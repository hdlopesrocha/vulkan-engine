// Optional integration check: existing MiniaudioSpeechAudioBackend attaches
// the streaming speech engine through its custom miniaudio data source. If no
// audio device is available in this environment, the test reports SKIP.
#include <chrono>
#include <iostream>
#include <string>
#include <thread>

#include "src/app/controllers/MiniaudioSpeechAudioBackend.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

int main() {
    SpeechStreamingEngine engine;
    SpeechStreamConfig cfg;
    cfg.maxVoices = 2;
    cfg.blocksPerVoice = 8;
    cfg.workerCount = 1;
    std::string error;
    if (!engine.configure(cfg, &error)) {
        std::cout << "FAIL configure: " << error << "\n";
        return 1;
    }
    EnglishPronunciationPlan pp;
    EnglishPhonemeEngine::analyze("Hello streaming world.", pp, &error);
    FormantSynthesisPlan plan;
    if (!ProsodyEngine::buildSynthesisPlan(pp, FormantVoice::neutral(),
                                           FormantSynthConfig{},
                                           ProsodyConfig{}, plan, &error)) {
        std::cout << "FAIL plan: " << error << "\n";
        return 1;
    }
    if (!engine.submitPlan(0, plan, FormantVoice::neutral(), 1.0f, 0.0f,
                           &error)) {
        std::cout << "FAIL submit: " << error << "\n";
        return 1;
    }
    MiniaudioSpeechAudioBackend backend;
    backend.attachStreamingEngine(&engine);
    if (!backend.streamingSourceReady()) {
        std::cout << "SKIP miniaudio streaming device unavailable\n";
        backend.detachStreamingEngine();
        engine.shutdown();
        return 0;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(120));
    const SpeechStreamDiagnostics d = engine.diagnostics();
    std::cout << "miniaudio bridge ready; producedBlocks=" << d.producedBlocks
              << " consumedBlocks=" << d.consumedBlocks
              << " renderedFrames=" << d.renderedFrames
              << " peakMixed=" << d.peakMixed << "\n";
    if (d.renderedFrames == 0u) {
        std::cout << "FAIL device callback did not pull streaming audio\n";
        backend.detachStreamingEngine();
        engine.shutdown();
        return 1;
    }
    backend.detachStreamingEngine();
    engine.shutdown();
    std::cout << "PASS miniaudio streaming bridge pulled audio\n";
    return 0;
}
