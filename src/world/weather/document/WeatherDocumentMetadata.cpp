#include "src/world/weather/document/WeatherDocumentMetadata.hpp"

#include <cmath>
#include <utility>

#include "src/world/scenes/document/SceneJson.hpp"

namespace {
geojson::Value gvString(const std::string& text) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = text;
    return v;
}
geojson::Value gvNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}
geojson::Value gvArray(const std::vector<std::string>& items) {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    for (const std::string& item : items) v.array.push_back(gvString(item));
    return v;
}
bool readStringArray(const geojson::Value* node, std::vector<std::string>& out,
                     const char* name, std::string* error) {
    if (!node) return true;
    if (!node->isArray()) {
        if (error) *error = std::string("metadata.") + name + " must be an array";
        return false;
    }
    out.clear();
    for (const geojson::Value& item : node->array) {
        if (item.type != geojson::Value::Type::String || item.string.empty()) {
            if (error) *error = std::string("metadata.") + name +
                                " entries must be non-empty strings";
            return false;
        }
        out.push_back(item.string);
    }
    return true;
}
} // namespace

WeatherDocumentMetadata::WeatherDocumentMetadata() {
    extraFields.type = geojson::Value::Type::Object;
}

bool WeatherDocumentMetadata::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("weather metadata.id is empty");
    if (name.empty()) return fail("weather metadata.name is empty");
    if (description.empty()) return fail("weather metadata.description is empty");
    if (classificationSystem.empty())
        return fail("weather metadata.classification.system is empty");
    if (classificationCodes.empty())
        return fail("weather metadata.classification.codes is empty");
    if (regions.empty()) return fail("weather metadata.classification.regions is empty");
    if (latitudeDeg && (!std::isfinite(*latitudeDeg) || *latitudeDeg < -90.0 ||
                        *latitudeDeg > 90.0))
        return fail("weather metadata.latitudeDeg out of range (-90..90)");
    if (longitudeDeg && (!std::isfinite(*longitudeDeg) || *longitudeDeg < -180.0 ||
                         *longitudeDeg > 180.0))
        return fail("weather metadata.longitudeDeg out of range (-180..180)");
    if (elevationMeters && (!std::isfinite(*elevationMeters) ||
                            *elevationMeters < -500.0 || *elevationMeters > 9000.0))
        return fail("weather metadata.elevationMeters out of range (-500..9000)");
    if (static_cast<int>(hemisphere) < 0 ||
        static_cast<int>(hemisphere) >= kClimateHemisphereCount)
        return fail("weather metadata.hemisphere invalid");
    if (!std::isfinite(annualTemperatureMinC) ||
        !std::isfinite(annualTemperatureMaxC) ||
        annualTemperatureMinC > annualTemperatureMaxC)
        return fail("weather metadata annual temperature range invalid");
    if (!std::isfinite(annualPrecipitationMinMm) ||
        !std::isfinite(annualPrecipitationMaxMm) ||
        annualPrecipitationMinMm < 0.0 ||
        annualPrecipitationMinMm > annualPrecipitationMaxMm)
        return fail("weather metadata annual precipitation range invalid");
    if (humidityCharacteristics.empty())
        return fail("weather metadata.humidityCharacteristics is empty");
    if (characteristics.empty())
        return fail("weather metadata.characteristics is empty");
    return true;
}

geojson::Value WeatherDocumentMetadata::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    sceneJsonSetMember(out, "id", gvString(id));
    sceneJsonSetMember(out, "name", gvString(name));
    sceneJsonSetMember(out, "description", gvString(description));
    geojson::Value classification;
    classification.type = geojson::Value::Type::Object;
    sceneJsonSetMember(classification, "system", gvString(classificationSystem));
    sceneJsonSetMember(classification, "codes", gvArray(classificationCodes));
    sceneJsonSetMember(classification, "regions", gvArray(regions));
    sceneJsonSetMember(out, "classification", std::move(classification));
    if (latitudeDeg) sceneJsonSetMember(out, "latitudeDeg", gvNumber(*latitudeDeg));
    if (longitudeDeg) sceneJsonSetMember(out, "longitudeDeg", gvNumber(*longitudeDeg));
    if (elevationMeters)
        sceneJsonSetMember(out, "elevationMeters", gvNumber(*elevationMeters));
    sceneJsonSetMember(out, "hemisphere", gvString(climateHemisphereName(hemisphere)));
    sceneJsonSetMember(out, "annualTemperatureRangeC", [&] {
        geojson::Value range;
        range.type = geojson::Value::Type::Object;
        sceneJsonSetMember(range, "min", gvNumber(annualTemperatureMinC));
        sceneJsonSetMember(range, "max", gvNumber(annualTemperatureMaxC));
        return range;
    }());
    sceneJsonSetMember(out, "annualPrecipitationMm", [&] {
        geojson::Value range;
        range.type = geojson::Value::Type::Object;
        sceneJsonSetMember(range, "min", gvNumber(annualPrecipitationMinMm));
        sceneJsonSetMember(range, "max", gvNumber(annualPrecipitationMaxMm));
        return range;
    }());
    sceneJsonSetMember(out, "humidityCharacteristics",
                       gvString(humidityCharacteristics));
    sceneJsonSetMember(out, "characteristics", gvString(characteristics));
    if (extraFields.isObject()) {
        static const char* known[] = {
            "id", "name", "description", "classification", "latitudeDeg",
            "longitudeDeg", "elevationMeters", "hemisphere",
            "annualTemperatureRangeC", "annualPrecipitationMm",
            "humidityCharacteristics", "characteristics"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) sceneJsonSetMember(out, key, value);
        }
    }
    return out;
}

bool WeatherDocumentMetadata::fromJson(const geojson::Value& node,
                                       WeatherDocumentMetadata& out,
                                       std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "weather metadata must be a JSON object";
        return false;
    }
    WeatherDocumentMetadata loaded;
    sceneJsonReadString(node, "id", loaded.id);
    sceneJsonReadString(node, "name", loaded.name);
    sceneJsonReadString(node, "description", loaded.description);
    if (const geojson::Value* cls = sceneJsonMember(node, "classification")) {
        if (!cls->isObject()) {
            if (error) *error = "metadata.classification must be a JSON object";
            return false;
        }
        sceneJsonReadString(*cls, "system", loaded.classificationSystem);
        if (!readStringArray(sceneJsonMember(*cls, "codes"),
                             loaded.classificationCodes, "classification.codes",
                             error))
            return false;
        if (!readStringArray(sceneJsonMember(*cls, "regions"),
                             loaded.regions, "classification.regions", error))
            return false;
    }
    double number = 0.0;
    if (sceneJsonReadNumber(node, "latitudeDeg", number)) {
        loaded.latitudeDeg = number;
    } else if (sceneJsonMember(node, "latitudeDeg")) {
        if (error) *error = "metadata.latitudeDeg must be a number";
        return false;
    }
    if (sceneJsonReadNumber(node, "longitudeDeg", number)) {
        loaded.longitudeDeg = number;
    } else if (sceneJsonMember(node, "longitudeDeg")) {
        if (error) *error = "metadata.longitudeDeg must be a number";
        return false;
    }
    if (sceneJsonReadNumber(node, "elevationMeters", number)) {
        loaded.elevationMeters = number;
    } else if (sceneJsonMember(node, "elevationMeters")) {
        if (error) *error = "metadata.elevationMeters must be a number";
        return false;
    }
    std::string hemisphereName;
    if (sceneJsonReadString(node, "hemisphere", hemisphereName)) {
        if (!climateHemisphereFromName(hemisphereName, loaded.hemisphere)) {
            if (error) *error = "metadata.hemisphere is invalid: " + hemisphereName;
            return false;
        }
    }
    if (const geojson::Value* range =
            sceneJsonMember(node, "annualTemperatureRangeC")) {
        if (!range->isObject() ||
            !sceneJsonReadNumber(*range, "min", loaded.annualTemperatureMinC) ||
            !sceneJsonReadNumber(*range, "max", loaded.annualTemperatureMaxC)) {
            if (error) *error = "metadata.annualTemperatureRangeC invalid";
            return false;
        }
    }
    if (const geojson::Value* range =
            sceneJsonMember(node, "annualPrecipitationMm")) {
        if (!range->isObject() ||
            !sceneJsonReadNumber(*range, "min", loaded.annualPrecipitationMinMm) ||
            !sceneJsonReadNumber(*range, "max", loaded.annualPrecipitationMaxMm)) {
            if (error) *error = "metadata.annualPrecipitationMm invalid";
            return false;
        }
    } else {
        if (sceneJsonReadNumber(node, "annualPrecipitationMm",
                                loaded.annualPrecipitationMinMm)) {
            loaded.annualPrecipitationMaxMm = loaded.annualPrecipitationMinMm;
        }
    }
    sceneJsonReadString(node, "humidityCharacteristics",
                        loaded.humidityCharacteristics);
    sceneJsonReadString(node, "characteristics", loaded.characteristics);
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {
        "id", "name", "description", "classification", "latitudeDeg",
        "longitudeDeg", "elevationMeters", "hemisphere",
        "annualTemperatureRangeC", "annualPrecipitationMm",
        "humidityCharacteristics", "characteristics"};
    for (const auto& [key, value] : node.object) {
        bool skip = false;
        for (const char* k : known) if (key == k) { skip = true; break; }
        if (!skip) sceneJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = std::move(loaded);
    return true;
}
