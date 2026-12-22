#include "src/geometry/character/CharacterGeometryTemplate.hpp"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <utility>
#include <sstream>

#include <glm/gtc/quaternion.hpp>

namespace {

void fnvByte(uint64_t& hash, unsigned char value) {
    hash ^= value;
    hash *= 1099511628211ull;
}

}  // namespace

CharacterGeometryTemplate::CharacterGeometryTemplate() = default;

CharacterGeometryTemplate::CharacterGeometryTemplate(
    std::vector<CharacterPrimitive> list)
    : primitives(std::move(list)) {
    sanitizeAndComputeBounds();
}

bool CharacterGeometryTemplate::valid() const {
    return !primitives.empty();
}

void CharacterGeometryTemplate::sanitizeAndComputeBounds() {
    glm::vec3 mn(1.0e30f);
    glm::vec3 mx(-1.0e30f);
    bool any = false;
    for (CharacterPrimitive& p : primitives) {
        p.center = glm::vec3(
            std::isfinite(p.center.x) ? p.center.x : 0.0f,
            std::isfinite(p.center.y) ? p.center.y : 0.0f,
            std::isfinite(p.center.z) ? p.center.z : 0.0f);
        if (glm::dot(p.rotation, p.rotation) < 1.0e-12f)
            p.rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        p.rotation = glm::normalize(p.rotation);
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(p.radii[i]) || p.radii[i] <= 0.0f)
                p.radii[i] = 0.01f;
        }
        if (p.kind == CharacterPrimitiveKind::Sphere) {
            p.radii.y = p.radii.x;
            p.radii.z = p.radii.x;
        } else if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
            p.radii.z = std::max(p.radii.z, 0.005f);
        }
        glm::vec3 pMin(0.0f);
        glm::vec3 pMax(0.0f);
        computePrimitiveBounds(p, pMin, pMax);
        mn = glm::min(mn, pMin);
        mx = glm::max(mx, pMax);
        any = true;
    }
    localBoundsMin = any ? mn - glm::vec3(0.002f) : glm::vec3(0.0f);
    localBoundsMax = any ? mx + glm::vec3(0.002f) : glm::vec3(0.0f);
}

float CharacterGeometryTemplate::evaluatePrimitive(
    const CharacterPrimitive& p, const glm::vec3& localPoint) {
    const glm::quat inv = glm::conjugate(glm::normalize(p.rotation));
    const glm::vec3 q = inv * (localPoint - p.center);
    if (p.kind == CharacterPrimitiveKind::Sphere)
        return glm::length(q) - p.radii.x;
    if (p.kind == CharacterPrimitiveKind::Ellipsoid) {
        const glm::vec3 safe(std::max(p.radii.x, 1.0e-5f),
                             std::max(p.radii.y, 1.0e-5f),
                             std::max(p.radii.z, 1.0e-5f));
        const float k = glm::length(q / safe);
        // Conservative signed distance: (k - 1) * min radius underestimates
        // the true distance for non-spherical ellipsoids.
        return (k - 1.0f) * std::min(safe.x, std::min(safe.y, safe.z));
    }
    // Tapered capsule / round cone (exact round-cone distance, Inigo Quilez).
    const float halfLength = std::max(p.radii.z, 1.0e-4f);
    const float r1 = p.radii.x;
    const float r2 = p.radii.y;
    const glm::vec3 a(0.0f, -halfLength, 0.0f);
    const glm::vec3 b(0.0f, halfLength, 0.0f);
    const glm::vec3 pa = q - a;
    const glm::vec3 ba = b - a;
    const float l2 = glm::dot(ba, ba);
    const float rr = r1 - r2;
    const float a2 = l2 - rr * rr;
    const float il2 = 1.0f / l2;
    const float y = glm::dot(pa, ba);
    const float z = y - l2;
    const glm::vec3 xv = pa * l2 - ba * y;
    const float x2 = glm::dot(xv, xv);
    const float y2 = y * y * l2;
    const float z2 = z * z * l2;
    const float k = std::copysign(rr * rr * x2, rr);
    if (std::copysign(a2 * z2, z) > k)
        return std::sqrt(x2 + z2) * il2 - r2;
    if (std::copysign(a2 * y2, y) < k)
        return std::sqrt(x2 + y2) * il2 - r1;
    return (std::sqrt(std::max(0.0f, x2 * a2 * il2)) + y * rr) * il2 - r1;
}

void CharacterGeometryTemplate::computePrimitiveBounds(
    const CharacterPrimitive& p, glm::vec3& outMin, glm::vec3& outMax) {
    if (p.kind == CharacterPrimitiveKind::TaperedCapsule) {
        const glm::quat q = glm::normalize(p.rotation);
        const float halfLength = std::max(p.radii.z, 1.0e-4f);
        const glm::vec3 axis = q * glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 a = p.center - axis * halfLength;
        const glm::vec3 b = p.center + axis * halfLength;
        const float r = std::max(p.radii.x, p.radii.y);
        outMin = glm::min(a, b) - glm::vec3(r);
        outMax = glm::max(a, b) + glm::vec3(r);
        return;
    }
    const glm::mat3 r = glm::mat3_cast(glm::normalize(p.rotation));
    const glm::mat3 absR(glm::abs(r[0]), glm::abs(r[1]), glm::abs(r[2]));
    const glm::vec3 radii = p.kind == CharacterPrimitiveKind::Sphere
        ? glm::vec3(p.radii.x) : p.radii;
    const glm::vec3 half = absR * radii;
    outMin = p.center - half;
    outMax = p.center + half;
}

float CharacterGeometryTemplate::evaluateLocal(
    const glm::vec3& localPoint) const {
    if (primitives.empty()) return 1.0e30f;
    float distance = 1.0e30f;
    for (const CharacterPrimitive& p : primitives)
        distance = std::min(distance, evaluatePrimitive(p, localPoint));
    return distance;
}

glm::vec3 CharacterGeometryTemplate::normalLocal(
    const glm::vec3& localPoint) const {
    const glm::vec3 size = localBoundsMax - localBoundsMin;
    const float extent = std::max(size.x, std::max(size.y, size.z));
    const float eps = std::max(0.0005f, extent * 0.001f);
    const float f0 = evaluateLocal(localPoint);
    const float fx = evaluateLocal(localPoint + glm::vec3(eps, 0.0f, 0.0f));
    const float fy = evaluateLocal(localPoint + glm::vec3(0.0f, eps, 0.0f));
    const float fz = evaluateLocal(localPoint + glm::vec3(0.0f, 0.0f, eps));
    glm::vec3 gradient(fx - f0, fy - f0, fz - f0);
    const float length = glm::length(gradient);
    if (!(length > 1.0e-8f)) return glm::vec3(0.0f, 1.0f, 0.0f);
    return gradient / length;
}

float CharacterGeometryTemplate::conservativeWorldDistance(
    float localDistance, const glm::vec3& scale) const {
    const float sx = std::max(std::abs(scale.x), 1.0e-5f);
    const float sy = std::max(std::abs(scale.y), 1.0e-5f);
    const float sz = std::max(std::abs(scale.z), 1.0e-5f);
    return localDistance * std::min(sx, std::min(sy, sz));
}

uint64_t CharacterGeometryTemplate::computeContentHash() const {
    std::ostringstream out;
    out << std::setprecision(9);
    out << key.nameSpace << "|" << key.name << "|" << key.schemaVersion;
    for (const CharacterPrimitive& p : primitives) {
        out << "|" << static_cast<uint32_t>(p.kind)
            << "|" << static_cast<uint32_t>(p.style)
            << "|" << p.center.x << "," << p.center.y << "," << p.center.z
            << "|" << p.rotation.x << "," << p.rotation.y << ","
            << p.rotation.z << "," << p.rotation.w
            << "|" << p.radii.x << "," << p.radii.y << "," << p.radii.z;
    }
    const std::string canonical = out.str();
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : canonical) fnvByte(hash, c);
    return hash;
}
