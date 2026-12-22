#include "src/world/weather/document/WeatherDocumentMetadata.hpp"

#include <cmath>
#include <utility>

#include "src/core/io/DocumentJson.hpp"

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
    documentJsonSetMember(out, "id", gvString(id));
    documentJsonSetMember(out, "name", gvString(name));
    documentJsonSetMember(out, "description", gvString(description));
    geojson::Value classification;
    classification.type = geojson::Value::Type::Object;
    documentJsonSetMember(classification, "system", gvString(classificationSystem));
    documentJsonSetMember(classification, "codes", gvArray(classificationCodes));
    documentJsonSetMember(classification, "regions", gvArray(regions));
    documentJsonSetMember(out, "classification", std::move(classification));
    if (latitudeDeg) documentJsonSetMember(out, "latitudeDeg", gvNumber(*latitudeDeg));
    if (longitudeDeg) documentJsonSetMember(out, "longitudeDeg", gvNumber(*longitudeDeg));
    if (elevationMeters)
        documentJsonSetMember(out, "elevationMeters", gvNumber(*elevationMeters));
    documentJsonSetMember(out, "hemisphere", gvString(climateHemisphereName(hemisphere)));
    documentJsonSetMember(out, "annualTemperatureRangeC", [&] {
        geojson::Value range;
        range.type = geojson::Value::Type::Object;
        documentJsonSetMember(range, "min", gvNumber(annualTemperatureMinC));
        documentJsonSetMember(range, "max", gvNumber(annualTemperatureMaxC));
        return range;
    }());
    documentJsonSetMember(out, "annualPrecipitationMm", [&] {
        geojson::Value range;
        range.type = geojson::Value::Type::Object;
        documentJsonSetMember(range, "min", gvNumber(annualPrecipitationMinMm));
        documentJsonSetMember(range, "max", gvNumber(annualPrecipitationMaxMm));
        return range;
    }());
    documentJsonSetMember(out, "humidityCharacteristics",
                       gvString(humidityCharacteristics));
    documentJsonSetMember(out, "characteristics", gvString(characteristics));
    if (extraFields.isObject()) {
        static const char* known[] = {
            "id", "name", "description", "classification", "latitudeDeg",
            "longitudeDeg", "elevationMeters", "hemisphere",
            "annualTemperatureRangeC", "annualPrecipitationMm",
            "humidityCharacteristics", "characteristics"};
        for (const auto& [key, value] : extraFields.object) {
            bool skip = false;
            for (const char* k : known) if (key == k) { skip = true; break; }
            if (!skip) documentJsonSetMember(out, key, value);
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
    documentJsonReadString(node, "id", loaded.id);
    documentJsonReadString(node, "name", loaded.name);
    documentJsonReadString(node, "description", loaded.description);
    if (const geojson::Value* cls = documentJsonMember(node, "classification")) {
        if (!cls->isObject()) {
            if (error) *error = "metadata.classification must be a JSON object";
            return false;
        }
        documentJsonReadString(*cls, "system", loaded.classificationSystem);
        if (!readStringArray(documentJsonMember(*cls, "codes"),
                             loaded.classificationCodes, "classification.codes",
                             error))
            return false;
        if (!readStringArray(documentJsonMember(*cls, "regions"),
                             loaded.regions, "classification.regions", error))
            return false;
    }
    double number = 0.0;
    if (documentJsonReadNumber(node, "latitudeDeg", number)) {
        loaded.latitudeDeg = number;
    } else if (documentJsonMember(node, "latitudeDeg")) {
        if (error) *error = "metadata.latitudeDeg must be a number";
        return false;
    }
    if (documentJsonReadNumber(node, "longitudeDeg", number)) {
        loaded.longitudeDeg = number;
    } else if (documentJsonMember(node, "longitudeDeg")) {
        if (error) *error = "metadata.longitudeDeg must be a number";
        return false;
    }
    if (documentJsonReadNumber(node, "elevationMeters", number)) {
        loaded.elevationMeters = number;
    } else if (documentJsonMember(node, "elevationMeters")) {
        if (error) *error = "metadata.elevationMeters must be a number";
        return false;
    }
    std::string hemisphereName;
    if (documentJsonReadString(node, "hemisphere", hemisphereName)) {
        if (!climateHemisphereFromName(hemisphereName, loaded.hemisphere)) {
            if (error) *error = "metadata.hemisphere is invalid: " + hemisphereName;
            return false;
        }
    }
    if (const geojson::Value* range =
            documentJsonMember(node, "annualTemperatureRangeC")) {
        if (!range->isObject() ||
            !documentJsonReadNumber(*range, "min", loaded.annualTemperatureMinC) ||
            !documentJsonReadNumber(*range, "max", loaded.annualTemperatureMaxC)) {
            if (error) *error = "metadata.annualTemperatureRangeC invalid";
            return false;
        }
    }
    if (const geojson::Value* range =
            documentJsonMember(node, "annualPrecipitationMm")) {
        if (!range->isObject() ||
            !documentJsonReadNumber(*range, "min", loaded.annualPrecipitationMinMm) ||
            !documentJsonReadNumber(*range, "max", loaded.annualPrecipitationMaxMm)) {
            if (error) *error = "metadata.annualPrecipitationMm invalid";
            return false;
        }
    } else {
        if (documentJsonReadNumber(node, "annualPrecipitationMm",
                                loaded.annualPrecipitationMinMm)) {
            loaded.annualPrecipitationMaxMm = loaded.annualPrecipitationMinMm;
        }
    }
    documentJsonReadString(node, "humidityCharacteristics",
                        loaded.humidityCharacteristics);
    documentJsonReadString(node, "characteristics", loaded.characteristics);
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
        if (!skip) documentJsonSetMember(extras, key, value);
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
