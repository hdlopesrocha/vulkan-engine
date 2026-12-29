#include "src/world/botanical/BotanicalLeafOptics.hpp"

#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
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
bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("leaf optics.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}
} // namespace

bool BotanicalLeafOptics::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (speciesId.empty()) return fail("leaf optics speciesId is empty");
    if (scientificName.empty()) return fail("leaf optics scientificName is empty");
    const std::initializer_list<float> values = {
        thickness, translucency, backlightStrength, diffuseTransmission,
        roughness, specular, waxiness, wetDarkening, wetTransmissionLoss,
        seasonalDrop};
    for (float v : values) {
        if (!std::isfinite(v)) return fail("leaf optics non-finite value");
        if (v < 0.0f || v > 1.0f) return fail("leaf optics value out of [0,1]");
    }
    const glm::vec3 colors[] = {frontColor, backColor, transmissionColor,
                                autumnColor};
    for (const glm::vec3& c : colors)
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("leaf optics colour out of [0,1]");
    return true;
}

geojson::Value BotanicalLeafOptics::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "speciesId", jstr(speciesId));
    documentJsonSetMember(o, "scientificName", jstr(scientificName));
    documentJsonSetMember(o, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    auto f = [&](const char* k, float v) { documentJsonSetMember(o, k, jnum(v)); };
    f("thickness", thickness); f("translucency", translucency);
    f("backlightStrength", backlightStrength);
    f("diffuseTransmission", diffuseTransmission);
    f("roughness", roughness); f("specular", specular);
    f("waxiness", waxiness); f("wetDarkening", wetDarkening);
    f("wetTransmissionLoss", wetTransmissionLoss);
    f("seasonalDrop", seasonalDrop);
    documentJsonSetMember(o, "needleOrScale", jbool(needleOrScale));
    documentJsonSetMember(o, "frontColor", documentJsonVec3(frontColor));
    documentJsonSetMember(o, "backColor", documentJsonVec3(backColor));
    documentJsonSetMember(o, "transmissionColor",
                          documentJsonVec3(transmissionColor));
    documentJsonSetMember(o, "autumnColor", documentJsonVec3(autumnColor));
    return o;
}

bool BotanicalLeafOptics::fromJson(const geojson::Value& node,
                                   std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "leaf optics must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "leaf optics speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "leaf optics scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy))
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    if (const geojson::Value* n = documentJsonMember(node, "needleOrScale")) {
        if (n->type != geojson::Value::Type::Bool) {
            if (error) *error = "leaf optics needleOrScale must be bool";
            return false;
        }
        needleOrScale = n->boolean;
    }
    auto color = [&](const char* k, glm::vec3& c) -> bool {
        const geojson::Value* v = documentJsonMember(node, k);
        if (!v) return true;
        if (!documentJsonReadVec3(v, c)) {
            if (error) *error = std::string("leaf optics.") + k + " must be vec3";
            return false;
        }
        return true;
    };
    return readF(node, "thickness", thickness, error) &&
           readF(node, "translucency", translucency, error) &&
           readF(node, "backlightStrength", backlightStrength, error) &&
           readF(node, "diffuseTransmission", diffuseTransmission, error) &&
           readF(node, "roughness", roughness, error) &&
           readF(node, "specular", specular, error) &&
           readF(node, "waxiness", waxiness, error) &&
           readF(node, "wetDarkening", wetDarkening, error) &&
           readF(node, "wetTransmissionLoss", wetTransmissionLoss, error) &&
           readF(node, "seasonalDrop", seasonalDrop, error) &&
           color("frontColor", frontColor) &&
           color("backColor", backColor) &&
           color("transmissionColor", transmissionColor) &&
           color("autumnColor", autumnColor) && validate(error);
}
