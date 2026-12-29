#include "src/world/botanical/BotanicalWindProfile.hpp"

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
bool readF(const geojson::Value& node, const char* key, float& out,
           std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = std::string("wind profile.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}
} // namespace

bool BotanicalWindProfile::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    if (speciesId.empty()) return fail("wind profile speciesId is empty");
    if (scientificName.empty()) return fail("wind profile scientificName is empty");
    const std::initializer_list<float> values = {
        trunkStiffness, primaryStiffness, secondaryStiffness, twigStiffness,
        branchDamping, branchFlexibility, leafFlexibility, needleStiffness,
        flutterFrequency, flutterAmplitude, clusterFlexibility,
        dragCoefficient, crownShelter, massProxy, leafMass};
    for (float v : values) {
        if (!std::isfinite(v)) return fail("wind profile non-finite value");
        if (v < 0.0f || v > 20.0f) return fail("wind profile value out of range");
    }
    if (trunkStiffness > 1.0f || primaryStiffness > 1.0f ||
        secondaryStiffness > 1.0f || twigStiffness > 1.0f ||
        branchDamping > 1.0f || branchFlexibility > 1.0f ||
        leafFlexibility > 1.0f || needleStiffness > 1.0f ||
        clusterFlexibility > 1.0f || crownShelter > 1.0f ||
        massProxy > 1.0f || leafMass > 1.0f || flutterFrequency <= 0.0f)
        return fail("wind profile stiffness/flexibility out of [0,1]");
    return true;
}

geojson::Value BotanicalWindProfile::toJson() const {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "speciesId", jstr(speciesId));
    documentJsonSetMember(o, "scientificName", jstr(scientificName));
    documentJsonSetMember(o, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    auto f = [&](const char* key, float v) { documentJsonSetMember(o, key, jnum(v)); };
    f("trunkStiffness", trunkStiffness);
    f("primaryStiffness", primaryStiffness);
    f("secondaryStiffness", secondaryStiffness);
    f("twigStiffness", twigStiffness);
    f("branchDamping", branchDamping);
    f("branchFlexibility", branchFlexibility);
    f("leafFlexibility", leafFlexibility);
    f("needleStiffness", needleStiffness);
    f("flutterFrequency", flutterFrequency);
    f("flutterAmplitude", flutterAmplitude);
    f("clusterFlexibility", clusterFlexibility);
    f("dragCoefficient", dragCoefficient);
    f("crownShelter", crownShelter);
    f("massProxy", massProxy);
    f("leafMass", leafMass);
    return o;
}

bool BotanicalWindProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "wind profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "wind profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "wind profile scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy))
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    return readF(node, "trunkStiffness", trunkStiffness, error) &&
           readF(node, "primaryStiffness", primaryStiffness, error) &&
           readF(node, "secondaryStiffness", secondaryStiffness, error) &&
           readF(node, "twigStiffness", twigStiffness, error) &&
           readF(node, "branchDamping", branchDamping, error) &&
           readF(node, "branchFlexibility", branchFlexibility, error) &&
           readF(node, "leafFlexibility", leafFlexibility, error) &&
           readF(node, "needleStiffness", needleStiffness, error) &&
           readF(node, "flutterFrequency", flutterFrequency, error) &&
           readF(node, "flutterAmplitude", flutterAmplitude, error) &&
           readF(node, "clusterFlexibility", clusterFlexibility, error) &&
           readF(node, "dragCoefficient", dragCoefficient, error) &&
           readF(node, "crownShelter", crownShelter, error) &&
           readF(node, "massProxy", massProxy, error) &&
           readF(node, "leafMass", leafMass, error) && validate(error);
}
