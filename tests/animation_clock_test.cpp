// Automated CPU tests for the deterministic AnimationClock.
// Build/run via scripts/test_animation_studio.sh.
#include <cmath>
#include <cstdio>
#include <vector>

#include "src/core/animation/AnimationClock.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

void checkNear(double actual, double expected, double eps, const char* what) {
    ++gChecks;
    if (!(std::fabs(actual - expected) <= eps)) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s (got %.12f, expected %.12f)\n",
                     what, actual, expected);
    }
}

}  // namespace

int main() {
    AnimationClock clock;
    check(clock.mode() == AnimationClockMode::Deterministic, "default mode deterministic");
    check(clock.frameRateNumerator() == 30 && clock.frameRateDenominator() == 1,
          "default frame rate 30/1");
    clock.setDuration(10.0);
    check(clock.frameCount() == 300, "10 s at 30 fps is 300 frames");

    // Required deterministic timestamps.
    checkNear(clock.timeForFrame(0), 0.0, 1e-12, "frame 0 timestamp 0");
    clock.setFrame(30);
    checkNear(clock.time(), 1.0, 1e-12, "frame 30 timestamp 1 s at 30 fps");
    clock.setFrame(300);
    checkNear(clock.time(), 10.0, 1e-12, "frame 300 timestamp 10 s at 30 fps");
    checkNear(clock.timeForFrame(1), 1.0 / 30.0, 1e-12, "frame 1 timestamp 1/30");

    // Wall time never advances deterministic timestamps.
    clock.setFrame(5);
    const double before = clock.time();
    clock.advanceRealtime(100.0);
    check(clock.frame() == 5, "realtime delta ignored in deterministic mode");
    check(clock.time() == before, "realtime delta does not change timestamp");
    clock.advanceOneFrame();
    check(clock.frame() == 6, "advanceOneFrame advances exactly one frame");
    checkNear(clock.time(), 6.0 / 30.0, 1e-12, "next timestamp after slow frame unchanged");

    // No skipped frames over a long sequential run.
    clock.reset();
    bool ordered = true;
    for (int i = 0; i < 300; ++i) {
        if (clock.frame() != i) ordered = false;
        const double expected = static_cast<double>(i) / 30.0;
        if (std::fabs(clock.time() - expected) > 1e-9) ordered = false;
        clock.advanceOneFrame();
    }
    check(ordered, "sequential stepping visits every frame in order with exact rational time");

    // Rational high frame counts avoid cumulative drift.
    clock.setFrameRateRational(30000, 1001);
    check(clock.frameRateNumerator() == 30000 && clock.frameRateDenominator() == 1001,
          "exact rational rate preserved");
    checkNear(clock.timeForFrame(30000), 1001.0, 1e-9, "NTSC 30000 frames = 1001 s exact");
    check(clock.frameForTime(1001.0) == 30000, "frameForTime exact at 1001 s");

    clock.setFrameRate(29.97);
    check(clock.frameRateNumerator() > 0 && clock.frameRateDenominator() > 0,
          "decimal frame rate rationalized");
    checkNear(clock.frameRate(), 29.97, 0.01, "29.97 approximated within 0.01");
    clock.setFrameRateRational(30, 1);
    clock.setDuration(100.0);
    clock.setFrame(1000000);
    checkNear(clock.time(), 1000000.0 / 30.0, 1e-8, "large frame index no cumulative drift");
    check(clock.frameForTime(clock.time()) == 1000000, "round-trip large frame/time");

    // Loop, clamp, evaluateTime.
    clock.setDuration(1.0);
    clock.setLooping(true);
    clock.reset();
    for (int i = 0; i < 30; ++i) clock.advanceOneFrame();
    check(clock.frame() == 0, "loop wraps after 30 frames at 1 s");
    check(clock.frameCount() == 30, "1 s at 30 fps = 30 frames");
    clock.setLooping(false);
    clock.setFrame(500);
    check(clock.frame() == 500, "non-looping setFrame accepts arbitrary frame");
    checkNear(clock.evaluateTime(-1.0), 0.0, 1e-12, "evaluateTime clamps negative");
    checkNear(clock.evaluateTime(0.5), 0.5, 1e-12, "evaluateTime keeps in-range");
    checkNear(clock.evaluateTime(2.0), 1.0, 1e-12, "evaluateTime clamps beyond duration");
    clock.setLooping(true);
    checkNear(clock.evaluateTime(2.25), 0.25, 1e-12, "evaluateTime wraps when looping");
    clock.setFrame(0);
    clock.setTime(0.5);
    check(clock.frame() == 15, "setTime maps to frame");

    // Realtime mode preview pacing.
    AnimationClock preview;
    preview.setMode(AnimationClockMode::Realtime);
    preview.setDuration(2.0);
    preview.setFrameRate(30.0);
    preview.advanceRealtime(1.0);
    check(preview.frame() == 30, "realtime mode advances by wall time in preview");
    checkNear(preview.time(), 1.0, 1e-12, "realtime timestamp follows wall time");
    preview.setMode(AnimationClockMode::Deterministic);
    preview.advanceRealtime(10.0);
    checkNear(preview.time(), 1.0, 1e-12, "deterministic mode ignores wall time after switch");

    clock.reset();
    check(clock.frame() == 0 && clock.time() == 0.0, "reset returns to frame 0");

    std::printf("animation clock test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
