// CPU contract test for deterministic climate simulation, seasonal/daily
// cycles, astronomy/daylight, climate-aware auroras, adjustable day duration,
// weather events, scene isolation, portable integration and binary migration.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>
#include <string>
#include <vector>

#include "src/world/lighting/LightCollection.hpp"
#include "src/world/scenes/SceneEnvironment.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/world/weather/SolarCalculator.hpp"
#include "src/world/weather/WeatherSeason.hpp"
#include "src/world/weather/WeatherSimulation.hpp"
#include "src/world/weather/WeatherSystem.hpp"
#include "src/world/weather/detail/WeatherSerialize.hpp"
#include "src/world/weather/document/WeatherDocumentLibrary.hpp"
#include "src/world/weather/document/WeatherStateJson.hpp"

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

bool near(double a, double b, double eps = 1.0e-3) {
    return std::fabs(a - b) <= eps;
}

double shortestAngleDiff(double a, double b) {
    double d = std::fmod(b - a, 360.0);
    if (d > 180.0) d -= 360.0;
    if (d < -180.0) d += 360.0;
    return std::fabs(d);
}

struct WeatherTargetsFixture {
    lighting::LightCollection lights;
    SkySettings sky;
    CloudSettings clouds;
    AtmosphereSettings atmosphere;
    std::vector<WaterSettings> water{1};
    weather::WindSettings wind;

    WeatherTargetsFixture() {
        lights.addDirectional("Sun", glm::vec3(0.0f, -1.0f, 0.0f),
                              glm::vec3(1.0f), 1.0f);
    }
    weather::WeatherSystem::Targets targets() {
        weather::WeatherSystem::Targets t;
        t.lights = &lights;
        t.sky = &sky;
        t.clouds = &clouds;
        t.atmosphere = &atmosphere;
        t.water = &water;
        t.wind = &wind;
        return t;
    }
};

void writeLegacyWeatherV5(std::ostream& out) {
    using namespace weather::detail;
    constexpr uint32_t version = 5;
    writeValue(out, version);
    writeValue(out, static_cast<uint8_t>(1));
    writeValue(out, static_cast<int32_t>(weather::Season::Winter));
    writeValue(out, static_cast<int32_t>(weather::Preset::Storm));
    writeValue(out, static_cast<int32_t>(weather::TimeOfDay::Night));
    writeValue(out, 3.0f);
    writeValue(out, 1.5f);
    std::array<weather::State, weather::kSeasonCount> seasons{};
    for (int i = 0; i < weather::kSeasonCount; ++i)
        seasons[static_cast<size_t>(i)] = weather::builtInSeasonState(
            static_cast<weather::Season>(i));
    writeBlock(out, seasons);
    weather::SnowSettings snow;
    snow.enabled = true;
    snow.amount = 0.42f;
    snow.color = glm::vec3(0.91f, 0.92f, 0.95f);
    writeBlock(out, snow);
    weather::DustSettings dust;
    dust.enabled = true;
    dust.density = 0.77f;
    dust.coverage = 0.33f;
    dust.octaves = 5;
    writeBlock(out, dust);
    writeValue(out, glm::vec3(0.25f, 0.48f, 0.14f));
    writeValue(out, 0.4f);
}

void writeLegacyEnvironmentV8(std::ostream& out) {
    using namespace weather::detail;
    constexpr uint32_t version = 8;
    writeValue(out, version);
    writeValue(out, static_cast<uint8_t>(1));
    SkySettings sky;
    sky.horizonColor = glm::vec3(0.71f, 0.42f, 0.23f);
    sky.aurora.enabled = true;
    sky.aurora.type = AuroraType::PlasmaVortex;
    CloudSettings clouds;
    clouds.lowCoverage = 0.63f;
    AtmosphereSettings atmosphere;
    atmosphere.density = 0.00031f;
    writeBlock(out, sky);
    writeBlock(out, clouds);
    writeBlock(out, atmosphere);
    writeValue(out, static_cast<uint32_t>(1));
    WaterSettings water;
    water.waterColor = glm::vec3(0.03f, 0.31f, 0.12f);
    writeBlock(out, water);
    weather::WindSettings wind;
    wind.fbmAmplitude = 13.5f;
    wind.enabled = false;
    writeBlock(out, wind);
    writeLegacyWeatherV5(out);
}

void testDayDurationAndClock() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* sahara = library.findById("saharan-desert");
    check(med && sahara, "profiles for clock tests");
    if (!med || !sahara) return;

    WeatherSimulationConfig defaults;
    check(near(defaults.dayDurationMinutes, 24.0f, 1.0e-6),
          "default day duration is exactly 24 minutes");
    check(near(defaults.simulationSpeed, 1.0f, 1.0e-6),
          "default simulation speed is 1");

    WeatherSimulation sim;
    sim.setDayDurationMinutes(24.0f);
    sim.setSimulationSpeed(1.0f);
    sim.reset(*med);
    check(near(sim.dayDurationMinutes(), 24.0f), "reset keeps 24 minute default");
    sim.advance(24.0 * 60.0, *med); // 24 real minutes = 24 simulated hours
    check(near(sim.simulatedSeconds(), 86400.0, 1.0e-3),
          "24-minute day advances exactly 24 simulated hours in 24 real minutes");
    check(sim.day() == 22 && near(sim.hour(), 12.0, 1.0e-3),
          "complete simulated day rolls date over by one day");
    check(sim.month() == 6 && sim.year() == 2026, "month/year preserved across day");

    sim.reset(*med);
    sim.setDayDurationMinutes(12.0f);
    sim.advance(60.0, *med);
    check(near(sim.simulatedSeconds(), 7200.0, 1.0e-3),
          "12-minute day advances two simulated hours per real minute");
    check(near(sim.hour(), 14.0, 1.0e-3), "12-minute day hour after one real minute");

    sim.reset(*med);
    sim.setDayDurationMinutes(48.0f);
    sim.advance(60.0, *med);
    check(near(sim.simulatedSeconds(), 1800.0, 1.0e-3),
          "48-minute day advances half a simulated hour per real minute");
    check(near(sim.hour(), 12.5, 1.0e-3), "48-minute day hour after one real minute");

    sim.reset(*med);
    sim.setDayDurationMinutes(24.0f);
    sim.setSimulationSpeed(2.0f);
    sim.advance(60.0, *med);
    check(near(sim.simulatedSeconds(), 7200.0, 1.0e-3),
          "simulation speed 2x doubles simulated progression");
    check(near(sim.dayDurationMinutes(), 24.0f) &&
              near(sim.simulationSpeed(), 2.0f),
          "simulation speed and day duration remain independent");

    // Changing duration/speed/profile never resets time/date/seed/weather.
    sim.reset(*med);
    sim.setSimulationSpeed(1.0f);
    sim.advance(125.0, *med);
    const int year = sim.year(), month = sim.month(), day = sim.day();
    const double hour = sim.hour();
    const double elapsed = sim.simulatedSeconds();
    sim.setManualPreset(weather::Preset::Storm);
    WeatherClimateSnapshot before = sim.evaluate(*med);
    sim.setDayDurationMinutes(18.0f);
    sim.setSimulationSpeed(3.5f);
    WeatherClimateSnapshot after = sim.evaluate(*med);
    check(sim.year() == year && sim.month() == month && sim.day() == day &&
              near(sim.hour(), hour, 1.0e-9) &&
              near(sim.simulatedSeconds(), elapsed, 1.0e-9),
          "changing day duration/speed does not reset date, time or elapsed clock");
    check(before.preset == after.preset &&
              near(before.temperatureC, after.temperatureC, 1.0e-4) &&
              near(before.cloudCoverage, after.cloudCoverage, 1.0e-4),
          "changing duration/speed does not reset current weather condition");
    check(near(sim.dayDurationMinutes(), 18.0f) &&
              near(sim.simulationSpeed(), 3.5f),
          "new day duration and speed stored independently");

    // Pause/resume and reset reproducibility.
    sim.reset(*med);
    sim.setDayDurationMinutes(24.0f);
    sim.setSimulationSpeed(1.0f);
    sim.advance(60.0, *med);
    const double pausedSeconds = sim.simulatedSeconds();
    const double pausedHour = sim.hour();
    sim.pause();
    sim.advance(600.0, *med);
    check(sim.paused() && near(sim.simulatedSeconds(), pausedSeconds, 1.0e-9) &&
              near(sim.hour(), pausedHour, 1.0e-9),
          "pause stops simulation progression");
    sim.resume();
    sim.advance(60.0, *med);
    check(!sim.paused() && near(sim.simulatedSeconds(), pausedSeconds + 3600.0, 1.0e-3),
          "resume continues simulation progression");
    WeatherClimateSnapshot first = sim.evaluate(*med);
    sim.reset(*med);
    sim.advance(120.0, *med);
    WeatherClimateSnapshot second = sim.evaluate(*med);
    check(first.preset == second.preset &&
              near(first.temperatureC, second.temperatureC, 1.0e-4) &&
              near(first.solar.sunElevationDeg, second.solar.sunElevationDeg, 1.0e-4) &&
              near(sim.simulatedSeconds(), 7200.0, 1.0e-3),
          "reset replays the same deterministic initial sequence");

    // Date/time selection, midnight/month/year/leap rollover.
    sim.reset(*med);
    sim.setDate(2028, 2, 28);
    sim.setTime(23.5);
    sim.advance(60.0, *med); // +1 simulated hour -> leap day 00:30
    check(sim.year() == 2028 && sim.month() == 2 && sim.day() == 29 &&
              near(sim.hour(), 0.5, 1.0e-3),
          "leap year February 28 rolls into February 29");
    sim.setDate(2026, 12, 31);
    sim.setTime(23.5);
    sim.advance(60.0, *med);
    check(sim.year() == 2027 && sim.month() == 1 && sim.day() == 1 &&
              near(sim.hour(), 0.5, 1.0e-3),
          "year boundary rolls into January 1");
    sim.setDate(2026, 6, 21);
    sim.setTime(23.9);
    sim.advance(6.0, *med); // +6 simulated minutes
    check(sim.day() == 22 && near(sim.hour(), 0.0, 0.02),
          "midnight rollover works");

    // Frame-rate / delta-time-slicing equivalence.
    WeatherSimulation a, b, c;
    for (WeatherSimulation* s : {&a, &b, &c}) {
        s->setDayDurationMinutes(24.0f);
        s->setSimulationSpeed(1.0f);
        s->setSeed(424242ull);
        s->reset(*med);
    }
    a.advance(600.0, *med);
    for (int i = 0; i < 600; ++i) b.advance(1.0, *med);
    for (int i = 0; i < 2400; ++i) c.advance(0.25, *med);
    WeatherClimateSnapshot sa = a.evaluate(*med);
    WeatherClimateSnapshot sb = b.evaluate(*med);
    WeatherClimateSnapshot sc = c.evaluate(*med);
    check(sa.preset == sb.preset && sa.preset == sc.preset,
          "delta-time slicing produces the same weather condition");
    check(sa.year == sb.year && sa.year == sc.year &&
              sa.month == sb.month && sa.day == sb.day &&
              near(sa.hour, sb.hour, 1.0e-4) && near(sa.hour, sc.hour, 1.0e-4),
          "delta-time slicing produces equivalent simulated date/time");
    check(near(sa.temperatureC, sb.temperatureC, 0.05) &&
              near(sa.temperatureC, sc.temperatureC, 0.05) &&
              near(sa.cloudCoverage, sb.cloudCoverage, 0.01) &&
              near(sa.precipitationIntensity, sc.precipitationIntensity, 0.02),
          "delta-time slicing produces equivalent meteorology");
    check(near(sa.solar.sunElevationDeg, sb.solar.sunElevationDeg, 0.05) &&
              near(sa.solar.sunElevationDeg, sc.solar.sunElevationDeg, 0.05),
          "delta-time slicing produces continuous equivalent sun position");

    // Same seed reproduces, different seeds can differ.
    auto sequence = [&](uint64_t seed) {
        WeatherSimulation s;
        s.setDayDurationMinutes(24.0f);
        s.setSimulationSpeed(1.0f);
        s.setSeed(seed);
        s.reset(*med);
        std::vector<int> presets;
        for (int i = 0; i < 48; ++i) {
            s.advance(60.0, *med); // one simulated hour each
            presets.push_back(static_cast<int>(s.evaluate(*med).preset));
        }
        return presets;
    };
    const std::vector<int> seq1 = sequence(12345);
    const std::vector<int> seq2 = sequence(12345);
    const std::vector<int> seq3 = sequence(987654);
    check(seq1 == seq2, "same seed reproduces the same weather sequence");
    check(seq1 != seq3, "different seeds can produce different weather sequences");

    // Climate selection at runtime keeps day duration/time/seed.
    sim.reset(*med);
    sim.setDayDurationMinutes(15.0f);
    sim.setSimulationSpeed(1.25f);
    sim.advance(90.0, *med);
    const int keptDay = sim.day();
    const double keptHour = sim.hour();
    const double keptDuration = sim.dayDurationMinutes();
    const uint64_t keptSeed = sim.seed();
    sim.setProfile(*sahara);
    check(near(sim.dayDurationMinutes(), keptDuration) &&
              sim.day() == keptDay && near(sim.hour(), keptHour, 1.0e-9) &&
              sim.seed() == keptSeed,
          "selecting another climate preserves day duration, date/time and seed");
    WeatherClimateSnapshot saharaSnap = sim.evaluate(*sahara);
    check(saharaSnap.temperatureC > sa.temperatureC - 5.0f,
          "selected sahara climate evaluates from the same clock");

    // Manual override and reset.
    sim.reset(*med);
    sim.setManualPreset(weather::Preset::Storm);
    WeatherClimateSnapshot storm = sim.evaluate(*med);
    check(sim.manualWeatherOverride() && storm.preset == weather::Preset::Storm &&
              storm.rainIntensity > 0.0f,
          "manual weather override selects Storm and produces rain");
    sim.returnToAutomaticWeather();
    check(!sim.manualWeatherOverride() && !sim.manualAuroraOverride(),
          "return to automatic clears manual overrides");
    sim.setSeed(777ull);
    check(sim.seed() == 777ull &&
              near(sim.dayDurationMinutes(), keptDuration),
          "changing seed does not reset day duration");
}

void testClimateCyclesAndEvents() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* indian = library.findById("indian-monsoon");
    const WeatherDocument* sahara = library.findById("saharan-desert");
    check(med && indian && sahara, "profiles for cycle tests");
    if (!med || !indian || !sahara) return;

    WeatherSimulation sim;
    sim.setDayDurationMinutes(24.0f);
    sim.setSimulationSpeed(1.0f);
    sim.reset(*med);
    sim.setDate(2026, 7, 15);
    sim.setTime(3.0);
    WeatherClimateSnapshot night = sim.evaluate(*med);
    sim.setTime(15.5);
    WeatherClimateSnapshot afternoon = sim.evaluate(*med);
    check(afternoon.temperatureC > night.temperatureC,
          "daily cycle temperature rises from night to afternoon peak");
    check(night.solar.sunElevationDeg < afternoon.solar.sunElevationDeg,
          "daily cycle sun rises after sunrise");

    // Daily continuity across midnight.
    sim.setDate(2026, 7, 15);
    sim.setTime(23.999);
    WeatherClimateSnapshot beforeMidnight = sim.evaluate(*med);
    sim.setDate(2026, 7, 16);
    sim.setTime(0.001);
    WeatherClimateSnapshot afterMidnight = sim.evaluate(*med);
    check(std::fabs(beforeMidnight.temperatureC - afterMidnight.temperatureC) < 0.2 &&
              std::fabs(beforeMidnight.cloudCoverage - afterMidnight.cloudCoverage) < 0.05,
          "daily meteorology interpolates continuously across midnight");

    // Monthly continuity across a month boundary.
    sim.setDate(2026, 5, 31);
    sim.setTime(23.9);
    WeatherClimateSnapshot lateMay = sim.evaluate(*med);
    sim.setDate(2026, 6, 1);
    sim.setTime(0.1);
    WeatherClimateSnapshot earlyJune = sim.evaluate(*med);
    check(std::fabs(lateMay.temperatureC - earlyJune.temperatureC) < 1.0 &&
              std::fabs(lateMay.relativeHumidity - earlyJune.relativeHumidity) < 0.05,
          "monthly climate interpolates smoothly across month boundary");

    // Annual cycle.
    sim.setDate(2026, 1, 15);
    sim.setTime(12.0);
    WeatherClimateSnapshot winter = sim.evaluate(*med);
    sim.setDate(2026, 7, 15);
    WeatherClimateSnapshot summer = sim.evaluate(*med);
    check(summer.temperatureC > winter.temperatureC + 8.0,
          "annual cycle produces warm Mediterranean summer and mild winter");
    check(summer.cloudCoverage < winter.cloudCoverage,
          "Mediterranean summer is clearer than winter");
    sim.reset(*indian);
    sim.setDate(2026, 1, 15);
    sim.setTime(12.0);
    WeatherClimateSnapshot indianWinter = sim.evaluate(*indian);
    sim.setDate(2026, 7, 15);
    WeatherClimateSnapshot indianMonsoon = sim.evaluate(*indian);
    check(indianMonsoon.relativeHumidity > indianWinter.relativeHumidity + 0.15 &&
              indianMonsoon.precipitationIntensity > indianWinter.precipitationIntensity,
          "Indian monsoon summer is humid and wet compared with dry winter");
    sim.reset(*sahara);
    sim.setDate(2026, 7, 15);
    sim.setTime(12.0);
    WeatherClimateSnapshot desert = sim.evaluate(*sahara);
    check(desert.relativeHumidity < 0.35 &&
              desert.cloudCoverage < 0.35 &&
              desert.state.dust.enabled,
          "Saharan desert is dry, clear and dusty");

    // Special weather event architecture: synthetic deterministic events.
    WeatherDocument plainProfile = *med;
    plainProfile.weatherEvents.clear();
    WeatherDocument eventProfile = *med;
    WeatherEventDefinition heat;
    heat.type = WeatherEventType::Heatwave;
    heat.enabled = true;
    heat.probability = 1.0f;
    heat.minDurationHours = 24.0f;
    heat.maxDurationHours = 24.0f;
    heat.temperatureOffsetC = 10.0f;
    eventProfile.weatherEvents = {heat};
    WeatherSimulation baseSim;
    baseSim.setDayDurationMinutes(24.0f);
    baseSim.reset(plainProfile);
    baseSim.setDate(2027, 7, 10);
    baseSim.setTime(14.0);
    WeatherClimateSnapshot noEvent = baseSim.evaluate(plainProfile);
    WeatherSimulation eventSim;
    eventSim.setDayDurationMinutes(24.0f);
    eventSim.reset(eventProfile);
    eventSim.setDate(2027, 7, 10);
    eventSim.setTime(14.0);
    WeatherClimateSnapshot withEvent = eventSim.evaluate(eventProfile);
    check(withEvent.activeWeatherEvent == "Heatwave" &&
              withEvent.weatherEventIntensity > 0.0f &&
              withEvent.temperatureC > noEvent.temperatureC + 5.0f,
          "deterministic Heatwave event raises temperature and reports active event");

    WeatherDocument stormProfile = *indian;
    WeatherEventDefinition storm;
    storm.type = WeatherEventType::Thunderstorm;
    storm.enabled = true;
    storm.probability = 1.0f;
    storm.minDurationHours = 24.0f;
    storm.maxDurationHours = 24.0f;
    storm.lightning = true;
    storm.precipitationScale = 2.0f;
    stormProfile.weatherEvents = {storm};
    WeatherSimulation stormSim;
    stormSim.setDayDurationMinutes(24.0f);
    stormSim.setSeed(99ull);
    stormSim.reset(stormProfile);
    stormSim.setDate(2027, 7, 10);
    stormSim.setTime(0.0);
    bool foundLightning = false;
    for (int i = 0; i < 6000; ++i) {
        stormSim.advance(0.1, stormProfile);
        WeatherClimateSnapshot snap = stormSim.evaluate(stormProfile);
        if (snap.lightningActive && snap.lightningFlash > 0.05f) {
            foundLightning = true;
            break;
        }
    }
    check(foundLightning, "Thunderstorm/Lightning event produces deterministic flash pulses");

    WeatherDocument dustProfile = *sahara;
    WeatherEventDefinition dustStorm;
    dustStorm.type = WeatherEventType::DustStorm;
    dustStorm.enabled = true;
    dustStorm.probability = 1.0f;
    dustStorm.minDurationHours = 24.0f;
    dustStorm.maxDurationHours = 24.0f;
    dustStorm.dustAmount = 1.4f;
    dustProfile.weatherEvents = {dustStorm};
    WeatherSimulation dustSim;
    dustSim.setDayDurationMinutes(24.0f);
    dustSim.reset(dustProfile);
    dustSim.setDate(2027, 5, 1);
    dustSim.setTime(12.0);
    WeatherClimateSnapshot dustSnap = dustSim.evaluate(dustProfile);
    check(dustSnap.activeWeatherEvent == "DustStorm" &&
              dustSnap.state.dust.enabled && dustSnap.state.dust.density > 0.4f,
          "DustStorm event enables dense atmospheric dust");
}

void testAstronomy() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* nordic = library.findById("nordic-subarctic");
    const WeatherDocument* congo = library.findById("congo-equatorial");
    const WeatherDocument* polar = library.findById("polar-tundra");
    check(med && nordic && congo && polar, "profiles for astronomy tests");
    if (!med || !nordic || !congo || !polar) return;

    WeatherSimulation sim;
    sim.setDayDurationMinutes(24.0f);
    sim.reset(*med);
    sim.setTime(12.0);
    sim.setDate(2026, 6, 21);
    WeatherClimateSnapshot june = sim.evaluate(*med);
    sim.setDate(2026, 12, 21);
    WeatherClimateSnapshot december = sim.evaluate(*med);
    check(june.solar.daylightHours > 14.0 &&
              december.solar.daylightHours < 10.0,
          "Mediterranean daylight varies strongly between summer and winter");
    check(june.solar.sunriseHour < december.solar.sunriseHour &&
              june.solar.sunsetHour > december.solar.sunsetHour,
          "summer sunrise earlier and sunset later than winter");
    sim.setDate(2026, 6, 21);
    sim.setTime(9.0);
    const double juneMorningAz = sim.evaluate(*med).solar.sunAzimuthDeg;
    sim.setDate(2026, 12, 21);
    const double decemberMorningAz = sim.evaluate(*med).solar.sunAzimuthDeg;
    check(shortestAngleDiff(juneMorningAz, decemberMorningAz) > 20.0,
          "sun azimuth changes with season");

    // Southern hemisphere has opposite season daylight.
    WeatherAstronomyConfig north = med->astronomy;
    north.latitudeDeg = 39.5;
    north.hemisphere = ClimateHemisphere::Northern;
    WeatherAstronomyConfig south = north;
    south.latitudeDeg = 39.5;
    south.hemisphere = ClimateHemisphere::Southern;
    SolarPosition nj = SolarCalculator::compute(2026, 6, 21, 12, north);
    SolarPosition nd = SolarCalculator::compute(2026, 12, 21, 12, north);
    SolarPosition sj = SolarCalculator::compute(2026, 6, 21, 12, south);
    SolarPosition sd = SolarCalculator::compute(2026, 12, 21, 12, south);
    check(nj.daylightHours > 14.0 && nd.daylightHours < 10.0 &&
              sj.daylightHours < 10.0 && sd.daylightHours > 14.0 &&
              near(sj.daylightHours, nd.daylightHours, 0.1) &&
              near(sd.daylightHours, nj.daylightHours, 0.1),
          "southern hemisphere daylight is inverted versus northern hemisphere");

    // Equatorial daylight is comparatively stable.
    double eqMin = 30.0, eqMax = 0.0;
    for (int month = 1; month <= 12; ++month) {
        SolarPosition p = SolarCalculator::compute(2026, month, 15, 12,
                                                   congo->astronomy);
        eqMin = std::min(eqMin, p.daylightHours);
        eqMax = std::max(eqMax, p.daylightHours);
    }
    check(eqMax - eqMin < 1.0,
          "equatorial daylight duration remains comparatively stable");

    // Polar day / polar night.
    WeatherAstronomyConfig polarCfg = polar->astronomy;
    polarCfg.latitudeDeg = 69.5;
    polarCfg.hemisphere = ClimateHemisphere::Northern;
    SolarPosition polarSummer = SolarCalculator::compute(2026, 6, 21, 0, polarCfg);
    SolarPosition polarWinter = SolarCalculator::compute(2026, 12, 21, 12, polarCfg);
    check(polarSummer.polarDay && near(polarSummer.daylightHours, 24.0),
          "polar day yields 24 hours of daylight");
    check(polarWinter.polarNight && near(polarWinter.daylightHours, 0.0),
          "polar night yields zero hours of daylight");
    check(polarSummer.darkness01 < 0.05 && polarWinter.darkness01 > 0.95,
          "polar day/night darkness factors");

    // Continuous sun movement across midnight and year boundary.
    SolarPosition beforeMid = SolarCalculator::compute(2026, 6, 21, 23.99, north);
    SolarPosition afterMid = SolarCalculator::compute(2026, 6, 22, 0.01, north);
    check(std::fabs(beforeMid.sunElevationDeg - afterMid.sunElevationDeg) < 0.2 &&
              shortestAngleDiff(beforeMid.sunAzimuthDeg,
                                afterMid.sunAzimuthDeg) < 1.0,
          "sun elevation/azimuth continuous across midnight");
    SolarPosition beforeYear = SolarCalculator::compute(2026, 12, 31, 23.99, north);
    SolarPosition afterYear = SolarCalculator::compute(2027, 1, 1, 0.01, north);
    check(std::fabs(beforeYear.sunElevationDeg - afterYear.sunElevationDeg) < 0.2 &&
              shortestAngleDiff(beforeYear.sunAzimuthDeg,
                                afterYear.sunAzimuthDeg) < 1.0,
          "sun elevation/azimuth continuous across year boundary");

    // Twilight transitions are continuous and pass through all phases.
    bool sawCivil = false, sawNautical = false, sawAstronomical = false;
    double previousElevation = -90.0;
    double maxJump = 0.0;
    for (int i = 0; i <= 48 * 120; ++i) {
        const double hour = i / 120.0; // 30 second steps
        SolarPosition p = SolarCalculator::compute(2026, 3, 20, hour, north);
        if (std::strcmp(p.daylightPhase, "CivilTwilight") == 0) sawCivil = true;
        if (std::strcmp(p.daylightPhase, "NauticalTwilight") == 0) sawNautical = true;
        if (std::strcmp(p.daylightPhase, "AstronomicalTwilight") == 0)
            sawAstronomical = true;
        if (i > 0)
            maxJump = std::max(maxJump, std::fabs(p.sunElevationDeg - previousElevation));
        previousElevation = p.sunElevationDeg;
    }
    check(sawCivil && sawNautical && sawAstronomical,
          "day/twilight/night transitions include civil, nautical and astronomical twilight");
    check(maxJump < 1.0, "sun elevation changes continuously through twilight");

    // Optional artistic daylight override.
    WeatherAstronomyConfig artistic = north;
    artistic.artisticOverride = true;
    artistic.artificialDaylightHours = 8.0f;
    SolarPosition artisticNoon = SolarCalculator::compute(2026, 12, 21, 12.0, artistic);
    check(artisticNoon.daylightHours == 8.0 &&
              near(artisticNoon.sunriseHour, 8.0, 0.01) &&
              near(artisticNoon.sunsetHour, 16.0, 0.01),
          "artistic daylight override sets custom daylight duration");
    artistic.artificialDaylightHours = 24.0f;
    SolarPosition artisticPolar =
        SolarCalculator::compute(2026, 12, 21, 12.0, artistic);
    check(artisticPolar.polarDay && artisticPolar.daylightHours == 24.0,
          "artistic override supports 24-hour daylight");

    // Moon and night integration from simulated astronomical time.
    WeatherSimulation moonSim;
    moonSim.setDayDurationMinutes(24.0f);
    moonSim.reset(*med);
    moonSim.setDate(2026, 1, 1);
    moonSim.setTime(0.0);
    WeatherClimateSnapshot moon0 = moonSim.evaluate(*med);
    moonSim.setDate(2026, 1, 16);
    WeatherClimateSnapshot moon15 = moonSim.evaluate(*med);
    check(std::fabs(moon0.moonIllumination - moon15.moonIllumination) > 0.4,
          "simulated lunar orbit changes moon illumination");
    check(shortestAngleDiff(moon0.moonAzimuthDeg, moon15.moonAzimuthDeg) > 10.0,
          "simulated lunar position advances with date/time");
    check(moon0.state.moon.autoOrbit == false &&
              near(moon0.state.moon.azimuthDeg, moon0.moonAzimuthDeg, 0.1),
          "climate snapshot writes simulated moon position into WeatherState");
    (void)nordic;
    (void)error;
}

bool findAuroraEvent(const WeatherDocument& profile, uint64_t seed,
                     WeatherSimulation& sim,
                     WeatherClimateSnapshot& out) {
    sim = WeatherSimulation{};
    sim.setDayDurationMinutes(24.0f);
    sim.setSimulationSpeed(1.0f);
    sim.setSeed(seed);
    sim.reset(profile);
    for (int dayOffset = 0; dayOffset < 90; ++dayOffset) {
        int year = 2026, month = 12, day = 21 + dayOffset;
        // Normalize date through setDate by stepping forward via simulated time.
        if (dayOffset > 0) {
            sim.setTime(0.0);
            sim.advance(24.0 * 60.0, profile); // one real day = one simulated day
            year = sim.year(); month = sim.month(); day = sim.day();
        } else {
            sim.setDate(2026, 12, 21);
        }
        (void)year; (void)month; (void)day;
        for (int step = 0; step < 48; ++step) {
            sim.setTime(step * 0.5);
            WeatherClimateSnapshot snap = sim.evaluate(profile);
            if (snap.auroraEventActive && snap.auroraVisibility > 0.05f) {
                out = snap;
                return true;
            }
        }
    }
    return false;
}

void testAurora() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* nordic = library.findById("nordic-subarctic");
    const WeatherDocument* polar = library.findById("polar-tundra");
    const WeatherDocument* alpine = library.findById("alpine-highland");
    const WeatherDocument* sahara = library.findById("saharan-desert");
    const WeatherDocument* rainforest = library.findById("tropical-rainforest");
    check(med && nordic && polar && alpine && sahara && rainforest,
          "profiles for aurora tests");
    if (!med || !nordic || !polar || !alpine || !sahara || !rainforest) return;

    WeatherSimulation sim;
    sim.setDayDurationMinutes(24.0f);
    sim.setSeed(12345ull);
    auto suitabilityAt = [&](const WeatherDocument& doc) {
        sim.reset(doc);
        sim.setDate(2026, 12, 21);
        sim.setTime(22.0);
        return sim.evaluate(doc);
    };
    WeatherClimateSnapshot n = suitabilityAt(*nordic);
    WeatherClimateSnapshot p = suitabilityAt(*polar);
    WeatherClimateSnapshot a = suitabilityAt(*alpine);
    WeatherClimateSnapshot m = suitabilityAt(*med);
    WeatherClimateSnapshot s = suitabilityAt(*sahara);
    WeatherClimateSnapshot r = suitabilityAt(*rainforest);
    check(n.auroraSuitability > a.auroraSuitability &&
              a.auroraSuitability > m.auroraSuitability,
          "aurora suitability: nordic > alpine > mediterranean");
    check(p.auroraSuitability >= n.auroraSuitability &&
              m.auroraProbability > s.auroraProbability &&
              s.auroraVisibility < 0.02f && r.auroraVisibility < 0.02f,
          "aurora suitability/probability low for desert/tropical profiles");
    check(a.auroraSuitability > 0.1f && a.auroraSuitability < n.auroraSuitability,
          "alpine has moderate aurora suitability");

    // No aurora in full daylight even at high latitude.
    WeatherSimulation noonSim;
    noonSim.setDayDurationMinutes(24.0f);
    noonSim.setSeed(12345ull);
    noonSim.reset(*nordic);
    noonSim.setDate(2026, 6, 21);
    noonSim.setTime(12.0);
    WeatherClimateSnapshot noon = noonSim.evaluate(*nordic);
    check(noon.auroraVisibility == 0.0f && !noon.auroraEventActive &&
              !noon.state.aurora.enabled,
          "aurora does not appear during full daylight");

    // Deterministic event scheduling, smooth fades and seed dependence.
    WeatherSimulation eventSim;
    WeatherClimateSnapshot eventSnap;
    check(findAuroraEvent(*nordic, 12345ull, eventSim, eventSnap),
          "high-latitude profile schedules a night aurora event");
    WeatherSimulation eventSim2;
    WeatherClimateSnapshot eventSnap2;
    check(findAuroraEvent(*nordic, 12345ull, eventSim2, eventSnap2) &&
              eventSnap.auroraVisibility == eventSnap2.auroraVisibility &&
              eventSnap.auroraEventIntensity == eventSnap2.auroraEventIntensity,
          "same seed reproduces identical aurora event");
    WeatherSimulation seedA, seedB;
    seedA.setDayDurationMinutes(24.0f);
    seedA.setSeed(11111ull);
    seedA.reset(*nordic);
    seedA.setDate(2026, 12, 21);
    seedA.setTime(23.0);
    seedB.setDayDurationMinutes(24.0f);
    seedB.setSeed(99999ull);
    seedB.reset(*nordic);
    seedB.setDate(2026, 12, 21);
    seedB.setTime(23.0);
    WeatherClimateSnapshot sa = seedA.evaluate(*nordic);
    WeatherClimateSnapshot sb = seedB.evaluate(*nordic);
    check(!near(sa.auroraGeomagneticActivity, sb.auroraGeomagneticActivity, 1e-5) ||
              !near(sa.auroraVisibility, sb.auroraVisibility, 1e-5),
          "different seeds vary geomagnetic activity/aurora visibility");

    // Event fade-in/fade-out smooth transition: scan around an active event.
    bool smoothFade = true;
    if (eventSim2.evaluate(*nordic).auroraEventActive) {
        // Move a small time step and ensure intensity does not jump by >0.5.
        WeatherClimateSnapshot prev = eventSim2.evaluate(*nordic);
        for (int i = 0; i < 20; ++i) {
            eventSim2.advance(0.5, *nordic);
            WeatherClimateSnapshot cur = eventSim2.evaluate(*nordic);
            if (std::fabs(cur.auroraEventIntensity - prev.auroraEventIntensity) > 0.45f)
                smoothFade = false;
            prev = cur;
        }
    }
    check(smoothFade, "aurora event intensity changes smoothly (faded)");

    // Cloud attenuation: clear-sky copy at the same schedule/time has >= visibility.
    WeatherDocument clearProfile = *nordic;
    for (MonthlyClimateSample& sample : clearProfile.monthly)
        sample.cloudCoverage = 0.0f;
    WeatherSimulation clearSim;
    clearSim.setDayDurationMinutes(24.0f);
    clearSim.setSeed(12345ull);
    clearSim.reset(clearProfile);
    clearSim.setDate(eventSnap.year, eventSnap.month, eventSnap.day);
    clearSim.setTime(eventSnap.hour);
    WeatherClimateSnapshot clearSnap = clearSim.evaluate(clearProfile);
    check(clearSnap.auroraVisibility >= eventSnap.auroraVisibility - 1e-4f &&
              (eventSnap.cloudCoverage <= 0.05f ||
               clearSnap.auroraVisibility > eventSnap.auroraVisibility + 1e-4f),
          "cloud coverage attenuates aurora visibility");

    // Minimum darkness check: daylight visibility zero, astronomical night > 0.
    check(eventSnap.solar.darkness01 >= nordic->aurora.visibility.minimumDarkness - 0.05,
          "scheduled aurora event occurs in sufficiently dark conditions");

    // Manual aurora override through WeatherSystem preserves artistic look.
    WeatherTargetsFixture fx;
    weather::WeatherSystem system;
    system.rebindTargets(fx.targets());
    system.setTransitionSeconds(0.0f);
    check(system.applyWeatherProfile(*nordic, WeatherProfileReference{
              "assets/weather/nordic-subarctic.vkweather", "nordic-subarctic",
              true, true}, WeatherSimulationConfig{}, true, &error),
          "WeatherSystem applies nordic profile: " + error);
    system.setManualAuroraOverride(true);
    fx.sky.aurora.enabled = true;
    fx.sky.aurora.type = AuroraType::PlasmaVortex;
    fx.sky.aurora.intensity = 2.25f;
    system.setManualAuroraOverride(true);
    system.update(1.0f / 60.0f);
    check(fx.sky.aurora.enabled &&
              fx.sky.aurora.type == AuroraType::PlasmaVortex &&
              near(fx.sky.aurora.intensity, 2.25, 1e-3),
          "manual aurora override preserves user aurora settings");
    system.setManualAuroraOverride(false);
    system.update(1.0f / 60.0f);
    check(!system.manualAuroraOverride(), "manual aurora override can be cleared");
}

void testWeatherSystemIntegration() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* sahara = library.findById("saharan-desert");
    check(med && sahara, "profiles for WeatherSystem integration");
    if (!med || !sahara) return;

    WeatherTargetsFixture fx;
    weather::WeatherSystem system;
    system.rebindTargets(fx.targets());
    system.setTransitionSeconds(0.0f);
    WeatherSimulationConfig config;
    config.dayDurationMinutes = 24.0f;
    config.simulationSpeed = 1.0f;
    config.seed = 51234ull;
    WeatherProfileReference ref = WeatherProfileReference::mediterraneanDefault();
    check(system.applyWeatherProfile(*med, ref, config, true, &error),
          "WeatherSystem.applyWeatherProfile succeeds: " + error);
    check(system.hasWeatherProfile() &&
              system.weatherDocument() &&
              system.weatherDocument()->metadata.id == "mediterranean",
          "WeatherSystem owns attached climate profile");
    check(near(system.dayDurationMinutes(), 24.0f),
          "WeatherSystem scene day duration default 24 minutes");
    check(near(system.climateSnapshot().solar.sunElevationDeg,
               system.weatherSimulation().evaluate(*med).solar.sunElevationDeg, 0.1),
          "WeatherSystem climate snapshot matches simulation");
    check(fx.lights.firstDirectional() != nullptr &&
              fx.lights.firstDirectional()->getDirection().y < 0.0f,
          "climate sun drives directional light");
    const float initialTemp = system.climateSnapshot().temperatureC;
    system.update(60.0f); // 1 real minute = 1 simulated hour at 24 min/day
    check(near(system.climateSnapshot().hour, 13.0, 1.0e-3),
          "WeatherSystem updates simulation clock through day duration");
    check(near(system.climateSnapshot().hour,
               system.weatherSimulation().evaluate(*med).hour, 1.0e-6),
          "WeatherSystem snapshot follows simulation clock");
    (void)initialTemp;
    system.setDayDurationMinutes(12.0f);
    check(near(system.dayDurationMinutes(), 12.0f), "WeatherSystem day duration updates");
    const int dateDay = system.climateSnapshot().day;
    const double beforeHour = system.climateSnapshot().hour;
    system.update(60.0f); // 2 simulated hours at 12 min/day
    check(near(system.climateSnapshot().hour, beforeHour + 2.0, 1.0e-3) &&
              system.climateSnapshot().day == dateDay,
          "WeatherSystem 12-minute day progresses twice as fast without reset");
    system.setSimulationPaused(true);
    const double pausedHour = system.climateSnapshot().hour;
    system.update(300.0f);
    check(near(system.climateSnapshot().hour, pausedHour, 1.0e-6),
          "WeatherSystem pause stops automatic clock progression");
    system.setSimulationPaused(false);
    system.update(30.0f);
    check(system.climateSnapshot().hour > pausedHour,
          "WeatherSystem resume continues clock");

    // Climate selection preserves scene day duration/clock/seed.
    const double keptDuration = system.dayDurationMinutes();
    const double keptHour = system.climateSnapshot().hour;
    const uint64_t keptSeed = system.simulationSeed();
    WeatherProfileReference saharaRef{
        "assets/weather/saharan-desert.vkweather", "saharan-desert", true, true};
    check(system.applyWeatherProfile(*sahara, saharaRef,
                                     WeatherSimulationConfig{}, false, &error),
          "WeatherSystem runtime climate selection succeeds: " + error);
    check(system.weatherDocument() &&
              system.weatherDocument()->metadata.id == "saharan-desert",
          "WeatherSystem selected sahara profile");
    check(near(system.dayDurationMinutes(), keptDuration) &&
              near(system.climateSnapshot().hour, keptHour, 1e-4) &&
              system.simulationSeed() == keptSeed,
          "runtime climate selection preserves day duration, clock and seed");
    system.setSimulationSpeed(2.0f);
    check(near(system.simulationSpeed(), 2.0f) &&
              near(system.dayDurationMinutes(), keptDuration),
          "simulation speed changes independently of day duration");
    system.resetSimulation();
    check(near(system.dayDurationMinutes(), keptDuration) &&
              near(system.weatherSimulation().simulatedSeconds(), 0.0),
          "resetSimulation resets clock but keeps scene day duration");

    WeatherDocument exported;
    check(system.exportCurrentAsWeatherDocument("custom-export", "Custom Export",
                                                exported),
          "export current WeatherSystem climate document");
    check(exported.metadata.id == "custom-export" &&
              exported.metadata.name == "Custom Export" &&
              exported.validate(&error),
          "exported climate document is valid with new identity");

    // Per-scene independence.
    WeatherTargetsFixture fxA, fxB;
    SceneEnvironment sceneA, sceneB;
    sceneA.weather.rebindTargets(fxA.targets());
    sceneB.weather.rebindTargets(fxB.targets());
    sceneA.weather.setTransitionSeconds(0.0f);
    sceneB.weather.setTransitionSeconds(0.0f);
    WeatherSimulationConfig cfgA;
    cfgA.dayDurationMinutes = 12.0f;
    cfgA.seed = 11ull;
    WeatherSimulationConfig cfgB;
    cfgB.dayDurationMinutes = 48.0f;
    cfgB.seed = 22ull;
    WeatherProfileReference refA = WeatherProfileReference::mediterraneanDefault();
    WeatherProfileReference refB{
        "assets/weather/saharan-desert.vkweather", "saharan-desert", true, true};
    check(sceneA.weather.applyWeatherProfile(*med, refA, cfgA, true, &error),
          "scene A climate applies");
    check(sceneB.weather.applyWeatherProfile(*sahara, refB, cfgB, true, &error),
          "scene B climate applies");
    sceneA.weather.update(60.0f);
    sceneB.weather.update(60.0f);
    check(near(sceneA.weather.dayDurationMinutes(), 12.0f) &&
              near(sceneB.weather.dayDurationMinutes(), 48.0f) &&
              near(sceneA.weather.climateSnapshot().hour, 14.0, 1e-3) &&
              near(sceneB.weather.climateSnapshot().hour, 12.5, 1e-3),
          "two scenes maintain independent climate profile and simulation clock");
    check(sceneA.weather.weatherDocument()->metadata.id == "mediterranean" &&
              sceneB.weather.weatherDocument()->metadata.id == "saharan-desert",
          "two scenes maintain independent climate profiles");
    const double hourA = sceneA.weather.climateSnapshot().hour;
    sceneA.weather.setSimulationPaused(true);
    sceneB.weather.update(60.0f);
    check(near(sceneA.weather.climateSnapshot().hour, hourA, 1e-6) &&
              sceneB.weather.climateSnapshot().hour > 12.6,
          "pausing/switching one scene does not affect the other");
    // Rebinding targets (scene switch) preserves state.
    sceneA.weather.setSimulationPaused(false);
    sceneA.weather.rebindTargets(fxA.targets());
    check(sceneA.weather.hasWeatherProfile() &&
              near(sceneA.weather.dayDurationMinutes(), 12.0f),
          "scene switch target rebind preserves weather simulation state");
}

void testBinaryCompatibility() {
    WeatherDocumentLibrary library;
    std::string error;
    library.loadBuiltins(&error);
    const WeatherDocument* sahara = library.findById("saharan-desert");
    check(sahara != nullptr, "sahara for binary tests");
    if (!sahara) return;

    // Current WeatherSystem v6 state round-trip.
    WeatherTargetsFixture fx;
    weather::WeatherSystem source;
    source.rebindTargets(fx.targets());
    source.setTransitionSeconds(0.0f);
    WeatherSimulationConfig cfg;
    cfg.dayDurationMinutes = 18.0f;
    cfg.simulationSpeed = 1.5f;
    cfg.seed = 777ull;
    cfg.startYear = 2027;
    cfg.startMonth = 3;
    cfg.startDay = 1;
    cfg.startHour = 8.0;
    WeatherProfileReference ref{
        "assets/weather/saharan-desert.vkweather", "saharan-desert", true, true};
    check(source.applyWeatherProfile(*sahara, ref, cfg, true, &error),
          "source applies profile for binary save");
    source.update(60.0f);
    source.setSimulationPaused(true);
    const double savedHour = source.climateSnapshot().hour;
    const double savedElapsed = source.simulatedSeconds();
    std::stringstream stream(std::ios::in | std::ios::out | std::ios::binary);
    source.save(stream);
    weather::WeatherSystem restored;
    stream.seekg(0);
    check(restored.load(stream), "WeatherSystem v6 profile/simulation state loads");
    check(restored.hasWeatherProfile() && restored.weatherDocument() &&
              restored.weatherDocument()->metadata.id == "saharan-desert",
          "binary WeatherSystem load restores climate profile");
    check(near(restored.dayDurationMinutes(), 18.0f) &&
              near(restored.simulationSpeed(), 1.5f) &&
              restored.simulationSeed() == 777ull &&
              restored.simulationPaused(),
          "binary WeatherSystem load restores day duration/speed/seed/pause");
    check(near(restored.climateSnapshot().hour, savedHour, 1e-4) &&
              near(restored.simulatedSeconds(), savedElapsed, 1e-3) &&
              restored.climateSnapshot().year == 2027,
          "binary WeatherSystem load restores simulated date/time/elapsed");

    // Legacy WeatherSystem v5 block loads with 24-minute default/day and
    // Mediterranean reference, preserving old season/preset/snow/dust.
    std::stringstream legacyWeather(std::ios::in | std::ios::out | std::ios::binary);
    writeLegacyWeatherV5(legacyWeather);
    weather::WeatherSystem legacy;
    legacyWeather.seekg(0);
    check(legacy.load(legacyWeather), "legacy WeatherSystem v5 block loads");
    check(legacy.season() == weather::Season::Winter &&
              legacy.preset() == weather::Preset::Storm &&
              legacy.timeOfDay() == weather::TimeOfDay::Night,
          "legacy weather load preserves season/preset/time");
    check(legacy.snowSettings().enabled &&
              near(legacy.snowSettings().amount, 0.42, 1e-3) &&
              legacy.dustSettings().enabled &&
              near(legacy.dustSettings().density, 0.77, 1e-3),
          "legacy weather load preserves snow/dust settings");
    check(near(legacy.dayDurationMinutes(), 24.0f) &&
              !legacy.hasWeatherProfile() &&
              legacy.weatherProfileReference().profileId == "mediterranean",
          "legacy weather load receives Mediterranean/24-minute defaults");

    // Legacy SceneEnvironment v8 block loads with old settings preserved.
    std::stringstream legacyEnv(std::ios::in | std::ios::out | std::ios::binary);
    writeLegacyEnvironmentV8(legacyEnv);
    SceneEnvironment oldEnvironment;
    legacyEnv.seekg(0);
    check(oldEnvironment.load(legacyEnv), "legacy SceneEnvironment v8 block loads");
    check(oldEnvironment.initialized &&
              near(oldEnvironment.sky.horizonColor.r, 0.71, 1e-4) &&
              oldEnvironment.sky.aurora.enabled &&
              oldEnvironment.sky.aurora.type == AuroraType::PlasmaVortex &&
              near(oldEnvironment.clouds.lowCoverage, 0.63, 1e-4) &&
              near(oldEnvironment.atmosphere.density, 0.00031, 1e-6) &&
              oldEnvironment.water.size() == 1 &&
              near(oldEnvironment.water[0].waterColor.g, 0.31, 1e-4) &&
              !oldEnvironment.wind.enabled,
          "legacy environment load preserves sky/clouds/atmosphere/water/wind");
    check(near(oldEnvironment.weather.dayDurationMinutes(), 24.0f) &&
              !oldEnvironment.weather.hasWeatherProfile() &&
              oldEnvironment.weather.weatherProfileReference().profileId ==
                  "mediterranean",
          "legacy environment load receives Mediterranean/24-minute weather defaults");

    // Current SceneEnvironment v9 round-trip carries profile/simulation.
    SceneEnvironment current;
    current.initialized = true;
    current.sky.horizonColor = glm::vec3(0.2f, 0.4f, 0.6f);
    WeatherTargetsFixture envFx;
    current.weather.rebindTargets(envFx.targets());
    current.weather.setTransitionSeconds(0.0f);
    WeatherSimulationConfig envCfg;
    envCfg.dayDurationMinutes = 30.0f;
    envCfg.simulationSpeed = 2.0f;
    envCfg.seed = 5150ull;
    check(current.weather.applyWeatherProfile(*sahara, ref, envCfg, true, &error),
          "current environment applies profile");
    current.weather.update(120.0f);
    const double envHour = current.weather.climateSnapshot().hour;
    std::stringstream envStream(std::ios::in | std::ios::out | std::ios::binary);
    current.save(envStream);
    SceneEnvironment loadedCurrent;
    envStream.seekg(0);
    check(loadedCurrent.load(envStream), "current SceneEnvironment v9 loads");
    check(loadedCurrent.initialized &&
              near(loadedCurrent.sky.horizonColor.b, 0.6, 1e-4) &&
              loadedCurrent.weather.hasWeatherProfile() &&
              loadedCurrent.weather.weatherDocument()->metadata.id == "saharan-desert" &&
              near(loadedCurrent.weather.dayDurationMinutes(), 30.0f) &&
              near(loadedCurrent.weather.climateSnapshot().hour, envHour, 0.05),
          "current environment round-trips profile, day duration and simulated clock");

    // Truncated/unsupported inputs remain rejected.
    std::string bytes = envStream.str();
    bytes.resize(bytes.size() / 2);
    std::stringstream truncated(bytes, std::ios::in | std::ios::binary);
    SceneEnvironment kept;
    check(!kept.load(truncated), "truncated environment block rejected");
}

} // namespace

int main() {
    testDayDurationAndClock();
    testClimateCyclesAndEvents();
    testAstronomy();
    testAurora();
    testWeatherSystemIntegration();
    testBinaryCompatibility();
    std::printf("climate simulation test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
