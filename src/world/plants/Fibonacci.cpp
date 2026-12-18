#include "src/world/plants/Fibonacci.hpp"

#include <algorithm>
#include <cmath>

namespace plantbiome {

float phyllotaxisAngle(size_t index) {
    return static_cast<float>(index) * kGoldenAngleRadians;
}

glm::vec2 fibonacciDisc(size_t index, size_t count) {
    if (count == 0) return glm::vec2(0.0f);
    const float t = (static_cast<float>(index) + 0.5f) /
                    static_cast<float>(count);
    const float radius = std::sqrt(std::clamp(t, 0.0f, 1.0f));
    const float angle = phyllotaxisAngle(index);
    return glm::vec2(std::cos(angle), std::sin(angle)) * radius;
}

glm::vec3 fibonacciSphere(size_t index, size_t count) {
    if (count == 0) return glm::vec3(0.0f, 1.0f, 0.0f);
    const float y = 1.0f -
        2.0f * (static_cast<float>(index) + 0.5f) /
            static_cast<float>(count);
    const float radius = std::sqrt(std::max(0.0f, 1.0f - y * y));
    const float angle = phyllotaxisAngle(index);
    return glm::vec3(radius * std::cos(angle), y, radius * std::sin(angle));
}

} // namespace plantbiome
