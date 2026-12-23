#include "src/core/settings/SdfMasonryWallDestructionSettings.hpp"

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
    return static_cast<uint32_t>(std::llround(std::clamp(v->number, 0.0, 4294967295.0)));
}

bool readBool(const geojson::Value& node, const char* key, bool fallback) {
    const geojson::Value* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return fallback;
    return v->boolean;
}

glm::vec3 readVec3(const geojson::Value& node, const char* key,
                   const glm::vec3& fallback) {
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

void mixHashUInt(uint64_t& h, uint32_t value) {
    h ^= static_cast<uint64_t>(value) + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

}  // namespace

void SdfMasonryWallDestructionSettings::clamp() {
    wall.width = std::clamp(wall.width, 0.6f, 12.0f);
    wall.height = std::clamp(wall.height, 0.5f, 8.0f);
    wall.thickness = std::clamp(wall.thickness, 0.05f, 0.8f);
    wall.brickLength = std::clamp(wall.brickLength, 0.08f, 0.6f);
    wall.brickHeight = std::clamp(wall.brickHeight, 0.03f, 0.3f);
    wall.brickDepth = std::clamp(wall.brickDepth, 0.04f, wall.thickness);
    wall.mortar = std::clamp(wall.mortar, 0.002f, 0.04f);
    wall.mortarRecess = std::clamp(wall.mortarRecess, 0.0f, wall.thickness * 0.25f);
    wall.brickDensity = std::clamp(wall.brickDensity, 200.0f, 8000.0f);
    wall.mortarDensity = std::clamp(wall.mortarDensity, 200.0f, 8000.0f);
    wall.irregularity = std::clamp(wall.irregularity, 0.0f, 1.0f);

    sphere.radius = std::clamp(sphere.radius, 0.05f, 2.0f);
    sphere.density = std::clamp(sphere.density, 250.0f, 20000.0f);
    if (!std::isfinite(sphere.initialVelocity.x) ||
        !std::isfinite(sphere.initialVelocity.y) ||
        !std::isfinite(sphere.initialVelocity.z))
        sphere.initialVelocity = glm::vec3(0.0f, 0.0f, -8.0f);
    if (!std::isfinite(sphere.initialAngularVelocity.x) ||
        !std::isfinite(sphere.initialAngularVelocity.y) ||
        !std::isfinite(sphere.initialAngularVelocity.z))
        sphere.initialAngularVelocity = glm::vec3(0.0f);

    structure.mortarStrength = std::clamp(structure.mortarStrength, 0.05f, 4.0f);
    structure.directImpactRadius = std::clamp(structure.directImpactRadius, 0.1f, 3.0f);
    structure.damageRadius = std::clamp(structure.damageRadius,
                                        structure.directImpactRadius,
                                        std::max(wall.width, wall.height) * 1.5f);
    structure.crackSpeed = std::clamp(structure.crackSpeed, 0.05f, 8.0f);
    structure.supportDelay = std::clamp(structure.supportDelay, 0.02f, 3.0f);
    structure.neighborLoad = std::clamp(structure.neighborLoad, 0.0f, 2.0f);
    structure.bondFailureLoad = std::clamp(structure.bondFailureLoad, 0.1f, 4.0f);
    structure.impactImpulse = std::clamp(structure.impactImpulse, 0.0f, 3.0f);

    physics.gravity = std::clamp(physics.gravity, 0.0f, 50.0f);
    physics.simulationFrequency = std::clamp(physics.simulationFrequency, 10.0f, 240.0f);
    physics.solverIterations = std::clamp(physics.solverIterations, 1, 32);
    physics.substeps = std::clamp(physics.substeps, 1, 8);
    physics.restitution = std::clamp(physics.restitution, 0.0f, 1.0f);
    physics.staticFriction = std::clamp(physics.staticFriction, 0.0f, 1.5f);
    physics.dynamicFriction = std::clamp(physics.dynamicFriction, 0.0f, 1.5f);
    physics.contactTolerance = std::clamp(physics.contactTolerance, 0.0001f, 0.02f);
    physics.sleepingLinearThreshold =
        std::clamp(physics.sleepingLinearThreshold, 0.001f, 1.0f);
    physics.sleepingAngularThreshold =
        std::clamp(physics.sleepingAngularThreshold, 0.001f, 2.0f);
    physics.sleepTime = std::clamp(physics.sleepTime, 0.05f, 5.0f);

    visual.dustIntensity = std::clamp(visual.dustIntensity, 0.0f, 2.0f);
    visual.secondaryDebris = std::clamp(visual.secondaryDebris, 0.0f, 2.0f);
}

bool SdfMasonryWallDestructionSettings::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!std::isfinite(wall.width) || wall.width <= 0.0f) return fail("wall width invalid");
    if (!std::isfinite(wall.height) || wall.height <= 0.0f) return fail("wall height invalid");
    if (!std::isfinite(wall.thickness) || wall.thickness <= 0.0f)
        return fail("wall thickness invalid");
    if (!std::isfinite(wall.brickLength) || wall.brickLength <= 0.0f ||
        wall.brickLength >= wall.width)
        return fail("brick length invalid");
    if (!std::isfinite(wall.brickHeight) || wall.brickHeight <= 0.0f ||
        wall.brickHeight >= wall.height)
        return fail("brick height invalid");
    if (!std::isfinite(wall.brickDepth) || wall.brickDepth <= 0.0f ||
        wall.brickDepth > wall.thickness)
        return fail("brick depth invalid");
    if (!std::isfinite(wall.mortar) || wall.mortar < 0.0f) return fail("mortar thickness invalid");
    if (!std::isfinite(sphere.radius) || sphere.radius <= 0.0f) return fail("sphere radius invalid");
    if (!std::isfinite(sphere.density) || sphere.density <= 0.0f)
        return fail("sphere density invalid");
    if (!std::isfinite(structure.directImpactRadius) || structure.directImpactRadius <= 0.0f)
        return fail("direct impact radius invalid");
    if (!std::isfinite(structure.damageRadius) ||
        structure.damageRadius < structure.directImpactRadius)
        return fail("damage radius invalid");
    if (!std::isfinite(structure.crackSpeed) || structure.crackSpeed <= 0.0f)
        return fail("crack speed invalid");
    if (!std::isfinite(structure.supportDelay) || structure.supportDelay <= 0.0f)
        return fail("support delay invalid");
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

double SdfMasonryWallDestructionSettings::substepSeconds() const {
    const int sub = std::max(1, physics.substeps);
    const double hz = std::max(1.0, static_cast<double>(physics.simulationFrequency) * sub);
    return 1.0 / hz;
}

int SdfMasonryWallDestructionSettings::fixedStepsForDuration(double seconds) const {
    return static_cast<int>(std::llround(std::max(0.0, seconds) / substepSeconds()));
}

uint64_t SdfMasonryWallDestructionSettings::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    mixHash(h, enabled ? 1.0f : 0.0f);
    mixHash(h, wall.width); mixHash(h, wall.height); mixHash(h, wall.thickness);
    mixHash(h, wall.brickLength); mixHash(h, wall.brickHeight); mixHash(h, wall.brickDepth);
    mixHash(h, wall.mortar); mixHash(h, wall.mortarRecess);
    mixHash(h, wall.brickDensity); mixHash(h, wall.mortarDensity);
    mixHash(h, wall.irregularity); mixHashUInt(h, wall.seed);
    mixHash(h, sphere.radius); mixHash(h, sphere.density);
    mixHash(h, sphere.startPosition.x); mixHash(h, sphere.startPosition.y);
    mixHash(h, sphere.startPosition.z);
    mixHash(h, sphere.initialVelocity.x); mixHash(h, sphere.initialVelocity.y);
    mixHash(h, sphere.initialVelocity.z);
    mixHash(h, sphere.initialAngularVelocity.x); mixHash(h, sphere.initialAngularVelocity.y);
    mixHash(h, sphere.initialAngularVelocity.z);
    mixHash(h, structure.mortarStrength); mixHash(h, structure.directImpactRadius);
    mixHash(h, structure.damageRadius); mixHash(h, structure.crackSpeed);
    mixHash(h, structure.supportDelay); mixHash(h, structure.neighborLoad);
    mixHash(h, structure.bondFailureLoad); mixHash(h, structure.impactImpulse);
    mixHashUInt(h, structure.randomSeed);
    mixHash(h, physics.gravity); mixHash(h, physics.simulationFrequency);
    mixHash(h, static_cast<float>(physics.solverIterations));
    mixHash(h, static_cast<float>(physics.substeps));
    mixHash(h, physics.restitution); mixHash(h, physics.staticFriction);
    mixHash(h, physics.dynamicFriction); mixHash(h, physics.contactTolerance);
    mixHash(h, physics.sleepingLinearThreshold); mixHash(h, physics.sleepingAngularThreshold);
    mixHash(h, physics.sleepTime);
    mixHash(h, physics.continuousCollision ? 1.0f : 0.0f);
    mixHash(h, visual.dustIntensity); mixHash(h, visual.secondaryDebris);
    mixHash(h, visual.dustEnabled ? 1.0f : 0.0f);
    mixHash(h, visual.debrisEnabled ? 1.0f : 0.0f);
    mixHash(h, visual.shadowsEnabled ? 1.0f : 0.0f);
    return h;
}

void SdfMasonryWallDestructionSettings::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("enabled"); w.boolean(enabled);
    w.key("wall");
    w.beginObject();
    w.key("width"); w.number(wall.width);
    w.key("height"); w.number(wall.height);
    w.key("thickness"); w.number(wall.thickness);
    w.key("brickLength"); w.number(wall.brickLength);
    w.key("brickHeight"); w.number(wall.brickHeight);
    w.key("brickDepth"); w.number(wall.brickDepth);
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
    w.key("structure");
    w.beginObject();
    w.key("mortarStrength"); w.number(structure.mortarStrength);
    w.key("directImpactRadius"); w.number(structure.directImpactRadius);
    w.key("damageRadius"); w.number(structure.damageRadius);
    w.key("crackSpeed"); w.number(structure.crackSpeed);
    w.key("supportDelay"); w.number(structure.supportDelay);
    w.key("neighborLoad"); w.number(structure.neighborLoad);
    w.key("bondFailureLoad"); w.number(structure.bondFailureLoad);
    w.key("impactImpulse"); w.number(structure.impactImpulse);
    w.key("randomSeed"); w.integer(static_cast<long long>(structure.randomSeed));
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
    w.key("dustIntensity"); w.number(visual.dustIntensity);
    w.key("secondaryDebris"); w.number(visual.secondaryDebris);
    w.key("dustEnabled"); w.boolean(visual.dustEnabled);
    w.key("debrisEnabled"); w.boolean(visual.debrisEnabled);
    w.key("shadowsEnabled"); w.boolean(visual.shadowsEnabled);
    w.endObject();
    w.endObject();
}

bool SdfMasonryWallDestructionSettings::readJson(
        const geojson::Value& node, SdfMasonryWallDestructionSettings& out,
        std::string* error) {
    out = SdfMasonryWallDestructionSettings{};
    if (!node.isObject()) {
        if (error) *error = "realBrickDestruction must be an object";
        return false;
    }
    out.enabled = readBool(node, "enabled", out.enabled);
    if (const auto* n = node.find("wall"); n && n->isObject()) {
        out.wall.width = readFloat(*n, "width", out.wall.width);
        out.wall.height = readFloat(*n, "height", out.wall.height);
        out.wall.thickness = readFloat(*n, "thickness", out.wall.thickness);
        out.wall.brickLength = readFloat(*n, "brickLength", out.wall.brickLength);
        out.wall.brickHeight = readFloat(*n, "brickHeight", out.wall.brickHeight);
        out.wall.brickDepth = readFloat(*n, "brickDepth", out.wall.brickDepth);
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
        out.sphere.initialAngularVelocity = readVec3(
            *n, "initialAngularVelocity", out.sphere.initialAngularVelocity);
    }
    if (const auto* n = node.find("structure"); n && n->isObject()) {
        out.structure.mortarStrength = readFloat(*n, "mortarStrength", out.structure.mortarStrength);
        out.structure.directImpactRadius = readFloat(
            *n, "directImpactRadius", out.structure.directImpactRadius);
        out.structure.damageRadius = readFloat(*n, "damageRadius", out.structure.damageRadius);
        out.structure.crackSpeed = readFloat(*n, "crackSpeed", out.structure.crackSpeed);
        out.structure.supportDelay = readFloat(*n, "supportDelay", out.structure.supportDelay);
        out.structure.neighborLoad = readFloat(*n, "neighborLoad", out.structure.neighborLoad);
        out.structure.bondFailureLoad = readFloat(
            *n, "bondFailureLoad", out.structure.bondFailureLoad);
        out.structure.impactImpulse = readFloat(*n, "impactImpulse", out.structure.impactImpulse);
        out.structure.randomSeed = readUInt(*n, "randomSeed", out.structure.randomSeed);
    }
    if (const auto* n = node.find("physics"); n && n->isObject()) {
        out.physics.gravity = readFloat(*n, "gravity", out.physics.gravity);
        out.physics.simulationFrequency = readFloat(
            *n, "simulationFrequency", out.physics.simulationFrequency);
        out.physics.solverIterations = readInt(
            *n, "solverIterations", out.physics.solverIterations);
        out.physics.substeps = readInt(*n, "substeps", out.physics.substeps);
        out.physics.restitution = readFloat(*n, "restitution", out.physics.restitution);
        out.physics.staticFriction = readFloat(*n, "staticFriction", out.physics.staticFriction);
        out.physics.dynamicFriction = readFloat(*n, "dynamicFriction", out.physics.dynamicFriction);
        out.physics.contactTolerance = readFloat(
            *n, "contactTolerance", out.physics.contactTolerance);
        out.physics.sleepingLinearThreshold = readFloat(
            *n, "sleepingLinearThreshold", out.physics.sleepingLinearThreshold);
        out.physics.sleepingAngularThreshold = readFloat(
            *n, "sleepingAngularThreshold", out.physics.sleepingAngularThreshold);
        out.physics.sleepTime = readFloat(*n, "sleepTime", out.physics.sleepTime);
        out.physics.continuousCollision = readBool(
            *n, "continuousCollision", out.physics.continuousCollision);
    }
    if (const auto* n = node.find("visual"); n && n->isObject()) {
        out.visual.dustIntensity = readFloat(*n, "dustIntensity", out.visual.dustIntensity);
        out.visual.secondaryDebris = readFloat(*n, "secondaryDebris", out.visual.secondaryDebris);
        out.visual.dustEnabled = readBool(*n, "dustEnabled", out.visual.dustEnabled);
        out.visual.debrisEnabled = readBool(*n, "debrisEnabled", out.visual.debrisEnabled);
        out.visual.shadowsEnabled = readBool(*n, "shadowsEnabled", out.visual.shadowsEnabled);
    }
    out.clamp();
    return out.validate(error);
}
