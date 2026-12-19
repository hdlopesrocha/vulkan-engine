#pragma once

// Ridge cross-section profile family for Fibonacci curve terrain. The profile
// controls how a curve's amplitude falls off with horizontal distance; the
// shoulder, sharpness and cutoff window are shared controls on top of it.
enum class FibonacciRidgeProfile {
    Gaussian = 0,     // smooth bell crest
    SharpCrest = 1,   // narrower pointed crest
    BroadShoulder = 2 // broader upper flank / massif-like profile
};
