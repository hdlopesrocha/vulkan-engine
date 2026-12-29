#include "src/core/clothing/GarmentFabricProfile.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"

namespace {

uint64_t fnvMix(uint64_t hash, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 1099511628211ull;
    }
    return hash;
}

uint64_t fnvString(uint64_t hash, const std::string& value) {
    const uint32_t len = static_cast<uint32_t>(value.size());
    hash = fnvMix(hash, &len, sizeof(len));
    return fnvMix(hash, value.data(), value.size());
}

geojson::Value jsonNumber(double v) {
    geojson::Value value;
    value.type = geojson::Value::Type::Number;
    value.number = v;
    return value;
}

geojson::Value jsonString(const std::string& s) {
    geojson::Value value;
    value.type = geojson::Value::Type::String;
    value.string = s;
    return value;
}

float clampF(float v, float lo, float hi, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return std::clamp(v, lo, hi);
}

}  // namespace

void GarmentFabricProfile::sanitize() {
    if (id.empty()) id = "cotton";
    if (name.empty()) name = id;
    if (static_cast<uint32_t>(family) >=
        static_cast<uint32_t>(GarmentFabricFamily::Count))
        family = GarmentFabricFamily::Cotton;
    if (static_cast<uint32_t>(pattern) >=
        static_cast<uint32_t>(GarmentFabricPattern::Count))
        pattern = GarmentFabricPattern::PlainWeave;
    baseColor.r = clampF(baseColor.r, 0.0f, 1.0f, 0.5f);
    baseColor.g = clampF(baseColor.g, 0.0f, 1.0f, 0.5f);
    baseColor.b = clampF(baseColor.b, 0.0f, 1.0f, 0.5f);
    roughness = clampF(roughness, 0.02f, 1.0f, 0.8f);
    metallic = clampF(metallic, 0.0f, 1.0f, 0.0f);
    specular = clampF(specular, 0.0f, 1.0f, 0.35f);
    normalStrength = clampF(normalStrength, 0.0f, 2.0f, 0.35f);
    bumpStrength = clampF(bumpStrength, 0.0f, 2.0f, 0.28f);
    aoStrength = clampF(aoStrength, 0.0f, 2.0f, 0.3f);
    surfaceVariation = clampF(surfaceVariation, 0.0f, 1.0f, 0.3f);
    weaveScale = clampF(weaveScale, 0.1f, 2000.0f, 120.0f);
    orientationDeg = clampF(orientationDeg, -360.0f, 360.0f, 0.0f);
    patternContrast = clampF(patternContrast, 0.0f, 2.0f, 0.4f);
    roughnessVariation = clampF(roughnessVariation, 0.0f, 1.0f, 0.25f);
    detailScale = clampF(detailScale, 0.25f, 3.0f, 1.0f);
    wearAmount = clampF(wearAmount, 0.0f, 1.0f, 0.1f);
    fadeAmount = clampF(fadeAmount, 0.0f, 1.0f, 0.1f);
    fuzz = clampF(fuzz, 0.0f, 1.0f, 0.15f);
}

bool GarmentFabricProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("fabric profile id is empty");
    if (name.empty()) return fail("fabric profile name is empty");
    if (static_cast<uint32_t>(family) >=
        static_cast<uint32_t>(GarmentFabricFamily::Count))
        return fail("invalid fabric family");
    if (static_cast<uint32_t>(pattern) >=
        static_cast<uint32_t>(GarmentFabricPattern::Count))
        return fail("invalid fabric pattern");
    auto finite = [](float v) { return std::isfinite(v); };
    for (float c : {baseColor.r, baseColor.g, baseColor.b})
        if (!finite(c) || c < 0.0f || c > 1.0f)
            return fail("fabric colour out of range");
    auto range = [&](float v, float lo, float hi, const char* name) {
        if (!finite(v) || v < lo || v > hi) {
            if (error) *error = std::string(name) + " out of range";
            return false;
        }
        return true;
    };
    if (!range(roughness, 0.02f, 1.0f, "roughness") ||
        !range(metallic, 0.0f, 1.0f, "metallic") ||
        !range(specular, 0.0f, 1.0f, "specular") ||
        !range(normalStrength, 0.0f, 2.0f, "normalStrength") ||
        !range(bumpStrength, 0.0f, 2.0f, "bumpStrength") ||
        !range(aoStrength, 0.0f, 2.0f, "aoStrength") ||
        !range(surfaceVariation, 0.0f, 1.0f, "surfaceVariation") ||
        !range(weaveScale, 0.1f, 2000.0f, "weaveScale") ||
        !range(orientationDeg, -360.0f, 360.0f, "orientationDeg") ||
        !range(patternContrast, 0.0f, 2.0f, "patternContrast") ||
        !range(roughnessVariation, 0.0f, 1.0f, "roughnessVariation") ||
        !range(detailScale, 0.25f, 3.0f, "detailScale") ||
        !range(wearAmount, 0.0f, 1.0f, "wearAmount") ||
        !range(fadeAmount, 0.0f, 1.0f, "fadeAmount") ||
        !range(fuzz, 0.0f, 1.0f, "fuzz"))
        return false;
    return true;
}

geojson::Value GarmentFabricProfile::toJson() const {
    geojson::Value object;
    object.type = geojson::Value::Type::Object;
    documentJsonSetMember(object, "id", jsonString(id));
    documentJsonSetMember(object, "name", jsonString(name));
    documentJsonSetMember(object, "family",
                          jsonString(garmentFabricFamilyKey(family)));
    documentJsonSetMember(object, "pattern",
                          jsonString(garmentFabricPatternKey(pattern)));
    documentJsonSetMember(object, "baseColor", documentJsonVec3(baseColor));
    documentJsonSetMember(object, "roughness", jsonNumber(roughness));
    documentJsonSetMember(object, "metallic", jsonNumber(metallic));
    documentJsonSetMember(object, "specular", jsonNumber(specular));
    documentJsonSetMember(object, "normalStrength", jsonNumber(normalStrength));
    documentJsonSetMember(object, "bumpStrength", jsonNumber(bumpStrength));
    documentJsonSetMember(object, "aoStrength", jsonNumber(aoStrength));
    documentJsonSetMember(object, "surfaceVariation",
                          jsonNumber(surfaceVariation));
    documentJsonSetMember(object, "weaveScale", jsonNumber(weaveScale));
    documentJsonSetMember(object, "orientationDeg", jsonNumber(orientationDeg));
    documentJsonSetMember(object, "patternContrast",
                          jsonNumber(patternContrast));
    documentJsonSetMember(object, "roughnessVariation",
                          jsonNumber(roughnessVariation));
    documentJsonSetMember(object, "detailScale", jsonNumber(detailScale));
    documentJsonSetMember(object, "wearAmount", jsonNumber(wearAmount));
    documentJsonSetMember(object, "fadeAmount", jsonNumber(fadeAmount));
    documentJsonSetMember(object, "fuzz", jsonNumber(fuzz));
    if (extraFields.isObject())
        for (const auto& [key, value] : extraFields.object)
            if (!documentJsonMember(object, key.c_str()))
                documentJsonSetMember(object, key, value);
    return object;
}

bool GarmentFabricProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("fabric profile must be an object");
    GarmentFabricProfile loaded;
    documentJsonReadString(node, "id", loaded.id);
    documentJsonReadString(node, "name", loaded.name);
    std::string key;
    if (documentJsonReadString(node, "family", key)) {
        if (!garmentFabricFamilyFromKey(key.c_str(), loaded.family))
            return fail("unknown fabric family: " + key);
    }
    if (documentJsonReadString(node, "pattern", key)) {
        if (!garmentFabricPatternFromKey(key.c_str(), loaded.pattern))
            return fail("unknown fabric pattern: " + key);
    }
    documentJsonReadVec3(documentJsonMember(node, "baseColor"),
                         loaded.baseColor);
    auto read = [&](const char* name, float& field) {
        double value = 0.0;
        if (documentJsonReadNumber(node, name, value))
            field = static_cast<float>(value);
    };
    read("roughness", loaded.roughness);
    read("metallic", loaded.metallic);
    read("specular", loaded.specular);
    read("normalStrength", loaded.normalStrength);
    read("bumpStrength", loaded.bumpStrength);
    read("aoStrength", loaded.aoStrength);
    read("surfaceVariation", loaded.surfaceVariation);
    read("weaveScale", loaded.weaveScale);
    read("orientationDeg", loaded.orientationDeg);
    read("patternContrast", loaded.patternContrast);
    read("roughnessVariation", loaded.roughnessVariation);
    read("detailScale", loaded.detailScale);
    read("wearAmount", loaded.wearAmount);
    read("fadeAmount", loaded.fadeAmount);
    read("fuzz", loaded.fuzz);
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    static const char* known[] = {"id", "name", "family", "pattern",
        "baseColor", "roughness", "metallic", "specular", "normalStrength",
        "bumpStrength", "aoStrength", "surfaceVariation", "weaveScale",
        "orientationDeg", "patternContrast", "roughnessVariation",
        "detailScale", "wearAmount", "fadeAmount", "fuzz"};
    for (const auto& [memberKey, value] : node.object) {
        bool isKnown = false;
        for (const char* k : known)
            if (memberKey == k) isKnown = true;
        if (!isKnown) documentJsonSetMember(extras, memberKey, value);
    }
    loaded.extraFields = std::move(extras);
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

uint64_t GarmentFabricProfile::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = fnvString(hash, id);
    hash = fnvString(hash, name);
    hash = fnvMix(hash, &family, sizeof(family));
    hash = fnvMix(hash, &pattern, sizeof(pattern));
    hash = fnvMix(hash, &baseColor, sizeof(baseColor));
    hash = fnvMix(hash, &roughness, sizeof(roughness));
    hash = fnvMix(hash, &metallic, sizeof(metallic));
    hash = fnvMix(hash, &specular, sizeof(specular));
    hash = fnvMix(hash, &normalStrength, sizeof(normalStrength));
    hash = fnvMix(hash, &bumpStrength, sizeof(bumpStrength));
    hash = fnvMix(hash, &aoStrength, sizeof(aoStrength));
    hash = fnvMix(hash, &surfaceVariation, sizeof(surfaceVariation));
    hash = fnvMix(hash, &weaveScale, sizeof(weaveScale));
    hash = fnvMix(hash, &orientationDeg, sizeof(orientationDeg));
    hash = fnvMix(hash, &patternContrast, sizeof(patternContrast));
    hash = fnvMix(hash, &roughnessVariation, sizeof(roughnessVariation));
    hash = fnvMix(hash, &detailScale, sizeof(detailScale));
    hash = fnvMix(hash, &wearAmount, sizeof(wearAmount));
    hash = fnvMix(hash, &fadeAmount, sizeof(fadeAmount));
    hash = fnvMix(hash, &fuzz, sizeof(fuzz));
    return hash;
}
