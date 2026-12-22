#include "src/world/weather/document/WeatherDocument.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/io/DocumentJson.hpp"
#include "src/world/weather/document/WeatherStateJson.hpp"
#include "src/world/weather/document/WeatherSimulationConfig.hpp"
#include "src/world/weather/WeatherSeason.hpp"

namespace {

bool knownTopLevelKey(const std::string& key) {
    static const std::set<std::string> keys = {
        "format", "version", "metadata", "climate", "calendar",
        "seasonalPalettes", "weatherDistribution", "weatherEvents",
        "dailyCycle", "astronomy", "aurora", "simulation"};
    return keys.count(key) != 0;
}
uint64_t fnv(uint64_t h, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) { h ^= bytes[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t fnvString(uint64_t h, const std::string& text) {
    h = fnv(h, text.data(), text.size());
    const unsigned char sep = 0xffu;
    return fnv(h, &sep, 1u);
}
bool forbiddenLookup(const geojson::Value& value,
                     const std::set<std::string>& keys, std::string& found) {
    if (value.isObject()) {
        for (const auto& [name, child] : value.object) {
            if (keys.count(name)) { found = name; return true; }
            if (forbiddenLookup(child, keys, found)) return true;
        }
    } else if (value.isArray()) {
        for (const geojson::Value& child : value.array)
            if (forbiddenLookup(child, keys, found)) return true;
    }
    return false;
}
} // namespace

WeatherDocument::WeatherDocument() {
    for (int i = 0; i < 12; ++i) monthly[static_cast<size_t>(i)].month = i + 1;
    extraFields.type = geojson::Value::Type::Object;
    seasonalPhases.push_back([&] {
        WeatherSeasonalPhase phase;
        phase.name = "All Year";
        phase.type = WeatherSeasonPhaseType::Transition;
        phase.startMonth = 1; phase.startDay = 1;
        phase.endMonth = 12; phase.endDay = 31;
        phase.paletteName = "All Year";
        return phase;
    }());
    seasonalPalettes["All Year"] = weather::builtInSeasonState(weather::Season::Summer);
    dailyCycle = {
        {DailyCyclePhase::Night, 0.0f, -3.0f, 0.08f, 0.80f, 0.0f, 0.60f},
        {DailyCyclePhase::Dawn, 5.5f, -2.0f, 0.06f, 0.80f, 0.0f, 0.60f},
        {DailyCyclePhase::EarlyMorning, 7.0f, -1.0f, 0.02f, 0.90f, 0.0f, 0.70f},
        {DailyCyclePhase::Morning, 9.5f, 1.0f, -0.02f, 1.00f, 0.0f, 0.85f},
        {DailyCyclePhase::Noon, 12.5f, 3.0f, -0.06f, 1.10f, 0.0f, 1.00f},
        {DailyCyclePhase::Afternoon, 15.5f, 4.0f, -0.08f, 1.15f, 0.0f, 1.05f},
        {DailyCyclePhase::Sunset, 19.0f, 0.0f, 0.02f, 0.90f, 0.0f, 0.80f},
        {DailyCyclePhase::Evening, 21.5f, -2.0f, 0.05f, 0.85f, 0.0f, 0.65f}};
}

bool WeatherDocument::validate(std::string* error,
                               std::vector<std::string>* warnings) const {
    (void)warnings;
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (formatVersion != kFormatVersion)
        return fail("weather document version unsupported");
    std::string metadataError;
    if (!metadata.validate(&metadataError))
        return fail("metadata: " + metadataError);
    for (int i = 0; i < 12; ++i) {
        const MonthlyClimateSample& sample = monthly[static_cast<size_t>(i)];
        if (sample.month != i + 1)
            return fail("climate.monthly must contain months 1..12 in order");
        std::string sampleError;
        if (!sample.validate(&sampleError))
            return fail("climate.monthly[" + std::to_string(i) + "]: " + sampleError);
    }
    if (!WeatherSimulationConfig::isLeapYear(defaultYear) &&
        defaultMonth == 2 && defaultDay == 29)
        return fail("calendar default date is invalid");
    if (defaultYear < 1 || defaultYear > 9999 || defaultMonth < 1 ||
        defaultMonth > 12 || defaultDay < 1 ||
        defaultDay > WeatherSimulationConfig::daysInMonth(defaultYear, defaultMonth))
        return fail("calendar default date is invalid");
    if (!std::isfinite(defaultHour) || defaultHour < 0.0 || defaultHour >= 24.0)
        return fail("calendar defaultHour must be in [0,24)");
    if (seasonalPhases.empty())
        return fail("calendar.seasonalPhases must not be empty");
    std::set<std::string> phaseNames;
    for (size_t i = 0; i < seasonalPhases.size(); ++i) {
        const WeatherSeasonalPhase& phase = seasonalPhases[i];
        std::string phaseError;
        if (!phase.validate(&phaseError))
            return fail("calendar.seasonalPhases[" + std::to_string(i) + "]: " +
                        phaseError);
        if (!phaseNames.insert(phase.name).second)
            return fail("duplicate seasonal phase name: " + phase.name);
        if (!seasonalPalettes.count(phase.paletteName))
            return fail("seasonal phase '" + phase.name +
                        "' references missing palette '" + phase.paletteName + "'");
    }
    if (seasonalPalettes.empty())
        return fail("seasonalPalettes must not be empty");
    for (const auto& [name, palette] : seasonalPalettes) {
        (void)name;
        std::string paletteError;
        if (!weatherStateValidate(palette, &paletteError))
            return fail("seasonalPalettes: " + paletteError);
    }
    std::string distributionError;
    if (!weatherDistribution.validate(&distributionError))
        return fail("weatherDistribution: " + distributionError);
    for (size_t i = 0; i < weatherEvents.size(); ++i) {
        std::string eventError;
        if (!weatherEvents[i].validate(&eventError))
            return fail("weatherEvents[" + std::to_string(i) + "]: " + eventError);
    }
    if (dailyCycle.size() < 2 || dailyCycle.size() > 24)
        return fail("dailyCycle must contain 2..24 ordered samples");
    for (size_t i = 0; i < dailyCycle.size(); ++i) {
        std::string sampleError;
        if (!dailyCycle[i].validate(&sampleError))
            return fail("dailyCycle[" + std::to_string(i) + "]: " + sampleError);
        if (i > 0 && dailyCycle[i].hour <= dailyCycle[i - 1].hour)
            return fail("dailyCycle samples must be ordered by increasing hour");
    }
    std::string astronomyError;
    if (!astronomy.validate(&astronomyError))
        return fail("astronomy: " + astronomyError);
    std::string auroraError;
    if (!aurora.validate(&auroraError))
        return fail("aurora: " + auroraError);
    std::string simulationError;
    if (!simulation.validate(&simulationError))
        return fail("simulation: " + simulationError);
    std::string found;
    const geojson::Value* extras = &extraFields;
    if (forbiddenLookup(*extras, {"octree", "nodes", "children", "topology",
                                  "gpu_cache", "vulkan_buffer", "sdf_array",
                                  "cached_geometry", "mesh_cache"}, found))
        return fail("weather document contains forbidden generated state: " + found);
    return true;
}

std::string WeatherDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string(kFormatIdentifier);
    w.key("version"); w.integer(formatVersion);
    w.key("metadata"); documentJsonWrite(w, metadata.toJson());
    w.key("climate");
    w.beginObject();
    w.key("monthly");
    w.beginArray();
    for (const MonthlyClimateSample& sample : monthly)
        documentJsonWrite(w, sample.toJson());
    w.endArray();
    w.endObject();
    w.key("calendar");
    w.beginObject();
    w.key("defaultYear"); w.integer(defaultYear);
    w.key("defaultMonth"); w.integer(defaultMonth);
    w.key("defaultDay"); w.integer(defaultDay);
    w.key("defaultHour"); w.number(defaultHour);
    w.key("seasonalPhases");
    w.beginArray();
    for (const WeatherSeasonalPhase& phase : seasonalPhases)
        documentJsonWrite(w, phase.toJson());
    w.endArray();
    w.endObject();
    w.key("seasonalPalettes");
    w.beginObject();
    for (const auto& [name, palette] : seasonalPalettes) {
        w.key(name); documentJsonWrite(w, weatherStateToJson(palette));
    }
    w.endObject();
    w.key("weatherDistribution"); documentJsonWrite(w, weatherDistribution.toJson());
    w.key("weatherEvents");
    w.beginArray();
    for (const WeatherEventDefinition& event : weatherEvents)
        documentJsonWrite(w, event.toJson());
    w.endArray();
    w.key("dailyCycle");
    w.beginArray();
    for (const DailyCycleSample& sample : dailyCycle)
        documentJsonWrite(w, sample.toJson());
    w.endArray();
    w.key("astronomy"); documentJsonWrite(w, astronomy.toJson());
    w.key("aurora"); documentJsonWrite(w, aurora.toJson());
    w.key("simulation"); documentJsonWrite(w, simulation.toJson());
    if (extraFields.isObject()) {
        for (const auto& [key, value] : extraFields.object) {
            if (knownTopLevelKey(key)) continue;
            w.key(key); documentJsonWrite(w, value);
        }
    }
    w.endObject();
    return w.str();
}

bool WeatherDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "weather document root must be a JSON object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized weather format: " +
                            (format.empty() ? std::string("<missing>") : format);
        return false;
    }
    int sourceVersion = kFormatVersion;
    if (const geojson::Value* version = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*version) || version->number < 1.0 ||
            std::floor(version->number) != version->number) {
            if (error) *error = "weather version is invalid";
            return false;
        }
        sourceVersion = static_cast<int>(version->number);
    }
    if (sourceVersion > kFormatVersion) {
        if (error) *error = "weather version " + std::to_string(sourceVersion) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    WeatherDocument loaded;
    loaded.formatVersion = kFormatVersion;
    // Reset default sample collections before parsing the authored arrays.
    loaded.seasonalPhases.clear();
    loaded.seasonalPalettes.clear();
    loaded.weatherEvents.clear();
    loaded.dailyCycle.clear();
    if (const geojson::Value* meta = documentJsonMember(root, "metadata")) {
        if (!WeatherDocumentMetadata::fromJson(*meta, loaded.metadata, error))
            return false;
    } else {
        if (error) *error = "weather metadata is missing";
        return false;
    }
    if (const geojson::Value* climate = documentJsonMember(root, "climate")) {
        if (!climate->isObject()) {
            if (error) *error = "weather climate must be a JSON object";
            return false;
        }
        const geojson::Value* monthlyNode = documentJsonMember(*climate, "monthly");
        if (!monthlyNode || !monthlyNode->isArray() ||
            monthlyNode->array.size() != 12) {
            if (error) *error = "climate.monthly must contain exactly 12 samples";
            return false;
        }
        for (size_t i = 0; i < 12; ++i) {
            if (!MonthlyClimateSample::fromJson(monthlyNode->array[i],
                                                loaded.monthly[i], error))
                return false;
        }
    } else {
        if (error) *error = "weather climate is missing";
        return false;
    }
    if (const geojson::Value* calendar = documentJsonMember(root, "calendar")) {
        if (!calendar->isObject()) {
            if (error) *error = "weather calendar must be a JSON object";
            return false;
        }
        auto readInt = [&](const char* key, int& dst) -> bool {
            const geojson::Value* v = documentJsonMember(*calendar, key);
            if (!v) return true;
            if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
                if (error) *error = std::string("calendar.") + key +
                                    " must be an integer";
                return false;
            }
            dst = static_cast<int>(v->number);
            return true;
        };
        if (!readInt("defaultYear", loaded.defaultYear) ||
            !readInt("defaultMonth", loaded.defaultMonth) ||
            !readInt("defaultDay", loaded.defaultDay))
            return false;
        double hour = loaded.defaultHour;
        if (documentJsonReadNumber(*calendar, "defaultHour", hour))
            loaded.defaultHour = hour;
        else if (documentJsonMember(*calendar, "defaultHour")) {
            if (error) *error = "calendar.defaultHour must be a number";
            return false;
        }
        const geojson::Value* phases = documentJsonMember(*calendar, "seasonalPhases");
        if (!phases || !phases->isArray() || phases->array.empty()) {
            if (error) *error = "calendar.seasonalPhases must be a non-empty array";
            return false;
        }
        for (const geojson::Value& phaseNode : phases->array) {
            WeatherSeasonalPhase phase;
            if (!WeatherSeasonalPhase::fromJson(phaseNode, phase, error))
                return false;
            loaded.seasonalPhases.push_back(std::move(phase));
        }
    } else {
        if (error) *error = "weather calendar is missing";
        return false;
    }
    if (const geojson::Value* palettes = documentJsonMember(root, "seasonalPalettes")) {
        if (!palettes->isObject()) {
            if (error) *error = "seasonalPalettes must be a JSON object";
            return false;
        }
        for (const auto& [name, stateNode] : palettes->object) {
            weather::State palette;
            std::string paletteError;
            if (!weatherStateFromJson(stateNode, palette, error ? &paletteError : nullptr)) {
                if (error) *error = "seasonalPalettes." + name + ": " + paletteError;
                return false;
            }
            loaded.seasonalPalettes[name] = palette;
        }
    } else {
        if (error) *error = "seasonalPalettes is missing";
        return false;
    }
    if (const geojson::Value* dist = documentJsonMember(root, "weatherDistribution")) {
        if (!WeatherDistribution::fromJson(*dist, loaded.weatherDistribution, error))
            return false;
    } else {
        if (error) *error = "weatherDistribution is missing";
        return false;
    }
    if (const geojson::Value* events = documentJsonMember(root, "weatherEvents")) {
        if (!events->isArray()) {
            if (error) *error = "weatherEvents must be an array";
            return false;
        }
        for (const geojson::Value& eventNode : events->array) {
            WeatherEventDefinition event;
            if (!WeatherEventDefinition::fromJson(eventNode, event, error))
                return false;
            loaded.weatherEvents.push_back(std::move(event));
        }
    }
    if (const geojson::Value* daily = documentJsonMember(root, "dailyCycle")) {
        if (!daily->isArray() || daily->array.size() < 2) {
            if (error) *error = "dailyCycle must be an array of ordered samples";
            return false;
        }
        for (const geojson::Value& sampleNode : daily->array) {
            DailyCycleSample sample;
            if (!DailyCycleSample::fromJson(sampleNode, sample, error))
                return false;
            loaded.dailyCycle.push_back(sample);
        }
    } else {
        if (error) *error = "dailyCycle is missing";
        return false;
    }
    if (const geojson::Value* astro = documentJsonMember(root, "astronomy")) {
        if (!WeatherAstronomyConfig::fromJson(*astro, loaded.astronomy, error))
            return false;
    } else {
        if (error) *error = "astronomy is missing";
        return false;
    }
    // Keep metadata/astronomy coordinates consistent for optional metadata.
    if (!loaded.metadata.latitudeDeg)
        loaded.metadata.latitudeDeg = loaded.astronomy.latitudeDeg;
    if (!loaded.metadata.longitudeDeg)
        loaded.metadata.longitudeDeg = loaded.astronomy.longitudeDeg;
    if (!loaded.metadata.elevationMeters)
        loaded.metadata.elevationMeters = loaded.astronomy.elevationMeters;
    if (const geojson::Value* auroraNode = documentJsonMember(root, "aurora")) {
        if (!WeatherAuroraConfig::fromJson(*auroraNode, loaded.aurora, error))
            return false;
    } else {
        if (error) *error = "aurora is missing";
        return false;
    }
    if (const geojson::Value* sim = documentJsonMember(root, "simulation")) {
        if (!WeatherSimulationProfile::fromJson(*sim, loaded.simulation, error))
            return false;
    } else {
        if (error) *error = "simulation is missing";
        return false;
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    for (const auto& [key, value] : root.object) {
        if (knownTopLevelKey(key)) continue;
        documentJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = "weather validation failed: " + validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool WeatherDocument::saveToFile(const std::string& path, std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path())
            std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open weather file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing weather file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed to replace weather file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool WeatherDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open weather file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    WeatherDocument loaded;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

uint64_t WeatherDocument::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = fnvString(h, metadata.id);
    h = fnvString(h, serialize());
    return h;
}

const WeatherSeasonalPhase* WeatherDocument::findPhase(int month, int day) const {
    for (const WeatherSeasonalPhase& phase : seasonalPhases) {
        if (phase.containsDate(month, day)) return &phase;
    }
    return nullptr;
}

const WeatherSeasonalPhase* WeatherDocument::findPhaseByName(
    const std::string& name) const {
    for (const WeatherSeasonalPhase& phase : seasonalPhases)
        if (phase.name == name) return &phase;
    return nullptr;
}

const weather::State* WeatherDocument::findPalette(
    const std::string& name) const {
    const auto found = seasonalPalettes.find(name);
    return found == seasonalPalettes.end() ? nullptr : &found->second;
}

const WeatherDistribution& WeatherDocument::distributionFor(
    const WeatherSeasonalPhase& phase) const {
    return phase.hasWeatherDistribution ? phase.weatherDistribution
                                        : weatherDistribution;
}
