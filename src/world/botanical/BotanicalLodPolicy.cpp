#include "src/world/botanical/BotanicalLodPolicy.hpp"

#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {
geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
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
        if (error) *error = std::string("lod policy.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}
} // namespace

bool BotanicalLodPolicy::validate(std::string* error) const {
    auto fail = [&](const char* msg) {
        if (error) *error = msg;
        return false;
    };
    for (float v : {nearDistance, intermediateDistance, farDistance,
                    cullDistance, nearScreenSize, intermediateScreenSize,
                    farScreenSize, hysteresis, crossFadeFraction,
                    densityScaleNear, densityScaleIntermediate,
                    densityScaleFar, densityScaleVeryFar}) {
        if (!std::isfinite(v)) return fail("lod policy non-finite value");
    }
    if (!(0.0f < nearDistance && nearDistance < intermediateDistance &&
          intermediateDistance < farDistance &&
          farDistance < cullDistance))
        return fail("lod distance thresholds must increase");
    if (!(nearScreenSize > intermediateScreenSize &&
          intermediateScreenSize > farScreenSize && farScreenSize > 0.0f))
        return fail("lod screen thresholds must decrease");
    if (hysteresis < 0.0f || hysteresis > 0.5f ||
        crossFadeFraction < 0.0f || crossFadeFraction > 0.5f)
        return fail("lod hysteresis/crossfade out of range");
    for (float d : {densityScaleNear, densityScaleIntermediate,
                    densityScaleFar, densityScaleVeryFar})
        if (d < 0.0f || d > 1.5f) return fail("lod density scale out of range");
    return true;
}

geojson::Value BotanicalLodPolicy::toJson() const {
    geojson::Value o = jobject();
    auto f = [&](const char* k, float v) { documentJsonSetMember(o, k, jnum(v)); };
    f("nearDistance", nearDistance);
    f("intermediateDistance", intermediateDistance);
    f("farDistance", farDistance);
    f("cullDistance", cullDistance);
    f("nearScreenSize", nearScreenSize);
    f("intermediateScreenSize", intermediateScreenSize);
    f("farScreenSize", farScreenSize);
    f("hysteresis", hysteresis);
    f("crossFadeFraction", crossFadeFraction);
    f("densityScaleNear", densityScaleNear);
    f("densityScaleIntermediate", densityScaleIntermediate);
    f("densityScaleFar", densityScaleFar);
    f("densityScaleVeryFar", densityScaleVeryFar);
    return o;
}

bool BotanicalLodPolicy::fromJson(const geojson::Value& node,
                                  std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "lod policy must be an object";
        return false;
    }
    return readF(node, "nearDistance", nearDistance, error) &&
           readF(node, "intermediateDistance", intermediateDistance, error) &&
           readF(node, "farDistance", farDistance, error) &&
           readF(node, "cullDistance", cullDistance, error) &&
           readF(node, "nearScreenSize", nearScreenSize, error) &&
           readF(node, "intermediateScreenSize",
                 intermediateScreenSize, error) &&
           readF(node, "farScreenSize", farScreenSize, error) &&
           readF(node, "hysteresis", hysteresis, error) &&
           readF(node, "crossFadeFraction", crossFadeFraction, error) &&
           readF(node, "densityScaleNear", densityScaleNear, error) &&
           readF(node, "densityScaleIntermediate",
                 densityScaleIntermediate, error) &&
           readF(node, "densityScaleFar", densityScaleFar, error) &&
           readF(node, "densityScaleVeryFar",
                 densityScaleVeryFar, error) &&
           validate(error);
}
