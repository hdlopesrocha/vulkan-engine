#pragma once

#include <cmath>

#include <glm/glm.hpp>

// Small, stateless interpolation primitives shared by the per-type weather
// blend helpers. Header-only on purpose: every function is a one-liner and
// inlining keeps a field-wise blend as cheap as the hand-written expression.
namespace weather::detail {

inline float mixf(float from, float to, float t) { return from + (to - from) * t; }

inline glm::vec3 mixv(const glm::vec3& from, const glm::vec3& to, float t) {
    return glm::mix(from, to, t);
}

// Enumerated flags switch at the halfway point, so an enable/disable never
// produces a half-on state.
inline bool pickAtHalf(bool from, bool to, float t) {
    return t < 0.5f ? from : to;
}

// Shortest-arc angle blend (degrees). Azimuths may be authored in [-180,180]
// or [0,360]; interpolating the raw numbers could sweep the long way round, so
// unwrap the delta into (-180,180] first.
inline float lerpAngleDegrees(float from, float to, float t) {
    float delta = std::fmod(to - from, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    return from + delta * t;
}

} // namespace weather::detail
