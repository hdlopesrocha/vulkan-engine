#include "src/world/botanical/BotanicalLayerConfig.hpp"

#include <cmath>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/botanical/BotanicalInvalidation.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value jarray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}

geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}

geojson::Value jbool(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}

geojson::Value mapToJson(const std::map<std::string, double>& map) {
    geojson::Value obj = jobject();
    for (const auto& [key, value] : map) {
        if (std::isfinite(value)) documentJsonSetMember(obj, key, jnum(value));
    }
    return obj;
}

bool mapFromJson(const geojson::Value& node, std::map<std::string, double>& out,
                 const std::string& ctx, std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    out.clear();
    for (const auto& [key, value] : node.object) {
        if (!std::isfinite(value.number) ||
            value.type != geojson::Value::Type::Number) {
            if (error) *error = ctx + "." + key + " must be a finite number";
            return false;
        }
        out[key] = value.number;
    }
    return true;
}

} // namespace

BotanicalLayerConfig botanicalDefaultLayerConfig(BotanicalLayerType type) {
    BotanicalLayerConfig config;
    config.type = type;
    config.enabled = true;
    config.version = 1u;
    const std::uint32_t mask = botanicalLayerDependencyMask(type);
    for (std::size_t i = 0; i < kBotanicalLayerTypeCount; ++i) {
        const auto layer = static_cast<BotanicalLayerType>(i);
        if ((mask & botanicalLayerBit(layer)) != 0u) {
            config.dependencies.push_back(layer);
        }
    }
    return config;
}

bool BotanicalLayerConfig::sameGeometry(const BotanicalLayerConfig& other) const {
    return type == other.type && enabled == other.enabled &&
           seed == other.seed && version == other.version &&
           dependencies == other.dependencies && parameters == other.parameters;
}

bool BotanicalLayerConfig::sameMaterial(const BotanicalLayerConfig& other) const {
    return materialProfile == other.materialProfile &&
           materialIndex == other.materialIndex &&
           materialTint == other.materialTint &&
           materialParameters == other.materialParameters;
}

bool BotanicalLayerConfig::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!botanicalLayerValid(type))
        return fail("layer type out of range");
    if (version == 0u) return fail("layer version must be >= 1");
    for (const BotanicalLayerType dep : dependencies) {
        if (!botanicalLayerValid(dep))
            return fail("layer dependency out of range");
        if (dep == type) return fail("layer cannot depend on itself");
    }
    for (const auto& [key, value] : parameters) {
        if (key.empty()) return fail("layer parameter key is empty");
        if (!std::isfinite(value))
            return fail("layer parameter '" + key + "' is not finite");
    }
    for (const auto& [key, value] : materialParameters) {
        if (key.empty()) return fail("material parameter key is empty");
        if (!std::isfinite(value))
            return fail("material parameter '" + key + "' is not finite");
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(materialTint[i]) || materialTint[i] < 0.0f)
            return fail("material tint must be finite and non-negative");
    }
    if (materialIndex < -1)
        return fail("material index must be -1 or a valid index");
    return true;
}

geojson::Value BotanicalLayerConfig::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "type", jstr(botanicalLayerStableKey(type)));
    documentJsonSetMember(obj, "enabled", jbool(enabled));
    documentJsonSetMember(obj, "seed", jstr(std::to_string(seed)));
    documentJsonSetMember(obj, "version", jnum(static_cast<double>(version)));
    geojson::Value deps = jarray();
    for (const BotanicalLayerType dep : dependencies) {
        deps.array.push_back(jstr(botanicalLayerStableKey(dep)));
    }
    documentJsonSetMember(obj, "dependencies", std::move(deps));
    documentJsonSetMember(obj, "parameters", mapToJson(parameters));
    documentJsonSetMember(obj, "materialProfile", jstr(materialProfile));
    documentJsonSetMember(obj, "materialIndex", jnum(materialIndex));
    documentJsonSetMember(obj, "materialTint", documentJsonVec3(materialTint));
    documentJsonSetMember(obj, "materialParameters",
                          mapToJson(materialParameters));
    return obj;
}

bool BotanicalLayerConfig::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "layer config must be an object";
        return false;
    }
    std::string typeKey;
    if (!documentJsonReadString(node, "type", typeKey) ||
        !botanicalLayerTypeFromKey(typeKey.c_str(), type)) {
        if (error) *error = "layer config has missing/invalid type";
        return false;
    }
    if (documentJsonMember(node, "enabled")) {
        if (!documentJsonReadBool(node, "enabled", enabled)) {
            if (error) *error = "layer enabled must be a bool";
            return false;
        }
    } else {
        enabled = true;
    }
    double number = 0.0;
    if (const geojson::Value* seedNode = documentJsonMember(node, "seed")) {
        // Full 64-bit seeds are stored as decimal strings; numbers are accepted
        // for v1 documents written before the string form.
        if (seedNode->type == geojson::Value::Type::String) {
            try {
                std::size_t consumed = 0;
                const unsigned long long parsed =
                    std::stoull(seedNode->string, &consumed, 10);
                if (consumed != seedNode->string.size()) {
                    if (error) *error = "layer seed is not a valid uint64";
                    return false;
                }
                seed = static_cast<std::uint64_t>(parsed);
            } catch (...) {
                if (error) *error = "layer seed is not a valid uint64";
                return false;
            }
        } else if (documentJsonReadNumber(node, "seed", number) &&
                   std::isfinite(number) && number >= 0.0) {
            seed = static_cast<std::uint64_t>(number);
        } else {
            if (error) *error = "layer seed must be a non-negative uint64";
            return false;
        }
    } else {
        seed = 0u;
    }
    if (documentJsonMember(node, "version")) {
        if (!documentJsonReadNumber(node, "version", number) ||
            !std::isfinite(number) || number < 1.0 ||
            std::floor(number) != number) {
            if (error) *error = "layer version must be an integer >= 1";
            return false;
        }
        version = static_cast<std::uint32_t>(number);
    } else {
        version = 1u;
    }
    dependencies.clear();
    if (const geojson::Value* deps = documentJsonMember(node, "dependencies")) {
        if (deps->type != geojson::Value::Type::Array) {
            if (error) *error = "layer dependencies must be an array";
            return false;
        }
        for (const geojson::Value& dep : deps->array) {
            if (dep.type != geojson::Value::Type::String) {
                if (error) *error = "layer dependency must be a string";
                return false;
            }
            BotanicalLayerType parsed;
            if (!botanicalLayerTypeFromKey(dep.string.c_str(), parsed)) {
                if (error) *error = "unknown layer dependency '" + dep.string + "'";
                return false;
            }
            dependencies.push_back(parsed);
        }
    }
    if (const geojson::Value* params = documentJsonMember(node, "parameters")) {
        if (!mapFromJson(*params, parameters, "layer.parameters", error))
            return false;
    } else {
        parameters.clear();
    }
    if (const geojson::Value* profile =
            documentJsonMember(node, "materialProfile")) {
        if (profile->type != geojson::Value::Type::String) {
            if (error) *error = "materialProfile must be a string";
            return false;
        }
        materialProfile = profile->string;
    } else {
        materialProfile.clear();
    }
    if (documentJsonMember(node, "materialIndex")) {
        if (!documentJsonReadNumber(node, "materialIndex", number) ||
            !std::isfinite(number) || std::floor(number) != number) {
            if (error) *error = "materialIndex must be an integer";
            return false;
        }
        materialIndex = static_cast<int>(number);
    } else {
        materialIndex = -1;
    }
    if (const geojson::Value* tint = documentJsonMember(node, "materialTint")) {
        if (!documentJsonReadVec3(tint, materialTint)) {
            if (error) *error = "materialTint must be a vec3";
            return false;
        }
    } else {
        materialTint = glm::vec3(1.0f);
    }
    if (const geojson::Value* matParams =
            documentJsonMember(node, "materialParameters")) {
        if (!mapFromJson(*matParams, materialParameters,
                         "layer.materialParameters", error))
            return false;
    } else {
        materialParameters.clear();
    }
    if (!validate(error)) return false;
    return true;
}
