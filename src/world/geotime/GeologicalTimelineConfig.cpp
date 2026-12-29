#include "src/world/geotime/GeologicalTimelineConfig.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "src/core/io/DocumentJson.hpp"

namespace {
float finiteOr(float value, float fallback) {
    return std::isfinite(value) ? value : fallback;
}
double finiteOr(double value, double fallback) {
    return std::isfinite(value) ? value : fallback;
}
float clampF(float value, float fallback, float lo, float hi) {
    return std::clamp(finiteOr(value, fallback), lo, hi);
}
void setNumber(geojson::Value& obj, const char* key, double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void setBool(geojson::Value& obj, const char* key, bool value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Bool;
    node.boolean = value;
    documentJsonSetMember(obj, key, std::move(node));
}
void setString(geojson::Value& obj, const char* key, const std::string& value) {
    geojson::Value node;
    node.type = geojson::Value::Type::String;
    node.string = value;
    documentJsonSetMember(obj, key, std::move(node));
}
} // namespace

void GeologicalTimelineConfig::sanitize() {
    startAgeMa = std::clamp(finiteOr(startAgeMa, 20.0), 0.0, 4600.0);
    endAgeMa = std::clamp(finiteOr(endAgeMa, 0.0), 0.0, 4600.0);
    if (endAgeMa > startAgeMa) std::swap(startAgeMa, endAgeMa);
    if (startAgeMa - endAgeMa < 1.0e-6) startAgeMa = endAgeMa + 1.0e-6;
    resolutionMeters = clampF(resolutionMeters, 256.0f, 32.0f, 1024.0f);
    waterLevelMeters = clampF(waterLevelMeters, 0.0f, -4096.0f, 4096.0f);
    initialSubstrateThicknessMeters =
        clampF(initialSubstrateThicknessMeters, 2048.0f, 64.0f, 65536.0f);
    substrateResistance =
        clampF(substrateResistance, 0.65f, 0.05f, 1.0f);
    checkpointIntervalYears =
        std::clamp(finiteOr(checkpointIntervalYears, 2.0e6), 1.0e4, 1.0e10);
    maxCheckpoints = std::clamp(maxCheckpoints, 1, 32);
    simulationSpeed = clampF(simulationSpeed, 1.0f, 0.1f, 100.0f);
    fallbackTemperatureC =
        clampF(fallbackTemperatureC, 8.0f, -50.0f, 50.0f);
    if (static_cast<int>(substrateRockType) >=
        static_cast<int>(GeologicalRockType::Count)) {
        substrateRockType = GeologicalRockType::Metamorphic;
    }
    if (static_cast<int>(preset) >=
        static_cast<int>(GeologicalPreset::Count)) {
        preset = GeologicalPreset::AncientMountainRange;
    }
    const double duration = durationYears();
    std::set<std::string> usedIds;
    for (std::size_t i = 0; i < events.size(); ++i) {
        GeologicalEvent& event = events[i];
        if (event.id.empty())
            event.id = "event-" + std::to_string(i + 1);
        std::string base = event.id;
        int suffix = 2;
        while (!usedIds.insert(event.id).second) {
            event.id = base + "-" + std::to_string(suffix++);
        }
        event.sanitize();
        event.startTimeYears =
            std::clamp(event.startTimeYears, 0.0,
                       std::max(0.0, duration - 1.0));
        event.durationYears =
            std::clamp(event.durationYears, 1.0,
                       std::max(1.0, duration - event.startTimeYears));
    }
}

double GeologicalTimelineConfig::durationYears() const {
    const double start = finiteOr(startAgeMa, 20.0);
    const double end = finiteOr(endAgeMa, 0.0);
    return std::max(1.0, std::abs(start - end) * 1.0e6);
}

double GeologicalTimelineConfig::ageMaAtElapsed(double elapsedYears) const {
    const double duration = durationYears();
    const double t = std::clamp(finiteOr(elapsedYears, 0.0), 0.0, duration);
    const double start = std::max(finiteOr(startAgeMa, 20.0),
                                  finiteOr(endAgeMa, 0.0));
    const double end = std::min(finiteOr(startAgeMa, 20.0),
                                finiteOr(endAgeMa, 0.0));
    return start - (start - end) * (t / duration);
}

double GeologicalTimelineConfig::elapsedYearsAtAgeMa(double ageMa) const {
    const double start = std::max(finiteOr(startAgeMa, 20.0),
                                  finiteOr(endAgeMa, 0.0));
    const double end = std::min(finiteOr(startAgeMa, 20.0),
                                finiteOr(endAgeMa, 0.0));
    if (!(start > end)) return 0.0;
    const double clamped = std::clamp(finiteOr(ageMa, end), end, start);
    return (start - clamped) / (start - end) * durationYears();
}

bool GeologicalTimelineConfig::validate(std::string* error) const {
    const double duration = durationYears();
    std::unordered_map<std::string, std::size_t> indexById;
    for (std::size_t i = 0; i < events.size(); ++i) {
        const GeologicalEvent& event = events[i];
        std::string eventError;
        if (!event.validate(&eventError)) {
            if (error) *error = eventError;
            return false;
        }
        if (!indexById.emplace(event.id, i).second) {
            if (error) *error = "duplicate event id '" + event.id + "'";
            return false;
        }
        if (event.startTimeYears < 0.0 ||
            event.endTimeYears() > duration + 1.0e-3) {
            if (error)
                *error = "event '" + event.id +
                         "' lies outside the timeline duration";
            return false;
        }
        for (const std::string& dep : event.dependencies) {
            if (indexById.find(dep) != indexById.end()) continue;
            // Dependencies may refer to events declared later; check in a
            // second pass after all ids are known.
        }
    }
    for (const GeologicalEvent& event : events) {
        for (const std::string& dep : event.dependencies) {
            if (event.id == dep) {
                if (error)
                    *error = "event '" + event.id + "' depends on itself";
                return false;
            }
            if (indexById.find(dep) == indexById.end()) {
                if (error)
                    *error = "event '" + event.id +
                             "' depends on missing event '" + dep + "'";
                return false;
            }
        }
    }
    // Cycle detection via DFS colors.
    std::unordered_set<std::string> visiting;
    std::unordered_set<std::string> visited;
    auto visit = [&](auto&& self, const std::string& id) -> bool {
        if (visited.count(id)) return true;
        if (!visiting.insert(id).second) return false;
        const GeologicalEvent& event = events[indexById.at(id)];
        for (const std::string& dep : event.dependencies) {
            if (!self(self, dep)) return false;
        }
        visiting.erase(id);
        visited.insert(id);
        return true;
    };
    for (const GeologicalEvent& event : events) {
        if (!visit(visit, event.id)) {
            if (error) *error = "geological event dependency cycle";
            return false;
        }
    }
    return true;
}

geojson::Value GeologicalTimelineConfig::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setBool(root, "enabled", enabled);
    setNumber(root, "seed", static_cast<double>(seed));
    setNumber(root, "startAgeMa", startAgeMa);
    setNumber(root, "endAgeMa", endAgeMa);
    setNumber(root, "resolutionMeters", resolutionMeters);
    setNumber(root, "waterLevelMeters", waterLevelMeters);
    setNumber(root, "initialSubstrateThicknessMeters",
              initialSubstrateThicknessMeters);
    setNumber(root, "substrateResistance", substrateResistance);
    setString(root, "substrateRockType", geologicalRockTypeKey(substrateRockType));
    setNumber(root, "checkpointIntervalYears", checkpointIntervalYears);
    setNumber(root, "maxCheckpoints", maxCheckpoints);
    setNumber(root, "simulationSpeed", simulationSpeed);
    setNumber(root, "fallbackTemperatureC", fallbackTemperatureC);
    setString(root, "preset", geologicalPresetKey(preset));
    geojson::Value eventArray;
    eventArray.type = geojson::Value::Type::Array;
    for (const GeologicalEvent& event : events)
        eventArray.array.push_back(event.toJson());
    documentJsonSetMember(root, "events", std::move(eventArray));
    return root;
}

void GeologicalTimelineConfig::fromJson(const geojson::Value& node) {
    if (!node.isObject()) return;
    bool flag = enabled;
    if (documentJsonReadBool(node, "enabled", flag)) enabled = flag;
    double number = 0.0;
    if (documentJsonReadNumber(node, "seed", number))
        seed = static_cast<std::uint32_t>(std::max(0.0, number));
    if (documentJsonReadNumber(node, "startAgeMa", number))
        startAgeMa = number;
    if (documentJsonReadNumber(node, "endAgeMa", number)) endAgeMa = number;
    if (documentJsonReadNumber(node, "resolutionMeters", number))
        resolutionMeters = static_cast<float>(number);
    if (documentJsonReadNumber(node, "waterLevelMeters", number))
        waterLevelMeters = static_cast<float>(number);
    if (documentJsonReadNumber(node, "initialSubstrateThicknessMeters",
                               number))
        initialSubstrateThicknessMeters = static_cast<float>(number);
    if (documentJsonReadNumber(node, "substrateResistance", number))
        substrateResistance = static_cast<float>(number);
    std::string rockKey;
    if (documentJsonReadString(node, "substrateRockType", rockKey))
        substrateRockType = geologicalRockTypeFromKey(rockKey.c_str());
    if (documentJsonReadNumber(node, "checkpointIntervalYears", number))
        checkpointIntervalYears = number;
    if (documentJsonReadNumber(node, "maxCheckpoints", number))
        maxCheckpoints = static_cast<int>(std::lround(number));
    if (documentJsonReadNumber(node, "simulationSpeed", number))
        simulationSpeed = static_cast<float>(number);
    if (documentJsonReadNumber(node, "fallbackTemperatureC", number))
        fallbackTemperatureC = static_cast<float>(number);
    std::string presetKey;
    if (documentJsonReadString(node, "preset", presetKey))
        preset = geologicalPresetFromKey(presetKey.c_str());
    if (const geojson::Value* eventArray = node.find("events");
        eventArray && eventArray->isArray()) {
        events.clear();
        events.reserve(eventArray->array.size());
        for (const geojson::Value& eventNode : eventArray->array) {
            GeologicalEvent event;
            event.fromJson(eventNode);
            events.push_back(std::move(event));
        }
    }
    sanitize();
}
