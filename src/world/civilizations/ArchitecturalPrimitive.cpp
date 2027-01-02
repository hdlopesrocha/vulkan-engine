#include "src/world/civilizations/ArchitecturalPrimitive.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/history/detail/HistoryJson.hpp"

namespace {
std::string shapeName(ArchitecturalPrimitive::ShapeKind s) {
    switch (s) {
        case ArchitecturalPrimitive::ShapeKind::Box: return "box";
        case ArchitecturalPrimitive::ShapeKind::RoundedBox: return "roundedBox";
        case ArchitecturalPrimitive::ShapeKind::Cylinder: return "cylinder";
        case ArchitecturalPrimitive::ShapeKind::Prism: return "prism";
        case ArchitecturalPrimitive::ShapeKind::Pyramid: return "pyramid";
        case ArchitecturalPrimitive::ShapeKind::Torus: return "torus";
        case ArchitecturalPrimitive::ShapeKind::Capsule: return "capsule";
        case ArchitecturalPrimitive::ShapeKind::Ellipsoid: return "ellipsoid";
    }
    return "box";
}
ArchitecturalPrimitive::ShapeKind shapeFromName(const std::string& s) {
    if (s == "roundedBox" || s == "rounded-box") return ArchitecturalPrimitive::ShapeKind::RoundedBox;
    if (s == "cylinder") return ArchitecturalPrimitive::ShapeKind::Cylinder;
    if (s == "prism") return ArchitecturalPrimitive::ShapeKind::Prism;
    if (s == "pyramid") return ArchitecturalPrimitive::ShapeKind::Pyramid;
    if (s == "torus") return ArchitecturalPrimitive::ShapeKind::Torus;
    if (s == "capsule") return ArchitecturalPrimitive::ShapeKind::Capsule;
    if (s == "ellipsoid" || s == "sphere") return ArchitecturalPrimitive::ShapeKind::Ellipsoid;
    return ArchitecturalPrimitive::ShapeKind::Box;
}
}  // namespace

glm::vec3 ArchitecturalPrimitive::boundsMin() const {
    glm::vec3 half(0.5f * std::abs(size.x), 0.5f * std::abs(size.y),
                   0.5f * std::abs(size.z));
    if (shape == ShapeKind::Pyramid) {
        // Pyramid origin is its base centre; height extends upward.
        return center - glm::vec3(half.x, 0.0f, half.z);
    }
    // Rotation-aware conservative bound for yaw/pitch/roll boxes/prisms.
    const glm::vec3 r = glm::radians(rotationDeg);
    const float cy = std::cos(r.x), sy = std::sin(r.x);
    const float cp = std::cos(r.y), sp = std::sin(r.y);
    const float cr = std::cos(r.z), sr = std::sin(r.z);
    const glm::mat3 rot =
        glm::mat3(cy, 0.0f, -sy, 0.0f, 1.0f, 0.0f, sy, 0.0f, cy) *
        glm::mat3(1.0f, 0.0f, 0.0f, 0.0f, cp, sp, 0.0f, -sp, cp) *
        glm::mat3(cr, sr, 0.0f, -sr, cr, 0.0f, 0.0f, 0.0f, 1.0f);
    glm::vec3 ext(0.0f);
    for (int i = 0; i < 3; ++i) {
        ext[i] = std::abs(rot[0][i]) * half.x + std::abs(rot[1][i]) * half.y +
                 std::abs(rot[2][i]) * half.z;
    }
    return center - ext;
}

glm::vec3 ArchitecturalPrimitive::boundsMax() const {
    glm::vec3 half(0.5f * std::abs(size.x), 0.5f * std::abs(size.y),
                   0.5f * std::abs(size.z));
    if (shape == ShapeKind::Pyramid) {
        return center + glm::vec3(half.x, std::abs(size.y), half.z);
    }
    const glm::vec3 r = glm::radians(rotationDeg);
    const float cy = std::cos(r.x), sy = std::sin(r.x);
    const float cp = std::cos(r.y), sp = std::sin(r.y);
    const float cr = std::cos(r.z), sr = std::sin(r.z);
    const glm::mat3 rot =
        glm::mat3(cy, 0.0f, -sy, 0.0f, 1.0f, 0.0f, sy, 0.0f, cy) *
        glm::mat3(1.0f, 0.0f, 0.0f, 0.0f, cp, sp, 0.0f, -sp, cp) *
        glm::mat3(cr, sr, 0.0f, -sr, cr, 0.0f, 0.0f, 0.0f, 1.0f);
    glm::vec3 ext(0.0f);
    for (int i = 0; i < 3; ++i) {
        ext[i] = std::abs(rot[0][i]) * half.x + std::abs(rot[1][i]) * half.y +
                 std::abs(rot[2][i]) * half.z;
    }
    return center + ext;
}

bool ArchitecturalPrimitive::valid() const {
    if (!std::isfinite(center.x) || !std::isfinite(center.y) ||
        !std::isfinite(center.z)) return false;
    if (!std::isfinite(size.x) || !std::isfinite(size.y) ||
        !std::isfinite(size.z)) return false;
    if (size.x <= 0.0f || size.y <= 0.0f || size.z <= 0.0f) return false;
    if (!std::isfinite(tileSize) || tileSize <= 0.0f) return false;
    if (!std::isfinite(simplifier) || simplifier <= 0.0f) return false;
    if (!std::isfinite(rotationDeg.x) || !std::isfinite(rotationDeg.y) ||
        !std::isfinite(rotationDeg.z)) return false;
    if (shape == ShapeKind::RoundedBox) {
        if (!std::isfinite(cornerRadius) || cornerRadius < 0.0f) return false;
        const float effective = cornerRadius > 0.01f ? cornerRadius : 0.04f;
        const float minHalf = 0.5f * std::min(size.x, std::min(size.y, size.z));
        if (effective <= 0.0f ||
            effective > 0.95f * minHalf + 1.0e-6f) return false;
    }
    return true;
}

std::string ArchitecturalPrimitive::materialName() const {
    return architecturalMaterialRoleName(material);
}

geojson::Value ArchitecturalPrimitive::toModelOperation(
    const std::string& materialKey) const {
    geojson::Value op = historyjson::makeObject();
    historyjson::setString(op, "op", operation == Operation::Add ? "add" : "cut");
    historyjson::setString(op, "material", materialKey);
    historyjson::setNumber(op, "tile", tileSize);
    historyjson::setNumber(op, "simplifier", simplifier);
    if (!group.empty()) historyjson::setString(op, "group", group);
    if (!label.empty()) historyjson::setString(op, "comment", label);
    geojson::Value shapeValue = historyjson::makeObject();
    historyjson::setString(shapeValue, "type", shapeName(this->shape));
    auto setVec = [&](const char* key, const glm::vec3& v) {
        geojson::Value arr = historyjson::makeArray();
        for (int i = 0; i < 3; ++i) {
            geojson::Value n;
            n.type = geojson::Value::Type::Number;
            n.number = v[i];
            arr.array.push_back(n);
        }
        historyjson::setMember(shapeValue, key, std::move(arr));
    };
    if (!(rotationDeg.x == 0.0f && rotationDeg.y == 0.0f &&
          rotationDeg.z == 0.0f)) {
        setVec("rotationDeg", rotationDeg);
    }
    switch (this->shape) {
        case ShapeKind::Box:
            setVec("center", center);
            setVec("half", 0.5f * size);
            break;
        case ShapeKind::RoundedBox:
            setVec("center", center);
            setVec("half", 0.5f * size);
            historyjson::setNumber(shapeValue, "radius", cornerRadius > 0.01f ? cornerRadius : 0.04f);
            break;
        case ShapeKind::Cylinder:
            setVec("center", center);
            historyjson::setNumber(shapeValue, "radius", 0.5f * size.x);
            historyjson::setNumber(shapeValue, "height", size.y);
            break;
        case ShapeKind::Prism:
            setVec("center", center);
            setVec("size", size);
            break;
        case ShapeKind::Pyramid:
            setVec("center", center);
            historyjson::setNumber(shapeValue, "halfX", 0.5f * size.x);
            historyjson::setNumber(shapeValue, "halfZ", 0.5f * size.z);
            historyjson::setNumber(shapeValue, "height", size.y);
            break;
        case ShapeKind::Torus:
            setVec("center", center);
            setVec("radii", glm::vec3(size.x, size.y, 0.0f));
            historyjson::setNumber(shapeValue, "scale", 1.0);
            break;
        case ShapeKind::Capsule:
            setVec("a", center - glm::vec3(0.0f, 0.5f * size.y, 0.0f));
            setVec("b", center + glm::vec3(0.0f, 0.5f * size.y, 0.0f));
            historyjson::setNumber(shapeValue, "radius", 0.5f * size.x);
            break;
        case ShapeKind::Ellipsoid:
            setVec("center", center);
            setVec("radii", 0.5f * size);
            break;
    }
    historyjson::setMember(op, "shape", std::move(shapeValue));
    return op;
}

geojson::Value ArchitecturalPrimitive::toJson() const {
    geojson::Value obj = historyjson::makeObject();
    historyjson::setString(obj, "shape", shapeName(shape));
    historyjson::setString(obj, "operation", operation == Operation::Add ? "add" : "cut");
    historyjson::setString(obj, "material", architecturalMaterialRoleName(material));
    auto setVec = [&](const char* key, const glm::vec3& v) {
        geojson::Value arr = historyjson::makeArray();
        for (int i = 0; i < 3; ++i) {
            geojson::Value n; n.type = geojson::Value::Type::Number; n.number = v[i];
            arr.array.push_back(n);
        }
        historyjson::setMember(obj, key, std::move(arr));
    };
    setVec("center", center);
    setVec("size", size);
    if (cornerRadius != 0.0f) historyjson::setNumber(obj, "cornerRadius", cornerRadius);
    setVec("rotationDeg", rotationDeg);
    historyjson::setNumber(obj, "tileSize", tileSize);
    historyjson::setNumber(obj, "simplifier", simplifier);
    if (!group.empty()) historyjson::setString(obj, "group", group);
    if (!label.empty()) historyjson::setString(obj, "label", label);
    return obj;
}

bool ArchitecturalPrimitive::fromJson(const geojson::Value& value) {
    if (!value.isObject()) return false;
    std::string s;
    if (historyjson::readString(value, "shape", s)) shape = shapeFromName(s);
    if (historyjson::readString(value, "operation", s))
        operation = s == "cut" ? Operation::Cut : Operation::Add;
    if (historyjson::readString(value, "material", s))
        material = architecturalMaterialRoleFromName(s);
    auto readVec = [&](const char* key, glm::vec3& v) {
        const geojson::Value* arr = value.find(key);
        if (!arr || !arr->isArray() || arr->array.size() != 3) return;
        for (int i = 0; i < 3; ++i)
            if (arr->array[i].type == geojson::Value::Type::Number)
                v[i] = static_cast<float>(arr->array[i].number);
    };
    readVec("center", center);
    readVec("size", size);
    readVec("rotationDeg", rotationDeg);
    historyjson::readFloat(value, "cornerRadius", cornerRadius);
    historyjson::readFloat(value, "tileSize", tileSize);
    historyjson::readFloat(value, "simplifier", simplifier);
    historyjson::readString(value, "group", group);
    historyjson::readString(value, "label", label);
    return valid();
}
