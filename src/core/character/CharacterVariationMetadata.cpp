#include "src/core/character/CharacterVariationMetadata.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value num(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value boolean(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value str(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value object() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

float clampFinite(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

bool parseSeed(const geojson::Value& node, uint64_t& out) {
    const geojson::Value* seedNode = documentJsonMember(node, "seed");
    if (!seedNode) return false;
    if (seedNode->type == geojson::Value::Type::String) {
        if (seedNode->string.empty()) return false;
        char* end = nullptr;
        errno = 0;
        const unsigned long long parsed =
            std::strtoull(seedNode->string.c_str(), &end, 10);
        if (errno != 0 || !end || *end != '\0') return false;
        out = static_cast<uint64_t>(parsed);
        return true;
    }
    if (seedNode->type == geojson::Value::Type::Number) {
        const double value = seedNode->number;
        if (!std::isfinite(value) || value < 0.0 ||
            value > 9007199254740992.0 ||
            std::floor(value) != value)
            return false;
        out = static_cast<uint64_t>(value);
        return true;
    }
    return false;
}

}  // namespace

void CharacterVariationMetadata::sanitize() {
    if (algorithmId.size() > 128u) algorithmId.resize(128u);
    if (referenceDatasetId.size() > 128u) referenceDatasetId.resize(128u);
    if (referenceDatasetVersion.size() > 128u)
        referenceDatasetVersion.resize(128u);
    if (referenceDatasetHash.size() > 128u) referenceDatasetHash.resize(128u);
    variationIntensity = clampFinite(variationIntensity, 0.0f, 2.0f, 1.0f);
    ageYears = clampFinite(ageYears, 18.0f, 85.0f, 30.0f);
    statureMeters = clampFinite(statureMeters, 1.35f, 2.15f, 1.75f);
    bodyMassIndex = clampFinite(bodyMassIndex, 10.0f, 70.0f, 22.0f);
    for (auto it = fieldOverrides.begin(); it != fieldOverrides.end();) {
        if (it->first.empty() || it->first.size() > 128u) {
            it = fieldOverrides.erase(it);
            continue;
        }
        if (!std::isfinite(it->second)) it->second = 0.0f;
        ++it;
    }
}

bool CharacterVariationMetadata::valid(std::string* error) const {
    if (algorithmId.size() > 128u || referenceDatasetId.size() > 128u ||
        referenceDatasetVersion.size() > 128u ||
        referenceDatasetHash.size() > 128u)
        return fail(error, "variation metadata string field too long");
    if (!std::isfinite(variationIntensity) || variationIntensity < 0.0f ||
        variationIntensity > 2.0f)
        return fail(error, "variation metadata intensity outside [0,2]");
    if (!std::isfinite(ageYears) || ageYears < 18.0f || ageYears > 85.0f)
        return fail(error, "variation metadata age outside [18,85]");
    if (!std::isfinite(statureMeters) || statureMeters < 1.35f ||
        statureMeters > 2.15f)
        return fail(error, "variation metadata stature outside [1.35,2.15]");
    if (!std::isfinite(bodyMassIndex) || bodyMassIndex < 10.0f ||
        bodyMassIndex > 70.0f)
        return fail(error, "variation metadata body mass index outside [10,70]");
    if (generated) {
        if (algorithmId.empty() || algorithmVersion == 0u)
            return fail(error, "generated profile metadata lacks algorithm "
                               "id/version");
        if (!referenceDatasetId.empty() &&
            referenceDatasetVersion.empty())
            return fail(error, "variation metadata dataset id lacks version");
        if (referenceDatasetId.empty() &&
            (!referenceDatasetVersion.empty() ||
             !referenceDatasetHash.empty()))
            return fail(error, "neutral generation metadata must not carry "
                               "dataset version/hash");
    } else {
        if (!algorithmId.empty() || algorithmVersion != 0u ||
            !referenceDatasetId.empty() ||
            !referenceDatasetVersion.empty() ||
            !referenceDatasetHash.empty() || seed != 0u ||
            hasAgeOverride || hasStatureOverride ||
            hasBodyCompositionOverride || !fieldOverrides.empty())
            return fail(error, "non-generated profile metadata must be neutral");
    }
    for (const auto& [key, value] : fieldOverrides) {
        if (key.empty() || key.size() > 128u || !std::isfinite(value))
            return fail(error, "variation metadata field override invalid");
    }
    return true;
}

bool CharacterVariationMetadata::operator==(
    const CharacterVariationMetadata& other) const {
    return generated == other.generated && algorithmId == other.algorithmId &&
           algorithmVersion == other.algorithmVersion &&
           referenceDatasetId == other.referenceDatasetId &&
           referenceDatasetVersion == other.referenceDatasetVersion &&
           referenceDatasetHash == other.referenceDatasetHash &&
           seed == other.seed && variationIntensity == other.variationIntensity &&
           hasAgeOverride == other.hasAgeOverride &&
           ageYears == other.ageYears &&
           hasStatureOverride == other.hasStatureOverride &&
           statureMeters == other.statureMeters &&
           hasBodyCompositionOverride == other.hasBodyCompositionOverride &&
           bodyMassIndex == other.bodyMassIndex &&
           fieldOverrides == other.fieldOverrides;
}

geojson::Value CharacterVariationMetadata::toJson() const {
    geojson::Value out = object();
    documentJsonSetMember(out, "generated", boolean(generated));
    documentJsonSetMember(out, "algorithm", str(algorithmId));
    documentJsonSetMember(out, "algorithmVersion",
                          num(static_cast<double>(algorithmVersion)));
    documentJsonSetMember(out, "referenceDatasetId",
                          str(referenceDatasetId));
    documentJsonSetMember(out, "referenceDatasetVersion",
                          str(referenceDatasetVersion));
    documentJsonSetMember(out, "referenceDatasetHash",
                          str(referenceDatasetHash));
    documentJsonSetMember(out, "seed", str(std::to_string(seed)));
    documentJsonSetMember(
        out, "variationIntensity",
        num(variationIntensity == 0.0f ? 0.0
                                       : static_cast<double>(variationIntensity)));
    documentJsonSetMember(out, "hasAgeOverride", boolean(hasAgeOverride));
    documentJsonSetMember(
        out, "ageYears", num(ageYears == 0.0f ? 0.0 : static_cast<double>(ageYears)));
    documentJsonSetMember(out, "hasStatureOverride",
                          boolean(hasStatureOverride));
    documentJsonSetMember(
        out, "statureMeters",
        num(statureMeters == 0.0f ? 0.0 : static_cast<double>(statureMeters)));
    documentJsonSetMember(out, "hasBodyCompositionOverride",
                          boolean(hasBodyCompositionOverride));
    documentJsonSetMember(
        out, "bodyMassIndex",
        num(bodyMassIndex == 0.0f ? 0.0 : static_cast<double>(bodyMassIndex)));
    geojson::Value overrides = object();
    for (const auto& [key, value] : fieldOverrides) {
        documentJsonSetMember(
            overrides, key,
            num(value == 0.0f ? 0.0 : static_cast<double>(value)));
    }
    documentJsonSetMember(out, "fieldOverrides", std::move(overrides));
    return out;
}

bool CharacterVariationMetadata::fromJson(const geojson::Value& node,
                                          std::string* error) {
    if (!node.isObject())
        return fail(error, "anatomy generation metadata must be a JSON object");
    CharacterVariationMetadata loaded;
    documentJsonReadBool(node, "generated", loaded.generated);
    documentJsonReadString(node, "algorithm", loaded.algorithmId);
    double parsedAlgorithmVersion = 0.0;
    if (documentJsonReadNumber(node, "algorithmVersion",
                               parsedAlgorithmVersion)) {
        if (!std::isfinite(parsedAlgorithmVersion) ||
            parsedAlgorithmVersion < 0.0 ||
            parsedAlgorithmVersion > 4294967295.0 ||
            std::floor(parsedAlgorithmVersion) != parsedAlgorithmVersion)
            return fail(error, "variation algorithmVersion invalid");
        loaded.algorithmVersion =
            static_cast<uint32_t>(parsedAlgorithmVersion);
    }
    documentJsonReadString(node, "referenceDatasetId",
                           loaded.referenceDatasetId);
    documentJsonReadString(node, "referenceDatasetVersion",
                           loaded.referenceDatasetVersion);
    documentJsonReadString(node, "referenceDatasetHash",
                           loaded.referenceDatasetHash);
    uint64_t parsedSeed = 0u;
    if (parseSeed(node, parsedSeed)) loaded.seed = parsedSeed;
    double number = 0.0;
    if (documentJsonReadNumber(node, "variationIntensity", number))
        loaded.variationIntensity = static_cast<float>(number);
    documentJsonReadBool(node, "hasAgeOverride", loaded.hasAgeOverride);
    if (documentJsonReadNumber(node, "ageYears", number))
        loaded.ageYears = static_cast<float>(number);
    documentJsonReadBool(node, "hasStatureOverride", loaded.hasStatureOverride);
    if (documentJsonReadNumber(node, "statureMeters", number))
        loaded.statureMeters = static_cast<float>(number);
    documentJsonReadBool(node, "hasBodyCompositionOverride",
                         loaded.hasBodyCompositionOverride);
    if (documentJsonReadNumber(node, "bodyMassIndex", number))
        loaded.bodyMassIndex = static_cast<float>(number);
    if (const geojson::Value* overrides =
            documentJsonMember(node, "fieldOverrides")) {
        if (!overrides->isObject())
            return fail(error, "variation fieldOverrides must be an object");
        for (const auto& [key, value] : overrides->object) {
            if (value.type != geojson::Value::Type::Number ||
                !std::isfinite(value.number))
                return fail(error, "variation fieldOverride value invalid: " +
                                       key);
            loaded.fieldOverrides[key] = static_cast<float>(value.number);
        }
    }
    // Supplemental numeric metadata fields are optional for schema-3
    // documents created before they were populated; structural fields still
    // validate below.
    if (!loaded.valid(error)) return false;
    *this = std::move(loaded);
    return true;
}
