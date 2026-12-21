#include "src/world/weather/WeatherSimulation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <utility>

#include "src/world/weather/WeatherSeason.hpp"
#include "src/world/weather/document/WeatherStateJson.hpp"
#include "src/world/weather/SolarCalculator.hpp"

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = 180.0 / kPi;
constexpr double kSecondsPerDay = 86400.0;
constexpr double kSynodicMonthDays = 29.530588853;
constexpr double kSiderealMonthDays = 27.321661;

double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
double smoothstep(double e0, double e1, double x) {
    if (e1 <= e0) return x >= e1 ? 1.0 : 0.0;
    const double t = clamp01((x - e0) / (e1 - e0));
    return t * t * (3.0 - 2.0 * t);
}
float mixf(float a, float b, float t) { return a + (b - a) * t; }
float lerpAngle(float from, float to, float t) {
    float delta = std::fmod(to - from, 360.0f);
    if (delta > 180.0f) delta -= 360.0f;
    if (delta < -180.0f) delta += 360.0f;
    return from + delta * t;
}
float normalizeDeg(float deg) {
    float out = std::fmod(deg, 360.0f);
    if (out < 0.0f) out += 360.0f;
    return out;
}

int64_t daysFromCivil(int y, int m, int d) {
    int year = y;
    year -= m <= 2 ? 1 : 0;
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = static_cast<unsigned>(
        (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1);
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) -
           719468;
}
void civilFromDays(int64_t z, int& y, int& m, int& d) {
    z += 719468;
    const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const unsigned doe = static_cast<unsigned>(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int year = static_cast<int>(yoe) + static_cast<int>(era) * 400;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned day = doy - (153 * mp + 2) / 5 + 1;
    const unsigned month = mp < 10 ? mp + 3 : mp - 9;
    y = year + (month <= 2 ? 1 : 0);
    m = static_cast<int>(month);
    d = static_cast<int>(day);
}

struct SplitMix64 {
    uint64_t state = 0;
    explicit SplitMix64(uint64_t seed) : state(seed) {}
    uint64_t next() {
        uint64_t z = (state += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    double unit() {
        return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0);
    }
    double range(double lo, double hi) {
        if (hi <= lo) return lo;
        return lo + (hi - lo) * unit();
    }
    int pickWeighted(const std::array<float, 7>& probabilities) {
        double sum = 0.0;
        for (float p : probabilities) sum += std::max(0.0f, p);
        if (sum <= 0.0) return static_cast<int>(weather::Preset::PartlyCloudy);
        double roll = unit() * sum;
        for (int i = 0; i < static_cast<int>(probabilities.size()); ++i) {
            roll -= std::max(0.0f, probabilities[static_cast<size_t>(i)]);
            if (roll <= 0.0) return i;
        }
        return static_cast<int>(probabilities.size()) - 1;
    }
};

double quantizeStep(double seconds, double step, double minimum) {
    step = std::max(step, 1.0);
    const double steps = std::max(1.0, std::round(seconds / step));
    return std::max(minimum, steps * step);
}

struct MonthlyInterp {
    float avgTemp = 20.0f;
    float minTemp = 15.0f;
    float maxTemp = 25.0f;
    float precip = 50.0f;
    float rainyDays = 5.0f;
    float humidity = 0.60f;
    float cloud = 0.40f;
    float windSpeed = 4.0f;
    float windDir = 0.0f;
    float stormProb = 0.05f;
    float snowProb = 0.0f;
    float frostProb = 0.0f;
    float visibility = 20.0f;
};

MonthlyInterp monthlyInterpolate(const WeatherDocument& profile, int month,
                                 int day, double hour) {
    const int days = WeatherSimulationConfig::daysInMonth(2026, month);
    const double frac = std::clamp(
        (static_cast<double>(day - 1) + hour / 24.0) / std::max(days, 1),
        0.0, 1.0);
    const float t = static_cast<float>(smoothstep(0.0, 1.0, frac));
    const MonthlyClimateSample& a = profile.monthly[static_cast<size_t>(month - 1)];
    const MonthlyClimateSample& b =
        profile.monthly[static_cast<size_t>(month % 12)];
    MonthlyInterp out;
    out.avgTemp = mixf(a.averageTemperatureC, b.averageTemperatureC, t);
    out.minTemp = mixf(a.minTemperatureC, b.minTemperatureC, t);
    out.maxTemp = mixf(a.maxTemperatureC, b.maxTemperatureC, t);
    out.precip = mixf(a.precipitationMm, b.precipitationMm, t);
    out.rainyDays = mixf(a.rainyDays, b.rainyDays, t);
    out.humidity = mixf(a.relativeHumidity, b.relativeHumidity, t);
    out.cloud = mixf(a.cloudCoverage, b.cloudCoverage, t);
    out.windSpeed = mixf(a.windSpeedMps, b.windSpeedMps, t);
    out.windDir = lerpAngle(a.windDirectionDeg, b.windDirectionDeg, t);
    out.stormProb = mixf(a.stormProbability, b.stormProbability, t);
    out.snowProb = mixf(a.snowProbability, b.snowProbability, t);
    out.frostProb = mixf(a.frostProbability, b.frostProbability, t);
    out.visibility = mixf(a.visibilityKm, b.visibilityKm, t);
    return out;
}

int dayOfYearInt(int year, int month, int day) {
    int doy = day;
    for (int m = 1; m < month; ++m)
        doy += WeatherSimulationConfig::daysInMonth(year, m);
    return doy;
}

int phaseStartDoy(int year, const WeatherSeasonalPhase& phase) {
    return dayOfYearInt(year, phase.startMonth, phase.startDay);
}

struct DailyInterp {
    float temperatureOffset = 0.0f;
    float humidityOffset = 0.0f;
    float windScale = 1.0f;
    float cloudOffset = 0.0f;
    float precipitationScale = 1.0f;
};

DailyInterp dailyInterpolate(const WeatherDocument& profile, double hour) {
    const auto& samples = profile.dailyCycle;
    if (samples.empty()) return {};
    const double h = std::fmod(hour, 24.0) < 0.0 ? std::fmod(hour, 24.0) + 24.0
                                                : std::fmod(hour, 24.0);
    size_t first = samples.size() - 1;
    size_t second = 0;
    double h0 = samples.back().hour - 24.0;
    double h1 = samples.front().hour;
    if (h >= samples.front().hour && h <= samples.back().hour) {
        for (size_t i = 0; i + 1 < samples.size(); ++i) {
            if (h >= samples[i].hour && h <= samples[i + 1].hour) {
                first = i; second = i + 1;
                h0 = samples[i].hour; h1 = samples[i + 1].hour;
                break;
            }
        }
    } else if (h > samples.back().hour) {
        first = samples.size() - 1; second = 0;
        h0 = samples.back().hour; h1 = samples.front().hour + 24.0;
    } else {
        first = samples.size() - 1; second = 0;
        h0 = samples.back().hour - 24.0; h1 = samples.front().hour;
    }
    const double span = std::max(h1 - h0, 1.0e-6);
    const double tt = clamp01((h - h0) / span);
    const float t = static_cast<float>(smoothstep(0.0, 1.0, tt));
    const DailyCycleSample& a = samples[first];
    const DailyCycleSample& b = samples[second];
    DailyInterp out;
    out.temperatureOffset = mixf(a.temperatureOffsetC, b.temperatureOffsetC, t);
    out.humidityOffset = mixf(a.humidityOffset, b.humidityOffset, t);
    out.windScale = mixf(a.windSpeedScale, b.windSpeedScale, t);
    out.cloudOffset = mixf(a.cloudOffset, b.cloudOffset, t);
    out.precipitationScale =
        mixf(a.precipitationScale, b.precipitationScale, t);
    return out;
}

float presetTemperatureDelta(weather::Preset preset) {
    switch (preset) {
        case weather::Preset::Clear: return 1.0f;
        case weather::Preset::PartlyCloudy: return 0.0f;
        case weather::Preset::Overcast: return -1.0f;
        case weather::Preset::Rain: return -2.5f;
        case weather::Preset::Storm: return -4.0f;
        case weather::Preset::Fog: return -1.0f;
        case weather::Preset::Snow: return -6.0f;
        default: return 0.0f;
    }
}
float presetHumidityDelta(weather::Preset preset) {
    switch (preset) {
        case weather::Preset::Clear: return -0.06f;
        case weather::Preset::Overcast: return 0.08f;
        case weather::Preset::Rain: return 0.18f;
        case weather::Preset::Storm: return 0.20f;
        case weather::Preset::Fog: return 0.16f;
        case weather::Preset::Snow: return 0.06f;
        default: return 0.0f;
    }
}
float presetCloudDelta(weather::Preset preset) {
    switch (preset) {
        case weather::Preset::Clear: return -0.28f;
        case weather::Preset::PartlyCloudy: return 0.0f;
        case weather::Preset::Overcast: return 0.22f;
        case weather::Preset::Rain: return 0.35f;
        case weather::Preset::Storm: return 0.45f;
        case weather::Preset::Fog: return 0.18f;
        case weather::Preset::Snow: return 0.30f;
        default: return 0.0f;
    }
}
float presetWindScale(weather::Preset preset) {
    switch (preset) {
        case weather::Preset::Clear: return 0.75f;
        case weather::Preset::Overcast: return 1.05f;
        case weather::Preset::Rain: return 1.45f;
        case weather::Preset::Storm: return 2.20f;
        case weather::Preset::Fog: return 0.35f;
        case weather::Preset::Snow: return 1.20f;
        default: return 1.0f;
    }
}
float presetVisibilityScale(weather::Preset preset) {
    switch (preset) {
        case weather::Preset::Rain: return 0.65f;
        case weather::Preset::Storm: return 0.35f;
        case weather::Preset::Fog: return 0.10f;
        case weather::Preset::Snow: return 0.45f;
        default: return 1.0f;
    }
}

} // namespace

WeatherSimulation::WeatherSimulation() { config_.clamp(); }

double WeatherSimulation::absoluteFromCivil(int year, int month, int day,
                                            double hour) const {
    return static_cast<double>(daysFromCivil(year, month, day)) * kSecondsPerDay +
           hour * 3600.0;
}

void WeatherSimulation::civilFromAbsolute(double absoluteSeconds, int& year,
                                          int& month, int& day,
                                          double& hour) const {
    double dayPart = std::floor(absoluteSeconds / kSecondsPerDay);
    const double secondOfDay = absoluteSeconds - dayPart * kSecondsPerDay;
    civilFromDays(static_cast<int64_t>(dayPart), year, month, day);
    hour = secondOfDay / 3600.0;
    if (hour >= 24.0) hour = std::fmod(hour, 24.0);
    if (hour < 0.0) hour += 24.0;
}

double WeatherSimulation::absoluteSimulatedSeconds() const {
    return absoluteFromCivil(year_, month_, day_, hour_);
}

void WeatherSimulation::setProfile(const WeatherDocument& profile) {
    profile_ = &profile;
    invalidateProfile();
}

void WeatherSimulation::invalidateProfile() { cacheValid_ = false; }

void WeatherSimulation::reset(const WeatherDocument& profile) {
    profile_ = &profile;
    config_.clamp();
    year_ = config_.startYear;
    month_ = config_.startMonth;
    day_ = config_.startDay;
    hour_ = config_.startHour;
    elapsedSimulatedSeconds_ = 0.0;
    paused_ = false;
    autoAdvance_ = true;
    autoWeather_ = profile.simulation.weatherAuto;
    autoAstronomy_ = profile.simulation.astronomyAuto;
    manualWeatherOverride_ = false;
    manualPreset_ = weather::Preset::PartlyCloudy;
    manualAuroraOverride_ = false;
    invalidateProfile();
}

void WeatherSimulation::resetClock() {
    config_.clamp();
    year_ = config_.startYear;
    month_ = config_.startMonth;
    day_ = config_.startDay;
    hour_ = config_.startHour;
    elapsedSimulatedSeconds_ = 0.0;
    invalidateProfile();
}

void WeatherSimulation::applyConfig(const WeatherSimulationConfig& config) {
    config_ = config;
    config_.clamp();
}

void WeatherSimulation::setDayDurationMinutes(float minutes) {
    if (!std::isfinite(minutes)) return;
    config_.dayDurationMinutes = std::clamp(
        minutes, WeatherSimulationConfig::kMinDayDurationMinutes,
        WeatherSimulationConfig::kMaxDayDurationMinutes);
}

void WeatherSimulation::setSimulationSpeed(float speed) {
    if (!std::isfinite(speed)) return;
    config_.simulationSpeed = std::clamp(speed, 0.0f, 1000.0f);
}

void WeatherSimulation::setSeed(uint64_t seed) {
    config_.seed = seed;
    invalidateProfile();
}

void WeatherSimulation::setManualWeatherOverride(bool value) {
    manualWeatherOverride_ = value;
}

void WeatherSimulation::setManualPreset(weather::Preset preset) {
    if (preset == weather::Preset::Count) return;
    manualWeatherOverride_ = true;
    manualPreset_ = preset;
}

void WeatherSimulation::returnToAutomaticWeather() {
    manualWeatherOverride_ = false;
    manualAuroraOverride_ = false;
}

void WeatherSimulation::setDate(int year, int month, int day) {
    if (year < 1 || year > 9999 || month < 1 || month > 12) return;
    if (day < 1 || day > WeatherSimulationConfig::daysInMonth(year, month)) return;
    const bool yearChanged = year != year_;
    year_ = year; month_ = month; day_ = day;
    if (yearChanged) invalidateProfile();
}

void WeatherSimulation::setTime(double hour, double minute, double second) {
    if (!std::isfinite(hour) || !std::isfinite(minute) ||
        !std::isfinite(second)) return;
    double total = std::fmod(hour * 3600.0 + minute * 60.0 + second,
                             kSecondsPerDay);
    if (total < 0.0) total += kSecondsPerDay;
    hour_ = total / 3600.0;
}

void WeatherSimulation::restoreClockState(int year, int month, int day,
                                           double hour,
                                           double elapsedSimulatedSeconds) {
    if (year < 1 || year > 9999 || month < 1 || month > 12) return;
    const int maxDay = WeatherSimulationConfig::daysInMonth(year, month);
    if (day < 1 || day > maxDay) return;
    const bool yearChanged = year != year_;
    year_ = year; month_ = month; day_ = day;
    double total = std::fmod(hour * 3600.0, kSecondsPerDay);
    if (total < 0.0) total += kSecondsPerDay;
    hour_ = total / 3600.0;
    elapsedSimulatedSeconds_ = std::isfinite(elapsedSimulatedSeconds)
                                   ? std::max(0.0, elapsedSimulatedSeconds)
                                   : 0.0;
    if (yearChanged) invalidateProfile();
}

void WeatherSimulation::ensureSchedule(const WeatherDocument& profile) const {
    if (!cacheValid_ || cachedProfile_ != &profile ||
        cachedYear_ != year_ || cachedSeed_ != config_.seed) {
        rebuildSchedule(profile);
    }
}

void WeatherSimulation::rebuildSchedule(const WeatherDocument& profile) const {
    episodes_.clear();
    specialEpisodes_.clear();
    auroraEpisodes_.clear();
    const int year = year_;
    const double step = std::max<double>(profile.simulation.fixedStepSeconds, 1.0);
    const double yearStart =
        static_cast<double>(daysFromCivil(year, 1, 1)) * kSecondsPerDay;
    const double nextYearStart =
        static_cast<double>(daysFromCivil(year + 1, 1, 1)) * kSecondsPerDay;
    const uint64_t seed = config_.seed;
    const uint64_t yearMix = static_cast<uint64_t>(year) * 0x9e3779b97f4a7c15ull;

    {
        SplitMix64 rng(seed ^ yearMix ^ 0x1a2b3c4d5e6f7081ull);
        double t = yearStart;
        int lastPreset = -1;
        while (t < nextYearStart) {
            int y, m, d; double h;
            civilFromAbsolute(t, y, m, d, h);
            const WeatherSeasonalPhase* phase = profile.findPhase(m, d);
            const WeatherDistribution& dist =
                phase ? profile.distributionFor(*phase) : profile.weatherDistribution;
            int preset;
            if (lastPreset >= 0 && rng.unit() > dist.changeProbability) {
                preset = lastPreset;
            } else {
                preset = rng.pickWeighted(dist.presetProbabilities);
            }
            float lo = 0.15f, hi = 0.65f;
            const weather::Preset p = static_cast<weather::Preset>(preset);
            if (p == weather::Preset::Rain || p == weather::Preset::Storm) {
                lo = dist.minRainIntensity; hi = dist.maxRainIntensity;
            } else if (p == weather::Preset::Snow) {
                lo = dist.minSnowIntensity; hi = dist.maxSnowIntensity;
            }
            const float intensity = static_cast<float>(rng.range(lo, hi));
            const double durationMinutes = rng.range(
                std::max(1.0f, dist.minDurationMinutes),
                std::max(dist.minDurationMinutes, dist.maxDurationMinutes));
            double duration = quantizeStep(durationMinutes * 60.0, step, step);
            double end = std::min(t + duration, nextYearStart);
            if (end <= t) break;
            episodes_.push_back({t, end, preset, intensity});
            t = end;
            lastPreset = preset;
        }
    }

    {
        SplitMix64 rng(seed ^ yearMix ^ 0x55aa55aa12345678ull);
        double dayStart = yearStart;
        const int daysYear = WeatherSimulationConfig::daysInYear(year);
        for (int doy = 1; doy <= daysYear; ++doy, dayStart += kSecondsPerDay) {
            for (size_t i = 0; i < profile.weatherEvents.size(); ++i) {
                const WeatherEventDefinition& def = profile.weatherEvents[i];
                if (!def.enabled || def.probability <= 0.0f) continue;
                if (rng.unit() >= def.probability) continue;
                const double durMin = std::max(1.0, static_cast<double>(
                    def.minDurationHours * 60.0));
                const double durMax = std::max(durMin, static_cast<double>(
                    def.maxDurationHours * 60.0));
                const double duration = quantizeStep(rng.range(durMin, durMax) * 60.0,
                                                     step, step);
                const double available = std::max(0.0, kSecondsPerDay - duration);
                double start = dayStart + std::floor(rng.range(0.0, available) / step) * step;
                double end = std::min(start + duration, nextYearStart);
                if (end <= start) continue;
                specialEpisodes_.push_back({start, end, static_cast<int>(i),
                                            static_cast<float>(rng.range(0.65, 1.0))});
            }
        }
        std::sort(specialEpisodes_.begin(), specialEpisodes_.end(),
                  [](const SpecialEpisode& a, const SpecialEpisode& b) {
                      return a.start < b.start;
                  });
    }

    if (profile.aurora.enabled && profile.aurora.propensity > 0.0f &&
        profile.aurora.activity.eventProbability > 0.0f) {
        SplitMix64 rng(seed ^ yearMix ^ 0xa0a0a0a0f0f0f0f0ull);
        double dayStart = yearStart;
        const int daysYear = WeatherSimulationConfig::daysInYear(year);
        const double chance =
            std::clamp(static_cast<double>(profile.aurora.activity.eventProbability) *
                           static_cast<double>(profile.aurora.propensity),
                       0.0, 1.0);
        for (int doy = 1; doy <= daysYear; ++doy, dayStart += kSecondsPerDay) {
            if (rng.unit() >= chance) continue;
            const double minDur = std::max(60.0, static_cast<double>(
                profile.aurora.activity.minDurationMinutes * 60.0));
            const double maxDur = std::max(minDur, static_cast<double>(
                profile.aurora.activity.maxDurationMinutes * 60.0));
            const double duration = quantizeStep(rng.range(minDur, maxDur), step, step);
            const double available = std::max(0.0, kSecondsPerDay - duration);
            const double start = dayStart + std::floor(rng.range(0.0, available) / step) * step;
            const double end = std::min(start + duration, nextYearStart);
            if (end <= start) continue;
            auroraEpisodes_.push_back({start, end,
                                       static_cast<float>(rng.range(0.55, 1.0))});
        }
        std::sort(auroraEpisodes_.begin(), auroraEpisodes_.end(),
                  [](const AuroraEpisode& a, const AuroraEpisode& b) {
                      return a.start < b.start;
                  });
    }

    cachedProfile_ = &profile;
    cachedYear_ = year;
    cachedSeed_ = seed;
    cacheValid_ = true;
}

void WeatherSimulation::advance(double realDeltaSeconds,
                                const WeatherDocument& profile) {
    ensureSchedule(profile);
    if (paused_ || !autoAdvance_) return;
    if (!std::isfinite(realDeltaSeconds) || realDeltaSeconds <= 0.0) return;
    const double deltaSim = realDeltaSeconds *
                            config_.simulatedSecondsPerRealSecond();
    if (deltaSim <= 0.0) return;
    elapsedSimulatedSeconds_ += deltaSim;
    double absolute = absoluteSimulatedSeconds() + deltaSim;
    const double dayPart = std::floor(absolute / kSecondsPerDay);
    const double secondOfDay = absolute - dayPart * kSecondsPerDay;
    int newYear = year_, newMonth = month_, newDay = day_;
    civilFromDays(static_cast<int64_t>(dayPart), newYear, newMonth, newDay);
    if (newYear != year_) {
        year_ = newYear; month_ = newMonth; day_ = newDay;
        hour_ = secondOfDay / 3600.0;
        invalidateProfile();
    } else {
        year_ = newYear; month_ = newMonth; day_ = newDay;
        hour_ = secondOfDay / 3600.0;
    }
    if (hour_ >= 24.0) hour_ = std::fmod(hour_, 24.0);
}

WeatherClimateSnapshot WeatherSimulation::evaluate(
    const WeatherDocument& profile) const {
    ensureSchedule(profile);
    WeatherClimateSnapshot snap;
    snap.year = year_;
    snap.month = month_;
    snap.day = day_;
    snap.hour = hour_;
    snap.dayOfYear = SolarCalculator::dayOfYear(year_, month_, day_, hour_);
    const double absolute = absoluteSimulatedSeconds();
    const double step = std::max<double>(profile.simulation.fixedStepSeconds, 1.0);

    // ── Monthly climatology ─────────────────────────────────────────────
    const MonthlyInterp monthly = monthlyInterpolate(profile, month_, day_, hour_);
    const DailyInterp daily = dailyInterpolate(profile, hour_);

    // ── Current seasonal phase + smooth boundary palette blend ──────────
    const int doy = dayOfYearInt(year_, month_, day_);
    const int daysYear = WeatherSimulationConfig::daysInYear(year_);
    size_t phaseIndex = 0;
    for (size_t i = 0; i < profile.seasonalPhases.size(); ++i) {
        if (profile.seasonalPhases[i].containsDate(month_, day_)) {
            phaseIndex = i; break;
        }
    }
    const WeatherSeasonalPhase& phase = profile.seasonalPhases[phaseIndex];
    const WeatherSeasonalPhase& nextPhase =
        profile.seasonalPhases[(phaseIndex + 1) % profile.seasonalPhases.size()];
    float phaseBlend = 0.0f;
    if (profile.seasonalPhases.size() > 1 && phase.phaseTransitionDays > 0.0f) {
        int nextStart = phaseStartDoy(year_, nextPhase);
        if (nextStart <= doy) nextStart += daysYear;
        const int daysToNext = nextStart - doy;
        const double window = std::max(0.0, static_cast<double>(phase.phaseTransitionDays));
        if (daysToNext <= window) {
            phaseBlend = static_cast<float>(smoothstep(
                0.0, 1.0, 1.0 - static_cast<double>(daysToNext) / window));
        }
    }
    const WeatherSeasonalPhase& blendPhase =
        phaseBlend > 0.0f ? nextPhase : phase;
    const float phaseT = phaseBlend;
    const float tempOffset = mixf(phase.temperatureOffsetC,
                                  blendPhase.temperatureOffsetC, phaseT);
    const float precipMult = mixf(phase.precipitationMultiplier,
                                  blendPhase.precipitationMultiplier, phaseT);
    const float humidityOffset = mixf(phase.humidityOffset,
                                      blendPhase.humidityOffset, phaseT);
    const float cloudOffset = mixf(phase.cloudOffset, blendPhase.cloudOffset, phaseT);
    const float windScale = mixf(phase.windScale, blendPhase.windScale, phaseT);
    const float eventScale = mixf(phase.eventProbabilityScale,
                                  blendPhase.eventProbabilityScale, phaseT);

    weather::State basePalette = weather::builtInSeasonState(weather::Season::Summer);
    if (const weather::State* a = profile.findPalette(phase.paletteName))
        basePalette = *a;
    if (phaseT > 0.0f) {
        if (const weather::State* b = profile.findPalette(nextPhase.paletteName))
            basePalette = weather::lerpState(basePalette, *b, phaseT);
    }
    weather::State state = basePalette;

    snap.phaseName = phaseT >= 0.5f && !nextPhase.name.empty() ? nextPhase.name
                                                               : phase.name;
    snap.phaseType = weatherSeasonPhaseTypeName(
        phaseT >= 0.5f ? nextPhase.type : phase.type);

    // ── Deterministic weather episode lookup ────────────────────────────
    weather::Preset preset = weather::Preset::PartlyCloudy;
    float episodeIntensity = 0.5f;
    double weatherRemaining = 0.0;
    if (manualWeatherOverride_) {
        preset = manualPreset_;
        episodeIntensity = 1.0f;
    } else {
        auto it = std::upper_bound(
            episodes_.begin(), episodes_.end(), absolute,
            [](double value, const WeatherEpisode& ep) { return value < ep.start; });
        if (it != episodes_.begin()) {
            --it;
            if (absolute >= it->start && absolute < it->end) {
                preset = static_cast<weather::Preset>(
                    std::clamp(it->preset, 0, weather::kPresetCount - 1));
                episodeIntensity = it->intensity;
                weatherRemaining = it->end - absolute;
            }
        }
    }
    snap.preset = preset;
    snap.weatherRemainingSeconds = weatherRemaining;

    // ── Special weather events ──────────────────────────────────────────
    float eventTemperature = 0.0f;
    float eventHumidity = 0.0f;
    float eventWindScale = 1.0f;
    float eventPrecipScale = 1.0f;
    float eventCloudOffset = 0.0f;
    float eventDust = 0.0f;
    float eventSnowScale = 1.0f;
    bool eventLightning = false;
    float eventIntensity = 0.0f;
    double eventRemaining = 0.0;
    for (const SpecialEpisode& sp : specialEpisodes_) {
        if (sp.start > absolute) break;
        if (absolute < sp.start || absolute >= sp.end) continue;
        if (sp.definitionIndex < 0 ||
            sp.definitionIndex >= static_cast<int>(profile.weatherEvents.size()))
            continue;
        const WeatherEventDefinition& def =
            profile.weatherEvents[static_cast<size_t>(sp.definitionIndex)];
        const double duration = std::max(sp.end - sp.start, 1.0);
        const double progress = (absolute - sp.start) / duration;
        const double edge = std::min(progress, 1.0 - progress);
        const float fade = static_cast<float>(
            smoothstep(0.0, 0.15, edge));
        const float weight = fade * sp.intensity *
            std::clamp(eventScale, 0.0f, 1.0f);
        eventTemperature += def.temperatureOffsetC * weight;
        eventHumidity += def.humidityOffset * weight;
        eventWindScale *= mixf(1.0f, def.windScale, weight);
        eventPrecipScale *= mixf(1.0f, def.precipitationScale, weight);
        eventCloudOffset += def.cloudOffset * weight;
        eventDust = std::max(eventDust, def.dustAmount * weight);
        eventSnowScale *= mixf(1.0f, def.snowScale, weight);
        eventLightning = eventLightning || (def.lightning && weight > 0.2f);
        if (weight > eventIntensity) {
            eventIntensity = weight;
            snap.activeWeatherEvent = weatherEventTypeName(def.type);
            eventRemaining = sp.end - absolute;
        }
    }
    snap.weatherEventIntensity = eventIntensity;
    snap.eventRemainingSeconds = eventRemaining;
    (void)eventLightning;

    // ── Temperature / humidity / wind / cloud / precipitation ───────────
    const float temperature = monthly.avgTemp + daily.temperatureOffset +
        tempOffset + presetTemperatureDelta(preset) + eventTemperature;
    const float humidity = std::clamp(
        monthly.humidity + daily.humidityOffset + humidityOffset +
            presetHumidityDelta(preset) + eventHumidity, 0.0f, 1.0f);
    const float windSpeed = std::max(
        0.0f, monthly.windSpeed * windScale * daily.windScale *
                  presetWindScale(preset) * eventWindScale);
    const float cloudCoverage = std::clamp(
        monthly.cloud + daily.cloudOffset + cloudOffset +
            presetCloudDelta(preset) + eventCloudOffset, 0.0f, 1.0f);
    const float visibility = std::max(
        0.05f, monthly.visibility * presetVisibilityScale(preset) *
                   (eventDust > 0.4f ? 0.35f : 1.0f) /
                   std::max(1.0f, eventDust + 1.0f));

    const bool raining = preset == weather::Preset::Rain ||
                         preset == weather::Preset::Storm ||
                         eventPrecipScale > 1.2f;
    const bool snowing = preset == weather::Preset::Snow || temperature <= 0.0f;
    float precipitationIntensity = 0.0f;
    if (raining || snowing) {
        precipitationIntensity = episodeIntensity * precipMult *
                                 daily.precipitationScale * eventPrecipScale;
        if (preset == weather::Preset::Storm)
            precipitationIntensity *= 1.35f;
        else if (preset == weather::Preset::Rain)
            precipitationIntensity *= 1.0f;
        else if (preset == weather::Preset::Snow)
            precipitationIntensity *= 0.85f * eventSnowScale;
    }
    if (preset == weather::Preset::Clear || preset == weather::Preset::PartlyCloudy ||
        preset == weather::Preset::Overcast || preset == weather::Preset::Fog) {
        // Extended events such as monsoon rainfall may still produce rain.
        if (eventPrecipScale > 1.25f && eventIntensity > 0.05f) {
            precipitationIntensity = eventIntensity * precipMult *
                                     daily.precipitationScale *
                                     (eventPrecipScale - 1.0f);
        }
    }
    precipitationIntensity = std::max(0.0f, precipitationIntensity);
    const float rainIntensity =
        (snowing || (!raining && eventIntensity <= 0.05f))
            ? 0.0f
            : precipitationIntensity;
    const float snowIntensity = snowing ? precipitationIntensity : 0.0f;
    const float precipRate = monthly.precip /
        std::max(1.0f, monthly.rainyDays * 24.0f) *
        (raining || snowing ? std::max(0.25f, precipitationIntensity) : 0.0f);

    snap.temperatureC = temperature;
    snap.minTemperatureC = monthly.minTemp + tempOffset + eventTemperature * 0.5f;
    snap.maxTemperatureC = monthly.maxTemp + tempOffset + eventTemperature * 0.5f;
    snap.relativeHumidity = humidity;
    snap.windSpeedMps = windSpeed;
    const float gustFactor = 1.0f + 0.14f * profile.weatherDistribution.windGustStrength +
                             0.25f * static_cast<float>(std::sin(
                                 absolute * 0.0007 + static_cast<double>(config_.seed % 997)));
    snap.windGustMps = windSpeed * std::max(1.0f, gustFactor);
    snap.windDirectionDeg = normalizeDeg(monthly.windDir);
    snap.cloudCoverage = cloudCoverage;
    snap.visibilityKm = visibility;
    snap.precipitationIntensity = precipitationIntensity;
    snap.precipitationMmPerHour = precipRate;
    snap.rainIntensity = rainIntensity;
    snap.snowIntensity = snowIntensity;
    snap.lightningActive = eventLightning;
    snap.lightningFlash = 0.0f;
    if (eventLightning && eventIntensity > 0.15f) {
        constexpr double slotSeconds = 1.75;
        const double slot = std::floor(absolute / slotSeconds);
        SplitMix64 boltRng(config_.seed ^
                           static_cast<uint64_t>(slot) * 0x9e3779b97f4a7c15ull ^
                           0x51a7b017ull);
        const double roll = boltRng.unit();
        if (roll > 0.58) {
            const double boltPhase = absolute / slotSeconds - slot;
            const float pulse = static_cast<float>(
                std::exp(-boltPhase * 7.0) * (0.55 + 0.45 * roll));
            snap.lightningFlash = std::clamp(pulse * eventIntensity, 0.0f, 1.0f);
        }
    }

    // ── Astronomy ───────────────────────────────────────────────────────
    const SolarPosition solar = SolarCalculator::compute(year_, month_, day_,
                                                         hour_, profile.astronomy);
    snap.solar = solar;
    state.sunAzimuthDeg = solar.polarDay || solar.polarNight
                              ? solar.sunAzimuthDeg
                              : solar.sunAzimuthDeg;
    state.sunElevationDeg = solar.sunElevationDeg;
    const double dayFactor = smoothstep(-6.0, 5.0, solar.sunElevationDeg);
    state.sunIntensity = std::max(0.0f, basePalette.sunIntensity *
                                             static_cast<float>(dayFactor));
    const double horizonGlow = std::exp(
        -std::pow(solar.sunElevationDeg / 10.0, 2.0));
    state.skyWarmth = std::clamp(
        basePalette.skyWarmth + static_cast<float>(0.22 * horizonGlow), 0.0f, 1.0f);

    // Simulated lunar orbit/phase: deterministic, independent of wall clock.
    const double daysSinceJ2000 =
        static_cast<double>(daysFromCivil(year_, month_, day_) -
                            daysFromCivil(2000, 1, 1)) +
        hour_ / 24.0;
    const double moonPhaseRad =
        std::fmod(daysSinceJ2000 / kSynodicMonthDays, 1.0) * 2.0 * kPi;
    const double moonPhaseDeg = std::fmod(daysSinceJ2000 / kSynodicMonthDays * 360.0,
                                          360.0);
    const double moonLat = profile.astronomy.effectiveLatitudeDeg() * kPi / 180.0;
    const double moonDec = (-23.44 * std::cos(moonPhaseRad + 0.4)) * kPi / 180.0;
    const double solarHourAngle = (hour_ - 12.0) * 15.0;
    const double moonHourAngleDeg = solarHourAngle + moonPhaseDeg;
    const double moonH = moonHourAngleDeg * kPi / 180.0;
    const double moonSinEl = std::clamp(
        std::sin(moonLat) * std::sin(moonDec) +
            std::cos(moonLat) * std::cos(moonDec) * std::cos(moonH), -1.0, 1.0);
    const double moonEl = std::asin(moonSinEl) * kDeg;
    const double moonAz = std::fmod(
        std::atan2(-std::cos(moonDec) * std::sin(moonH),
                   std::sin(moonDec) - std::sin(moonLat) * moonSinEl) *
                kDeg + 360.0 + 180.0, 360.0);
    snap.moonAzimuthDeg = moonAz;
    snap.moonElevationDeg = moonEl;
    snap.moonPhaseDeg = moonPhaseDeg;
    snap.moonIllumination = 0.5 * (1.0 - std::cos(moonPhaseRad));
    state.moon.azimuthDeg = static_cast<float>(moonAz);
    state.moon.elevationDeg = static_cast<float>(moonEl);
    state.moon.orbitPhaseDeg = static_cast<float>(moonPhaseDeg);
    state.moon.autoOrbit = false;

    // ── Climate-aware aurora ────────────────────────────────────────────
    const WeatherAuroraConfig& ac = profile.aurora;
    const float geomagAbs = std::abs(ac.geomagneticLatitudeDeg);
    const float geomagFactor = std::clamp((geomagAbs - 30.0f) / 45.0f, 0.0f, 1.0f);
    const float suitability = std::clamp(
        ac.propensity * (0.35f + 0.65f * geomagFactor), 0.0f, 1.0f);
    SplitMix64 actRng(config_.seed ^ (static_cast<uint64_t>(year_) * 0x9e3779b97f4a7c15ull) ^
                      0x0a0b0c0d0e0f1011ull ^
                      static_cast<uint64_t>(dayOfYearInt(year_, month_, day_)));
    const float dailyAct = static_cast<float>(actRng.unit());
    float geomagActivity = std::clamp(
        ac.activity.baseLevel +
            (ac.activity.maximumLevel - ac.activity.baseLevel) *
                (0.35f + 0.45f * dailyAct),
        0.0f, 1.0f);
    bool auroraEpisodeActive = false;
    float auroraEpisodeLevel = 0.0f;
    for (const AuroraEpisode& ep : auroraEpisodes_) {
        if (ep.start > absolute) break;
        if (absolute < ep.start || absolute >= ep.end) continue;
        const double duration = std::max(ep.end - ep.start, 1.0);
        const double progress = (absolute - ep.start) / duration;
        const double edge = std::min(progress, 1.0 - progress);
        const float fade = static_cast<float>(smoothstep(0.0, 0.15, edge));
        auroraEpisodeActive = true;
        auroraEpisodeLevel = ep.level * fade;
        break;
    }
    if (auroraEpisodeActive) {
        geomagActivity = std::clamp(
            geomagActivity +
                (ac.activity.maximumLevel - geomagActivity) * auroraEpisodeLevel,
            0.0f, 1.0f);
    }
    const double nightGate = 1.0 - smoothstep(
        static_cast<double>(ac.minimumSunElevationDeg) - 1.0,
        static_cast<double>(ac.minimumSunElevationDeg) + 4.0,
        solar.sunElevationDeg);
    const float cloudAtten = ac.visibility.cloudAttenuation
                                 ? 1.0f - cloudCoverage * 0.92f
                                 : 1.0f;
    const float atmoAtten = ac.visibility.atmosphericAttenuation
                                ? std::clamp(visibility / 20.0f, 0.08f, 1.0f)
                                : 1.0f;
    const float darkGate = static_cast<float>(std::clamp(
        (solar.darkness01 - static_cast<double>(ac.visibility.minimumDarkness)) /
            std::max(1.0e-3, 1.0 - static_cast<double>(ac.visibility.minimumDarkness)),
        0.0, 1.0));
    const float auroraVisibility = ac.enabled
        ? std::clamp(suitability * geomagActivity * static_cast<float>(nightGate) *
                         cloudAtten * atmoAtten * darkGate,
                     0.0f, 1.0f)
        : 0.0f;
    const bool auroraEventActive = ac.enabled && auroraEpisodeActive &&
                                   auroraVisibility > 0.02f;
    const float auroraIntensity = auroraVisibility * ac.appearance.intensity;
    snap.auroraEventActive = auroraEventActive;
    snap.auroraSuitability = suitability;
    snap.auroraGeomagneticActivity = geomagActivity;
    snap.auroraEventIntensity = auroraEpisodeActive ? auroraEpisodeLevel : 0.0f;
    snap.auroraVisibility = auroraVisibility;
    snap.auroraIntensity = auroraIntensity;
    snap.auroraProbability = ac.enabled ? std::clamp(
        ac.activity.eventProbability * suitability, 0.0f, 1.0f) : 0.0f;
    snap.auroraType = ac.appearance.type;

    // ── Apply existing weather preset modulation and climate overrides ──
    weather::applyPreset(preset, state, 0.0f);
    state.skyWarmth = std::clamp(
        basePalette.skyWarmth + static_cast<float>(0.22 * horizonGlow), 0.0f, 1.0f);
    state.sunAzimuthDeg = solar.sunAzimuthDeg;
    state.sunElevationDeg = solar.sunElevationDeg;
    state.sunIntensity = std::max(0.0f, basePalette.sunIntensity *
                                             static_cast<float>(dayFactor));

    // Cloud tiers preserve palette tier ratios while following monthly/preset
    // cloud coverage.
    const float paletteCoverage = std::max(
        {0.15f, basePalette.lowCoverage, basePalette.midCoverage,
         basePalette.highCoverage});
    const float cloudScale = cloudCoverage / paletteCoverage;
    state.lowCoverage = std::clamp(basePalette.lowCoverage * cloudScale, 0.0f, 1.0f);
    state.midCoverage = std::clamp(basePalette.midCoverage * cloudScale, 0.0f, 1.0f);
    state.highCoverage = std::clamp(basePalette.highCoverage * cloudScale, 0.0f, 1.0f);

    // Visibility drives fog density relative to the palette baseline.
    const float fogFactor = std::clamp(18.0f / std::max(visibility, 0.05f),
                                       0.15f, 12.0f);
    state.fogDensity = std::max(0.0f, basePalette.fogDensity * fogFactor);
    state.fogDistanceDensity =
        std::max(0.0f, basePalette.fogDistanceDensity * fogFactor);
    state.fogColor = basePalette.fogColor;

    state.windAmplitude = std::clamp(windSpeed * 2.5f, 0.0f, 80.0f);
    state.windSpeed = std::clamp(basePalette.windSpeed *
                                     (0.65f + 0.25f * profile.weatherDistribution.windGustStrength),
                                 0.05f, 4.0f);

    state.snow.enabled = basePalette.snow.enabled || snowIntensity > 0.01f ||
                         monthly.snowProb > 0.05f || preset == weather::Preset::Snow;
    state.snow.temperatureC = temperature;
    if (state.snow.enabled) {
        const float snowBase = std::max(basePalette.snow.amount,
                                        snowIntensity > 0.01f ? 0.75f : 0.0f);
        state.snow.amount = std::max(
            0.0f, snowBase * std::max(monthly.snowProb, preset == weather::Preset::Snow ? 0.8f : 0.35f) *
                      eventSnowScale);
    } else {
        state.snow.amount = 0.0f;
    }
    state.snow.freezeTempC = std::min(state.snow.freezeTempC,
                                      state.snow.meltTempC - 0.01f);

    if (eventDust > 0.0f) {
        state.dust.enabled = true;
        state.dust.density = std::max(basePalette.dust.density, eventDust);
        state.dust.coverage = std::max(basePalette.dust.coverage, eventDust * 0.7f);
        state.dust.height = std::max(basePalette.dust.height, 60.0f + eventDust * 120.0f);
    }

    if (profile.aurora.enabled) {
        state.aurora.enabled = auroraEventActive && auroraVisibility > 0.02f &&
                               auroraIntensity > 0.01f;
        state.aurora.type = ac.appearance.type;
        state.aurora.intensity = auroraIntensity;
        state.aurora.speed = ac.appearance.speed;
        state.aurora.coverage = ac.appearance.coverage;
        state.aurora.height = ac.appearance.height;
        state.aurora.twist = ac.appearance.twist;
        state.aurora.iterations = std::clamp(ac.appearance.iterations, 8, 48);
        state.aurora.glow = ac.appearance.glow;
        state.aurora.colorLow = ac.appearance.colorLow;
        state.aurora.colorHigh = ac.appearance.colorHigh;
    } else {
        state.aurora.enabled = false;
    }

    // Template state uses palette sun colour; preserve explicit profile palette.
    state.sunColor = basePalette.sunColor;
    state.cloudTint = basePalette.cloudTint;
    state.night = basePalette.night;
    state.stars = basePalette.stars;
    state.moon.enabled = basePalette.moon.enabled;
    state.moon.distanceKm = basePalette.moon.distanceKm;
    state.moon.distanceVariationKm = basePalette.moon.distanceVariationKm;
    state.moon.orbitInclinationDeg = basePalette.moon.orbitInclinationDeg;
    state.moon.orbitSpeed = basePalette.moon.orbitSpeed;
    state.moon.brightness = basePalette.moon.brightness;
    state.moon.earthshine = basePalette.moon.earthshine;
    state.moon.tint = basePalette.moon.tint;
    state.moon.illusionEnabled = basePalette.moon.illusionEnabled;
    state.moon.illusionMaxMagnification = basePalette.moon.illusionMaxMagnification;
    state.moon.illusionHorizonInfluence = basePalette.moon.illusionHorizonInfluence;
    state.moon.illusionCurve = basePalette.moon.illusionCurve;
    state.moon.atmosphericRefraction = basePalette.moon.atmosphericRefraction;
    state.moon.atmosphericCompression = basePalette.moon.atmosphericCompression;
    state.moon.haloEnabled = basePalette.moon.haloEnabled;
    state.moon.haloIntensity = basePalette.moon.haloIntensity;
    state.moon.haloRadiusDeg = basePalette.moon.haloRadiusDeg;
    state.moon.moonlightEnabled = basePalette.moon.moonlightEnabled;
    state.moon.moonlightIntensity = basePalette.moon.moonlightIntensity;
    state.moon.moonlightColor = basePalette.moon.moonlightColor;
    state.moon.moonlightPhaseIntensity = basePalette.moon.moonlightPhaseIntensity;
    state.moon.moonlightAtmosphericAttenuation =
        basePalette.moon.moonlightAtmosphericAttenuation;
    state.moon.moonlightShadows = basePalette.moon.moonlightShadows;
    state.moon.moonlightShadowSoftness = basePalette.moon.moonlightShadowSoftness;
    state.waterTint = basePalette.waterTint;
    state.causticTint = basePalette.causticTint;
    state.waterReflectionScale = basePalette.waterReflectionScale;
    state.foliageTint = basePalette.foliageTint;
    state.foliageTintStrength = std::clamp(
        basePalette.foliageTintStrength +
            (temperature < 5.0f ? 0.15f : 0.0f),
        0.0f, 1.0f);
    state.dust.color = basePalette.dust.color;
    // Keep step variable referenced for fixed-step determinism documentation.
    (void)step;
    snap.state = state;
    return snap;
}
