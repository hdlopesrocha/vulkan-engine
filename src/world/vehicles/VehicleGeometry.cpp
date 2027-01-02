#include "src/world/vehicles/VehicleGeometry.hpp"

#include <cstring>
#include <unordered_set>

#include "src/geometry/sdf/operations/MultiUnionDistanceFunction.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/RoundedBoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/world/vehicles/AutomotiveBodyDistanceFunction.hpp"
#include "src/world/vehicles/AutomotiveBodyModel.hpp"

namespace {

constexpr int kMaxGeometryDepth = 16;
constexpr size_t kMaxGeometryChildren = 128;

bool readFiniteNumber(const geojson::Value& object, const char* key,
                      float& out, bool& found) {
    found = false;
    const geojson::Value* value = documentJsonMember(object, key);
    if (!value) return true;
    if (!documentJsonIsFiniteNumber(*value)) return false;
    out = static_cast<float>(value->number);
    found = true;
    return true;
}

bool readVec3Optional(const geojson::Value& object, const char* key,
                      glm::vec3& out, bool& found) {
    found = false;
    const geojson::Value* value = documentJsonMember(object, key);
    if (!value) return true;
    if (!documentJsonReadVec3(value, out)) return false;
    found = true;
    return true;
}

bool readPositiveVec3(const geojson::Value& object, const char* key,
                      glm::vec3& out, bool required, bool& found,
                      std::string& error, const std::string& context) {
    if (!readVec3Optional(object, key, out, found)) {
        error = context + "." + key + " must be a vec3";
        return false;
    }
    if (required && !found) {
        error = context + " missing '" + key + "'";
        return false;
    }
    if (found) {
        if (!(std::isfinite(out.x) && std::isfinite(out.y) &&
              std::isfinite(out.z)) ||
            out.x <= 0.0f || out.y <= 0.0f || out.z <= 0.0f) {
            error = context + "." + key + " must be finite and positive";
            return false;
        }
    }
    return true;
}

std::string normalizeType(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
        if (c == '_' || c == '-' || c == ' ') continue;
        out.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

VehicleGeometry::Type parseType(const std::string& name) {
    const std::string key = normalizeType(name);
    if (key == "box") return VehicleGeometry::Type::Box;
    if (key == "roundedbox") return VehicleGeometry::Type::RoundedBox;
    if (key == "ellipsoid") return VehicleGeometry::Type::Ellipsoid;
    if (key == "sphere") return VehicleGeometry::Type::Sphere;
    if (key == "cylinder") return VehicleGeometry::Type::Cylinder;
    if (key == "capsule") return VehicleGeometry::Type::Capsule;
    if (key == "taperedcapsule") return VehicleGeometry::Type::TaperedCapsule;
    if (key == "torus") return VehicleGeometry::Type::Torus;
    if (key == "prism") return VehicleGeometry::Type::Prism;
    if (key == "automotivebody" || key == "vehiclebody")
        return VehicleGeometry::Type::AutomotiveBody;
    if (key == "union") return VehicleGeometry::Type::Union;
    if (key == "smoothunion") return VehicleGeometry::Type::SmoothUnion;
    if (key == "intersection") return VehicleGeometry::Type::Intersection;
    if (key == "smoothintersection") return VehicleGeometry::Type::SmoothIntersection;
    if (key == "subtraction" || key == "difference") return VehicleGeometry::Type::Subtraction;
    if (key == "smoothsubtraction" || key == "smoothdifference") return VehicleGeometry::Type::SmoothSubtraction;
    if (key == "transform") return VehicleGeometry::Type::Transform;
    return VehicleGeometry::Type::None;
}

bool isCsg(VehicleGeometry::Type type) {
    switch (type) {
        case VehicleGeometry::Type::Union:
        case VehicleGeometry::Type::SmoothUnion:
        case VehicleGeometry::Type::Intersection:
        case VehicleGeometry::Type::SmoothIntersection:
        case VehicleGeometry::Type::Subtraction:
        case VehicleGeometry::Type::SmoothSubtraction:
            return true;
        default:
            return false;
    }
}

bool parseNode(const geojson::Value& json, VehicleGeometry::Node& out,
               int depth, std::string& error, const std::string& context) {
    if (depth > kMaxGeometryDepth) {
        error = context + ": geometry nesting exceeds depth limit";
        return false;
    }
    if (!json.isObject()) {
        error = context + ": geometry node must be an object";
        return false;
    }
    std::string typeName;
    if (!documentJsonReadString(json, "type", typeName) || typeName.empty()) {
        error = context + ": geometry node missing 'type'";
        return false;
    }
    out = VehicleGeometry::Node{};
    out.type = parseType(typeName);
    if (out.type == VehicleGeometry::Type::None) {
        error = context + ": unknown geometry type '" + typeName + "'";
        return false;
    }

    bool found = false;
    if (!readVec3Optional(json, "position", out.position, found)) {
        if (!readVec3Optional(json, "center", out.position, found)) {
            error = context + ".position must be a vec3";
            return false;
        }
    }
    if (!readVec3Optional(json, "rotationDeg", out.rotationDeg, found)) {
        if (!readVec3Optional(json, "rotation", out.rotationDeg, found)) {
            error = context + ".rotationDeg must be a vec3";
            return false;
        }
    }
    if (const geojson::Value* scaleNode = documentJsonMember(json, "scale")) {
        if (documentJsonIsFiniteNumber(*scaleNode)) {
            const float s = static_cast<float>(scaleNode->number);
            out.scale = glm::vec3(s);
        } else if (!documentJsonReadVec3(scaleNode, out.scale)) {
            error = context + ".scale must be a number or vec3";
            return false;
        }
        if (!(std::isfinite(out.scale.x) && std::isfinite(out.scale.y) &&
              std::isfinite(out.scale.z)) ||
            out.scale.x <= 0.0f || out.scale.y <= 0.0f ||
            out.scale.z <= 0.0f) {
            error = context + ".scale must be finite and positive";
            return false;
        }
    }
    for (const glm::vec3* v : {&out.position, &out.rotationDeg}) {
        if (!(std::isfinite(v->x) && std::isfinite(v->y) && std::isfinite(v->z))) {
            error = context + ": non-finite transform";
            return false;
        }
    }

    auto positive = [&](const char* key, float& target, bool optional,
                        float fallback) -> bool {
        float value = fallback;
        bool has = false;
        if (!readFiniteNumber(json, key, value, has)) {
            error = context + "." + key + " must be a finite number";
            return false;
        }
        if (!has) {
            if (!optional) {
                error = context + " missing '" + key + "'";
                return false;
            }
            value = fallback;
        }
        if (!std::isfinite(value) || value <= 0.0f) {
            error = context + "." + key + " must be positive";
            return false;
        }
        target = value;
        return true;
    };

    switch (out.type) {
        case VehicleGeometry::Type::Box:
        case VehicleGeometry::Type::RoundedBox: {
            bool hasHalf = false;
            if (!readPositiveVec3(json, "half", out.half, false, hasHalf, error,
                                  context))
                return false;
            if (!hasHalf &&
                !readPositiveVec3(json, "halfExtents", out.half, false, hasHalf,
                                  error, context))
                return false;
            if (!hasHalf) {
                glm::vec3 minCorner(0.0f), maxCorner(0.0f);
                bool hasMin = false, hasMax = false;
                if (!readVec3Optional(json, "min", minCorner, hasMin) ||
                    !readVec3Optional(json, "max", maxCorner, hasMax) ||
                    !hasMin || !hasMax) {
                    error = context + " requires half or min/max";
                    return false;
                }
                out.half = glm::abs(maxCorner - minCorner) * 0.5f;
                out.position = (minCorner + maxCorner) * 0.5f;
                if (out.half.x <= 0.0f || out.half.y <= 0.0f ||
                    out.half.z <= 0.0f) {
                    error = context + " min/max must have positive extent";
                    return false;
                }
            }
            if (out.type == VehicleGeometry::Type::RoundedBox) {
                if (!positive("cornerRadius", out.cornerRadius, true, 0.05f))
                    return false;
            }
            break;
        }
        case VehicleGeometry::Type::Ellipsoid: {
            bool hasRadii = false;
            if (!readPositiveVec3(json, "radii", out.radii, false, hasRadii,
                                  error, context))
                return false;
            if (!hasRadii) {
                if (!positive("radius", out.radius, false, 0.5f)) return false;
                out.radii = glm::vec3(out.radius);
            }
            break;
        }
        case VehicleGeometry::Type::Sphere: {
            if (!positive("radius", out.radius, false, 0.5f)) return false;
            break;
        }
        case VehicleGeometry::Type::Cylinder: {
            if (!positive("radius", out.radius, false, 0.5f)) return false;
            if (!positive("height", out.height, false, 1.0f)) return false;
            break;
        }
        case VehicleGeometry::Type::Capsule: {
            if (!positive("radius", out.radius, false, 0.5f)) return false;
            bool hasHalf = false;
            if (!readFiniteNumber(json, "halfLength", out.halfLength, hasHalf)) {
                error = context + ".halfLength must be finite";
                return false;
            }
            if (!hasHalf) {
                float fullLength = 0.0f;
                bool hasFull = false;
                if (!readFiniteNumber(json, "length", fullLength, hasFull)) {
                    error = context + ".length must be finite";
                    return false;
                }
                if (hasFull) {
                    if (fullLength <= 0.0f) {
                        error = context + ".length must be positive";
                        return false;
                    }
                    out.halfLength = fullLength * 0.5f;
                } else {
                    out.halfLength = 0.5f;
                }
            }
            if (out.halfLength < 0.0f || !std::isfinite(out.halfLength)) {
                error = context + ".halfLength must be non-negative";
                return false;
            }
            break;
        }
        case VehicleGeometry::Type::TaperedCapsule: {
            if (!positive("radiusA", out.r1, false, 0.5f)) return false;
            if (!positive("radiusB", out.r2, false, 0.5f)) return false;
            bool hasHalf = false;
            if (!readFiniteNumber(json, "halfLength", out.halfLength, hasHalf)) {
                error = context + ".halfLength must be finite";
                return false;
            }
            if (!hasHalf) out.halfLength = 0.5f;
            if (out.halfLength < 0.0f || !std::isfinite(out.halfLength)) {
                error = context + ".halfLength must be non-negative";
                return false;
            }
            break;
        }
        case VehicleGeometry::Type::Torus: {
            if (!positive("majorRadius", out.majorRadius, false, 1.0f))
                return false;
            if (!positive("minorRadius", out.minorRadius, false, 0.25f))
                return false;
            break;
        }
        case VehicleGeometry::Type::Prism: {
            bool hasSides = false;
            float sides = 6.0f;
            if (!readFiniteNumber(json, "sides", sides, hasSides)) {
                error = context + ".sides must be finite";
                return false;
            }
            if (!hasSides) sides = 6.0f;
            if (!(sides >= 3.0f) || sides > 64.0f) {
                error = context + ".sides must be in [3, 64]";
                return false;
            }
            out.sides = static_cast<int>(std::lround(sides));
            if (!positive("radius", out.radius, false, 0.5f)) return false;
            if (!positive("halfDepth", out.prismHalfDepth, false, 0.5f))
                return false;
            break;
        }
        case VehicleGeometry::Type::AutomotiveBody: {
            std::string regionName;
            if (const geojson::Value* region = documentJsonMember(json, "region")) {
                if (region->type != geojson::Value::Type::String) {
                    error = context + ".region must be a string";
                    return false;
                }
                regionName = region->string;
                if (!automotiveBodyRegionFromName(regionName, out.automotiveRegion)) {
                    error = context + ".region is unknown: " + regionName;
                    return false;
                }
            }
            const geojson::Value* design = documentJsonMember(json, "design");
            if (!design) {
                error = context + " automotiveBody requires a design object";
                return false;
            }
            if (!AutomotiveBodyDesign::readJson(*design, out.automotiveDesign,
                                                &error))
                return false;
            break;
        }
        case VehicleGeometry::Type::Transform: {
            const geojson::Value* child = documentJsonMember(json, "child");
            if (!child) {
                if (const geojson::Value* children =
                        documentJsonMember(json, "children");
                    children && children->isArray() &&
                    children->array.size() == 1) {
                    child = &children->array[0];
                }
            }
            if (!child) {
                error = context + " transform requires a child";
                return false;
            }
            out.children.resize(1);
            if (!parseNode(*child, out.children[0], depth + 1, error,
                           context + ".child"))
                return false;
            break;
        }
        case VehicleGeometry::Type::Union:
        case VehicleGeometry::Type::SmoothUnion:
        case VehicleGeometry::Type::Intersection:
        case VehicleGeometry::Type::SmoothIntersection:
        case VehicleGeometry::Type::Subtraction:
        case VehicleGeometry::Type::SmoothSubtraction: {
            const geojson::Value* children = documentJsonMember(json, "children");
            if (!children || !children->isArray() ||
                children->array.size() < 2) {
                error = context + " requires a children array with >= 2 entries";
                return false;
            }
            if (children->array.size() > kMaxGeometryChildren) {
                error = context + " has too many children";
                return false;
            }
            if (out.type == VehicleGeometry::Type::SmoothUnion ||
                out.type == VehicleGeometry::Type::SmoothIntersection ||
                out.type == VehicleGeometry::Type::SmoothSubtraction) {
                if (!positive("smoothness", out.smoothness, true, 0.02f))
                    return false;
            }
            out.children.resize(children->array.size());
            for (size_t i = 0; i < children->array.size(); ++i) {
                if (!parseNode(children->array[i], out.children[i], depth + 1,
                               error, context + ".children[" +
                                          std::to_string(i) + "]"))
                    return false;
            }
            break;
        }
        case VehicleGeometry::Type::None:
            error = context + ": unsupported geometry type";
            return false;
    }
    return true;
}

float smin(float a, float b, float k) {
    if (k <= 1.0e-6f) return std::min(a, b);
    const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.0f, 1.0f);
    return glm::mix(b, a, h) - k * h * (1.0f - h);
}

float smax(float a, float b, float k) {
    return -smin(-a, -b, k);
}

class VehicleCsgDistanceFunction final : public SignedDistanceFunction {
public:
    VehicleCsgDistanceFunction(VehicleGeometry::Type type,
                              std::vector<std::unique_ptr<SignedDistanceFunction>> children,
                              float smoothness)
        : children_(std::move(children)), type_(type), smoothness_(smoothness) {
        glm::vec3 center(0.0f);
        float maxRadius = 0.0f;
        int finite = 0;
        for (const auto& child : children_) {
            if (!child) continue;
            const BoundingSphere& sphere = child->getBoundingSphere();
            if (std::isfinite(sphere.radius) && sphere.radius > 0.0f) {
                center += sphere.center;
                ++finite;
            }
        }
        if (finite > 0) center /= static_cast<float>(finite);
        for (const auto& child : children_) {
            if (!child) continue;
            const BoundingSphere& sphere = child->getBoundingSphere();
            if (std::isfinite(sphere.radius) && sphere.radius > 0.0f) {
                maxRadius = std::max(maxRadius,
                    glm::length(sphere.center - center) + sphere.radius);
            }
        }
        if (type_ == VehicleGeometry::Type::SmoothUnion ||
            type_ == VehicleGeometry::Type::SmoothIntersection ||
            type_ == VehicleGeometry::Type::SmoothSubtraction) {
            maxRadius += smoothness_;
        }
        m_center = center;
        m_sphere = BoundingSphere(center, maxRadius);
    }

    float distance(const glm::vec3& p) const override {
        if (children_.empty()) return 1.0e9f;
        const auto& c = children_;
        switch (type_) {
            case VehicleGeometry::Type::Union: {
                float d = c[0]->distance(p);
                for (size_t i = 1; i < c.size(); ++i)
                    d = std::min(d, c[i]->distance(p));
                return d;
            }
            case VehicleGeometry::Type::SmoothUnion: {
                float d = c[0]->distance(p);
                for (size_t i = 1; i < c.size(); ++i)
                    d = smin(d, c[i]->distance(p), smoothness_);
                return d;
            }
            case VehicleGeometry::Type::Intersection: {
                float d = c[0]->distance(p);
                for (size_t i = 1; i < c.size(); ++i)
                    d = std::max(d, c[i]->distance(p));
                return d;
            }
            case VehicleGeometry::Type::SmoothIntersection: {
                float d = c[0]->distance(p);
                for (size_t i = 1; i < c.size(); ++i)
                    d = smax(d, c[i]->distance(p), smoothness_);
                return d;
            }
            case VehicleGeometry::Type::Subtraction:
            case VehicleGeometry::Type::SmoothSubtraction: {
                const bool smooth = type_ == VehicleGeometry::Type::SmoothSubtraction;
                const float base = c[0]->distance(p);
                float cut = c[1]->distance(p);
                for (size_t i = 2; i < c.size(); ++i) {
                    const float next = c[i]->distance(p);
                    cut = smooth ? smin(cut, next, smoothness_) : std::min(cut, next);
                }
                if (smooth) return smax(base, -cut, smoothness_);
                return std::max(base, -cut);
            }
            default:
                return 1.0e9f;
        }
    }

    BoundingSphere getSphere(const Transformation&, float) const override {
        return m_sphere;
    }

private:
    std::vector<std::unique_ptr<SignedDistanceFunction>> children_;
    VehicleGeometry::Type type_;
    float smoothness_;
};

// Hard union with a flat bounding-volume hierarchy (MultiUnionDistanceFunction)
// over referenced child fields. Used for flat N-input hard unions (wheel/rim
// spokes, tread blocks, interior clusters) to skip distant operands while
// keeping the exact min() sign/occupancy semantics.
class VehicleBvhUnionDistanceFunction final : public SignedDistanceFunction {
public:
    explicit VehicleBvhUnionDistanceFunction(
        std::vector<std::unique_ptr<SignedDistanceFunction>> children)
        : children_(std::move(children)) {
        std::vector<const SignedDistanceFunction*> shapes;
        shapes.reserve(children_.size());
        for (const auto& child : children_)
            if (child) shapes.push_back(child.get());
        union_ = std::make_unique<MultiUnionDistanceFunction>(shapes);
        m_center = union_->getCenter();
        m_sphere = union_->getSphere(Transformation(), 0.0f);
    }
    float distance(const glm::vec3& p) const override {
        return union_->distance(p);
    }
    ContainmentType check(const BoundingCube& cube) const override {
        return union_->check(cube);
    }
    bool isContained(const BoundingCube& cube) const override {
        return union_->isContained(cube);
    }
    bool isInfinite() const override { return union_->isInfinite(); }
    BoundingSphere getSphere(const Transformation&, float) const override {
        return m_sphere;
    }
private:
    std::vector<std::unique_ptr<SignedDistanceFunction>> children_;
    std::unique_ptr<MultiUnionDistanceFunction> union_;
};

class VehicleTransformDistanceFunction final : public SignedDistanceFunction {
public:
    VehicleTransformDistanceFunction(
        std::unique_ptr<SignedDistanceFunction> child,
        const glm::vec3& translate, const glm::quat& rotation,
        const glm::vec3& scale)
        : child_(std::move(child)),
          translate_(translate),
          inverseRotation_(glm::inverse(rotation)),
          scale_(scale),
          minScale_(std::min(std::abs(scale.x),
                             std::min(std::abs(scale.y), std::abs(scale.z)))) {
        m_center = translate_;
        float radius = 0.0f;
        if (child_) {
            const BoundingSphere& sphere = child_->getBoundingSphere();
            const glm::vec3 localCenter = scale_ * sphere.center;
            m_center = translate_ + rotation * localCenter;
            radius = std::max(std::abs(scale_.x),
                              std::max(std::abs(scale_.y), std::abs(scale_.z))) *
                     sphere.radius;
        }
        m_sphere = BoundingSphere(m_center, radius);
    }

    float distance(const glm::vec3& p) const override {
        if (!child_) return 1.0e9f;
        glm::vec3 local = inverseRotation_ * (p - translate_);
        local /= scale_;
        return child_->distance(local) * minScale_;
    }

    BoundingSphere getSphere(const Transformation&, float) const override {
        return m_sphere;
    }

private:
    std::unique_ptr<SignedDistanceFunction> child_;
    glm::vec3 translate_;
    glm::quat inverseRotation_;
    glm::vec3 scale_;
    float minScale_;
};

class VehicleMatrixDistanceFunction final : public SignedDistanceFunction {
public:
    VehicleMatrixDistanceFunction(
        std::unique_ptr<SignedDistanceFunction> child,
        const glm::mat4& worldFromLocal)
        : child_(std::move(child)), inverse_(glm::inverse(worldFromLocal)) {
        const glm::vec3 c0 = glm::vec3(worldFromLocal[0]);
        const glm::vec3 c1 = glm::vec3(worldFromLocal[1]);
        const glm::vec3 c2 = glm::vec3(worldFromLocal[2]);
        const float l0 = glm::length(c0);
        const float l1 = glm::length(c1);
        const float l2 = glm::length(c2);
        minScale_ = std::min(l0, std::min(l1, l2));
        const float maxScale = std::max(l0, std::max(l1, l2));
        m_center = glm::vec3(worldFromLocal[3]);
        float radius = 0.0f;
        if (child_) {
            const BoundingSphere& sphere = child_->getBoundingSphere();
            m_center = glm::vec3(worldFromLocal * glm::vec4(sphere.center, 1.0f));
            radius = maxScale * sphere.radius;
        }
        m_sphere = BoundingSphere(m_center, radius);
    }

    float distance(const glm::vec3& p) const override {
        if (!child_) return 1.0e9f;
        const glm::vec3 local = glm::vec3(inverse_ * glm::vec4(p, 1.0f));
        return child_->distance(local) * minScale_;
    }

    BoundingSphere getSphere(const Transformation&, float) const override {
        return m_sphere;
    }

private:
    std::unique_ptr<SignedDistanceFunction> child_;
    glm::mat4 inverse_;
    float minScale_ = 1.0f;
};


class VehicleAttachedMatrixDistanceFunction final : public SignedDistanceFunction {
public:
    VehicleAttachedMatrixDistanceFunction(
        const SignedDistanceFunction& child, const glm::mat4& worldFromLocal)
        : child_(&child), inverse_(glm::inverse(worldFromLocal)) {
        const glm::vec3 c0 = glm::vec3(worldFromLocal[0]);
        const glm::vec3 c1 = glm::vec3(worldFromLocal[1]);
        const glm::vec3 c2 = glm::vec3(worldFromLocal[2]);
        const float l0 = glm::length(c0);
        const float l1 = glm::length(c1);
        const float l2 = glm::length(c2);
        minScale_ = std::min(l0, std::min(l1, l2));
        const float maxScale = std::max(l0, std::max(l1, l2));
        m_center = glm::vec3(worldFromLocal[3]);
        float radius = 0.0f;
        const BoundingSphere& sphere = child_->getBoundingSphere();
        m_center = glm::vec3(worldFromLocal * glm::vec4(sphere.center, 1.0f));
        radius = maxScale * sphere.radius;
        m_sphere = BoundingSphere(m_center, radius);
    }
    float distance(const glm::vec3& p) const override {
        const glm::vec3 local = glm::vec3(inverse_ * glm::vec4(p, 1.0f));
        return child_->distance(local) * minScale_;
    }
    BoundingSphere getSphere(const Transformation&, float) const override {
        return m_sphere;
    }
private:
    const SignedDistanceFunction* child_ = nullptr;
    glm::mat4 inverse_{1.0f};
    float minScale_ = 1.0f;
};

uint64_t hashMix(uint64_t hash, uint64_t value) {
    hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    return hash;
}

uint64_t hashFloat(uint64_t hash, float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return hashMix(hash, bits);
}

uint64_t hashNode(uint64_t hash, const VehicleGeometry::Node& node) {
    hash = hashMix(hash, static_cast<uint64_t>(node.type));
    for (int i = 0; i < 3; ++i) {
        hash = hashFloat(hash, node.position[i]);
        hash = hashFloat(hash, node.rotationDeg[i]);
        hash = hashFloat(hash, node.scale[i]);
        hash = hashFloat(hash, node.half[i]);
        hash = hashFloat(hash, node.radii[i]);
    }
    hash = hashFloat(hash, node.radius);
    hash = hashFloat(hash, node.cornerRadius);
    hash = hashFloat(hash, node.height);
    hash = hashFloat(hash, node.halfLength);
    hash = hashFloat(hash, node.r1);
    hash = hashFloat(hash, node.r2);
    hash = hashFloat(hash, node.majorRadius);
    hash = hashFloat(hash, node.minorRadius);
    hash = hashMix(hash, static_cast<uint64_t>(node.sides));
    hash = hashFloat(hash, node.prismHalfDepth);
    hash = hashFloat(hash, node.smoothness);
    hash = hashMix(hash, static_cast<uint64_t>(node.automotiveRegion));
    hash = hashMix(hash, node.automotiveDesign.contentHash());
    hash = hashMix(hash, node.children.size());
    for (const VehicleGeometry::Node& child : node.children)
        hash = hashNode(hash, child);
    return hash;
}

std::unique_ptr<SignedDistanceFunction> buildNode(
    const VehicleGeometry::Node& node, float bias, std::string& error) {
    const Transformation model(glm::vec3(1.0f), node.position, node.rotationDeg.x,
                               node.rotationDeg.y, node.rotationDeg.z);
    auto makeModel = [&](const glm::vec3& scale) {
        return Transformation(scale, node.position, node.rotationDeg.x,
                              node.rotationDeg.y, node.rotationDeg.z);
    };
    switch (node.type) {
        case VehicleGeometry::Type::Box:
            return std::make_unique<BoxDistanceFunction>(makeModel(node.half), bias);
        case VehicleGeometry::Type::RoundedBox:
            return std::make_unique<RoundedBoxDistanceFunction>(
                makeModel(node.half), node.cornerRadius, bias);
        case VehicleGeometry::Type::Ellipsoid:
            return std::make_unique<SphereDistanceFunction>(
                makeModel(node.radii), bias);
        case VehicleGeometry::Type::Sphere:
            return std::make_unique<SphereDistanceFunction>(
                makeModel(glm::vec3(node.radius)), bias);
        case VehicleGeometry::Type::Cylinder:
            return std::make_unique<CylinderDistanceFunction>(
                makeModel(glm::vec3(2.0f * node.radius, 0.5f * node.height,
                                    2.0f * node.radius)), bias);
        case VehicleGeometry::Type::Capsule:
            return std::make_unique<CapsuleDistanceFunction>(
                glm::vec3(0.0f, -node.halfLength, 0.0f),
                glm::vec3(0.0f, node.halfLength, 0.0f), node.radius, model,
                bias);
        case VehicleGeometry::Type::TaperedCapsule:
            return std::make_unique<TaperedCapsuleDistanceFunction>(
                glm::vec3(0.0f, -node.halfLength, 0.0f),
                glm::vec3(0.0f, node.halfLength, 0.0f), node.r1, node.r2,
                model, bias);
        case VehicleGeometry::Type::Torus:
            return std::make_unique<TorusDistanceFunction>(
                glm::vec2(node.majorRadius, node.minorRadius), model, bias);
        case VehicleGeometry::Type::Prism:
            return std::make_unique<PrismDistanceFunction>(
                node.sides, node.radius, node.prismHalfDepth, model, bias);
        case VehicleGeometry::Type::AutomotiveBody: {
            std::string designError;
            if (!AutomotiveBodyDesign::validate(node.automotiveDesign,
                                                &designError)) {
                error = "invalid automotive body design: " + designError;
                return nullptr;
            }
            if (static_cast<int>(node.automotiveRegion) < 0 ||
                static_cast<int>(node.automotiveRegion) >=
                    static_cast<int>(AutomotiveBodyRegion::Count)) {
                error = "invalid automotive body region";
                return nullptr;
            }
            auto bodyModel = std::make_shared<AutomotiveBodyModel>(
                node.automotiveDesign);
            if (!bodyModel->valid()) {
                error = "invalid automotive body profile: " +
                        bodyModel->validationError();
                return nullptr;
            }
            auto field = std::make_unique<AutomotiveBodyDistanceFunction>(
                std::move(bodyModel), node.automotiveRegion, node.position,
                bias);
            if (!field->isFiniteRegion()) {
                // Region absent for this category (e.g. wagon quarter window on
                // a sedan): emit a far-away empty field rather than an error so
                // shared templates stay valid.
            }
            return field;
        }
        case VehicleGeometry::Type::Transform: {
            if (node.children.size() != 1) {
                error = "transform node missing child";
                return nullptr;
            }
            auto child = buildNode(node.children[0], bias, error);
            if (!child) return nullptr;
            return VehicleGeometry::wrapTransform(
                std::move(child), node.position,
                Transformation::getRotation(node.rotationDeg.x,
                                            node.rotationDeg.y,
                                            node.rotationDeg.z),
                node.scale);
        }
        case VehicleGeometry::Type::Union:
        case VehicleGeometry::Type::SmoothUnion:
        case VehicleGeometry::Type::Intersection:
        case VehicleGeometry::Type::SmoothIntersection:
        case VehicleGeometry::Type::Subtraction:
        case VehicleGeometry::Type::SmoothSubtraction: {
            std::vector<std::unique_ptr<SignedDistanceFunction>> children;
            children.reserve(node.children.size());
            for (const auto& childNode : node.children) {
                auto child = buildNode(childNode, bias, error);
                if (!child) return nullptr;
                children.push_back(std::move(child));
            }
            if (node.type == VehicleGeometry::Type::Union &&
                children.size() >= 6) {
                return std::make_unique<VehicleBvhUnionDistanceFunction>(
                    std::move(children));
            }
            return std::make_unique<VehicleCsgDistanceFunction>(
                node.type, std::move(children), node.smoothness);
        }
        case VehicleGeometry::Type::None:
            break;
    }
    error = "empty geometry node";
    return nullptr;
}

size_t countPrimitives(const VehicleGeometry::Node& node) {
    if (isCsg(node.type) || node.type == VehicleGeometry::Type::Transform) {
        size_t count = 0;
        for (const auto& child : node.children)
            count += countPrimitives(child);
        return count;
    }
    return node.type == VehicleGeometry::Type::None ? 0u : 1u;
}

} // namespace

const char* VehicleGeometry::typeName(Type type) {
    switch (type) {
        case Type::None: return "none";
        case Type::Box: return "box";
        case Type::RoundedBox: return "roundedBox";
        case Type::Ellipsoid: return "ellipsoid";
        case Type::Sphere: return "sphere";
        case Type::Cylinder: return "cylinder";
        case Type::Capsule: return "capsule";
        case Type::TaperedCapsule: return "taperedCapsule";
        case Type::Torus: return "torus";
        case Type::Prism: return "prism";
        case Type::AutomotiveBody: return "automotiveBody";
        case Type::Union: return "union";
        case Type::SmoothUnion: return "smoothUnion";
        case Type::Intersection: return "intersection";
        case Type::SmoothIntersection: return "smoothIntersection";
        case Type::Subtraction: return "subtraction";
        case Type::SmoothSubtraction: return "smoothSubtraction";
        case Type::Transform: return "transform";
    }
    return "none";
}


geojson::Value VehicleGeometry::nodeToJson(const Node& node) {
    geojson::Value obj;
    obj.type = geojson::Value::Type::Object;
    auto addNumber = [&](const char* key, double value) {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = value;
        obj.object.emplace_back(key, std::move(v));
    };
    auto addString = [&](const char* key, const std::string& value) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = value;
        obj.object.emplace_back(key, std::move(v));
    };
    auto addVec3 = [&](const char* key, const glm::vec3& value) {
        geojson::Value arr;
        arr.type = geojson::Value::Type::Array;
        for (int i = 0; i < 3; ++i) {
            geojson::Value n;
            n.type = geojson::Value::Type::Number;
            n.number = value[i];
            arr.array.push_back(std::move(n));
        }
        obj.object.emplace_back(key, std::move(arr));
    };
    addString("type", typeName(node.type));
    addVec3("position", node.position);
    addVec3("rotationDeg", node.rotationDeg);
    switch (node.type) {
        case Type::Box:
            addVec3("half", node.half);
            break;
        case Type::RoundedBox:
            addVec3("half", node.half);
            addNumber("cornerRadius", node.cornerRadius);
            break;
        case Type::Ellipsoid:
            addVec3("radii", node.radii);
            break;
        case Type::Sphere:
            addNumber("radius", node.radius);
            break;
        case Type::Cylinder:
            addNumber("radius", node.radius);
            addNumber("height", node.height);
            break;
        case Type::Capsule:
            addNumber("radius", node.radius);
            addNumber("halfLength", node.halfLength);
            break;
        case Type::TaperedCapsule:
            addNumber("radiusA", node.r1);
            addNumber("radiusB", node.r2);
            addNumber("halfLength", node.halfLength);
            break;
        case Type::Torus:
            addNumber("majorRadius", node.majorRadius);
            addNumber("minorRadius", node.minorRadius);
            break;
        case Type::Prism:
            addNumber("sides", static_cast<double>(node.sides));
            addNumber("radius", node.radius);
            addNumber("halfDepth", node.prismHalfDepth);
            break;
        case Type::AutomotiveBody: {
            addString("region",
                      automotiveBodyRegionName(node.automotiveRegion));
            obj.object.emplace_back("design", node.automotiveDesign.toJson());
            break;
        }
        case Type::Transform:
            addVec3("scale", node.scale);
            break;
        case Type::Union:
        case Type::SmoothUnion:
        case Type::Intersection:
        case Type::SmoothIntersection:
        case Type::Subtraction:
        case Type::SmoothSubtraction:
            addNumber("smoothness", node.smoothness);
            break;
        case Type::None:
            break;
    }
    if (!node.children.empty()) {
        if (node.type == Type::Transform) {
            geojson::Value child = nodeToJson(node.children[0]);
            obj.object.emplace_back("child", std::move(child));
        } else {
            geojson::Value arr;
            arr.type = geojson::Value::Type::Array;
            for (const Node& child : node.children)
                arr.array.push_back(nodeToJson(child));
            obj.object.emplace_back("children", std::move(arr));
        }
    }
    return obj;
}

void VehicleGeometry::syncSourceFromRoot() {
    if (root.type == Type::None) {
        source = geojson::Value{};
        return;
    }
    source = nodeToJson(root);
}

bool VehicleGeometry::parse(const geojson::Value& json, VehicleGeometry& out,
                            std::string* error) {
    out = VehicleGeometry{};
    std::string localError;
    Node node;
    if (!parseNode(json, node, 0, localError, "geometry")) {
        if (error) *error = localError;
        return false;
    }
    out.root = std::move(node);
    out.source = json;
    if (!out.validate(&localError)) {
        if (error) *error = localError;
        out = VehicleGeometry{};
        return false;
    }
    return true;
}

bool VehicleGeometry::validate(std::string* error) const {
    if (root.type == Type::None) {
        if (error) *error = "geometry is empty";
        return false;
    }
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    auto validateNode = [&](const Node& node) -> bool {
        if (node.type != Type::AutomotiveBody) return true;
        std::string designError;
        if (!AutomotiveBodyDesign::validate(node.automotiveDesign, &designError))
            return fail("invalid automotive body design: " + designError);
        if (static_cast<int>(node.automotiveRegion) < 0 ||
            static_cast<int>(node.automotiveRegion) >=
                static_cast<int>(AutomotiveBodyRegion::Count))
            return fail("invalid automotive body region");
        return true;
    };
    if (!validateNode(root)) return false;
    if (isCsg(root.type) && root.children.size() < 2)
        return fail("CSG geometry requires at least two children");
    if (root.type == Type::Transform && root.children.size() != 1)
        return fail("transform geometry requires one child");
    for (const auto& child : root.children) {
        if (!validateNode(child)) return false;
        VehicleGeometry nested;
        nested.root = child;
        nested.source = source;
        std::string nestedError;
        if (!nested.validate(&nestedError))
            return fail(nestedError);
    }
    return true;
}

std::string VehicleGeometry::summary() const {
    if (root.type == Type::None) return "group";
    const size_t primitives = primitiveCount();
    return std::string(typeName(root.type)) + " (" +
           std::to_string(primitives) + " primitive" +
           (primitives == 1 ? "" : "s") + ")";
}

size_t VehicleGeometry::primitiveCount() const {
    return countPrimitives(root);
}

std::unique_ptr<SignedDistanceFunction> VehicleGeometry::buildSdf(
    float bias, std::string* error) const {
    if (root.type == Type::None) {
        if (error) *error = "geometry is empty";
        return nullptr;
    }
    std::string localError;
    auto result = buildNode(root, bias, localError);
    if (!result && error) *error = localError;
    return result;
}

bool VehicleGeometry::computeBounds(float bias, BoundingSphere& out,
                                    std::string* error) const {
    auto sdf = buildSdf(bias, error);
    if (!sdf) return false;
    out = sdf->getBoundingSphere();
    return true;
}

std::unique_ptr<SignedDistanceFunction> VehicleGeometry::wrapTransform(
    std::unique_ptr<SignedDistanceFunction> child,
    const glm::vec3& translate, const glm::quat& rotation,
    const glm::vec3& scale) {
    return std::make_unique<VehicleTransformDistanceFunction>(
        std::move(child), translate, rotation, scale);
}

std::unique_ptr<SignedDistanceFunction> VehicleGeometry::wrapMatrix(
    std::unique_ptr<SignedDistanceFunction> child,
    const glm::mat4& worldFromLocal) {
    return std::make_unique<VehicleMatrixDistanceFunction>(
        std::move(child), worldFromLocal);
}

std::unique_ptr<SignedDistanceFunction> VehicleGeometry::wrapMatrixRef(
    const SignedDistanceFunction& child,
    const glm::mat4& worldFromLocal) {
    return std::make_unique<VehicleAttachedMatrixDistanceFunction>(
        child, worldFromLocal);
}

uint64_t VehicleGeometry::contentHash() const {
    uint64_t hash = 1469598103934665603ull;
    hash = hashMix(hash, 0x56454745u); // "VEGE"
    return hashNode(hash, root);
}
