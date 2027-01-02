#include "src/world/vehicles/AutomotiveBodyDesign.hpp"

#include <cmath>
#include <cstring>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/world/vehicles/AutomotiveBodyModel.hpp"

namespace {

bool inRange(float value, float lo, float hi) {
    return std::isfinite(value) && value >= lo - 1.0e-5f &&
           value <= hi + 1.0e-5f;
}

bool readNumber(const geojson::Value& node, const char* key, float& out,
                std::string& error) {
    const geojson::Value* value = documentJsonMember(node, key);
    if (!value) return true;
    if (!documentJsonIsFiniteNumber(*value)) {
        error = std::string("design.") + key + " must be finite";
        return false;
    }
    out = static_cast<float>(value->number);
    return true;
}

uint64_t mix(uint64_t hash, uint64_t value) {
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    return hash;
}

uint64_t mixFloat(uint64_t hash, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return mix(hash, bits);
}

} // namespace

AutomotiveBodyDesign AutomotiveBodyDesign::categoryDefaults(
    AutomotiveBodyCategory category) {
    AutomotiveBodyDesign d;
    d.category = category;
    switch (category) {
        case AutomotiveBodyCategory::Hatchback:
            d.length = 4.10f; d.width = 1.78f; d.height = 1.48f;
            d.wheelbase = 2.58f; d.frontOverhang = 0.86f;
            d.rearOverhang = 0.66f; d.frontTrack = 1.54f;
            d.rearTrack = 1.52f; d.wheelRadius = 0.32f;
            d.tireWidth = 0.205f; d.groundClearance = 0.16f;
            d.hoodLength = 1.22f; d.roofCurvature = 0.045f;
            d.frontSlope = 34.0f; d.rearSlope = 48.0f;
            d.fenderShape = 0.45f; d.rearBodyArchitecture = 0.55f;
            break;
        case AutomotiveBodyCategory::Sedan:
            d.frontSlope = 38.0f; d.rearSlope = 34.0f;
            break;
        case AutomotiveBodyCategory::SportsCoupe:
            d.length = 4.40f; d.width = 1.88f; d.height = 1.28f;
            d.wheelbase = 2.58f; d.frontOverhang = 0.95f;
            d.rearOverhang = 0.87f; d.frontTrack = 1.62f;
            d.rearTrack = 1.64f; d.wheelRadius = 0.355f;
            d.tireWidth = 0.265f; d.groundClearance = 0.13f;
            d.hoodLength = 1.42f; d.roofCurvature = 0.035f;
            d.frontSlope = 32.0f; d.rearSlope = 29.0f;
            d.fenderShape = 0.78f; d.rearBodyArchitecture = 0.45f;
            break;
        case AutomotiveBodyCategory::StationWagon:
            d.length = 4.80f; d.width = 1.84f; d.height = 1.50f;
            d.wheelbase = 2.85f; d.frontOverhang = 0.97f;
            d.rearOverhang = 0.98f; d.frontTrack = 1.58f;
            d.rearTrack = 1.58f; d.wheelRadius = 0.345f;
            d.tireWidth = 0.235f; d.groundClearance = 0.17f;
            d.hoodLength = 1.30f; d.roofCurvature = 0.04f;
            d.frontSlope = 33.0f; d.rearSlope = 64.0f;
            d.fenderShape = 0.50f; d.rearBodyArchitecture = 0.60f;
            break;
        case AutomotiveBodyCategory::Suv:
            d.length = 4.68f; d.width = 1.92f; d.height = 1.72f;
            d.wheelbase = 2.82f; d.frontOverhang = 0.93f;
            d.rearOverhang = 0.93f; d.frontTrack = 1.66f;
            d.rearTrack = 1.66f; d.wheelRadius = 0.38f;
            d.tireWidth = 0.255f; d.groundClearance = 0.24f;
            d.hoodLength = 1.30f; d.roofCurvature = 0.05f;
            d.frontSlope = 36.0f; d.rearSlope = 72.0f;
            d.fenderShape = 0.55f; d.rearBodyArchitecture = 0.60f;
            break;
        case AutomotiveBodyCategory::Pickup:
            d.length = 5.35f; d.width = 1.98f; d.height = 1.84f;
            d.wheelbase = 3.30f; d.frontOverhang = 0.96f;
            d.rearOverhang = 1.09f; d.frontTrack = 1.68f;
            d.rearTrack = 1.68f; d.wheelRadius = 0.40f;
            d.tireWidth = 0.275f; d.groundClearance = 0.27f;
            d.hoodLength = 1.42f; d.roofCurvature = 0.035f;
            d.frontSlope = 40.0f; d.rearSlope = 76.0f;
            d.fenderShape = 0.65f; d.rearBodyArchitecture = 0.50f;
            break;
        case AutomotiveBodyCategory::Supercar:
            d.length = 4.55f; d.width = 1.98f; d.height = 1.16f;
            d.wheelbase = 2.66f; d.frontOverhang = 0.97f;
            d.rearOverhang = 0.92f; d.frontTrack = 1.70f;
            d.rearTrack = 1.74f; d.wheelRadius = 0.36f;
            d.tireWidth = 0.295f; d.groundClearance = 0.11f;
            d.hoodLength = 1.32f; d.roofCurvature = 0.035f;
            d.frontSlope = 24.0f; d.rearSlope = 18.0f;
            d.fenderShape = 0.92f; d.rearBodyArchitecture = 0.50f;
            break;
        case AutomotiveBodyCategory::Count:
            break;
    }
    return d;
}

bool AutomotiveBodyDesign::validate(const AutomotiveBodyDesign& design,
                                    std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (static_cast<int>(design.category) < 0 ||
        static_cast<int>(design.category) >=
            static_cast<int>(AutomotiveBodyCategory::Count))
        return fail("automotive body category is invalid");
    const char* name = automotiveBodyCategoryName(design.category);
    auto categoryFail = [&](const std::string& message) {
        return fail(std::string(name) + ": " + message);
    };
    auto finite = [](float v) { return std::isfinite(v); };
    if (!finite(design.length) || !finite(design.width) ||
        !finite(design.height) || !finite(design.wheelbase) ||
        !finite(design.frontOverhang) || !finite(design.rearOverhang) ||
        !finite(design.frontTrack) || !finite(design.rearTrack) ||
        !finite(design.wheelRadius) || !finite(design.tireWidth) ||
        !finite(design.groundClearance) || !finite(design.hoodLength) ||
        !finite(design.cabinPosition) || !finite(design.roofCurvature) ||
        !finite(design.frontSlope) || !finite(design.rearSlope) ||
        !finite(design.fenderShape) ||
        !finite(design.rearBodyArchitecture))
        return fail("automotive design values must be finite");
    if (!inRange(design.wheelbase, 2.10f, 3.60f))
        return categoryFail("wheelbase must be within 2.10..3.60 m");
    if (!inRange(design.frontOverhang, 0.50f, 1.45f))
        return categoryFail("frontOverhang must be within 0.50..1.45 m");
    if (!inRange(design.rearOverhang, 0.50f, 1.45f))
        return categoryFail("rearOverhang must be within 0.50..1.45 m");
    if (!inRange(design.length, 3.40f, 5.90f))
        return categoryFail("length (wheelbase+overhangs) must be within 3.40..5.90 m");
    if (std::fabs(design.lengthFromParts() - design.length) > 0.02f)
        return categoryFail("length must equal wheelbase + front/rear overhang");
    if (!inRange(design.width, 1.50f, 2.15f))
        return categoryFail("width must be within 1.50..2.15 m");
    if (!inRange(design.height, 1.05f, 2.05f))
        return categoryFail("height must be within 1.05..2.05 m");
    if (!inRange(design.frontTrack, 1.30f, 1.95f))
        return categoryFail("frontTrack must be within 1.30..1.95 m");
    if (!inRange(design.rearTrack, 1.30f, 1.95f))
        return categoryFail("rearTrack must be within 1.30..1.95 m");
    if (!inRange(design.groundClearance, 0.08f, 0.38f))
        return categoryFail("groundClearance must be within 0.08..0.38 m");
    if (!inRange(design.wheelRadius, 0.26f, 0.47f))
        return categoryFail("wheelRadius must be within 0.26..0.47 m");
    if (!inRange(design.tireWidth, 0.16f, 0.34f))
        return categoryFail("tireWidth must be within 0.16..0.34 m");
    if (!inRange(design.hoodLength, 0.55f, 1.95f))
        return categoryFail("hoodLength must be within 0.55..1.95 m");
    if (!inRange(design.cabinPosition, -0.42f, 0.42f))
        return categoryFail("cabinPosition must be within -0.42..0.42 m");
    if (!inRange(design.roofCurvature, 0.0f, 0.14f))
        return categoryFail("roofCurvature must be within 0.0..0.14 m");
    if (!inRange(design.frontSlope, 15.0f, 68.0f))
        return categoryFail("frontSlope must be within 15..68 degrees");
    if (!inRange(design.rearSlope, 10.0f, 82.0f))
        return categoryFail("rearSlope must be within 10..82 degrees");
    if (!inRange(design.fenderShape, 0.0f, 1.0f))
        return categoryFail("fenderShape must be within 0..1");
    if (!inRange(design.rearBodyArchitecture, 0.0f, 1.0f))
        return categoryFail("rearBodyArchitecture must be within 0..1");
    if (design.frontTrack + design.tireWidth > design.width + 0.18f ||
        design.rearTrack + design.tireWidth > design.width + 0.18f)
        return categoryFail("track + tyre width exceeds body width clearance");
    if (design.wheelRadius * 2.0f > design.height * 0.70f)
        return categoryFail("wheel radius is too large for the body height");
    if (design.groundClearance >= design.wheelRadius)
        return categoryFail("ground clearance must be below the wheel centre");
    if (design.groundClearance >= design.height - 0.42f)
        return categoryFail("ground clearance leaves no body height");
    if (design.frontAxleZ() <= design.rearAxleZ() + 0.5f)
        return categoryFail("axle placement is invalid");
    // The profile builder checks derived roof/windshield/rear-glass/bed spans.
    AutomotiveBodyModel model(design);
    if (!model.valid()) {
        const std::string layoutError =
            model.validationError().empty()
                ? "derived body profile layout is invalid"
                : model.validationError();
        return categoryFail(layoutError);
    }
    return true;
}

bool AutomotiveBodyDesign::readJson(const geojson::Value& node,
                                    AutomotiveBodyDesign& out,
                                    std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "automotive design must be an object";
        return false;
    }
    AutomotiveBodyDesign design;
    std::string text;
    if (const geojson::Value* category = documentJsonMember(node, "category")) {
        if (category->type != geojson::Value::Type::String) {
            if (error) *error = "design.category must be a string";
            return false;
        }
        text = category->string;
        if (!automotiveBodyCategoryFromName(text, design.category)) {
            if (error) *error = "design.category is unknown: " + text;
            return false;
        }
    }
    std::string localError;
    if (!readNumber(node, "length", design.length, localError) ||
        !readNumber(node, "width", design.width, localError) ||
        !readNumber(node, "height", design.height, localError) ||
        !readNumber(node, "wheelbase", design.wheelbase, localError) ||
        !readNumber(node, "frontOverhang", design.frontOverhang, localError) ||
        !readNumber(node, "rearOverhang", design.rearOverhang, localError) ||
        !readNumber(node, "frontTrack", design.frontTrack, localError) ||
        !readNumber(node, "rearTrack", design.rearTrack, localError) ||
        !readNumber(node, "wheelRadius", design.wheelRadius, localError) ||
        !readNumber(node, "tireWidth", design.tireWidth, localError) ||
        !readNumber(node, "groundClearance", design.groundClearance, localError) ||
        !readNumber(node, "hoodLength", design.hoodLength, localError) ||
        !readNumber(node, "cabinPosition", design.cabinPosition, localError) ||
        !readNumber(node, "roofCurvature", design.roofCurvature, localError) ||
        !readNumber(node, "frontSlope", design.frontSlope, localError) ||
        !readNumber(node, "rearSlope", design.rearSlope, localError) ||
        !readNumber(node, "fenderShape", design.fenderShape, localError) ||
        !readNumber(node, "rearBodyArchitecture",
                    design.rearBodyArchitecture, localError)) {
        if (error) *error = localError;
        return false;
    }
    if (!validate(design, error)) return false;
    out = design;
    return true;
}

void AutomotiveBodyDesign::writeJson(JsonWriter& writer) const {
    writer.beginObject();
    writer.key("category");
    writer.string(automotiveBodyCategoryName(category));
    auto number = [&](const char* key, float value) {
        writer.key(key);
        writer.number(value);
    };
    number("length", length);
    number("width", width);
    number("height", height);
    number("wheelbase", wheelbase);
    number("frontOverhang", frontOverhang);
    number("rearOverhang", rearOverhang);
    number("frontTrack", frontTrack);
    number("rearTrack", rearTrack);
    number("wheelRadius", wheelRadius);
    number("tireWidth", tireWidth);
    number("groundClearance", groundClearance);
    number("hoodLength", hoodLength);
    number("cabinPosition", cabinPosition);
    number("roofCurvature", roofCurvature);
    number("frontSlope", frontSlope);
    number("rearSlope", rearSlope);
    number("fenderShape", fenderShape);
    number("rearBodyArchitecture", rearBodyArchitecture);
    writer.endObject();
}

geojson::Value AutomotiveBodyDesign::toJson() const {
    geojson::Value obj;
    obj.type = geojson::Value::Type::Object;
    auto addString = [&](const char* key, const std::string& value) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = value;
        obj.object.emplace_back(key, std::move(v));
    };
    auto addNumber = [&](const char* key, float value) {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = value;
        obj.object.emplace_back(key, std::move(v));
    };
    addString("category", automotiveBodyCategoryName(category));
    addNumber("length", length);
    addNumber("width", width);
    addNumber("height", height);
    addNumber("wheelbase", wheelbase);
    addNumber("frontOverhang", frontOverhang);
    addNumber("rearOverhang", rearOverhang);
    addNumber("frontTrack", frontTrack);
    addNumber("rearTrack", rearTrack);
    addNumber("wheelRadius", wheelRadius);
    addNumber("tireWidth", tireWidth);
    addNumber("groundClearance", groundClearance);
    addNumber("hoodLength", hoodLength);
    addNumber("cabinPosition", cabinPosition);
    addNumber("roofCurvature", roofCurvature);
    addNumber("frontSlope", frontSlope);
    addNumber("rearSlope", rearSlope);
    addNumber("fenderShape", fenderShape);
    addNumber("rearBodyArchitecture", rearBodyArchitecture);
    return obj;
}

uint64_t AutomotiveBodyDesign::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = mix(hash, static_cast<uint64_t>(category));
    for (float value : {length, width, height, wheelbase, frontOverhang,
                        rearOverhang, frontTrack, rearTrack, wheelRadius,
                        tireWidth, groundClearance, hoodLength, cabinPosition,
                        roofCurvature, frontSlope, rearSlope, fenderShape,
                        rearBodyArchitecture})
        hash = mixFloat(hash, value);
    return hash;
}
