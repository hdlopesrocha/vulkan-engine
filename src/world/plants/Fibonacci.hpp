#pragma once

#include <cstddef>

#include <glm/glm.hpp>

// Golden-ratio / Fibonacci phyllotaxis helpers shared by the desert plant
// generator, placement scatter and CPU tests.
//
// The golden angle is 2*pi*(1 - 1/phi) = pi*(3 - sqrt(5)) radians (~137.5078
// degrees). Successive organs placed at consecutive multiples of this angle
// never align, which is the phyllotaxis pattern found on cactus ribs/spines,
// agave rosettes, yucca flower spikes and sunflower discs.
namespace plantbiome {

// 2*pi*(1 - 1/phi) = pi*(3 - sqrt(5)).
inline constexpr float kGoldenAngleRadians = 2.39996322972865332f;
inline constexpr float kGoldenRatio = 1.61803398874989485f;
inline constexpr float kTwoPi = 6.28318530717958648f;

// Azimuth of organ `index` around a Fibonacci spiral (radians).
float phyllotaxisAngle(size_t index);

// Point on the golden-angle disc for `index` of `count`. Returned coordinates
// are in the unit disc [-1,1]^2 (radius = sqrt((i+0.5)/count), angle =
// i * golden angle), the Vogel/Fibonacci sunflower model. Deterministic and
// defined for count == 0 (returns the origin).
glm::vec2 fibonacciDisc(size_t index, size_t count);

// Point on the unit Fibonacci sphere for `index` of `count`.
glm::vec3 fibonacciSphere(size_t index, size_t count);

} // namespace plantbiome
