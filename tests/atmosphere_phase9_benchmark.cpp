// CPU benchmark for Phase 9 atmosphere LUT generation/query and the compact
// terrain-aware fog map baked from the Phase 8 ClimateField. Outputs one JSON
// object to stdout (the shell wrapper stores it under logs/.../measurement).

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/climate/ClimateConfig.hpp"
#include "src/world/climate/ClimateField.hpp"
#include "src/world/climate/ClimatePreset.hpp"
#include "src/world/weather/AtmosphereFogMap.hpp"
#include "src/world/weather/AtmosphereLut.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"

namespace {

class FunctionalTerrain : public HeightFunction {
public:
    explicit FunctionalTerrain(std::function<float(float, float)> fn)
        : fn_(std::move(fn)) {}
    float getHeightAt(float x, float z) const override { return fn_(x, z); }
private:
    std::function<float(float, float)> fn_;
};

template <typename Fn>
double timeMs(Fn&& fn, int iterations) {
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < iterations; ++i) fn();
    const auto t1 = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(t1 - t0).count() /
           static_cast<double>(std::max(iterations, 1));
}

} // namespace

int main() {
    AtmosphereSettings settings;
    settings.quality = AtmosphereQuality::Medium;
    AtmosphereLut lut;
    const double bakeMs[4] = {
        timeMs([&] { AtmosphereLut l; l.bake(settings, AtmosphereQuality::Low); }, 3),
        timeMs([&] { AtmosphereLut l; l.bake(settings, AtmosphereQuality::Medium); }, 3),
        timeMs([&] { AtmosphereLut l; l.bake(settings, AtmosphereQuality::High); }, 3),
        timeMs([&] { AtmosphereLut l; l.bake(settings, AtmosphereQuality::Ultra); }, 3)
    };
    lut.bake(settings, AtmosphereQuality::High);
    const glm::vec3 sun = glm::normalize(glm::vec3(0.3f, 0.85f, -0.3f));
    const glm::vec3 dir = glm::normalize(glm::vec3(0.4f, 0.55f, 0.73f));
    const double skyQueryNs = timeMs([&] {
        volatile float sink = 0.0f;
        for (int i = 0; i < 20000; ++i) {
            glm::vec3 c = lut.sampleSky(dir, sun, 0.0f);
            sink = sink + c.x;
        }
    }, 3) * 1.0e6 / 20000.0;
    const double transQueryNs = timeMs([&] {
        volatile float sink = 0.0f;
        for (int i = 0; i < 20000; ++i) {
            glm::vec3 c = lut.sampleTransmittance(120.0f, 0.8f);
            sink = sink + c.g;
        }
    }, 3) * 1.0e6 / 20000.0;

    ClimateConfig config;
    config.enabled = true;
    config.resolutionMeters = 64.0f;
    applyClimatePreset(ClimatePreset::Temperate, config);
    config.sanitize();
    const BoundingBox bounds(glm::vec3(-4096.0f, -256.0f, -4096.0f),
                             glm::vec3(4096.0f, 2048.0f, 4096.0f));
    auto terrain = std::make_shared<FunctionalTerrain>([](float x, float z) {
        return 90.0f + 80.0f * std::sin(x * 0.002f) *
                           std::cos(z * 0.0017f) +
               45.0f * std::sin((x + z) * 0.0035f);
    });
    ClimateField field(terrain, bounds, 0.0f, config);
    AtmosphereFogMap fogMap;
    const double fogMapMs =
        timeMs([&] { AtmosphereFogMap m; m.build(field); }, 3);
    fogMap.build(field);

    std::printf("{\n"
                "  \"lut_effective_high\": {\"width\": %d, \"height\": %d, \"depth\": %d},\n"
                "  \"lut_memory_bytes\": %zu,\n"
                "  \"lut_bake_ms\": {\"low\": %.3f, \"medium\": %.3f, \"high\": %.3f, \"ultra\": %.3f},\n"
                "  \"sky_query_ns\": %.1f,\n"
                "  \"transmittance_query_ns\": %.1f,\n"
                "  \"fog_map_build_ms\": %.3f,\n"
                "  \"fog_map_memory_bytes\": %zu\n"
                "}\n",
                lut.effectiveSkyWidth(), lut.effectiveSkyHeight(),
                lut.effectiveSkyDepth(), lut.memoryBytes(),
                bakeMs[0], bakeMs[1], bakeMs[2], bakeMs[3],
                skyQueryNs, transQueryNs, fogMapMs, fogMap.memoryBytes());
    return 0;
}
