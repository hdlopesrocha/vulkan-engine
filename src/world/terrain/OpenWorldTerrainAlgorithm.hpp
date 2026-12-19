#pragma once

// Selectable Open World terrain-generation algorithm. ClassicFbm preserves the
// existing Inigo Quilez fBM SDF terrain and is the default; FibonacciCurves is
// the independent Golden Angle / Fibonacci hierarchical curve generator.
enum class OpenWorldTerrainAlgorithm {
    ClassicFbm = 0,
    FibonacciCurves = 1
};
