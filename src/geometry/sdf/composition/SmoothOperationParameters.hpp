#pragma once

// Smoothing radius shared by smooth union / intersection / subtraction.
// The GLSL combinators clamp k to [0, 2] and fall back to the hard operation
// when k is negligible, so the CPU evaluator applies the same rules.
struct SmoothOperationParameters {
    float k = 0.5f;
};
