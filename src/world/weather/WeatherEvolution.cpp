#include "src/world/weather/WeatherEvolution.hpp"

#include <algorithm>
#include <cmath>

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float smoothstep(float edge0, float edge1, float x) {
    if (edge1 <= edge0) return x >= edge1 ? 1.0f : 0.0f;
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

void relax(float& value, float target, float rate, float h) {
    const float alpha = 1.0f - std::exp(-std::max(rate, 0.0f) * h);
    value += (target - value) * std::clamp(alpha, 0.0f, 1.0f);
}

void frontNormal(const WeatherEvolutionSettings& s, float& nx, float& nz) {
    const float rad = s.frontDirectionDeg * 0.017453292519943295f;
    nx = std::cos(rad);
    nz = std::sin(rad);
}

} // namespace

WeatherEvolution::WeatherEvolution() {
    settings_.sanitize();
    reset();
}

void WeatherEvolution::configure(const WeatherEvolutionSettings& settings) {
    settings_ = settings;
    settings_.sanitize();
    reset();
}

void WeatherEvolution::reset() {
    state_ = WeatherEvolutionState{};
    state_.humidity = clamp01(settings_.humidity);
    state_.temperatureC = 15.0f + settings_.temperatureOffsetC;
    state_.pressureHpa = 1013.0f + settings_.pressureOffsetHpa;
    state_.stability = clamp01(settings_.stability);
    state_.verticalMotion =
        std::clamp(settings_.verticalMotion, -1.0f, 1.0f);
    state_.windShear = std::clamp(settings_.windShear, 0.0f, 1.5f);
    state_.frontPositionKm =
        settings_.frontEnabled ? settings_.frontInitialPositionKm : 0.0f;
    state_.frontStrength =
        settings_.frontEnabled ? settings_.frontStrength : 0.0f;
    state_.stormRadiusKm = settings_.stormRadiusKm;
    state_.stormCenterXKm = 0.0f;
    state_.stormCenterZKm = 0.0f;
    const float instability = 1.0f - state_.stability;
    state_.convection = clamp01(settings_.convectiveActivity * instability * 0.8f);
    state_.cloudWater =
        clamp01((state_.humidity - 0.35f) * 0.9f + 0.1f * state_.convection);
    state_.cloudDevelopment =
        clamp01((state_.humidity - 0.45f) * 0.7f + 0.35f * state_.convection);
    state_.stormIntensity = settings_.stormEnabled
        ? clamp01(settings_.stormInitialStrength) : 0.0f;
    state_.developmentTrend = 0.0f;
    state_.precipitationPotential = 0.0f;
    state_.precipitationRate = 0.0f;
    state_.visibilityKm = 30.0f;
    state_.surfaceWetness = 0.0f;
    state_.evaporationPotential = 0.0f;
    state_.rngState = settings_.seed != 0ull ? settings_.seed
                                             : 0x9e3779b97f4a7c15ull;
    updateStage();
}

float WeatherEvolution::nextRandom() {
    // xorshift64* deterministic RNG (state persisted in WeatherEvolutionState).
    uint64_t x = state_.rngState;
    if (x == 0ull) x = 0x9e3779b97f4a7c15ull;
    x ^= x >> 12u;
    x ^= x << 25u;
    x ^= x >> 27u;
    state_.rngState = x;
    const uint64_t v = x * 2685821657736338717ull;
    return static_cast<float>((v >> 40u) & 0xffffffu) *
           (1.0f / 16777215.0f);
}

void WeatherEvolution::update(float realDeltaSeconds, float ambientTempC,
                              float ambientHumidity, float windX, float windZ,
                              float dayFactor, bool paused) {
    if (settings_.mode == WeatherEvolutionMode::Disabled || paused) return;
    if (!(realDeltaSeconds > 0.0f)) return;
    const float scale = std::clamp(settings_.timeScale, 0.0f, 20.0f);
    if (scale <= 0.0f) return;
    const float fixedStep = std::clamp(settings_.fixedStepSeconds, 0.05f, 2.0f);
    state_.accumulator += realDeltaSeconds * scale;
    const int maxSteps = std::clamp(settings_.maxSubSteps, 1, 128);
    int steps = 0;
    while (state_.accumulator >= fixedStep && steps < maxSteps) {
        step(fixedStep, ambientTempC, ambientHumidity, windX, windZ,
             std::clamp(dayFactor, 0.0f, 1.0f));
        state_.accumulator -= fixedStep;
        ++steps;
    }
    // If a very large frame gap exceeded the catch-up budget, drop the excess
    // instead of spiralling; deterministic for a given clamped step budget.
    if (steps >= maxSteps && state_.accumulator > fixedStep) {
        state_.accumulator = std::fmod(state_.accumulator, fixedStep);
    }
}

void WeatherEvolution::step(float h, float ambientTempC,
                            float ambientHumidity, float windX, float windZ,
                            float dayFactor) {
    const float rTemp = nextRandom() - 0.5f;
    const float rPress = nextRandom() - 0.5f;
    const float rHum = nextRandom() - 0.5f;
    const float rVert = nextRandom() - 0.5f;
    // DirectOverride explicitly forces the atmosphere toward the target
    // conditions for controlled laboratory experiments; the slow relaxation
    // path remains for Natural/Assisted evolution.
    const float modeRate = settings_.mode == WeatherEvolutionMode::DirectOverride
        ? 5.0f : 1.0f;

    float nx = 1.0f, nz = 0.0f;
    frontNormal(settings_, nx, nz);
    const float width = std::max(settings_.frontWidthKm, 10.0f);
    const float frontInfluence = settings_.frontEnabled
        ? state_.frontStrength *
          std::exp(-(state_.frontPositionKm / width) *
                   (state_.frontPositionKm / width))
        : 0.0f;
    const float stormInfluence = clamp01(state_.stormIntensity);

    // ── Temperature / pressure / stability ─────────────────────────────
    const float targetTemp = ambientTempC + settings_.temperatureOffsetC
        + state_.forcingTemperatureC
        - 2.5f * stormInfluence - 1.5f * frontInfluence + rTemp * 0.12f;
    relax(state_.temperatureC, std::clamp(targetTemp, -60.0f, 55.0f),
          0.05f * modeRate, h);
    const float targetPressure = 1013.0f + settings_.pressureOffsetHpa
        + state_.forcingPressureHpa
        - 7.0f * stormInfluence - 3.0f * frontInfluence + rPress * 0.30f;
    relax(state_.pressureHpa, std::clamp(targetPressure, 850.0f, 1080.0f),
          0.06f * modeRate, h);
    const float targetStability = clamp01(settings_.stability
        + 0.25f * stormInfluence - 0.15f * frontInfluence);
    relax(state_.stability, targetStability, 0.05f, h);

    // ── Moisture ───────────────────────────────────────────────────────
    const float baseHumidity = clamp01(settings_.humidity
        + 0.15f * (ambientHumidity - 0.5f));
    const float targetHumidity = clamp01(baseHumidity
        + 0.28f * frontInfluence + 0.15f * stormInfluence
        + 0.010f * state_.surfaceWetness + state_.forcingHumidity
        - 0.15f * (state_.precipitationRate / 4.0f) + rHum * 0.02f);
    relax(state_.humidity, targetHumidity,
          (0.04f + 0.02f * settings_.cloudFormationRate) * modeRate, h);

    // ── Vertical motion / convection ───────────────────────────────────
    const float instability = clamp01(1.0f - state_.stability);
    const float thermal = settings_.verticalMotion + state_.forcingVerticalMotion
        + settings_.convectiveActivity * instability * state_.humidity *
          (0.35f + 0.65f * dayFactor);
    const float downdraft = -0.55f * state_.precipitationRate *
                            (0.5f + 0.5f * state_.stormIntensity);
    const float targetVertical =
        std::clamp(thermal + downdraft + rVert * 0.03f, -1.0f, 1.0f);
    relax(state_.verticalMotion, targetVertical, 0.15f * modeRate, h);

    const float convDrive = settings_.convectiveActivity *
        (0.30f + 0.70f * dayFactor) *
        std::clamp(1.2f * instability + 0.35f * std::max(state_.verticalMotion, 0.0f),
                   0.0f, 1.5f) *
        smoothstep(0.25f, 0.85f, state_.humidity);
    const float convTarget = clamp01(convDrive + state_.forcingConvection
                                     + 0.35f * frontInfluence
                                     + 0.25f * stormInfluence);
    relax(state_.convection, convTarget, 0.10f * modeRate, h);

    // ── Cloud water / development ──────────────────────────────────────
    const float condensation =
        smoothstep(0.38f + 0.18f * state_.stability, 0.85f, state_.humidity);
    const float waterGain = condensation * (0.35f + 0.65f * state_.convection) *
                            settings_.cloudFormationRate * 0.10f;
    const float waterLoss = state_.precipitationRate * 0.02f
        + settings_.cloudDissipationRate * 0.010f * (1.0f - state_.humidity);
    state_.cloudWater =
        clamp01(state_.cloudWater + (waterGain - waterLoss) * h);

    const float cloudGrowth = settings_.cloudGrowthRate *
        (0.35f + 1.2f * state_.convection) *
        (0.4f + 0.6f * state_.cloudWater) *
        (1.0f - 0.3f * state_.stability) * 0.10f;
    const float cloudDecay = settings_.cloudDissipationRate *
        (0.005f + 0.030f * (1.0f - state_.humidity)
         + 0.006f * state_.precipitationRate);
    const float previousDevelopment = state_.cloudDevelopment;
    state_.cloudDevelopment =
        clamp01(state_.cloudDevelopment + (cloudGrowth - cloudDecay) * h);
    const float rateOfDevelopment =
        (state_.cloudDevelopment - previousDevelopment) / std::max(h, 1.0e-4f);
    relax(state_.developmentTrend, rateOfDevelopment, 0.5f, h);

    // ── Precipitation potential and rate ───────────────────────────────
    const float potentialTarget = clamp01(settings_.precipitationPotential *
        state_.cloudWater * (0.4f + 0.6f * state_.cloudDevelopment) *
        (0.4f + 0.6f * state_.convection) + state_.forcingPrecipitation);
    relax(state_.precipitationPotential, potentialTarget, 0.18f, h);
    const float stormRain = 0.6f * stormInfluence *
        clamp01(state_.precipitationPotential * 2.0f);
    const float rateTarget = std::clamp(
        4.0f * state_.precipitationPotential *
            (0.5f + 0.5f * state_.convection) + stormRain,
        0.0f, 4.0f);
    relax(state_.precipitationRate, rateTarget, 0.10f, h);

    // ── Storm intensity lifecycle ──────────────────────────────────────
    if (settings_.stormEnabled && settings_.stormDevelopment > 0.001f) {
        const float drive = settings_.stormDevelopment * state_.cloudDevelopment *
            state_.convection * smoothstep(0.20f, 0.65f, state_.cloudWater);
        const float stormTarget = clamp01(drive * 1.8f);
        const float stormRate = (stormTarget > state_.stormIntensity
                                     ? 0.12f : 0.05f) *
            (0.5f + 0.5f * settings_.stormDevelopment);
        relax(state_.stormIntensity, stormTarget, stormRate, h);
    } else {
        relax(state_.stormIntensity, 0.0f, 0.08f, h);
    }

    // ── Wind, shear, front and storm advection ─────────────────────────
    const float targetWindX = windX + state_.forcingWindX +
        nx * 2.5f * frontInfluence + 1.2f * stormInfluence;
    const float targetWindZ = windZ + state_.forcingWindZ +
        nz * 2.5f * frontInfluence - 0.8f * stormInfluence;
    relax(state_.windX, targetWindX, 0.08f, h);
    relax(state_.windZ, targetWindZ, 0.08f, h);
    relax(state_.windShear, std::clamp(settings_.windShear, 0.0f, 1.5f),
          0.06f, h);

    if (settings_.frontEnabled) {
        state_.frontPositionKm +=
            std::clamp(settings_.frontSpeedKmh, 0.0f, 150.0f) * h / 3600.0f;
        state_.frontPositionKm =
            std::clamp(state_.frontPositionKm, -10000.0f, 10000.0f);
        relax(state_.frontStrength, clamp01(settings_.frontStrength), 0.08f, h);
    } else {
        relax(state_.frontStrength, 0.0f, 0.08f, h);
    }
    state_.stormCenterXKm = std::clamp(
        state_.stormCenterXKm + state_.windX * h * 0.001f, -10000.0f, 10000.0f);
    state_.stormCenterZKm = std::clamp(
        state_.stormCenterZKm + state_.windZ * h * 0.001f, -10000.0f, 10000.0f);
    relax(state_.stormRadiusKm,
          std::clamp(settings_.stormRadiusKm, 20.0f, 800.0f), 0.05f, h);

    // ── Surface wetness / evaporation (Phase 6 feedback) ───────────────
    // Simplified aggregated reservoir: precipitation wets, temperature,
    // daylight, wind and dry air evaporate. Feeds humidity/mist/visibility.
    const float wetGain = state_.precipitationRate * 0.012f *
        (1.0f - state_.surfaceWetness);
    const float tempFactor = std::clamp((state_.temperatureC + 10.0f) / 35.0f,
                                        0.1f, 1.6f);
    const float windFactor = 1.0f + 0.12f * std::clamp(
        std::sqrt(state_.windX * state_.windX + state_.windZ * state_.windZ),
        0.0f, 15.0f);
    const float dryFactor = 0.35f + 0.65f * (1.0f - state_.humidity);
    const float evapRate = 0.012f * tempFactor * windFactor * dryFactor *
        (0.35f + 0.65f * dayFactor);
    const float wetLoss = evapRate * state_.surfaceWetness;
    state_.surfaceWetness =
        clamp01(state_.surfaceWetness + (wetGain - wetLoss) * h);
    state_.evaporationPotential = clamp01(evapRate * state_.surfaceWetness * 12.0f);

    // ── Visibility and diagnostics ─────────────────────────────────────
    const float visibilityTarget = 30.0f *
        (1.0f - 0.78f * clamp01(state_.precipitationRate / 4.0f)) *
        (1.0f - 0.35f * smoothstep(0.65f, 1.0f, state_.humidity)) *
        (1.0f - 0.16f * state_.surfaceWetness) *
        (1.0f - 0.20f * stormInfluence);
    relax(state_.visibilityKm, std::clamp(visibilityTarget, 0.4f, 40.0f),
          0.15f, h);

    state_.simTime += h;
    updateStage();
}

void WeatherEvolution::updateStage() {
    WeatherEvolutionStage stage = WeatherEvolutionStage::Clear;
    if (state_.precipitationRate > 0.65f && state_.stormIntensity > 0.62f &&
        state_.precipitationPotential > 0.45f) {
        stage = WeatherEvolutionStage::Thunderstorm;
    } else if (state_.cloudDevelopment > 0.60f && state_.convection > 0.52f &&
               state_.verticalMotion > 0.22f && state_.stormIntensity > 0.28f) {
        stage = WeatherEvolutionStage::Cumulonimbus;
    } else if (state_.cloudDevelopment > 0.38f &&
               (state_.convection > 0.42f || state_.verticalMotion > 0.24f)) {
        stage = WeatherEvolutionStage::ToweringCumulus;
    } else if (state_.cloudDevelopment > 0.18f) {
        stage = WeatherEvolutionStage::FairCumulus;
    } else if (state_.cloudDevelopment > 0.06f) {
        stage = WeatherEvolutionStage::CumulusForming;
    }
    if (state_.developmentTrend < -0.015f && state_.cloudDevelopment > 0.05f &&
        stage != WeatherEvolutionStage::Clear) {
        stage = WeatherEvolutionStage::Dissipating;
    }
    if (state_.humidity > 0.82f && state_.cloudWater > 0.35f &&
        state_.stability > 0.62f && state_.convection < 0.35f &&
        state_.precipitationRate < 0.35f) {
        stage = WeatherEvolutionStage::Overcast;
    }
    state_.stage = stage;
}

void WeatherEvolution::writeCloudDynamics(CloudDynamicsSettings& out) const {
    out.enabled = settings_.mode != WeatherEvolutionMode::Disabled;
    out.time = state_.simTime;
    out.humidity = state_.humidity;
    out.temperatureC = state_.temperatureC;
    out.pressureHpa = state_.pressureHpa;
    out.stability = state_.stability;
    out.verticalMotion = state_.verticalMotion;
    out.convection = state_.convection;
    out.cloudDevelopment = state_.cloudDevelopment;
    out.cloudWater = state_.cloudWater;
    out.precipitationPotential = state_.precipitationPotential;
    out.precipitationRate = state_.precipitationRate;
    out.stormIntensity = state_.stormIntensity;
    out.windShear = state_.windShear;
    out.windX = state_.windX;
    out.windZ = state_.windZ;
    float nx = 1.0f, nz = 0.0f;
    frontNormal(settings_, nx, nz);
    out.frontDirX = nx;
    out.frontDirZ = nz;
    if (!settings_.frontEnabled) {
        out.frontStrength = 0.0f;
        out.frontPositionKm = 0.0f;
        out.frontWidthKm = std::max(settings_.frontWidthKm, 10.0f);
    } else {
        out.frontStrength = state_.frontStrength;
        out.frontPositionKm = state_.frontPositionKm;
        out.frontWidthKm = std::max(settings_.frontWidthKm, 10.0f);
    }
    out.frontWidthKm = std::max(out.frontWidthKm, 10.0f);
    out.stormCenterXKm = state_.stormCenterXKm;
    out.stormCenterZKm = state_.stormCenterZKm;
    out.stormRadiusKm = std::max(state_.stormRadiusKm, 20.0f);
    out.developmentStage = static_cast<float>(static_cast<int>(state_.stage));
    out.visibilityKm = state_.visibilityKm;
    out.surfaceWetness = state_.surfaceWetness;
    out.evaporationPotential = state_.evaporationPotential;
    out.sanitize();
}
