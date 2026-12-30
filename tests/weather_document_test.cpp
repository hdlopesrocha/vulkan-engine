// CPU contract test for the `.vkweather` climate document format, built-in
// 19-profile library, validation/persistence and `.vkscene` weather references.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneDocumentLibrary.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/weather/document/WeatherDocument.hpp"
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

bool nearf(double a, double b, double eps = 1.0e-4) {
    return std::fabs(a - b) <= eps;
}

geojson::Value parsed(const std::string& text) {
    geojson::Value value;
    std::string error;
    if (!geojson::parse(text, value, error)) return geojson::Value{};
    return value;
}

std::string readText(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

double monthSum(const WeatherDocument& d, int firstMonth, int lastMonth) {
    double sum = 0.0;
    const int count = lastMonth >= firstMonth
                          ? lastMonth - firstMonth + 1
                          : 12 - firstMonth + 1 + lastMonth;
    for (int i = 0; i < count; ++i) {
        const int m = (firstMonth - 1 + i) % 12;
        sum += d.monthly[static_cast<size_t>(m)].precipitationMm;
    }
    return sum;
}

double annualPrecip(const WeatherDocument& d) {
    return monthSum(d, 1, 12);
}

float annualTempRange(const WeatherDocument& d) {
    float lo = 1.0e9f, hi = -1.0e9f;
    for (const MonthlyClimateSample& s : d.monthly) {
        lo = std::min(lo, s.averageTemperatureC);
        hi = std::max(hi, s.averageTemperatureC);
    }
    return hi - lo;
}

void testLibrary() {
    WeatherDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "built-in .vkweather library loads: " + error);
    check(library.documents().size() == 19,
          "19 built-in climate profiles loaded");
    const std::set<std::string> expected = {
        "mediterranean", "mediterranean-mild", "western-europe-oceanic",
        "central-europe-continental", "nordic-subarctic",
        "tropical-rainforest", "tropical-monsoon", "tropical-savanna",
        "indian-monsoon", "indian-semiarid", "east-asian-monsoon",
        "east-asian-humid-subtropical", "congo-equatorial", "african-sahel",
        "saharan-desert", "east-african-highlands", "cold-steppe",
        "alpine-highland", "polar-tundra"};
    std::set<std::string> loadedIds;
    for (const WeatherDocument& document : library.documents()) {
        const std::string id = document.metadata.id;
        loadedIds.insert(id);
        std::string validationError;
        check(document.validate(&validationError),
              "profile validates: " + id + " " + validationError);
        check(!document.metadata.name.empty() &&
                  !document.metadata.description.empty() &&
                  !document.metadata.classificationCodes.empty() &&
                  !document.metadata.regions.empty() &&
                  !document.metadata.humidityCharacteristics.empty() &&
                  !document.metadata.characteristics.empty(),
              "metadata complete: " + id);
        check(document.monthly.size() == 12, "12 monthly samples: " + id);
        bool monthsOrdered = true;
        for (int i = 0; i < 12; ++i)
            if (document.monthly[static_cast<size_t>(i)].month != i + 1)
                monthsOrdered = false;
        check(monthsOrdered, "months 1..12 ordered: " + id);
        check(!document.seasonalPhases.empty(), "seasonal phases present: " + id);
        check(!document.seasonalPalettes.empty(), "seasonal palettes present: " + id);
        for (const WeatherSeasonalPhase& phase : document.seasonalPhases) {
            check(document.findPalette(phase.paletteName) != nullptr,
                  "phase palette resolves: " + id + "/" + phase.name);
            const WeatherDistribution& dist = document.distributionFor(phase);
            check(dist.probabilitySum() > 0.0f,
                  "phase distribution non-zero: " + id + "/" + phase.name);
        }
        check(document.weatherDistribution.probabilitySum() > 0.0f,
              "global distribution non-zero: " + id);
        check(document.dailyCycle.size() == 8, "8 daily cycle samples: " + id);
        bool ordered = true;
        for (size_t i = 1; i < document.dailyCycle.size(); ++i)
            if (document.dailyCycle[i].hour <= document.dailyCycle[i - 1].hour)
                ordered = false;
        check(ordered, "daily cycle ordered: " + id);
        check(document.findPhase(6, 21) != nullptr ||
                  document.findPhase(1, 15) != nullptr,
              "date resolves to a phase: " + id);
        const std::string text = document.serialize();
        for (const char* group : {"\"sun\"", "\"sky\"", "\"night\"", "\"stars\"",
                                  "\"moon\"", "\"aurora\"", "\"clouds\"",
                                  "\"fog\"", "\"water\"", "\"wind\"",
                                  "\"foliage\"", "\"snow\"", "\"dust\""}) {
            check(text.find(group) != std::string::npos,
                  std::string("palette group serialized: ") + group + " (" + id + ")");
        }
        WeatherDocument roundtrip;
        std::string parseError;
        check(roundtrip.deserialize(text, &parseError),
              "profile round-trips: " + id + " " + parseError);
        check(roundtrip.serialize() == text,
              "canonical serialization stable: " + id);
        check(roundtrip.contentHash() == document.contentHash(),
              "content hash stable: " + id);
        check(roundtrip.seasonalPalettes.size() == document.seasonalPalettes.size(),
              "palette count round-trips: " + id);
        for (const auto& [name, palette] : document.seasonalPalettes) {
            const weather::State* restored = roundtrip.findPalette(name);
            check(restored != nullptr &&
                      documentJsonEqual(weatherStateToJson(*restored), weatherStateToJson(palette)),
                  "palette values round-trip: " + id + "/" + name);
        }
    }
    check(loadedIds == expected, "expected 19 profile ids exactly");
    check(library.findById("mediterranean") != nullptr, "findById mediterranean");
    check(library.findById("missing-climate") == nullptr, "findById missing is null");
    check(library.findByFilename("mediterranean.vkweather") != nullptr,
          "findByFilename exact filename");
    check(library.findByFilename("mediterranean") != nullptr,
          "findByFilename stem");
    check(library.findByPath("assets/weather/indian-monsoon.vkweather") != nullptr,
          "findByPath resolves filename");
    check(library.filenames().size() == library.documents().size(),
          "library filenames parallel documents");
    bool sorted = true;
    for (size_t i = 1; i < library.filenames().size(); ++i)
        if (library.filenames()[i] < library.filenames()[i - 1]) sorted = false;
    check(sorted, "library discovery is sorted by filename");

    // Resolve a reference through the library.
    WeatherProfileReference ref = WeatherProfileReference::mediterraneanDefault();
    WeatherDocument resolvedDoc;
    std::string resolvedPath;
    check(library.resolveReference(ref, "assets/scenes", resolvedDoc,
                                   &resolvedPath, &error),
          "default Mediterranean reference resolves: " + error);
    check(resolvedDoc.metadata.id == "mediterranean", "resolved profile id");
    check(resolvedPath.find("mediterranean.vkweather") != std::string::npos,
          "resolved profile path points at mediterranean.vkweather");
    ref.profileId = "saharan-desert";
    ref.path = "../weather/saharan-desert.vkweather";
    check(library.resolveReference(ref, "assets/scenes", resolvedDoc, nullptr, &error),
          "saharan reference resolves from assets/scenes");
    check(resolvedDoc.metadata.id == "saharan-desert", "resolved sahara id");
}

void testClimateDifferences() {
    WeatherDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "library loads for climate comparisons");
    const WeatherDocument* med = library.findById("mediterranean");
    const WeatherDocument* indian = library.findById("indian-monsoon");
    const WeatherDocument* sahara = library.findById("saharan-desert");
    const WeatherDocument* congo = library.findById("congo-equatorial");
    const WeatherDocument* nordic = library.findById("nordic-subarctic");
    const WeatherDocument* oceanic = library.findById("western-europe-oceanic");
    const WeatherDocument* polar = library.findById("polar-tundra");
    const WeatherDocument* alpine = library.findById("alpine-highland");
    check(med && indian && sahara && congo && nordic && oceanic && polar && alpine,
          "comparison profiles present");
    if (!med || !indian || !sahara || !congo || !nordic || !oceanic ||
        !polar || !alpine)
        return;
    check(monthSum(*med, 6, 8) < monthSum(*med, 11, 1),
          "mediterranean summer drier than winter");
    check(monthSum(*med, 6, 8) < 30.0, "mediterranean summer drought");
    check(monthSum(*indian, 6, 9) > 3.0 * monthSum(*indian, 1, 3),
          "indian monsoon rainfall exceeds dry winter");
    check(indian->monthly[4].averageTemperatureC >
              indian->monthly[11].averageTemperatureC,
          "indian pre-monsoon hotter than winter");
    check(annualPrecip(*sahara) < 150.0, "sahara very low precipitation");
    double saharaHumidity = 0.0;
    for (const MonthlyClimateSample& s : sahara->monthly)
        saharaHumidity += s.relativeHumidity;
    check(saharaHumidity / 12.0 < 0.35, "sahara dry atmosphere");
    check(sahara->monthly[6].maxTemperatureC -
              sahara->monthly[6].minTemperatureC > 20.0f,
          "sahara large day/night temperature range");
    double congoHumidity = 0.0;
    for (const MonthlyClimateSample& s : congo->monthly)
        congoHumidity += s.relativeHumidity;
    check(congoHumidity / 12.0 > 0.80, "congo high humidity");
    check(annualTempRange(*congo) < 4.0f,
          "congo small annual temperature variation");
    check(annualPrecip(*congo) > 1500.0, "congo frequent rainfall");
    check(annualTempRange(*nordic) > 20.0f, "nordic seasonal contrast");
    double nordicSnow = 0.0;
    for (const MonthlyClimateSample& s : nordic->monthly)
        nordicSnow += s.snowProbability;
    check(nordicSnow / 12.0 > 0.25, "nordic snow/frost season");
    double oceanicLightest = 1e9, oceanicHeaviest = 0.0;
    for (const MonthlyClimateSample& s : oceanic->monthly) {
        oceanicLightest = std::min(oceanicLightest, static_cast<double>(s.precipitationMm));
        oceanicHeaviest = std::max(oceanicHeaviest, static_cast<double>(s.precipitationMm));
    }
    check(oceanicHeaviest / std::max(oceanicLightest, 1.0) < 2.0,
          "oceanic rainfall is relatively distributed through the year");
    check(nordic->metadata.classificationCodes[0] == "Dfc", "nordic Dfc");
    check(sahara->metadata.classificationCodes[0] == "BWh", "sahara BWh");
    check(indian->metadata.classificationCodes[0] == "Am", "indian monsoon Am");
    check(nordic->aurora.propensity > sahara->aurora.propensity &&
              nordic->aurora.propensity > med->aurora.propensity &&
              polar->aurora.propensity > alpine->aurora.propensity,
          "aurora suitability ordering high-latitude > alpine > low-latitude");
    check(med->aurora.propensity < 0.1f && sahara->aurora.propensity < 0.1f,
          "mediterranean/sahara aurora rarity");
}

} // namespace

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    documentJsonSetMember(object, key, v);
}

void testValidationAndPersistence() {
    namespace fs = std::filesystem;
    WeatherDocumentLibrary library;
    std::string error;
    check(library.loadBuiltins(&error), "library loads for validation");
    const WeatherDocument* med = library.findById("mediterranean");
    check(med != nullptr, "mediterranean available");
    if (!med) return;
    const std::string original = med->serialize();
    geojson::Value root;
    std::string parseError;
    check(geojson::parse(original, root, parseError), "parsed base profile");

    auto rejects = [&](geojson::Value mutated, const std::string& what,
                       const std::string& expectFragment = {}) {
        WeatherDocument document;
        std::string errorText;
        const bool ok = document.deserialize(documentJsonString(mutated), &errorText);
        check(!ok, what);
        if (!ok && !expectFragment.empty())
            check(errorText.find(expectFragment) != std::string::npos,
                  what + " error mentions " + expectFragment);
    };

    {
        geojson::Value future = root;
        setNumber(future, "version", 2);
        rejects(future, "future weather version rejected", "newer");
    }
    {
        geojson::Value badFormat = root;
        geojson::Value format;
        format.type = geojson::Value::Type::String;
        format.string = "other-weather";
        documentJsonSetMember(badFormat, "format", format);
        rejects(badFormat, "unknown weather format rejected");
    }
    {
        WeatherDocument bad;
        check(!bad.deserialize("{not json", &error), "malformed weather JSON rejected");
    }
    {
        geojson::Value missingMeta = root;
        missingMeta.object.erase(
            std::remove_if(missingMeta.object.begin(), missingMeta.object.end(),
                           [](const auto& kv) { return kv.first == "metadata"; }),
            missingMeta.object.end());
        rejects(missingMeta, "missing metadata rejected", "metadata");
    }
    {
        geojson::Value badMeta = root;
        geojson::Value* meta = documentJsonMutableMember(badMeta, "metadata");
        if (meta) {
            geojson::Value id;
            id.type = geojson::Value::Type::String;
            id.string = "";
            documentJsonSetMember(*meta, "id", id);
        }
        rejects(badMeta, "empty profile id rejected", "id");
    }
    {
        geojson::Value badMonthly = root;
        geojson::Value* climate = documentJsonMutableMember(badMonthly, "climate");
        if (climate) {
            geojson::Value* monthly = documentJsonMutableMember(*climate, "monthly");
            if (monthly && monthly->isArray() && !monthly->array.empty())
                monthly->array.pop_back();
        }
        rejects(badMonthly, "monthly count != 12 rejected", "12");
    }
    {
        geojson::Value badTemp = root;
        geojson::Value* climate = documentJsonMutableMember(badTemp, "climate");
        if (climate) {
            geojson::Value* monthly = documentJsonMutableMember(*climate, "monthly");
            if (monthly && monthly->isArray() && !monthly->array.empty()) {
                setNumber(monthly->array[0], "minTemperatureC", 99.0);
            }
        }
        rejects(badTemp, "invalid monthly temperature ordering rejected",
                "ordering");
    }
    {
        geojson::Value badHumidity = root;
        geojson::Value* climate = documentJsonMutableMember(badHumidity, "climate");
        if (climate) {
            geojson::Value* monthly = documentJsonMutableMember(*climate, "monthly");
            if (monthly && monthly->isArray() && !monthly->array.empty())
                setNumber(monthly->array[0], "relativeHumidity", 1.5);
        }
        rejects(badHumidity, "invalid monthly humidity rejected", "relativeHumidity");
    }
    {
        geojson::Value badPrecip = root;
        geojson::Value* climate = documentJsonMutableMember(badPrecip, "climate");
        if (climate) {
            geojson::Value* monthly = documentJsonMutableMember(*climate, "monthly");
            if (monthly && monthly->isArray() && !monthly->array.empty())
                setNumber(monthly->array[0], "precipitationMm", -4.0);
        }
        rejects(badPrecip, "negative monthly precipitation rejected", "precipitation");
    }
    {
        geojson::Value badDaily = root;
        geojson::Value* daily = documentJsonMutableMember(badDaily, "dailyCycle");
        if (daily && daily->isArray() && daily->array.size() > 2)
            setNumber(daily->array[2], "hour", 1.0);
        rejects(badDaily, "unordered daily cycle rejected", "ordered");
    }
    {
        geojson::Value badDist = root;
        geojson::Value* dist = documentJsonMutableMember(badDist, "weatherDistribution");
        if (dist) {
            geojson::Value* presets = documentJsonMutableMember(*dist, "presets");
            if (presets) setNumber(*presets, "Clear", -1.0);
        }
        rejects(badDist, "negative preset probability rejected", "probability");
    }
    {
        geojson::Value badPhases = root;
        geojson::Value* calendar = documentJsonMutableMember(badPhases, "calendar");
        if (calendar) {
            geojson::Value* phases = documentJsonMutableMember(*calendar, "seasonalPhases");
            if (phases && phases->isArray() && !phases->array.empty()) {
                geojson::Value* phase = documentJsonMutableMember(phases->array[0], "palette");
                geojson::Value missing;
                missing.type = geojson::Value::Type::String;
                missing.string = "Missing Palette";
                if (phase) *phase = missing;
            }
        }
        rejects(badPhases, "missing seasonal palette reference rejected", "palette");
    }
    {
        geojson::Value badAurora = root;
        geojson::Value* aurora = documentJsonMutableMember(badAurora, "aurora");
        if (aurora) {
            setNumber(*aurora, "propensity", 2.0);
        }
        rejects(badAurora, "invalid aurora propensity rejected", "propensity");
    }
    {
        geojson::Value badAstronomy = root;
        geojson::Value* astronomy = documentJsonMutableMember(badAstronomy, "astronomy");
        if (astronomy) {
            geojson::Value* artistic =
                documentJsonMutableMember(*astronomy, "artisticOverride");
            if (artistic) setNumber(*artistic, "daylightHours", 30.0);
        }
        rejects(badAstronomy, "invalid artistic daylight override rejected",
                "DaylightHours");
    }
    {
        geojson::Value badSimulation = root;
        geojson::Value* simulation = documentJsonMutableMember(badSimulation, "simulation");
        if (simulation) setNumber(*simulation, "fixedStepSeconds", 0.0);
        rejects(badSimulation, "invalid profile simulation rejected", "fixedStepSeconds");
    }
    {
        geojson::Value unknown = root;
        geojson::Value extra;
        extra.type = geojson::Value::Type::Object;
        geojson::Value note;
        note.type = geojson::Value::Type::String;
        note.string = "keep-this-extension";
        documentJsonSetMember(extra, "note", note);
        documentJsonSetMember(unknown, "vendorWeatherExtension", extra);
        WeatherDocument document;
        std::string docError;
        check(document.deserialize(documentJsonString(unknown), &docError),
              "unknown top-level weather field accepted: " + docError);
        check(document.serialize().find("keep-this-extension") != std::string::npos,
              "unknown weather field preserved on export");
        check(document.contentHash() != med->contentHash(),
              "unknown weather field changes content hash");
    }

    // Atomic save/load and missing files.
    const fs::path base = fs::path("logs/vkweather/weather-document-test");
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base, ec);
    const fs::path file = base / "mediterranean-copy.vkweather";
    check(med->saveToFile(file.string(), &error), "weather document atomic save: " + error);
    check(fs::is_regular_file(file, ec), "saved weather file exists");
    check(!fs::exists(file.string() + ".tmp", ec), "atomic save leaves no temp file");
    WeatherDocument loaded;
    check(loaded.loadFromFile(file.string(), &error),
          "weather document loadFromFile: " + error);
    check(loaded.serialize() == med->serialize(), "file round-trip canonical");
    check(fs::file_size(file, ec) > 100, "weather file readable");
    const std::string saved = readText(file.string());
    check(!saved.empty() && saved.back() == '\n', "saved weather file ends with newline");
    check(!loaded.loadFromFile((base / "missing.vkweather").string(), &error) &&
              error.find("cannot open") != std::string::npos,
          "missing weather file reports error");

    // Duplicate IDs are rejected by the library.
    const fs::path libDir = base / "duplicate-library";
    fs::create_directories(libDir, ec);
    fs::copy_file(file, libDir / "a.vkweather", fs::copy_options::overwrite_existing, ec);
    fs::copy_file(file, libDir / "b.vkweather", fs::copy_options::overwrite_existing, ec);
    WeatherDocumentLibrary duplicates;
    check(!duplicates.loadDirectory(libDir.string(), &error) &&
              error.find("duplicate") != std::string::npos,
          "duplicate climate IDs rejected by library");
    WeatherDocumentLibrary missingDir;
    check(!missingDir.loadDirectory((base / "no-such-dir").string(), &error),
          "missing weather library directory rejected");
    const fs::path emptyDir = base / "empty-library";
    fs::create_directories(emptyDir, ec);
    check(missingDir.loadDirectory(emptyDir.string(), &error) &&
              missingDir.empty(),
          "empty weather directory loads with zero profiles");
    const fs::path singleDir = base / "single-library";
    fs::create_directories(singleDir, ec);
    fs::copy_file(file, singleDir / "mediterranean-copy.vkweather",
                  fs::copy_options::overwrite_existing, ec);
    const char* oldLibrary = std::getenv("VULKAN_WEATHER_LIBRARY");
    std::string oldLibraryValue = oldLibrary ? oldLibrary : "";
    setenv("VULKAN_WEATHER_LIBRARY", singleDir.string().c_str(), 1);
    check(WeatherDocumentLibrary::findBuiltinDirectory() == singleDir.string(),
          "VULKAN_WEATHER_LIBRARY overrides built-in directory");
    WeatherDocumentLibrary overrideLibrary;
    check(overrideLibrary.loadBuiltins(&error) &&
              overrideLibrary.documents().size() == 1,
          "library loads from VULKAN_WEATHER_LIBRARY override");
    if (oldLibrary) setenv("VULKAN_WEATHER_LIBRARY", oldLibraryValue.c_str(), 1);
    else unsetenv("VULKAN_WEATHER_LIBRARY");
    fs::remove_all(base, ec);
}

void testSceneWeatherIntegration() {
    namespace fs = std::filesystem;
    SceneDocumentLibrary scenes;
    std::string error;
    check(scenes.loadBuiltins(&error), "scene document library loads: " + error);
    check(scenes.documents().size() >= 45,
          "at least 45 built-in scenes loaded (" +
              std::to_string(scenes.documents().size()) + ")");
    bool allDefaultClimate = true;
    bool showcaseDriverDisabled = false;
    for (const SceneDocument& document : scenes.documents()) {
        if (document.sceneType == "brush-showcase") {
            showcaseDriverDisabled =
                document.weatherProfile.profileId == "mediterranean" &&
                !document.weatherProfile.enabled &&
                nearf(document.weatherSimulation.dayDurationMinutes, 24.0) &&
                nearf(document.weatherSimulation.simulationSpeed, 1.0);
            continue;
        }
        if (document.weatherProfile.profileId != "mediterranean" ||
            !document.weatherProfile.enabled ||
            !nearf(document.weatherSimulation.dayDurationMinutes, 24.0) ||
            !nearf(document.weatherSimulation.simulationSpeed, 1.0))
            allDefaultClimate = false;
    }
    check(allDefaultClimate,
          "all existing built-in scenes except brush-showcase default to Mediterranean and 24-minute day");
    check(showcaseDriverDisabled,
          "brush-showcase keeps Mediterranean config but disables the weather-profile driver for explicit tracks");

    SceneDocument custom;
    custom.name = "Weather Scene";
    custom.sceneType = "empty";
    custom.sceneName = "Weather Scene";
    custom.weatherProfile.path = "assets/weather/mediterranean.vkweather";
    custom.weatherProfile.profileId = "mediterranean";
    custom.weatherProfile.enabled = true;
    custom.weatherProfile.autoAdvance = true;
    custom.weatherSimulation.dayDurationMinutes = 12.0f;
    custom.weatherSimulation.simulationSpeed = 2.0f;
    custom.weatherSimulation.seed = 987654321ull;
    custom.weatherSimulation.startYear = 2027;
    custom.weatherSimulation.startMonth = 3;
    custom.weatherSimulation.startDay = 14;
    custom.weatherSimulation.startHour = 9.5;
    check(custom.validate(&error), "custom scene with weather fields validates: " + error);
    const std::string customText = custom.serialize();
    check(customText.find("\"weatherProfile\"") != std::string::npos,
          "scene serialization includes weatherProfile");
    check(customText.find("\"weatherSimulation\"") != std::string::npos,
          "scene serialization includes weatherSimulation");
    SceneDocument customLoaded;
    check(customLoaded.deserialize(customText, &error),
          "custom scene weather fields round-trip: " + error);
    check(customLoaded.weatherProfile.path == custom.weatherProfile.path &&
              customLoaded.weatherProfile.profileId == "mediterranean",
          "weather profile reference survives serialization");
    check(nearf(customLoaded.weatherSimulation.dayDurationMinutes, 12.0) &&
              nearf(customLoaded.weatherSimulation.simulationSpeed, 2.0) &&
              customLoaded.weatherSimulation.seed == 987654321ull &&
              customLoaded.weatherSimulation.startYear == 2027 &&
              customLoaded.weatherSimulation.startMonth == 3 &&
              customLoaded.weatherSimulation.startDay == 14 &&
              nearf(customLoaded.weatherSimulation.startHour, 9.5),
          "weather simulation configuration survives serialization");
    check(customLoaded.serialize() == customText, "custom scene canonical round-trip");

    SceneDocument legacy;
    const std::string minimalScene =
        "{\"format\":\"vulkan-scene\",\"version\":1,"
        "\"sceneType\":\"empty\",\"sceneName\":\"LegacyScene\"}";
    check(legacy.deserialize(minimalScene, &error),
          "legacy .vkscene without weather fields loads: " + error);
    check(legacy.weatherProfile.profileId == "mediterranean" &&
              nearf(legacy.weatherSimulation.dayDurationMinutes, 24.0),
          "legacy .vkscene receives Mediterranean/24-minute defaults");

    SceneDocument beforeWeatherChange = custom;
    beforeWeatherChange.weatherProfile.profileId = "indian-monsoon";
    beforeWeatherChange.weatherProfile.path = "assets/weather/indian-monsoon.vkweather";
    beforeWeatherChange.weatherSimulation.dayDurationMinutes = 48.0f;
    geojson::Value a = parsed(custom.serialize());
    geojson::Value b = parsed(beforeWeatherChange.serialize());
    auto sameField = [&](const char* key) {
        const geojson::Value* va = documentJsonMember(a, key);
        const geojson::Value* vb = documentJsonMember(b, key);
        return va && vb && documentJsonEqual(*va, *vb);
    };
    check(sameField("sceneConfiguration") && sameField("sceneType") &&
              sameField("camera") && sameField("lights") &&
              sameField("materials") && sameField("objects") &&
              sameField("dynamicLayers"),
          "weather profile/duration changes never modify scene geometry/camera/lights/materials");

    // Invalid weather simulation values are rejected.
    SceneDocument badDuration = custom;
    badDuration.weatherSimulation.dayDurationMinutes = 0.0f;
    check(!badDuration.validate(&error), "zero day duration rejected");
    badDuration.weatherSimulation.dayDurationMinutes = 2000.0f;
    check(!badDuration.validate(&error), "out-of-range day duration rejected");
    SceneDocument badSpeed = custom;
    badSpeed.weatherSimulation.simulationSpeed = -1.0f;
    check(!badSpeed.validate(&error), "negative simulation speed rejected");
    SceneDocument badRef = custom;
    badRef.weatherProfile.path.clear();
    check(!badRef.validate(&error), "enabled empty weather profile path rejected");

    // Save/load and portable export with weather dependency.
    const fs::path base = fs::path("logs/vkweather/scene-weather-test");
    std::error_code ec;
    fs::remove_all(base, ec);
    fs::create_directories(base, ec);
    const fs::path sceneFile = base / "weather-scene.vkscene";
    check(custom.saveToFile(sceneFile.string(), &error),
          "scene with weather profile saves: " + error);
    SceneDocument reopened;
    check(reopened.loadFromFile(sceneFile.string(), &error),
          "scene with weather profile loads: " + error);
    check(reopened.weatherSimulation.seed == 987654321ull,
          "scene file preserves simulation seed");
    const fs::path packageDir = base / "package";
    std::string exportedScenePath;
    check(custom.exportPortable(packageDir.string(), "", &exportedScenePath, &error),
          "portable scene export includes weather dependency: " + error);
    check(fs::is_regular_file(packageDir / "assets" / "weather" /
                                  "mediterranean.vkweather", ec),
          "portable package contains referenced .vkweather");
    check(readText(exportedScenePath).find("assets/weather/mediterranean.vkweather") !=
              std::string::npos,
          "portable scene rewrites weather profile path");
    SceneDocument packageLoaded;
    check(packageLoaded.loadFromFile(exportedScenePath, &error),
          "portable scene package loads with weather dependency: " + error);
    check(nearf(packageLoaded.weatherSimulation.dayDurationMinutes, 12.0) &&
              packageLoaded.weatherProfile.profileId == "mediterranean",
          "portable package preserves weather settings/reference");

    // Missing profile dependency is rejected with actionable error.
    SceneDocument missing = custom;
    missing.weatherProfile.path = "assets/weather/missing-climate.vkweather";
    missing.weatherProfile.profileId = "missing-climate";
    const fs::path missingScene = base / "missing-weather.vkscene";
    check(missing.saveToFile(missingScene.string(), &error),
          "scene with unresolved weather reference saves as pure document");
    SceneDocument missingLoaded;
    check(!missingLoaded.loadFromFile(missingScene.string(), &error) &&
              error.find("weather profile dependency not found") != std::string::npos,
          "missing weather profile reference fails with actionable error");
    check(!missing.exportReferenced((base / "missing-ref.vkscene").string(), "",
                                    &error),
          "referenced export rejects missing weather profile");
    WeatherDocumentLibrary library;
    library.loadBuiltins(&error);
    WeatherDocument resolved;
    check(!library.resolveReference(missing.weatherProfile, base.string(),
                                    resolved, nullptr, &error) &&
              error.find("not found") != std::string::npos,
          "library reports missing weather reference");

    // All built-in scene documents can resolve their default weather profile.
    for (const SceneDocument& document : scenes.documents()) {
        check(document.validateWeatherProfileAvailability(
                  "assets/scenes", &error, nullptr),
              "built-in scene weather profile resolves: " + document.sceneType +
                  " " + error);
    }
    fs::remove_all(base, ec);
}

int main() {
    testLibrary();
    testClimateDifferences();
    testValidationAndPersistence();
    testSceneWeatherIntegration();
    std::printf("weather document test: %d checks, %d failure(s)\n",
                gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
