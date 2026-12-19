#include "src/core/animation/AnimationClock.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>

AnimationClock::AnimationClock() = default;

void AnimationClock::reduce() {
    if (fpsNum_ <= 0 || fpsDen_ <= 0) {
        fpsNum_ = 30;
        fpsDen_ = 1;
        return;
    }
    const int64_t g = std::gcd(fpsNum_, fpsDen_);
    fpsNum_ /= g;
    fpsDen_ /= g;
}

void AnimationClock::rationalize(double value, int64_t& num, int64_t& den) {
    if (!(value > 0.0) || !std::isfinite(value)) {
        num = 30;
        den = 1;
        return;
    }
    // Bounded-denominator continued-fraction approximation. Exact integers
    // and common NTSC fractions (30000/1001 etc.) collapse to their small
    // reduced forms.
    constexpr int64_t kMaxDenominator = 1000;
    constexpr int64_t kMaxNumerator = 1000000;
    const double scaled = value;
    int64_t h0 = 0, h1 = 1, k0 = 1, k1 = 0;
    double x = scaled;
    int64_t bestNum = static_cast<int64_t>(std::llround(scaled));
    int64_t bestDen = 1;
    for (int i = 0; i < 16; ++i) {
        const double aFloor = std::floor(x);
        if (aFloor > static_cast<double>(kMaxNumerator)) break;
        const int64_t a = static_cast<int64_t>(aFloor);
        const int64_t h2 = a * h1 + h0;
        const int64_t k2 = a * k1 + k0;
        if (k2 > kMaxDenominator || h2 > kMaxNumerator) break;
        bestNum = h2;
        bestDen = k2;
        const double frac = x - aFloor;
        if (std::fabs(frac) < 1e-9) break;
        h0 = h1; h1 = h2;
        k0 = k1; k1 = k2;
        x = 1.0 / frac;
    }
    if (bestNum <= 0 || bestDen <= 0) {
        num = 30;
        den = 1;
        return;
    }
    num = bestNum;
    den = bestDen;
}

void AnimationClock::setFrameRate(double fps) {
    int64_t num = 30, den = 1;
    rationalize(fps, num, den);
    setFrameRateRational(num, den);
}

void AnimationClock::setFrameRateRational(int64_t numerator, int64_t denominator) {
    if (numerator <= 0 || denominator <= 0) return;
    fpsNum_ = numerator;
    fpsDen_ = denominator;
    reduce();
}

double AnimationClock::frameRate() const {
    return static_cast<double>(fpsNum_) / static_cast<double>(fpsDen_);
}

void AnimationClock::setDuration(double seconds) {
    duration_ = std::max(0.0, seconds);
}

int64_t AnimationClock::frameCount() const {
    if (!(duration_ > 0.0)) return 0;
    // ceil(duration * fps) computed with integer arithmetic on the rational
    // rate when possible: frames = ceil(duration * num / den).
    const long double frames = static_cast<long double>(duration_) *
                               static_cast<long double>(fpsNum_) /
                               static_cast<long double>(fpsDen_);
    return static_cast<int64_t>(std::ceil(frames - 1e-12L));
}

double AnimationClock::frameDurationSeconds() const {
    return static_cast<double>(fpsDen_) / static_cast<double>(fpsNum_);
}

double AnimationClock::timeForFrame(int64_t frame) const {
    return static_cast<double>(static_cast<long double>(frame) *
                               static_cast<long double>(fpsDen_) /
                               static_cast<long double>(fpsNum_));
}

int64_t AnimationClock::frameForTime(double seconds) const {
    if (!(seconds > 0.0)) return 0;
    const long double frames = static_cast<long double>(seconds) *
                               static_cast<long double>(fpsNum_) /
                               static_cast<long double>(fpsDen_);
    return static_cast<int64_t>(std::floor(frames + 1e-9L));
}

double AnimationClock::evaluateTime(double seconds) const {
    if (!std::isfinite(seconds)) return 0.0;
    if (duration_ <= 0.0) return std::max(0.0, seconds);
    if (looping_) {
        double wrapped = std::fmod(seconds, duration_);
        if (wrapped < 0.0) wrapped += duration_;
        return wrapped;
    }
    return std::clamp(seconds, 0.0, duration_);
}

void AnimationClock::setFrame(int64_t frame) {
    frame_ = std::max<int64_t>(0, frame);
    if (looping_ && duration_ > 0.0) {
        const int64_t count = frameCount();
        if (count > 0) frame_ %= count;
    }
    realtimeSeconds_ = timeForFrame(frame_);
}

void AnimationClock::setTime(double seconds) {
    setFrame(frameForTime(seconds));
}

void AnimationClock::advanceOneFrame() {
    ++frame_;
    if (looping_ && duration_ > 0.0) {
        const int64_t count = frameCount();
        if (count > 0) frame_ %= count;
    }
    realtimeSeconds_ = timeForFrame(frame_);
}

void AnimationClock::advanceRealtime(double wallDeltaSeconds) {
    if (mode_ != AnimationClockMode::Realtime) return;
    if (!(wallDeltaSeconds > 0.0) || !std::isfinite(wallDeltaSeconds)) return;
    realtimeSeconds_ += wallDeltaSeconds * playbackRate_;
    if (duration_ > 0.0 && looping_) {
        realtimeSeconds_ = std::fmod(realtimeSeconds_, duration_);
        if (realtimeSeconds_ < 0.0) realtimeSeconds_ += duration_;
    } else if (duration_ > 0.0) {
        realtimeSeconds_ = std::clamp(realtimeSeconds_, 0.0, duration_);
    }
    frame_ = frameForTime(realtimeSeconds_);
}

void AnimationClock::reset() {
    frame_ = 0;
    realtimeSeconds_ = 0.0;
}
