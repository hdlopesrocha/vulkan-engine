#include "src/world/vehicles/VehicleParametricRecipe.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

bool vehicleJsonSetNumber(geojson::Value& object, const std::string& key,
                          double value) {
    if (!object.isObject() || !std::isfinite(value)) return false;
    for (auto& [name, child] : object.object) {
        if (name == key) {
            child.type = geojson::Value::Type::Number;
            child.number = value;
            return true;
        }
    }
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    object.object.emplace_back(key, std::move(v));
    return true;
}

bool vehicleJsonSetString(geojson::Value& object, const std::string& key,
                          const std::string& value) {
    if (!object.isObject()) return false;
    for (auto& [name, child] : object.object) {
        if (name == key) {
            child.type = geojson::Value::Type::String;
            child.string = value;
            return true;
        }
    }
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    object.object.emplace_back(key, std::move(v));
    return true;
}

namespace {

bool inRange(float value, float lo, float hi) {
    return std::isfinite(value) && value >= lo - 1.0e-5f &&
           value <= hi + 1.0e-5f;
}

bool setRecipeNumber(const geojson::Value& node, const char* key, float& out,
                     std::string& error) {
    const geojson::Value* value = documentJsonMember(node, key);
    if (!value) return true;
    if (!documentJsonIsFiniteNumber(*value)) {
        error = std::string("parametric.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(value->number);
    return true;
}

} // namespace

void VehicleParametricRecipe::parameterSpecs() {}

bool VehicleParametricRecipe::validate(const VehicleParametricRecipe& recipe,
                                       std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (recipe.version != kVersion)
        return fail("parametric recipe version is unsupported");
    if (!inRange(recipe.wheelbase, 2.20f, 3.40f))
        return fail("wheelbase must be within 2.20..3.40 m");
    if (!inRange(recipe.frontOverhang, 0.55f, 1.25f))
        return fail("frontOverhang must be within 0.55..1.25 m");
    if (!inRange(recipe.rearOverhang, 0.55f, 1.35f))
        return fail("rearOverhang must be within 0.55..1.35 m");
    if (!inRange(recipe.length(), 3.60f, 5.60f))
        return fail("length (wheelbase+overhangs) must be within 3.60..5.60 m");
    if (!inRange(recipe.width, 1.60f, 2.10f))
        return fail("width must be within 1.60..2.10 m");
    if (!inRange(recipe.height, 1.15f, 1.95f))
        return fail("height must be within 1.15..1.95 m");
    if (!inRange(recipe.frontTrack, 1.30f, 1.90f))
        return fail("frontTrack must be within 1.30..1.90 m");
    if (!inRange(recipe.rearTrack, 1.30f, 1.90f))
        return fail("rearTrack must be within 1.30..1.90 m");
    if (!inRange(recipe.groundClearance, 0.10f, 0.35f))
        return fail("groundClearance must be within 0.10..0.35 m");
    if (!inRange(recipe.wheelRadius, 0.28f, 0.45f))
        return fail("wheelRadius must be within 0.28..0.45 m");
    if (!inRange(recipe.tireWidth, 0.18f, 0.32f))
        return fail("tireWidth must be within 0.18..0.32 m");
    if (recipe.frontTrack + recipe.tireWidth > recipe.width + 0.14f ||
        recipe.rearTrack + recipe.tireWidth > recipe.width + 0.14f)
        return fail("track + tyre width exceeds body width clearance");
    if (recipe.wheelRadius * 2.0f > recipe.height * 0.62f)
        return fail("wheel radius is too large for the body height");
    if (recipe.groundClearance >= recipe.wheelRadius)
        return fail("ground clearance must be below the wheel centre");
    if (recipe.groundClearance >= recipe.height - 0.35f)
        return fail("ground clearance leaves no body height");
    if (recipe.frontAxleZ() <= recipe.rearAxleZ())
        return fail("axle placement is invalid");
    return true;
}

bool VehicleParametricRecipe::readJson(const geojson::Value& node,
                                       VehicleParametricRecipe& out,
                                       std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "parametric must be an object";
        return false;
    }
    VehicleParametricRecipe recipe;
    const geojson::Value* ver = documentJsonMember(node, "version");
    if (ver) {
        if (!documentJsonIsFiniteNumber(*ver)) {
            if (error) *error = "parametric.version must be a number";
            return false;
        }
        recipe.version = static_cast<int>(std::lround(ver->number));
    }
    std::string localError;
    if (!setRecipeNumber(node, "wheelbase", recipe.wheelbase, localError) ||
        !setRecipeNumber(node, "frontOverhang", recipe.frontOverhang, localError) ||
        !setRecipeNumber(node, "rearOverhang", recipe.rearOverhang, localError) ||
        !setRecipeNumber(node, "width", recipe.width, localError) ||
        !setRecipeNumber(node, "height", recipe.height, localError) ||
        !setRecipeNumber(node, "frontTrack", recipe.frontTrack, localError) ||
        !setRecipeNumber(node, "rearTrack", recipe.rearTrack, localError) ||
        !setRecipeNumber(node, "groundClearance", recipe.groundClearance, localError) ||
        !setRecipeNumber(node, "wheelRadius", recipe.wheelRadius, localError) ||
        !setRecipeNumber(node, "tireWidth", recipe.tireWidth, localError)) {
        if (error) *error = localError;
        return false;
    }
    if (!validate(recipe, error)) return false;
    out = recipe;
    return true;
}

void VehicleParametricRecipe::writeJson(JsonWriter& writer) const {
    writer.beginObject();
    writer.key("version");
    writer.integer(version);
    writer.key("wheelbase");
    writer.number(wheelbase);
    writer.key("frontOverhang");
    writer.number(frontOverhang);
    writer.key("rearOverhang");
    writer.number(rearOverhang);
    writer.key("width");
    writer.number(width);
    writer.key("height");
    writer.number(height);
    writer.key("frontTrack");
    writer.number(frontTrack);
    writer.key("rearTrack");
    writer.number(rearTrack);
    writer.key("groundClearance");
    writer.number(groundClearance);
    writer.key("wheelRadius");
    writer.number(wheelRadius);
    writer.key("tireWidth");
    writer.number(tireWidth);
    writer.endObject();
}

void VehicleParametricRecipe::writeToConfiguration(
    geojson::Value& configuration) const {
    if (!configuration.isObject()) {
        configuration = geojson::Value{};
        configuration.type = geojson::Value::Type::Object;
    }
    auto findOrCreateObject = [&](const std::string& key) -> geojson::Value* {
        for (auto& [name, child] : configuration.object)
            if (name == key) {
                if (!child.isObject()) {
                    child = geojson::Value{};
                    child.type = geojson::Value::Type::Object;
                }
                return &child;
            }
        geojson::Value obj;
        obj.type = geojson::Value::Type::Object;
        configuration.object.emplace_back(key, std::move(obj));
        return &configuration.object.back().second;
    };
    geojson::Value* parametric = findOrCreateObject("parametric");
    vehicleJsonSetNumber(*parametric, "version", version);
    vehicleJsonSetNumber(*parametric, "wheelbase", wheelbase);
    vehicleJsonSetNumber(*parametric, "frontOverhang", frontOverhang);
    vehicleJsonSetNumber(*parametric, "rearOverhang", rearOverhang);
    vehicleJsonSetNumber(*parametric, "width", width);
    vehicleJsonSetNumber(*parametric, "height", height);
    vehicleJsonSetNumber(*parametric, "frontTrack", frontTrack);
    vehicleJsonSetNumber(*parametric, "rearTrack", rearTrack);
    vehicleJsonSetNumber(*parametric, "groundClearance", groundClearance);
    vehicleJsonSetNumber(*parametric, "wheelRadius", wheelRadius);
    vehicleJsonSetNumber(*parametric, "tireWidth", tireWidth);
    geojson::Value* dims = findOrCreateObject("dimensions");
    vehicleJsonSetNumber(*dims, "length", length());
    vehicleJsonSetNumber(*dims, "width", width);
    vehicleJsonSetNumber(*dims, "height", height);
    vehicleJsonSetNumber(*dims, "wheelbase", wheelbase);
    vehicleJsonSetNumber(*dims, "trackWidth",
                         (frontTrack + rearTrack) * 0.5);
    vehicleJsonSetNumber(*dims, "frontTrack", frontTrack);
    vehicleJsonSetNumber(*dims, "rearTrack", rearTrack);
    vehicleJsonSetNumber(*dims, "frontOverhang", frontOverhang);
    vehicleJsonSetNumber(*dims, "rearOverhang", rearOverhang);
    vehicleJsonSetNumber(*dims, "groundClearance", groundClearance);
    vehicleJsonSetNumber(*dims, "rideHeight", groundClearance);
    vehicleJsonSetNumber(*dims, "wheelRadius", wheelRadius);
    vehicleJsonSetNumber(*dims, "frontWheelRadius", wheelRadius);
    vehicleJsonSetNumber(*dims, "rearWheelRadius", wheelRadius);
    vehicleJsonSetNumber(*dims, "tireWidth", tireWidth);
}

bool VehicleParametricRecipe::fromConfiguration(
    const geojson::Value& configuration, VehicleParametricRecipe& out,
    std::string* error) {
    if (!configuration.isObject()) {
        if (error) *error = "configuration must be an object";
        return false;
    }
    if (const geojson::Value* parametric =
            documentJsonMember(configuration, "parametric")) {
        return readJson(*parametric, out, error);
    }
    // Derive from legacy configuration.dimensions. Overhangs default to half
    // of (length - wheelbase); tracks fall back to trackWidth.
    const geojson::Value* dims = documentJsonMember(configuration, "dimensions");
    if (!dims || !dims->isObject()) {
        if (error) *error = "configuration has no parametric or dimensions";
        return false;
    }
    VehicleParametricRecipe recipe;
    float length = recipe.length();
    float track = 1.56f;
    auto read = [&](const char* key, float& target, float fallback) {
        const geojson::Value* v = documentJsonMember(*dims, key);
        if (v && documentJsonIsFiniteNumber(*v))
            target = static_cast<float>(v->number);
        else
            target = fallback;
    };
    read("wheelbase", recipe.wheelbase, 2.75f);
    read("width", recipe.width, 1.82f);
    read("height", recipe.height, 1.46f);
    read("groundClearance", recipe.groundClearance, 0.18f);
    read("wheelRadius", recipe.wheelRadius, 0.34f);
    read("tireWidth", recipe.tireWidth, 0.235f);
    read("length", length, recipe.wheelbase + 1.87f);
    read("trackWidth", track, 1.56f);
    read("frontTrack", recipe.frontTrack, track);
    read("rearTrack", recipe.rearTrack, track);
    const float overhang = std::max(0.55f, (length - recipe.wheelbase) * 0.5f);
    float front = overhang, rear = overhang;
    read("frontOverhang", front, overhang);
    read("rearOverhang", rear, overhang);
    recipe.frontOverhang = std::clamp(front, 0.55f, 1.25f);
    recipe.rearOverhang = std::clamp(rear, 0.55f, 1.35f);
    if (!validate(recipe, error)) return false;
    out = recipe;
    return true;
}
