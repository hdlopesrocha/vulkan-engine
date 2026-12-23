// CPU contract test for the water rendering overhaul:
//   * environment profile + sub-profile presets and backward-compatible defaults,
//   * WaterSettings prefix migration / trivially-copyable serialization contract,
//   * WaterParams CPU/GPU layout, offsets and packing/period-scale conversion,
//   * CPU reference checks for the spectral wave reference, analytic normals,
//     shoreline shoaling/breaking/run-up/backwash, flow direction, foam and LOD,
//   * new shader include / widget / validation-scene source contracts.
//
// Build/run: scripts/test_water_environment.sh (standalone g++ CPU test).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <type_traits>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/types/WaterSettings.hpp"
#include "src/render/gpu/ssbo/WaterParams.hpp"
#include "src/render/passes/water/WaterParamsPacking.hpp"
#include "src/world/weather/WaterProfiles.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool nearf(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

bool finite3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finite4(const glm::vec4& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) &&
           std::isfinite(v.z) && std::isfinite(v.w);
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

bool fileExists(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return static_cast<bool>(in);
}

// ── CPU mirror of the analytic spectral wave reference ─────────────────────
struct WaveRef {
    float height = 0.0f;
    glm::vec2 grad{0.0f};
    glm::vec2 disp{0.0f};
    float detJ = 1.0f;
    float crest = 0.0f;
};

glm::vec2 rotateDir(glm::vec2 d, float radians) {
    const float c = std::cos(radians);
    const float s = std::sin(radians);
    return {c * d.x - s * d.y, s * d.x + c * d.y};
}

float spectrumWeight(WaterWaveSpectrumModel model, float lambda, float peak) {
    if (model == WaterWaveSpectrumModel::Legacy) return 1.0f;
    const float r = std::max(peak, 1.0e-3f) / std::max(lambda, 1.0e-3f);
    if (model == WaterWaveSpectrumModel::PiersonMoskowitz) {
        const float dr = r - 1.0f;
        return std::clamp(std::exp(-0.22f * dr * dr) * std::pow(r, 0.35f),
                          0.15f, 1.5f);
    }
    if (model == WaterWaveSpectrumModel::Jonswap) {
        const float dr = r - 1.0f;
        const float pm = std::exp(-0.18f * dr * dr) * std::pow(r, 0.30f);
        const float peakE = 1.0f + 0.55f *
            std::exp(-(dr * dr) / (2.0f * 0.35f * 0.35f));
        return std::clamp(pm * peakE, 0.15f, 2.0f);
    }
    return std::clamp(1.0f / (0.35f + 0.65f * r * r), 0.12f, 1.5f);
}

// Reference evaluation of one water component set with the same deep-water
// dispersion / Gerstner gradient structure as Gerstner.glsl (no noise).
WaveRef evaluateSpectral(const WaterSettings& wp, glm::vec2 xz, float time,
                         float depth, int bandLimit = 4, float detail = 1.0f) {
    WaveRef out;
    if (!wp.enableWaves || wp.waveAmplitude <= 0.0f) return out;
    float shoreGain = 1.0f;
    if (depth >= 0.0f && wp.shoreShoalingStrength > 0.0f) {
        const float breakD = std::max(wp.shoreBreakingDepth, 0.05f);
        const float shoal = 1.0f - [&]() {
            const float e0 = breakD * 2.5f;
            const float e1 = std::max(wp.shoreWaveFade, breakD * 4.0f);
            float t = std::clamp((depth - e0) / std::max(e1 - e0, 1e-4f), 0.0f, 1.0f);
            return t * t * (3.0f - 2.0f * t);
        }();
        const float deepRef = std::max(wp.shoreWaveFade, breakD * 4.0f);
        const float gain = std::clamp(std::pow(deepRef / std::max(depth, breakD * 0.18f), 0.25f),
                                      0.85f, 3.0f);
        shoreGain = 1.0f + (gain - 1.0f) * wp.shoreShoalingStrength * shoal;
    }
    const float baseAngle = glm::radians(wp.shoreWaveAngle);
    const glm::vec2 waveDir(std::sin(baseAngle), std::cos(baseAngle));
    const int bands = std::clamp(std::min({wp.waveComponentCount, 4, bandLimit}), 1, 4);
    const float peak = std::max(wp.waveBands[0].wavelength, 0.05f);
    float h = 0.0f;
    glm::vec2 gParam(0.0f);
    glm::vec2 disp(0.0f);
    glm::mat2 jac(1.0f);
    for (int i = 0; i < bands; ++i) {
        const WaterWaveBand& b = wp.waveBands[static_cast<size_t>(i)];
        const float lambda = std::max(b.wavelength, 0.05f);
        const float k = 6.28318530718f / lambda;
        const float speed = b.speed > 0.01f ? b.speed : std::sqrt(9.81f / k);
        const float omega = k * speed;
        const float w = spectrumWeight(wp.waveSpectrumModel, lambda, peak);
        const float A = wp.waveAmplitude * shoreGain * b.amplitude * b.weight * w *
                        std::clamp(detail, 0.0f, 1.0f);
        const float Q = std::clamp(b.steepness, 0.0f, 0.92f);
        const glm::vec2 dir = rotateDir(waveDir, glm::radians(b.directionOffsetDeg));
        const float phase = k * glm::dot(xz, dir) - omega * time + b.phase;
        const float s = std::sin(phase);
        const float c = std::cos(phase);
        const float sharp = std::clamp(wp.waveCrestSharpness, 1.0f, 8.0f);
        const float a = std::max(std::fabs(s), 1.0e-5f);
        const float prof = std::copysign(std::pow(a, sharp), s);
        const float dprof = sharp * std::pow(a, sharp - 1.0f) * c;
        h += A * prof;
        gParam += A * dprof * k * dir;
        disp += Q * A * c * dir;
        jac += (-Q * A * k * s) * glm::outerProduct(dir, dir);
        if (i == 0) out.crest = prof;
    }
    const float det = jac[0][0] * jac[1][1] - jac[0][1] * jac[1][0];
    const float detSafe = std::fabs(det) < 1.0e-4f ? 1.0e-4f : det;
    const glm::vec2 g((jac[1][1] * gParam.x - jac[0][1] * gParam.y) / detSafe,
                      (-jac[1][0] * gParam.x + jac[0][0] * gParam.y) / detSafe);
    out.height = h;
    out.grad = g;
    out.disp = disp;
    out.detJ = det;
    return out;
}

// ── CPU mirror of WaterShoreline.glsl key transitions ─────────────────────
struct ShoreRef {
    float shoaling = 0.0f;
    float gain = 1.0f;
    float breaking = 0.0f;
    float surf = 0.0f;
    float swash = 0.0f;
    float runup = 0.0f;
    float backwash = 0.0f;
};

ShoreRef evaluateShore(const WaterSettings& wp, float depth, float crest,
                       float slope, float time, glm::vec3 p) {
    ShoreRef s;
    const float breakD = std::max(wp.shoreBreakingDepth, 0.05f);
    const float sentinel = std::max(breakD * 4.0f, std::max(wp.shoreWaveFade, 1.0f));
    const float d = depth >= 0.0f ? std::max(depth, 0.0f) : sentinel;
    const float strength = std::clamp(wp.shoreShoalingStrength, 0.0f, 1.0f);
    const auto smooth = [](float e0, float e1, float x) {
        float t = std::clamp((x - e0) / std::max(e1 - e0, 1e-5f), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    };
    s.shoaling = strength * (1.0f - smooth(breakD * 2.5f,
        std::max(wp.shoreWaveFade, breakD * 4.0f), d));
    const float deepRef = std::max(wp.shoreWaveFade, breakD * 4.0f);
    const float rawGain = std::clamp(std::pow(deepRef / std::max(d, breakD * 0.18f), 0.25f),
                                     0.85f, 3.0f);
    s.gain = 1.0f + (rawGain - 1.0f) * s.shoaling;
    const float steep = std::clamp(0.5f + 0.5f * slope, 0.0f, 1.0f);
    const float depthBreak = 1.0f - smooth(breakD * 0.65f, breakD * 1.35f, d);
    const float breaker = std::clamp(wp.shoreBreakingSteepness, 0.05f, 1.0f);
    const float crestShape = std::clamp(0.55f * std::fabs(crest) + 0.45f * steep, 0.0f, 1.0f);
    const float crestBreak = std::clamp((crestShape - breaker * 0.65f) /
                                        std::max(breaker * 0.45f, 1e-4f), 0.0f, 1.0f);
    s.breaking = std::clamp(depthBreak * crestBreak *
                            std::max(wp.foamBreakingStrength, strength * 0.55f) *
                            std::clamp(strength + wp.foamBreakingStrength, 0.0f, 1.5f),
                            0.0f, 1.0f);
    s.surf = depthBreak * (0.35f + 0.65f * strength);
    const float period = std::max(wp.shoreSwashPeriod, 0.5f);
    const float jitter = std::fmod(std::sin(std::floor(p.x * 0.02f) * 127.1f +
                                            std::floor(p.z * 0.02f) * 311.7f) * 43758.5453f, 1.0f);
    const float phase = (time / period) * 6.28318530718f + std::fabs(jitter) * 2.4f +
                        p.x * 0.013f + p.z * 0.011f;
    const float secondary = std::clamp(wp.shoreSecondaryWave, 0.0f, 1.0f);
    const float wave = std::sin(phase) + secondary * 0.45f * std::sin(phase * 2.13f + 1.7f);
    s.swash = std::clamp(wave, -1.0f, 1.0f);
    const float swashZone = 1.0f - smooth(breakD * 0.6f,
        std::max(wp.shoreRunupHeight * 4.0f + breakD, breakD * 2.0f), d);
    s.runup = std::clamp(smooth(0.0f, 0.85f, s.swash) * swashZone, 0.0f, 1.0f);
    s.backwash = std::clamp(smooth(0.0f, 0.85f, -s.swash) * swashZone *
                            wp.shoreBackwashStrength, 0.0f, 1.0f);
    return s;
}

void testProfileDefaultsAndSelection() {
    check(kWaterEnvironmentProfileCount == 14u, "14 environment profiles");
    check(kWaterSubProfileCount == 23u, "23 sub-profiles");
    check(std::string(waterEnvironmentProfileName(WaterEnvironmentProfile::Coastal)) ==
              "Coastal", "profile display name");
    check(waterEnvironmentProfileFromName("stormy sea") ==
              WaterEnvironmentProfile::StormySea, "parse display name");
    check(waterEnvironmentProfileFromName("mountain-stream") ==
              WaterEnvironmentProfile::MountainStream, "parse kebab name");
    check(waterEnvironmentProfileFromName("lagoon") ==
              WaterEnvironmentProfile::Lagoon, "parse lagoon");
    check(waterSubProfileFromName("shallow rocky") ==
              WaterSubProfile::ShallowRocky, "parse sub-profile");
    check(waterFlowModeFromName("waterfall") == WaterFlowMode::Waterfall,
          "parse flow mode");
    check(waterWaveSpectrumModelFromName("jonswap") ==
              WaterWaveSpectrumModel::Jonswap, "parse spectrum model");

    // Legacy defaults stay inert/backward-compatible.
    WaterSettings legacy;
    check(legacy.environmentProfile == WaterEnvironmentProfile::Custom,
          "default profile is Custom");
    check(legacy.subProfile == WaterSubProfile::Default, "default sub-profile");
    check(legacy.waveSpectrumModel == WaterWaveSpectrumModel::Legacy,
          "default spectrum model legacy");
    check(legacy.waveComponentCount == 1 && legacy.waveBands.size() == 4,
          "default legacy single band + 4 slots");
    check(legacy.shoreShoalingStrength == 0.0f &&
              legacy.shoreBreakingDepth > 0.0f, "legacy shoaling inert");
    check(legacy.shoreRunupHeight == 0.0f &&
              legacy.shoreBackwashStrength == 0.0f &&
              legacy.shoreWetSandFoam == 0.0f, "legacy swash defaults inert");
    check(legacy.foamWhitecapStrength == 0.0f &&
              legacy.foamBreakingStrength == 0.0f &&
              legacy.foamTurbulenceStrength == 0.0f,
          "legacy new foam strengths inert");
    check(legacy.flowMode == WaterFlowMode::Still && legacy.flowSpeed == 0.0f,
          "legacy flow still");
    check(legacy.shallowColorDepth == 0.0f && legacy.turbidity == 0.0f &&
              legacy.reflectionRoughness == 0.0f,
          "legacy optics inert");
    check(legacy.enableWaves == false && legacy.waveAmplitude == 8.0f &&
              nearf(legacy.wavePeriod, 512.0f) && nearf(legacy.waveSpeed, 32.0f),
          "legacy wave fields preserved");
    check(nearf(legacy.waterColor.x, 0.04f) && nearf(legacy.foamEdge, 0.65f) &&
              nearf(legacy.transparency, 0.7f),
          "legacy look fields preserved");
    check(legacy.simulationQuality == 2 && legacy.reflectionQuality == 2 &&
              legacy.refractionQuality == 2, "default quality fields");

    // Every profile loads a coherent, finite full parameter set.
    std::array<float, kWaterEnvironmentProfileCount> amplitude{};
    for (uint32_t i = 1; i < kWaterEnvironmentProfileCount; ++i) {
        const auto profile = static_cast<WaterEnvironmentProfile>(i);
        WaterSettings s;
        WaterProfiles::apply(s, profile);
        check(s.environmentProfile == profile, "profile stored");
        check(s.subProfile == WaterSubProfile::Default, "sub-profile default stored");
        check(s.enableWaves && s.waveAmplitude > 0.0f && s.waveComponentCount >= 1 &&
                  s.waveComponentCount <= 4, std::string("coherent waves: ") +
                  waterEnvironmentProfileName(profile));
        check(s.waveSpectrumModel != WaterWaveSpectrumModel::Legacy,
              std::string("profile uses spectral model: ") +
              waterEnvironmentProfileName(profile));
        bool bandsOk = true;
        for (int b = 0; b < s.waveComponentCount; ++b) {
            const WaterWaveBand& band = s.waveBands[static_cast<size_t>(b)];
            bandsOk = bandsOk && std::isfinite(band.wavelength) &&
                      band.wavelength > 0.0f && std::isfinite(band.amplitude) &&
                      band.amplitude >= 0.0f && std::isfinite(band.speed) &&
                      std::isfinite(band.spread) && std::isfinite(band.weight);
        }
        check(bandsOk, std::string("finite bands: ") +
              waterEnvironmentProfileName(profile));
        check(finite3(s.waterColor) && finite3(s.shallowColor) &&
                  finite3(s.absorption) && finite3(s.scatteringColor) &&
                  finite3(s.turbidityColor), "finite optics colours");
        check(s.shallowColorDepth > 0.0f && s.transparency >= 0.0f &&
                  s.transparency <= 1.0f, "profile optics coherent");
        check(s.reflectionQuality >= 0 && s.reflectionQuality <= 2 &&
                  s.refractionQuality >= 0 && s.refractionQuality <= 2 &&
                  s.simulationQuality >= 0 && s.simulationQuality <= 3,
              "profile quality coherent");
        amplitude[i] = s.waveAmplitude;
        check(readText("shaders/includes/weather/WaterEnvironment.glsl").size() > 100,
              "profile source present");
    }
    // Dynamics genuinely differ between profiles.
    check(amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::CalmLake)] <
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::WindyLake)] &&
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::WindyLake)] <
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::RoughSea)] &&
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::RoughSea)] <
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::StormySea)],
          "sea/lake energy ordering");
    check(amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::CalmLake)] <
              amplitude[static_cast<uint32_t>(WaterEnvironmentProfile::OpenOcean)],
          "lake calmer than open ocean");

    WaterSettings lake, river, estuary, lagoon, falls, rapids, stream, coastal;
    WaterProfiles::apply(lake, WaterEnvironmentProfile::CalmLake);
    WaterProfiles::apply(river, WaterEnvironmentProfile::River);
    WaterProfiles::apply(estuary, WaterEnvironmentProfile::Estuary);
    WaterProfiles::apply(lagoon, WaterEnvironmentProfile::Lagoon);
    WaterProfiles::apply(falls, WaterEnvironmentProfile::Waterfall);
    WaterProfiles::apply(rapids, WaterEnvironmentProfile::Rapids);
    WaterProfiles::apply(stream, WaterEnvironmentProfile::MountainStream);
    WaterProfiles::apply(coastal, WaterEnvironmentProfile::Coastal);
    check(river.flowMode == WaterFlowMode::River && river.flowSpeed > 0.5f,
          "river flow mode/speed");
    check(stream.flowMode == WaterFlowMode::Rapids && stream.flowSpeed > river.flowSpeed,
          "mountain stream faster than river");
    check(rapids.flowMode == WaterFlowMode::Rapids && rapids.flowTurbulence > river.flowTurbulence,
          "rapids turbulence");
    check(falls.flowMode == WaterFlowMode::Waterfall && falls.flowVerticalDrop > 2.0f &&
              falls.foamSplashStrength > 0.5f, "waterfall vertical flow/splash");
    check(lagoon.flowSpeed < river.flowSpeed && lagoon.waveAmplitude < coastal.waveAmplitude,
          "lagoon sheltered");
    check(estuary.waveAmplitude > lagoon.waveAmplitude && estuary.turbidity > lake.turbidity,
          "estuary mixed waves/sediment");
    check(coastal.shoreShoalingStrength > 0.5f &&
              coastal.shoreRefractionStrength > 0.5f &&
              coastal.foamBreakingStrength > 0.3f, "coastal shoreline physics");
    check(coastal.foamContactWidth >= coastal.shoreBreakingDepth,
          "coastal contact width covers break depth");
    check(river.turbidity > lake.turbidity && river.flowSediment > 0.1f,
          "river sediment turbidity");
    check(lake.reflectionRoughness < river.reflectionRoughness,
          "river rougher than lake");

    // Sub-profile modulation.
    WaterSettings sandy, rocky, exposed, sheltered, tropical, cold, strong, deepSlow, cascade;
    WaterProfiles::apply(sandy, WaterEnvironmentProfile::Coastal, WaterSubProfile::Sandy);
    WaterProfiles::apply(rocky, WaterEnvironmentProfile::Coastal, WaterSubProfile::Rocky);
    WaterProfiles::apply(exposed, WaterEnvironmentProfile::OpenOcean, WaterSubProfile::Exposed);
    WaterProfiles::apply(sheltered, WaterEnvironmentProfile::OpenOcean, WaterSubProfile::Sheltered);
    WaterProfiles::apply(tropical, WaterEnvironmentProfile::CalmSea, WaterSubProfile::Tropical);
    WaterProfiles::apply(cold, WaterEnvironmentProfile::CalmSea, WaterSubProfile::Cold);
    WaterProfiles::apply(strong, WaterEnvironmentProfile::WindyLake, WaterSubProfile::Strong);
    WaterProfiles::apply(deepSlow, WaterEnvironmentProfile::River, WaterSubProfile::DeepSlow);
    WaterProfiles::apply(cascade, WaterEnvironmentProfile::Waterfall, WaterSubProfile::Cascade);
    check(sandy.subProfile == WaterSubProfile::Sandy &&
              rocky.subProfile == WaterSubProfile::Rocky, "sub-profile ids");
    check(sandy.shallowColor.g > rocky.shallowColor.g || sandy.transparency > rocky.transparency,
          "sandy vs rocky colour");
    check(rocky.flowObstacleInteraction > sandy.flowObstacleInteraction &&
              rocky.foamSplashStrength >= sandy.foamSplashStrength, "rocky obstacle/splash");
    check(exposed.waveAmplitude > sheltered.waveAmplitude &&
              exposed.foamWhitecapStrength >= sheltered.foamWhitecapStrength,
          "exposed vs sheltered dynamics");
    check(tropical.transparency > cold.transparency &&
              tropical.turbidity < cold.turbidity, "tropical vs cold optics");
    WaterSettings baseWindy;
    WaterProfiles::apply(baseWindy, WaterEnvironmentProfile::WindyLake);
    check(strong.waveAmplitude > baseWindy.waveAmplitude &&
              strong.foamWhitecapStrength > baseWindy.foamWhitecapStrength,
          "strong sub-profile intensifies waves/whitecaps");
    WaterSettings baseRiver;
    WaterProfiles::apply(baseRiver, WaterEnvironmentProfile::River);
    check(deepSlow.flowSpeed < baseRiver.flowSpeed &&
              deepSlow.transparency <= baseRiver.transparency, "deep slow river");
    WaterSettings baseFalls;
    WaterProfiles::apply(baseFalls, WaterEnvironmentProfile::Waterfall);
    check(cascade.flowVerticalDrop > baseFalls.flowVerticalDrop, "cascade drop");

    // Custom + Default preserves authored values.
    WaterSettings custom;
    custom.environmentProfile = WaterEnvironmentProfile::Custom;
    custom.waveAmplitude = 3.25f;
    custom.waterColor = glm::vec3(0.11f, 0.22f, 0.33f);
    WaterSettings preserved = custom;
    WaterProfiles::apply(preserved, WaterEnvironmentProfile::Custom,
                         WaterSubProfile::Default);
    check(nearf(preserved.waveAmplitude, 3.25f) &&
              nearf(preserved.waterColor.g, 0.22f), "Custom preserves values");

    // Clamping.
    WaterSettings bad;
    WaterProfiles::apply(bad, WaterEnvironmentProfile::StormySea);
    bad.waveAmplitude = 999.0f;
    bad.transparency = -4.0f;
    bad.waveDirectionalSpread = 9.0f;
    bad.flowDirectionDeg = -45.0f;
    bad.shoreRunupHeight = 100.0f;
    bad.waveComponentCount = 99;
    bad.reflectionQuality = 99;
    bad.waveBands[2].wavelength = -3.0f;
    bad.waveBands[2].steepness = 5.0f;
    WaterProfiles::clamp(bad);
    check(bad.waveAmplitude <= 256.0f && bad.transparency >= 0.0f &&
              bad.waveDirectionalSpread <= 1.5708f + 1e-4f &&
              bad.flowDirectionDeg >= 0.0f && bad.flowDirectionDeg < 360.0f &&
              bad.shoreRunupHeight <= 8.0f && bad.waveComponentCount == 4 &&
              bad.reflectionQuality == 2 && bad.waveBands[2].wavelength > 0.0f &&
              bad.waveBands[2].steepness <= 0.92f, "clamp bounds");
}

void testSerializationMigration() {
    check(std::is_trivially_copyable_v<WaterSettings>,
          "WaterSettings trivially copyable");
    constexpr size_t kLegacySize = offsetof(WaterSettings, environmentProfile);
    check(kLegacySize > 0 && kLegacySize < sizeof(WaterSettings),
          "appended fields start after legacy prefix");
    // Simulate a pre-v10 shorter block read: copy only the legacy prefix bytes
    // into a default-initialized struct; appended fields keep clean defaults.
    WaterSettings source;
    source.waterColor = glm::vec3(0.2f, 0.3f, 0.4f);
    source.waveAmplitude = 2.5f;
    source.reflectionStrength = 0.77f;
    source.causticIntensity = 0.9f;
    std::vector<unsigned char> prefix(kLegacySize, 0);
    std::memcpy(prefix.data(), &source, kLegacySize);
    WaterSettings loaded{};
    std::memcpy(static_cast<void*>(&loaded), prefix.data(), kLegacySize);
    check(nearf(loaded.waterColor.z, 0.4f) && nearf(loaded.waveAmplitude, 2.5f) &&
              nearf(loaded.reflectionStrength, 0.77f) &&
              nearf(loaded.causticIntensity, 0.9f),
          "legacy prefix fields restored");
    check(loaded.environmentProfile == WaterEnvironmentProfile::Custom &&
              loaded.waveSpectrumModel == WaterWaveSpectrumModel::Legacy &&
              loaded.shoreShoalingStrength == 0.0f &&
              loaded.foamWhitecapStrength == 0.0f && loaded.flowSpeed == 0.0f,
          "migrated layer gets clean Custom/legacy defaults");
    // Current-size memcpy round-trip preserves all fields.
    WaterSettings profiled;
    WaterProfiles::apply(profiled, WaterEnvironmentProfile::Estuary,
                         WaterSubProfile::ShallowRocky);
    std::vector<unsigned char> bytes(sizeof(WaterSettings));
    std::memcpy(bytes.data(), &profiled, sizeof(WaterSettings));
    WaterSettings restored{};
    std::memcpy(&restored, bytes.data(), sizeof(WaterSettings));
    check(restored.environmentProfile == WaterEnvironmentProfile::Estuary &&
              restored.subProfile == WaterSubProfile::ShallowRocky &&
              nearf(restored.waveBands[1].wavelength,
                    profiled.waveBands[1].wavelength) &&
              nearf(restored.flowSpeed, profiled.flowSpeed) &&
              nearf(restored.turbidity, profiled.turbidity),
          "full WaterSettings raw round-trip");
    const std::string envSource = readText("src/world/scenes/SceneEnvironment.cpp");
    check(envSource.find("version 10") != std::string::npos &&
              envSource.find("kSceneEnvironmentSaveVersion = 10") != std::string::npos &&
              envSource.find("readCompatBlock") != std::string::npos,
          "SceneEnvironment explicit v10 migration");
}

void testGpuLayoutAndPacking() {
    check(sizeof(WaterParams) == 69 * sizeof(glm::vec4), "WaterParams 69 vec4");
    check(sizeof(WaterParams) == 1104, "WaterParams 1104 bytes");
    check(alignof(WaterParams) == alignof(glm::vec4), "WaterParams vec4 alignment");
    check(offsetof(WaterParams, musicAudio1) == 40 * 16, "old audio offset stable");
    check(offsetof(WaterParams, profileInfo) == 42 * 16, "profileInfo offset");
    check(offsetof(WaterParams, waveBandsA) == 48 * 16, "waveBandsA offset");
    check(offsetof(WaterParams, waveBandsB) == 52 * 16, "waveBandsB offset");
    check(offsetof(WaterParams, shoreParams) == 56 * 16, "shoreParams offset");
    check(offsetof(WaterParams, surfaceParams) == 59 * 16, "surfaceParams offset");
    check(offsetof(WaterParams, foamProfile) == 60 * 16, "foamProfile offset");
    check(offsetof(WaterParams, opticsParams) == 62 * 16, "opticsParams offset");
    check(offsetof(WaterParams, opticsColor) == 63 * 16, "opticsColor offset");
    check(offsetof(WaterParams, opticsTurbidityColor) == 66 * 16, "turbidity color offset");
    check(offsetof(WaterParams, weatherResponse) == 67 * 16, "weatherResponse offset");
    check(offsetof(WaterParams, qualityParams) == 68 * 16, "qualityParams offset");

    WaterSettings s;
    WaterProfiles::apply(s, WaterEnvironmentProfile::Coastal, WaterSubProfile::Rocky);
    s.wavePeriod = 200.0f;
    s.noisePeriod = 128.0f;
    s.foamNoisePeriod = 16.0f;
    s.shoreWaveFade = 40.0f;
    s.flowDirectionDeg = 90.0f;
    s.flowSpeed = 1.75f;
    s.waveBands[1].directionOffsetDeg = 15.0f;
    s.waveCrossSwellAngleDeg = 35.0f;
    WaterParams gpu = WaterParamsPacking::pack(s);
    WaterParamsPacking::convertPeriodsToScales(gpu);
    check(nearf(gpu.profileInfo.x, 1.0f) && nearf(gpu.profileInfo.y, 2.0f) &&
              nearf(gpu.profileInfo.z, 0.0f), "pack profile enums");
    check(nearf(gpu.flowParams.x, 1.0f, 1e-5f) &&
              nearf(gpu.flowParams.y, 0.0f, 1e-5f) &&
              nearf(gpu.flowParams.z, 1.75f), "pack flow direction 90deg=+X");
    check(nearf(gpu.waveComponent1.x, 1.0f / 200.0f, 1e-6f),
          "wave period to spatial scale");
    check(nearf(gpu.params2.y, 1.0f / 128.0f, 1e-6f), "noise period scale");
    check(nearf(gpu.foamNoise.x, 1.0f / 16.0f, 1e-6f), "foam noise scale");
    check(nearf(gpu.waveMask.x, 40.0f), "shoreWaveFade stays in metres (fixed packing)");
    check(nearf(gpu.waveBandsB[1].x, glm::radians(15.0f), 1e-5f),
          "band offset radians");
    check(nearf(gpu.waveProfile2.x, glm::radians(35.0f), 1e-5f),
          "cross swell angle radians");
    check(nearf(gpu.waveProfile3.w, s.waveAmplitude), "authored wave height packed");
    check(nearf(gpu.opticsColor.w, s.shallowColorDepth) &&
              nearf(gpu.opticsScatter.w, s.fresnelF0) &&
              nearf(gpu.qualityParams.x, s.reflectionQuality) &&
              nearf(gpu.qualityParams.y, s.refractionQuality),
          "optics/quality packing");
    for (const glm::vec4& v : {gpu.profileInfo, gpu.flowParams, gpu.flowParams2,
                               gpu.waveProfile, gpu.waveProfile2, gpu.waveProfile3,
                               gpu.shoreParams, gpu.shoreParams2, gpu.shoreParams3,
                               gpu.surfaceParams, gpu.foamProfile, gpu.foamProfile2,
                               gpu.opticsParams, gpu.opticsColor, gpu.opticsScatter,
                               gpu.opticsRoughness, gpu.opticsTurbidityColor,
                               gpu.weatherResponse, gpu.qualityParams})
        check(finite4(v), "packed block finite");
    for (int i = 0; i < 4; ++i)
        check(finite4(gpu.waveBandsA[i]) && finite4(gpu.waveBandsB[i]),
              "packed band finite");

    // GLSL mirror contract: field names/order static check via text.
    const std::string glsl = readText("shaders/ssbo/WaterParams.glsl");
    for (const char* name : {"profileInfo", "flowParams", "waveProfile", "waveBandsA",
                             "waveBandsB", "shoreParams", "surfaceParams", "foamProfile",
                             "opticsParams", "opticsColor", "opticsScatter",
                             "opticsRoughness", "opticsTurbidityColor", "weatherResponse",
                             "qualityParams"})
        check(glsl.find(name) != std::string::npos,
              std::string("WaterParams.glsl has ") + name);
    const std::string named = readText("shaders/types/WaterParamsNamed.glsl");
    for (const char* name : {"waveComponentCount", "shoreShoalingStrength",
                             "foamWhitecapStrength", "turbidity", "flowVerticalDrop",
                             "waveBandWavelength", "reflectionQuality"})
        check(named.find(name) != std::string::npos,
              std::string("WaterParamsNamed decodes ") + name);
}

void testWaveReferenceMath() {
    WaterSettings s;
    WaterProfiles::apply(s, WaterEnvironmentProfile::OpenOcean);
    s.wavePhaseVariation = 0.0f; // deterministic reference uses no warp
    s.waveGrouping = 0.0f;
    s.waveCrossSwellRatio = 0.0f;
    const glm::vec2 p(12.0f, -7.5f);
    const float t = 11.25f;

    WaveRef a = evaluateSpectral(s, p, t, 20.0f);
    WaveRef b = evaluateSpectral(s, p, t, 20.0f);
    check(nearf(a.height, b.height, 1e-6f) && nearf(a.grad.x, b.grad.x, 1e-6f) &&
              nearf(a.grad.y, b.grad.y, 1e-6f), "wave field deterministic");
    WaveRef later = evaluateSpectral(s, p, t + 0.5f, 20.0f);
    check(!nearf(a.height, later.height, 1e-5f), "wave field evolves with shared time");
    check(std::isfinite(a.height) && std::isfinite(a.grad.x) &&
              std::isfinite(a.grad.y), "wave height/gradient finite");
    check(a.detJ > 0.0f && std::isfinite(a.detJ), "Gerstner Jacobian positive/finite");
    // Analytic normal finite and unit-length for a range of steep inputs.
    bool normalsOk = true;
    for (int i = 0; i < 32; ++i) {
        const glm::vec2 x(static_cast<float>(i) * 3.7f - 20.0f,
                          static_cast<float>(i) * -2.1f + 8.0f);
        WaveRef w = evaluateSpectral(s, x, t + static_cast<float>(i) * 0.37f, 15.0f);
        glm::vec3 n = glm::normalize(glm::vec3(-w.grad.x, 1.0f, -w.grad.y));
        normalsOk = normalsOk && finite3(n) && nearf(glm::length(n), 1.0f, 1e-4f);
    }
    check(normalsOk, "analytic normals finite and normalized");

    // Amplitude scaling linear in authored wave height.
    WaterSettings tall = s;
    tall.waveAmplitude = s.waveAmplitude * 2.0f;
    WaveRef c = evaluateSpectral(s, p, t, 20.0f);
    WaveRef d = evaluateSpectral(tall, p, t, 20.0f);
    check(nearf(d.height, c.height * 2.0f, 1e-3f), "wave amplitude scales linearly");
    // Superposition: disabling higher bands leaves band 0 contribution.
    WaveRef only0 = evaluateSpectral(s, p, t, 20.0f, 1);
    check(!nearf(only0.height, c.height, 1e-4f), "multi-band superposition changes field");
    // Direction steering: propagation along a direction advances phase by k*d.
    WaterSettings steering = s;
    steering.shoreWaveAngle = 90.0f;
    steering.shoreShoalingStrength = 0.0f;
    steering.waveComponentCount = 1;
    const float lambda = steering.waveBands[0].wavelength;
    const glm::vec2 p0(17.0f, -9.0f);
    WaveRef base = evaluateSpectral(steering, p0, 0.0f, 50.0f);
    WaveRef along = evaluateSpectral(steering, p0 + glm::vec2(lambda, 0.0f), 0.0f, 50.0f);
    WaveRef across = evaluateSpectral(steering, p0 + glm::vec2(lambda * 0.5f, 0.0f), 0.0f, 50.0f);
    check(nearf(along.height, base.height, 1e-3f),
          "90deg wave direction repeats along +X wavelength");
    check(!nearf(across.height, base.height, 1e-3f),
          "wave direction does not repeat across -Z at same wavelength");

    // Spectral models redistribute weight differently.
    const float pm = spectrumWeight(WaterWaveSpectrumModel::PiersonMoskowitz, 65.0f, 130.0f);
    const float jon = spectrumWeight(WaterWaveSpectrumModel::Jonswap, 65.0f, 130.0f);
    const float phi = spectrumWeight(WaterWaveSpectrumModel::Phillips, 65.0f, 130.0f);
    check(std::fabs(pm - jon) > 1e-4f && std::fabs(jon - phi) > 1e-4f,
          "spectral models differ at off-peak band");
    WaterSettings pmS = s, piS = s;
    pmS.waveSpectrumModel = WaterWaveSpectrumModel::PiersonMoskowitz;
    piS.waveSpectrumModel = WaterWaveSpectrumModel::Phillips;
    check(!nearf(evaluateSpectral(pmS, p, t, 20.0f).height,
                 evaluateSpectral(piS, p, t, 20.0f).height, 1e-4f),
          "spectral model changes summed wave field");

    // LOD stability: fading detail reduces high-frequency energy but stays finite.
    WaveRef full = evaluateSpectral(s, p, t, 20.0f, 4, 1.0f);
    WaveRef mid = evaluateSpectral(s, p, t, 20.0f, 2, 1.0f);
    WaveRef low = evaluateSpectral(s, p, t, 20.0f, 4, 0.15f);
    check(nearf(low.height, full.height * 0.15f, 1e-3f),
          "detail LOD scales wave amplitude smoothly");
    check(std::isfinite(mid.height) && std::isfinite(mid.grad.x) &&
              std::isfinite(mid.grad.y), "band-capped LOD finite");
    check(std::fabs(full.grad.x) + std::fabs(full.grad.y) >
              std::fabs(mid.grad.x) + std::fabs(mid.grad.y) - 1e-3f,
          "more bands retain at least as much slope");

    // Flow chop/flow environment fields are populated and finite.
    WaterSettings river;
    WaterProfiles::apply(river, WaterEnvironmentProfile::River);
    check(river.flowMode == WaterFlowMode::River && river.flowSpeed > 0.0f &&
              river.flowTurbulence > 0.0f && river.flowObstacleInteraction > 0.0f,
          "river flow fields populated");
    WaterSettings falls;
    WaterProfiles::apply(falls, WaterEnvironmentProfile::Waterfall);
    check(falls.flowMode == WaterFlowMode::Waterfall && falls.flowVerticalDrop > 0.0f &&
              falls.foamSplashStrength > 0.0f && falls.foamTurbulenceStrength > 0.0f,
          "waterfall flow fields populated");
}

void testShorelineReference() {
    WaterSettings coastal;
    WaterProfiles::apply(coastal, WaterEnvironmentProfile::Coastal);
    WaterSettings flat = coastal;
    flat.shoreShoalingStrength = 0.0f;
    flat.foamBreakingStrength = 0.0f;

    // Shoaling grows monotonically toward the break depth.
    ShoreRef deep = evaluateShore(coastal, 80.0f, 0.5f, 0.4f, 0.0f, {0, 0, 0});
    ShoreRef mid = evaluateShore(coastal, 20.0f, 0.5f, 0.4f, 0.0f, {0, 0, 0});
    ShoreRef shallow = evaluateShore(coastal, 1.5f, 0.5f, 0.4f, 0.0f, {0, 0, 0});
    check(deep.shoaling < mid.shoaling && mid.shoaling < shallow.shoaling,
          "shoaling influence increases toward shore");
    check(shallow.gain > mid.gain && mid.gain >= deep.gain,
          "shoal height gain increases in shallower water");
    check(nearf(evaluateShore(flat, 1.5f, 0.5f, 0.4f, 0.0f, {0, 0, 0}).gain, 1.0f),
          "shoaling strength 0 keeps legacy gain 1");
    // Breaking is continuous and strongest in the shallow surf zone.
    ShoreRef deepBreak = evaluateShore(coastal, 20.0f, 0.9f, 0.9f, 0.0f, {0, 0, 0});
    ShoreRef surfBreak = evaluateShore(coastal, 1.2f, 0.9f, 0.9f, 0.0f, {0, 0, 0});
    check(deepBreak.breaking < 1e-4f && surfBreak.breaking > 0.1f,
          "breaking gated to the surf zone");
    ShoreRef before = evaluateShore(coastal, 2.55f, 0.9f, 0.9f, 0.0f, {0, 0, 0});
    ShoreRef after = evaluateShore(coastal, 2.50f, 0.9f, 0.9f, 0.0f, {0, 0, 0});
    check(std::fabs(before.breaking - after.breaking) < 0.25f,
          "breaking transition continuous across depth threshold");
    // Swash run-up/backwash phases and irregular secondary cycle.
    float maxRunup = 0.0f, maxBackwash = 0.0f;
    bool phasesOpposed = true;
    for (int i = 0; i < 64; ++i) {
        const float t = static_cast<float>(i) * 0.35f;
        ShoreRef s = evaluateShore(coastal, 0.25f, 0.5f, 0.3f, t, {3.0f, 0, -2.0f});
        maxRunup = std::max(maxRunup, s.runup);
        maxBackwash = std::max(maxBackwash, s.backwash);
        if (s.swash > 0.2f && s.runup <= 0.0f) phasesOpposed = false;
        if (s.swash < -0.2f && s.backwash <= 0.0f) phasesOpposed = false;
    }
    check(maxRunup > 0.1f && maxBackwash > 0.05f && phasesOpposed,
          "run-up/backwash follow swash phase");
    // Deep sentinel produces no shoaling/breaking but finite state.
    ShoreRef sentinel = evaluateShore(coastal, -1.0f, 0.5f, 0.4f, 1.0f, {0, 0, 0});
    check(sentinel.shoaling < 1e-4f && sentinel.breaking < 1e-4f,
          "deep sentinel stays deep");

    // Foam masks: contact foam peaks at depth 0 and falls off; whitecaps need
    // sufficient steepness/threshold; legacy default has no offshore whitecap.
    auto shoreMask = [](float depth, const WaterSettings& wp) {
        if (depth < 0.0f) return 0.0f;
        const float width = std::max(wp.foamContactWidth, 1e-3f);
        float t = std::clamp(depth / (width * 0.45f), 0.0f, 1.0f);
        float band = 1.0f - (t * t * (3.0f - 2.0f * t));
        return band * band;
    };
    check(shoreMask(0.0f, coastal) > 0.99f &&
              shoreMask(coastal.foamContactWidth * 0.5f, coastal) < 0.05f &&
              shoreMask(50.0f, coastal) < 1e-5f, "shore foam band falloff");
    auto whitecap = [](const WaterSettings& wp, float steep) {
        if (wp.foamWhitecapStrength <= 0.0f) return 0.0f;
        float thr = std::clamp(wp.foamWhitecapThreshold, 0.0f, 1.0f);
        float t = std::clamp((steep - thr) / 0.28f, 0.0f, 1.0f);
        t = t * t * (3.0f - 2.0f * t);
        return t * wp.foamWhitecapStrength;
    };
    WaterSettings legacy;
    WaterProfiles::apply(legacy, WaterEnvironmentProfile::Custom);
    check(whitecap(legacy, 1.0f) == 0.0f, "legacy default no open whitecaps");
    check(whitecap(coastal, coastal.foamWhitecapThreshold - 0.1f) < 0.01f &&
              whitecap(coastal, coastal.foamWhitecapThreshold + 0.25f) > 0.2f,
          "whitecap threshold response");
    // Flow foam localization parameters.
    WaterSettings rapids;
    WaterProfiles::apply(rapids, WaterEnvironmentProfile::Rapids);
    check(rapids.foamTurbulenceStrength > 0.5f &&
              rapids.flowObstacleInteraction > 0.5f &&
              rapids.flowTurbulence > 0.5f, "rapids turbulence foam fields");
}

void testSourceAndSceneContract() {
    const char* required[] = {
        "src/core/types/WaterEnvironmentProfile.hpp",
        "src/core/types/WaterSubProfile.hpp",
        "src/core/types/WaterWaveSpectrumModel.hpp",
        "src/core/types/WaterFlowMode.hpp",
        "src/core/types/WaterWaveBand.hpp",
        "src/world/weather/WaterProfiles.hpp",
        "src/world/weather/WaterProfiles.cpp",
        "src/render/passes/water/WaterParamsPacking.hpp",
        "src/render/passes/water/WaterParamsPacking.cpp",
        "shaders/includes/weather/WaterEnvironment.glsl",
        "shaders/includes/weather/WaterShoreline.glsl",
        "shaders/includes/weather/WaterOptics.glsl",
        "shaders/includes/octree/RaymarchWaterSurface.glsl",
        "shaders/includes/octree/RaymarchWaterReflection.glsl",
        "shaders/includes/octree/RaymarchWaterRefraction.glsl",
        "assets/scenes/water-environments.vkscene",
        "src/world/scenes/components/WaterEnvironmentsScene.hpp",
        "src/world/scenes/components/WaterEnvironmentsScene.cpp",
    };
    for (const char* path : required)
        check(fileExists(path), std::string("exists: ") + path);

    const std::string gerstner = readText("shaders/includes/weather/Gerstner.glsl");
    check(gerstner.find("waterWaveField") != std::string::npos &&
              gerstner.find("waveBandWavelength") != std::string::npos &&
              gerstner.find("waterSpectrumBandWeight") != std::string::npos &&
              gerstner.find("cross-swell") != std::string::npos &&
              (gerstner.find("Wave-group") != std::string::npos ||
               gerstner.find("wave-group") != std::string::npos),
          "Gerstner spectral/groups markers");
    check(gerstner.find("f.shoreRunup") == std::string::npos,
          "WaterWaveField contract unchanged (no shoreRunup field)");
    const std::string shoreline = readText("shaders/includes/weather/WaterShoreline.glsl");
    check(shoreline.find("waterShoreState") != std::string::npos &&
              shoreline.find("waterShoreRefractDir") != std::string::npos &&
              shoreline.find("waterShoreRunupOffset") != std::string::npos &&
              shoreline.find("waterBreakingCurl") != std::string::npos,
          "WaterShoreline shoaling/refraction/run-up/curl");
    const std::string optics = readText("shaders/includes/weather/WaterOptics.glsl");
    check(optics.find("waterColumnShade") != std::string::npos &&
              optics.find("waterCausticFocus") != std::string::npos &&
              optics.find("waterGlitterSpecular") != std::string::npos &&
              optics.find("waterReflectionRoughness") != std::string::npos &&
              optics.find("suspendedParticleDensity") != std::string::npos,
          "WaterOptics column/caustics/glitter/roughness");
    const std::string env = readText("shaders/includes/weather/WaterEnvironment.glsl");
    check(env.find("windSVF") != std::string::npos &&
              env.find("sky.precipitationFx") != std::string::npos &&
              env.find("waterRainRippleGradient") != std::string::npos &&
              env.find("waterFlowChopGradient") != std::string::npos &&
              env.find("VULKAN") == std::string::npos,
          "WaterEnvironment wind/rain/flow shared clock");
    const std::string foam = readText("shaders/includes/weather/WaterFoam.glsl");
    check(foam.find("waterWhitecapFoam") != std::string::npos &&
              foam.find("shore.breaking") != std::string::npos &&
              foam.find("flowFoam") != std::string::npos &&
              foam.find("rainSplash") != std::string::npos &&
              foam.find("waterContactFoam") != std::string::npos,
          "WaterFoam distinct sources");
    const std::string surface = readText("shaders/includes/octree/RaymarchWaterSurface.glsl");
    check(surface.find("rmWaterSurfaceDisplaced") != std::string::npos &&
              surface.find("rmWaterSurfaceWithDepth") != std::string::npos &&
              surface.find("rayDisplace") != std::string::npos &&
              surface.find("steepSheet") != std::string::npos,
          "RaymarchWaterSurface displacement/hooks/sheet flow");
    const std::string refl = readText("shaders/includes/octree/RaymarchWaterReflection.glsl");
    const std::string refr = readText("shaders/includes/octree/RaymarchWaterRefraction.glsl");
    check(refl.find("rmWaterReflectionBudget(WaterParamsNamed") != std::string::npos &&
              refl.find("waterReflectionRoughness") != std::string::npos &&
              refl.find("lightningSkyRadiance") != std::string::npos,
          "reflection quality/roughness/lightning");
    check(refr.find("rmWaterRefractionBudget") != std::string::npos &&
              refr.find("waterColumnShade") != std::string::npos &&
              refr.find("waterCausticIrradiance") != std::string::npos &&
              refr.find("rmWaterRefractionThicknessScale") != std::string::npos,
          "refraction quality/optics/caustics");

    const std::string widget = readText("src/ui/widgets/weather/components/WaterWidget.cpp");
    for (const char* section : {"Environment Profile", "Sub-Profile", "\"Environment\"",
                                "\"Waves\"", "\"Shoreline\"", "\"Surface Detail\"",
                                "\"Foam\"", "\"Optical\"", "\"Flow\"",
                                "\"Quality / Performance\"", "WaterProfiles::apply"})
        check(widget.find(section) != std::string::npos,
              std::string("WaterWidget section/control: ") + section);
    for (const char* field : {"waveSpectrumModel", "waveDirectionalSpread",
                              "waveCrossSwellRatio", "waveGrouping",
                              "shoreShoalingStrength", "shoreRefractionStrength",
                              "shoreRunupHeight", "foamWhitecapStrength",
                              "foamBreakingStrength", "turbidity", "shallowColor",
                              "flowMode", "flowSpeed", "flowObstacleInteraction",
                              "simulationQuality", "reflectionQuality",
                              "refractionQuality"})
        check(widget.find(field) != std::string::npos,
              std::string("WaterWidget drives ") + field);

    const std::string envSrc = readText("src/world/weather/WeatherSystem.cpp");
    check(envSrc.find("VULKAN_WATER_PROFILE") != std::string::npos &&
              envSrc.find("VULKAN_WATER_SUBPROFILE") != std::string::npos &&
              envSrc.find("VULKAN_WATER_ENV_VIEW") == std::string::npos,
          "WeatherSystem headless profile override");
    const std::string scene = readText("assets/scenes/water-environments.vkscene");
    for (const char* marker : {"water-environments", "sandy-beach-slope",
                               "rocky-headland", "lake-ridge-west",
                               "ocean-bed", "roughsea-bed", "river-bed",
                               "estuary-bay-bed", "lagoon-ring-west",
                               "falls-plateau", "falls-sheet",
                               "sandy-water", "roughsea-water", "river-water",
                               "estuary-water", "lagoon-water", "falls-pool-water",
                               "falls-sheet", "sandy-beach", "rocky-coast",
                               "calm-mountain-lake", "open-ocean", "rough-sea",
                               "river-rocks", "estuary", "lagoon",
                               "waterfall-rapids", "farPlane"})
        check(scene.find(marker) != std::string::npos,
              std::string("water environments scene marker: ") + marker);
    int waterBoxes = 0;
    size_t pos = 0;
    while ((pos = scene.find("\"kind\": \"normal\"", pos)) != std::string::npos) {
        ++waterBoxes;
        pos += 10;
    }
    check(waterBoxes >= 9, "scene has 9+ water (normal brush) objects");
}

} // namespace

int main() {
    testProfileDefaultsAndSelection();
    testSerializationMigration();
    testGpuLayoutAndPacking();
    testWaveReferenceMath();
    testShorelineReference();
    testSourceAndSceneContract();
    std::printf("water environment test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
