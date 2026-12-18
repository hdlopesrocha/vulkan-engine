#pragma once

// Linear blend of two SDF operands: factor 0 keeps the first operand, factor 1
// keeps the second. The GLSL opInterpolation() helper clamps the factor to
// [0, 1] so the mixed field stays 1-Lipschitz; the CPU evaluator does the same.
struct BlendParameters {
    float factor = 0.5f;
};
