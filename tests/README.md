# `tests/`

Standalone CPU tests for engine logic that a render pass cannot assert on. They
build with plain `g++`, no Vulkan device and no window: the atmosphere mirror is
dependency-free, while the material-mix test includes the Vulkan-free engine
sources plus GLM.

## Contents

| File / folder | Purpose |
| --- | --- |
| `atmosphere_math_test.cpp` | Line-by-line C++ mirror of `shaders/includes/weather/Atmosphere.glsl`. It checks the height-integral closed form and Taylor branch, density profile, transmittance range/monotonicity, edge cases (NaN, underflow, huge distances), Rayleigh/HG phase normalization and monotonicity, cloud-shadow transmittance/projection, and a 20,000-case randomized stability sweep. Prints a pass/fail summary and returns non-zero on failure. |
| `composite_brush_test.cpp` | Recursive composite SDF brushes: CPU evaluation of nested union/intersection/subtraction and smooth variants, validation (operand counts, bad refs, cycles), post-order compilation layout and parameter references, serialization round-trip, revision-based caching, and a CPU twin of the GLSL instruction interpreter compared against CPU evaluation. Runner: `scripts/test_composite_brush.sh`. |
| `subtracted_distance_function_test.cpp` | Standalone `SubtractedDistanceFunction` field wrapper: `max(base, -cut)` distance, subset bounds/centre, conservative cube containment, bias and infinite-base behaviour. Currently **16 checks, 0 failures**. Runner: `scripts/test_subtracted_distance_function.sh`. |
| `land_brush_test.cpp` | LandBrush wet/shore placement invariants: mud, mud rocks and every wet ground/rock material are only classified at or below 6 m above the water line, and stone-path materials never appear anywhere in the Land Brush. Drives the CPU twin `utils/LandBrush.cpp` used by grass/tree placement; currently **56004 checks, 0 failures**. |
| `texture_mixer_test.cpp` | Reusable explicit-weight Texture Mixers: single/two/three-material blends, normalization, invalid ids and duplicates, dedup and mixer budget, consecutive-stroke blending, weighted vegetation density and CPU/GPU layout parity. Runner: `scripts/test_texture_mixer.sh`. |
| `material_mix_test.cpp` | **First CPU test of the hierarchical material-mixing and vegetation-distribution system.** Mirrors the GPU invariants without Vulkan: seamless/deterministic noise slices, the six SSBO record sizes, the single-`int` brush contract, scene-library validation, level-1/level-2 partition normalization, direct-material passthrough, blend variation across terrain, group→vegetation densities, the four forest archetypes, and deterministic candidate rejection. Currently reports **3847 checks, 0 failures** (including the full required transition matrix Grass+Sand, Grass+Rock, Grass+Soil, Rock+Soil, Soil+Mud, Grass+Forest Floor, Rock+Moss). |
| `scripts/test_atmosphere_math.sh` | Repo-root runner for the atmosphere test: compiles it with `g++ -std=c++20 -O2 -Wall -Wextra -Wno-unused-parameter` into `${TMPDIR:-/tmp}/atmosphere_math_test`, then runs it. |
| `lighting_collection_test.cpp` | Scene-owned lighting/weather: light creation/removal/duplication, per-scene isolation, attenuation edge cases, GPU light packing, preset coverage, light serialization, complete `SceneEnvironment`/`WeatherSystem` save-load round-trip, malformed/truncated-input safety, plus per-scene weather state and environment mirroring. Runner: `scripts/test_scene_lights.sh`; currently **138 checks, 0 failures**. |
| `scripts/test_scene_lights.sh` | Repo-root runner for the lighting/weather test: compiles the Vulkan-free `lighting/`, `scenes/SceneEnvironment`, `scenes/SceneLightPresets`, `vulkan/ubo/LightingUpload` and `weather/` sources with `g++ -std=c++20 -O2 -Wall -Wextra -I.` into `${TMPDIR:-/tmp}/scene_lights_test`, then runs it. No app, assets, GPU or window. |
| `united_distance_function_test.cpp` | Standalone `UnitedDistanceFunction` field wrapper: `min(a, b)` distance, enclosing bounds/centre, conservative cube containment, bias and infinite-operand behaviour. Runner: `scripts/test_united_distance_function.sh`. |
| `tree_union_test.cpp` | Multi-input tree union: `MultiUnionDistanceFunction` against a direct `min` reference (including empty/infinite/null operands), one AABB enclosing every branch capsule and its surface points, preset coverage (Paper 3a/6b, cork oak young/old), single-apply octree stamp, and root/node-count/occupancy equivalence with the legacy per-segment stamp. `TREE_UNION_BENCH=1` also prints the legacy versus single-union stamp timing. Runner: `scripts/test_tree_union.sh`. |
| `scripts/test_material_mix.sh` | Repo-root runner for `material_mix_test.cpp`: compiles the test with the Vulkan-free `math/`, `materials/`, `vegetation/` and `scenes/SceneMaterialGroups` / `scenes/SceneVegetationRules` sources (`g++ -std=c++20 -O2 -Wall -Wextra -I.`), then runs it from `${TMPDIR:-/tmp}/material_mix_test`. No app, assets, GPU or window. |
| `scripts/test_atmosphere.sh` | Integration checks for the same model: shader compilation, validation-clean headless runs, settings-application log checks and pixel A/B comparisons against fog/zero-density/sun-elevation controls. |

## Notes

- The tests exist to catch edge cases a render pass cannot assert on; keep each mirror in sync with its shader/engine source, including clamps and constants.
- Run the fast CPU tests with `scripts/test_atmosphere_math.sh`, `scripts/test_scene_lights.sh` and `scripts/test_material_mix.sh`; the shader-level tests are slower and build/run the app.
- `material_mix_test.cpp` is the only test that pins the material-mixing SSBO sizes and the CPU/GPU mask mirror; it also exercises the built-in `scenes/SceneMaterialGroups` and `scenes/SceneVegetationRules` configuration. It does not compare bit-exact CPU vs. GPU output.
- The atmosphere mirror covers the atmosphere functions and cloud-shadow math, not the terrain composition or renderer state; the latter are covered by `scripts/test_atmosphere.sh`.
- See `docs/atmosphere.tex` for the atmosphere model and `materials/README.md` + `vegetation/README.md` for the mixing/vegetation design.
