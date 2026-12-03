# `tests/`

Standalone CPU tests for shader mathematics that cannot be asserted through a
renderer. The sources have no Vulkan, GLM or engine dependencies, so they build
with plain `g++`.

## Contents

| File / folder | Purpose |
| --- | --- |
| `atmosphere_math_test.cpp` | Line-by-line C++ mirror of `shaders/includes/weather/Atmosphere.glsl`. It checks the height-integral closed form and Taylor branch, density profile, transmittance range/monotonicity, edge cases (NaN, underflow, huge distances), Rayleigh/HG phase normalization and monotonicity, cloud-shadow transmittance/projection, and a 20,000-case randomized stability sweep. Prints a pass/fail summary and returns non-zero on failure. |
| `scripts/test_atmosphere_math.sh` | Repo-root runner for the test above: compiles it with `g++ -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter` into `${TMPDIR:-/tmp}/atmosphere_math_test`, then runs it. |
| `scripts/test_atmosphere.sh` | Integration checks for the same model: shader compilation, validation-clean headless runs, settings-application log checks and pixel A/B comparisons against fog/zero-density/sun-elevation controls. |

## Notes

- The test exists to catch edge cases a render pass cannot assert on; keep it in sync with the GLSL functions, including clamps and constants.
- Run the fast CPU test with `scripts/test_atmosphere_math.sh`; the shader-level test is slower and builds/runs the app.
- The mirror covers the atmosphere functions and cloud-shadow math, not the terrain composition or renderer state; the latter are covered by `scripts/test_atmosphere.sh`.
- See `docs/atmosphere.tex` for the model and reference-scene plan.
