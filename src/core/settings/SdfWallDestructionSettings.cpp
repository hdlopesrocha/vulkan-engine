#include "src/core/settings/SdfWallDestructionSettings.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/JsonWriter.hpp"

namespace {

float readFloat(const geojson::Value& node, const char* key, float fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<float>(v->number);
}

int readInt(const geojson::Value& node, const char* key, int fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<int>(std::lround(v->number));
}

uint32_t readUInt(const geojson::Value& node, const char* key, uint32_t fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    const double d = std::clamp(v->number, 0.0, 4294967295.0);
    return static_cast<uint32_t>(std::llround(d));
}

bool readBool(const geojson::Value& node, const char* key, bool fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return fallback;
    return v->boolean;
}

glm::vec3 readVec3(const geojson::Value& node, const char* key, const glm::vec3& fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || !v->isArray() || v->array.size() < 3) return fallback;
    for (int i = 0; i < 3; ++i) {
        if (v->array[static_cast<size_t>(i)].type != geojson::Value::Type::Number ||
            !std::isfinite(v->array[static_cast<size_t>(i)].number))
            return fallback;
    }
    return glm::vec3(static_cast<float>(v->array[0].number),
                     static_cast<float>(v->array[1].number),
                     static_cast<float>(v->array[2].number));
}

void writeVec3(JsonWriter& w, const glm::vec3& v) {
    w.beginArray();
    w.number(v.x); w.number(v.y); w.number(v.z);
    w.endArray();
}

void mixHash(uint64_t& h, float value) {
    const uint64_t bits = static_cast<uint64_t>(std::llround(value * 100000.0));
    h ^= bits + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

}  // namespace

void SdfWallDestructionSettings::clamp() {
    wall.width = std::clamp(wall.width, 0.5f, 20.0f);
    wall.height = std::clamp(wall.height, 0.4f, 12.0f);
    wall.thickness = std::clamp(wall.thickness, 0.18f, 1.5f);
    wall.brickWidth = std::clamp(wall.brickWidth, 0.08f, 1.5f);
    wall.brickHeight = std::clamp(wall.brickHeight, 0.05f, 0.8f);
    wall.mortar = std::clamp(wall.mortar, 0.001f, 0.06f);
    wall.mortarRecess = std::clamp(wall.mortarRecess, 0.0f, wall.thickness * 0.25f);
    wall.brickDensity = std::clamp(wall.brickDensity, 200.0f, 8000.0f);
    wall.mortarDensity = std::clamp(wall.mortarDensity, 200.0f, 8000.0f);
    wall.irregularity = std::clamp(wall.irregularity, 0.0f, 1.0f);

    sphere.radius = std::clamp(sphere.radius, 0.03f, std::min(wall.thickness * 0.45f, 3.0f));
    sphere.density = std::clamp(sphere.density, 250.0f, 20000.0f);
    const float speed = glm::length(sphere.initialVelocity);
    if (!std::isfinite(speed)) sphere.initialVelocity = glm::vec3(0.0f, 0.0f, 4.0f);
    if (!std::isfinite(sphere.initialAngularVelocity.x) ||
        !std::isfinite(sphere.initialAngularVelocity.y) ||
        !std::isfinite(sphere.initialAngularVelocity.z))
        sphere.initialAngularVelocity = glm::vec3(0.0f);

    fracture.seedCount = std::clamp(fracture.seedCount, 4, 128);
    fracture.resolution = std::clamp(fracture.resolution, 8, 96);
    fracture.irregularity = std::clamp(fracture.irregularity, 0.0f, 1.0f);
    fracture.materialAwareStrength = std::clamp(fracture.materialAwareStrength, 0.0f, 1.0f);
    fracture.affectedWidth = std::clamp(fracture.affectedWidth, 0.2f, wall.width);
    fracture.affectedHeight = std::clamp(fracture.affectedHeight, 0.2f, wall.height);
    fracture.impactImpulseFraction = std::clamp(fracture.impactImpulseFraction, 0.0f, 2.0f);

    physics.gravity = std::clamp(physics.gravity, 0.0f, 50.0f);
    physics.simulationFrequency = std::clamp(physics.simulationFrequency, 30.0f, 480.0f);
    physics.solverIterations = std::clamp(physics.solverIterations, 1, 32);
    physics.substeps = std::clamp(physics.substeps, 1, 8);
    physics.restitution = std::clamp(physics.restitution, 0.0f, 1.0f);
    physics.staticFriction = std::clamp(physics.staticFriction, 0.0f, 1.5f);
    physics.dynamicFriction = std::clamp(physics.dynamicFriction, 0.0f, 1.5f);
    physics.contactTolerance = std::clamp(physics.contactTolerance, 0.0001f, 0.02f);
    physics.sleepingLinearThreshold = std::clamp(physics.sleepingLinearThreshold, 0.001f, 1.0f);
    physics.sleepingAngularThreshold = std::clamp(physics.sleepingAngularThreshold, 0.001f, 2.0f);
    physics.sleepTime = std::clamp(physics.sleepTime, 0.05f, 5.0f);

    visual.fragmentDetail = std::clamp(visual.fragmentDetail, 0.25f, 2.0f);
    visual.dustIntensity = std::clamp(visual.dustIntensity, 0.0f, 2.0f);
    visual.secondaryDebris = std::clamp(visual.secondaryDebris, 0.0f, 2.0f);
    visual.shadowQuality = std::clamp(visual.shadowQuality, 0.0f, 1.0f);
}

bool SdfWallDestructionSettings::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(wall.width) || wall.width <= 0.0f) return fail("wall width invalid");
    if (!std::isfinite(wall.height) || wall.height <= 0.0f) return fail("wall height invalid");
    if (!std::isfinite(wall.thickness) || wall.thickness <= 0.0f)
        return fail("wall thickness invalid");
    if (!std::isfinite(wall.brickWidth) || wall.brickWidth <= 0.0f)
        return fail("brick width invalid");
    if (!std::isfinite(wall.brickHeight) || wall.brickHeight <= 0.0f)
        return fail("brick height invalid");
    if (!std::isfinite(wall.mortar) || wall.mortar < 0.0f) return fail("mortar thickness invalid");
    if (!std::isfinite(sphere.radius) || sphere.radius <= 0.0f) return fail("sphere radius invalid");
    if (sphere.radius * 2.0f >= wall.thickness)
        return fail("sphere diameter must be smaller than wall thickness for containment");
    if (!std::isfinite(sphere.density) || sphere.density <= 0.0f) return fail("sphere density invalid");
    if (!std::isfinite(fracture.seedCount) || fracture.seedCount < 4)
        return fail("fracture seed count must be at least 4");
    if (fracture.seedCount > 128) return fail("fracture seed count exceeds 128");
    if (fracture.resolution < 8 || fracture.resolution > 96)
        return fail("fracture resolution out of range");
    if (!std::isfinite(physics.gravity) || physics.gravity < 0.0f) return fail("gravity invalid");
    if (!std::isfinite(physics.simulationFrequency) || physics.simulationFrequency <= 0.0f)
        return fail("simulation frequency invalid");
    if (physics.solverIterations < 1 || physics.solverIterations > 32)
        return fail("solver iterations out of range");
    if (physics.substeps < 1 || physics.substeps > 8) return fail("substeps out of range");
    if (!std::isfinite(physics.contactTolerance) || physics.contactTolerance <= 0.0f)
        return fail("contact tolerance invalid");
    return true;
}

double SdfWallDestructionSettings::substepSeconds() const {
    const int sub = std::max(1, physics.substeps);
    const double hz = std::max(1.0, static_cast<double>(physics.simulationFrequency) * sub);
    return 1.0 / hz;
}

int SdfWallDestructionSettings::fixedStepsForDuration(double seconds) const {
    return static_cast<int>(std::llround(std::max(0.0, seconds) / substepSeconds()));
}

uint64_t SdfWallDestructionSettings::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = (h ^ (enabled ? 1u : 0u)) * 1099511628211ull;
    mixHash(h, wall.width); mixHash(h, wall.height); mixHash(h, wall.thickness);
    mixHash(h, wall.brickWidth); mixHash(h, wall.brickHeight); mixHash(h, wall.mortar);
    mixHash(h, wall.mortarRecess); mixHash(h, wall.brickDensity); mixHash(h, wall.mortarDensity);
    mixHash(h, wall.irregularity); h ^= wall.seed + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    mixHash(h, sphere.radius); mixHash(h, sphere.density);
    mixHash(h, sphere.startPosition.x); mixHash(h, sphere.startPosition.y); mixHash(h, sphere.startPosition.z);
    mixHash(h, sphere.initialVelocity.x); mixHash(h, sphere.initialVelocity.y); mixHash(h, sphere.initialVelocity.z);
    mixHash(h, sphere.initialAngularVelocity.x); mixHash(h, sphere.initialAngularVelocity.y); mixHash(h, sphere.initialAngularVelocity.z);
    mixHash(h, static_cast<float>(fracture.seedCount)); mixHash(h, static_cast<float>(fracture.resolution));
    h ^= fracture.randomSeed + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    mixHash(h, fracture.irregularity); mixHash(h, fracture.materialAwareStrength);
    mixHash(h, fracture.affectedWidth); mixHash(h, fracture.affectedHeight);
    mixHash(h, fracture.impactImpulseFraction);
    mixHash(h, physics.gravity); mixHash(h, physics.simulationFrequency);
    mixHash(h, static_cast<float>(physics.solverIterations)); mixHash(h, static_cast<float>(physics.substeps));
    mixHash(h, physics.restitution); mixHash(h, physics.staticFriction); mixHash(h, physics.dynamicFriction);
    mixHash(h, physics.contactTolerance); mixHash(h, physics.sleepingLinearThreshold);
    mixHash(h, physics.sleepingAngularThreshold); mixHash(h, physics.sleepTime);
    mixHash(h, physics.continuousCollision ? 1.0f : 0.0f);
    mixHash(h, visual.fragmentDetail); mixHash(h, visual.dustIntensity);
    mixHash(h, visual.secondaryDebris); mixHash(h, visual.shadowQuality);
    mixHash(h, visual.dustEnabled ? 1.0f : 0.0f);
    mixHash(h, visual.debrisEnabled ? 1.0f : 0.0f);
    mixHash(h, visual.shadowsEnabled ? 1.0f : 0.0f);
    return h;
}

void SdfWallDestructionSettings::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("enabled"); w.boolean(enabled);
    w.key("wall");
    w.beginObject();
    w.key("width"); w.number(wall.width);
    w.key("height"); w.number(wall.height);
    w.key("thickness"); w.number(wall.thickness);
    w.key("brickWidth"); w.number(wall.brickWidth);
    w.key("brickHeight"); w.number(wall.brickHeight);
    w.key("mortar"); w.number(wall.mortar);
    w.key("mortarRecess"); w.number(wall.mortarRecess);
    w.key("brickDensity"); w.number(wall.brickDensity);
    w.key("mortarDensity"); w.number(wall.mortarDensity);
    w.key("irregularity"); w.number(wall.irregularity);
    w.key("seed"); w.integer(static_cast<long long>(wall.seed));
    w.endObject();
    w.key("sphere");
    w.beginObject();
    w.key("radius"); w.number(sphere.radius);
    w.key("density"); w.number(sphere.density);
    w.key("startPosition"); writeVec3(w, sphere.startPosition);
    w.key("initialVelocity"); writeVec3(w, sphere.initialVelocity);
    w.key("initialAngularVelocity"); writeVec3(w, sphere.initialAngularVelocity);
    w.endObject();
    w.key("fracture");
    w.beginObject();
    w.key("seedCount"); w.integer(fracture.seedCount);
    w.key("resolution"); w.integer(fracture.resolution);
    w.key("randomSeed"); w.integer(static_cast<long long>(fracture.randomSeed));
    w.key("irregularity"); w.number(fracture.irregularity);
    w.key("materialAwareStrength"); w.number(fracture.materialAwareStrength);
    w.key("affectedWidth"); w.number(fracture.affectedWidth);
    w.key("affectedHeight"); w.number(fracture.affectedHeight);
    w.key("impactImpulseFraction"); w.number(fracture.impactImpulseFraction);
    w.endObject();
    w.key("physics");
    w.beginObject();
    w.key("gravity"); w.number(physics.gravity);
    w.key("simulationFrequency"); w.number(physics.simulationFrequency);
    w.key("solverIterations"); w.integer(physics.solverIterations);
    w.key("substeps"); w.integer(physics.substeps);
    w.key("restitution"); w.number(physics.restitution);
    w.key("staticFriction"); w.number(physics.staticFriction);
    w.key("dynamicFriction"); w.number(physics.dynamicFriction);
    w.key("contactTolerance"); w.number(physics.contactTolerance);
    w.key("sleepingLinearThreshold"); w.number(physics.sleepingLinearThreshold);
    w.key("sleepingAngularThreshold"); w.number(physics.sleepingAngularThreshold);
    w.key("sleepTime"); w.number(physics.sleepTime);
    w.key("continuousCollision"); w.boolean(physics.continuousCollision);
    w.endObject();
    w.key("visual");
    w.beginObject();
    w.key("fragmentDetail"); w.number(visual.fragmentDetail);
    w.key("dustIntensity"); w.number(visual.dustIntensity);
    w.key("secondaryDebris"); w.number(visual.secondaryDebris);
    w.key("shadowQuality"); w.number(visual.shadowQuality);
    w.key("dustEnabled"); w.boolean(visual.dustEnabled);
    w.key("debrisEnabled"); w.boolean(visual.debrisEnabled);
    w.key("shadowsEnabled"); w.boolean(visual.shadowsEnabled);
    w.endObject();
    w.endObject();
}

bool SdfWallDestructionSettings::readJson(const geojson::Value& node,
                                          SdfWallDestructionSettings& out,
                                          std::string* error) {
    out = SdfWallDestructionSettings{};
    if (!node.isObject()) {
        if (error) *error = "wallDestruction must be an object";
        return false;
    }
    out.enabled = readBool(node, "enabled", out.enabled);
    if (const auto* n = node.find("wall"); n && n->isObject()) {
        out.wall.width = readFloat(*n, "width", out.wall.width);
        out.wall.height = readFloat(*n, "height", out.wall.height);
        out.wall.thickness = readFloat(*n, "thickness", out.wall.thickness);
        out.wall.brickWidth = readFloat(*n, "brickWidth", out.wall.brickWidth);
        out.wall.brickHeight = readFloat(*n, "brickHeight", out.wall.brickHeight);
        out.wall.mortar = readFloat(*n, "mortar", out.wall.mortar);
        out.wall.mortarRecess = readFloat(*n, "mortarRecess", out.wall.mortarRecess);
        out.wall.brickDensity = readFloat(*n, "brickDensity", out.wall.brickDensity);
        out.wall.mortarDensity = readFloat(*n, "mortarDensity", out.wall.mortarDensity);
        out.wall.irregularity = readFloat(*n, "irregularity", out.wall.irregularity);
        out.wall.seed = readUInt(*n, "seed", out.wall.seed);
    }
    if (const auto* n = node.find("sphere"); n && n->isObject()) {
        out.sphere.radius = readFloat(*n, "radius", out.sphere.radius);
        out.sphere.density = readFloat(*n, "density", out.sphere.density);
        out.sphere.startPosition = readVec3(*n, "startPosition", out.sphere.startPosition);
        out.sphere.initialVelocity = readVec3(*n, "initialVelocity", out.sphere.initialVelocity);
        out.sphere.initialAngularVelocity = readVec3(*n, "initialAngularVelocity",
                                                     out.sphere.initialAngularVelocity);
    }
    if (const auto* n = node.find("fracture"); n && n->isObject()) {
        out.fracture.seedCount = readInt(*n, "seedCount", out.fracture.seedCount);
        out.fracture.resolution = readInt(*n, "resolution", out.fracture.resolution);
        out.fracture.randomSeed = readUInt(*n, "randomSeed", out.fracture.randomSeed);
        out.fracture.irregularity = readFloat(*n, "irregularity", out.fracture.irregularity);
        out.fracture.materialAwareStrength =
            readFloat(*n, "materialAwareStrength", out.fracture.materialAwareStrength);
        out.fracture.affectedWidth = readFloat(*n, "affectedWidth", out.fracture.affectedWidth);
        out.fracture.affectedHeight = readFloat(*n, "affectedHeight", out.fracture.affectedHeight);
        out.fracture.impactImpulseFraction =
            readFloat(*n, "impactImpulseFraction", out.fracture.impactImpulseFraction);
    }
    if (const auto* n = node.find("physics"); n && n->isObject()) {
        out.physics.gravity = readFloat(*n, "gravity", out.physics.gravity);
        out.physics.simulationFrequency =
            readFloat(*n, "simulationFrequency", out.physics.simulationFrequency);
        out.physics.solverIterations = readInt(*n, "solverIterations", out.physics.solverIterations);
        out.physics.substeps = readInt(*n, "substeps", out.physics.substeps);
        out.physics.restitution = readFloat(*n, "restitution", out.physics.restitution);
        out.physics.staticFriction = readFloat(*n, "staticFriction", out.physics.staticFriction);
        out.physics.dynamicFriction = readFloat(*n, "dynamicFriction", out.physics.dynamicFriction);
        out.physics.contactTolerance = readFloat(*n, "contactTolerance", out.physics.contactTolerance);
        out.physics.sleepingLinearThreshold =
            readFloat(*n, "sleepingLinearThreshold", out.physics.sleepingLinearThreshold);
        out.physics.sleepingAngularThreshold =
            readFloat(*n, "sleepingAngularThreshold", out.physics.sleepingAngularThreshold);
        out.physics.sleepTime = readFloat(*n, "sleepTime", out.physics.sleepTime);
        out.physics.continuousCollision =
            readBool(*n, "continuousCollision", out.physics.continuousCollision);
    }
    if (const auto* n = node.find("visual"); n && n->isObject()) {
        out.visual.fragmentDetail = readFloat(*n, "fragmentDetail", out.visual.fragmentDetail);
        out.visual.dustIntensity = readFloat(*n, "dustIntensity", out.visual.dustIntensity);
        out.visual.secondaryDebris = readFloat(*n, "secondaryDebris", out.visual.secondaryDebris);
        out.visual.shadowQuality = readFloat(*n, "shadowQuality", out.visual.shadowQuality);
        out.visual.dustEnabled = readBool(*n, "dustEnabled", out.visual.dustEnabled);
        out.visual.debrisEnabled = readBool(*n, "debrisEnabled", out.visual.debrisEnabled);
        out.visual.shadowsEnabled = readBool(*n, "shadowsEnabled", out.visual.shadowsEnabled);
    }
    out.clamp();
    return out.validate(error);
}
