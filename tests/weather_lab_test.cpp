// CPU/static contract test for Phase 7 Weather & Climate Laboratory.
// Covers region CRUD/forcing, shared evolution effects, diagnostics and
// cross-sections, deterministic checkpoints, experiment compare, JSON scenario
// persistence and UI/serialization source contracts.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/world/weather/WeatherEvolution.hpp"
#include "src/world/weather/WeatherLabModel.hpp"
#include "src/world/weather/WeatherScenario.hpp"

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

bool nearf(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

bool contains(const std::string& text, const std::string& needle) {
    return text.find(needle) != std::string::npos;
}

void advance(WeatherEvolution& evo, int steps) {
    for (int i = 0; i < steps; ++i) {
        evo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
    }
}

void testRegionsAndModel() {
    check(kWeatherRegionTypeCount == 10, "ten weather region types");
    check(weatherRegionIsFront(WeatherRegionType::ColdFront) &&
              weatherRegionIsFront(WeatherRegionType::OccludedFront) &&
              !weatherRegionIsFront(WeatherRegionType::StormCell),
          "front classification");
    WeatherRegionType type = WeatherRegionType::HighPressure;
    check(weatherRegionTypeFromString("cold-front", type) &&
              type == WeatherRegionType::ColdFront, "parse cold front");
    check(weatherRegionTypeFromString("Low Pressure", type) &&
              type == WeatherRegionType::LowPressure, "parse low pressure");
    check(std::string(weatherRegionTypeName(
              WeatherRegionType::PrecipitationRegion)) ==
              "precipitation-region", "region type slug");
    check(std::string(kWeatherRegionTypeNames[2]) == "Cold Front",
          "region type display table");

    WeatherRegion low = WeatherRegion::make(WeatherRegionType::LowPressure,
                                            120.0f, -80.0f);
    check(low.pressureDeltaHpa < 0.0f, "low pressure default lowers pressure");
    check(low.humidityDelta > 0.0f && low.verticalMotion > 0.0f,
          "low pressure default moistens/lifts");
    WeatherRegion high = WeatherRegion::make(WeatherRegionType::HighPressure,
                                              -50.0f, 30.0f);
    check(high.pressureDeltaHpa > 0.0f && high.humidityDelta < 0.0f,
          "high pressure default dries/subsides");
    WeatherRegion storm = WeatherRegion::make(WeatherRegionType::StormCell,
                                              0.0f, 0.0f);
    check(storm.strength > 0.5f && storm.precipitationDelta > 0.0f &&
              storm.convectionDelta > 0.0f,
          "storm default energetic/precipitating");
    storm.points[0] = glm::vec2(1.0f, 2.0f);
    storm.pointCount = 1;
    storm.sanitize();
    check(nearf(storm.xKm, 1.0f) && nearf(storm.zKm, 2.0f),
          "single front point seeds region position");

    WeatherRegion poly = WeatherRegion::make(WeatherRegionType::ColdFront, 0.0f, 0.0f);
    poly.points[0] = glm::vec2(0.0f, -20.0f);
    poly.points[1] = glm::vec2(0.0f, 20.0f);
    poly.pointCount = 2;
    poly.sanitize();
    check(nearf(poly.xKm, 0.0f) && nearf(poly.zKm, 0.0f),
          "front polyline centroid maps region centre");
    check(nearf(poly.directionDeg, 0.0f, 1.0f),
          "front polyline normal derives direction (0 deg for +Z line)");

    WeatherLabModel lab;
    const int a = lab.addRegion(WeatherRegionType::LowPressure, 50.0f, 20.0f);
    check(a == 0 && lab.selectedIndex() == 0 && lab.selected() != nullptr,
          "add/select region");
    const int b = lab.addRegion(WeatherRegionType::StormCell, -30.0f, 10.0f);
    check(b == 1 && lab.regions().size() == 2, "second region added");
    const int dup = lab.duplicateSelected();
    check(dup == 2 && lab.regions().size() == 3,
          "duplicate selected region");
    check(nearf(lab.regions()[2].xKm, lab.regions()[1].xKm + 40.0f),
          "duplicate offset");
    lab.select(0);
    check(lab.removeSelected() && lab.regions().size() == 2,
          "remove selected region");
    lab.selected()->name = "Modified";
    lab.selected()->sanitize();
    check(lab.selected()->name == "Modified", "region rename persists");
    lab.clearRegions();
    check(lab.regions().empty() && lab.selectedIndex() == -1,
          "clear regions");
}

void testForcingEffects() {
    WeatherEvolutionSettings base;
    base.mode = WeatherEvolutionMode::Natural;
    base.timeScale = 1.0f;
    base.fixedStepSeconds = 0.25f;
    base.maxSubSteps = 128;
    base.seed = 123;
    applyWeatherScenario(WeatherScenario::ClearConditions, base);
    // Stabilize clear baseline.
    WeatherEvolution plain;
    plain.configure(base);
    advance(plain, 40);

    auto runWith = [&](const WeatherRegion& region,
                       WeatherEvolutionState* outState = nullptr) {
        WeatherEvolution evo;
        evo.configure(base);
        WeatherLabModel lab;
        lab.addRegion(region.type, region.xKm, region.zKm);
        WeatherRegion& r = lab.regions()[0];
        r = region;
        for (int i = 0; i < 40; ++i) {
            lab.applyForcing(evo, 0.05f);
            evo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
        }
        if (outState) *outState = evo.state();
        return evo;
    };

    WeatherRegion low = WeatherRegion::make(WeatherRegionType::LowPressure,
                                            0.0f, 0.0f);
    WeatherEvolution lowEvo = runWith(low);
    check(lowEvo.state().pressureHpa < plain.state().pressureHpa - 0.5f,
          "low pressure region lowers simulated pressure");
    check(lowEvo.state().convection > plain.state().convection + 0.03f,
          "low pressure region boosts convection");
    check(lowEvo.state().humidity > plain.state().humidity + 0.01f,
          "low pressure region raises humidity");

    WeatherRegion high = WeatherRegion::make(WeatherRegionType::HighPressure,
                                             0.0f, 0.0f);
    WeatherEvolution highEvo = runWith(high);
    check(highEvo.state().pressureHpa > plain.state().pressureHpa + 0.5f,
          "high pressure region raises simulated pressure");
    check(highEvo.state().humidity < plain.state().humidity,
          "high pressure region suppresses humidity");

    WeatherRegion storm = WeatherRegion::make(WeatherRegionType::StormCell,
                                              12.0f, -8.0f);
    storm.strength = 1.0f;
    WeatherEvolution stormEvo = runWith(storm);
    check(stormEvo.settings().stormEnabled &&
              nearf(stormEvo.state().stormCenterXKm, 12.0f, 2.0f) &&
              nearf(stormEvo.state().stormCenterZKm, -8.0f, 2.0f),
          "storm region drives shared storm cell location");
    check(stormEvo.state().stormIntensity > plain.state().stormIntensity + 0.1f,
          "storm region intensifies simulated storm");
    check(stormEvo.state().precipitationPotential >
              plain.state().precipitationPotential + 0.02f,
          "storm region raises precipitation potential");

    WeatherRegion conv = WeatherRegion::make(WeatherRegionType::ConvectiveCell,
                                             0.0f, 0.0f);
    conv.strength = 1.0f;
    WeatherEvolutionSettings convBase = base;
    convBase.humidity = 0.58f;
    convBase.stability = 0.32f;
    convBase.cloudFormationRate = 1.3f;
    convBase.cloudGrowthRate = 1.3f;
    convBase.cloudDissipationRate = 0.5f;
    WeatherEvolution plainConv;
    plainConv.configure(convBase);
    advance(plainConv, 40);
    WeatherEvolution convEvo;
    convEvo.configure(convBase);
    WeatherLabModel convLab;
    convLab.addRegion(conv.type, conv.xKm, conv.zKm);
    convLab.regions()[0] = conv;
    for (int i = 0; i < 40; ++i) {
        convLab.applyForcing(convEvo, 0.05f);
        convEvo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
    }
    check(convEvo.state().convection > plainConv.state().convection + 0.05f,
          "convective cell raises convection");
    check(convEvo.state().cloudDevelopment > plainConv.state().cloudDevelopment,
          "convective cell grows cloud development");

    WeatherRegion precip = WeatherRegion::make(
        WeatherRegionType::PrecipitationRegion, 0.0f, 0.0f);
    precip.strength = 1.0f;
    WeatherEvolution precipEvo = runWith(precip);
    check(precipEvo.state().precipitationPotential >
              plain.state().precipitationPotential,
          "precipitation region raises precipitation potential");

    WeatherRegion wind = WeatherRegion::make(WeatherRegionType::WindZone,
                                             0.0f, 0.0f);
    wind.windX = 15.0f; wind.windZ = -6.0f; wind.strength = 1.0f;
    WeatherEvolution windEvo = runWith(wind);
    check(windEvo.state().windX > plain.state().windX + 1.0f &&
              windEvo.state().windZ < plain.state().windZ - 0.5f,
          "wind zone drives simulation wind vector");

    WeatherRegion front = WeatherRegion::make(WeatherRegionType::ColdFront,
                                              80.0f, 0.0f);
    front.directionDeg = 0.0f;
    front.strength = 0.9f;
    WeatherEvolution frontEvo = runWith(front);
    check(frontEvo.settings().frontEnabled, "front region enables front");
    check(frontEvo.state().frontStrength > 0.5f,
          "front region sets front strength");
    check(frontEvo.state().frontPositionKm > -1.0f,
          "front region maps to signed front position");

    // Disabled mode means lab regions do not affect simulation.
    WeatherEvolutionSettings disabled = base;
    disabled.mode = WeatherEvolutionMode::Disabled;
    WeatherEvolution offEvo;
    offEvo.configure(disabled);
    WeatherLabModel offLab;
    offLab.addRegion(WeatherRegionType::LowPressure, 0.0f, 0.0f);
    const float pressure0 = offEvo.state().pressureHpa;
    for (int i = 0; i < 20; ++i) {
        offLab.applyForcing(offEvo, 0.05f);
        offEvo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
    }
    check(nearf(offEvo.state().pressureHpa, pressure0) &&
              nearf(offEvo.state().forcingPressureHpa, 0.0f),
          "disabled evolution ignores lab region forcing");

    // Removing the last charted front/storm restores the authored baseline
    // instead of leaving the scalar front/storm override stuck on.
    WeatherEvolutionSettings baseSettings = base;
    baseSettings.frontEnabled = false;
    baseSettings.stormEnabled = false;
    WeatherEvolution evo;
    evo.configure(baseSettings);
    WeatherLabModel restoreLab;
    restoreLab.addRegion(WeatherRegionType::ColdFront, 15.0f, 0.0f);
    restoreLab.regions()[0].strength = 0.9f;
    restoreLab.applyForcing(evo, 0.05f);
    check(evo.settings().frontEnabled, "front region enables scalar front");
    restoreLab.addRegion(WeatherRegionType::StormCell, 5.0f, 5.0f);
    restoreLab.regions()[1].strength = 0.8f;
    restoreLab.applyForcing(evo, 0.05f);
    check(evo.settings().stormEnabled, "storm region enables scalar storm");
    restoreLab.clearRegions();
    restoreLab.applyForcing(evo, 0.05f);
    check(!evo.settings().frontEnabled && !evo.settings().stormEnabled,
          "removing all front/storm regions restores baseline settings");
    check(nearf(evo.state().frontStrength, 0.0f) &&
              nearf(evo.state().forcingPressureHpa, 0.0f),
          "removal clears region state forcing");

    // DirectOverride forces target conditions faster than Natural evolution.
    WeatherEvolutionSettings natural = base;
    natural.mode = WeatherEvolutionMode::Natural;
    natural.humidity = 0.2f;
    WeatherEvolution naturalEvo;
    naturalEvo.configure(natural);
    WeatherEvolution overrideEvo;
    WeatherEvolutionSettings over = natural;
    over.mode = WeatherEvolutionMode::DirectOverride;
    overrideEvo.configure(over);
    WeatherLabModel overLab;
    overLab.addRegion(WeatherRegionType::LowPressure, 0.0f, 0.0f);
    overLab.regions()[0].humidityDelta = 0.4f;
    overLab.regions()[0].strength = 1.0f;
    for (int i = 0; i < 20; ++i) {
        overLab.applyForcing(overrideEvo, 0.05f);
        overrideEvo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
        naturalEvo.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
    }
    check(overrideEvo.state().humidity > naturalEvo.state().humidity + 0.02f,
          "DirectOverride converges faster toward region forcing");
}

void testDiagnosticsAndReplay() {
    WeatherEvolutionSettings settings;
    settings.mode = WeatherEvolutionMode::Natural;
    settings.timeScale = 1.0f;
    settings.fixedStepSeconds = 0.25f;
    settings.maxSubSteps = 128;
    settings.seed = 991;
    applyWeatherScenario(WeatherScenario::MatureThunderstorm, settings);
    WeatherEvolution evo;
    evo.configure(settings);
    WeatherLabModel lab;
    lab.addRegion(WeatherRegionType::StormCell, 0.0f, 0.0f);
    lab.regions()[0].strength = 1.0f;
    lab.applyForcing(evo, 0.05f);
    advance(evo, 30);

    const WeatherLabSample center = lab.sampleAtmosphere(evo.state(), 0.0f, 0.0f, 0.0f);
    const WeatherLabSample far = lab.sampleAtmosphere(evo.state(), 900.0f, 900.0f, 0.0f);
    check(center.stormInfluence > far.stormInfluence + 0.5f,
          "diagnostic storm influence localized");
    check(std::isfinite(center.temperatureC) && std::isfinite(center.pressureHpa) &&
              std::isfinite(center.humidity) && std::isfinite(center.visibilityKm),
          "diagnostic sample finite");
    check(center.humidity >= 0.0f && center.humidity <= 1.0f &&
              center.pressureHpa > 500.0f && center.pressureHpa < 1200.0f &&
              center.cloudCoverage >= 0.0f && center.cloudCoverage <= 1.0f,
          "diagnostic sample bounded");
    const WeatherLabSample high = lab.sampleAtmosphere(evo.state(), 0.0f, 0.0f, 8000.0f);
    check(high.temperatureC < center.temperatureC &&
              high.pressureHpa < center.pressureHpa,
          "altitude lapse lowers temperature and pressure");
    const auto cross = lab.sampleCrossSection(evo.state(), 0.0f, 0.0f, 12000.0f, 24);
    check(cross.size() == 24, "cross-section sample count");
    check(cross.front().altitudeM == 0.0f && cross.back().altitudeM == 12000.0f,
          "cross-section altitude range");

    // Checkpoint deterministic continuation.
    lab.captureCheckpoint(evo, "before");
    const WeatherEvolutionState savedState = evo.state();
    const auto savedRegions = lab.regions();
    advance(evo, 24);
    const WeatherEvolutionState advanced = evo.state();
    lab.regions()[0].xKm = 400.0f;
    check(lab.restoreCheckpoint(0, evo), "checkpoint restore succeeds");
    check(evo.state().rngState == savedState.rngState &&
              nearf(evo.state().simTime, savedState.simTime) &&
              nearf(evo.state().cloudDevelopment, savedState.cloudDevelopment),
          "checkpoint restores exact state");
    check(lab.regions().size() == savedRegions.size() &&
              nearf(lab.regions()[0].xKm, savedRegions[0].xKm),
          "checkpoint restores regions");
    WeatherEvolution replay;
    replay.configure(evo.settings());
    replay.state() = evo.state();
    advance(evo, 24);
    for (int i = 0; i < 24; ++i) {
        lab.applyForcing(replay, 0.05f);
        replay.update(0.05f, 18.0f, 0.55f, 4.0f, 1.0f, 1.0f);
    }
    (void)advanced;
    check(replay.state().rngState == evo.state().rngState,
          "deterministic replay uses identical RNG sequence");

    // Experiments capture/apply/diff.
    lab.captureExperiment(0, evo);
    WeatherRegion cell = WeatherRegion::make(WeatherRegionType::ConvectiveCell,
                                             10.0f, -10.0f);
    cell.strength = 1.0f;
    lab.addRegion(cell.type, cell.xKm, cell.zKm);
    lab.regions().back() = cell;
    lab.applyForcing(evo, 0.05f);
    advance(evo, 20);
    lab.captureExperiment(1, evo);
    check(lab.experiment(0).valid && lab.experiment(1).valid,
          "both comparison experiments valid");
    const WeatherLabSample a = lab.sampleAtmosphere(lab.experiment(0).state,
                                                    0.0f, 0.0f, 0.0f);
    const WeatherLabSample b = lab.sampleAtmosphere(lab.experiment(1).state,
                                                    0.0f, 0.0f, 0.0f);
    check(a.cloudDevelopment != b.cloudDevelopment ||
              a.convection != b.convection ||
              a.precipitationRate != b.precipitationRate,
          "comparison experiments expose measurable differences");
    check(lab.applyExperiment(0, evo) &&
              nearf(evo.state().rngState, lab.experiment(0).state.rngState),
          "apply experiment restores configuration/state");

    // Scenario persistence round-trip and validation.
    std::filesystem::create_directories("logs/weather-lab/cpu");
    const std::string path = "logs/weather-lab/cpu/lab_roundtrip.vkweatherlab";
    std::string err;
    check(lab.saveScenario(path, evo, &err), "save scenario JSON");
    WeatherEvolution loaded;
    WeatherEvolutionSettings loadedDefaults;
    loadedDefaults.mode = WeatherEvolutionMode::Natural;
    loaded.configure(loadedDefaults);
    WeatherLabModel loadedLab;
    check(loadedLab.loadScenario(path, loaded, &err), "load scenario JSON");
    check(nearf(loaded.state().rngState == evo.state().rngState ? 1.0f : 0.0f, 1.0f),
          "scenario round-trip preserves RNG/state");
    check(nearf(loaded.settings().humidity, evo.settings().humidity) &&
              loaded.settings().seed == evo.settings().seed,
          "scenario round-trip preserves settings/seed");
    check(loadedLab.regions().size() == lab.regions().size() &&
              loadedLab.checkpoints().size() == lab.checkpoints().size(),
          "scenario round-trip preserves regions/checkpoints");
    const auto loadedCross = loadedLab.sampleCrossSection(
        loaded.state(), 0.0f, 0.0f, 5000.0f, 8);
    check(loadedCross.size() == 8 && std::isfinite(loadedCross[3].temperatureC),
          "loaded scenario supports diagnostics");
    WeatherEvolution bad;
    WeatherLabModel badLab;
    const std::string badJson = R"({"format":"vkweatherlab","version":99})";
    check(!badLab.deserialize(badJson, bad, &err) && !err.empty(),
          "unsupported scenario version rejected cleanly");
    check(!badLab.deserialize("{not-json", bad, &err),
          "invalid JSON rejected");
    const std::string minimal =
        R"({"format":"vkweatherlab","version":1,"regions":[]})";
    WeatherEvolution minEvo;
    minEvo.configure(loadedDefaults);
    WeatherLabModel minLab;
    check(minLab.deserialize(minimal, minEvo, &err),
          "minimal scenario with optional fields loads");
    lab.setName("Storm Passage Test");
    check(lab.name() == "Storm Passage Test", "scenario name setter");
    std::string err2;
    const std::string pathName = "logs/weather-lab/cpu/lab_name.vkweatherlab";
    check(lab.saveScenario(pathName, evo, &err2), "save named scenario");
    WeatherEvolution namedEvo;
    namedEvo.configure(loadedDefaults);
    WeatherLabModel namedLab;
    check(namedLab.loadScenario(pathName, namedEvo, &err2) &&
              namedLab.name() == "Storm Passage Test",
          "scenario name persists through JSON");
    lab.resetAll();
    check(lab.regions().empty() && lab.checkpoints().empty() &&
              !lab.experiment(0).valid && !lab.experiment(1).valid,
          "reset clears lab state");
}

void testSourceContracts() {
    const std::string lab = readText("src/world/weather/WeatherLabModel.cpp");
    check(contains(lab, "applyForcing") &&
              contains(lab, "sampleAtmosphere") &&
              contains(lab, "sampleCrossSection") &&
              contains(lab, "captureCheckpoint") &&
              contains(lab, "restoreCheckpoint") &&
              contains(lab, "captureExperiment") &&
              contains(lab, "saveScenario") &&
              contains(lab, "deserialize"),
          "WeatherLabModel implements forcing/diagnostics/timeline/persistence");
    check(contains(lab, "\"vkweatherlab\"") &&
              contains(lab, "unsupported weather lab version"),
          "versioned weather lab JSON format");
    const std::string evo = readText("src/world/weather/WeatherEvolution.cpp");
    check(contains(evo, "forcingPressureHpa") &&
              contains(evo, "forcingConvection") &&
              contains(evo, "forcingPrecipitation"),
          "evolution consumes lab external forcing");
    const std::string ws = readText("src/world/weather/WeatherSystem.cpp");
    check(contains(ws, "cloudCoverageOverride_") &&
              contains(ws, "clouds.lowCoverage = cloudCoverageOverride_"),
          "WeatherSystem keeps headless cloud coverage override authoritative");
    check(contains(ws, "lab_.applyForcing") &&
              contains(ws, "lab_.serialize") &&
              contains(ws, "lab_.deserialize") &&
              contains(ws, "kSaveVersion = 10") &&
              contains(ws, "VULKAN_WEATHER_LAB") &&
              contains(ws, "VULKAN_WEATHER_LAB_LOAD") &&
              contains(ws, "VULKAN_WEATHER_LAB_SAVE"),
          "WeatherSystem integrates lab forcing, env capture hooks and bundle persistence");
    const std::string app = readText("src/app/MyApp.cpp");
    check(contains(app, "VULKAN_WEATHER_LAB") &&
              contains(app, "VULKAN_WEATHER_LAB_LOAD") &&
              contains(app, "VULKAN_WEATHER_LAB_SAVE"),
          "weather lab capture env hooks are whitelisted for persistent overrides");
    const std::string page = readText("src/ui/widgets/weather/WeatherPage.hpp");
    check(contains(page, "Lab"), "WeatherPage exposes Lab section");
    const std::string tabs = readText("src/ui/widgets/weather/WeatherTabs.cpp");
    check(contains(tabs, "void drawWeatherLabTab") &&
              contains(tabs, "InvisibleButton(\"##mapCanvas\"") &&
              contains(tabs, "worldToScreen") &&
              contains(tabs, "screenToWorld") &&
              contains(tabs, "Draw Front") &&
              contains(tabs, "Capture Checkpoint") &&
              contains(tabs, "Restore Last") &&
              contains(tabs, "Capture A") &&
              contains(tabs, "Capture B") &&
              contains(tabs, "Compare") &&
              contains(tabs, "sampleCrossSection") &&
              contains(tabs, "Save Scenario") &&
              contains(tabs, "Load Scenario"),
          "Weather Lab UI map/systems/timeline/compare/cross-section present");
    const std::string widget = readText("src/ui/widgets/weather/WeatherWidget.cpp");
    check(contains(widget, "Weather & Climate Lab") &&
              contains(widget, "drawWeatherLabTab"),
          "WeatherWidget routes Lab page");
    const std::string stateHdr =
        readText("src/world/weather/WeatherEvolutionState.hpp");
    check(contains(stateHdr, "forcingPressureHpa") &&
              contains(stateHdr, "forcingPrecipitation"),
          "forcing fields in evolution state");
}
} // namespace

int main() {
    testRegionsAndModel();
    testForcingEffects();
    testDiagnosticsAndReplay();
    testSourceContracts();
    std::printf("weather_lab_test: %d checks, %d failures\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
