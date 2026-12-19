#pragma once

#include <cstdint>

#include "src/core/animation/AnimationClockMode.hpp"

// Centralized animation clock. Stores the frame rate as a reduced rational
// numerator/denominator and derives timestamps directly from the integer
// frame index (t = frame * den / num), so repeated frame steps never
// accumulate floating-point drift. Independent of GLFW and Vulkan.
class AnimationClock {
public:
    AnimationClock();

    // Frame rate. Decimal values are rationalized with a bounded denominator
    // (continued fractions) to keep exact 29.97/23.976/59.94 style rates.
    void setFrameRate(double fps);
    void setFrameRateRational(int64_t numerator, int64_t denominator);
    double frameRate() const;
    int64_t frameRateNumerator() const { return fpsNum_; }
    int64_t frameRateDenominator() const { return fpsDen_; }

    void setDuration(double seconds);
    double duration() const { return duration_; }
    // Number of frames covering the duration (ceil(duration * fps)).
    int64_t frameCount() const;
    double frameDurationSeconds() const;

    // Rational frame/time conversion without drift.
    double timeForFrame(int64_t frame) const;
    // Canonical frame at a timestamp (floor with a small epsilon guard).
    int64_t frameForTime(double seconds) const;
    // Normalizes an arbitrary timestamp according to looping/duration.
    double evaluateTime(double seconds) const;

    void setFrame(int64_t frame);
    int64_t frame() const { return frame_; }
    double time() const { return timeForFrame(frame_); }
    void setTime(double seconds);

    // Deterministic stepping: exactly one frame, never skipped.
    void advanceOneFrame();

    // Preview-only wall-clock pacing. Ignored in deterministic mode.
    void advanceRealtime(double wallDeltaSeconds);

    void setLooping(bool looping) { looping_ = looping; }
    bool looping() const { return looping_; }
    void setMode(AnimationClockMode mode) { mode_ = mode; }
    AnimationClockMode mode() const { return mode_; }
    void setPlaybackRate(double rate) { playbackRate_ = rate; }
    double playbackRate() const { return playbackRate_; }
    void reset();

private:
    static void rationalize(double value, int64_t& num, int64_t& den);
    void reduce();

    int64_t fpsNum_ = 30;
    int64_t fpsDen_ = 1;
    int64_t frame_ = 0;
    double duration_ = 0.0;
    bool looping_ = false;
    AnimationClockMode mode_ = AnimationClockMode::Deterministic;
    double playbackRate_ = 1.0;
    double realtimeSeconds_ = 0.0;
};
