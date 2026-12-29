#include "src/world/weather/WeatherLabModel.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include <glm/glm.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/weather/WeatherEvolution.hpp"

namespace {

using geojson::Value;

Value jnum(double v) {
    Value out;
    out.type = Value::Type::Number;
    out.number = v;
    return out;
}
Value jbool(bool v) {
    Value out;
    out.type = Value::Type::Bool;
    out.boolean = v;
    return out;
}
Value jstr(const std::string& v) {
    Value out;
    out.type = Value::Type::String;
    out.string = v;
    return out;
}
Value jobject() {
    Value out;
    out.type = Value::Type::Object;
    return out;
}
Value jarray() {
    Value out;
    out.type = Value::Type::Array;
    return out;
}

bool readNum(const Value& obj, const char* key, float& out) {
    double v = 0.0;
    if (!documentJsonReadNumber(obj, key, v)) return false;
    if (!std::isfinite(v)) return false;
    out = static_cast<float>(v);
    return true;
}
bool readBoolVal(const Value& obj, const char* key, bool& out) {
    return documentJsonReadBool(obj, key, out);
}
bool readStr(const Value& obj, const char* key, std::string& out) {
    return documentJsonReadString(obj, key, out);
}

Value serializeSettingsValue(const WeatherEvolutionSettings& s) {
    Value o = jobject();
    documentJsonSetMember(o, "mode", jstr(weatherEvolutionModeName(s.mode)));
    documentJsonSetMember(o, "timeScale", jnum(s.timeScale));
    documentJsonSetMember(o, "fixedStepSeconds", jnum(s.fixedStepSeconds));
    documentJsonSetMember(o, "maxSubSteps", jnum(static_cast<double>(s.maxSubSteps)));
    documentJsonSetMember(o, "seed", jstr(std::to_string(s.seed)));
    documentJsonSetMember(o, "autoPrecipitation", jbool(s.autoPrecipitation));
    documentJsonSetMember(o, "humidity", jnum(s.humidity));
    documentJsonSetMember(o, "temperatureOffsetC", jnum(s.temperatureOffsetC));
    documentJsonSetMember(o, "pressureOffsetHpa", jnum(s.pressureOffsetHpa));
    documentJsonSetMember(o, "stability", jnum(s.stability));
    documentJsonSetMember(o, "verticalMotion", jnum(s.verticalMotion));
    documentJsonSetMember(o, "convectiveActivity", jnum(s.convectiveActivity));
    documentJsonSetMember(o, "windShear", jnum(s.windShear));
    documentJsonSetMember(o, "cloudFormationRate", jnum(s.cloudFormationRate));
    documentJsonSetMember(o, "cloudGrowthRate", jnum(s.cloudGrowthRate));
    documentJsonSetMember(o, "cloudDissipationRate", jnum(s.cloudDissipationRate));
    documentJsonSetMember(o, "precipitationPotential", jnum(s.precipitationPotential));
    documentJsonSetMember(o, "stormDevelopment", jnum(s.stormDevelopment));
    documentJsonSetMember(o, "frontEnabled", jbool(s.frontEnabled));
    documentJsonSetMember(o, "frontDirectionDeg", jnum(s.frontDirectionDeg));
    documentJsonSetMember(o, "frontSpeedKmh", jnum(s.frontSpeedKmh));
    documentJsonSetMember(o, "frontWidthKm", jnum(s.frontWidthKm));
    documentJsonSetMember(o, "frontStrength", jnum(s.frontStrength));
    documentJsonSetMember(o, "frontInitialPositionKm", jnum(s.frontInitialPositionKm));
    documentJsonSetMember(o, "stormEnabled", jbool(s.stormEnabled));
    documentJsonSetMember(o, "stormInitialStrength", jnum(s.stormInitialStrength));
    documentJsonSetMember(o, "stormRadiusKm", jnum(s.stormRadiusKm));
    return o;
}

Value serializeStateValue(const WeatherEvolutionState& s) {
    Value o = jobject();
    documentJsonSetMember(o, "simTime", jnum(s.simTime));
    documentJsonSetMember(o, "accumulator", jnum(s.accumulator));
    documentJsonSetMember(o, "humidity", jnum(s.humidity));
    documentJsonSetMember(o, "temperatureC", jnum(s.temperatureC));
    documentJsonSetMember(o, "pressureHpa", jnum(s.pressureHpa));
    documentJsonSetMember(o, "stability", jnum(s.stability));
    documentJsonSetMember(o, "verticalMotion", jnum(s.verticalMotion));
    documentJsonSetMember(o, "convection", jnum(s.convection));
    documentJsonSetMember(o, "cloudWater", jnum(s.cloudWater));
    documentJsonSetMember(o, "cloudDevelopment", jnum(s.cloudDevelopment));
    documentJsonSetMember(o, "developmentTrend", jnum(s.developmentTrend));
    documentJsonSetMember(o, "precipitationPotential", jnum(s.precipitationPotential));
    documentJsonSetMember(o, "precipitationRate", jnum(s.precipitationRate));
    documentJsonSetMember(o, "stormIntensity", jnum(s.stormIntensity));
    documentJsonSetMember(o, "windX", jnum(s.windX));
    documentJsonSetMember(o, "windZ", jnum(s.windZ));
    documentJsonSetMember(o, "windShear", jnum(s.windShear));
    documentJsonSetMember(o, "frontPositionKm", jnum(s.frontPositionKm));
    documentJsonSetMember(o, "frontStrength", jnum(s.frontStrength));
    documentJsonSetMember(o, "stormCenterXKm", jnum(s.stormCenterXKm));
    documentJsonSetMember(o, "stormCenterZKm", jnum(s.stormCenterZKm));
    documentJsonSetMember(o, "stormRadiusKm", jnum(s.stormRadiusKm));
    documentJsonSetMember(o, "visibilityKm", jnum(s.visibilityKm));
    documentJsonSetMember(o, "surfaceWetness", jnum(s.surfaceWetness));
    documentJsonSetMember(o, "evaporationPotential", jnum(s.evaporationPotential));
    documentJsonSetMember(o, "forcingPressureHpa", jnum(s.forcingPressureHpa));
    documentJsonSetMember(o, "forcingTemperatureC", jnum(s.forcingTemperatureC));
    documentJsonSetMember(o, "forcingHumidity", jnum(s.forcingHumidity));
    documentJsonSetMember(o, "forcingVerticalMotion", jnum(s.forcingVerticalMotion));
    documentJsonSetMember(o, "forcingConvection", jnum(s.forcingConvection));
    documentJsonSetMember(o, "forcingWindX", jnum(s.forcingWindX));
    documentJsonSetMember(o, "forcingWindZ", jnum(s.forcingWindZ));
    documentJsonSetMember(o, "forcingPrecipitation", jnum(s.forcingPrecipitation));
    documentJsonSetMember(o, "rngState", jstr(std::to_string(s.rngState)));
    documentJsonSetMember(o, "stage", jnum(static_cast<double>(static_cast<int>(s.stage))));
    return o;
}

Value serializeRegionsValue(const std::vector<WeatherRegion>& regions) {
    Value arr = jarray();
    for (const WeatherRegion& r : regions) {
        Value o = jobject();
        documentJsonSetMember(o, "type", jstr(weatherRegionTypeName(r.type)));
        documentJsonSetMember(o, "name", jstr(r.name));
        documentJsonSetMember(o, "enabled", jbool(r.enabled));
        documentJsonSetMember(o, "xKm", jnum(r.xKm));
        documentJsonSetMember(o, "zKm", jnum(r.zKm));
        documentJsonSetMember(o, "extentKm", jnum(r.extentKm));
        documentJsonSetMember(o, "widthKm", jnum(r.widthKm));
        documentJsonSetMember(o, "strength", jnum(r.strength));
        documentJsonSetMember(o, "directionDeg", jnum(r.directionDeg));
        documentJsonSetMember(o, "speedKmh", jnum(r.speedKmh));
        documentJsonSetMember(o, "temperatureDeltaC", jnum(r.temperatureDeltaC));
        documentJsonSetMember(o, "humidityDelta", jnum(r.humidityDelta));
        documentJsonSetMember(o, "pressureDeltaHpa", jnum(r.pressureDeltaHpa));
        documentJsonSetMember(o, "verticalMotion", jnum(r.verticalMotion));
        documentJsonSetMember(o, "convectionDelta", jnum(r.convectionDelta));
        documentJsonSetMember(o, "precipitationDelta", jnum(r.precipitationDelta));
        documentJsonSetMember(o, "windX", jnum(r.windX));
        documentJsonSetMember(o, "windZ", jnum(r.windZ));
        documentJsonSetMember(o, "curvature", jnum(r.curvature));
        Value pts = jarray();
        for (int i = 0; i < r.pointCount; ++i) {
            Value p = jarray();
            p.array.push_back(jnum(r.points[static_cast<size_t>(i)].x));
            p.array.push_back(jnum(r.points[static_cast<size_t>(i)].y));
            pts.array.push_back(std::move(p));
        }
        documentJsonSetMember(o, "points", std::move(pts));
        arr.array.push_back(std::move(o));
    }
    return arr;
}

bool parseSettings(const Value& o, WeatherEvolutionSettings& s) {
    if (!o.isObject()) return false;
    std::string mode;
    if (readStr(o, "mode", mode)) {
        WeatherEvolutionMode m;
        if (weatherEvolutionModeFromString(mode, m)) s.mode = m;
    }
    readNum(o, "timeScale", s.timeScale);
    readNum(o, "fixedStepSeconds", s.fixedStepSeconds);
    float maxSub = static_cast<float>(s.maxSubSteps);
    if (readNum(o, "maxSubSteps", maxSub)) {
        s.maxSubSteps = std::clamp(static_cast<int>(std::lround(maxSub)), 1, 128);
    }
    std::string seedText;
    if (readStr(o, "seed", seedText) && !seedText.empty()) {
        s.seed = static_cast<uint64_t>(std::strtoull(seedText.c_str(), nullptr, 10));
    } else {
        double seedValue = static_cast<double>(s.seed);
        if (documentJsonReadNumber(o, "seed", seedValue) && std::isfinite(seedValue)) {
            s.seed = static_cast<uint64_t>(std::max(0.0, seedValue));
        }
    }
    readBoolVal(o, "autoPrecipitation", s.autoPrecipitation);
    readNum(o, "humidity", s.humidity);
    readNum(o, "temperatureOffsetC", s.temperatureOffsetC);
    readNum(o, "pressureOffsetHpa", s.pressureOffsetHpa);
    readNum(o, "stability", s.stability);
    readNum(o, "verticalMotion", s.verticalMotion);
    readNum(o, "convectiveActivity", s.convectiveActivity);
    readNum(o, "windShear", s.windShear);
    readNum(o, "cloudFormationRate", s.cloudFormationRate);
    readNum(o, "cloudGrowthRate", s.cloudGrowthRate);
    readNum(o, "cloudDissipationRate", s.cloudDissipationRate);
    readNum(o, "precipitationPotential", s.precipitationPotential);
    readNum(o, "stormDevelopment", s.stormDevelopment);
    readBoolVal(o, "frontEnabled", s.frontEnabled);
    readNum(o, "frontDirectionDeg", s.frontDirectionDeg);
    readNum(o, "frontSpeedKmh", s.frontSpeedKmh);
    readNum(o, "frontWidthKm", s.frontWidthKm);
    readNum(o, "frontStrength", s.frontStrength);
    readNum(o, "frontInitialPositionKm", s.frontInitialPositionKm);
    readBoolVal(o, "stormEnabled", s.stormEnabled);
    readNum(o, "stormInitialStrength", s.stormInitialStrength);
    readNum(o, "stormRadiusKm", s.stormRadiusKm);
    s.sanitize();
    return true;
}

bool parseState(const Value& o, WeatherEvolutionState& s) {
    if (!o.isObject()) return false;
    readNum(o, "simTime", s.simTime);
    readNum(o, "accumulator", s.accumulator);
    readNum(o, "humidity", s.humidity);
    readNum(o, "temperatureC", s.temperatureC);
    readNum(o, "pressureHpa", s.pressureHpa);
    readNum(o, "stability", s.stability);
    readNum(o, "verticalMotion", s.verticalMotion);
    readNum(o, "convection", s.convection);
    readNum(o, "cloudWater", s.cloudWater);
    readNum(o, "cloudDevelopment", s.cloudDevelopment);
    readNum(o, "developmentTrend", s.developmentTrend);
    readNum(o, "precipitationPotential", s.precipitationPotential);
    readNum(o, "precipitationRate", s.precipitationRate);
    readNum(o, "stormIntensity", s.stormIntensity);
    readNum(o, "windX", s.windX);
    readNum(o, "windZ", s.windZ);
    readNum(o, "windShear", s.windShear);
    readNum(o, "frontPositionKm", s.frontPositionKm);
    readNum(o, "frontStrength", s.frontStrength);
    readNum(o, "stormCenterXKm", s.stormCenterXKm);
    readNum(o, "stormCenterZKm", s.stormCenterZKm);
    readNum(o, "stormRadiusKm", s.stormRadiusKm);
    readNum(o, "visibilityKm", s.visibilityKm);
    readNum(o, "surfaceWetness", s.surfaceWetness);
    readNum(o, "evaporationPotential", s.evaporationPotential);
    readNum(o, "forcingPressureHpa", s.forcingPressureHpa);
    readNum(o, "forcingTemperatureC", s.forcingTemperatureC);
    readNum(o, "forcingHumidity", s.forcingHumidity);
    readNum(o, "forcingVerticalMotion", s.forcingVerticalMotion);
    readNum(o, "forcingConvection", s.forcingConvection);
    readNum(o, "forcingWindX", s.forcingWindX);
    readNum(o, "forcingWindZ", s.forcingWindZ);
    readNum(o, "forcingPrecipitation", s.forcingPrecipitation);
    std::string rngText;
    if (readStr(o, "rngState", rngText) && !rngText.empty()) {
        s.rngState = static_cast<uint64_t>(std::strtoull(rngText.c_str(), nullptr, 10));
    } else {
        double rng = static_cast<double>(s.rngState);
        if (documentJsonReadNumber(o, "rngState", rng) && std::isfinite(rng)) {
            s.rngState = static_cast<uint64_t>(std::max(0.0, rng));
        }
    }
    float stage = static_cast<float>(static_cast<int>(s.stage));
    if (readNum(o, "stage", stage)) {
        int idx = std::clamp(static_cast<int>(std::lround(stage)), 0,
                             static_cast<int>(WeatherEvolutionStage::Count) - 1);
        s.stage = static_cast<WeatherEvolutionStage>(idx);
    }
    s.humidity = std::clamp(s.humidity, 0.0f, 1.0f);
    s.stability = std::clamp(s.stability, 0.0f, 1.0f);
    s.verticalMotion = std::clamp(s.verticalMotion, -1.0f, 1.0f);
    s.convection = std::clamp(s.convection, 0.0f, 1.0f);
    s.cloudWater = std::clamp(s.cloudWater, 0.0f, 1.0f);
    s.cloudDevelopment = std::clamp(s.cloudDevelopment, 0.0f, 1.0f);
    s.precipitationPotential = std::clamp(s.precipitationPotential, 0.0f, 1.0f);
    s.precipitationRate = std::clamp(s.precipitationRate, 0.0f, 4.0f);
    s.stormIntensity = std::clamp(s.stormIntensity, 0.0f, 1.0f);
    s.surfaceWetness = std::clamp(s.surfaceWetness, 0.0f, 1.0f);
    s.evaporationPotential = std::clamp(s.evaporationPotential, 0.0f, 1.0f);
    s.visibilityKm = std::clamp(s.visibilityKm, 0.2f, 100.0f);
    return true;
}

bool parseRegions(const Value& arr, std::vector<WeatherRegion>& regions) {
    if (!arr.isArray()) return false;
    regions.clear();
    for (const Value& node : arr.array) {
        if (!node.isObject()) return false;
        WeatherRegion r;
        std::string typeText;
        if (readStr(node, "type", typeText)) {
            WeatherRegionType type;
            if (weatherRegionTypeFromString(typeText, type)) r.type = type;
        }
        readStr(node, "name", r.name);
        readBoolVal(node, "enabled", r.enabled);
        readNum(node, "xKm", r.xKm);
        readNum(node, "zKm", r.zKm);
        readNum(node, "extentKm", r.extentKm);
        readNum(node, "widthKm", r.widthKm);
        readNum(node, "strength", r.strength);
        readNum(node, "directionDeg", r.directionDeg);
        readNum(node, "speedKmh", r.speedKmh);
        readNum(node, "temperatureDeltaC", r.temperatureDeltaC);
        readNum(node, "humidityDelta", r.humidityDelta);
        readNum(node, "pressureDeltaHpa", r.pressureDeltaHpa);
        readNum(node, "verticalMotion", r.verticalMotion);
        readNum(node, "convectionDelta", r.convectionDelta);
        readNum(node, "precipitationDelta", r.precipitationDelta);
        readNum(node, "windX", r.windX);
        readNum(node, "windZ", r.windZ);
        readNum(node, "curvature", r.curvature);
        const Value* pts = documentJsonMember(node, "points");
        if (pts && pts->isArray()) {
            for (const Value& p : pts->array) {
                if (r.pointCount >= 8) break;
                if (!p.isArray() || p.array.size() < 2) continue;
                if (!documentJsonIsFiniteNumber(p.array[0]) ||
                    !documentJsonIsFiniteNumber(p.array[1])) continue;
                r.points[static_cast<size_t>(r.pointCount)] = glm::vec2(
                    static_cast<float>(p.array[0].number),
                    static_cast<float>(p.array[1].number));
                ++r.pointCount;
            }
        }
        r.sanitize();
        regions.push_back(std::move(r));
    }
    return true;
}

float frontRegionInfluence(const WeatherRegion& r, float xKm, float zKm) {
    const float s = std::clamp(r.strength, 0.0f, 1.5f);
    if (r.pointCount >= 2) {
        const float width = std::max(r.widthKm, 10.0f);
        float best = 0.0f;
        for (int i = 0; i + 1 < r.pointCount; ++i) {
            const glm::vec2 a = r.points[static_cast<size_t>(i)];
            const glm::vec2 b = r.points[static_cast<size_t>(i + 1)];
            const glm::vec2 ab = b - a;
            const float len2 = ab.x * ab.x + ab.y * ab.y;
            float t = 0.0f;
            if (len2 > 1.0e-6f) {
                t = std::clamp(((xKm - a.x) * ab.x + (zKm - a.y) * ab.y) /
                                   len2,
                               0.0f, 1.0f);
            }
            const float dx = xKm - (a.x + ab.x * t);
            const float dz = zKm - (a.y + ab.y * t);
            const float d2 = dx * dx + dz * dz;
            best = std::max(best, std::exp(-d2 / (width * width)));
        }
        return s * best;
    }
    const float rad = r.directionDeg * 0.017453292519943295f;
    const float nx = std::cos(rad), nz = std::sin(rad);
    const float dNormal = (xKm - r.xKm) * nx + (zKm - r.zKm) * nz;
    const float dTangent = (xKm - r.xKm) * (-nz) + (zKm - r.zKm) * nx;
    const float width = std::max(r.widthKm, 10.0f);
    const float tangent = std::max(r.extentKm, 10.0f);
    return s * std::exp(-(dNormal / width) * (dNormal / width)) *
           std::exp(-(dTangent / tangent) * (dTangent / tangent) * 0.5f);
}

Value serializeCheckpoint(const WeatherLabCheckpoint& cp) {
    Value o = jobject();
    documentJsonSetMember(o, "name", jstr(cp.name));
    documentJsonSetMember(o, "settings", serializeSettingsValue(cp.settings));
    documentJsonSetMember(o, "state", serializeStateValue(cp.state));
    documentJsonSetMember(o, "regions", serializeRegionsValue(cp.regions));
    return o;
}


} // namespace

void WeatherLabModel::select(int index) {
    if (index < 0 || index >= static_cast<int>(regions_.size())) {
        selected_ = -1;
        return;
    }
    selected_ = index;
}

WeatherRegion* WeatherLabModel::selected() {
    if (selected_ < 0 || selected_ >= static_cast<int>(regions_.size())) {
        return nullptr;
    }
    return &regions_[static_cast<size_t>(selected_)];
}

const WeatherRegion* WeatherLabModel::selected() const {
    if (selected_ < 0 || selected_ >= static_cast<int>(regions_.size())) {
        return nullptr;
    }
    return &regions_[static_cast<size_t>(selected_)];
}

int WeatherLabModel::addRegion(WeatherRegionType type, float xKm, float zKm) {
    if (regions_.size() >= 16) return -1;
    regions_.push_back(WeatherRegion::make(type, xKm, zKm));
    selected_ = static_cast<int>(regions_.size()) - 1;
    return selected_;
}

bool WeatherLabModel::removeSelected() {
    if (selected_ < 0 || selected_ >= static_cast<int>(regions_.size())) {
        return false;
    }
    regions_.erase(regions_.begin() + selected_);
    if (regions_.empty()) selected_ = -1;
    else selected_ = std::min(selected_, static_cast<int>(regions_.size()) - 1);
    return true;
}

int WeatherLabModel::duplicateSelected() {
    if (selected_ < 0 || selected_ >= static_cast<int>(regions_.size()) ||
        regions_.size() >= 16) {
        return -1;
    }
    WeatherRegion copy = regions_[static_cast<size_t>(selected_)];
    copy.xKm += 40.0f;
    copy.zKm += 30.0f;
    for (int i = 0; i < copy.pointCount; ++i) {
        copy.points[static_cast<size_t>(i)].x += 40.0f;
        copy.points[static_cast<size_t>(i)].y += 30.0f;
    }
    copy.name += " Copy";
    copy.sanitize();
    regions_.push_back(std::move(copy));
    selected_ = static_cast<int>(regions_.size()) - 1;
    return selected_;
}

void WeatherLabModel::clearRegions() {
    regions_.clear();
    selected_ = -1;
}

void WeatherLabModel::setName(const std::string& name) {
    if (name.empty()) {
        name_ = "Weather Lab Experiment";
    } else {
        name_ = name;
        if (name_.size() > 72) name_.resize(72);
    }
}

void WeatherLabModel::applyForcing(WeatherEvolution& evolution, float dtSeconds) {
    WeatherEvolutionSettings& settings = evolution.settings();
    WeatherEvolutionState& state = evolution.state();
    // Reset external forcing each frame; regions reapply while active.
    state.forcingPressureHpa = 0.0f;
    state.forcingTemperatureC = 0.0f;
    state.forcingHumidity = 0.0f;
    state.forcingVerticalMotion = 0.0f;
    state.forcingConvection = 0.0f;
    state.forcingWindX = 0.0f;
    state.forcingWindZ = 0.0f;
    state.forcingPrecipitation = 0.0f;
    if (settings.mode == WeatherEvolutionMode::Disabled) {
        // Leave the renderer untouched and unwind any scalar override.
        if (frontBaseline_.active) {
            settings.frontEnabled = frontBaseline_.enabled;
            settings.frontDirectionDeg = frontBaseline_.directionDeg;
            settings.frontSpeedKmh = frontBaseline_.speedKmh;
            settings.frontWidthKm = frontBaseline_.widthKm;
            settings.frontStrength = frontBaseline_.strength;
            settings.frontInitialPositionKm = frontBaseline_.initialPositionKm;
            state.frontPositionKm = frontBaseline_.statePositionKm;
            state.frontStrength = frontBaseline_.stateStrength;
            frontBaseline_.active = false;
        }
        if (stormBaseline_.active) {
            settings.stormEnabled = stormBaseline_.enabled;
            settings.stormInitialStrength = stormBaseline_.initialStrength;
            settings.stormRadiusKm = stormBaseline_.radiusKm;
            state.stormCenterXKm = stormBaseline_.centerXKm;
            state.stormCenterZKm = stormBaseline_.centerZKm;
            stormBaseline_.active = false;
        }
        return;
    }

    const float dt = std::max(dtSeconds, 0.0f);
    const float simDt = dt * std::clamp(settings.timeScale, 0.0f, 20.0f);
    float pressure = 0.0f, temp = 0.0f, humidity = 0.0f, vertical = 0.0f;
    float convection = 0.0f, windX = 0.0f, windZ = 0.0f, precip = 0.0f;
    int bestFront = -1;
    float bestFrontStrength = 0.0f;
    int bestStorm = -1;
    float bestStormStrength = 0.0f;

    for (size_t i = 0; i < regions_.size(); ++i) {
        WeatherRegion& r = regions_[i];
        r.sanitize();
        if (!r.enabled) continue;
        const float s = std::clamp(r.strength, 0.0f, 1.5f);
        if (s <= 1.0e-4f) continue;
        pressure += r.pressureDeltaHpa * s;
        temp += r.temperatureDeltaC * s;
        humidity += r.humidityDelta * s;
        vertical += r.verticalMotion * s * 0.65f;
        convection += r.convectionDelta * s;
        windX += r.windX * s;
        windZ += r.windZ * s;
        precip += r.precipitationDelta * s;
        if (weatherRegionIsFront(r.type)) {
            // Authored fronts advance along their normal at their speed;
            // map points follow so map and simulation stay synchronized.
            const float rad = r.directionDeg * 0.017453292519943295f;
            const float nx = std::cos(rad), nz = std::sin(rad);
            const float step = r.speedKmh * simDt / 3600.0f;
            r.xKm += nx * step;
            r.zKm += nz * step;
            for (int p = 0; p < r.pointCount; ++p) {
                r.points[static_cast<size_t>(p)].x += nx * step;
                r.points[static_cast<size_t>(p)].y += nz * step;
            }
            if (s > bestFrontStrength) {
                bestFrontStrength = s;
                bestFront = static_cast<int>(i);
            }
        } else if (r.type == WeatherRegionType::StormCell) {
            // Storm cell advects with the evolved wind (simulation time).
            r.xKm += state.windX * simDt * 0.001f;
            r.zKm += state.windZ * simDt * 0.001f;
            if (s > bestStormStrength) {
                bestStormStrength = s;
                bestStorm = static_cast<int>(i);
            }
        }
    }
    state.forcingPressureHpa = std::clamp(pressure, -40.0f, 40.0f);
    state.forcingTemperatureC = std::clamp(temp, -20.0f, 20.0f);
    state.forcingHumidity = std::clamp(humidity, -0.5f, 0.5f);
    state.forcingVerticalMotion = std::clamp(vertical, -0.8f, 0.8f);
    state.forcingConvection = std::clamp(convection, -0.6f, 0.9f);
    state.forcingWindX = std::clamp(windX, -30.0f, 30.0f);
    state.forcingWindZ = std::clamp(windZ, -30.0f, 30.0f);
    state.forcingPrecipitation = std::clamp(precip, -0.4f, 0.9f);

    if (bestFront >= 0) {
        if (!frontBaseline_.active) {
            frontBaseline_.active = true;
            frontBaseline_.enabled = settings.frontEnabled;
            frontBaseline_.directionDeg = settings.frontDirectionDeg;
            frontBaseline_.speedKmh = settings.frontSpeedKmh;
            frontBaseline_.widthKm = settings.frontWidthKm;
            frontBaseline_.strength = settings.frontStrength;
            frontBaseline_.initialPositionKm = settings.frontInitialPositionKm;
            frontBaseline_.statePositionKm = state.frontPositionKm;
            frontBaseline_.stateStrength = state.frontStrength;
        }
        WeatherRegion& r = regions_[static_cast<size_t>(bestFront)];
        settings.frontEnabled = true;
        settings.frontDirectionDeg = r.directionDeg;
        settings.frontSpeedKmh = r.speedKmh;
        settings.frontWidthKm = std::max(r.widthKm, 10.0f);
        settings.frontStrength = std::clamp(r.strength, 0.0f, 1.0f);
        const float rad = r.directionDeg * 0.017453292519943295f;
        const float signedPos = r.xKm * std::cos(rad) + r.zKm * std::sin(rad);
        settings.frontInitialPositionKm = signedPos;
        state.frontPositionKm = signedPos;
        state.frontStrength = std::clamp(r.strength, 0.0f, 1.0f);
    } else if (frontBaseline_.active) {
        settings.frontEnabled = frontBaseline_.enabled;
        settings.frontDirectionDeg = frontBaseline_.directionDeg;
        settings.frontSpeedKmh = frontBaseline_.speedKmh;
        settings.frontWidthKm = frontBaseline_.widthKm;
        settings.frontStrength = frontBaseline_.strength;
        settings.frontInitialPositionKm = frontBaseline_.initialPositionKm;
        state.frontPositionKm = frontBaseline_.statePositionKm;
        state.frontStrength = frontBaseline_.stateStrength;
        frontBaseline_.active = false;
    }
    if (bestStorm >= 0) {
        if (!stormBaseline_.active) {
            stormBaseline_.active = true;
            stormBaseline_.enabled = settings.stormEnabled;
            stormBaseline_.initialStrength = settings.stormInitialStrength;
            stormBaseline_.radiusKm = settings.stormRadiusKm;
            stormBaseline_.centerXKm = state.stormCenterXKm;
            stormBaseline_.centerZKm = state.stormCenterZKm;
        }
        WeatherRegion& r = regions_[static_cast<size_t>(bestStorm)];
        settings.stormEnabled = true;
        settings.stormRadiusKm = r.extentKm;
        settings.stormInitialStrength = std::clamp(r.strength, 0.0f, 1.0f);
        state.stormCenterXKm = r.xKm;
        state.stormCenterZKm = r.zKm;
        state.stormRadiusKm = r.extentKm;
        state.stormIntensity =
            std::max(state.stormIntensity, std::clamp(r.strength, 0.0f, 1.0f));
    } else if (stormBaseline_.active) {
        settings.stormEnabled = stormBaseline_.enabled;
        settings.stormInitialStrength = stormBaseline_.initialStrength;
        settings.stormRadiusKm = stormBaseline_.radiusKm;
        state.stormCenterXKm = stormBaseline_.centerXKm;
        state.stormCenterZKm = stormBaseline_.centerZKm;
        stormBaseline_.active = false;
    }
}

WeatherLabSample WeatherLabModel::sampleAtmosphere(
    const WeatherEvolutionState& state, float xKm, float zKm,
    float altitudeM) const {
    WeatherLabSample out;
    out.altitudeM = std::max(altitudeM, 0.0f);
    out.temperatureC = state.temperatureC;
    out.humidity = std::clamp(state.humidity, 0.0f, 1.0f);
    out.pressureHpa = state.pressureHpa;
    out.windSpeed = std::sqrt(state.windX * state.windX +
                              state.windZ * state.windZ);
    out.windDirDeg = std::atan2(state.windZ, state.windX) * 57.29578f;
    if (out.windDirDeg < 0.0f) out.windDirDeg += 360.0f;
    out.verticalMotion = state.verticalMotion;
    out.stability = state.stability;
    out.convection = state.convection;
    out.cloudDevelopment = state.cloudDevelopment;
    out.precipitationPotential = state.precipitationPotential;
    out.precipitationRate = state.precipitationRate;
    out.stormIntensity = state.stormIntensity;
    out.surfaceWetness = state.surfaceWetness;
    out.visibilityKm = state.visibilityKm;

    float frontInfl = 0.0f;
    float stormInfl = 0.0f;
    float localWindX = state.windX;
    float localWindZ = state.windZ;
    float localTemp = out.temperatureC;
    float localHumidity = out.humidity;
    float localPressure = out.pressureHpa;
    float localVertical = out.verticalMotion;
    float localConvection = out.convection;
    float localPrecip = out.precipitationPotential;
    float localCloud = out.cloudDevelopment;

    for (const WeatherRegion& r : regions_) {
        if (!r.enabled) continue;
        const float s = std::clamp(r.strength, 0.0f, 1.5f);
        float infl = 0.0f;
        if (weatherRegionIsFront(r.type)) {
            infl = frontRegionInfluence(r, xKm, zKm);
            frontInfl = std::max(frontInfl, infl);
        } else {
            const float dx = xKm - r.xKm;
            const float dz = zKm - r.zKm;
            const float radius = std::max(r.extentKm, 5.0f);
            infl = s * std::exp(-(dx * dx + dz * dz) /
                                (radius * radius));
            if (r.type == WeatherRegionType::StormCell) {
                stormInfl = std::max(stormInfl, infl);
            }
        }
        if (infl <= 1.0e-4f) continue;
        localTemp += r.temperatureDeltaC * infl;
        localHumidity += r.humidityDelta * infl;
        localPressure += r.pressureDeltaHpa * infl;
        localVertical += r.verticalMotion * infl;
        localConvection += r.convectionDelta * infl;
        localPrecip += r.precipitationDelta * infl;
        localCloud += std::max(r.humidityDelta + r.convectionDelta * 0.6f +
                               r.verticalMotion * 0.5f, 0.0f) * infl;
        localWindX += r.windX * infl;
        localWindZ += r.windZ * infl;
    }

    const float alt = out.altitudeM;
    out.temperatureC = localTemp - 0.0065f * alt;
    out.pressureHpa = localPressure * std::exp(-alt / 8000.0f);
    out.humidity = std::clamp(localHumidity * std::exp(-alt / 6500.0f),
                              0.0f, 1.0f);
    out.windSpeed = std::sqrt(localWindX * localWindX + localWindZ * localWindZ);
    out.windDirDeg = std::atan2(localWindZ, localWindX) * 57.29578f;
    if (out.windDirDeg < 0.0f) out.windDirDeg += 360.0f;
    out.verticalMotion = std::clamp(localVertical, -1.0f, 1.0f);
    out.stability = std::clamp(state.stability +
                               (-localConvection + state.convection) * 0.15f,
                               0.0f, 1.0f);
    out.convection = std::clamp(localConvection, 0.0f, 1.5f);
    out.cloudDevelopment = std::clamp(localCloud, 0.0f, 1.0f);
    const float lowLayer = std::clamp(1.0f - alt / 9000.0f, 0.0f, 1.0f);
    out.cloudCoverage = std::clamp(0.10f + 0.85f * out.cloudDevelopment *
                                   lowLayer, 0.0f, 1.0f);
    out.precipitationPotential = std::clamp(localPrecip, 0.0f, 1.0f);
    out.precipitationRate = std::clamp(
        state.precipitationRate * (0.35f + 0.65f * out.precipitationPotential) *
        lowLayer, 0.0f, 4.0f);
    out.stormIntensity = std::clamp(
        std::max(state.stormIntensity, stormInfl), 0.0f, 1.0f);
    out.frontInfluence = std::clamp(frontInfl, 0.0f, 1.0f);
    out.stormInfluence = std::clamp(stormInfl, 0.0f, 1.0f);
    out.visibilityKm = std::clamp(
        state.visibilityKm * (1.0f - 0.35f * out.precipitationRate / 4.0f) *
        (1.0f - 0.25f * out.humidity * out.surfaceWetness),
        0.2f, 60.0f);
    out.fogDensity = std::clamp(
        0.00002f + 0.00018f * out.humidity * out.humidity *
        (0.4f + 0.6f * out.surfaceWetness) + 0.00006f * frontInfl,
        0.0f, 0.01f);
    return out;
}

std::vector<WeatherLabSample> WeatherLabModel::sampleCrossSection(
    const WeatherEvolutionState& state, float xKm, float zKm,
    float altitudeMaxM, int samples) const {
    const int n = std::clamp(samples, 2, 128);
    const float top = std::max(altitudeMaxM, 100.0f);
    std::vector<WeatherLabSample> out;
    out.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        out.push_back(sampleAtmosphere(state, xKm, zKm, top * t));
    }
    return out;
}

void WeatherLabModel::captureCheckpoint(const WeatherEvolution& evolution,
                                        const std::string& name) {
    if (checkpoints_.size() >= 16) {
        checkpoints_.erase(checkpoints_.begin());
    }
    WeatherLabCheckpoint cp;
    cp.name = name.empty()
        ? ("Checkpoint " + std::to_string(checkpoints_.size() + 1))
        : name;
    cp.settings = evolution.settings();
    cp.state = evolution.state();
    cp.regions = regions_;
    checkpoints_.push_back(std::move(cp));
}

bool WeatherLabModel::restoreCheckpoint(size_t index,
                                        WeatherEvolution& evolution) {
    if (index >= checkpoints_.size()) return false;
    const WeatherLabCheckpoint& cp = checkpoints_[index];
    evolution.settings() = cp.settings;
    evolution.settings().sanitize();
    evolution.state() = cp.state;
    evolution.updateStage();
    regions_ = cp.regions;
    for (WeatherRegion& r : regions_) r.sanitize();
    if (selected_ >= static_cast<int>(regions_.size())) {
        selected_ = regions_.empty() ? -1 : static_cast<int>(regions_.size()) - 1;
    }
    return true;
}

void WeatherLabModel::captureExperiment(int slot,
                                        const WeatherEvolution& evolution) {
    WeatherLabExperiment& exp = experiments_[slot == 1 ? 1 : 0];
    exp.valid = true;
    exp.name = (slot == 1 ? "Experiment B" : "Experiment A");
    exp.settings = evolution.settings();
    exp.state = evolution.state();
    exp.regions = regions_;
}

bool WeatherLabModel::applyExperiment(int slot, WeatherEvolution& evolution) {
    const WeatherLabExperiment& exp = experiments_[slot == 1 ? 1 : 0];
    if (!exp.valid) return false;
    evolution.settings() = exp.settings;
    evolution.settings().sanitize();
    evolution.state() = exp.state;
    evolution.updateStage();
    regions_ = exp.regions;
    for (WeatherRegion& r : regions_) r.sanitize();
    if (selected_ >= static_cast<int>(regions_.size())) {
        selected_ = regions_.empty() ? -1 : static_cast<int>(regions_.size()) - 1;
    }
    return true;
}

std::string WeatherLabModel::serialize(const WeatherEvolution& evolution) const {
    Value root = jobject();
    documentJsonSetMember(root, "format", jstr("vkweatherlab"));
    documentJsonSetMember(root, "version", jnum(1.0));
    documentJsonSetMember(root, "name", jstr(name_));
    documentJsonSetMember(root, "settings",
                          serializeSettingsValue(evolution.settings()));
    documentJsonSetMember(root, "state", serializeStateValue(evolution.state()));
    Value base = jobject();
    documentJsonSetMember(base, "frontActive", jbool(frontBaseline_.active));
    documentJsonSetMember(base, "frontEnabled", jbool(frontBaseline_.enabled));
    documentJsonSetMember(base, "frontDirectionDeg", jnum(frontBaseline_.directionDeg));
    documentJsonSetMember(base, "frontSpeedKmh", jnum(frontBaseline_.speedKmh));
    documentJsonSetMember(base, "frontWidthKm", jnum(frontBaseline_.widthKm));
    documentJsonSetMember(base, "frontStrength", jnum(frontBaseline_.strength));
    documentJsonSetMember(base, "frontInitialPositionKm",
                          jnum(frontBaseline_.initialPositionKm));
    documentJsonSetMember(base, "frontStatePositionKm",
                          jnum(frontBaseline_.statePositionKm));
    documentJsonSetMember(base, "frontStateStrength",
                          jnum(frontBaseline_.stateStrength));
    documentJsonSetMember(base, "stormActive", jbool(stormBaseline_.active));
    documentJsonSetMember(base, "stormEnabled", jbool(stormBaseline_.enabled));
    documentJsonSetMember(base, "stormInitialStrength",
                          jnum(stormBaseline_.initialStrength));
    documentJsonSetMember(base, "stormRadiusKm", jnum(stormBaseline_.radiusKm));
    documentJsonSetMember(base, "stormCenterXKm", jnum(stormBaseline_.centerXKm));
    documentJsonSetMember(base, "stormCenterZKm", jnum(stormBaseline_.centerZKm));
    documentJsonSetMember(root, "baseline", std::move(base));
    documentJsonSetMember(root, "regions", serializeRegionsValue(regions_));
    Value cps = jarray();
    for (const WeatherLabCheckpoint& cp : checkpoints_) {
        cps.array.push_back(serializeCheckpoint(cp));
    }
    documentJsonSetMember(root, "checkpoints", std::move(cps));
    return documentJsonString(root);
}

bool WeatherLabModel::deserialize(const std::string& json,
                                  WeatherEvolution& evolution,
                                  std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "root must be an object";
        return false;
    }
    std::string format;
    if (!readStr(root, "format", format) || format != "vkweatherlab") {
        if (error) *error = "not a vkweatherlab document";
        return false;
    }
    double version = 0.0;
    if (!documentJsonReadNumber(root, "version", version) ||
        std::fabs(version - 1.0) > 1.0e-6) {
        if (error) *error = "unsupported weather lab version";
        return false;
    }
    std::string scenarioName = name_;
    readStr(root, "name", scenarioName);
    WeatherEvolutionSettings settings = evolution.settings();
    WeatherEvolutionState state = evolution.state();
    const Value* settingsNode = documentJsonMember(root, "settings");
    if (settingsNode && !parseSettings(*settingsNode, settings)) {
        if (error) *error = "invalid settings block";
        return false;
    }
    const Value* stateNode = documentJsonMember(root, "state");
    if (stateNode && !parseState(*stateNode, state)) {
        if (error) *error = "invalid state block";
        return false;
    }
    std::vector<WeatherRegion> regions;
    const Value* regionsNode = documentJsonMember(root, "regions");
    if (regionsNode && !parseRegions(*regionsNode, regions)) {
        if (error) *error = "invalid regions block";
        return false;
    }
    if (regions.size() > 16) regions.resize(16);
    std::vector<WeatherLabCheckpoint> checkpoints;
    const Value* cpsNode = documentJsonMember(root, "checkpoints");
    if (cpsNode && cpsNode->isArray()) {
        for (const Value& node : cpsNode->array) {
            if (!node.isObject()) continue;
            WeatherLabCheckpoint cp;
            readStr(node, "name", cp.name);
            const Value* sNode = documentJsonMember(node, "settings");
            if (sNode) parseSettings(*sNode, cp.settings);
            const Value* stNode = documentJsonMember(node, "state");
            if (stNode) parseState(*stNode, cp.state);
            const Value* rNode = documentJsonMember(node, "regions");
            if (rNode) parseRegions(*rNode, cp.regions);
            checkpoints.push_back(std::move(cp));
            if (checkpoints.size() >= 16) break;
        }
    }
    BaselineFront parsedFront;
    BaselineStorm parsedStorm;
    const Value* baseNode = documentJsonMember(root, "baseline");
    if (baseNode && baseNode->isObject()) {
        readBoolVal(*baseNode, "frontActive", parsedFront.active);
        readBoolVal(*baseNode, "frontEnabled", parsedFront.enabled);
        readNum(*baseNode, "frontDirectionDeg", parsedFront.directionDeg);
        readNum(*baseNode, "frontSpeedKmh", parsedFront.speedKmh);
        readNum(*baseNode, "frontWidthKm", parsedFront.widthKm);
        readNum(*baseNode, "frontStrength", parsedFront.strength);
        readNum(*baseNode, "frontInitialPositionKm",
                parsedFront.initialPositionKm);
        readNum(*baseNode, "frontStatePositionKm", parsedFront.statePositionKm);
        readNum(*baseNode, "frontStateStrength", parsedFront.stateStrength);
        readBoolVal(*baseNode, "stormActive", parsedStorm.active);
        readBoolVal(*baseNode, "stormEnabled", parsedStorm.enabled);
        readNum(*baseNode, "stormInitialStrength", parsedStorm.initialStrength);
        readNum(*baseNode, "stormRadiusKm", parsedStorm.radiusKm);
        readNum(*baseNode, "stormCenterXKm", parsedStorm.centerXKm);
        readNum(*baseNode, "stormCenterZKm", parsedStorm.centerZKm);
    }
    settings.sanitize();
    evolution.settings() = settings;
    evolution.state() = state;
    evolution.updateStage();
    regions_ = std::move(regions);
    checkpoints_ = std::move(checkpoints);
    selected_ = regions_.empty() ? -1 : 0;
    name_ = scenarioName.empty() ? "Weather Lab Experiment" : scenarioName;
    if (name_.size() > 72) name_.resize(72);
    frontBaseline_ = parsedFront;
    stormBaseline_ = parsedStorm;
    experiments_[0] = WeatherLabExperiment{};
    experiments_[1] = WeatherLabExperiment{};
    return true;
}

bool WeatherLabModel::saveScenario(const std::string& path,
                                   const WeatherEvolution& evolution,
                                   std::string* error) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        if (error) *error = "cannot open scenario for writing";
        return false;
    }
    out << serialize(evolution);
    if (!out) {
        if (error) *error = "write failed";
        return false;
    }
    return true;
}

bool WeatherLabModel::loadScenario(const std::string& path,
                                   WeatherEvolution& evolution,
                                   std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open scenario file";
        return false;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return deserialize(ss.str(), evolution, error);
}

void WeatherLabModel::resetAll() {
    name_ = "Weather Lab Experiment";
    regions_.clear();
    selected_ = -1;
    checkpoints_.clear();
    experiments_[0] = WeatherLabExperiment{};
    experiments_[1] = WeatherLabExperiment{};
    frontBaseline_ = BaselineFront{};
    stormBaseline_ = BaselineStorm{};
}
