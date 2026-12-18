#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/core/audio/AudioFeatures.hpp"
#include "src/core/audio/AudioWindowType.hpp"

// Fast real-time FFT analyser.
//
// Design notes:
//  * Self-contained: no FFT library, no audio-library, no UI dependency,
//    so it can be unit-tested standalone and reused by any widget.
//  * Zero steady-state allocation: every buffer is (re)allocated only in
//    setFftSize()/reset(); analyzeWindow()/updateIdle() never allocate.
//  * Idle-aware: after the decay has settled updateIdle() is O(1) (one
//    branch), so callers can tick the analyser every frame with no source.
//  * Radix-2 Cooley-Tukey FFT, iterative in-place, N = 512..4096. At these
//    sizes the cost is negligible next to a frame (< 100k flops/window).
//  * The widget feeds one mono window per call (decoded PCM around the
//    playback cursor); hop/throttling policy lives in the caller.
class AudioAnalyzer {
public:
    static constexpr int kDefaultFftSize = 2048;
    static constexpr int kWaveformCapacity = 4096;

    // Frequency-band defaults (Hz).
    static constexpr float kDefaultBassUpperHz = 250.0f;
    static constexpr float kDefaultMidUpperHz = 4000.0f;
    static constexpr float kBassLowerHz = 20.0f;
    static constexpr float kHighUpperHz = 20000.0f;

    AudioAnalyzer();
    ~AudioAnalyzer() = default;

    AudioAnalyzer(const AudioAnalyzer&) = delete;
    AudioAnalyzer& operator=(const AudioAnalyzer&) = delete;

    // Rebuild reusable buffers (window, FFT scratch, spectra). Only call on
    // user action (FFT-size combo) or track load — never per frame.
    void setFftSize(int size);
    int fftSize() const { return fftSize_; }

    void setWindowType(AudioWindowType type);

    // 0.0 = fully responsive .. 0.95 = very smooth.
    void setSpectrumSmoothing(float s) { spectrumSmoothing_ = clamp01(s); }
    void setAmplitudeSmoothing(float s) { amplitudeSmoothing_ = clamp01(s); }

    // Onset threshold as a multiple of the slow energy follower
    // (typical range 1.1 .. 2.5, default 1.4).
    void setBeatSensitivity(float threshold);

    // Analyse one mono window of exactly fftSize() samples at sampleRate Hz.
    // Updates features, smoothed spectrum and the waveform ring. Marks the
    // analyser active (see isActive()).
    void analyzeWindow(const float* mono, uint32_t sampleRate);

    // Decay beat/spectrum/amplitude toward silence (call when paused,
    // stopped, or starved of data). dt in seconds.
    //
    // Once every decayed quantity has settled below the silence threshold the
    // residual tails are snapped to zero and the analyser becomes inactive;
    // further calls then return immediately (one branch, no O(N) spectrum
    // wipe) until analyzeWindow() feeds a new window. Callers may keep calling
    // this every frame while nothing plays.
    void updateIdle(float dt);

    // True while live analysis data is present: a window was analysed and the
    // idle decay has not fully settled yet. Cheap enough to poll per frame.
    bool isActive() const { return active_; }

    // Clear spectra, followers and waveform history; keeps settings.
    void resetHistory();

    const AudioFeatures& features() const { return features_; }

    // Display-ready bars (count entries, each 0..1 with gentle compression
    // for readability). Log mapping spreads the bass region; linear is
    // uniform in Hz. Backed by a reusable buffer (resized only when count
    // changes). sampleRate: rate the last window was analysed at.
    const std::vector<float>& displayBars(int count, bool logScale, uint32_t sampleRate);

    // Recent mono history for the waveform graph (oldest -> newest when
    // read with waveformOffset() wrap, matching ImGui::PlotLines offset).
    const float* waveformData() const { return waveform_.data(); }
    int waveformSize() const { return waveformFill_; }
    int waveformOffset() const { return waveformPos_; }

private:
    static float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

    void rebuildBuffers();
    void computeFft();      // windowed FFT of fftIn_ -> re_/im_
    void updateFeaturesFromSpectrum(uint32_t sampleRate, float peak);
    static int clampFftSize(int size);

    int fftSize_ = kDefaultFftSize;
    AudioWindowType windowType_ = AudioWindowType::Hann;
    float spectrumSmoothing_ = 0.80f;
    float amplitudeSmoothing_ = 0.70f;
    float beatThreshold_ = 1.4f;
    float bassUpperHz_ = kDefaultBassUpperHz;
    float midUpperHz_ = kDefaultMidUpperHz;

    AudioFeatures features_{};
    float slowEnergy_ = 0.0f;   // slow follower for onset detection
    // Active/settled state for the idle decay (report T12). `spectralPeak_`
    // is a decay-only envelope of the largest raw magnitude seen, i.e. an
    // upper bound for the decaying smoothed spectrum, so the settle check
    // needs no scan of smoothedMag_ in updateIdle().
    float spectralPeak_ = 0.0f;
    bool active_ = false;

    std::vector<float> window_;       // analysis window, size N
    std::vector<float> fftIn_;        // windowed input, size N
    std::vector<float> re_;           // FFT scratch, size N
    std::vector<float> im_;           // FFT scratch, size N
    std::vector<int> bitRev_;         // bit-reversal permutation, size N
    std::vector<float> smoothedMag_;  // smoothed magnitudes, size N/2+1
    std::vector<float> displayBars_;  // displayBars() scratch

    std::vector<float> waveform_;     // ring, capacity kWaveformCapacity
    int waveformPos_ = 0;             // next write index (oldest sample)
    int waveformFill_ = 0;            // valid samples (<= capacity)
};
