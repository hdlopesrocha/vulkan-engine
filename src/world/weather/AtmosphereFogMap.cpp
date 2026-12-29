#include "src/world/weather/AtmosphereFogMap.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimateSample.hpp"

namespace {

inline float saturate(float v) { return std::clamp(v, 0.0f, 1.0f); }

} // namespace

bool AtmosphereFogMap::build(const ClimateField& field, int resolution) {
    clear();
    if (!field.valid() || !field.config().enabled) return false;
    const glm::vec3 bmin = field.bounds().getMin();
    const glm::vec3 bmax = field.bounds().getMax();
    sizeX_ = bmax.x - bmin.x;
    sizeZ_ = bmax.z - bmin.z;
    if (!(sizeX_ > 1.0f) || !(sizeZ_ > 1.0f)) return false;
    originX_ = bmin.x;
    originZ_ = bmin.z;
    width_ = std::clamp(resolution, 8, 128);
    height_ = width_;
    rgba_.assign(static_cast<size_t>(width_) * static_cast<size_t>(height_) * 4u,
                 0.0f);

    for (int y = 0; y < height_; ++y) {
        const float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(height_);
        const float z = originZ_ + v * sizeZ_;
        for (int x = 0; x < width_; ++x) {
            const float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(width_);
            const float wx = originX_ + u * sizeX_;
            ClimateSample s;
            if (!field.sample(wx, z, s)) {
                continue;
            }
            const float humidity = saturate(s.relativeHumidity);
            const float moisture = saturate(s.moistureAvailability);
            const float wetness = saturate(s.surfaceWetness);
            const float cold = saturate((8.0f - s.temperatureC) / 24.0f);
            const float shelter = saturate(1.0f - s.windExposure);
            const float windCalm = saturate(1.0f - s.windSpeedMps / 14.0f);
            // Valley/ground fog potential: moist sheltered cold air with low
            // solar heating pools near the ground; high exposed ridges dry out.
            const float potential = saturate(
                0.18f + 0.42f * humidity + 0.22f * moisture + 0.16f * wetness +
                0.22f * cold + 0.22f * shelter + 0.14f * windCalm -
                0.16f * saturate(s.solarExposure) -
                0.12f * saturate(s.windSpeedMps / 18.0f));
            const size_t idx =
                (static_cast<size_t>(y) * static_cast<size_t>(width_) +
                 static_cast<size_t>(x)) * 4u;
            rgba_[idx] = s.elevationMeters;
            rgba_[idx + 1] = potential;
            rgba_[idx + 2] = humidity;
            rgba_[idx + 3] = moisture;
        }
    }
    valid_ = true;
    return true;
}

void AtmosphereFogMap::clear() {
    valid_ = false;
    width_ = height_ = 0;
    originX_ = originZ_ = 0.0f;
    sizeX_ = sizeZ_ = 1.0f;
    rgba_.clear();
}

glm::vec4 AtmosphereFogMap::sample(float x, float z) const {
    if (!valid_ || width_ <= 0 || height_ <= 0 || rgba_.empty()) {
        return glm::vec4(0.0f);
    }
    const float u = std::clamp((x - originX_) / sizeX_, 0.0f, 1.0f);
    const float v = std::clamp((z - originZ_) / sizeZ_, 0.0f, 1.0f);
    const float fx = u * static_cast<float>(width_) - 0.5f;
    const float fy = v * static_cast<float>(height_) - 0.5f;
    int x0 = static_cast<int>(std::floor(fx));
    int y0 = static_cast<int>(std::floor(fy));
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    x0 = std::clamp(x0, 0, width_ - 1);
    y0 = std::clamp(y0, 0, height_ - 1);
    const int x1 = std::clamp(x0 + 1, 0, width_ - 1);
    const int y1 = std::clamp(y0 + 1, 0, height_ - 1);
    auto fetch = [this](int ix, int iy) {
        const size_t idx =
            (static_cast<size_t>(iy) * static_cast<size_t>(width_) +
             static_cast<size_t>(ix)) * 4u;
        return glm::vec4(rgba_[idx], rgba_[idx + 1], rgba_[idx + 2], rgba_[idx + 3]);
    };
    const glm::vec4 c00 = fetch(x0, y0);
    const glm::vec4 c10 = fetch(x1, y0);
    const glm::vec4 c01 = fetch(x0, y1);
    const glm::vec4 c11 = fetch(x1, y1);
    return glm::mix(glm::mix(c00, c10, tx), glm::mix(c01, c11, tx), ty);
}

float AtmosphereFogMap::localDensityAt(const glm::vec3& worldPos,
                                       float densityPerMeter,
                                       float heightMeters) const {
    if (!valid_ || !(densityPerMeter > 0.0f)) return 0.0f;
    const glm::vec4 c = sample(worldPos.x, worldPos.z);
    const float h = std::max(worldPos.y - c.x, 0.0f);
    const float falloff =
        std::exp(-h / std::max(heightMeters, 1.0f));
    return std::max(densityPerMeter, 0.0f) * std::clamp(c.y, 0.0f, 1.0f) * falloff;
}
