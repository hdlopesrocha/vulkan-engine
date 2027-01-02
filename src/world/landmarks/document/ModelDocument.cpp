#include "src/world/landmarks/document/ModelDocument.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/DeleteSignedDistanceOperation.hpp"
#include "src/geometry/sdf/operations/IntersectedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConvexPolyhedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CrenellatedWallDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RobeDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

using Handler = Octree::OctreeNodeDataHandler;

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
void writeJsonField(JsonWriter& w, const geojson::Value& value) {
    documentJsonWrite(w, value);
}

uint64_t fnv(uint64_t h, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) { h ^= bytes[i]; h *= 1099511628211ull; }
    return h;
}
uint64_t fnvString(uint64_t h, const std::string& text) {
    h = fnv(h, text.data(), text.size());
    const unsigned char sep = 0xffu;
    return fnv(h, &sep, 1u);
}

bool readVec3(const geojson::Value& node, const char* key, glm::vec3& out,
              const std::string& context, std::string* error,
              bool required = true) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) {
        if (required) {
            if (error) *error = context + ": missing '" + key + "'";
            return false;
        }
        return true;
    }
    if (!documentJsonReadVec3(v, out)) {
        if (error) *error = context + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

bool readNumber(const geojson::Value& node, const char* key, double& out,
                const std::string& context, std::string* error,
                bool required = true) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) {
        if (required) {
            if (error) *error = context + ": missing '" + key + "'";
            return false;
        }
        return true;
    }
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = context + "." + key + " must be finite";
        return false;
    }
    out = v->number;
    return true;
}

bool readRotation(const geojson::Value& node, glm::vec3& out,
                  const std::string& context, std::string* error) {
    out = glm::vec3(0.0f);
    if (const geojson::Value* r = documentJsonMember(node, "rotationDeg")) {
        if (!documentJsonReadVec3(r, out)) {
            if (error) *error = context + ".rotationDeg must be a vec3";
            return false;
        }
    }
    return true;
}

std::string shapeType(const geojson::Value& shape) {
    std::string type;
    documentJsonReadString(shape, "type", type);
    return type;
}

bool validateShape(const geojson::Value& shape, const std::string& context,
                   std::string* error) {
    if (!shape.isObject()) {
        if (error) *error = context + " must be an object";
        return false;
    }
    if (const geojson::Value* bias = documentJsonMember(shape, "bias")) {
        if (!documentJsonIsFiniteNumber(*bias) || bias->number < 0.0) {
            if (error) *error = context + ".bias must be non-negative";
            return false;
        }
    }
    const std::string type = shapeType(shape);
    if (type.empty()) {
        if (error) *error = context + " is missing 'type'";
        return false;
    }
    auto vecOk = [&](const char* key, bool required) {
        const geojson::Value* v = documentJsonMember(shape, key);
        if (!v) return !required || (error && (*error = context + " missing " + key, false));
        glm::vec3 tmp;
        if (!documentJsonReadVec3(v, tmp)) {
            if (error) *error = context + "." + key + " must be a vec3";
            return false;
        }
        return true;
    };
    auto numOk = [&](const char* key, bool required, double lo) {
        const geojson::Value* v = documentJsonMember(shape, key);
        if (!v) {
            if (!required) return true;
            if (error) *error = context + " missing " + key;
            return false;
        }
        if (!documentJsonIsFiniteNumber(*v) || v->number < lo) {
            if (error) *error = context + "." + key + " invalid";
            return false;
        }
        return true;
    };
    auto rotOk = [&]() {
        if (const geojson::Value* r = documentJsonMember(shape, "rotationDeg")) {
            glm::vec3 tmp;
            if (!documentJsonReadVec3(r, tmp)) {
                if (error) *error = context + ".rotationDeg must be a vec3";
                return false;
            }
        }
        return true;
    };
    if (type == "box") {
        return vecOk("center", true) && vecOk("half", true) && rotOk();
    }
    if (type == "roundedBox") {
        if (!vecOk("center", true) || !vecOk("half", true) || !rotOk())
            return false;
        const geojson::Value* halfNode = documentJsonMember(shape, "half");
        glm::vec3 half(0.0f);
        if (!halfNode || !documentJsonReadVec3(halfNode, half)) {
            if (error) *error = context + ".half must be a vec3";
            return false;
        }
        const float minHalf = std::min(half.x, std::min(half.y, half.z));
        if (!std::isfinite(minHalf) || minHalf <= 0.0f) {
            if (error) *error = context + ".half must be finite and positive";
            return false;
        }
        const geojson::Value* radiusNode = documentJsonMember(shape, "radius");
        if (!radiusNode || !documentJsonIsFiniteNumber(*radiusNode)) {
            if (error) *error = context + " missing radius";
            return false;
        }
        const double radius = radiusNode->number;
        if (radius <= 0.0 || radius > 0.95 * static_cast<double>(minHalf) + 1.0e-6) {
            if (error) *error = context +
                ".radius must be > 0 and <= 0.95 * min(half)";
            return false;
        }
        return true;
    }
    if (type == "sphere" || type == "ellipsoid") {
        const bool hasRadii = documentJsonMember(shape, "radii") != nullptr;
        const bool hasRadius = documentJsonMember(shape, "radius") != nullptr;
        if (!hasRadii && !hasRadius) {
            if (error) *error = context + " requires radius or radii";
            return false;
        }
        return vecOk("center", false) &&
               (!hasRadii || vecOk("radii", true)) &&
               (!hasRadius || numOk("radius", true, 0.0)) && rotOk();
    }
    if (type == "capsule") {
        return vecOk("a", true) && vecOk("b", true) &&
               numOk("radius", true, 0.0);
    }
    if (type == "taperedCapsule") {
        return vecOk("a", true) && vecOk("b", true) &&
               numOk("r1", true, 0.0) && numOk("r2", true, 0.0);
    }
    if (type == "cylinder") {
        const bool hasScale = documentJsonMember(shape, "scale") != nullptr;
        if (hasScale) return vecOk("center", false) && vecOk("scale", true) && rotOk();
        return vecOk("center", false) && numOk("radius", true, 0.0) &&
               numOk("height", true, 0.0) && rotOk();
    }
    if (type == "torus") {
        if (!vecOk("center", false) || !vecOk("radii", true)) return false;
        if (!numOk("scale", false, 0.0)) return false;
        return rotOk();
    }
    if (type == "pyramid") {
        return vecOk("center", true) && numOk("halfX", true, 0.0) &&
               numOk("halfZ", true, 0.0) && numOk("height", true, 0.0) &&
               rotOk();
    }
    if (type == "prism") {
        return vecOk("center", true) && vecOk("size", true) && rotOk();
    }
    if (type == "robe") {
        return vecOk("center", true) && vecOk("scale", true) &&
               numOk("bottomRadius", true, 0.0) &&
               numOk("waistRadius", true, 0.0) &&
               numOk("topRadius", true, 0.0) &&
               numOk("waistHeight", true, 0.0) &&
               numOk("foldAmount", true, 0.0) &&
               numOk("foldCount", false, 0.0) &&
               numOk("foldTwist", false, 0.0) && rotOk();
    }
    if (type == "crenellatedWall") {
        return vecOk("base", true) && numOk("yawDeg", false, -1.0e9) &&
               numOk("length", true, 0.0) && numOk("height", true, 0.0) &&
               numOk("thickness", true, 0.0) &&
               numOk("merlonHeight", false, 0.0) &&
               numOk("merlonWidth", false, 0.0) &&
               numOk("merlonGap", false, 0.0) &&
               numOk("innerParapet", false, 0.0);
    }
    if (type == "convexHull") {
        const geojson::Value* points = documentJsonMember(shape, "points");
        if (!points || !points->isArray() || points->array.size() < 4) {
            if (error) *error = context + ".points needs at least 4 points";
            return false;
        }
        for (const geojson::Value& p : points->array) {
            glm::vec3 tmp;
            if (!documentJsonReadVec3(&p, tmp)) {
                if (error) *error = context + ".points entries must be vec3";
                return false;
            }
        }
        return true;
    }
    if (type == "intersection") {
        const geojson::Value* shapes = documentJsonMember(shape, "shapes");
        if (!shapes || !shapes->isArray() || shapes->array.size() != 2) {
            if (error) *error = context + ".shapes must contain exactly 2 shapes";
            return false;
        }
        return validateShape(shapes->array[0], context + ".shapes[0]", error) &&
               validateShape(shapes->array[1], context + ".shapes[1]", error);
    }
    if (error) *error = context + ": unknown shape type '" + type + "'";
    return false;
}

struct MaterialDef {
    int base = 0;
    glm::vec3 hsv{0.0f, 0.5f, 0.5f};
    bool procedural = false;
};

bool parseMaterial(const geojson::Value& materials, const std::string& name,
                   MaterialDef& out, std::string* error) {
    for (const auto& [key, value] : materials.object) {
        if (key != name) continue;
        if (!value.isObject()) {
            if (error) *error = "material '" + name + "' must be an object";
            return false;
        }
        double base = 0.0;
        if (!readNumber(value, "base", base, "material." + name, error))
            return false;
        out.base = static_cast<int>(std::llround(base));
        out.procedural = false;
        if (const geojson::Value* p = documentJsonMember(value, "procedural")) {
            if (p->type != geojson::Value::Type::Bool) {
                if (error) *error = "material." + name + ".procedural must be bool";
                return false;
            }
            out.procedural = p->boolean;
        }
        if (!readVec3(value, "hsv", out.hsv, "material." + name, error, false))
            return false;
        return true;
    }
    if (error) *error = "unknown material '" + name + "'";
    return false;
}

struct Placement {
    glm::vec3 base{0.0f};
    float yaw = 0.0f;
    float yawDegrees = 0.0f;

    glm::vec3 apply(const glm::vec3& p) const {
        const float c = std::cos(yaw);
        const float s = std::sin(yaw);
        return base + glm::vec3(c * p.x + s * p.z, p.y,
                                -s * p.x + c * p.z);
    }
    glm::vec3 rotationDeg(const glm::vec3& local) const {
        return glm::vec3(local.x + yawDegrees, local.y, local.z);
    }
};

ConvexPolyhedronMesh gablePrismMesh() {
    ConvexPolyhedronMesh mesh;
    mesh.vertices = {
        {-0.5f, -0.5f, -0.5f}, {0.5f, -0.5f, -0.5f},
        {0.5f, -0.5f, 0.5f},   {-0.5f, -0.5f, 0.5f},
        {-0.5f, 0.5f, 0.0f},   {0.5f, 0.5f, 0.0f},
    };
    mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(mesh.vertices);
    return mesh;
}

std::unique_ptr<SignedDistanceFunction> buildShape(
    const geojson::Value& shape, const Placement& placement, float bias,
    std::vector<std::unique_ptr<SignedDistanceFunction>>& pool,
    const std::string& context, std::string* error) {
    if (const geojson::Value* biasNode = documentJsonMember(shape, "bias")) {
        if (documentJsonIsFiniteNumber(*biasNode) && biasNode->number >= 0.0)
            bias = static_cast<float>(biasNode->number);
    }
    const std::string type = shapeType(shape);
    const auto rotation = [&](glm::vec3& out) {
        glm::vec3 local(0.0f);
        readRotation(shape, local, context, error);
        out = placement.rotationDeg(local);
    };
    if (type == "box") {
        glm::vec3 center, half, rot;
        readVec3(shape, "center", center, context, error);
        readVec3(shape, "half", half, context, error);
        rotation(rot);
        const Transformation model(glm::max(glm::abs(half), glm::vec3(0.002f)),
                                   placement.apply(center), rot.x, rot.y, rot.z);
        return std::make_unique<BoxDistanceFunction>(model, bias);
    }
    if (type == "roundedBox") {
        glm::vec3 center, half, rot;
        double radius = 0.0;
        readVec3(shape, "center", center, context, error);
        readVec3(shape, "half", half, context, error);
        readNumber(shape, "radius", radius, context, error);
        rotation(rot);
        const Transformation model(
            glm::max(glm::abs(half), glm::vec3(0.002f)),
            placement.apply(center), rot.x, rot.y, rot.z);
        return std::make_unique<RoundedBoxDistanceFunction>(
            model, static_cast<float>(radius), bias);
    }
    if (type == "sphere" || type == "ellipsoid") {
        glm::vec3 center(0.0f), radii(1.0f), rot;
        readVec3(shape, "center", center, context, error, false);
        if (documentJsonMember(shape, "radii")) {
            readVec3(shape, "radii", radii, context, error);
        } else {
            double radius = 1.0;
            readNumber(shape, "radius", radius, context, error);
            radii = glm::vec3(static_cast<float>(radius));
        }
        rotation(rot);
        const Transformation model(glm::max(glm::abs(radii), glm::vec3(0.01f)),
                                   placement.apply(center), rot.x, rot.y, rot.z);
        return std::make_unique<SphereDistanceFunction>(model, bias);
    }
    if (type == "capsule") {
        glm::vec3 a, b;
        double radius = 0.0;
        readVec3(shape, "a", a, context, error);
        readVec3(shape, "b", b, context, error);
        readNumber(shape, "radius", radius, context, error);
        const Transformation model;
        return std::make_unique<CapsuleDistanceFunction>(
            placement.apply(a), placement.apply(b),
            static_cast<float>(radius), model, bias);
    }
    if (type == "taperedCapsule") {
        glm::vec3 a, b;
        double r1 = 0.0, r2 = 0.0;
        readVec3(shape, "a", a, context, error);
        readVec3(shape, "b", b, context, error);
        readNumber(shape, "r1", r1, context, error);
        readNumber(shape, "r2", r2, context, error);
        const Transformation model;
        return std::make_unique<TaperedCapsuleDistanceFunction>(
            placement.apply(a), placement.apply(b),
            static_cast<float>(r1), static_cast<float>(r2), model, bias);
    }
    if (type == "cylinder") {
        glm::vec3 center(0.0f), scale(1.0f), rot;
        readVec3(shape, "center", center, context, error, false);
        if (documentJsonMember(shape, "scale")) {
            readVec3(shape, "scale", scale, context, error);
        } else {
            double radius = 0.5, height = 1.0;
            readNumber(shape, "radius", radius, context, error);
            readNumber(shape, "height", height, context, error);
            scale = glm::vec3(static_cast<float>(2.0 * radius),
                              static_cast<float>(0.5 * height),
                              static_cast<float>(2.0 * radius));
        }
        rotation(rot);
        const Transformation model(scale, placement.apply(center),
                                   rot.x, rot.y, rot.z);
        return std::make_unique<CylinderDistanceFunction>(model, bias);
    }
    if (type == "torus") {
        glm::vec3 center(0.0f), radii3;
        double scale = 1.0;
        glm::vec3 rot;
        readVec3(shape, "center", center, context, error, false);
        readVec3(shape, "radii", radii3, context, error);
        readNumber(shape, "scale", scale, context, error, false);
        rotation(rot);
        const Transformation model(glm::vec3(static_cast<float>(scale)),
                                   placement.apply(center), rot.x, rot.y, rot.z);
        return std::make_unique<TorusDistanceFunction>(
            glm::vec2(radii3.x, radii3.y), model, bias);
    }
    if (type == "pyramid") {
        glm::vec3 center, rot;
        double halfX = 0.0, halfZ = 0.0, height = 0.0;
        readVec3(shape, "center", center, context, error);
        readNumber(shape, "halfX", halfX, context, error);
        readNumber(shape, "halfZ", halfZ, context, error);
        readNumber(shape, "height", height, context, error);
        rotation(rot);
        const float kSqrt2 = 1.41421356237f;
        const Transformation model(
            glm::vec3(static_cast<float>(halfX) * kSqrt2,
                      static_cast<float>(height),
                      static_cast<float>(halfZ) * kSqrt2),
            placement.apply(center), rot.x, rot.y, rot.z);
        return std::make_unique<PyramidDistanceFunction>(model, bias);
    }
    if (type == "prism") {
        glm::vec3 center, size, rot;
        readVec3(shape, "center", center, context, error);
        readVec3(shape, "size", size, context, error);
        rotation(rot);
        static const ConvexPolyhedronMesh mesh = gablePrismMesh();
        const Transformation model(size, placement.apply(center),
                                   rot.x, rot.y, rot.z);
        return std::make_unique<ConvexPolyhedronDistanceFunction>(model, bias,
                                                                  mesh);
    }
    if (type == "robe") {
        glm::vec3 center, scale, rot;
        double bottom = 0.0, waist = 0.0, top = 0.0, waistHeight = 0.5;
        double foldAmount = 0.0, foldCount = 0.0, foldTwist = 0.0;
        readVec3(shape, "center", center, context, error);
        readVec3(shape, "scale", scale, context, error);
        readNumber(shape, "bottomRadius", bottom, context, error);
        readNumber(shape, "waistRadius", waist, context, error);
        readNumber(shape, "topRadius", top, context, error);
        readNumber(shape, "waistHeight", waistHeight, context, error);
        readNumber(shape, "foldAmount", foldAmount, context, error);
        readNumber(shape, "foldCount", foldCount, context, error, false);
        readNumber(shape, "foldTwist", foldTwist, context, error, false);
        rotation(rot);
        const Transformation model(scale, placement.apply(center),
                                   rot.x, rot.y, rot.z);
        return std::make_unique<RobeDistanceFunction>(
            static_cast<float>(bottom), static_cast<float>(waist),
            static_cast<float>(top), static_cast<float>(waistHeight),
            static_cast<float>(foldAmount),
            static_cast<int>(std::llround(foldCount)),
            static_cast<float>(foldTwist), model, bias);
    }
    if (type == "crenellatedWall") {
        glm::vec3 base;
        double yawDeg = 0.0, length = 0.0, height = 0.0, thickness = 0.0;
        double merlonHeight = 0.0, merlonWidth = 0.0, merlonGap = 0.0;
        double innerParapet = 0.0;
        bool positiveZ = true;
        readVec3(shape, "base", base, context, error);
        readNumber(shape, "yawDeg", yawDeg, context, error, false);
        readNumber(shape, "length", length, context, error);
        readNumber(shape, "height", height, context, error);
        readNumber(shape, "thickness", thickness, context, error);
        readNumber(shape, "merlonHeight", merlonHeight, context, error, false);
        readNumber(shape, "merlonWidth", merlonWidth, context, error, false);
        readNumber(shape, "merlonGap", merlonGap, context, error, false);
        readNumber(shape, "innerParapet", innerParapet, context, error, false);
        if (const geojson::Value* p = documentJsonMember(shape, "parapetPositiveZ")) {
            if (p->type == geojson::Value::Type::Bool) positiveZ = p->boolean;
        }
        const Transformation model(glm::vec3(1.0f), placement.apply(base),
                                   yawDeg + placement.yawDegrees, 0.0f, 0.0f);
        return std::make_unique<CrenellatedWallDistanceFunction>(
            model, bias, static_cast<float>(length),
            static_cast<float>(height), static_cast<float>(thickness),
            static_cast<float>(merlonHeight), static_cast<float>(merlonWidth),
            static_cast<float>(merlonGap), positiveZ,
            static_cast<float>(innerParapet));
    }
    if (type == "convexHull") {
        const geojson::Value* points = documentJsonMember(shape, "points");
        glm::vec3 lo(1.0e30f), hi(-1.0e30f);
        std::vector<glm::vec3> worldPoints;
        worldPoints.reserve(points->array.size());
        for (const geojson::Value& p : points->array) {
            glm::vec3 local;
            documentJsonReadVec3(&p, local);
            const glm::vec3 w = placement.apply(local);
            worldPoints.push_back(w);
            lo = glm::min(lo, w);
            hi = glm::max(hi, w);
        }
        const glm::vec3 size = hi - lo;
        if (size.x <= 1.0e-4f || size.y <= 1.0e-4f || size.z <= 1.0e-4f)
            return nullptr;
        ConvexPolyhedronMesh mesh;
        mesh.vertices.reserve(worldPoints.size());
        for (const glm::vec3& p : worldPoints)
            mesh.vertices.push_back((p - lo) / size - 0.5f);
        mesh.faces = ConvexPolyhedronDistanceFunction::hullFaces(mesh.vertices);
        if (mesh.faces.size() < 4) return nullptr;
        const Transformation model(0.5f * size, 0.5f * (lo + hi), 0.0f, 0.0f,
                                   0.0f);
        return std::make_unique<ConvexPolyhedronDistanceFunction>(model, bias,
                                                                  mesh);
    }
    if (type == "intersection") {
        const geojson::Value* shapes = documentJsonMember(shape, "shapes");
        auto a = buildShape(shapes->array[0], placement, bias, pool,
                            context + ".shapes[0]", error);
        auto b = buildShape(shapes->array[1], placement, bias, pool,
                            context + ".shapes[1]", error);
        if (!a || !b) return nullptr;
        const SignedDistanceFunction* aPtr = a.get();
        const SignedDistanceFunction* bPtr = b.get();
        pool.push_back(std::move(a));
        pool.push_back(std::move(b));
        return std::make_unique<IntersectedDistanceFunction>(*aPtr, *bPtr);
    }
    if (error) *error = context + ": unknown shape type '" + type + "'";
    return nullptr;
}

bool validateSolid(const geojson::Value& solid, const std::string& context,
                   std::string* error) {
    if (!solid.isObject()) {
        if (error) *error = context + " must be an object";
        return false;
    }
    std::string type;
    if (!documentJsonReadString(solid, "type", type)) {
        if (error) *error = context + " missing type";
        return false;
    }
    auto needVec = [&](const char* key) {
        glm::vec3 tmp;
        if (!readVec3(solid, key, tmp, context, error)) return false;
        return true;
    };
    auto needNum = [&](const char* key) {
        double tmp = 0.0;
        return readNumber(solid, key, tmp, context, error);
    };
    if (type == "box") {
        return needVec("center") && needVec("half") && needVec("color");
    }
    if (type == "ellipsoid") {
        return needVec("center") && needVec("radii") && needVec("color");
    }
    if (type == "capsule") {
        return needVec("a") && needVec("b") && needNum("r1") && needNum("r2") &&
               needVec("color");
    }
    if (error) *error = context + ": unknown solid type '" + type + "'";
    return false;
}

bool readColor(const geojson::Value& node, const char* key, glm::vec3& out,
               const std::string& context, std::string* error) {
    return readVec3(node, key, out, context, error);
}

bool applyOperations(const ModelDocument& document, Octree& octree,
                     Handler& updateHandler, Handler& deleteHandler,
                     const Placement& placement, std::string* error) {
    for (size_t i = 0; i < document.operations.size(); ++i) {
        const geojson::Value& op = document.operations[i];
        const std::string ctx = "operations[" + std::to_string(i) + "]";
        const geojson::Value* shape = documentJsonMember(op, "shape");
        if (!shape) {
            if (error) *error = ctx + " missing shape";
            return false;
        }
        std::vector<std::unique_ptr<SignedDistanceFunction>> pool;
        float bias = 0.25f;
        if (const geojson::Value* biasNode = documentJsonMember(op, "sdfBias")) {
            if (documentJsonIsFiniteNumber(*biasNode))
                bias = static_cast<float>(biasNode->number);
        }
        auto fn = buildShape(*shape, placement, bias, pool, ctx + ".shape",
                             error);
        if (!fn) {
            if (error && error->empty()) *error = ctx + " produced no SDF";
            return false;
        }
        std::string materialName;
        if (!documentJsonReadString(op, "material", materialName)) {
            if (error) *error = ctx + " missing material";
            return false;
        }
        MaterialDef material;
        if (!parseMaterial(document.materials, materialName, material, error))
            return false;
        double tile = document.defaultTile;
        documentJsonReadNumber(op, "tile", tile);
        double painterScale = document.defaultPainterScale;
        documentJsonReadNumber(op, "painterScale", painterScale);
        double localSimplifier = document.simplifier;
        documentJsonReadNumber(op, "simplifier", localSimplifier);
        std::string kind;
        documentJsonReadString(op, "op", kind);
        const Simplifier simplifierObj(static_cast<float>(localSimplifier));
        const TriplanarMappingPainter painter(
            glm::vec2(static_cast<float>(painterScale)));
        const int brushIndex = material.procedural
            ? makeProceduralBrush(material.base)
            : material.base;
        const SimpleBrush brush(brushIndex, material.hsv);
        if (kind == "cut") {
            octree.apply(DeleteSignedDistanceOperation(), *fn, brush, painter,
                         static_cast<float>(tile), simplifierObj, updateHandler,
                         deleteHandler);
        } else {
            octree.apply(AddSignedDistanceOperation(), *fn, brush, painter,
                         static_cast<float>(tile), simplifierObj, updateHandler,
                         deleteHandler);
        }
    }
    return true;
}

} // namespace

ModelDocument::ModelDocument() {
    materials = jobject();
    program = jobject();
    impostor = jobject();
    extraFields = jobject();
}

bool ModelDocument::hasProgram() const {
    return program.isObject() && !program.object.empty();
}

double ModelDocument::dimension(const char* key, double fallback) const {
    auto it = dimensions.find(key ? key : "");
    return it == dimensions.end() ? fallback : it->second;
}

uint32_t ModelDocument::impostorSeed() const {
    double value = 0.0;
    if (documentJsonReadNumber(impostor, "seed", value) && value >= 0.0)
        return static_cast<uint32_t>(value);
    return 0u;
}

float ModelDocument::impostorHeight() const {
    double value = 1.0;
    if (documentJsonReadNumber(impostor, "height", value) && value > 0.0)
        return static_cast<float>(value);
    auto it = dimensions.find("totalHeight");
    return it != dimensions.end() && it->second > 0.0
        ? static_cast<float>(it->second) : 1.0f;
}

glm::vec3 ModelDocument::impostorFallbackTint() const {
    glm::vec3 tint(1.0f);
    if (const geojson::Value* node = documentJsonMember(impostor, "fallbackTint"))
        documentJsonReadVec3(node, tint);
    return tint;
}

float ModelDocument::impostorHandoffDistance() const {
    double value = 0.0;
    if (documentJsonReadNumber(impostor, "handoffDistance", value) &&
        value >= 0.0)
        return static_cast<float>(value);
    return 0.0f;
}

bool ModelDocument::validate(std::string* error,
                             std::vector<std::string>* warnings) const {
    (void)warnings;
    if (formatVersion != kFormatVersion) {
        if (error) *error = "model version unsupported";
        return false;
    }
    if (name.empty()) {
        if (error) *error = "metadata.name is empty";
        return false;
    }
    if (modelType.empty()) {
        if (error) *error = "modelType is empty";
        return false;
    }
    for (const auto& [key, value] : dimensions) {
        if (!std::isfinite(value)) {
            if (error) *error = "dimension '" + key + "' is not finite";
            return false;
        }
    }
    if (!std::isfinite(rootOffset.x) || !std::isfinite(rootOffset.y) ||
        !std::isfinite(rootOffset.z)) {
        if (error) *error = "model rootOffset is not finite";
        return false;
    }
    if (!std::isfinite(rootLength) || rootLength <= 0.0f ||
        !std::isfinite(simplifier) || simplifier < 0.0f ||
        !std::isfinite(defaultPainterScale) || defaultPainterScale <= 0.0f ||
        !std::isfinite(defaultTile) || defaultTile <= 0.0f) {
        if (error) *error = "model root/simplifier/defaults invalid";
        return false;
    }
    if (comments.empty()) {
        if (error) *error = "comments must describe each model element group";
        return false;
    }
    for (const std::string& comment : comments) {
        if (comment.empty()) {
            if (error) *error = "comments entries must not be empty";
            return false;
        }
    }
    if (!materials.isObject()) {
        if (error) *error = "materials must be an object";
        return false;
    }
    for (const auto& [key, value] : materials.object) {
        if (!value.isObject()) {
            if (error) *error = "material '" + key + "' must be an object";
            return false;
        }
        double base = 0.0;
        if (!readNumber(value, "base", base, "material." + key, error) ||
            base < 0.0) {
            if (error && base < 0.0) *error = "material '" + key + "' invalid base";
            return false;
        }
        const long long baseInteger = static_cast<long long>(std::llround(base));
        if (baseInteger < 0 ||
            !StadiumMaterialProfiles::isSupportedMaterialBase(
                static_cast<uint32_t>(baseInteger))) {
            if (error) *error = "material '" + key +
                                "' base must be a source (0..112) or dedicated "
                                "stadium material slot (199..252)";
            return false;
        }

        const geojson::Value* procedural = documentJsonMember(value, "procedural");
        if (!procedural || procedural->type != geojson::Value::Type::Bool ||
            !procedural->boolean) {
            if (error) *error = "material '" + key + "' must use a procedural texture (procedural: true)";
            return false;
        }
        glm::vec3 hsv;
        if (!readVec3(value, "hsv", hsv, "material." + key, error, false))
            return false;
    }
    if (hasProgram()) {
        if (!program.isObject()) {
            if (error) *error = "program must be an object";
            return false;
        }
        const geojson::Value* programMaterials = documentJsonMember(program, "materials");
        if (programMaterials && programMaterials->isObject()) {
            for (const auto& [key, value] : programMaterials->object) {
                if (!value.isObject()) continue;
                const geojson::Value* procedural =
                    documentJsonMember(value, "procedural");
                if (procedural &&
                    (procedural->type != geojson::Value::Type::Bool ||
                     !procedural->boolean)) {
                    if (error) *error = "program material '" + key +
                                        "' must use a procedural texture (procedural: true)";
                    return false;
                }
            }
        }
    }
    if (operations.empty() && !hasProgram()) {
        if (error) *error = "operations must not be empty (or provide a program)";
        return false;
    }
    for (size_t i = 0; i < operations.size(); ++i) {
        const geojson::Value& op = operations[i];
        const std::string ctx = "operations[" + std::to_string(i) + "]";
        if (!op.isObject()) {
            if (error) *error = ctx + " must be an object";
            return false;
        }
        std::string kind;
        if (!documentJsonReadString(op, "op", kind)) {
            if (error) *error = ctx + " missing op";
            return false;
        }
        if (kind != "add" && kind != "cut") {
            if (error) *error = ctx + " op must be add|cut";
            return false;
        }
        std::string material;
        if (!documentJsonReadString(op, "material", material)) {
            if (error) *error = ctx + " missing material";
            return false;
        }
        MaterialDef def;
        if (!parseMaterial(materials, material, def, error)) {
            if (error) *error = ctx + ": " + *error;
            return false;
        }
        double tile = defaultTile;
        if (!readNumber(op, "tile", tile, ctx, error, false) || tile <= 0.0) {
            if (error) *error = ctx + ".tile must be positive";
            return false;
        }
        double painterScale = defaultPainterScale;
        if (!readNumber(op, "painterScale", painterScale, ctx, error, false) ||
            painterScale <= 0.0) {
            if (error) *error = ctx + ".painterScale must be positive";
            return false;
        }
        const geojson::Value* shape = documentJsonMember(op, "shape");
        if (!shape) {
            if (error) *error = ctx + " missing shape";
            return false;
        }
        if (!validateShape(*shape, ctx + ".shape", error)) return false;
    }
    if (!impostor.isObject()) {
        if (error) *error = "impostor must be an object";
        return false;
    }
    const geojson::Value* solids = documentJsonMember(impostor, "solids");
    if (!solids || !solids->isArray() || solids->array.empty()) {
        if (error) *error = "impostor.solids must be a non-empty array";
        return false;
    }
    for (size_t i = 0; i < solids->array.size(); ++i) {
        if (!validateSolid(solids->array[i],
                           "impostor.solids[" + std::to_string(i) + "]",
                           error))
            return false;
    }
    return true;
}

std::string ModelDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string(kFormatIdentifier);
    w.key("version"); w.number(static_cast<double>(kFormatVersion));
    geojson::Value meta = jobject();
    documentJsonSetMember(meta, "name", jstr(name));
    if (!description.empty())
        documentJsonSetMember(meta, "description", jstr(description));
    documentJsonSetMember(meta, "engineVersion", jstr(engineVersion));
    if (!createdUtc.empty())
        documentJsonSetMember(meta, "createdUtc", jstr(createdUtc));
    w.key("metadata"); writeJsonField(w, meta);
    w.key("comments");
    w.beginArray();
    for (const std::string& comment : comments) w.string(comment);
    w.endArray();
    w.key("modelType"); w.string(modelType);
    geojson::Value dims = jobject();
    for (const auto& [key, value] : dimensions)
        documentJsonSetMember(dims, key, jnum(value));
    w.key("dimensions"); writeJsonField(w, dims);
    geojson::Value bounds = jobject();
    documentJsonSetMember(bounds, "rootOffset", documentJsonVec3(rootOffset));
    documentJsonSetMember(bounds, "rootLength", jnum(rootLength));
    documentJsonSetMember(bounds, "simplifier", jnum(simplifier));
    documentJsonSetMember(bounds, "defaultPainterScale", jnum(defaultPainterScale));
    documentJsonSetMember(bounds, "defaultTile", jnum(defaultTile));
    w.key("bounds"); writeJsonField(w, bounds);
    w.key("materials"); writeJsonField(w, materials);
    if (hasProgram()) {
        w.key("program"); writeJsonField(w, program);
    }
    w.key("operations");
    w.beginArray();
    for (const geojson::Value& op : operations) writeJsonField(w, op);
    w.endArray();
    w.key("impostor"); writeJsonField(w, impostor);
    if (extraFields.isObject()) {
        static const std::set<std::string> known = {
            "format", "version", "metadata", "comments", "modelType",
            "dimensions", "bounds", "materials", "program", "operations",
            "impostor"};
        for (const auto& [key, value] : extraFields.object) {
            if (known.count(key)) continue;
            w.key(key); writeJsonField(w, value);
        }
    }
    w.endObject();
    return w.str();
}

bool ModelDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "model root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized model format: " +
                            (format.empty() ? std::string("<missing>") : format);
        return false;
    }
    int sourceVersion = kFormatVersion;
    if (const geojson::Value* version = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*version) || version->number < 1.0 ||
            std::floor(version->number) != version->number) {
            if (error) *error = "model version is invalid";
            return false;
        }
        sourceVersion = static_cast<int>(version->number);
    }
    if (sourceVersion > kFormatVersion) {
        if (error) *error = "model version " + std::to_string(sourceVersion) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    ModelDocument loaded;
    loaded.formatVersion = kFormatVersion;
    const geojson::Value* meta = documentJsonMember(root, "metadata");
    if (!meta || !meta->isObject()) {
        if (error) *error = "metadata must be an object";
        return false;
    }
    documentJsonReadString(*meta, "name", loaded.name);
    documentJsonReadString(*meta, "description", loaded.description);
    documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    documentJsonReadString(*meta, "createdUtc", loaded.createdUtc);
    if (!documentJsonReadString(root, "modelType", loaded.modelType)) {
        if (error) *error = "modelType is required";
        return false;
    }
    if (const geojson::Value* dims = documentJsonMember(root, "dimensions")) {
        if (!dims->isObject()) {
            if (error) *error = "dimensions must be an object";
            return false;
        }
        for (const auto& [key, value] : dims->object) {
            if (!documentJsonIsFiniteNumber(value)) {
                if (error) *error = "dimension '" + key + "' must be finite";
                return false;
            }
            loaded.dimensions[key] = value.number;
        }
    }
    if (const geojson::Value* bounds = documentJsonMember(root, "bounds")) {
        if (!bounds->isObject()) {
            if (error) *error = "bounds must be an object";
            return false;
        }
        readVec3(*bounds, "rootOffset", loaded.rootOffset, "bounds", error);
        double value = loaded.rootLength;
        if (readNumber(*bounds, "rootLength", value, "bounds", error, false))
            loaded.rootLength = static_cast<float>(value);
        value = loaded.simplifier;
        if (readNumber(*bounds, "simplifier", value, "bounds", error, false))
            loaded.simplifier = static_cast<float>(value);
        value = loaded.defaultPainterScale;
        if (readNumber(*bounds, "defaultPainterScale", value, "bounds", error,
                       false))
            loaded.defaultPainterScale = static_cast<float>(value);
        value = loaded.defaultTile;
        if (readNumber(*bounds, "defaultTile", value, "bounds", error, false))
            loaded.defaultTile = static_cast<float>(value);
    }
    if (const geojson::Value* mats = documentJsonMember(root, "materials")) {
        loaded.materials = *mats;
    }
    if (const geojson::Value* commentsNode = documentJsonMember(root, "comments")) {
        if (!commentsNode->isArray()) {
            if (error) *error = "comments must be an array of strings";
            return false;
        }
        for (const geojson::Value& item : commentsNode->array) {
            if (item.type != geojson::Value::Type::String || item.string.empty()) {
                if (error) *error = "comments entries must be non-empty strings";
                return false;
            }
            loaded.comments.push_back(item.string);
        }
    }
    if (const geojson::Value* programNode = documentJsonMember(root, "program")) {
        if (!programNode->isObject()) {
            if (error) *error = "program must be an object";
            return false;
        }
        loaded.program = *programNode;
    }
    if (const geojson::Value* ops = documentJsonMember(root, "operations")) {
        if (!ops->isArray()) {
            if (error) *error = "operations must be an array";
            return false;
        }
        loaded.operations = ops->array;
    }
    if (const geojson::Value* imp = documentJsonMember(root, "impostor")) {
        loaded.impostor = *imp;
    }
    geojson::Value extras = jobject();
    static const std::set<std::string> known = {
        "format", "version", "metadata", "comments", "modelType",
        "dimensions", "bounds", "materials", "program", "operations",
        "impostor"};
    for (const auto& [key, value] : root.object) {
        if (!known.count(key)) documentJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = "model validation failed: " + validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool ModelDocument::saveToFile(const std::string& path,
                               std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path())
            std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open model file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing model file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed to replace model file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool ModelDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open model file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    ModelDocument loaded;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

uint64_t ModelDocument::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = fnvString(h, modelType);
    h = fnvString(h, serialize());
    return h;
}

bool ModelDocument::stamp(Octree& octree, Handler& updateHandler,
                          Handler& deleteHandler, const glm::vec3& base,
                          float yawRadians, std::string* error) const {
    Placement placement;
    placement.base = base;
    placement.yaw = yawRadians;
    placement.yawDegrees = glm::degrees(yawRadians);
    octree.setMin(base + rootOffset);
    octree.setLength(rootLength);
    octree.reset();
    return applyOperations(*this, octree, updateHandler, deleteHandler,
                           placement, error);
}

bool ModelDocument::stampInto(Octree& octree, Handler& updateHandler,
                              Handler& deleteHandler, const glm::vec3& base,
                              float yawRadians, std::string* error) const {
    std::string validationError;
    if (!validate(&validationError)) {
        if (error) {
            *error = "ModelDocument::stampInto validation failed: " +
                     validationError;
        }
        return false;
    }
    if (hasProgram()) {
        if (error) {
            *error = "ModelDocument::stampInto does not execute embedded "
                     "SceneProgram documents";
        }
        return false;
    }
    if (operations.empty()) {
        if (error) *error = "ModelDocument::stampInto has no operations";
        return false;
    }
    if (!std::isfinite(octree.getLengthX()) || octree.getLengthX() <= 0.0f) {
        if (error) {
            *error = "ModelDocument::stampInto requires a configured octree root "
                     "with finite positive length";
        }
        return false;
    }
    Placement placement;
    placement.base = base;
    placement.yaw = yawRadians;
    placement.yawDegrees = glm::degrees(yawRadians);
    return applyOperations(*this, octree, updateHandler, deleteHandler,
                           placement, error);
}

std::vector<treeimpostor::Solid> ModelDocument::impostorSolids(
    std::string* error) const {
    std::vector<treeimpostor::Solid> solids;
    const geojson::Value* list = documentJsonMember(impostor, "solids");
    if (!list || !list->isArray()) {
        if (error) *error = "impostor.solids missing";
        return solids;
    }
    solids.reserve(list->array.size());
    for (size_t i = 0; i < list->array.size(); ++i) {
        const geojson::Value& node = list->array[i];
        const std::string ctx = "impostor.solids[" + std::to_string(i) + "]";
        std::string type;
        documentJsonReadString(node, "type", type);
        treeimpostor::Solid solid;
        glm::vec3 color(0.7f);
        if (!readColor(node, "color", color, ctx, error)) return {};
        solid.color = color;
        if (type == "box") {
            solid.shape = treeimpostor::Solid::Shape::Box;
            if (!readVec3(node, "center", solid.center, ctx, error) ||
                !readVec3(node, "half", solid.halfExtents, ctx, error))
                return {};
        } else if (type == "ellipsoid") {
            solid.shape = treeimpostor::Solid::Shape::Ellipsoid;
            if (!readVec3(node, "center", solid.center, ctx, error) ||
                !readVec3(node, "radii", solid.halfExtents, ctx, error))
                return {};
        } else if (type == "capsule") {
            solid.shape = treeimpostor::Solid::Shape::Capsule;
            double r1 = 0.0, r2 = 0.0;
            if (!readVec3(node, "a", solid.a, ctx, error) ||
                !readVec3(node, "b", solid.b, ctx, error) ||
                !readNumber(node, "r1", r1, ctx, error) ||
                !readNumber(node, "r2", r2, ctx, error))
                return {};
            solid.r1 = static_cast<float>(r1);
            solid.r2 = static_cast<float>(r2);
        } else {
            if (error) *error = ctx + " unknown solid type";
            return {};
        }
        solids.push_back(solid);
    }
    return solids;
}
