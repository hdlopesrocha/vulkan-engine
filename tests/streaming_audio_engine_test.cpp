// CPU-only deterministic tests + performance measurements for the real-time
// streaming speech engine. Simulated consumer callback (no audio device).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;
thread_local bool gCountThreadAlloc = false;
std::atomic<std::size_t> gThreadAllocs{0};

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

bool buildPlan(const std::string& text, FormantSynthesisPlan& plan,
               FormantVoice voice = FormantVoice::neutral(),
               FormantSynthConfig cfg = FormantSynthConfig{}) {
    EnglishPronunciationPlan pp;
    std::string error;
    if (!EnglishPhonemeEngine::analyze(text, pp, &error)) return false;
    return ProsodyEngine::buildSynthesisPlan(pp, voice, cfg, ProsodyConfig{},
                                             plan, &error);
}

struct StereoStats {
    double peak = 0.0;
    double leftRms = 0.0;
    double rightRms = 0.0;
    bool finite = true;
    std::size_t nonZero = 0;
};

StereoStats stereoStats(const std::vector<float>& interleaved) {
    StereoStats s;
    double l = 0.0, r = 0.0;
    const std::size_t frames = interleaved.size() / 2u;
    for (std::size_t i = 0; i < frames; ++i) {
        const float a = interleaved[2u * i];
        const float b = interleaved[2u * i + 1u];
        if (!std::isfinite(a) || !std::isfinite(b)) s.finite = false;
        s.peak = std::max(s.peak, static_cast<double>(std::abs(a)));
        s.peak = std::max(s.peak, static_cast<double>(std::abs(b)));
        l += static_cast<double>(a) * a;
        r += static_cast<double>(b) * b;
        if (a != 0.0f || b != 0.0f) ++s.nonZero;
    }
    s.leftRms = std::sqrt(l / std::max<std::size_t>(1u, frames));
    s.rightRms = std::sqrt(r / std::max<std::size_t>(1u, frames));
    return s;
}

bool waitForBlocks(SpeechStreamingEngine& engine, uint32_t voiceId,
                   uint32_t minBlocks, int timeoutMs = 2000) {
    const auto start = std::chrono::steady_clock::now();
    while (true) {
        const SpeechStreamVoiceDiagnostics d = engine.voiceDiagnostics(voiceId);
        if (d.queueOccupancyBlocks >= minBlocks || d.producedBlocks >= minBlocks)
            return true;
        if (!engine.voiceActive(voiceId) && d.queueOccupancyBlocks == 0u &&
            d.producedBlocks != 0u)
            return true;
        const auto now = std::chrono::steady_clock::now();
        if (std::chrono::duration_cast<std::chrono::milliseconds>(now - start)
                .count() > timeoutMs)
            return false;
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
}

void renderFrames(SpeechStreamingEngine& engine, uint32_t frames,
                  std::vector<float>& out, uint32_t blockFrames = 480,
                  bool pace = true) {
    std::vector<float> block(static_cast<std::size_t>(blockFrames) * 2u, 0.0f);
    uint32_t remaining = frames;
    auto waitStart = std::chrono::steady_clock::now();
    while (remaining > 0u) {
        const uint32_t n = std::min(blockFrames, remaining);
        if (pace) {
            bool anyAvailable = false;
            bool anyActive = false;
            for (uint32_t v = 0; v < engine.maxVoices(); ++v) {
                const SpeechStreamVoiceDiagnostics d =
                    engine.voiceDiagnostics(v);
                anyActive = anyActive || d.active;
                anyAvailable =
                    anyAvailable || d.queueOccupancyBlocks > 0u;
            }
            if (anyActive && !anyAvailable) {
                if (std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::steady_clock::now() - waitStart)
                        .count() > 3000) {
                    // timeout: allow an underrun sample render
                } else {
                    std::this_thread::sleep_for(
                        std::chrono::microseconds(100));
                    continue;
                }
            } else if (!anyActive) {
                waitStart = std::chrono::steady_clock::now();
            } else {
                waitStart = std::chrono::steady_clock::now();
            }
        }
        engine.render(block.data(), n);
        out.insert(out.end(), block.begin(),
                   block.begin() + static_cast<std::size_t>(n) * 2u);
        remaining -= n;
    }
}

std::vector<float> renderVoiceToEnd(SpeechStreamingEngine& engine,
                                    uint32_t voiceId, uint32_t maxFrames = 480000,
                                    uint32_t blockFrames = 480) {
    std::vector<float> out;
    std::vector<float> block(static_cast<std::size_t>(blockFrames) * 2u, 0.0f);
    uint32_t rendered = 0;
    auto start = std::chrono::steady_clock::now();
    while (rendered < maxFrames) {
        const SpeechStreamVoiceDiagnostics vd = engine.voiceDiagnostics(voiceId);
        if (!engine.voiceActive(voiceId) && vd.queueOccupancyBlocks == 0u)
            break;
        if (engine.voiceActive(voiceId) && vd.queueOccupancyBlocks == 0u) {
            if (std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count() > 5000)
                break;
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            continue;
        }
        engine.render(block.data(), blockFrames);
        out.insert(out.end(), block.begin(), block.end());
        rendered += blockFrames;
    }
    return out;
}

double maxStep(const std::vector<float>& interleaved, std::size_t beginFrame,
               std::size_t endFrame) {
    double m = 0.0;
    for (int ch = 0; ch < 2; ++ch) {
        for (std::size_t i = std::max<std::size_t>(1u, beginFrame);
             i < endFrame && 2u * i + ch < interleaved.size(); ++i) {
            const std::size_t idx = 2u * i + static_cast<std::size_t>(ch);
            m = std::max(m, static_cast<double>(
                               std::abs(interleaved[idx] -
                                        interleaved[idx - 2u])));
        }
    }
    return m;
}

}  // namespace

[[gnu::noinline]] void* operator new(std::size_t size) {
    if (gCountThreadAlloc)
        gThreadAllocs.fetch_add(1, std::memory_order_relaxed);
    if (size == 0u) size = 1u;
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}
[[gnu::noinline]] void* operator new[](std::size_t size) {
    return ::operator new(size);
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

int main() {
    // Configuration validation and memory accounting.
    {
        SpeechStreamConfig cfg;
        check(cfg.valid(), "default streaming config valid");
        SpeechStreamConfig bad = cfg;
        bad.sampleRate = 44100;
        std::string error;
        check(!bad.valid(&error), "non-48k sample rate rejected");
        bad = cfg; bad.channels = 1;
        check(!bad.valid(&error), "non-stereo core channel count rejected");
        bad = cfg; bad.blockFrames = 16;
        check(!bad.valid(&error), "too-small block rejected");
        bad = cfg; bad.maxVoices = 17;
        check(!bad.valid(&error), "too many voices rejected");
        bad = cfg; bad.workerCount = 0;
        check(!bad.valid(&error), "zero workers rejected");
        bad = cfg; bad.jobQueueCapacity = 0;
        check(!bad.valid(&error), "zero job queue rejected");
        bad = cfg; bad.softClipThreshold = 1.5f;
        check(!bad.valid(&error), "invalid soft clip threshold rejected");
        SpeechStreamConfig sanitized = cfg;
        sanitized.blockFrames = 1; sanitized.blocksPerVoice = 999;
        sanitized.maxVoices = 100; sanitized.workerCount = 99;
        sanitized.sanitize();
        check(sanitized.valid(), "sanitize restores valid config");
        const uint64_t expectedPerVoice =
            static_cast<uint64_t>(cfg.blockFrames) * cfg.blocksPerVoice * 4u +
            static_cast<uint64_t>(cfg.blocksPerVoice) * 13u;
        check(cfg.ringBytesPerVoice() == expectedPerVoice,
              "ring bytes per voice accounting");
        check(cfg.totalRingBytes() == expectedPerVoice * cfg.maxVoices,
              "total ring bytes accounting");
        SpeechStreamingEngine engine;
        check(!engine.configured(), "engine starts unconfigured");
        FormantSynthesisPlan plan;
        check(buildPlan("Hello.", plan), "hello plan builds");
        check(!engine.submitPlan(0, plan, FormantVoice::neutral(), 1.0f, 0.0f,
                                 &error),
              "submit before configure rejected");
    }

    // Single stream: audible playback, EOS completion, diagnostics.
    FormantSynthesisPlan helloPlan, longPlan, shortPlan;
    {
        check(buildPlan("Hello, world! This is a streaming test.", helloPlan),
              "hello/world plan builds");
        check(buildPlan("The quick brown fox jumps over the lazy dog, and then "
                        "it keeps running through the forest for a while.",
                        longPlan),
              "long plan builds");
        check(buildPlan("Hi.", shortPlan), "short plan builds");
    }
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 4;
        cfg.blocksPerVoice = 8;
        cfg.workerCount = 1;
        std::string error;
        check(engine.configure(cfg, &error), "engine configure");
        check(engine.configured() && engine.maxVoices() == 4u,
              "configured max voices");
        check(!engine.submitPlan(9, helloPlan, FormantVoice::neutral(), 1.0f,
                                 0.0f, &error),
              "invalid voice id rejected");
        check(!engine.submitPlan(0, helloPlan, FormantVoice::neutral(), -1.0f,
                                 0.0f, &error),
              "invalid gain rejected");
        check(!engine.submitPlan(0, helloPlan, FormantVoice::neutral(), 1.0f,
                                 2.0f, &error),
              "invalid pan rejected");
        SpeechStreamingEngine unconfigured;
        check(!unconfigured.submitPlan(0, helloPlan, FormantVoice::neutral(),
                                       1.0f, 0.0f, &error),
              "unconfigured submit rejected");
        check(engine.submitPlan(0, helloPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit hello plan");
        check(engine.voiceActive(0), "voice active after submit");
        check(engine.activeGeneration(0) != 0u, "generation assigned");
        check(waitForBlocks(engine, 0, 1), "worker produces blocks");
        const std::vector<float> pcm = renderVoiceToEnd(engine, 0);
        const StereoStats s = stereoStats(pcm);
        check(s.finite && s.peak <= 1.0 && s.peak > 0.0,
              "single stream output finite bounded");
        check(s.leftRms > 0.0005 && std::abs(s.leftRms - s.rightRms) < 1e-7,
              "center pan stereo channels equal and audible");
        check(s.nonZero > 2000u, "stream renders expected nonzero duration");
        check(!engine.voiceActive(0), "voice inactive after EOS");
        const SpeechStreamDiagnostics d = engine.diagnostics();
        check(d.completedUtterances >= 1u, "completed utterance count");
        check(d.producedBlocks >= d.consumedBlocks && d.consumedBlocks > 0u,
              "produced/consumed block counts");
        check(d.peakMixed > 0.0f && d.renderCalls > 0u && d.renderedFrames > 0u,
              "render diagnostics populated");
        check(d.failedJobs == 0u && d.totalRingBytes == cfg.totalRingBytes(),
              "no failed jobs and memory accounting reported");
        const SpeechStreamVoiceDiagnostics vd = engine.voiceDiagnostics(0);
        check(vd.queueOccupancyBlocks == 0u && !vd.active,
              "voice queue drained at EOS");
        // First sample should be faded from zero.
        check(!pcm.empty() && std::abs(pcm[0]) < 0.01f &&
                  std::abs(pcm[1]) < 0.01f,
              "stream start fade-in avoids click");
        engine.shutdown();
        check(!engine.configured(), "shutdown marks unconfigured");
        std::vector<float> after(960, 5.0f);
        engine.render(after.data(), 480);
        check(std::all_of(after.begin(), after.end(),
                          [](float v) { return v == 0.0f; }),
              "render after shutdown yields silence");
        check(!engine.submitPlan(0, helloPlan, FormantVoice::neutral(), 1.0f,
                                 0.0f, &error),
              "submit after shutdown rejected");
        // Reconfigure works.
        check(engine.configure(cfg, &error), "reconfigure after shutdown");
    }

    // Pan and gain behavior, multiple concurrent voices.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 8;
        cfg.blocksPerVoice = 8;
        cfg.workerCount = 2;
        std::string error;
        check(engine.configure(cfg, &error), "pan/gain engine configure");
        // Left-panned voice has silent right channel.
        check(engine.submitPlan(0, shortPlan, FormantVoice::neutral(), 1.0f,
                                -1.0f, &error),
              "submit left-panned voice");
        check(waitForBlocks(engine, 0, 1), "left voice blocks");
        std::vector<float> leftPcm = renderVoiceToEnd(engine, 0);
        const StereoStats ls = stereoStats(leftPcm);
        check(ls.leftRms > 0.0005 && ls.rightRms < 1e-7,
              "pan -1 routes all audio to left channel");
        // Right-panned voice has silent left channel.
        check(engine.submitPlan(0, shortPlan, FormantVoice::neutral(), 1.0f,
                                1.0f, &error),
              "submit right-panned voice");
        check(waitForBlocks(engine, 0, 1), "right voice blocks");
        std::vector<float> rightPcm = renderVoiceToEnd(engine, 0);
        const StereoStats rs = stereoStats(rightPcm);
        check(rs.rightRms > 0.0005 && rs.leftRms < 1e-7,
              "pan +1 routes all audio to right channel");
        // User gain changes level predictably.
        check(engine.submitPlan(0, shortPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit gain 1 voice");
        check(waitForBlocks(engine, 0, 1), "gain 1 blocks");
        const std::vector<float> fullPcm = renderVoiceToEnd(engine, 0);
        check(engine.submitPlan(1, shortPlan, FormantVoice::neutral(), 0.5f,
                                0.0f, &error),
              "submit gain .5 voice");
        check(waitForBlocks(engine, 1, 1), "gain .5 blocks");
        const std::vector<float> halfPcm = renderVoiceToEnd(engine, 1);
        const StereoStats fs = stereoStats(fullPcm);
        const StereoStats hs = stereoStats(halfPcm);
        check(hs.leftRms > fs.leftRms * 0.40 && hs.leftRms < fs.leftRms * 0.60,
              "gain 0.5 scales output RMS about half");
        check(engine.setVoiceGain(0, 0.75f) && engine.setVoicePan(0, 0.25f),
              "runtime gain/pan setter valid");
        check(!engine.setVoiceGain(0, 5.0f) && !engine.setVoicePan(0, -3.0f),
              "invalid runtime gain/pan rejected");
        // Four simultaneous voices with different pans/plans.
        for (uint32_t v = 0; v < 4; ++v) {
            const float pan = -0.75f + 0.5f * static_cast<float>(v);
            check(engine.submitPlan(v, v % 2 == 0 ? helloPlan : shortPlan,
                                    FormantVoice::neutral(), 0.8f, pan, &error),
                  "submit concurrent voice");
        }
        check(waitForBlocks(engine, 0, 1) && waitForBlocks(engine, 1, 1) &&
                  waitForBlocks(engine, 2, 1) && waitForBlocks(engine, 3, 1),
              "concurrent voices prebuffer");
        check(engine.diagnostics().activeVoices == 4u,
              "four active voices reported");
        std::vector<float> mixed;
        renderFrames(engine, 4800u, mixed, 480);
        const StereoStats ms = stereoStats(mixed);
        check(ms.finite && ms.peak <= 1.0 && ms.leftRms > 0.001 &&
                  ms.rightRms > 0.001,
              "multi-speaker mix audible, finite and bounded");
        check(engine.voiceDiagnostics(0).producedBlocks > 0u &&
                  engine.voiceDiagnostics(3).producedBlocks > 0u,
              "concurrent per-voice production");
    }

    // Clipping protection with many loud voices.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 16;
        cfg.blocksPerVoice = 12;
        cfg.workerCount = 2;
        std::string error;
        check(engine.configure(cfg, &error), "clip engine configure");
        for (uint32_t v = 0; v < cfg.maxVoices; ++v) {
            check(engine.submitPlan(v, helloPlan, FormantVoice::neutral(),
                                    2.0f, 0.0f, &error),
                  "submit loud voice");
        }
        for (uint32_t v = 0; v < cfg.maxVoices; ++v)
            check(waitForBlocks(engine, v, 2), "loud voice prebuffer");
        std::vector<float> mixed;
        renderFrames(engine, 9600u, mixed, 480);
        const StereoStats s = stereoStats(mixed);
        check(s.finite && s.peak <= 1.0, "16 loud voices bounded by limiter");
        check(s.peak > 0.8, "limiter engaged near full scale");
        const SpeechStreamDiagnostics d = engine.diagnostics();
        check(d.peakMixed <= 1.0f && d.peakMixed > 0.8f,
              "peak diagnostic bounded");
        engine.stopAll();
        check(engine.diagnostics().activeVoices == 0u,
              "stopAll clears active status");
    }

    // Replacement/cancellation: stale generation never corrupts new output.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 4;
        cfg.blocksPerVoice = 4;
        cfg.workerCount = 1;
        std::string error;
        check(engine.configure(cfg, &error), "replace engine configure");
        check(engine.submitPlan(0, longPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit long plan");
        const uint64_t gen1 = engine.activeGeneration(0);
        check(waitForBlocks(engine, 0, 2), "long plan prebuffers");
        std::vector<float> pre;
        renderFrames(engine, 1920u, pre, 480);
        check(engine.activeGeneration(0) == gen1, "generation stable pre-replace");
        const uint64_t cancelledBefore = engine.diagnostics().cancelledUtterances;
        check(engine.replacePlan(0, shortPlan, FormantVoice::neutral(), 1.0f,
                                 0.0f, &error),
              "replace long with short plan");
        const uint64_t gen2 = engine.activeGeneration(0);
        check(gen2 != gen1 && gen2 != 0u, "replacement generation increments");
        check(engine.diagnostics().cancelledUtterances > cancelledBefore,
              "replacement counts cancelled utterance");
        check(waitForBlocks(engine, 0, 1), "replacement prebuffers");
        std::vector<float> after;
        renderFrames(engine, 48000u, after, 480); // 1 second
        check(engine.voiceActive(0) == false, "replacement completes quickly (stale long blocks dropped)");
        // Once inactive, later renders must stay silent (no stale old audio).
        std::vector<float> tail(480u * 2u, 1.0f);
        engine.render(tail.data(), 480);
        check(std::all_of(tail.begin(), tail.end(),
                          [](float v) { return v == 0.0f; }),
              "no stale audio after replacement completion");
        const StereoStats as = stereoStats(after);
        check(as.finite && as.peak <= 1.0 && as.nonZero > 100u,
              "replacement audio finite/bounded/audible");
        // Stop/cancel fades and leaves silence.
        check(engine.submitPlan(0, longPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit long for cancel");
        check(waitForBlocks(engine, 0, 1), "cancel plan prebuffers");
        std::vector<float> beforeCancel;
        renderFrames(engine, 1920u, beforeCancel, 480);
        check(engine.cancelVoice(0), "cancel active voice");
        check(!engine.voiceActive(0), "cancel clears active flag");
        std::vector<float> fade;
        renderFrames(engine, static_cast<uint32_t>(cfg.fadeFrames + 960u), fade,
                     480, false);
        const std::size_t afterFade = static_cast<std::size_t>(cfg.fadeFrames + 480u) * 2u;
        bool silenceAfterFade = true;
        for (std::size_t i = afterFade; i < fade.size(); ++i)
            if (fade[i] != 0.0f) silenceAfterFade = false;
        check(silenceAfterFade, "cancel fades to silence");
        check(maxStep(fade, 0u, fade.size() / 2u) < 0.5,
              "cancel fade has no extreme discontinuity");
    }

    // Pause/resume.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 2;
        cfg.blocksPerVoice = 8;
        cfg.workerCount = 1;
        std::string error;
        check(engine.configure(cfg, &error), "pause engine configure");
        check(engine.submitPlan(0, helloPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit for pause");
        check(waitForBlocks(engine, 0, 1), "pause plan prebuffers");
        std::vector<float> pre;
        renderFrames(engine, 2400u, pre, 480);
        check(pre.size() > 0u, "pre-pause audio");
        check(engine.pauseVoice(0), "pauseVoice");
        std::vector<float> paused;
        renderFrames(engine, static_cast<uint32_t>(cfg.fadeFrames + 1920u),
                     paused, 480, false);
        const std::size_t fadeSamples =
            static_cast<std::size_t>(cfg.fadeFrames) * 2u;
        bool pausedSilence = true;
        for (std::size_t i = fadeSamples; i < paused.size(); ++i)
            if (paused[i] != 0.0f) pausedSilence = false;
        check(pausedSilence, "paused output fades to silence");
        const uint64_t consumedAtPause =
            engine.voiceDiagnostics(0).consumedBlocks;
        std::vector<float> morePaused(480u * 2u, 1.0f);
        for (int i = 0; i < 4; ++i) engine.render(morePaused.data(), 480);
        check(std::all_of(morePaused.begin(), morePaused.end(),
                          [](float v) { return v == 0.0f; }),
              "paused voice emits silence");
        check(engine.voiceDiagnostics(0).consumedBlocks == consumedAtPause,
              "paused voice stops consuming queued blocks");
        check(engine.voiceActive(0), "paused voice remains active");
        check(engine.resumeVoice(0), "resumeVoice");
        const std::vector<float> resumed = renderVoiceToEnd(engine, 0);
        const StereoStats rs = stereoStats(resumed);
        check(rs.finite && rs.peak > 0.0 && rs.nonZero > 500u,
              "resumed voice produces audible tail");
        check(!engine.voiceActive(0), "resumed voice completes");
    }

    // Deterministic underrun handling.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 2;
        cfg.blocksPerVoice = 4;
        cfg.workerCount = 1;
        std::string error;
        check(engine.configure(cfg, &error), "underrun engine configure");
        check(engine.submitPlan(0, longPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit blocking voice");
        const auto start = std::chrono::steady_clock::now();
        while (engine.voiceDiagnostics(0).producedBlocks < cfg.blocksPerVoice) {
            if (std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count() > 2000) break;
            std::this_thread::sleep_for(std::chrono::microseconds(200));
        }
        check(engine.submitPlan(1, shortPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit second voice while worker busy");
        std::vector<float> underrun(480u * 2u, 7.0f);
        engine.render(underrun.data(), 480);
        check(std::all_of(underrun.begin(), underrun.end(),
                          [](float v) { return v == 0.0f; }),
              "underrun produces silence");
        const SpeechStreamVoiceDiagnostics vd = engine.voiceDiagnostics(1);
        check(vd.underrunFrames > 0u && vd.underrunBlocks > 0u,
              "underrun counters increment");
        check(engine.diagnostics().underrunFrames > 0u,
              "engine underrun diagnostics increment");
        check(engine.stopVoice(0), "stop blocking voice");
        check(waitForBlocks(engine, 1, 1), "second voice eventually prebuffers");
        std::vector<float> recovered = renderVoiceToEnd(engine, 1);
        const StereoStats rs = stereoStats(recovered);
        check(rs.finite && rs.nonZero > 100u,
              "stream recovers after underrun");
    }

    // Gain ramps, click bounds, shutdown while streams active.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 4;
        cfg.blocksPerVoice = 8;
        cfg.workerCount = 2;
        std::string error;
        check(engine.configure(cfg, &error), "ramp engine configure");
        check(engine.submitPlan(0, helloPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit ramp voice");
        check(waitForBlocks(engine, 0, 2), "ramp voice prebuffers");
        std::vector<float> begin;
        renderFrames(engine, 480u, begin, 480);
        check(begin.size() >= 16u && std::abs(begin[0]) < 0.01f &&
                  std::abs(begin[1]) < 0.01f,
              "gain ramp starts from near zero");
        double earlyPeak = 0.0, latePeak = 0.0;
        for (std::size_t i = 0; i < 20u * 2u && i < begin.size(); ++i)
            earlyPeak = std::max(earlyPeak, static_cast<double>(std::abs(begin[i])));
        for (std::size_t i = begin.size() - 20u * 2u; i < begin.size(); ++i)
            latePeak = std::max(latePeak, static_cast<double>(std::abs(begin[i])));
        check(earlyPeak < latePeak || latePeak < 0.05,
              "gain ramp rises after start");
        // Shutdown while active workers/streams are present.
        check(engine.submitPlan(1, longPlan, FormantVoice::neutral(), 1.0f,
                                0.0f, &error),
              "submit long for shutdown");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const auto t0 = std::chrono::steady_clock::now();
        engine.shutdown();
        const auto t1 = std::chrono::steady_clock::now();
        check(std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0)
                      .count() < 2000,
              "shutdown completes without deadlock");
        std::vector<float> zero(480u * 2u, 3.0f);
        engine.render(zero.data(), 480);
        check(std::all_of(zero.begin(), zero.end(),
                          [](float v) { return v == 0.0f; }),
              "render after shutdown is silent");
    }

    // Allocation-free render and performance stress with 16 speakers.
    {
        SpeechStreamingEngine engine;
        SpeechStreamConfig cfg;
        cfg.maxVoices = 16;
        cfg.blocksPerVoice = 32;
        cfg.workerCount = 2;
        cfg.blockFrames = 480;
        std::string error;
        check(engine.configure(cfg, &error), "stress engine configure");
        std::vector<FormantSynthesisPlan> plans(16);
        const char* texts[] = {
            "The quick brown fox jumps over the lazy dog.",
            "Hello, this is a streaming speech test.",
            "Are you ready for a multi speaker conversation?",
            "Yes, all voices run concurrently without blocking the mixer."};
        for (int i = 0; i < 16; ++i) {
            if (!buildPlan(texts[i % 4], plans[i])) {
                check(false, "stress plan builds");
                break;
            }
        }
        for (uint32_t v = 0; v < 16; ++v) {
            const float pan = -0.8f + 0.1f * static_cast<float>(v);
            check(engine.submitPlan(v, plans[v], FormantVoice::neutral(),
                                    0.6f, pan, &error),
                  "stress submit voice");
        }
        for (uint32_t v = 0; v < 16; ++v)
            check(waitForBlocks(engine, v, 1, 3000),
                  "stress voice prebuffers");
        // Allocation-free callback check (thread-local counter).
        std::vector<float> block(480u * 2u, 0.0f);
        gThreadAllocs.store(0, std::memory_order_relaxed);
        gCountThreadAlloc = true;
        engine.render(block.data(), 480);
        gCountThreadAlloc = false;
        check(gThreadAllocs.load() == 0u, "render callback performs zero allocations");

        // Paced stress: 200 callbacks (2 s audio), 5 ms sleep between blocks
        // makes the simulated consumer faster than real time while letting
        // workers stay ahead.
        std::vector<double> callMs;
        callMs.reserve(200);
        std::vector<float> scratch(480u * 2u, 0.0f);
        const auto stressStart = std::chrono::steady_clock::now();
        for (int i = 0; i < 200; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            engine.render(scratch.data(), 480);
            const auto t1 = std::chrono::steady_clock::now();
            callMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
            const StereoStats s = stereoStats(scratch);
            if (!s.finite || s.peak > 1.0) {
                check(false, "stress callback output finite/bounded");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            if (!engine.voiceActive(0) && !engine.voiceActive(15)) break;
        }
        const auto stressEnd = std::chrono::steady_clock::now();
        std::sort(callMs.begin(), callMs.end());
        const double median = callMs.empty()
            ? 0.0 : callMs[callMs.size() / 2u];
        const double maxMs = callMs.empty() ? 0.0 : callMs.back();
        const SpeechStreamDiagnostics d = engine.diagnostics();
        const double elapsedMs =
            std::chrono::duration<double, std::milli>(stressEnd - stressStart)
                .count();
        std::cout << "BENCH voices=16 callbacks=" << callMs.size()
                  << " audioMs=" << callMs.size() * 10.0
                  << " elapsedMs=" << elapsedMs
                  << " medianCallbackMs=" << median
                  << " maxCallbackMs=" << maxMs
                  << " underrunBlocks=" << d.underrunBlocks
                  << " underrunFrames=" << d.underrunFrames
                  << " producedBlocks=" << d.producedBlocks
                  << " consumedBlocks=" << d.consumedBlocks
                  << " workerTotalMs=" << d.workerTotalMs
                  << " ringBytesPerVoice=" << cfg.ringBytesPerVoice()
                  << " totalRingBytes=" << d.totalRingBytes
                  << " peakMixed=" << d.peakMixed << "\n";
        check(d.activeVoices > 0u, "stress streams remain active");
        check(d.peakMixed <= 1.0f, "stress mixed peak bounded");
        // Unpaced overload stress should remain safe even if underruns occur.
        for (int i = 0; i < 100; ++i) {
            engine.render(scratch.data(), 480);
            const StereoStats s = stereoStats(scratch);
            if (!s.finite || s.peak > 1.0) {
                check(false, "unpaced stress output finite/bounded");
                break;
            }
        }
        // Stop every voice and ensure no deadlock/shutdown issues.
        engine.stopAll();
        engine.shutdown();
        check(!engine.configured(), "stress shutdown");
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
