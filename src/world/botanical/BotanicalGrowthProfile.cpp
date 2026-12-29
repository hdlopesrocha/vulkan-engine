#include "src/world/botanical/BotanicalGrowthProfile.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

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

geojson::Value curveToJson(const BotanicalGrowthCurve& c) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "type", jnum(static_cast<int>(c.type)));
    documentJsonSetMember(o, "minValue", jnum(c.minValue));
    documentJsonSetMember(o, "maxValue", jnum(c.maxValue));
    documentJsonSetMember(o, "rate", jnum(c.rate));
    documentJsonSetMember(o, "midpoint", jnum(c.midpoint));
    documentJsonSetMember(o, "earlySlope", jnum(c.earlySlope));
    documentJsonSetMember(o, "lateSlope", jnum(c.lateSlope));
    documentJsonSetMember(o, "initialValue", jnum(c.initialValue));
    return o;
}

bool curveFromJson(const geojson::Value& node, BotanicalGrowthCurve& c,
                   const std::string& ctx, std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = ctx + " must be an object";
        return false;
    }
    int type = static_cast<int>(c.type);
    auto readNum = [&](const char* key, float& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v)) {
            if (error) *error = ctx + "." + key + " must be finite";
            return false;
        }
        out = static_cast<float>(v->number);
        return true;
    };
    if (const geojson::Value* t = documentJsonMember(node, "type")) {
        if (!documentJsonIsFiniteNumber(*t) ||
            std::floor(t->number) != t->number) {
            if (error) *error = ctx + ".type must be integer";
            return false;
        }
        type = static_cast<int>(t->number);
    }
    if (type < 0 || type > 2) {
        if (error) *error = ctx + ".type out of range";
        return false;
    }
    c.type = static_cast<BotanicalGrowthCurveType>(type);
    if (!readNum("minValue", c.minValue) || !readNum("maxValue", c.maxValue) ||
        !readNum("rate", c.rate) || !readNum("midpoint", c.midpoint) ||
        !readNum("earlySlope", c.earlySlope) ||
        !readNum("lateSlope", c.lateSlope) ||
        !readNum("initialValue", c.initialValue))
        return false;
    return c.validate(error);
}

} // namespace

bool BotanicalGrowthProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& msg) {
        if (error) *error = msg;
        return false;
    };
    if (speciesId.empty()) return fail("growth profile speciesId is empty");
    if (scientificName.empty()) return fail("growth profile scientificName is empty");
    float previous = 0.0f;
    for (std::size_t i = 0; i < stageStart.size(); ++i) {
        const float v = stageStart[i];
        if (!std::isfinite(v) || v < 0.0f || v >= 1.0f)
            return fail("growth stage boundary out of [0,1)");
        if (i > 0 && v < previous) return fail("growth stage boundaries unordered");
        previous = v;
    }
    for (const BotanicalGrowthCurve* c :
         {&heightCurve, &diameterCurve, &structureCurve, &rootCurve,
          &foliageCurve, &reproductiveCurve, &seasonalCurve}) {
        if (!c->validate(error)) return false;
    }
    if (!std::isfinite(seasonalAmplitude) || seasonalAmplitude < 0.0f ||
        seasonalAmplitude > 1.0f || !std::isfinite(environmentSensitivity) ||
        environmentSensitivity < 0.0f || environmentSensitivity > 1.5f ||
        foliagePeakAt < 0.0f || foliagePeakAt > 1.0f ||
        reproductiveMatureAt < 0.0f || reproductiveMatureAt > 1.0f ||
        rootExpansionAt < 0.0f || rootExpansionAt > 1.0f ||
        branchEmergenceAt < 0.0f || branchEmergenceAt > 1.0f ||
        previewDurationSeconds <= 0.1f || referenceYearsScale < 0.0f)
        return fail("growth profile control out of range");
    if (!tree::TreeSpeciesRegistry::contains(legacySpecies))
        return fail("growth profile legacy species out of range");
    return true;
}

BotanicalLifeStage BotanicalGrowthProfile::lifeStageAt(float development) const {
    const float t = std::clamp(development, 0.0f, 1.0f);
    BotanicalLifeStage stage = BotanicalLifeStage::Seedling;
    for (std::size_t i = 0; i < stageStart.size(); ++i) {
        if (t >= stageStart[i])
            stage = static_cast<BotanicalLifeStage>(i);
    }
    return stage;
}

tree::TreeAgeStage BotanicalGrowthProfile::treeAgeStageAt(float development) const {
    return botanicalTreeAgeStageFor(lifeStageAt(development));
}

float BotanicalGrowthProfile::referenceYearsAt(float development) const {
    const tree::TreeSpeciesProfile& profile =
        tree::TreeSpeciesRegistry::profile(legacySpecies);
    return static_cast<float>(profile.botanical.lifespanYears) *
           referenceYearsScale * std::clamp(development, 0.0f, 1.0f);
}

geojson::Value BotanicalGrowthProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "scientificName", jstr(scientificName));
    documentJsonSetMember(obj, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    geojson::Value stages;
    stages.type = geojson::Value::Type::Array;
    for (float v : stageStart) stages.array.push_back(jnum(v));
    documentJsonSetMember(obj, "stageStart", std::move(stages));
    documentJsonSetMember(obj, "heightCurve", curveToJson(heightCurve));
    documentJsonSetMember(obj, "diameterCurve", curveToJson(diameterCurve));
    documentJsonSetMember(obj, "structureCurve", curveToJson(structureCurve));
    documentJsonSetMember(obj, "rootCurve", curveToJson(rootCurve));
    documentJsonSetMember(obj, "foliageCurve", curveToJson(foliageCurve));
    documentJsonSetMember(obj, "reproductiveCurve", curveToJson(reproductiveCurve));
    documentJsonSetMember(obj, "seasonalCurve", curveToJson(seasonalCurve));
    documentJsonSetMember(obj, "seasonalAmplitude", jnum(seasonalAmplitude));
    documentJsonSetMember(obj, "environmentSensitivity", jnum(environmentSensitivity));
    documentJsonSetMember(obj, "foliagePeakAt", jnum(foliagePeakAt));
    documentJsonSetMember(obj, "reproductiveMatureAt", jnum(reproductiveMatureAt));
    documentJsonSetMember(obj, "rootExpansionAt", jnum(rootExpansionAt));
    documentJsonSetMember(obj, "branchEmergenceAt", jnum(branchEmergenceAt));
    documentJsonSetMember(obj, "previewDurationSeconds", jnum(previewDurationSeconds));
    documentJsonSetMember(obj, "referenceYearsScale", jnum(referenceYearsScale));
    return obj;
}

bool BotanicalGrowthProfile::fromJson(const geojson::Value& node,
                                      std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "growth profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "growth profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "growth profile scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy)) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    }
    const std::string ctx = "growth." + speciesId;
    if (const geojson::Value* arr = documentJsonMember(node, "stageStart")) {
        if (arr->type != geojson::Value::Type::Array ||
            arr->array.size() != stageStart.size()) {
            if (error) *error = ctx + ".stageStart invalid";
            return false;
        }
        for (std::size_t i = 0; i < stageStart.size(); ++i) {
            if (!documentJsonIsFiniteNumber(arr->array[i])) {
                if (error) *error = ctx + ".stageStart finite values required";
                return false;
            }
            stageStart[i] = static_cast<float>(arr->array[i].number);
        }
    }
    auto readCurve = [&](const char* key, BotanicalGrowthCurve& c) {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        return curveFromJson(*v, c, ctx + "." + key, error);
    };
    if (!readCurve("heightCurve", heightCurve) ||
        !readCurve("diameterCurve", diameterCurve) ||
        !readCurve("structureCurve", structureCurve) ||
        !readCurve("rootCurve", rootCurve) ||
        !readCurve("foliageCurve", foliageCurve) ||
        !readCurve("reproductiveCurve", reproductiveCurve) ||
        !readCurve("seasonalCurve", seasonalCurve))
        return false;
    auto readNum = [&](const char* key, float& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (!documentJsonIsFiniteNumber(*v)) {
            if (error) *error = ctx + "." + key + " must be finite";
            return false;
        }
        out = static_cast<float>(v->number);
        return true;
    };
    if (!readNum("seasonalAmplitude", seasonalAmplitude) ||
        !readNum("environmentSensitivity", environmentSensitivity) ||
        !readNum("foliagePeakAt", foliagePeakAt) ||
        !readNum("reproductiveMatureAt", reproductiveMatureAt) ||
        !readNum("rootExpansionAt", rootExpansionAt) ||
        !readNum("branchEmergenceAt", branchEmergenceAt) ||
        !readNum("previewDurationSeconds", previewDurationSeconds) ||
        !readNum("referenceYearsScale", referenceYearsScale))
        return false;
    return validate(error);
}
