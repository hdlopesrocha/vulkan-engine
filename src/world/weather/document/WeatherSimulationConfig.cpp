#include "src/world/weather/document/WeatherSimulationConfig.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value num(double v) {
    geojson::Value x; x.type = geojson::Value::Type::Number; x.number = v; return x;
}
} // namespace

bool WeatherSimulationConfig::isLeapYear(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int WeatherSimulationConfig::daysInMonth(int year, int month) {
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month < 1 || month > 12) return 0;
    if (month == 2 && isLeapYear(year)) return 29;
    return days[month - 1];
}

int WeatherSimulationConfig::daysInYear(int year) {
    return isLeapYear(year) ? 366 : 365;
}

bool WeatherSimulationConfig::validDate() const {
    if (startYear < 1 || startYear > 9999) return false;
    if (startMonth < 1 || startMonth > 12) return false;
    const int dayCount = daysInMonth(startYear, startMonth);
    if (startDay < 1 || startDay > dayCount) return false;
    return std::isfinite(startHour) && startHour >= 0.0 && startHour < 24.0;
}

void WeatherSimulationConfig::clamp() {
    dayDurationMinutes = std::clamp(dayDurationMinutes,
                                    kMinDayDurationMinutes,
                                    kMaxDayDurationMinutes);
    if (!std::isfinite(simulationSpeed)) simulationSpeed = kDefaultSimulationSpeed;
    simulationSpeed = std::clamp(simulationSpeed, 0.0f, 1000.0f);
    if (!std::isfinite(startHour)) startHour = 12.0;
    startHour = std::clamp(startHour, 0.0, 23.999999);
}

bool WeatherSimulationConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& m) { if (error) *error = m; return false; };
    if (!std::isfinite(dayDurationMinutes) ||
        dayDurationMinutes < kMinDayDurationMinutes ||
        dayDurationMinutes > kMaxDayDurationMinutes)
        return fail("weatherSimulation.dayDurationMinutes out of range (1..1440)");
    if (!std::isfinite(simulationSpeed) || simulationSpeed < 0.0f ||
        simulationSpeed > 1000.0f)
        return fail("weatherSimulation.simulationSpeed out of range (0..1000)");
    if (!validDate())
        return fail("weatherSimulation start date/time invalid");
    return true;
}

double WeatherSimulationConfig::simulatedSecondsPerRealSecond() const {
    const float duration = std::max(dayDurationMinutes, kMinDayDurationMinutes);
    if (simulationSpeed <= 0.0f) return 0.0;
    return 86400.0 / (static_cast<double>(duration) * 60.0) *
           static_cast<double>(simulationSpeed);
}

geojson::Value WeatherSimulationConfig::toJson() const {
    geojson::Value out; out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "dayDurationMinutes", num(dayDurationMinutes));
    documentJsonSetMember(out, "simulationSpeed", num(simulationSpeed));
    geojson::Value seedNode; seedNode.type = geojson::Value::Type::String;
    seedNode.string = std::to_string(seed);
    documentJsonSetMember(out, "seed", seedNode);
    documentJsonSetMember(out, "startYear", num(startYear));
    documentJsonSetMember(out, "startMonth", num(startMonth));
    documentJsonSetMember(out, "startDay", num(startDay));
    documentJsonSetMember(out, "startHour", num(startHour));
    return out;
}

bool WeatherSimulationConfig::fromJson(const geojson::Value& node,
                                       WeatherSimulationConfig& out,
                                       std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weatherSimulation must be a JSON object";
        return false;
    }
    WeatherSimulationConfig loaded;
    double number = 0.0;
    if (documentJsonReadNumber(node, "dayDurationMinutes", number))
        loaded.dayDurationMinutes = static_cast<float>(number);
    else if (documentJsonMember(node, "dayDurationMinutes")) {
        if (error) *error = "weatherSimulation.dayDurationMinutes must be a number";
        return false;
    }
    if (documentJsonReadNumber(node, "simulationSpeed", number))
        loaded.simulationSpeed = static_cast<float>(number);
    else if (documentJsonMember(node, "simulationSpeed")) {
        if (error) *error = "weatherSimulation.simulationSpeed must be a number";
        return false;
    }
    if (const geojson::Value* seedNode = documentJsonMember(node, "seed")) {
        if (seedNode->type == geojson::Value::Type::String) {
            try {
                loaded.seed = std::stoull(seedNode->string);
            } catch (...) {
                if (error) *error = "weatherSimulation.seed invalid";
                return false;
            }
        } else if (documentJsonIsFiniteNumber(*seedNode) && seedNode->number >= 0.0) {
            loaded.seed = static_cast<uint64_t>(seedNode->number);
        } else {
            if (error) *error = "weatherSimulation.seed invalid";
            return false;
        }
    }
    auto readInt = [&](const char* key, int& dst) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number) {
            if (error) *error = std::string("weatherSimulation.") + key +
                                " must be an integer";
            return false;
        }
        dst = static_cast<int>(v->number);
        return true;
    };
    if (!readInt("startYear", loaded.startYear) ||
        !readInt("startMonth", loaded.startMonth) ||
        !readInt("startDay", loaded.startDay))
        return false;
    if (documentJsonReadNumber(node, "startHour", number))
        loaded.startHour = number;
    else if (documentJsonMember(node, "startHour")) {
        if (error) *error = "weatherSimulation.startHour must be a number";
        return false;
    }
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = loaded;
    return true;
}
