#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "src/core/voice/formant/FormantSynthConfig.hpp"
#include "src/core/voice/formant/FormantSynthesisPlan.hpp"
#include "src/core/voice/formant/FormantVoice.hpp"

// Stateful streaming formant synthesizer. Consumes a scheduled
// FormantSynthesisPlan and renders mono float32 PCM in caller-sized blocks
// with persistent oscillator/filter/noise state. renderBlock() never allocates,
// logs, blocks or touches files; prepare() may allocate outside the audio path.
// One render thread owns the synthesizer state; cancel() is atomic and may be
// requested from another thread.
class FormantSynthesizer {
public:
    FormantSynthesizer();
    ~FormantSynthesizer();

    bool prepare(const FormantSynthesisPlan& plan, const FormantVoice& voice,
                 const FormantSynthConfig& config,
                 std::string* error = nullptr);
    void reset();
    void cancel();
    // Smoothly retarget voice parameters on the producer/render thread
    // (between renderBlock calls). No allocation; phase/filter state and the
    // current utterance plan are preserved. A non-positive transition snaps.
    void setVoiceTarget(const FormantVoice& voice, float transitionSeconds = 0.06f);
    bool cancelled() const;
    bool isFinished() const;
    bool prepared() const;

    // Writes up to `frames` samples to `out`, zero-filling any remainder after
    // EOS/cancellation, and returns the number of non-zero-padded rendered
    // frames. `out` must remain valid for `frames` samples.
    std::size_t renderBlock(float* out, std::size_t frames);

    const FormantSynthesisPlan& plan() const;
    const FormantVoice& voice() const;
    const FormantVoice& targetVoice() const;
    const FormantSynthConfig& config() const;
    uint64_t renderedFrames() const;
    uint64_t totalFrames() const;
    std::size_t plannedSegments() const;
    uint32_t lastBlockFramesRendered() const;

private:
    struct State;

    FormantSynthConfig config_;
    FormantVoice voice_;
    FormantVoice targetVoice_;
    double voiceSmoothAlpha_ = 1.0;
    FormantSynthesisPlan plan_;
    std::unique_ptr<State> state_;
    std::atomic<bool> cancelled_{false};
    bool prepared_ = false;
    bool finished_ = false;
    uint64_t frameIndex_ = 0;
    std::size_t segmentIndex_ = 0;
    uint32_t lastBlockFrames_ = 0;
};
