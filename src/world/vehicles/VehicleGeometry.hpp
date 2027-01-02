#pragma once

#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/world/vehicles/AutomotiveBodyDesign.hpp"
#include "src/world/vehicles/AutomotiveBodyRegion.hpp"

class BoundingSphere;

// Procedural SDF geometry recipe of one vehicle component, independent of the
// vehicle hierarchy and transforms. A recipe is a recursive tree of existing
// engine primitives (rounded box, box, ellipsoid, sphere, cylinder, capsule,
// tapered capsule, torus, prism) combined by hard or smooth CSG operations and
// an optional transform wrapper. It compiles to existing engine
// SignedDistanceFunction classes evaluated by the octree raymarch path.
class VehicleGeometry {
public:
    enum class Type {
        None = 0,
        Box,
        RoundedBox,
        Ellipsoid,
        Sphere,
        Cylinder,
        Capsule,
        TaperedCapsule,
        Torus,
        Prism,
        AutomotiveBody,
        Union,
        SmoothUnion,
        Intersection,
        SmoothIntersection,
        Subtraction,
        SmoothSubtraction,
        Transform
    };

    struct Node {
        Type type = Type::None;
        glm::vec3 position{0.0f};
        glm::vec3 rotationDeg{0.0f};
        glm::vec3 scale{1.0f};

        glm::vec3 half{0.5f};
        glm::vec3 radii{1.0f};
        float radius = 0.5f;
        float cornerRadius = 0.05f;
        float height = 1.0f;
        float halfLength = 0.5f;
        float r1 = 0.5f;
        float r2 = 0.5f;
        float majorRadius = 1.0f;
        float minorRadius = 0.25f;
        int sides = 6;
        float prismHalfDepth = 0.5f;
        float smoothness = 0.02f;
        // Analytic automotive body surface (AutomotiveBody type): design
        // parameters (vehicle coordinates), selected material region and the
        // origin offset carried in `position` (see AutomotiveBodyDistanceFunction).
        AutomotiveBodyDesign automotiveDesign;
        AutomotiveBodyRegion automotiveRegion = AutomotiveBodyRegion::Shell;

        std::vector<Node> children;
    };

    Node root;
    geojson::Value source;

    bool present() const { return root.type != Type::None; }
    bool isGroup() const { return !present(); }

    static bool parse(const geojson::Value& json, VehicleGeometry& out,
                      std::string* error = nullptr);
    bool validate(std::string* error = nullptr) const;
    std::string summary() const;
    // Serializes `root` back into `source` after procedural/parametric edits.
    void syncSourceFromRoot();
    static geojson::Value nodeToJson(const Node& node);

    // Compiles the recipe into existing engine SDF classes. The returned
    // function owns its composed operands for the lifetime of the stamp call.
    std::unique_ptr<SignedDistanceFunction> buildSdf(
        float bias = 0.0f, std::string* error = nullptr) const;
    bool computeBounds(float bias, BoundingSphere& out,
                       std::string* error = nullptr) const;

    // Wraps an SDF in a rigid transform plus positive scale. Used by the
    // octree stamper to place a component-local field in world space.
    static std::unique_ptr<SignedDistanceFunction> wrapTransform(
        std::unique_ptr<SignedDistanceFunction> child,
        const glm::vec3& translate, const glm::quat& rotation,
        const glm::vec3& scale);
    static std::unique_ptr<SignedDistanceFunction> wrapMatrix(
        std::unique_ptr<SignedDistanceFunction> child,
        const glm::mat4& worldFromLocal);
    // Non-owning matrix wrapper for cached immutable SDFs; the caller keeps
    // the referenced compiled field alive for the synchronous stamp call.
    static std::unique_ptr<SignedDistanceFunction> wrapMatrixRef(
        const SignedDistanceFunction& child, const glm::mat4& worldFromLocal);

    // Number of primitive leaves (diagnostics/tests).
    size_t primitiveCount() const;

    // Stable content hash over the recipe tree (type/fields/children), used as
    // the compiled-SDF cache key. Transforms/parent hierarchy are not part of
    // the geometry recipe and are folded by the stamper separately.
    uint64_t contentHash() const;

    static const char* typeName(Type type);
};
