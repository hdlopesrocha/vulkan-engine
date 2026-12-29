#include "src/world/vehicles/VehicleCompatibility.hpp"

#include "src/core/io/DocumentJson.hpp"

#include <cctype>
#include <cmath>

namespace {

std::string normalize(const std::string& text) {
    std::string out;
    for (unsigned char c : text) {
        if (c == '-' || c == '_' || std::isspace(c)) continue;
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

const geojson::Value* findRecursive(const geojson::Value& value,
                                    const std::string& normalizedKey,
                                    int depth) {
    if (!value.isObject() || depth > 4) return nullptr;
    for (const auto& [name, child] : value.object) {
        if (normalize(name) == normalizedKey) return &child;
    }
    for (const auto& [name, child] : value.object) {
        (void)name;
        if (child.isObject()) {
            if (const geojson::Value* found =
                    findRecursive(child, normalizedKey, depth + 1))
                return found;
        }
    }
    return nullptr;
}

bool valuesEqual(const geojson::Value& actual, const geojson::Value& expected) {
    if (actual.type == geojson::Value::Type::Number &&
        expected.type == geojson::Value::Type::Number)
        return std::fabs(actual.number - expected.number) <= 1.0e-4;
    if (actual.type == geojson::Value::Type::String &&
        expected.type == geojson::Value::Type::String)
        return normalize(actual.string) == normalize(expected.string);
    if (actual.type == geojson::Value::Type::Bool &&
        expected.type == geojson::Value::Type::Bool)
        return actual.boolean == expected.boolean;
    return false;
}

bool inArray(const geojson::Value& array, const geojson::Value& actual) {
    if (!array.isArray()) return false;
    for (const geojson::Value& entry : array.array)
        if (valuesEqual(actual, entry)) return true;
    return false;
}

} // namespace

const geojson::Value* VehicleCompatibility::findConfigValue(
    const geojson::Value& config, const std::string& key) {
    return findRecursive(config, normalize(key), 0);
}

bool VehicleCompatibility::configString(const geojson::Value& config,
                                        const std::string& key,
                                        std::string& out) {
    const geojson::Value* value = findConfigValue(config, key);
    if (!value || value->type != geojson::Value::Type::String) return false;
    out = value->string;
    return true;
}

bool VehicleCompatibility::configNumber(const geojson::Value& config,
                                        const std::string& key, float& out) {
    const geojson::Value* value = findConfigValue(config, key);
    if (!value || value->type != geojson::Value::Type::Number ||
        !std::isfinite(value->number))
        return false;
    out = static_cast<float>(value->number);
    return true;
}

VehicleCompatibilityResult VehicleCompatibility::check(
    const VehiclePartDefinition& part, const VehicleAssembly& vehicle) {
    VehicleCompatibilityResult result;
    const std::string vehicleCategory = normalize(vehicle.category());
    if (!part.vehicleCategories.empty()) {
        bool match = false;
        for (const std::string& category : part.vehicleCategories)
            if (normalize(category) == vehicleCategory) match = true;
        if (!match) {
            result.compatible = false;
            result.reason = "requires vehicle category in [";
            for (size_t i = 0; i < part.vehicleCategories.size(); ++i) {
                if (i) result.reason += ", ";
                result.reason += part.vehicleCategories[i];
            }
            result.reason += "]; current vehicle is '" + vehicle.category() + "'";
            return result;
        }
    }
    const geojson::Value* requiresNode =
        documentJsonMember(part.constraints, "requires");
    if (!requiresNode || !requiresNode->isObject()) return result;
    for (const auto& [key, expected] : requiresNode->object) {
        const geojson::Value* actual =
            findConfigValue(vehicle.configuration(), key);
        const std::string lower = normalize(key);
        const bool isMin = lower.size() > 3 &&
                           lower.compare(lower.size() - 3, 3, "min") == 0;
        const bool isMax = lower.size() > 3 &&
                           lower.compare(lower.size() - 3, 3, "max") == 0;
        const std::string field =
            (isMin || isMax) ? key.substr(0, key.size() - 3) : key;
        const geojson::Value* fieldValue =
            findConfigValue(vehicle.configuration(), field);
        if ((isMin || isMax) &&
            expected.type == geojson::Value::Type::Number) {
            if (!fieldValue ||
                fieldValue->type != geojson::Value::Type::Number ||
                !std::isfinite(fieldValue->number)) {
                result.compatible = false;
                result.reason = "vehicle configuration is missing numeric '" +
                                field + "' required by part '" + part.id + "'";
                return result;
            }
            if (isMin && fieldValue->number + 1.0e-5 < expected.number) {
                result.compatible = false;
                result.reason = field + " = " +
                    std::to_string(fieldValue->number) + " is below minimum " +
                    std::to_string(expected.number);
                return result;
            }
            if (isMax && fieldValue->number - 1.0e-5 > expected.number) {
                result.compatible = false;
                result.reason = field + " = " +
                    std::to_string(fieldValue->number) + " exceeds maximum " +
                    std::to_string(expected.number);
                return result;
            }
            continue;
        }
        if (!actual) {
            result.compatible = false;
            result.reason = "vehicle configuration is missing '" + key +
                            "' required by part '" + part.id + "'";
            return result;
        }
        if (expected.isArray()) {
            if (!inArray(expected, *actual)) {
                result.compatible = false;
                result.reason = "requires '" + key +
                                "' to match one of the allowed values";
                return result;
            }
        } else if (!valuesEqual(*actual, expected)) {
            result.compatible = false;
            result.reason = "requires '" + key + "' to equal the part constraint";
            return result;
        }
    }
    return result;
}
