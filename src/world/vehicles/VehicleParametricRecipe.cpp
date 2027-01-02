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

AutomotiveBodyDesign VehicleParametricRecipe::bodyDesign() const {
    AutomotiveBodyDesign design;
    design.category = bodyCategory;
    design.length = length();
    design.width = width;
    design.height = height;
    design.wheelbase = wheelbase;
    design.frontOverhang = frontOverhang;
    design.rearOverhang = rearOverhang;
    design.frontTrack = frontTrack;
    design.rearTrack = rearTrack;
    design.wheelRadius = wheelRadius;
    design.tireWidth = tireWidth;
    design.groundClearance = groundClearance;
    design.hoodLength = hoodLength;
    design.cabinPosition = cabinPosition;
    design.roofCurvature = roofCurvature;
    design.frontSlope = frontSlope;
    design.rearSlope = rearSlope;
    design.fenderShape = fenderShape;
    design.rearBodyArchitecture = rearBodyArchitecture;
    return design;
}

void VehicleParametricRecipe::applyBodyDefaults(AutomotiveBodyCategory category) {
    bodyCategory = category;
    const AutomotiveBodyDesign defaults =
        AutomotiveBodyDesign::categoryDefaults(category);
    hoodLength = defaults.hoodLength;
    cabinPosition = defaults.cabinPosition;
    roofCurvature = defaults.roofCurvature;
    frontSlope = defaults.frontSlope;
    rearSlope = defaults.rearSlope;
    fenderShape = defaults.fenderShape;
    rearBodyArchitecture = defaults.rearBodyArchitecture;
}

bool VehicleParametricRecipe::validate(const VehicleParametricRecipe& recipe,
                                       std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (recipe.version < 1 || recipe.version > kVersion)
        return fail("parametric recipe version is unsupported");
    if (!inRange(recipe.wheelbase, 2.10f, 3.60f))
        return fail("wheelbase must be within 2.10..3.60 m");
    if (!inRange(recipe.frontOverhang, 0.50f, 1.45f))
        return fail("frontOverhang must be within 0.50..1.45 m");
    if (!inRange(recipe.rearOverhang, 0.50f, 1.45f))
        return fail("rearOverhang must be within 0.50..1.45 m");
    if (!inRange(recipe.length(), 3.40f, 5.90f))
        return fail("length (wheelbase+overhangs) must be within 3.40..5.90 m");
    if (!inRange(recipe.width, 1.50f, 2.15f))
        return fail("width must be within 1.50..2.15 m");
    if (!inRange(recipe.height, 1.05f, 2.05f))
        return fail("height must be within 1.05..2.05 m");
    if (!inRange(recipe.frontTrack, 1.30f, 1.95f))
        return fail("frontTrack must be within 1.30..1.95 m");
    if (!inRange(recipe.rearTrack, 1.30f, 1.95f))
        return fail("rearTrack must be within 1.30..1.95 m");
    if (!inRange(recipe.groundClearance, 0.08f, 0.38f))
        return fail("groundClearance must be within 0.08..0.38 m");
    if (!inRange(recipe.wheelRadius, 0.26f, 0.47f))
        return fail("wheelRadius must be within 0.26..0.47 m");
    if (!inRange(recipe.tireWidth, 0.16f, 0.34f))
        return fail("tireWidth must be within 0.16..0.34 m");
    if (recipe.frontTrack + recipe.tireWidth > recipe.width + 0.18f ||
        recipe.rearTrack + recipe.tireWidth > recipe.width + 0.18f)
        return fail("track + tyre width exceeds body width clearance");
    if (recipe.frontAxleZ() <= recipe.rearAxleZ())
        return fail("axle placement is invalid");
    const AutomotiveBodyDesign design = recipe.bodyDesign();
    std::string designError;
    if (!AutomotiveBodyDesign::validate(design, &designError)) {
        // Preserve the historical diagnostic substrings for common errors.
        if (!inRange(recipe.wheelRadius * 2.0f, 0.0f, recipe.height * 0.70f))
            return fail("wheel radius is too large for the body height");
        if (recipe.groundClearance >= recipe.wheelRadius)
            return fail("ground clearance must be below the wheel centre");
        return fail(designError.empty() ? std::string("invalid automotive design")
                                        : designError);
    }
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
    if (const geojson::Value* category = documentJsonMember(node, "category")) {
        std::string text;
        if (category->type != geojson::Value::Type::String) {
            if (error) *error = "parametric.category must be a string";
            return false;
        }
        text = category->string;
        if (!automotiveBodyCategoryFromName(text, recipe.bodyCategory)) {
            if (error) *error = "parametric.category is unknown: " + text;
            return false;
        }
        // Fill category defaults first, then overwrite explicit fields below.
        AutomotiveBodyDesign defaults =
            AutomotiveBodyDesign::categoryDefaults(recipe.bodyCategory);
        recipe.hoodLength = defaults.hoodLength;
        recipe.roofCurvature = defaults.roofCurvature;
        recipe.frontSlope = defaults.frontSlope;
        recipe.rearSlope = defaults.rearSlope;
        recipe.fenderShape = defaults.fenderShape;
        recipe.rearBodyArchitecture = defaults.rearBodyArchitecture;
    }
    if (!setRecipeNumber(node, "hoodLength", recipe.hoodLength, localError) ||
        !setRecipeNumber(node, "cabinPosition", recipe.cabinPosition, localError) ||
        !setRecipeNumber(node, "roofCurvature", recipe.roofCurvature, localError) ||
        !setRecipeNumber(node, "frontSlope", recipe.frontSlope, localError) ||
        !setRecipeNumber(node, "rearSlope", recipe.rearSlope, localError) ||
        !setRecipeNumber(node, "fenderShape", recipe.fenderShape, localError) ||
        !setRecipeNumber(node, "rearBodyArchitecture",
                         recipe.rearBodyArchitecture, localError)) {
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
    writer.key("category");
    writer.string(automotiveBodyCategoryName(bodyCategory));
    writer.key("hoodLength");
    writer.number(hoodLength);
    writer.key("cabinPosition");
    writer.number(cabinPosition);
    writer.key("roofCurvature");
    writer.number(roofCurvature);
    writer.key("frontSlope");
    writer.number(frontSlope);
    writer.key("rearSlope");
    writer.number(rearSlope);
    writer.key("fenderShape");
    writer.number(fenderShape);
    writer.key("rearBodyArchitecture");
    writer.number(rearBodyArchitecture);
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
    vehicleJsonSetString(*parametric, "category",
                         automotiveBodyCategoryName(bodyCategory));
    vehicleJsonSetNumber(*parametric, "hoodLength", hoodLength);
    vehicleJsonSetNumber(*parametric, "cabinPosition", cabinPosition);
    vehicleJsonSetNumber(*parametric, "roofCurvature", roofCurvature);
    vehicleJsonSetNumber(*parametric, "frontSlope", frontSlope);
    vehicleJsonSetNumber(*parametric, "rearSlope", rearSlope);
    vehicleJsonSetNumber(*parametric, "fenderShape", fenderShape);
    vehicleJsonSetNumber(*parametric, "rearBodyArchitecture",
                         rearBodyArchitecture);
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
    std::string categoryText;
    if (documentJsonReadString(configuration, "category", categoryText)) {
        AutomotiveBodyCategory category = AutomotiveBodyCategory::Sedan;
        if (automotiveBodyCategoryFromName(categoryText, category))
            recipe.applyBodyDefaults(category);
    }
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
    // Recompute category-correct defaults now that dimensions are loaded.
    const AutomotiveBodyDesign defaults =
        AutomotiveBodyDesign::categoryDefaults(recipe.bodyCategory);
    recipe.hoodLength = defaults.hoodLength;
    recipe.roofCurvature = defaults.roofCurvature;
    recipe.frontSlope = defaults.frontSlope;
    recipe.rearSlope = defaults.rearSlope;
    recipe.fenderShape = defaults.fenderShape;
    recipe.rearBodyArchitecture = defaults.rearBodyArchitecture;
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
